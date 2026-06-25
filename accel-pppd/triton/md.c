#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <sys/epoll.h>
#include <signal.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#include "triton_p.h"

extern int max_events;

static int epoll_fd = -1;
static struct epoll_event *epoll_events;

static pthread_t md_thr;
static void *md_thread(void *arg);

static mempool_t *md_pool;

static pthread_mutex_t freed_list_lock = PTHREAD_MUTEX_INITIALIZER;
static LIST_HEAD(freed_list);
static LIST_HEAD(freed_list2);

static void md_invalidate_handler_fd_cookie(struct _triton_md_handler_t *h)
{
	h->fd_dev = 0;
	h->fd_ino = 0;
	h->fd_cookie_valid = 0;
}

static int md_sync_handler_fd_cookie(struct _triton_md_handler_t *h)
{
	struct stat st;

	if (!h || !h->ud || h->ud->fd < 0 || fstat(h->ud->fd, &st)) {
		if (h)
			md_invalidate_handler_fd_cookie(h);
		return -1;
	}

	h->fd_dev = st.st_dev;
	h->fd_ino = st.st_ino;
	h->fd_cookie_valid = 1;
	return 0;
}

static int md_handler_fd_matches_cookie(struct _triton_md_handler_t *h)
{
	struct stat st;

	if (!h || !h->ud || !h->fd_cookie_valid)
		return 0;

	if (h->ud->fd < 0 || fstat(h->ud->fd, &st))
		return 0;

	return st.st_dev == h->fd_dev && st.st_ino == h->fd_ino;
}

static void md_fatal_epoll_ctl_error(int fd, int err)
{
	triton_fatal_log(__FILE__, __LINE__,
		"md:epoll_ctl(epoll_fd=%d, fd=%d): %s",
		epoll_fd, fd, strerror(err));
	abort();
}

static int md_handle_epoll_ctl_error(int fd, int err)
{
	if (err == ENOENT) {
		triton_log_error("md:epoll_ctl: fd %d already detached: %s",
				 fd, strerror(err));
		return 0;
	}

	if (err == EBADF) {
		triton_log_error("md:epoll_ctl: fd %d invalid: %s",
				 fd, strerror(err));
		return -1;
	}

	md_fatal_epoll_ctl_error(fd, err);
	return -1;
}

static void md_reset_handler_tracking(struct _triton_md_handler_t *h)
{
	h->epoll_event.events = 0;
	h->mod = 0;
	h->armed = 0;
	md_invalidate_handler_fd_cookie(h);
}

static int md_try_restore_epoll_registration(struct _triton_md_handler_t *h, int *err)
{
	int fd;
	int i;

	if (!h || !h->ud || !h->epoll_event.events)
		return -1;

	if (!md_handler_fd_matches_cookie(h))
		return -1;

	fd = h->ud->fd;
	triton_log_error("md:epoll_ctl: fd %d missing from epoll set, re-registering", fd);

	for (i = 0; i < 2; i++) {
		if (!epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &h->epoll_event)) {
			if (!md_handler_fd_matches_cookie(h)) {
				epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
				*err = EBADF;
				return -1;
			}
			return 0;
		}

		*err = errno;
		if (*err != EEXIST)
			return -1;

		if (!epoll_ctl(epoll_fd, EPOLL_CTL_MOD, fd, &h->epoll_event)) {
			if (!md_handler_fd_matches_cookie(h)) {
				epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
				*err = EBADF;
				return -1;
			}
			return 0;
		}

		*err = errno;
		if (*err != ENOENT)
			return -1;
	}

	return -1;
}

static int md_recover_handler_tracking(struct _triton_md_handler_t *h, int err)
{
	int fd = h && h->ud ? h->ud->fd : -1;
	int fd_matches = md_handler_fd_matches_cookie(h);

	if (err == ENOENT && fd_matches && !md_try_restore_epoll_registration(h, &err))
		return 0;

	md_reset_handler_tracking(h);

	if ((err == ENOENT || err == EBADF) && !fd_matches) {
		triton_log_error("md:epoll_ctl: fd %d no longer refers to the registered object", fd);
		return -1;
	}

	if (err == EBADF)
		md_fatal_epoll_ctl_error(fd, err);

	return md_handle_epoll_ctl_error(fd, err);
}

static int md_recover_rearm_tracking(struct _triton_md_handler_t *h, int err)
{
	int fd = h && h->ud ? h->ud->fd : -1;
	int fd_matches = md_handler_fd_matches_cookie(h);

	if (err == ENOENT && fd_matches && !md_try_restore_epoll_registration(h, &err))
		return 0;

	if ((err == ENOENT || err == EBADF) && !fd_matches) {
		md_reset_handler_tracking(h);
		triton_log_error("md:epoll_ctl: fd %d already detached or replaced: %s",
				 fd, strerror(err));
		return 0;
	}

	md_reset_handler_tracking(h);
	if (err == EBADF)
		md_fatal_epoll_ctl_error(fd, err);

	return md_handle_epoll_ctl_error(fd, err);
}

