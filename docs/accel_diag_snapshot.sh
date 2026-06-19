#!/usr/bin/env bash
set -u

# 用途：
#   在 L2TP/accel-ppp 故障窗口快速抓取关键证据，避免人工逐条敲命令错过现场。
#
# 用法：
#   bash accel_diag_snapshot.sh
#   bash accel_diag_snapshot.sh /var/log/accel-ppp/diag
#
# 可选环境变量：
#   ACCEL_LOG_PATH=/var/log/accel-ppp/accel-ppp.log
#   ACCEL_SERVICE=accel-ppp
#   ACCEL_LOCAL_IP=122.246.5.130

BASE_DIR="${1:-/var/log/accel-ppp/diag}"
ACCEL_LOG_PATH="${ACCEL_LOG_PATH:-/var/log/accel-ppp/accel-ppp.log}"
ACCEL_SERVICE="${ACCEL_SERVICE:-accel-ppp}"
ACCEL_LOCAL_IP="${ACCEL_LOCAL_IP:-122.246.5.130}"
TS="$(date +%Y%m%d-%H%M%S)"
OUT_DIR="${BASE_DIR}/diag-${TS}"
TAR_PATH="${OUT_DIR}.tar.gz"

mkdir -p "${OUT_DIR}" || {
  echo "创建输出目录失败: ${OUT_DIR}" >&2
  exit 1
}

run_cmd() {
  local name="$1"
  shift
  {
    echo "### time: $(date '+%F %T %Z')"
    echo "### cmd : $*"
    echo
    "$@"
  } > "${OUT_DIR}/${name}.txt" 2>&1
}

run_shell() {
  local name="$1"
  local cmd="$2"
  {
    echo "### time: $(date '+%F %T %Z')"
    echo "### shell: ${cmd}"
    echo
    bash -lc "${cmd}"
  } > "${OUT_DIR}/${name}.txt" 2>&1
}

maybe_run() {
  local name="$1"
  shift
  if command -v "$1" >/dev/null 2>&1; then
    run_cmd "${name}" "$@"
  else
    echo "命令不存在: $1" > "${OUT_DIR}/${name}.txt"
  fi
}

{
  echo "snapshot_time=$(date '+%F %T %Z')"
  echo "host=$(hostname)"
  echo "kernel=$(uname -r)"
  echo "service=${ACCEL_SERVICE}"
  echo "accel_log=${ACCEL_LOG_PATH}"
  echo "accel_local_ip=${ACCEL_LOCAL_IP}"
  echo "output_dir=${OUT_DIR}"
} > "${OUT_DIR}/summary.txt"

run_cmd time_date date
run_cmd time_uptime uptime
run_cmd uname uname -a
run_cmd systemctl_status systemctl status "${ACCEL_SERVICE}" --no-pager -l
run_cmd ps_accel ps -ef
run_shell ps_accel_filtered "ps -ef | grep -E '[a]ccel-pppd|[s]trongswan|[c]haron|[x]l2tp|[p]ppd'"

run_cmd proc_net_snmp cat /proc/net/snmp
run_cmd proc_net_netstat cat /proc/net/netstat
run_cmd proc_softirqs cat /proc/softirqs
run_cmd proc_interrupts cat /proc/interrupts
run_cmd proc_meminfo cat /proc/meminfo
run_cmd dmesg_tail dmesg -T

run_shell sysctl_focus "sysctl -a 2>/dev/null | egrep 'net.core.(rmem|wmem)|net.ipv4.udp_|net.netfilter.nf_conntrack_(udp|max|buckets)|net.core.netdev_max_backlog|net.core.somaxconn'"

run_cmd ss_udp_all ss -u -a -n -m -p
run_shell ss_1701 "ss -u -a -n -m -p | egrep -A2 ':1701\\b|:500\\b|:4500\\b'"
run_shell ss_lunp "ss -lunp | egrep ':1701\\b|:500\\b|:4500\\b'"
run_shell ip_link "ip -s link"
run_shell ip_addr "ip addr"
run_shell ip_route "ip route"

run_cmd iptables_filter iptables -L -n -v --line-numbers
run_cmd iptables_mangle iptables -t mangle -L -n -v --line-numbers
run_cmd iptables_raw iptables -t raw -L -n -v --line-numbers
run_cmd iptables_nat iptables -t nat -L -n -v --line-numbers
run_shell iptables_1701 "iptables -L -n -v --line-numbers | grep 1701"

maybe_run accel_sessions accel-cmd show sessions
maybe_run journal_tail journalctl -u "${ACCEL_SERVICE}" -n 600 --no-pager

if [ -f "${ACCEL_LOG_PATH}" ]; then
  run_cmd accel_log_tail tail -n 800 "${ACCEL_LOG_PATH}"
  run_shell accel_log_keygrep "grep -E 'no acknowledgement from peer|deleting tunnel|data channel closed|new tunnel|SCCRQ|SO_RCVBUF|SO_SNDBUF|invalid udp-|out of range|authentication succeeded|authentication failed' '${ACCEL_LOG_PATH}' | tail -n 400"
else
  echo "日志文件不存在: ${ACCEL_LOG_PATH}" > "${OUT_DIR}/accel_log_tail.txt"
fi

maybe_run top_once top -b -n 1
maybe_run sar_udp sar -n UDP 1 3
maybe_run sar_dev sar -n DEV 1 3
maybe_run mpstat_all mpstat -P ALL 1 3

if command -v tcpdump >/dev/null 2>&1; then
  {
    echo "tcpdump 可用，但本脚本默认不抓包。"
    echo "建议故障复现期单独执行："
    echo "timeout 30 tcpdump -ni any udp port 1701 -s 160 -w ${OUT_DIR}/l2tp-1701.pcap"
  } > "${OUT_DIR}/tcpdump_hint.txt"
else
  echo "tcpdump 不存在，跳过抓包提示。" > "${OUT_DIR}/tcpdump_hint.txt"
fi

tar -czf "${TAR_PATH}" -C "${BASE_DIR}" "$(basename "${OUT_DIR}")" >/dev/null 2>&1 || true

{
  echo
  echo "archive=${TAR_PATH}"
  echo "done_time=$(date '+%F %T %Z')"
} >> "${OUT_DIR}/summary.txt"

echo "诊断快照已保存到: ${OUT_DIR}"
echo "压缩包: ${TAR_PATH}"
