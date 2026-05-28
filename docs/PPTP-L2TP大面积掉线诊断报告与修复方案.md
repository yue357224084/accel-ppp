# PPTP/L2TP 大面积掉线诊断报告与修复方案

> 诊断时间：2026-05
> 当前复核工作区 HEAD：cbfd5a38
> 最近合并：cbfd5a38 Merge remote-tracking branch 'official/master'
> 线上配置和部署脚本副本：`docs/l2/`
> accel-ppp 实际使用配置：`docs/l2/accel-ppp-tis.conf`

> 注意：以下判断基于当前工作区源码和 `docs/l2` 配置/脚本实读，不代表线上二进制一定已经部署当前源码 HEAD。文档中不展示 PSK、CLI 密码等敏感信息。

> 线上取证限制：现场未保存 `/var/log/accel-ppp/accel-ppp.log` 私有日志，当前可用证据主要来自 `journalctl -u accel-ppp`、内核 journal 和当前系统状态。因此本文把 accel-ppp 内部日志关键词仅作为“若启用详细日志时可确认”的线索，不再作为已验证事实。

---

## 一、问题现象

线上运行时，**经常出现大部分 PPTP/L2TP 会话在相近时间掉线**，accel-ppp 进程未重启，并且存在个别会话未掉线。

线上只读 SSH 对 `2026-05-22 04:46` 附近的 journal 复核显示：

- `journalctl -u accel-ppp` 中该分钟有 `pppd[...]` 连接/断开日志 111 条，其中连接建立 58 条、断开连接 53 条；
- `04:40-04:49` 十分钟内有 `pppd[...]` 日志 1480 条，其中连接建立 544 条、断开连接 936 条；
- 同一批用户名在数秒内反复断开/建立，且部分 username 在不同 client IP 间切换，例如 `<username-redacted>` 在 `<client-ip-a>`、`<client-ip-b>` 间切换，符合 `single-session=replace` 被重连风暴触发后的表现；
- 同窗口内核 warning 主要是少量 `[UFW BLOCK]` 随机 TCP 端口扫描，未在 journal 中看到 `conntrack`、`netlink`、`buffer` 等明确内核告警；
- `strongswan-starter` 在该窗口无 journal 记录，不能从现有日志证明 IPSec/IKE 是直接触发点。

进一步在 `183.131.35.88` 上按第六章日志项验证后，能继续排除/收敛：

- `journalctl -u accel-ppp` 在 2026-05-22 全天除 `pppd[...]` 的 `连接建立` / `断开连接` 外没有其它 accel-ppp 内部日志；`04:00-04:59` 也没有 `l2tp`、`lcp`、`shaper`、`RTNETLINK`、`failed to get interface statistics`、`ip-up`、`ip-down` 等关键字输出；
- `/var/log/accel-ppp/accel-ppp.log`、`auth-fail.log`、`emerg.log` 当前为 0 字节，历史 `.gz` 仅 20 字节，实际不可作为取证来源；
- `journalctl -u strongswan-starter --since 2026-05-22 --until 2026-05-23` 无记录；
- 2026-05-22 内核日志中有 227 条 `[UFW BLOCK] ... UDP ... DPT=1701`，主要来自 `14.21.199.180:13328`，说明 L2TP 1701 确实存在公网探测/被防火墙拦截流量；同日未见 `DPT=1723/500/4500` 的 UFW BLOCK；
- 当前 `nf_conntrack_count=125437`、`nf_conntrack_max=25000000`，没有接近 conntrack 上限；
- 当前 `net.core.rmem_max=327680`、`net.core.wmem_max=327680` 偏低，和源码层面“L2TP socket buffer 无显式配置”的修复方向相关；
- 当前内核模块已加载 `pptp`、`gre`、`l2tp_ppp`、`l2tp_core`、`xfrm_user`、`nf_conntrack_pptp` 等，说明 GRE/PPTP/L2TP 内核能力本身存在，不能按“模块缺失”解释；
- 线上 `/etc/accel-ppp.conf` 与 `docs/l2/accel-ppp-tis.conf` 关键项一致：`single-session=replace`、`max-sessions=3000`、`max-starting=400`、`#connlimit`、`#radius`、`shaper` 启用、`client-ip-range=0.0.0.0/0`、L2TP `rtimeout=1/rtimeout-cap=64/retransmit=6`。

根据 `docs/l2` 的完整部署形态，这个问题不应只从 accel-ppp 的 PPTP/L2TP 协议代码解释。当前更合理的判断是：

1. **公网入口压力/扫描/建连风暴** 是最高优先级共同触发条件；
2. L2TP 控制面重传超限、LCP Echo 超时、PPTP GRE/L2TP UDP 网络抖动是直接掉线出口；
3. shaper/tc/netlink、strongSwan/IPSec、防火墙/conntrack 可能放大或触发业务黑洞、重连和批量替换；
4. `ip-up.local` / `ip-down.local` 实际脚本很轻，**不再作为高概率根因**；
5. TPROXY/xray/策略路由异常已由现场信息排除；
6. RADIUS 未启用、connlimit 误限流、TIS 直接踢 PPTP、PPTP 自身 echo 缺陷等应降级或排除。

---

## 二、实际部署摘要

### 2.1 accel-ppp 主配置

`docs/l2/accel-ppp-tis.conf` 是 Dockerfile 和 Salt 都指向的实际配置：

- `docs/l2/Dockerfile` 将其复制为 `/etc/accel-ppp.conf`；
- `docs/l2/init.sls` 将其管理为 `/etc/accel-ppp.conf`。

关键参数：

```ini
[modules]
#connlimit
#radius
chap-secrets
pptp
l2tp
ippool
tis
pppd_compat
shaper

[core]
thread-count=128

[common]
single-session=replace
max-sessions=3000
max-starting=400
nl-snd-buffer=131072
nl-rcv-buffer=4194304

[ppp]
timeout=5
mtu=1400
mru=1400
check-ip=0
ccp=0
ipv6=0
lcp-echo-interval=60
lcp-echo-timeout=180
lcp-echo-failure=10

[pptp]
bind=0.0.0.0
#echo-interval=30
ip-pool=ippool
any-login=deny
require-auth=yes

[l2tp]
hello-interval=120
timeout=60
rtimeout=1
rtimeout-cap=64
retransmit=6

[tis]
allow-file=/opt/ppp/chap-secrets
reload-interval=30

[ip-pool]
gw-ip-address=172.31.255.254
172.28.0.0/14,name=ippool

[pppd-compat]
ip-up=/opt/ppp/ip-up.local
ip-down=/opt/ppp/ip-down.local
#fork-limit=16

[shaper]
up-limiter=police
down-limiter=tbf
rate-limit=20480/20480
verbose=1

[client-ip-range]
0.0.0.0/0
```

