#!/usr/bin/bash
set -e

echo "=============================="
echo " L2TP/IPSec/PPTP WG VPN Server"
echo "=============================="

# 启动开关：默认同时启动 WireGuard、PPP、3proxy
WG="${WG:-1}"
PPP="${PPP:-1}"
PROXY="${PROXY:-1}"
WG_REGEN="${WG_REGEN:-0}"

WG_IFACE="${WG_IFACE:-wg0}"
WG_DIR="/etc/wireguard"
WG_CONF="${WG_DIR}/${WG_IFACE}.conf"
VPN_DIR="/opt/ppp"
SS5_CFG="${SS5_CFG:-${VPN_DIR}/ss5.cfg}"
SS5_BIN="${SS5_BIN:-/usr/local/bin/3proxy}"

is_true() {
    case "${1:-}" in
        1|true|TRUE|yes|YES|on|ON) return 0 ;;
        *) return 1 ;;
    esac
}

write_file() {
    local path="$1"
    local content="$2"

    umask 077
    printf '%s' "${content}" > "${path}"
}

write_file_if_missing() {
    local path="$1"
    local content="$2"

    if [ -f "${path}" ]; then
        return 0
    fi

    write_file "${path}" "${content}"
}

ensure_wg_artifacts() {
    mkdir -p "${VPN_DIR}" "${WG_DIR}"
    chmod 700 "${VPN_DIR}" 2>/dev/null || true

    local server_priv="${VPN_DIR}/privatekey"
    local server_pub="${VPN_DIR}/publickey"
    local client_priv="${VPN_DIR}/node1_privatekey"
    local client_pub="${VPN_DIR}/node1_publickey"
    local server_conf="${VPN_DIR}/${WG_IFACE}.conf"

    if is_true "${WG_REGEN}"; then
        rm -f "${server_priv}" "${server_pub}" "${client_priv}" "${client_pub}" "${VPN_DIR}/node1.conf"
    fi

    if [ ! -f "${client_priv}" ]; then
        umask 077
        wg genkey > "${client_priv}"
    fi
    if [ ! -f "${client_pub}" ]; then
        umask 077
        cat "${client_priv}" | wg pubkey > "${client_pub}"
    fi

    local wg_server_addr="${WG_SERVER_ADDR:-10.10.201.1/24}"
    local wg_client_addr="${WG_CLIENT_ADDR:-10.10.201.2/32}"
    local wg_port="${WG_PORT:-51820}"
    local wg_dns="${WG_DNS:-114.114.114.114,223.6.6.6}"
    local wg_subnet="${WG_SUBNET:-10.10.201.0/24}"
    local client_allowed_ips="${WG_CLIENT_ALLOWED_IPS:-0.0.0.0/0}"

    local server_pubkey
    local client_pubkey
    client_pubkey="$(cat "${client_pub}")"

    if [ -f "${server_conf}" ]; then
        server_key="$(awk -F' *= *' '/^PrivateKey[[:space:]]*=/{print $2; exit}' "${server_conf}")"
        if [ -z "${server_key}" ] && [ -f "${server_priv}" ]; then
            server_key="$(cat "${server_priv}")"
        fi
        if [ -z "${server_key}" ]; then
            echo "[error] WireGuard 服务端配置已存在但未找到 PrivateKey"
            exit 1
        fi
        if [ ! -f "${server_pub}" ]; then
            umask 077
            printf '%s' "${server_key}" | wg pubkey > "${server_pub}"
        fi
        server_pubkey="$(cat "${server_pub}")"
    else
        # 仅首次启动生成服务端密钥与配置，避免覆盖手工配置。
        if [ ! -f "${server_priv}" ]; then
            umask 077
            wg genkey > "${server_priv}"
        fi
        if [ ! -f "${server_pub}" ]; then
            umask 077
            cat "${server_priv}" | wg pubkey > "${server_pub}"
        fi
        server_key="$(cat "${server_priv}")"
        server_pubkey="$(cat "${server_pub}")"

        # WireGuard 服务端配置：放在 /opt/ppp，并链接到 /etc/wireguard 供 wg-quick 使用。
        write_file "${server_conf}" "\
[Interface]
Address = ${wg_server_addr}
ListenPort = ${wg_port}
PrivateKey = ${server_key}
DNS = ${wg_dns}

PostUp = sysctl -w net.ipv4.ip_forward=1
PostUp = iptables -A FORWARD -i %i -j ACCEPT; iptables -A FORWARD -o %i -j ACCEPT; iptables -t nat -A POSTROUTING -s ${wg_subnet} ! -o %i -j MASQUERADE
PostDown = iptables -D FORWARD -i %i -j ACCEPT; iptables -D FORWARD -o %i -j ACCEPT; iptables -t nat -D POSTROUTING -s ${wg_subnet} ! -o %i -j MASQUERADE

[Peer]
PublicKey = ${client_pubkey}
AllowedIPs = ${wg_client_addr}
"
    fi

    ln -sf "${server_conf}" "${WG_CONF}"
    chmod 600 "${WG_CONF}" 2>/dev/null || true

    local endpoint="${WG_ENDPOINT:-${WAN_IP}:${wg_port}}"
    local client_key
    client_key="$(cat "${client_priv}")"

    # WireGuard 客户端配置：放在 /opt/ppp，方便宿主机直接读取分发。
    write_file_if_missing "${VPN_DIR}/node1.conf" "\
[Interface]
Address = ${wg_client_addr}
PrivateKey = ${client_key}
DNS = ${wg_dns}

[Peer]
PublicKey = ${server_pubkey}
Endpoint = ${endpoint}
AllowedIPs = ${client_allowed_ips}
PersistentKeepalive = 25
"
}

