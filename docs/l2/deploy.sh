#!/bin/bash
# L2TP VPN Docker 一键部署脚本

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

CONTAINER_NAME="l2tp-vpn"
IMAGE_NAME="l2tp-vpn:latest"

echo "=============================="
echo " L2TP/IPSec/PPTP VPN 部署"
echo "=============================="

# 初始化 chap-secrets
if [ ! -f chap-secrets ]; then
    echo "# 用户名  服务器  密码  IP地址" > chap-secrets
    echo "# CHANGE_ME_USER  *  CHANGE_ME_PASSWORD  *" >> chap-secrets
    chmod 600 chap-secrets
    echo "[info] 已创建示例 chap-secrets，请编辑添加用户"
fi

# 创建日志目录
mkdir -p log accel-log

# 检测公网 IP
WAN_IP=${WAN_IP:-$(curl -s --connect-timeout 5 ip.sb 2>/dev/null || echo "")}
if [ -n "$WAN_IP" ]; then
    echo "[info] 检测到公网 IP: $WAN_IP"
fi

# 停止并删除旧容器
if docker ps -a --format '{{.Names}}' | grep -q "^${CONTAINER_NAME}$"; then
    echo "[info] 停止旧容器..."
    docker stop "$CONTAINER_NAME" 2>/dev/null || true
    docker rm "$CONTAINER_NAME" 2>/dev/null || true
fi

# 构建镜像
echo "[1/2] 构建 Docker 镜像..."
docker build -t "$IMAGE_NAME" .

# 启动容器
echo "[2/2] 启动容器..."
docker run -d \
    --name "$CONTAINER_NAME" \
    --privileged \
    --network host \
    --restart unless-stopped \
    -e WAN_IP="${WAN_IP}" \
    -v "${SCRIPT_DIR}/chap-secrets:/opt/ppp/chap-secrets:rw" \
    -v "${SCRIPT_DIR}/ipsec.secrets:/etc/ipsec.secrets:rw" \
    -v "${SCRIPT_DIR}/log:/opt/log:rw" \
    -v "${SCRIPT_DIR}/accel-log:/var/log/accel-ppp:rw" \
    "$IMAGE_NAME"

echo ""
echo "=============================="
echo " 部署完成！"
echo "=============================="
echo ""
echo "用户管理: 编辑 ${SCRIPT_DIR}/chap-secrets"
echo "PSK密钥:  编辑 ${SCRIPT_DIR}/ipsec.secrets"
echo ""
echo "查看日志: docker logs -f $CONTAINER_NAME"
echo "查看会话: docker exec $CONTAINER_NAME accel-cmd -H 127.0.0.1 -p 3000 -P CHANGE_ME_CLI_PASSWORD show sessions"
echo "停止服务: docker stop $CONTAINER_NAME && docker rm $CONTAINER_NAME"