重点：

- `connlimit` 模块未启用，因此 `[connlimit]` 段不生效；
- `radius` 模块未启用，因此 RADIUS accounting/CoA/Session-Timeout 不是当前主因；
- PPTP 自身 echo 未显式启用，PPTP 主要受 PPP LCP Echo 和 GRE/TCP 控制连接影响；
- `single-session=replace` 已启用，同账号重连会主动替换旧会话；
- shaper 已启用，批量上下线会产生 tc/netlink 压力；
- `client-ip-range=0.0.0.0/0`，公网全来源允许。

### 2.2 `ip-up.local` / `ip-down.local` 实际内容

`docs/l2/ppp/ip-up.local` 和 `docs/l2/ppp/ip-down.local` 只做本地日志追加和 `logger`：

- 无 `iptables`；
- 无 `ip route`；
- 无 `tc`；
- 无数据库；
- 无 HTTP/curl；
- 无 DNS 查询；
- 无 sleep；
- 无显式全局锁。

因此，之前把 `pppd_compat` 脚本阻塞列为高概率，需要下调。当前只保留低概率残余风险：磁盘满、IO 卡死、rsyslog/journald 阻塞、批量 `logger` 压力。

### 2.3 公网入口和 IPSec

部署形态：

- Docker 使用 `--network host`；
- 主机是公网 IP；
- 对公网开放 UDP 500/4500/1701、TCP 1723；
- `ipsec.conf` 使用 `%any` 接入；
- `strongswan.conf` 启用了 DoS protection，但这只保护 IKE 层，不能保护 PPTP 和 accel-ppp 后续 PPP/L2TP 处理路径；
- PSK 较弱，且公网全来源，必须按已被扫描/尝试的风险处理。

### 2.4 Docker/Salt 防火墙与 NAT

`entrypoint.sh` 中：

```bash
iptables -t nat -C POSTROUTING -s 172.28.0.0/14 -o eth0 -j MASQUERADE || \
    iptables -t nat -A POSTROUTING -s 172.28.0.0/14 -j MASQUERADE

iptables -A INPUT -p udp --dport 500 -j ACCEPT
iptables -A INPUT -p udp --dport 4500 -j ACCEPT
iptables -A INPUT -p udp --dport 1701 -j ACCEPT
iptables -A INPUT -p tcp --dport 1723 -j ACCEPT
```

注意：

- NAT 规则检查带 `-o eth0`，实际添加不带 `-o eth0`，重复启动时可能产生重复 MASQUERADE；
- NAT 规则不一致的后果是：容器/服务重复启动时，`iptables -C` 匹配不到已添加的不带 `-o eth0` 的规则，会继续追加 MASQUERADE，导致冗余 NAT 规则累积；
- 没有显式放通 GRE `proto 47`。如果宿主 INPUT/FORWARD 默认策略是 DROP/REJECT，且安全组/上游 ACL 也未放通 GRE，则 PPTP 数据面会确定性失败；如果默认 ACCEPT 或已有规则放通 GRE，则该项不是必现故障；
- Docker host network + privileged 会直接操作宿主网络栈，iptables/conntrack/TPROXY 与 accel-ppp 共享同一网络环境。

### 2.5 Salt TPROXY/xray 链路（已排除）

`init.sls` 配置了：

```bash
iptables -t mangle -A PREROUTING -s 172.28.0.0/14 -j XRAY
iptables -t mangle -A XRAY -p tcp -s 172.28.0.0/14 -j TPROXY --on-ip 127.0.0.1 --on-port 1000 --tproxy-mark 1
iptables -t mangle -A XRAY -p udp -s 172.28.0.0/14 -j TPROXY --on-ip 127.0.0.1 --on-port 1000 --tproxy-mark 1
```

`xrayl2tp.service` 常驻运行，`xrayl2tp.json` 在 `127.0.0.1:1000` 使用 tproxy inbound。

这说明 Salt 部署路径里存在 TPROXY/xray 链路。但根据现场补充信息，**TPROXY/xray/策略路由异常已排除**，因此后续不再作为本次大面积掉线的主线候选原因，仅作为部署背景保留。

另外，`init.sls` 中：

```bash
sed -i "s/0.0.0.0/$ip/g" /etc/accel-ppp.conf
```

可能把 `[pptp] bind=0.0.0.0` 改成公网 IP，也可能把 `[client-ip-range] 0.0.0.0/0` 改成 `<public-ip>/0`。后者需要在线上实际 `/etc/accel-ppp.conf` 中确认解析结果。

---

## 三、按概率收敛后的候选原因

### 3.1 公网全暴露 + 弱入口保护导致建连/认证风暴（最高优先级）

这是当前 `docs/l2` 配置下最需要优先确认的共同压力源。

依据：

- 主机是公网 IP；
- Docker host network 暴露服务；
- PPTP TCP 1723、L2TP UDP 1701、IPSec UDP 500/4500 对公网开放；
- `client-ip-range=0.0.0.0/0`；
- `connlimit` 未启用；
- `max-starting=400` 允许较大的 starting backlog；达到上限后新连接会被拒绝/关闭，但它是背压阀，不是堆积根因；堆积根因通常是认证、协商、控制面或系统资源导致 starting session 不能及时转为 active/finished；
- PSK 弱，公网 `%any` 接入；
- strongSwan 只对 IKE 有 DoS 保护，PPTP 和 accel-ppp L2TP/PPP 后续路径仍可能被建连/认证风暴冲击。

它可以解释：

- accel-ppp 不重启；
- PPTP/L2TP 同时受影响；
- 个别用户不掉；
- 诱发 L2TP retransmit、LCP Echo、shaper/netlink、`single-session=replace`、starting session 堆积等二级现象。

