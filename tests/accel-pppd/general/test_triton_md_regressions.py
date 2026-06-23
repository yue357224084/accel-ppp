from pathlib import Path
import re


REPO_ROOT = Path(__file__).resolve().parents[3]


def _read_repo_file(*parts: str) -> str:
    return (REPO_ROOT.joinpath(*parts)).read_text(encoding="utf-8")


def _function_body(source: str, signature: str) -> str:
    pattern = re.compile(
        rf"{re.escape(signature)}\s*\{{(?P<body>.*?)^\}}",
        re.MULTILINE | re.DOTALL,
    )
    match = pattern.search(source)
    assert match, f"failed to locate function body for {signature}"
    return match.group("body")


def test_triton_md_tracks_fd_identity_for_recovery():
    source = _read_repo_file("accel-pppd", "triton", "md.c")
    private_header = _read_repo_file("accel-pppd", "triton", "triton_p.h")
    enable_body = _function_body(
        source,
        "int __export triton_md_enable_handler(struct triton_md_handler_t *ud, int mode)",
    )
    restore_helper = _function_body(
        source,
        "static int md_try_restore_epoll_registration(struct _triton_md_handler_t *h, int *err)",
    )
    sync_helper = _function_body(
        source,
        "static int md_sync_handler_fd_cookie(struct _triton_md_handler_t *h)",
    )
    match_helper = _function_body(
        source,
        "static int md_handler_fd_matches_cookie(struct _triton_md_handler_t *h)",
    )

    assert "dev_t fd_dev;" in private_header
    assert "ino_t fd_ino;" in private_header
    assert "unsigned int fd_cookie_valid:1;" in private_header
    assert "struct stat st;" in sync_helper
    assert "fstat(h->ud->fd, &st)" in sync_helper
    assert "h->fd_cookie_valid = 1;" in sync_helper
    assert "!h->fd_cookie_valid" in match_helper
    assert "st.st_dev == h->fd_dev" in match_helper
    assert "st.st_ino == h->fd_ino" in match_helper
    assert "md_sync_handler_fd_cookie(h)" in enable_body
    assert "if (!md_handler_fd_matches_cookie(h))" in restore_helper
    assert re.search(
        r"if \(!epoll_ctl\(epoll_fd, EPOLL_CTL_MOD, fd, &h->epoll_event\)\) \{"
        r".*?if \(!md_handler_fd_matches_cookie\(h\)\) \{"
        r".*?epoll_ctl\(epoll_fd, EPOLL_CTL_DEL, fd, NULL\);"
        r".*?\*err = EBADF;"
        r".*?return -1;"
        r".*?\}"
        r".*?return 0;",
        restore_helper,
        re.DOTALL,
    )


def test_md_pending_handler_and_rearm_refuse_reused_fd():
    source = _read_repo_file("accel-pppd", "triton", "md.c")
    triton_source = _read_repo_file("accel-pppd", "triton", "triton.c")
    body = _function_body(source, "void md_rearm(struct _triton_md_handler_t *h)")
    reset_helper = _function_body(
        source,
        "static void md_reset_handler_tracking(struct _triton_md_handler_t *h)",
    )
    pending_helper = _function_body(
        source,
        "int md_prepare_pending_handler(struct _triton_md_handler_t *h)",
    )
    rearm_recovery = _function_body(
        source,
        "static int md_recover_rearm_tracking(struct _triton_md_handler_t *h, int err)",
    )
    ctx_thread_body = _function_body(triton_source, "static void ctx_thread(struct _triton_context_t *ctx)")

    assert "h->epoll_event.events = 0;" in reset_helper
    assert "h->mod = 0;" in reset_helper
    assert "h->armed = 0;" in reset_helper
    assert "md_invalidate_handler_fd_cookie(h);" in reset_helper
    assert "md_handler_fd_matches_cookie(h)" in pending_helper
    assert "registered object" in pending_helper
    assert "md_reset_handler_tracking(h);" in pending_helper
    assert "int fd_matches = md_handler_fd_matches_cookie(h);" in rearm_recovery
    assert "if ((err == ENOENT || err == EBADF) && !fd_matches)" in rearm_recovery
    assert "md_reset_handler_tracking(h);" in rearm_recovery
    assert "fd %d already detached or replaced" in rearm_recovery
    assert "md_recover_rearm_tracking(h, err);" in body
    assert "if (!h->epoll_event.events)" in body
    assert "h->armed = 1;" in body
    assert "if (!md_prepare_pending_handler(h))" in ctx_thread_body


def test_md_fatals_on_epoll_ebadf_when_handler_fd_still_matches():
    source = _read_repo_file("accel-pppd", "triton", "md.c")
    recovery_body = _function_body(
        source,
        "static int md_recover_handler_tracking(struct _triton_md_handler_t *h, int err)",
    )
    rearm_body = _function_body(
        source,
        "static int md_recover_rearm_tracking(struct _triton_md_handler_t *h, int err)",
    )
    fatal_helper = _function_body(
        source,
        "static void md_fatal_epoll_ctl_error(int fd, int err)",
    )

    assert "md_fatal_epoll_ctl_error(fd, err);" in recovery_body
    assert "md_fatal_epoll_ctl_error(fd, err);" in rearm_body
    assert "md:epoll_ctl(epoll_fd=%d, fd=%d)" in fatal_helper
    assert "abort();" in fatal_helper


