#include <stdio.h>
#include <stdarg.h>
#include <sys/time.h>
#include <syslog.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <limits.h>

#include "triton_p.h"

#include "memdebug.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

static FILE *f_error;
static FILE *f_debug;
static char f_error_path[PATH_MAX];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void write_fatal_direct(const char *path, const char *date, int msec,
	const char *file, int line, const char *msg)
{
	int fd;

	if (!path)
		return;

	fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
	if (fd < 0)
		return;

	dprintf(fd, "[%s.%i]fatal:%s:%i: %s\n", date, msec, file, line, msg);
	close(fd);
}

int log_init(void)
{
	char *log_error = conf_get_opt("core","log-error");
	char *log_debug = conf_get_opt("core","log-debug");

	if (log_error) {
		f_error = fopen(log_error, "a");
		if (!f_error) {
			perror("log:log_error:open");
			return -1;
		}
		snprintf(f_error_path, sizeof(f_error_path), "%s", log_error);
	} else {
		f_error_path[0] = '\0';
	}
	if (log_debug) {
		f_debug = fopen(log_debug, "a");
		if (!f_debug)	{
			perror("log:log_debug:open");
			return -1;
		}
	}

	return 0;
}

static void do_log(FILE *f, const char *fmt, va_list ap)
{
	struct timeval tv;
	struct tm tm;
	char date[64];

	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &tm);
	strftime(date, sizeof(date), "%F %H:%M:%S", &tm);

	pthread_mutex_lock(&lock);
	fprintf(f, "[%s.%i]", date, (int)tv.tv_usec / 1000);
	vfprintf(f, fmt,ap);
	fprintf(f, "\n");
	pthread_mutex_unlock(&lock);

	fflush(f);
}
void triton_log_error(const char *fmt,...)
{
	va_list ap;

	if (!f_error)
		return;

	va_start(ap, fmt);
	do_log(f_error, fmt, ap);
	va_end(ap);
}

void triton_log_debug(const char *fmt,...)
{
	va_list ap;

	if (!f_debug)
		return;

	va_start(ap, fmt);
	do_log(f_debug, fmt, ap);
	va_end(ap);
}

void triton_fatal_log(const char *file, int line, const char *fmt, ...)
{
	struct timeval tv;
	struct tm tm;
	char date[64];
	char msg[1024];
	int msec;
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);

	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &tm);
	strftime(date, sizeof(date), "%F %H:%M:%S", &tm);
	msec = (int)tv.tv_usec / 1000;

	pthread_mutex_lock(&lock);
	if (f_error) {
		fprintf(f_error, "[%s.%i]fatal:%s:%i: %s\n",
			date, msec, file, line, msg);
		fflush(f_error);
	}
	fprintf(stderr, "[%s.%i]fatal:%s:%i: %s\n",
		date, msec, file, line, msg);
	fflush(stderr);
	pthread_mutex_unlock(&lock);

	write_fatal_direct(f_error_path[0] ? f_error_path : NULL,
			   date, msec, file, line, msg);
	write_fatal_direct("/var/log/accel-ppp/fatal.log", date, msec, file, line, msg);

	syslog(LOG_CRIT, "accel-ppp fatal:%s:%i: %s", file, line, msg);
}