可用证据命令（现场无 accel-ppp 私有文件日志时以 journal 为主）：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -E '连接建立|断开连接|pppd\['
ss -tanp | grep -E '1723|accel'
ss -uanp | grep -E '1701|500|4500|accel|charon'
netstat -s | grep -Ei "listen|reset|dropped|buffer|errors"
journalctl -u strongswan-starter --since 'YYYY-MM-DD HH:MM'
journalctl -k --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager
```

若掉线前新连接、认证失败、strongSwan 拦截、PPTP/L2TP connect 激增，应优先处理入口保护。

---

### 3.2 L2TP 控制报文重传超限删除 tunnel（高优先级）

当前配置：

```ini
[l2tp]
rtimeout=1
rtimeout-cap=64
retransmit=6
```

删除前大致经历：

```text
1 + 2 + 4 + 8 + 16 + 32 + 64 ≈ 127 秒
```

如果 UDP 丢包、ACK 延迟、系统调度延迟、send buffer 压力、iptables/conntrack 压力或入口风暴存在，L2TP tunnel 会因控制 ACK 长时间收不到而被删除。一个 L2TP tunnel 下可能有多个 session，因此能解释“一片一片掉”。

需要明确 `[l2tp] timeout` 的语义：它是 L2TP tunnel/session **建立阶段**的协商超时。源码中 tunnel 建立成功后会删除 `timeout_timer`，已建立 tunnel 的存活不靠 `timeout`。已建立 tunnel 的保活/控制面容忍度主要由 `hello-interval` 与可靠控制报文重传参数 `rtimeout`、`rtimeout-cap`、`retransmit` 决定。

证据。当前线上没有私有 accel-ppp 日志，以下关键词只能在启用文件日志或更高详细级别 journal 后确认：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "l2tp|retransmission|no acknowledgement|deleting tunnel|HELLO|buffer overflow|packet lost|sendto"
```

若日志级别足够，重点看：

```text
no acknowledgement from peer after ... retransmissions, deleting tunnel
retransmission #...
l2tp: buffer overflow (packet lost)
```

---

### 3.3 L2TP `sendto(EAGAIN)` 被记为 packet lost，放大重传（高优先级放大器）

代码路径：`accel-pppd/ctrl/l2tp/packet.c`。

UDP `sendto()` 返回 `EAGAIN` 时，当前逻辑会记录 `buffer overflow (packet lost)` 并返回成功。

需要限定适用范围：

- 对进入 retransmission queue 的可靠控制消息，例如 HELLO、SCCRQ/SCCRP 等，上层可能依赖后续重传补偿；若 EAGAIN 持续，就可能走向 3.2 的重传超限；
- ZLB 是例外。`l2tp_send_ZLB()` 直接调用 `__l2tp_tunnel_send()`，不进入 send queue 和 retransmission queue。ZLB 丢失不会由本端重传补偿，它表示本端对对端控制消息的 ACK 没有到达对端，可能导致对端启动重传，从而造成对端重传压力和控制面连锁反应。

该项通常不是单独根因，而是公网入口压力、系统负载、UDP socket buffer、iptables/conntrack 压力下的放大器。

证据同 3.2，并补充：

```bash
ss -u -a -n -p | grep accel
netstat -su
dmesg -T | grep -Ei "udp|buffer|drop|netlink|conntrack"
```

---

### 3.4 PPTP GRE / L2TP UDP / 防火墙 / conntrack / 上游网络共同抖动（高优先级）

PPTP 控制面是 TCP 1723，数据面依赖 GRE；L2TP/IPSec 依赖 UDP 500/4500/1701 与内核 xfrm/strongSwan 状态。公网环境下，如果 GRE、UDP、conntrack、防火墙、上游链路或 NAT 状态异常，会出现：

- PPTP/L2TP 都有掉线；
- 进程不重启；
- 个别用户不掉；
- 掉线集中在某些来源、地区、运营商或客户端设备。

特别注意：`entrypoint.sh` 放通 TCP 1723，但没有显式放通 GRE `proto 47`。如果宿主 INPUT/FORWARD 默认策略为 DROP/REJECT，或安全组/上游 ACL 未放通 GRE，则 PPTP 数据面会确定性失败；如果宿主默认 ACCEPT 或已有规则放通 GRE，则该项不是必现故障，需要用防火墙规则和抓包确认。

证据：

```bash
iptables -S INPUT
iptables -S FORWARD
iptables -t nat -S
iptables -t mangle -S
sysctl net.netfilter.nf_conntrack_count net.netfilter.nf_conntrack_max
lsmod | grep -E 'gre|pptp|conntrack|xfrm'
tcpdump -ni any 'tcp port 1723 or proto 47 or udp port 500 or udp port 4500 or udp port 1701'
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "pptp|GRE|read|write|connection reset|broken pipe|lcp: no echo reply|l2tp|no acknowledgement|packet lost"
dmesg -T | grep -Ei "nf_conntrack|conntrack|gre|pptp|l2tp|udp|xfrm|drop|buffer"
```

---

### 3.5 PPP LCP Echo 批量超时（中高优先级）

当前配置：

```ini
lcp-echo-interval=60
lcp-echo-timeout=180
lcp-echo-failure=10
```

当前代码中，`lcp-echo-timeout` 非 0 时会先基于入站包统计判断是否需要发 Echo；超过 timeout 后才按 interval 发 Echo；发送 Echo 后仍会用 `lcp-echo-failure` 作为断线阈值。这与 man page 的“timeout 模式下 failure 不使用”描述不完全一致。

LCP Echo 是 PPTP/L2TP 共同 PPP 层出口。业务流量黑洞、GRE/UDP 异常、系统 timer 延迟，都可能最终表现为 `lcp: no echo reply`。

源码中还有一个需要注意的交互风险：`send_echo_request()` 在 `lcp-echo-timeout` 模式下调用 `ap_session_read_stats()` 后没有检查返回值，随后直接读取 `stats.rx_packets`。如果 `ap_session_read_stats()` 失败，`stats` 可能未初始化，可能导致 Echo 判断异常：本不应发 Echo 时发了 Echo，或本应发 Echo 时跳过。若日志中出现 `failed to get interface statistics`，不仅要按 netlink/accounting 问题看，也要联想到 LCP Echo timeout 判断可能被干扰。

