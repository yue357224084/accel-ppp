#!/usr/bin/env bash
set -u

# 用途：
#   常驻轮询 accel/L2TP 故障特征，一旦触发就自动执行 accel_diag_snapshot.sh 抓现场。
#
# 用法：
#   bash accel_diag_monitor.sh
#   bash accel_diag_monitor.sh /var/log/accel-ppp/diag
#
# 推荐后台运行：
#   nohup bash /root/accel_diag_monitor.sh /var/log/accel-ppp/diag \
#     >/var/log/accel-ppp/diag/monitor.stdout 2>&1 &
#
# 可选环境变量：
#   SNAPSHOT_SCRIPT=/root/accel_diag_snapshot.sh
#   ACCEL_LOG_PATH=/var/log/accel-ppp/accel-ppp.log
#   ACCEL_SERVICE=accel-ppp
#   CHECK_INTERVAL=10
#   COOLDOWN=120
#   UDP_ERR_DELTA_TRIGGER=200
#   LOG_SCAN_LINES=200

BASE_DIR="${1:-/var/log/accel-ppp/diag}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
SNAPSHOT_SCRIPT="${SNAPSHOT_SCRIPT:-${SCRIPT_DIR}/accel_diag_snapshot.sh}"
ACCEL_LOG_PATH="${ACCEL_LOG_PATH:-/var/log/accel-ppp/accel-ppp.log}"
ACCEL_SERVICE="${ACCEL_SERVICE:-accel-ppp}"
CHECK_INTERVAL="${CHECK_INTERVAL:-10}"
COOLDOWN="${COOLDOWN:-120}"
UDP_ERR_DELTA_TRIGGER="${UDP_ERR_DELTA_TRIGGER:-200}"
LOG_SCAN_LINES="${LOG_SCAN_LINES:-200}"
STATE_DIR="${BASE_DIR}/monitor-state"
MONITOR_LOG="${STATE_DIR}/monitor.log"
LAST_SNAPSHOT_FILE="${STATE_DIR}/last_snapshot_epoch"
LAST_LOG_HASH_FILE="${STATE_DIR}/last_log_hash"

mkdir -p "${STATE_DIR}" || {
  echo "创建监控状态目录失败: ${STATE_DIR}" >&2
  exit 1
}

touch "${MONITOR_LOG}"

log() {
  local msg="$1"
  printf '[%s] %s\n' "$(date '+%F %T %Z')" "${msg}" | tee -a "${MONITOR_LOG}"
}

read_udp_counters() {
  awk '
    $1 == "Udp:" {
      if (++n == 2) {
        printf "%s %s\n", $4, $6;
        exit;
      }
    }
  ' /proc/net/snmp
}

recent_log_signature() {
  if [ ! -f "${ACCEL_LOG_PATH}" ]; then
    echo "missing"
    return
  fi

  tail -n "${LOG_SCAN_LINES}" "${ACCEL_LOG_PATH}" 2>/dev/null | \
    grep -E 'no acknowledgement from peer|deleting tunnel|data channel closed|new tunnel|SCCRQ|out of range|invalid udp-' | \
    tail -n 50 | cksum | awk '{print $1 ":" $2}'
}

should_snapshot() {
  local now="$1"
  if [ ! -f "${LAST_SNAPSHOT_FILE}" ]; then
    return 0
  fi

  local last
  last="$(cat "${LAST_SNAPSHOT_FILE}" 2>/dev/null)"
  [ -z "${last}" ] && return 0

  if [ $((now - last)) -lt "${COOLDOWN}" ]; then
    return 1
  fi
  return 0
}

trigger_snapshot() {
  local reason="$1"
  local now
  now="$(date +%s)"

  if ! should_snapshot "${now}"; then
    log "触发原因=${reason}，但仍处于冷却期 ${COOLDOWN}s，跳过本次抓取"
    return
  fi

  if [ ! -x "${SNAPSHOT_SCRIPT}" ] && [ ! -f "${SNAPSHOT_SCRIPT}" ]; then
    log "快照脚本不存在: ${SNAPSHOT_SCRIPT}"
    return
  fi

  log "触发快照，原因=${reason}"
  bash "${SNAPSHOT_SCRIPT}" "${BASE_DIR}" >> "${MONITOR_LOG}" 2>&1
  echo "${now}" > "${LAST_SNAPSHOT_FILE}"
}

prev_inerrors=0
prev_rcvbuf=0
initialized=0

log "监控启动: base_dir=${BASE_DIR}, snapshot_script=${SNAPSHOT_SCRIPT}, interval=${CHECK_INTERVAL}s, cooldown=${COOLDOWN}s, udp_err_delta_trigger=${UDP_ERR_DELTA_TRIGGER}"

initial_log_sig="$(recent_log_signature)"
if [ "${initial_log_sig}" != "missing" ] && [ -n "${initial_log_sig}" ]; then
  echo "${initial_log_sig}" > "${LAST_LOG_HASH_FILE}"
  log "初始化日志签名: ${initial_log_sig}"
fi

while true; do
  now="$(date +%s)"
  counters="$(read_udp_counters)"

  if [ -z "${counters}" ]; then
    log "读取 /proc/net/snmp 失败，${CHECK_INTERVAL}s 后重试"
    sleep "${CHECK_INTERVAL}"
    continue
  fi

  inerrors="$(echo "${counters}" | awk '{print $1}')"
  rcvbuf="$(echo "${counters}" | awk '{print $2}')"

  if [ "${initialized}" -eq 0 ]; then
    prev_inerrors="${inerrors}"
    prev_rcvbuf="${rcvbuf}"
    initialized=1
    log "初始化计数: InErrors=${inerrors}, RcvbufErrors=${rcvbuf}"
  else
    delta_inerrors=$((inerrors - prev_inerrors))
    delta_rcvbuf=$((rcvbuf - prev_rcvbuf))

    log "轮询: InErrors=${inerrors}(+${delta_inerrors}), RcvbufErrors=${rcvbuf}(+${delta_rcvbuf})"

    if [ "${delta_inerrors}" -ge "${UDP_ERR_DELTA_TRIGGER}" ] || [ "${delta_rcvbuf}" -ge "${UDP_ERR_DELTA_TRIGGER}" ]; then
      trigger_snapshot "udp-errors delta_inerrors=${delta_inerrors}, delta_rcvbuf=${delta_rcvbuf}"
    fi

    prev_inerrors="${inerrors}"
    prev_rcvbuf="${rcvbuf}"
  fi

  log_sig="$(recent_log_signature)"
  last_log_sig="$(cat "${LAST_LOG_HASH_FILE}" 2>/dev/null || true)"

  if [ "${log_sig}" != "missing" ] && [ -n "${log_sig}" ] && [ "${log_sig}" != "${last_log_sig}" ]; then
    if tail -n "${LOG_SCAN_LINES}" "${ACCEL_LOG_PATH}" 2>/dev/null | \
      grep -Eq 'no acknowledgement from peer|deleting tunnel|data channel closed'; then
      trigger_snapshot "accel-log signature changed"
    fi
    echo "${log_sig}" > "${LAST_LOG_HASH_FILE}"
  fi

  sleep "${CHECK_INTERVAL}"
done
