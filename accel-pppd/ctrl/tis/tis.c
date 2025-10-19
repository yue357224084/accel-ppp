#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <sys/stat.h>
#include <ctype.h>

#include "triton.h"
#include "events.h"
#include "log.h"

#include "tis.h"

#include "memdebug.h"

static pthread_rwlock_t tis_lock = PTHREAD_RWLOCK_INITIALIZER;
static char **tis_entries;
static size_t tis_entry_count;
static char *tis_allow_path;
static time_t tis_allow_mtime;
static off_t tis_allow_size;
static int tis_ready;
static int conf_reload_interval = 60;

static struct triton_context_t tis_ctx;
static struct triton_timer_t tis_reload_timer;

static void tis_reload_timer_cb(struct triton_timer_t *t);
static void tis_update_timer(void);
static void tis_load_config(void);

static void tis_free_entries(char **list, size_t count)
{
	if (!list)
		return;

	for (size_t i = 0; i < count; ++i)
		_free(list[i]);

	_free(list);
}

static int tis_read_allow_file(const char *path, char ***out_list, size_t *out_count)
{
	FILE *f = fopen(path, "r");
	char *line = NULL;
	size_t linecap = 0;
	ssize_t linelen;
	char **list = NULL;
	size_t count = 0;
	size_t cap = 0;

	if (!f) {
		log_error("tis: 无法打开允许名单文件 '%s': %s\n", path, strerror(errno));
		return -1;
	}

	while ((linelen = getline(&line, &linecap, f)) != -1) {
		while (linelen > 0 && (line[linelen - 1] == '\n' || line[linelen - 1] == '\r'))
			line[--linelen] = '\0';

		char *start = line;
		static const char *delims = " \t,;:|";
		while (*start && isspace((unsigned char)*start))
			++start;

		char *end = start + strlen(start);
		while (end > start && isspace((unsigned char)end[-1]))
			*--end = '\0';

		if (*start == '\0' || *start == '#')
			continue;

		size_t token_len = strcspn(start, delims);
		if (start[token_len] != '\0')
			start[token_len] = '\0';

		if (count == cap) {
			size_t new_cap = cap ? cap * 2 : 16;
			char **new_list = _realloc(list, new_cap * sizeof(char *));
			if (!new_list) {
				log_emerg("tis: 内存不足，无法扩展名单缓存\n");
				free(line);
				fclose(f);
				tis_free_entries(list, count);
				return -1;
			}
			cap = new_cap;
			list = new_list;
		}

		list[count] = _strdup(start);
		if (!list[count]) {
			log_emerg("tis: 内存不足，无法保存用户名\n");
			free(line);
			fclose(f);
			tis_free_entries(list, count);
			return -1;
		}
		++count;
	}

	if (ferror(f)) {
		log_error("tis: 读取允许名单文件 '%s' 失败: %s\n", path, strerror(errno));
		free(line);
		fclose(f);
		tis_free_entries(list, count);
		return -1;
	}

	free(line);
	fclose(f);

	*out_list = list;
	*out_count = count;
	return 0;
}

int __export tis_reload_allow_file(int force)
{
	char *path = NULL;
	time_t prev_mtime;
	off_t prev_size;
	struct stat st;
	char **list = NULL;
	size_t count = 0;

	pthread_rwlock_rdlock(&tis_lock);
	if (!tis_allow_path) {
		pthread_rwlock_unlock(&tis_lock);
		return 0;
	}
	path = _strdup(tis_allow_path);
	prev_mtime = tis_allow_mtime;
	prev_size = tis_allow_size;
	pthread_rwlock_unlock(&tis_lock);

	if (!path)
		return -1;

	if (stat(path, &st)) {
		log_error("tis: 无法获取允许名单文件 '%s' 状态: %s\n", path, strerror(errno));
		_free(path);
		return -1;
	}

	if (!force && prev_mtime == st.st_mtime && prev_size == st.st_size) {
		_free(path);
		return 0;
	}

	if (tis_read_allow_file(path, &list, &count)) {
		_free(path);
		return -1;
	}

	pthread_rwlock_wrlock(&tis_lock);
	char **old_list = tis_entries;
	size_t old_count = tis_entry_count;

	tis_entries = list;
	tis_entry_count = count;
	tis_allow_mtime = st.st_mtime;
	tis_allow_size = st.st_size;
	tis_ready = 1;

	pthread_rwlock_unlock(&tis_lock);

	tis_free_entries(old_list, old_count);

	if (count == 0)
		log_warn("tis: 允许名单 '%s' 为空，将拒绝所有用户名\n", path);
	else
		log_info1("tis: 已加载允许名单 '%s'，共 %zu 条记录\n", path, count);

	_free(path);
	return 0;
}