证据。现有 journal 只能看到 `pppd` 连接/断开，不含完整 accel-ppp 内部终止原因；以下关键词需在 journal 有对应输出或启用私有日志后确认：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "lcp.*echo|lcp: no echo reply|echo.*timeout|TERM_LOST_CARRIER|terminate"
```

如果大面积掉线窗口内 PPTP/L2TP 都集中出现 `lcp: no echo reply`，应优先查公网链路、GRE/UDP、防火墙/conntrack、系统负载，而不是只调 echo 参数。

---

### 3.6 shaper/tc/netlink 压力（高优先级放大器）

当前启用：

```ini
[shaper]
up-limiter=police
down-limiter=tbf
rate-limit=20480/20480
verbose=1
```

shaper 对每个 session 安装/移除 qdisc/filter，依赖 rtnetlink。批量上线、下线、重连或入口风暴时，它可能放大：

- netlink 操作延迟；
- `ap_session_read_stats()` 失败；
- LCP Echo timer 延迟；
- L2TP 控制面重传；
- 系统软中断/CPU 压力。

证据。优先查 journal 和内核日志；私有 accel-ppp 日志不存在时，不能仅凭源码路径认定该项已发生：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "shaper|tbf|police|tc|rtnetlink|RTNETLINK|No buffer|cannot|failed|ifb|SIOCGIFINDEX|SIOCSIFFLAGS"
dmesg -T | grep -Ei "netlink|rtnetlink|tc|qdisc|ifb|buffer|drop"
tc -s qdisc show
tc -s filter show
ip -s link
```

---

### 3.7 `single-session=replace` 批量替换（中高优先级）

当前配置：

```ini
single-session=replace
```

当前代码已有等待旧 session finish 的等价逻辑，不再是“缺少 wait previous session 修复”的代码缺陷。但业务语义仍然是：同账号新连接会主动替换旧连接。

公网入口风暴、客户端重拨、GRE/UDP 抖动、LCP Echo 误判，都可能触发同账号重复上线，进而批量踢旧会话。

证据。当前现场 journal 已能看到同 username 在秒级反复断开/建立，且部分 username 在不同 client IP 间切换；这支持“重连风暴触发 `single-session=replace`”而不是证明某个协议内部超时原因：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -E '连接建立|断开连接|username='
```

需要按 username 关联新旧 session。

---

### 3.8 `ap_session_read_stats()` 失败导致主动终止（中高优先级，但需确认触发条件）

代码路径：`accel-pppd/session.c`。

当读取接口统计失败时，会记录：

```text
failed to get interface statistics
```

并可能触发：

```text
TERM_NAS_ERROR
```

这条路径与 netlink、shaper、接口生命周期有关。需要注意：在 `ap_session_timer()` 中主动 `TERM_NAS_ERROR` 的路径只有会话注册了 session timer 才会周期触发，而该 timer 通常需要 `idle_timeout` 或 `session_timeout`。当前 `docs/l2/accel-ppp-tis.conf` 没有配置这两个参数，RADIUS 也未启用，因此该主动终止路径在当前部署下大概率未激活。

但 `ap_session_read_stats()` 仍会被其它路径调用，例如 LCP Echo timeout 判断和 terminate 时的统计读取。若日志中集中出现 `failed to get interface statistics`，它依然是 netlink/接口统计异常的强证据，并可能间接干扰 LCP Echo 判断。

证据。该项需要日志佐证；当前 04:46 窗口 journal 未看到 `netlink` / `buffer` / `conntrack` 相关内核告警：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "failed to get interface statistics|TERM_NAS_ERROR|terminate"
dmesg -T | grep -Ei "netlink|rtnetlink|buffer|drop|tc|qdisc|NETDEV|ifb"
```

---

## 四、降级或基本排除的候选原因

### 4.1 `ip-up.local` / `ip-down.local` 慢命令阻塞：降为低/中低概率

代码层面需要区分三类脚本：

- `ip-up`：异步执行，fork 后不等待完成，不直接阻塞 session started 后续流程；
- `ip-down`：同步等待，fork 后 `triton_context_schedule()`，会等待脚本完成；
- `ip-pre-up`：同步等待，但当前配置未启用。

`docs/l2/ppp/ip-up.local` 和 `ip-down.local` 实际只写本地日志并调用 `logger`，没有慢外部依赖。

因此，不再把“脚本内 iptables/route/tc/HTTP/DB 阻塞”作为当前高概率原因。仅保留：

- `/opt/log` 磁盘满；
- IO wait 高；
- rsyslog/journald 阻塞；
- 批量下线时 logger 压力。
- `fork-limit` 未显式配置，默认约 CPU 核数 × 2；批量下线时大量同步 `ip-down` 会争用 fork slot，脚本很轻时通常问题不大，但日志系统/磁盘慢时会放大排队。

证据：

```bash
df -h /opt/log
iostat -xz 1
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "pppd_compat|ip-up|ip-down|fork|not yet finished|logger"
ps -ef | grep -E "ip-up.local|ip-down.local" | grep -v grep
```

### 4.2 RADIUS 主动断线：当前配置下基本排除

`radius` 模块未启用。除非线上实际配置与 `docs/l2/accel-ppp-tis.conf` 不一致，否则 RADIUS accounting、CoA、DAE、Session-Timeout 不是主因。

### 4.3 connlimit 误限流：排除；风险是缺少入口保护

`connlimit` 模块未启用，所以不会发生 connlimit 误限流。真正风险是公网入口没有 accel-ppp 侧连接速率保护。

### 4.4 TIS 直接导致 PPTP 已在线掉线：排除

TIS 只影响 L2TP 认证/准入，不影响 PPTP，也不直接踢已经在线的 PPTP 会话。它可解释 L2TP 新认证失败和重连异常，但不能单独解释 PPTP 大面积掉线。

### 4.5 PPTP 自身 echo 缺陷：低优先级

当前 `[pptp] echo-interval` 被注释，PPTP 自身 echo 未启用。PPTP 仍受 PPP LCP Echo 和 GRE/TCP 控制面影响，但 `adaptive pptp echo` 不是当前配置下的主线修复。

### 4.6 IP pool 耗尽：低概率

`172.28.0.0/14` 地址池容量远大于 `max-sessions=3000`。除非有地址冲突、回程路由错误或 `gw-ip-address` 冲突，否则 pool 耗尽不是主因。

仍需确认：

```bash
echo "show ippool" | nc 127.0.0.1 3000
ip route
ip rule
ip addr
ip neigh show | grep 172.31.255.254
```