int md_prepare_pending_handler(struct _triton_md_handler_t *h)
{
	int fd;

	if (!h || !h->ud)
		return 0;

	if (md_handler_fd_matches_cookie(h))
		return 1;

	fd = h->ud->fd;
	md_reset_handler_tracking(h);
	triton_log_error("md:pending: fd %d no longer refers to the registered object", fd);
	return 0;
}

static int create_internal_epoll_fd(void)
{
	int fd;
	int high_fd;

	fd = epoll_create(1);
	if (fd < 0) {
		perror("md:epoll_create");
		return -1;
	}

	if (fcntl(fd, F_SETFD, FD_CLOEXEC))
		triton_log_error("md: failed to set epoll fd close-on-exec: %s", strerror(errno));

#ifdef F_DUPFD_CLOEXEC
	high_fd = fcntl(fd, F_DUPFD_CLOEXEC, 1024);
#else
	high_fd = fcntl(fd, F_DUPFD, 1024);
#endif
	if (high_fd >= 0) {
		triton_close_fd(fd, "md:create-internal-epoll");
		fd = high_fd;
		if (fcntl(fd, F_SETFD, FD_CLOEXEC))
			triton_log_error("md: failed to set high epoll fd close-on-exec: %s", strerror(errno));
	} else if (errno != EINVAL && errno != EMFILE) {
		triton_log_error("md: failed to move epoll fd to high range: %s", strerror(errno));
	}

	triton_log_error("md: internal epoll fd=%d created", fd);
	return fd;
}

int md_init(void)
{
	epoll_fd = create_internal_epoll_fd();
	if (epoll_fd < 0)
		return -1;

	epoll_events = malloc(max_events * sizeof(struct epoll_event));
	if (!epoll_events) {
		fprintf(stderr,"md:cann't allocate memory\n");
		triton_close_fd(epoll_fd, "md_init:malloc_failed");
		epoll_fd = -1;
		return -1;
	}

	md_pool = mempool_create(sizeof(struct _triton_md_handler_t));

	return 0;
}
void md_run(void)
{
	int err = pthread_create(&md_thr, NULL, md_thread, NULL);

	if (err) {
		triton_fatal_log(__FILE__, __LINE__, "md:pthread_create: %s", strerror(err));
		_exit(-1);
	}
}

void md_terminate(void)
{
	pthread_cancel(md_thr);
	pthread_join(md_thr, NULL);
}

int md_is_internal_fd(int fd)
{
	return fd >= 0 && fd == epoll_fd;
}

static void *md_thread(void *arg)
{
	int i,n,r;
	struct _triton_md_handler_t *h;
	sigset_t set;

	sigfillset(&set);
	sigdelset(&set, SIGKILL);
	sigdelset(&set, SIGSTOP);
	pthread_sigmask(SIG_BLOCK, &set, NULL);

	while(1) {
		/* 诊断：epoll_wait 前检查内部 epoll fd 是否仍有效 */
		int fdflags = fcntl(epoll_fd, F_GETFD);
		if (fdflags < 0) {
			int saved_errno = errno;
			char link_path[64], link_target[256];
			snprintf(link_path, sizeof(link_path), "/proc/self/fd/%d", epoll_fd);
			ssize_t ln = readlink(link_path, link_target, sizeof(link_target) - 1);
			if (ln < 0) {
				link_target[0] = '?';
				link_target[1] = '\0';
			} else {
				link_target[ln] = '\0';
			}
			triton_fatal_log(__FILE__, __LINE__,
				"md: pre-epoll_wait check: fcntl(%d, F_GETFD)=%d errno=%d:%s link=%s",
				epoll_fd, fdflags, saved_errno, strerror(saved_errno), link_target);
			_exit(-1);
		}
		n = epoll_wait(epoll_fd, epoll_events, max_events, -1);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			triton_fatal_log(__FILE__, __LINE__, "md:epoll_wait(fd=%d): %s",
				epoll_fd, strerror(errno));
			_exit(-1);
		}

		for(i = 0; i < n; i++) {
			h = (struct _triton_md_handler_t *)epoll_events[i].data.ptr;
			if (!h->ud)
				continue;
			spin_lock(&h->ctx->lock);
			if (h->ud) {
				h->trig_epoll_events |= epoll_events[i].events;
				if (!h->pending) {
					list_add_tail(&h->entry2, &h->ctx->pending_handlers);
					h->pending = 1;
					triton_stat_md_handler_pending_inc();
					r = triton_queue_ctx(h->ctx);
				} else
					r = 0;
			} else
				r = 0;
			spin_unlock(&h->ctx->lock);
			if (r)
				triton_thread_wakeup(h->ctx->thread);
		}

		while (!list_empty(&freed_list2)) {
			h = list_entry(freed_list2.next, typeof(*h), entry);
			list_del(&h->entry);
			triton_context_release(h->ctx);
			mempool_free(h);
		}

		pthread_mutex_lock(&freed_list_lock);
		list_splice_init(&freed_list, &freed_list2);
		pthread_mutex_unlock(&freed_list_lock);
	}

	return NULL;
}

