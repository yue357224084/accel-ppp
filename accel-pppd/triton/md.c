#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <sys/epoll.h>
#include <signal.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>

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
		close(fd);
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
		close(epoll_fd);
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

	if (c && ud->fd == epoll_fd) {
		triton_fatal_log(__FILE__, __LINE__,
			"md: refusing to close internal epoll fd=%d from handler=%p",
			ud->fd, ud);
		_exit(-1);
	}

	triton_md_disable_handler(ud, MD_MODE_READ | MD_MODE_WRITE);

	if (c) {
		close(ud->fd);
		ud->fd = -1;
	}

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
		if (h->armed)
			r = epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event);
		else {
			h->mod = 1;
			r = 0;
		}
	} else
		r = epoll_ctl(epoll_fd, EPOLL_CTL_ADD, h->ud->fd, &h->epoll_event);

	if (r) {
		int err = errno;

		if (err == EBADF || err == ENOENT) {
			triton_log_error("md:epoll_ctl: fd %d already detached: %s",
					 ud->fd, strerror(err));
			return 0;
		}

		triton_log_error("md:epoll_ctl: %s", strerror(err));
		abort();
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
		if (h->armed)
			r = epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event);
		else {
			h->mod = 1;
			r = 0;
		}
	} else {
		h->mod = 0;
		r = epoll_ctl(epoll_fd, EPOLL_CTL_DEL, h->ud->fd, NULL);
	}

	if (r) {
		triton_log_error("md:epoll_ctl: %s",strerror(errno));
		abort();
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
		epoll_ctl(epoll_fd, EPOLL_CTL_MOD, h->ud->fd, &h->epoll_event);
		h->mod = 0;
	}

	h->armed = 1;
}