ensure_3proxy_config() {
    mkdir -p "${VPN_DIR}"
    write_file_if_missing "${VPN_DIR}/ss5_user.cfg" "users CHANGE_ME_PROXY_USER:CL:CHANGE_ME_PROXY_PASSWORD
"

    write_file_if_missing "${SS5_CFG}" "\
config ${SS5_CFG}
daemon
maxconn 10000
nscache 65536
stacksize 1024000
timeouts 1 5 300 60 180 1800 15 60

rotate 3
log /opt/log/ss5%Y%m%d.log D
logformat \"- +_L%t %E %U %C:%c %R:%r %O %I %D %h %T\"


## 自定义不需要认证的ip
#auth iponly strong
#allow * 115.60.191.124 * *
### 禁用内网访问


# 用户认证模式
# 限制ip重复登陆600秒
#authcache  ip,user,pass,limit 60
auth cache strong
include ${VPN_DIR}/ss5_user.cfg
monitor ${VPN_DIR}/ss5_user.cfg
auto -a -p11080
"
}

# 获取公网 IP
WAN_IP=${WAN_IP:-$(curl -s --connect-timeout 5 ip.sb || hostname -I | awk '{print $1}')}
echo "[init] 公网 IP: ${WAN_IP}"

# 替换配置中的 IP 占位符
sed -i "s/IP_ADDRESS/${WAN_IP}/g" /etc/ipsec.conf
cp $VPN_DIR/ipsec.secrets /etc/ipsec.secrets
mkdir -p "${VPN_DIR}/log"
ln -sfn "${VPN_DIR}/log" /opt/log

# 加载必要的内核模块
echo "[init] 加载内核模块..."
modprobe -q af_key 2>/dev/null || true
modprobe -q ah4 2>/dev/null || true
modprobe -q ipcomp 2>/dev/null || true
modprobe -q xfrm4_tunnel 2>/dev/null || true
modprobe -q xfrm_user 2>/dev/null || true
modprobe -q ppp_generic 2>/dev/null || true
modprobe -q ppp_async 2>/dev/null || true
modprobe -q ppp_mppe 2>/dev/null || true
modprobe -q nf_conntrack 2>/dev/null || true
modprobe -q wireguard 2>/dev/null || true

# 设置内核参数
echo "[init] 配置内核参数..."
sysctl -w net.ipv4.ip_forward=1 2>/dev/null || true
sysctl -w net.ipv4.conf.all.accept_redirects=0 2>/dev/null || true
sysctl -w net.ipv4.conf.all.send_redirects=0 2>/dev/null || true
sysctl -w net.ipv4.conf.default.accept_redirects=0 2>/dev/null || true
sysctl -w net.ipv4.conf.default.send_redirects=0 2>/dev/null || true