void __export triton_md_register_handler(struct triton_context_t *ctx, struct triton_md_handler_t *ud)
{
	struct _triton_md_handler_t *h = mempool_alloc(md_pool);
	memset(h, 0, sizeof(*h));
	h->ud = ud;
	md_sync_handler_fd_cookie(h);
	h->epoll_event.data.ptr = h;
	if (ctx)
		h->ctx = (struct _triton_context_t *)ctx->tpd;
	else
		h->ctx = (struct _triton_context_t *)default_ctx.tpd;
	__sync_add_and_fetch(&h->ctx->refs, 1);
	ud->tpd = h;
	spin_lock(&h->ctx->lock);
	list_add_tail(&h->entry, &h->ctx->handlers);
	spin_unlock(&h->ctx->lock);

	triton_stat_md_handler_count_inc();
}

void __export triton_md_unregister_handler(struct triton_md_handler_t *ud, int c)
{
	struct _triton_md_handler_t *h = (struct _triton_md_handler_t *)ud->tpd;

	triton_md_disable_handler(ud, MD_MODE_READ | MD_MODE_WRITE);

	if (c) {
		triton_close_fd(ud->fd, "md:unregister-handler");
		ud->fd = -1;
	}

	md_invalidate_handler_fd_cookie(h);

	spin_lock(&h->ctx->lock);
	h->ud = NULL;
	list_del(&h->entry);
	if (h->pending) {
		list_del(&h->entry2);
		triton_stat_md_handler_pending_dec();
	}
	spin_unlock(&h->ctx->lock);

	pthread_mutex_lock(&freed_list_lock);
	list_add_tail(&h->entry, &freed_list);
	pthread_mutex_unlock(&freed_list_lock);

	ud->tpd = NULL;

	triton_stat_md_handler_count_dec();
}

int __export triton_md_enable_handler(struct triton_md_handler_t *ud, int mode)
{
	struct _triton_md_handler_t *h = (struct _triton_md_handler_t *)ud->tpd;
	int r;
	int events = h->epoll_event.events;

	if (mode & MD_MODE_READ)
		h->epoll_event.events |= EPOLLIN;
	if (mode & MD_MODE_WRITE)
		h->epoll_event.events |= EPOLLOUT;

	if (h->trig_level)
		h->epoll_event.events |= EPOLLONESHOT;
	else
		h->epoll_event.events |= EPOLLET;

	if (events == h->epoll_event.events)
		return 0;

	if (events) {
		if (h->armed) {
			if (!md_handler_fd_matches_cookie(h))
				return md_recover_handler_tracking(h, EBADF);
			r = epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event);
		} else {
			h->mod = 1;
			r = 0;
		}
	} else {
		int fd = h->ud->fd;

		if (md_sync_handler_fd_cookie(h))
			return -1;
		r = epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &h->epoll_event);
		if (!r && !md_handler_fd_matches_cookie(h)) {
			epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
			return md_recover_handler_tracking(h, EBADF);
		}
	}

	if (r) {
		return md_recover_handler_tracking(h, errno);
	}

	return r;
}

int __export triton_md_disable_handler(struct triton_md_handler_t *ud,int mode)
{
	struct _triton_md_handler_t *h = (struct _triton_md_handler_t *)ud->tpd;
	int r = 0;
	int events = h->epoll_event.events;

	if (!h->epoll_event.events)
		return 0;

	if (mode & MD_MODE_READ)
		h->epoll_event.events &= ~EPOLLIN;
	if (mode & MD_MODE_WRITE)
		h->epoll_event.events &= ~EPOLLOUT;

	if (!(h->epoll_event.events & (EPOLLIN | EPOLLOUT)))
		h->epoll_event.events = 0;

	if (events == h->epoll_event.events)
		return 0;

	if (h->epoll_event.events) {
		if (h->armed) {
			if (!md_handler_fd_matches_cookie(h))
				return md_recover_handler_tracking(h, EBADF);
			r = epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event);
		} else {
			h->mod = 1;
			r = 0;
		}
	} else {
		if (!md_handler_fd_matches_cookie(h))
			return md_recover_handler_tracking(h, EBADF);
		h->mod = 0;
		r = epoll_ctl(epoll_fd, EPOLL_CTL_DEL, h->ud->fd, NULL);
	}

	if (r) {
		return md_recover_handler_tracking(h, errno);
	}

	return r;
}

void __export triton_md_set_trig(struct triton_md_handler_t *ud, int mode)
{
	struct _triton_md_handler_t *h = (struct _triton_md_handler_t *)ud->tpd;
	h->trig_level = mode;
}

void md_rearm(struct _triton_md_handler_t *h)
{
	if (h->mod) {
		if (!md_handler_fd_matches_cookie(h)) {
			md_recover_rearm_tracking(h, EBADF);
			if (!h->epoll_event.events)
				return;
		}

		if (epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event)) {
			int err = errno;

			md_recover_rearm_tracking(h, err);
			if (!h->epoll_event.events)
				return;
		}
		h->mod = 0;
	}

	h->armed = 1;
}