int __export tis_lookup(const char *username)
{
	int result = TIS_RESULT_DENY;

	if (!username || !*username)
		return TIS_RESULT_DENY;

	pthread_rwlock_rdlock(&tis_lock);
	if (!tis_allow_path || !tis_ready) {
		pthread_rwlock_unlock(&tis_lock);
		return TIS_RESULT_UNAVAILABLE;
	}

	for (size_t i = 0; i < tis_entry_count; ++i) {
		if (strcmp(tis_entries[i], username) == 0) {
			result = TIS_RESULT_ALLOW;
			break;
		}
	}
	pthread_rwlock_unlock(&tis_lock);

	return result;
}

static void tis_reload_timer_cb(struct triton_timer_t *t)
{
	tis_reload_allow_file(0);
}

static void tis_update_timer(void)
{
	int interval;
	int has_path;

	pthread_rwlock_rdlock(&tis_lock);
	interval = conf_reload_interval;
	has_path = tis_allow_path != NULL;
	pthread_rwlock_unlock(&tis_lock);

	if (!has_path || interval <= 0) {
		if (tis_reload_timer.tpd)
			triton_timer_del(&tis_reload_timer);
		return;
	}

	tis_reload_timer.period = interval * 1000;
	if (!tis_reload_timer.tpd) {
		if (triton_timer_add(&tis_ctx, &tis_reload_timer, 0) < 0)
			log_error("tis: 无法启动热加载定时器\n");
	} else if (triton_timer_mod(&tis_reload_timer, 0) < 0)
		log_error("tis: 无法更新热加载定时器\n");
}

static void tis_load_config(void)
{
	const char *opt;
	char *new_path = NULL;
	char *old_path = NULL;
	char **old_list = NULL;
	size_t old_count = 0;
	int new_interval = 60;
	int need_reload = 0;
	int disable = 0;

	opt = conf_get_opt("tis", "allow-file");
	if (opt && *opt)
		new_path = _strdup(opt);

	opt = conf_get_opt("tis", "reload-interval");
	if (opt && atoi(opt) > 0)
		new_interval = atoi(opt);

	pthread_rwlock_wrlock(&tis_lock);
	old_path = tis_allow_path;
	if (!old_path && new_path)
		need_reload = 1;
	else if (old_path && new_path && strcmp(old_path, new_path))
		need_reload = 1;
	else if (old_path && !new_path)
		disable = 1;

	tis_allow_path = new_path;
	conf_reload_interval = new_interval;

	if (disable) {
		old_list = tis_entries;
		old_count = tis_entry_count;
		tis_entries = NULL;
		tis_entry_count = 0;
		tis_allow_mtime = 0;
		tis_allow_size = 0;
		tis_ready = 0;
	}

	if (need_reload) {
		tis_allow_mtime = 0;
		tis_allow_size = 0;
	}

	pthread_rwlock_unlock(&tis_lock);

	if (old_list) {
		log_info1("tis: 已禁用，清空缓存名单\n");
		tis_free_entries(old_list, old_count);
	}

	if (old_path)
		_free(old_path);

	tis_update_timer();

	if (new_path && !disable)
		tis_reload_allow_file(need_reload);
}

static void tis_init(void)
{
	memset(&tis_ctx, 0, sizeof(tis_ctx));
	memset(&tis_reload_timer, 0, sizeof(tis_reload_timer));
	tis_reload_timer.expire = tis_reload_timer_cb;

	if (triton_context_register(&tis_ctx, NULL) < 0) {
		log_error("tis: 无法注册上下文\n");
		return;
	}
	triton_context_wakeup(&tis_ctx);

	tis_load_config();

	triton_event_register_handler(EV_CONFIG_RELOAD, (triton_event_func)tis_load_config);
}

DEFINE_INIT(21, tis_init);