---

## 五、配置和修复建议

### 5.1 入口保护优先于盲目调大 timeout

如果日志显示掉线前有公网扫描、认证失败、PPTP/L2TP 建连激增，应优先做入口保护：

- 强化 IPSec PSK，按已泄露处理；
- 限制允许接入的来源网段；
- 启用或实现 accel-ppp 侧连接速率限制；
- 对 PPTP/L2TP/IPSec 端口加 iptables/nftables hashlimit/recent；
- 监控 strongSwan IKE_SA_INIT、AUTH_FAILED、DoS block；
- 对 PPTP TCP 1723 和 L2TP UDP 1701 单独限速。

### 5.2 L2TP 参数保守调整

不建议把 `retransmit=6` 降到 3。可先考虑：

```ini
[l2tp]
hello-interval=180
rtimeout=2
rtimeout-cap=64
retransmit=6
```

不要把 `[l2tp] timeout` 当作已建立 tunnel 的保活参数调大。它主要约束 L2TP tunnel/session 建立阶段；对已建立 tunnel 的 `no acknowledgement ... deleting tunnel` 没有直接延长作用。

如果日志确认 L2TP ACK 延迟/丢失严重，再考虑：

```ini
[l2tp]
rtimeout=3
rtimeout-cap=120
retransmit=6
```

副作用是真正失效的 tunnel 回收更慢。

### 5.3 LCP Echo 保守调整

可考虑：

```ini
[ppp]
lcp-echo-interval=120
lcp-echo-timeout=300
lcp-echo-failure=10
```

注意：按当前代码，`lcp-echo-failure` 在 timeout 模式下仍参与断线判断。

### 5.4 防火墙/NAT 修正方向

需要在线上确认并修正：

- 是否显式允许 GRE `proto 47`，并确认宿主 INPUT/FORWARD 默认策略、安全组和上游 ACL 是否允许 GRE；
- MASQUERADE 规则是否重复。当前 `entrypoint.sh` 的 `iptables -C` 与 `-A` 参数不一致，检查包含 `-o eth0`，添加不包含 `-o eth0`，重复启动可能累积冗余 NAT 规则；
- `sed -i "s/0.0.0.0/$ip/g" /etc/accel-ppp.conf` 是否误改了 `[client-ip-range]`。

### 5.5 shaper/netlink

如果日志确认 `shaper`、`RTNETLINK`、`failed to get interface statistics` 与掉线同一时间出现，应优先降低批量上下线时 tc/netlink 压力，而不是只调 LCP/L2TP timeout。可在低峰窗口做对比测试：临时关闭 shaper 或简化限速策略，观察掉线是否明显减少。

`183.131.35.88` 当前日志验证结果：2026-05-22 04 点和全天 `journalctl -u accel-ppp` 未出现 shaper/netlink/接口统计错误关键字，内核 journal 同窗口也未见 netlink/buffer/conntrack 明确告警。因此在当前证据下，shaper/netlink 更适合作为批量重连时的潜在放大器和源码稳健性改进方向，不宜列为已确认线上直接根因。

---

## 六、最小证据清单

### 6.1 accel-ppp 终止原因归类

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "terminate|disconnect|lcp.*echo|no echo|pptp|l2tp|HELLO|retransmit|acknowledgement|buffer overflow|packet lost|replace|single|duplicate|failed to get interface statistics|连接建立|断开连接|username="
```

### 6.2 公网入口压力

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "connect|start|auth|fail|denied|too many|starting|max-starting|pptp|l2tp|chap|tis|连接建立|断开连接"
journalctl -u strongswan-starter --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager
ss -tanp | grep -E '1723|accel'
ss -uanp | grep -E '1701|500|4500|accel|charon'
```

### 6.3 防火墙、conntrack、GRE、UDP

```bash
iptables -S INPUT
iptables -S FORWARD
iptables -t nat -S
iptables -t mangle -S
iptables -t nat -S POSTROUTING | grep '172.28.0.0/14'
sysctl net.netfilter.nf_conntrack_count net.netfilter.nf_conntrack_max
lsmod | grep -E 'gre|pptp|conntrack|xfrm'
netstat -s
ip -s link
```