accel_pppd_pid=""
proxy_pid=""
cleanup() {
    set +e
    if [ -n "${accel_pppd_pid}" ]; then
        kill -TERM "${accel_pppd_pid}" 2>/dev/null || true
        wait "${accel_pppd_pid}" 2>/dev/null || true
    fi
    if [ -n "${proxy_pid}" ]; then
        kill -TERM "${proxy_pid}" 2>/dev/null || true
        wait "${proxy_pid}" 2>/dev/null || true
    fi
    if is_true "${WG}" && command -v wg-quick >/dev/null 2>&1; then
        wg-quick down "${WG_IFACE}" 2>/dev/null || true
    fi
    if is_true "${PPP}"; then
        ipsec stop 2>/dev/null || true
    fi
}
trap cleanup TERM INT EXIT

if is_true "${WG}"; then
    echo "[init] 准备 WireGuard 配置与密钥..."
    if ! command -v wg >/dev/null 2>&1; then
        echo "[error] 找不到 wg，请确认已安装 wireguard-tools"
        exit 1
    fi
    ensure_wg_artifacts

    echo "[init] 允许 WireGuard 端口..."
    iptables -C INPUT -p udp --dport "${WG_PORT:-51820}" -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p udp --dport "${WG_PORT:-51820}" -j ACCEPT

    echo "[init] 启动 WireGuard: ${WG_IFACE}"
    wg-quick up "${WG_IFACE}"
fi

if is_true "${PROXY}"; then
    echo "[init] 准备 3proxy 配置..."
    if [ ! -x "${SS5_BIN}" ]; then
        echo "[error] 找不到 3proxy 二进制：${SS5_BIN}"
        exit 1
    fi
    ensure_3proxy_config

    echo "[init] 允许 3proxy 端口..."
    iptables -C INPUT -p tcp --dport 1080 -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p tcp --dport 1080 -j ACCEPT

    echo "[init] 启动 3proxy..."
    "${SS5_BIN}" "${SS5_CFG}" &
    proxy_pid="$!"
fi

if is_true "${PPP}"; then
    # 确保 chap-secrets 文件存在（也可通过 volume 覆盖）
    if [ ! -f /opt/ppp/chap-secrets ]; then
        echo "# 用户名  服务器  密码  IP地址" > /opt/ppp/chap-secrets
        echo "# CHANGE_ME_USER  *  CHANGE_ME_PASSWORD  *" >> /opt/ppp/chap-secrets
        chmod 600 /opt/ppp/chap-secrets
    fi

    # 配置 iptables NAT（PPP 地址池）
    echo "[init] 配置 iptables NAT（PPP）..."
    iptables -t nat -C POSTROUTING -s 172.28.0.0/14 -o eth0 -j MASQUERADE 2>/dev/null || \
        iptables -t nat -A POSTROUTING -s 172.28.0.0/14 -j MASQUERADE

    # 允许 PPP/IPSec/PPTP 相关流量
    iptables -C INPUT -p udp --dport 500 -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p udp --dport 500 -j ACCEPT
    iptables -C INPUT -p udp --dport 4500 -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p udp --dport 4500 -j ACCEPT
    iptables -C INPUT -p udp --dport 1701 -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p udp --dport 1701 -j ACCEPT
    iptables -C INPUT -p tcp --dport 1723 -j ACCEPT 2>/dev/null || \
        iptables -A INPUT -p tcp --dport 1723 -j ACCEPT
    iptables -C FORWARD -s 172.28.0.0/14 -j ACCEPT 2>/dev/null || \
        iptables -A FORWARD -s 172.28.0.0/14 -j ACCEPT
    iptables -C FORWARD -d 172.28.0.0/14 -j ACCEPT 2>/dev/null || \
        iptables -A FORWARD -d 172.28.0.0/14 -j ACCEPT

    # 启动 strongswan
    echo "[init] 启动 strongswan..."
    ipsec start
    sleep 2

    # 检查 strongswan 状态
    if ipsec status >/dev/null 2>&1; then
        echo "[init] strongswan 启动成功"
    else
        echo "[error] strongswan 启动失败"
    fi

    # 启动 accel-ppp
    echo "[init] 启动 accel-ppp..."
    /usr/sbin/accel-pppd -c /etc/accel-ppp.conf -p /run/accel-ppp/accel-ppp.pid &
    accel_pppd_pid="$!"
    wait "${accel_pppd_pid}"
else
    echo "[init] PPP 服务未启用（PPP=${PPP}），保持前台运行..."
    if is_true "${PROXY}" && [ -n "${proxy_pid}" ]; then
        wait "${proxy_pid}"
    else
        while true; do
            sleep 3600
        done
    fi
fi
