# L2TP/IPSec/PPTP VPN Server
# 基于 Ubuntu 22.04 + strongswan + accel-ppp
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=Asia/Shanghai

# 安装基础依赖和 strongswan
RUN apt-get update && apt-get install -y --no-install-recommends \
    strongswan \
    strongswan-pki \
    libstrongswan-extra-plugins \
    libcharon-extra-plugins \
    wireguard-tools \
    openresolv \
    iptables \
    iproute2 \
    procps \
    net-tools \
    kmod \
    curl \
    ca-certificates \
    tzdata \
    && rm -rf /var/lib/apt/lists/*

# 安装 accel-ppp（需要 libssl1.1）
COPY l2/accel_ppp/libssl1.1_1.1.1w-0+deb11u1_amd64.deb /tmp/
COPY l2/accel_ppp/accel-ppp.deb /tmp/
RUN apt-get update && dpkg -i /tmp/libssl1.1_1.1.1w-0+deb11u1_amd64.deb &&  \
    apt-get install -y --no-install-recommends /tmp/accel-ppp.deb && \
    rm -f /tmp/*.deb && \
    rm -rf /var/lib/apt/lists/*

# 安装 3proxy（二进制拷贝）
COPY install_3proxy/3proxy/3proxy /usr/local/bin/3proxy
RUN chmod +x /usr/local/bin/3proxy

# 创建必要目录
RUN mkdir -p /opt/ppp /var/log/accel-ppp /run/accel-ppp /etc/wireguard

# 复制配置文件
COPY l2/accel-ppp-tis.conf /etc/accel-ppp.conf
COPY l2/ipsec.conf /etc/ipsec.conf
# ipsec.secrets 通过 volume 挂载
COPY l2/strongswan.conf /etc/strongswan.conf
COPY l2/ppp/ip-up.local /opt/ppp/ip-up.local
COPY l2/ppp/ip-down.local /opt/ppp/ip-down.local

# 设置权限
RUN chmod +x /opt/ppp/ip-up.local /opt/ppp/ip-down.local && \
    chmod 700 /opt/ppp

# 复制启动脚本
COPY l2/entrypoint.sh /entrypoint.sh
RUN chmod +x /entrypoint.sh

# 端口：UDP 500/4500 (IPSec), UDP 1701 (L2TP), TCP 1723 (PPTP)
EXPOSE 500/udp 4500/udp 1701/udp 1723/tcp 51820/udp 11080/tcp

ENTRYPOINT ["/entrypoint.sh"]


## 在 deploy/srv/salt 目录执行：
## docker build -t vpn-server:latest  -f l2/Dockerfile  .

###
#mkdir /opt/vpn/log -p
#echo '%any %any : PSK "666666"' >/opt/vpn/ipsec.secrets
#echo 'testvpn * testvpn123 172.28.0.1' > /opt/vpn/chap-secrets
#sysctl -w net.ipv4.ip_forward=1

# docker run -d --name vpn-server   --restart unless-stopped   --network host -e PROXY=0  --privileged   -v /opt/vpn:/opt/ppp   vpn-server:latest
## -e PPP=0 -e PROXY=0  -e WG=0     默认三个都开，0 关闭