def test_diagnostic_service_runs_accel_pppd_in_foreground():
    service = _read_repo_file("contrib", "accel-ppp.service.diagnostic")

    assert "[Service]" in service
    assert "Type=simple" in service
    assert (
        "ExecStart=/usr/sbin/accel-pppd -p /var/run/accel-pppd.pid -c /etc/accel-ppp.conf"
        in service
    )
    assert "ExecStart=/usr/sbin/accel-pppd -d " not in service
    assert "StandardOutput=append:/var/log/accel-ppp/service.log" in service
    assert "StandardError=append:/var/log/accel-ppp/service-error.log" in service


def test_triton_fatal_log_uses_cached_error_path():
    source = _read_repo_file("accel-pppd", "triton", "log.c")
    init_body = _function_body(source, "int log_init(void)")
    fatal_body = _function_body(
        source,
        "void triton_fatal_log(const char *file, int line, const char *fmt, ...)",
    )

    assert "static char f_error_path[" in source
    assert 'snprintf(f_error_path, sizeof(f_error_path), "%s", log_error);' in init_body
    assert 'conf_get_opt("core","log-error")' not in fatal_body
    assert "write_fatal_direct(f_error_path[0] ? f_error_path : NULL" in fatal_body


def test_l2tp_retransmit_timeout_counts_blocked_attempts():
    source = _read_repo_file("accel-pppd", "ctrl", "l2tp", "l2tp.c")
    advance_body = _function_body(
        source,
        "static int l2tp_retransmit_advance(struct l2tp_conn_t *conn)",
    )
    retransmit_body = _function_body(
        source,
        "static int l2tp_retransmit_head(struct l2tp_conn_t *conn, int count_attempt)",
    )
    rtimeout_body = _function_body(
        source,
        "static void l2tp_rtimeout(struct triton_timer_t *tm)",
    )

    assert "L2TP_XMIT_BLOCKED" in source
    assert "++conn->retransmit;" in advance_body
    assert "conn->rtimeout_timer.period *= 2;" in advance_body
    assert "if (count_attempt && l2tp_retransmit_advance(conn) < 0)" in retransmit_body
    assert "return L2TP_XMIT_BLOCKED;" in retransmit_body
    assert "res = l2tp_retransmit_head(conn, 1);" in rtimeout_body


def test_l2tp_write_paths_handle_blocked_state_explicitly():
    source = _read_repo_file("accel-pppd", "ctrl", "l2tp", "l2tp.c")
    zlb_body = _function_body(source, "static int l2tp_send_ZLB(struct l2tp_conn_t *conn)")
    push_body = _function_body(
        source,
        "static int l2tp_tunnel_push_sendqueue(struct l2tp_conn_t *conn)",
    )
    write_body = _function_body(
        source,
        "static int l2tp_conn_write(struct triton_md_handler_t *h)",
    )
    read_body = _function_body(
        source,
        "static int l2tp_conn_read(struct triton_md_handler_t *h)",
    )

    assert "return send_blocked ? L2TP_XMIT_BLOCKED : L2TP_XMIT_IDLE;" in push_body
    assert "return L2TP_XMIT_BLOCKED;" in zlb_body
    assert "res == L2TP_XMIT_BLOCKED" in write_body
    assert "triton_md_enable_handler(&conn->hnd, MD_MODE_WRITE);" in write_body
    assert "res == L2TP_XMIT_BLOCKED" in read_body
    assert "triton_md_enable_handler(&conn->hnd, MD_MODE_WRITE);" in read_body


def test_l2tp_send_again_documents_packet_retry_lifetime():
    source = _read_repo_file("accel-pppd", "ctrl", "l2tp", "packet.c")

    assert "Queue-backed control packets stay enqueued for a later" in source
    assert "retry. One-shot packets such as ZLB are rebuilt by" in source


def test_internal_epoll_fd_close_guard_covers_ppp_and_l2tp_close_paths():
    triton_header = _read_repo_file("accel-pppd", "triton", "triton.h")
    triton_source = _read_repo_file("accel-pppd", "triton", "triton.c")
    md_source = _read_repo_file("accel-pppd", "triton", "md.c")
    timer_source = _read_repo_file("accel-pppd", "triton", "timer.c")
    ppp_source = _read_repo_file("accel-pppd", "ppp", "ppp.c")
    l2tp_source = _read_repo_file("accel-pppd", "ctrl", "l2tp", "l2tp.c")

    assert "int triton_close_fd(int fd, const char *where);" in triton_header
    assert "int __export triton_close_fd(int fd, const char *where)" in triton_source
    assert "md_is_internal_fd(fd) || timer_is_internal_fd(fd)" in triton_source
    assert "triton: refusing to close internal fd=%d at %s" in triton_source
    assert "md: refusing to close internal epoll fd" not in md_source
    assert "timer: refusing to close internal epoll fd" not in timer_source
    assert 'ppp_close_fd(&ppp->fd, "ppp:destroy-channel-pppox")' in ppp_source
    assert 'triton_close_fd(fd, "ppp:unit-cache-trim")' in ppp_source
    assert 'l2tp_close_data_fd(&sess->ppp.fd, "l2tp:session-destroy")' in l2tp_source
    assert 'l2tp_close_data_fd(&sess->ppp.fd, "l2tp:session-start-error")' in l2tp_source
    assert 'triton_close_fd(fd, "l2tp:module-probe")' in l2tp_source