### 6.4 shaper/netlink/接口统计

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "shaper|RTNETLINK|failed to get interface statistics|netlink|tc|qdisc|ifb"
dmesg -T | grep -Ei "netlink|rtnetlink|tc|qdisc|ifb|buffer|drop|conntrack|xfrm"
tc -s qdisc show
tc -s filter show
```

### 6.5 系统资源

```bash
top -H -p $(pidof accel-pppd)
ps -L -p $(pidof accel-pppd) | wc -l
cat /proc/$(pidof accel-pppd)/limits
ls /proc/$(pidof accel-pppd)/fd | wc -l
dmesg -T | grep -Ei "oom|fork|too many open files|hung task|soft lockup|resource temporarily unavailable"
```

---

## 七、最终优先级表

| 候选问题 | 当前概率 | 当前判断 |
|---------|---------|---------|
| 公网全暴露 + 弱入口保护 + connlimit 未启用 | 高 | 最高优先级共同压力源 |
| L2TP 控制报文重传超限 | 中高 | 能解释 tunnel 级批量掉线，但当前无私有日志直接证明 |
| L2TP `EAGAIN packet lost` | 中 | 控制面重传问题放大器，需日志或抓包确认 |
| PPTP GRE / L2TP UDP / 防火墙 / conntrack / 上游抖动 | 高 | 符合 PPTP/L2TP 同时掉、个别不掉 |
| PPP LCP Echo 批量超时 | 中 | PPTP/L2TP 共同 PPP 层掉线出口，当前无内部终止原因日志证明 |
| shaper/tc/netlink 压力 | 中低 | 批量上下线/重连时的放大器；04 点和当天 journal 未见明确 shaper/netlink/接口统计告警 |
| `single-session=replace` 批量替换 | 高 | journal 已见同 username 秒级反复断开/建立和跨 client IP 切换 |
| `ap_session_read_stats()` 失败 | 低/中 | 当前配置下主动终止 timer 大概率未激活；当天 journal 未见 `failed to get interface statistics` |
| TPROXY/xray/策略路由异常 | 排除 | 已由现场信息排除，不作为本次主线 |
| `ip-up.local` / `ip-down.local` 慢脚本 | 低/中低 | 实际脚本很轻，仅保留日志系统/磁盘风险 |
| TIS reload/allow-file 异常 | 中低 | 主要影响 L2TP 新认证，不解释 PPTP 已在线掉线 |
| RADIUS accounting/CoA | 排除 | 当前配置未启用 radius |
| connlimit 误限流 | 排除 | connlimit 未启用；风险是缺少限流 |
| PPTP 自身 echo 缺陷 | 低 | PPTP echo 未启用 |
| IP pool 耗尽 | 低 | 地址池远大于 max-sessions，除非路由/网关冲突 |

---

## 八、结论

结合 `docs/l2` 完整部署和 2026-05-22 04:46 附近 journal，当前已经能确认的是：线上存在同一批账号秒级反复断开/建立的重连/替换风暴；该现象足以解释大量旧 session 被 `single-session=replace` 主动替换，也会放大 shaper/tc、PPP、L2TP 控制面和系统调度压力。

当前不能确认的是具体底层第一触发点：因为现场 `/var/log/accel-ppp/*.log` 为空，journal 中也没有完整的 L2TP/LCP 内部终止原因。因此不应把 `no acknowledgement ... deleting tunnel`、`lcp: no echo reply`、`buffer overflow (packet lost)` 当作已发生事实，只能作为后续打开详细日志/抓包后的验证方向。

已可进一步排除或降级的方向：strongSwan-starter 日志直接触发、RADIUS、connlimit 误限流、ip-up/ip-down 慢脚本、shaper/netlink 明确报错、conntrack 表耗尽、GRE/PPTP/L2TP 内核模块缺失。

对源码和配置修复更有价值的方向应收敛到：

1. 入口保护和账号重连风暴治理：限制来源、启用速率限制、减少同账号秒级替换；
2. `single-session=replace` 的可观测性和保护：记录 replace 原因、旧/新 session、client IP、短时间 replace 频率，必要时加入抖动/冷却；
3. L2TP 控制面稳健性：`sendto(EAGAIN)` 语义、UDP socket buffer、队列上限、HELLO 去重、timer jitter；
4. LCP Echo 和接口统计路径健壮性：检查 `ap_session_read_stats()` 返回值，避免未初始化统计影响 echo 判断；
5. 配置层补齐日志：当前文件日志为空且未启用 syslog，导致无法确认协议级终止原因，应优先修复可观测性。

下一步最应优先验证的不是 `ip-up.local` / `ip-down.local` 慢脚本，而是：

1. 同一批账号为何从多个 client IP 秒级重连，是否为客户端侧拨号器/出口 NAT/上游链路抖动触发；
2. 公网入口是否存在扫描、认证失败、建连风暴，尤其是已在 UFW 中看到的 UDP/1701 探测；
3. 防火墙/conntrack/GRE/UDP 是否存在未记录的丢包或上游 ACL 问题；
4. 打开有效 accel-ppp 日志后再确认 L2TP 是否出现 `no acknowledgement ... deleting tunnel`；
5. 打开有效 accel-ppp 日志后再确认是否有 `l2tp: buffer overflow (packet lost)`；
6. 打开有效 accel-ppp 日志后再确认是否集中出现 `lcp: no echo reply`。

只有在这些证据归类后，才建议决定是调 L2TP/LCP 参数、加入口限速、修防火墙/GRE，还是处理 shaper/netlink。

---

## 九、源码复核后新增的修复方向

以下内容基于当前工作区源码进一步复核，重点列出原诊断链路之外仍可能放大 PPTP/L2TP 大面积掉线的问题和修复方向。注意：第九章是源码风险和工程修复建议，不等同于本次线上 04:46 窗口已被日志证明的直接根因。

### 9.1 L2TP `sendto(EAGAIN)` 不应被当作发送成功（最高优先级）

代码路径：`accel-pppd/ctrl/l2tp/packet.c`。

当前 `l2tp_packet_send()` 在 UDP `sendto()` 返回 `EAGAIN` 时，只在 verbose 模式下记录：

```text
l2tp: buffer overflow (packet lost)
```

但函数最终仍返回 `0`。上层因此会认为控制报文已发送成功，并可能：

- 将 packet 从 `send_queue` 移到 `rtms_queue`；
- 推进 L2TP 控制序列号 `Ns`；
- 后续只依赖 L2TP rtimeout 重传补偿。

如果公网入口风暴、内核 UDP send buffer 压力或系统负载导致大量 `EAGAIN`，就可能出现：

```text
UDP send EAGAIN
→ 控制包实际未发出但 L2TP 可靠传输状态已推进
→ rtimeout 同步重传
→ retransmit 超限
→ tunnel 删除
→ tunnel 下多个 session 同时掉线
```

建议修复方向：

1. 将 `l2tp_packet_send()` 的返回值区分为：
   - `0`：实际发送成功；
   - `-EAGAIN`：socket 暂时不可写，不能视作已发送；
   - `-1`：fatal send error。
2. `EAGAIN` 时不要移动 packet 到 `rtms_queue`，不要推进 `Ns`。
3. 对 `EAGAIN` 增加短退避重试或 write-ready 触发重发。
4. 增加 per-tunnel 统计：EAGAIN 次数、最近 send error、send_queue/rtms_queue 深度。

这是比单纯调大 `rtimeout` 更根本的 L2TP 控制面可靠性修复。

### 9.2 L2TP UDP socket buffer 应支持显式配置

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`。

当前 L2TP server UDP socket 和 per-tunnel UDP socket 未显式设置：

```c
SO_SNDBUF
SO_RCVBUF
```

在认证风暴、批量重传、对端 ACK 延迟或内核网络栈压力较高时，默认 socket buffer 可能不足，放大 `sendto(EAGAIN)` 和 packet lost。

建议新增配置项，例如：

```ini
[l2tp]
udp-sndbuf=4194304
udp-rcvbuf=4194304
```

并同时作用于：

- L2TP server socket；
- per-tunnel UDP socket。

设置后应通过 `getsockopt()` 回读并记录实际生效值，因为 Linux 还受以下 sysctl 限制：

```bash
net.core.wmem_max
net.core.rmem_max
```

注意：调大 UDP buffer 只是缓解，不能替代 9.1 中 `EAGAIN` 语义修复。

### 9.3 L2TP 控制消息队列缺少硬上限

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`。

当前 tunnel 级 `send_queue` 没有统一硬上限；`rtms_queue` 虽然受 peer receive window 间接限制，但 peer 声明窗口最大可到 `32768`，对控制面来说偏大。

风险：

- 对端长时间不 ACK 时，短时间内可积累大量控制消息；
- HELLO、CDN、StopCCN、session 建立/断开消息共享同一 tunnel 控制通道；
- 一个 tunnel 内多 session 共享 `Ns/Nr`、发送队列和重传 timer；
- tunnel 删除时可能同步清理大量 session，造成 CPU 和调度尖峰。

建议新增本地保护：

```ini
[l2tp]
max-send-queue=256
max-rtms-queue=256
peer-window-cap=64
```

策略建议：

- HELLO 低优先级，可去重或丢弃重复 pending HELLO；
- StopCCN/CDN 高优先级；
- 新建 session 请求在队列高水位时 backpressure；
- 超限时记录 peer、tid、队列深度和消息类型。

### 9.4 L2TP rtimeout/HELLO timer 应增加 jitter

当前多个 tunnel 若在相近时间建立或同时遭遇丢包，会按相同周期同步重传：

```text
1s → 2s → 4s → 8s → 16s → 32s → 64s
```

这会导致同步重传、同步日志、同步 tunnel 删除和同步 session 清理。

建议：

- rtimeout 初始值增加小范围随机抖动，例如 ±10% 或 0~200ms；
- hello timer 首次启动随机错开；
- hello-interval 周期可增加轻微 jitter。

该项不能解决根因，但能降低批量同时触发的峰值。

### 9.5 LCP Echo 中 `ap_session_read_stats()` 返回值未检查（高优先级）

代码路径：`accel-pppd/ppp/ppp_lcp.c`。

当前 adaptive LCP Echo 路径中，`send_echo_request()` 使用栈变量：

```c
struct rtnl_link_stats64 stats;
ap_session_read_stats(&lcp->ppp->ses, &stats);
if (lcp->last_ipackets != stats.rx_packets) {
    ...
}
```

但没有检查 `ap_session_read_stats()` 返回值，也没有初始化 `stats`。当 `ses->ifindex == -1` 或 `iplink_get_stats()` 失败时，`stats.rx_packets` 可能是未初始化值，导致 LCP Echo adaptive 逻辑不可预测：

- 可能错误认为有入站流量，跳过 Echo；
- 可能错误清零 `echo_sent`；
- 大量 session 接口统计异常时，行为可能批量抖动。

建议最小修复：

```c
struct rtnl_link_stats64 stats = {};

if (conf_echo_timeout) {
    if (ap_session_read_stats(&lcp->ppp->ses, &stats) == 0) {
        if (lcp->last_ipackets != stats.rx_packets) {
            lcp->last_ipackets = stats.rx_packets;
            lcp->last_echo_ts = _time();
            lcp->echo_sent = 0;
            return;
        }
    }

    if (_time() - lcp->last_echo_ts < conf_echo_timeout)
        return;
}
```

关键语义：只有成功读取接口统计时，才用 `rx_packets` 刷新 LCP activity。

### 9.6 LCP Echo 判死前需要高负载防抖

triton context 内当前处理顺序是 timer 优先于 fd handler。因此在高负载下可能出现：

```text
Echo Reply 已到达 fd
→ echo timer 也 pending
→ context 被调度后先执行 timer
→ echo_sent > lcp-echo-failure
→ session 被 TERM_LOST_CARRIER
→ fd handler 之后才有机会读取 Echo Reply，但 session 已 terminating
```

建议在 LCP Echo 判死前增加 grace window，而不是直接修改 triton 全局调度顺序：

- 记录最后一次 Echo Request 发送时间；
- 判死时要求超过额外 grace；
- 如果最近有输入活动，延后一轮；
- `send_echo_request()` 开头跳过已 terminating/terminated session。

示例防护：

```c
if (lcp->ppp->ses.terminating || lcp->ppp->ses.terminated)
    return;
```

### 9.7 shaper/rtnetlink 同步阻塞是重要放大器

代码路径：

- `accel-pppd/shaper/shaper.c`
- `accel-pppd/shaper/limiter.c`
- `accel-pppd/libnetlink/libnetlink.c`

shaper 在 session 生命周期热路径中同步执行 TC/rtnetlink 操作：

- `EV_SES_PRE_UP` → `install_limiter()`；
- `EV_SES_FINISHING` → `remove_limiter()`；
- time-range 切换 → 对所有在线 session 批量 remove/install；
- CLI `shaper change all` → 批量 remove/install。

底层 `rtnl_talk()` 是阻塞式 `sendmsg()/recvmsg()`，没有明确超时、取消或 bounded wait。内核 rtnl/TC 忙时，worker 线程可能长期卡住。

可能链路：

```text
批量上线/下线/time-range/CoA
→ shaper 同步 TC netlink 操作
→ rtnl_talk 阻塞或 ACK 延迟
→ triton worker 被占用
→ LCP/L2TP/PPTP timer 和 fd handler 延迟
→ Echo Reply / L2TP ACK 处理变慢
→ LCP timeout 或 L2TP retransmit 超限
→ 批量掉线
```

建议：

1. 为 `rtnl_talk()` 增加超时，例如：

   ```ini
   [common]
   nl-timeout-ms=3000
   ```

2. 超时后关闭该 rtnl socket，不放回缓存。
3. 记录 netlink 操作耗时、ifindex、ifname、session id、errno。
4. time-range/change-all 分批处理，避免一次唤醒所有 session。
5. 中期将 shaper install/remove 移到专用 worker queue，限制并发。

### 9.8 shaper IFB `idx` 释放顺序存在竞态

代码路径：`accel-pppd/shaper/shaper.c`。

当前 `ev_ppp_finishing()` 中先释放 `idx`，再执行 `remove_limiter()`：

```c
if (pd->idx)
    free_idx(pd->idx);

...

if (pd->down_speed || pd->up_speed)
    remove_limiter(ses, pd->idx);
```

风险：

1. 老 session finishing，先释放 idx；
2. 新 session 复用同一 idx；
3. 新 session 安装 IFB class/filter；
4. 老 session 随后 `remove_limiter()`；
5. 老 session 删除了新 session 的 IFB class/filter。

可能表现为：

- 新 session 上行限速丢失；
- TC class/filter 残留；
- `EEXIST`；
- 限速错绑；
- 批量 time-range/CoA 后异常放大。

建议最小修复：先 remove，再 free idx：

```c
if (pd->down_speed || pd->up_speed)
    remove_limiter(ses, pd->idx);

pthread_rwlock_wrlock(&shaper_lock);
if (pd->idx)
    free_idx(pd->idx);
list_del(&pd->entry);
pthread_rwlock_unlock(&shaper_lock);
```

如果未来 shaper 异步化，idx 必须等异步 remove 完成后才能释放。

### 9.9 `remove_limiter()` 删除失败不应静默吞掉

当前 `remove_limiter()` 对 `remove_root()`、`remove_ingress()`、`remove_htb_ifb()` 等删除操作的失败处理不足，调用者也通常忽略返回值。

建议：

- 对 `ENOENT` 等可接受错误单独忽略；
- 对 `ETIMEDOUT`、`ENOBUFS`、`EPERM`、`EBUSY` 等记录 warning；
- 删除失败进入 deferred cleanup/retry；
- 提供 CLI 或统计查看残留 limiter cleanup 队列。

### 9.10 PPTP 建议同时启用控制面 echo 或 TCP keepalive

PPTP active 后，如果 `[pptp] echo-interval` 未启用，当前没有 PPTP 层控制连接保活，也没有显式 TCP keepalive。GRE/PPP 数据面异常主要依赖 LCP Echo 检测。

建议配置层面先启用：

```ini
[pptp]
echo-interval=30
echo-failure=3
```

代码层面可考虑增加：

```ini
[pptp]
tcp-keepalive=1
tcp-keepidle=60
tcp-keepintvl=10
tcp-keepcnt=3
```

两者定位不同：

- PPTP echo 检测 TCP 控制面；
- PPP LCP Echo 检测 GRE/PPP 数据面。

### 9.11 triton timer 毫秒转纳秒存在 bug

代码路径：`accel-pppd/triton/timer.c`。

当前：

```c
.it_interval.tv_sec = ud->period / 1000,
.it_interval.tv_nsec = (ud->period % 1000) * 1000,
```

如果 `period` 单位是毫秒，则纳秒换算应为：

```c
.it_interval.tv_nsec = (ud->period % 1000) * 1000000,
```

当前写法会把毫秒当作微秒。例如：

```text
1500 ms → 实际 1.0005 秒，而不是 1.5 秒
100 ms  → 实际 100 微秒，而不是 100 毫秒
```

LCP Echo、L2TP rtimeout 这类整数秒 timer 通常 `period % 1000 == 0`，不受影响；但所有非整秒 timer 都应单独审计。

### 9.12 建议新增诊断指标和 CLI

为避免现场只能依赖日志倒推，建议补充以下观测能力。

L2TP per-tunnel 指标：

- peer addr；
- tunnel id；
- session count；
- send_queue_len；
- rtms_queue_len；
- 当前 retransmit 次数；
- 最近 send error；
- EAGAIN 次数；
- HELLO pending 状态；
- 最后 ACK 时间。

建议 CLI：

```bash
show l2tp tunnels
show l2tp tunnel <tid>
```

shaper/netlink 指标：

- `rtnl_talk()` 耗时；
- timeout 次数；
- ENOBUFS/EAGAIN/ETIMEDOUT 次数；
- install/remove limiter 失败次数；
- 当前 shaper queue 长度；
- IFB idx 使用情况；
- deferred cleanup 队列长度。

session event 耗时：

- `EV_SES_PRE_UP`；
- `EV_SES_STARTED`；
- `EV_SES_FINISHING`；
- `EV_SES_PRE_FINISHED`。

超过 100ms 的 handler 建议打印 warning，便于定位批量上下线时的慢点。

### 9.13 新增修复优先级建议

第一阶段，低风险小补丁：

1. 修复 LCP Echo `ap_session_read_stats()` 返回值未检查；
2. 修复 triton timer 毫秒转纳秒换算；
3. 修复 shaper IFB idx 释放顺序；
4. 增加 L2TP UDP sndbuf/rcvbuf 配置；
5. 增加关键 EAGAIN/netlink/queue 指标。

第二阶段，协议可靠性修复：

1. 修复 L2TP `EAGAIN` 被当成发送成功的问题；
2. L2TP send_queue/rtms_queue 增加上限；
3. peer receive window 增加本地 cap；
4. HELLO 去重；
5. rtimeout/hello timer 增加 jitter。

第三阶段，架构稳健性：

1. `rtnl_talk()` 增加 timeout；
2. shaper netlink 操作异步化或限流；
3. tunnel 删除时分批清理 session；
4. L2TP read loop 加处理预算；
5. 完善 per-tunnel/per-session 诊断 CLI。

### 9.14 新增可能根因链路

除公网入口压力外，源码层面新增两个值得重点验证的放大链路。

链路 A：L2TP UDP `EAGAIN` → 控制面状态错误推进 → tunnel 批量删除

```text
公网风暴 / 内核 UDP buffer 压力
→ sendto(EAGAIN)
→ 代码返回成功
→ L2TP Ns 推进，packet 进入 rtms_queue
→ 实际包没发出
→ rtimeout 重传
→ 多 tunnel 同步重传
→ max_retransmit
→ tunnel 删除
→ tunnel 下所有 session 掉线
```

链路 B：shaper/netlink 阻塞 → triton worker 延迟 → LCP/L2TP timer 误判

```text
批量上线/下线/time-range/CoA
→ shaper 同步 TC netlink 操作
→ rtnl_talk 阻塞或排队
→ worker 被占用
→ timer/fd handler 延迟
→ Echo Reply 或 L2TP ACK 处理变慢
→ LCP timeout / L2TP retransmit 超限
→ 批量掉线
```

这两条链路建议与第六章证据清单合并验证。由于当前现场无私有 accel-ppp 文件日志，以下内部关键词只能作为后续启用详细日志或抓包后的验证项，不能作为现有 journal 已确认事实：

- `l2tp: buffer overflow (packet lost)`；
- `retransmission #`；
- `no acknowledgement ... deleting tunnel`；
- shaper/RTNETLINK/TC 错误；
- `failed to get interface statistics`；
- 批量上下线窗口内系统 CPU、softirq、netlink 和日志 IO 峰值。
