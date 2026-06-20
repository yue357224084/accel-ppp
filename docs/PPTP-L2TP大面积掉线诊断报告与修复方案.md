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

## 三、按线上日志进一步收敛后的候选原因

经过 `183.131.35.88` 日志验证后，第三章只保留仍有线上证据或仍直接影响源码/配置修复的主线。其它“源码上可能发生但本次日志不支持”的项目移到第四章降级/排除项，避免候选原因过多。

### 3.1 公网全暴露 + 弱入口保护 + UDP/1701 探测（最高优先级）

这是当前 `docs/l2` 配置下最需要优先确认的共同压力源。

依据：

- 主机是公网 IP；
- Docker host network 暴露服务；
- PPTP TCP 1723、L2TP UDP 1701、IPSec UDP 500/4500 对公网开放；
- `client-ip-range=0.0.0.0/0`；
- `connlimit` 未启用；
- `max-starting=400` 允许较大的 starting backlog；达到上限后新连接会被拒绝/关闭，但它是背压阀，不是堆积根因；堆积根因通常是认证、协商、控制面或系统资源导致 starting session 不能及时转为 active/finished；
- PSK 弱，公网 `%any` 接入；
- strongSwan 只对 IKE 有 DoS 保护，PPTP 和 accel-ppp L2TP/PPP 后续路径仍可能被建连/认证风暴冲击；
- `183.131.35.88` 在 2026-05-22 全天有 227 条 `[UFW BLOCK] ... UDP ... DPT=1701`，说明 L2TP 入口确实被公网探测/拦截。

它可以解释：

- accel-ppp 不重启；
- PPTP/L2TP 同时受影响；
- 个别用户不掉；
- 诱发 `single-session=replace`、starting session 堆积，以及后续 L2TP/LCP/shaper 等二级风险。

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

当前已经确认公网 UDP/1701 探测存在；但现有日志不能证明强烈认证失败风暴或 strongSwan 直接触发。修复上仍应优先做入口保护和速率限制，因为这是减少重连/替换风暴的上游手段。

---

### 3.2 同账号秒级重连触发 `single-session=replace` 批量替换（已被 journal 支持）

当前配置：

```ini
single-session=replace
```

`183.131.35.88` 的 `journalctl -u accel-ppp` 已看到同一批 username 在秒级反复断开/建立，并且部分 username 在不同 client IP 间切换。例如 `2026-05-22 04:46` 这一分钟内有 58 条连接建立、53 条断开连接；`04:40-04:49` 十分钟内有 544 条连接建立、936 条断开连接。

因此它不再只是推测，而是当前最明确的线上现象：同账号新连接会主动替换旧连接。需要继续追问的是“为什么同账号会秒级重连”，可能来自客户端拨号器、出口 NAT/运营商链路抖动、公网入口压力或协议层黑洞。

修复方向：

- 增加 replace 诊断日志：old/new session、username、old/new client IP、replace 触发原因；
- 增加同 username 短时间 replace 计数和告警；
- 可选增加 replace 冷却/抖动，避免同账号秒级抖动导致旧会话连续被踢；
- 从配置侧评估是否需要从 `replace` 改为更保守策略，或只对特定业务账号允许 replace。

---

### 3.3 PPTP GRE / L2TP UDP / 防火墙 / 上游网络抖动（仍需保留）

PPTP 控制面是 TCP 1723，数据面依赖 GRE；L2TP/IPSec 依赖 UDP 500/4500/1701 与内核 xfrm/strongSwan 状态。公网环境下，如果 GRE、UDP、防火墙、上游链路或 NAT 状态异常，会出现：

- PPTP/L2TP 都有掉线；
- 进程不重启；
- 个别用户不掉；
- 掉线集中在某些来源、地区、运营商或客户端设备；
- 同一 username 在不同 client IP 间快速切换。

当前线上检查已经排除/降低了一部分：

- `nf_conntrack_count=125437`、`nf_conntrack_max=25000000`，不支持 conntrack 表耗尽；
- `pptp`、`gre`、`l2tp_ppp`、`l2tp_core`、`xfrm_user` 模块已加载，不支持内核模块缺失；
- 当天未见 conntrack/netlink/buffer 明确内核告警。

但上游 ACL、GRE/UDP 实际丢包、客户端出口 NAT/运营商抖动无法仅靠当前 journal 排除，仍需抓包或外部链路侧证据。

---

### 3.4 L2TP 控制面源码稳健性问题（作为修复方向保留，不作为已证根因）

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

如果 UDP 丢包、ACK 延迟、系统调度延迟、send buffer 压力、iptables 压力或入口风暴存在，L2TP tunnel 会因控制 ACK 长时间收不到而被删除。一个 L2TP tunnel 下可能有多个 session，因此能解释“一片一片掉”。

需要明确 `[l2tp] timeout` 的语义：它是 L2TP tunnel/session **建立阶段**的协商超时。源码中 tunnel 建立成功后会删除 `timeout_timer`，已建立 tunnel 的存活不靠 `timeout`。已建立 tunnel 的保活/控制面容忍度主要由 `hello-interval` 与可靠控制报文重传参数 `rtimeout`、`rtimeout-cap`、`retransmit` 决定。

但当前线上日志不能证明该项已经发生：`/var/log/accel-ppp/*.log` 为空，`journalctl -u accel-ppp` 没有 L2TP 内部日志。因此它从“高优先级候选根因”降为“源码稳健性修复方向”。后续只有启用有效日志或抓包后看到以下关键词，才可重新提升为直接根因：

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

同时保留源码修复点：L2TP `sendto(EAGAIN)` 被记为 packet lost 且返回成功。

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

### 3.5 LCP Echo / 接口统计健壮性问题（作为源码修复方向保留，不作为已证根因）

当前配置：

```ini
lcp-echo-interval=60
lcp-echo-timeout=180
lcp-echo-failure=10
```

当前代码中，`lcp-echo-timeout` 非 0 时会先基于入站包统计判断是否需要发 Echo；超过 timeout 后才按 interval 发 Echo；发送 Echo 后仍会用 `lcp-echo-failure` 作为断线阈值。这与 man page 的“timeout 模式下 failure 不使用”描述不完全一致。

LCP Echo 是 PPTP/L2TP 共同 PPP 层出口。业务流量黑洞、GRE/UDP 异常、系统 timer 延迟，都可能最终表现为 `lcp: no echo reply`。但当前线上日志没有 LCP 内部终止原因，不能证明本次直接由 LCP Echo 超时触发。

源码中还有一个需要注意的交互风险：`send_echo_request()` 在 `lcp-echo-timeout` 模式下调用 `ap_session_read_stats()` 后没有检查返回值，随后直接读取 `stats.rx_packets`。如果 `ap_session_read_stats()` 失败，`stats` 可能未初始化，可能导致 Echo 判断异常：本不应发 Echo 时发了 Echo，或本应发 Echo 时跳过。若日志中出现 `failed to get interface statistics`，不仅要按 netlink/accounting 问题看，也要联想到 LCP Echo timeout 判断可能被干扰。

因此保留的不是“LCP Echo 批量超时”这个根因，而是源码健壮性修复：`send_echo_request()` 应检查 `ap_session_read_stats()` 返回值，避免统计读取失败时使用未初始化 `stats` 影响 Echo 判断。

若后续启用有效日志，以下关键词才作为直接证据：

```bash
journalctl -u accel-ppp --since 'YYYY-MM-DD HH:MM' --until 'YYYY-MM-DD HH:MM' --no-pager | grep -Ei "lcp.*echo|lcp: no echo reply|echo.*timeout|TERM_LOST_CARRIER|terminate"
```

如果大面积掉线窗口内 PPTP/L2TP 都集中出现 `lcp: no echo reply`，应优先查公网链路、GRE/UDP、防火墙/conntrack、系统负载，而不是只调 echo 参数。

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
| 同账号秒级重连触发 `single-session=replace` 批量替换 | 已确认/高 | journal 已见同 username 秒级反复断开/建立和跨 client IP 切换，是当前最明确的线上现象 |
| 公网全暴露 + 弱入口保护 + UDP/1701 探测 | 高 | 已见 UDP/1701 UFW BLOCK；作为上游压力源和入口保护修复主线保留 |
| PPTP GRE / L2TP UDP / 防火墙 / 上游抖动 | 中高 | conntrack 表耗尽和模块缺失已排除；上游 ACL、GRE/UDP 丢包、客户端出口抖动仍需抓包/外部证据 |
| L2TP 控制面源码稳健性 | 中/修复项 | 当前无日志证明重传超限已发生，但 `EAGAIN` 语义、socket buffer、队列上限仍值得修复 |
| LCP Echo / 接口统计健壮性 | 中/修复项 | 当前无日志证明 LCP Echo 批量超时；保留 `ap_session_read_stats()` 返回值检查修复 |
| shaper/tc/netlink 压力 | 低/中低 | 04 点和当天 journal 未见 shaper/netlink/接口统计告警；仅作为批量重连放大器和性能优化项 |
| conntrack 表耗尽 | 排除 | 当前 `nf_conntrack_count=125437`、`nf_conntrack_max=25000000`，且无 conntrack 告警 |
| GRE/PPTP/L2TP 内核模块缺失 | 排除 | `pptp`、`gre`、`l2tp_ppp`、`l2tp_core`、`xfrm_user` 已加载 |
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

### 9.0 第九章审核结论和上线分级

对第九章修复方向再次审核后的总体结论是：**大方向正确，绝大多数问题确实存在或具备合理风险依据，整体符合正常 L2TP/PPTP/PPP 工程实现思路；但不能把本章所有建议当成一次性可直接上线的补丁清单**。其中一部分是低风险明确 bugfix，一部分会改变协议时序、队列行为、session 生命周期或 shaper 异步执行模型，必须压测和灰度。

#### 9.0.1 按风险和上线方式分类

| 类别 | 修复项 | 审核结论 |
|------|--------|----------|
| 明确 bugfix / 低风险小补丁 | LCP Echo `ap_session_read_stats()` 返回值检查、shaper IFB `idx` 先 remove 后 free、`idx_map` 使用 `1UL`、L2TP/PPP OOM 和长度检查、关键指标和日志 | 建议优先修，通常不影响正常 L2TP/PPTP/PPP 使用 |
| 配置能力 / 可观测性增强 | L2TP UDP sndbuf/rcvbuf 配置、PPTP echo/TCP keepalive、L2TP/shaper/replace 诊断 CLI 和统计 | 可上线但默认应保守或关闭，生产按并发和内存预算灰度启用 |
| 协议状态机和队列语义改造 | send_queue/rtms_queue 上限、peer-window-cap、HELLO 去重/降敏、ICRQ/OCRQ 拒绝语义、LCP Echo 防抖/jitter | 方向正确，但会改变控制面时序，必须做大并发、弱网、重传和兼容性压测 |
| 架构和生命周期改造 | shaper netlink 异步化、`rtnl_talk()` timeout、tunnel 分批清理、`single-session=replace` 移出全局锁、pppd_compat 队列生命周期 | 风险最高，必须单独设计、灰度和保留回滚方案 |

#### 9.0.2 二次审核发现：部分建议已在 commit `dfd7fcaa` 中实现

对当前工作区源码（HEAD cbfd5a38）的二次深入复核发现：**第九章提出的部分修复建议已经在 commit `dfd7fcaa`（2026-05-28, "fix(l2tp): harden control-plane retry handling"）中实现**，包括：

- **L2TP `sendto(EAGAIN)`**：已实现 `L2TP_SEND_AGAIN`（-2）返回码，`push_sendqueue` 遇到 `L2TP_SEND_AGAIN` 时会 break 循环、不推进 `Ns`、不移动 packet 到 `rtms_queue`，并通过 `MD_MODE_WRITE` 注册 EPOLLOUT 回调等待 socket 可写后重试；
- **LCP Echo `ap_session_read_stats()` 返回值检查**：已对 `stats` 做 `= {}` 零初始化，并检查返回值 `== 0` 后才刷新 activity；
- **shaper IFB `idx` 释放顺序**：已改为先 `remove_limiter()`（保存 `idx` 到局部变量），再 `free_idx()`；
- **shaper `idx_map` 位操作**：已从 `1 <<` 改为 `1UL <<`；
- **LCP 报文长度检查**：LCP 入口已增加 `len > buf_len - 2` 截断检查；
- **triton timer 毫秒转纳秒**：已从 `* 1000` 修正为 `* 1000000`。

因此，文档中与上述修复项对应的章节（9.1、9.5、9.8、9.11、9.14.6 部分、9.14.9）描述的原始问题已在当前代码中得到修复。以下各节中对这些问题的 "审核补充" 可能存在滞后——**已修复项不作为 "待上线" 问题处理**，但保留作为诊断记录和回归参考。其余未修复项的审核补充保持有效。

#### 9.0.3 二次审核总原则

需要特别注意：

- 第九章提出的链路 A/B 仍是"源码层面可能放大链路"，不是当前线上 journal 已证明的直接根因；
- `EAGAIN`（已修复）、队列上限、HELLO 降敏、replace cooldown、shaper timeout/异步化等改动如果实现不当，可能在大量 L2TP/PPTP 用户场景下引入新的接入失败、误踢、队列堆积、内存压力或 TC 规则残留；
- 任何涉及 L2TP `Ns/Nr`、可靠控制消息丢弃、PPP Echo 判死、session 引用生命周期、IFB idx 复用的改动，都不应直接生产全量上线；
- 推荐推进方式是：先做确认未修复的明确 bugfix 和观测增强，再做可配置灰度项，最后单独推进协议状态机和架构改造。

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

> **第三轮审核修订**（已在 commit `dfd7fcaa` 中实现）：
>
> 1. `EAGAIN` 不能简单映射为 `-1`（fatal error），因为 `l2tp_tunnel_disconnect()` 会删除整个 tunnel，误判致命错误比静默丢弃后果更严重。应定义三类返回值：
>    - `0`：发送成功；
>    - `L2TP_SEND_AGAIN = -2`：socket 暂时不可写，非致命；
>    - `-1`：真正 fatal send error（如 `EPIPE`、`ENOTCONN`）。
>
> 2. `push_sendqueue()` 遇到 `L2TP_SEND_AGAIN` 时应停止本轮发送、不移动 packet 到 `rtms_queue`、不推进 `Ns`，等待 socket 恢复可写后重新尝试。
>
> 3. EPOLLOUT 方案可行：triton 已支持读写事件共存（`MD_MODE_WRITE`），其他模块（如 `ipoe`）已有使用先例。实现路径为：`EAGAIN` 时注册 `MD_MODE_WRITE`，write-ready 回调中重新 flush `send_queue`，写完后恢复 `MD_MODE_READ`。
>
> 4. 风险评估：EPOLLOUT 方案增加一次系统调用开销，但对公网风暴场景（短时大量 EAGAIN）收益远大于开销。需注意 write-ready 回调中如果再次遇到 EAGAIN，应重新注册而非无限循环。
>
> **二次审核确认**：当前工作区代码已完整实现上述修复。`accel-pppd/ctrl/l2tp/packet.c:571` 返回 `L2TP_SEND_AGAIN`；`l2tp.c:768-773` 在 `push_sendqueue` 中正确 break 而不推进 Ns；`retransmit_head`（2318 行）和 `send_ZLB`（2398 行）同样处理了 `L2TP_SEND_AGAIN`。二次审核不再将该修复列为待办，已有实现也不再需要额外 "上线分级" 判断。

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

审核补充：该项作为“配置能力”是合适的，但不建议默认直接使用 4MB。Linux 可能对 `SO_SNDBUF/SO_RCVBUF` 做倍增和上限裁剪，且 per-tunnel socket 若按数千 tunnel 计算会带来明显内存压力。建议默认保持系统默认值，生产先从 512KB/1MB 级别灰度，并结合在线 tunnel 数、RSS、`net.core.rmem_max/wmem_max` 和 `getsockopt()` 回读值评估。

#### 9.2.1 2026-06-18 现场复核后的收紧实现

2026-06-18 的二次现场证据已经证明，`1701` 主 socket 才是当前最明确的第一现场：

```text
UNCONN 4195584 0 122.246.5.130:1701 0.0.0.0:*
skmem:(r4195584,rb4194304,...,d50711)
```

结合 `/proc/net/snmp` 中 `Udp InErrors ~= RcvbufErrors`，可以确认本次问题的最强证据链是：

- `1701` 主 socket 接收队列被打满；
- `1701` 主 socket 已产生大量 drop；
- 单纯调大 `sysctl` 和重启 `strongSwan` 不能替代 `accel-ppp` 对主 socket 的显式 buffer 控制。

基于这组证据，当前工作区已落地**收紧后的安全实现**，不是“一次性把 server 和 per-tunnel 都调大”，而是：

- 新增 `[l2tp] udp-rcvbuf`、`udp-sndbuf` 配置项；
- 新增 `l2tp_parse_sockbuf_opt()`，使用 `strtol()` 做严格解析，并限制范围为 `64KB ~ 64MB`；
- 新增 `l2tp_apply_server_sockbuf()`，仅对 **L2TP server socket** 设置 `SO_RCVBUF/SO_SNDBUF`；
- 启动时通过 `getsockopt()` 回读并记录 `server SO_RCVBUF/SO_SNDBUF` 的实际生效值；
- **不对 per-tunnel UDP socket 应用大 buffer**，避免在线 tunnel 数较高时发生内存线性放大。

当前工作区代码位置：

- `accel-pppd/ctrl/l2tp/l2tp.c:90-91`：新增 `conf_udp_rcvbuf/conf_udp_sndbuf`
- `accel-pppd/ctrl/l2tp/l2tp.c:226-285`：新增 `l2tp_parse_sockbuf_opt()` 与 `l2tp_apply_server_sockbuf()`
- `accel-pppd/ctrl/l2tp/l2tp.c:4994`：在 `start_udp_server()` 中对 server socket 应用 buffer
- `accel-pppd/ctrl/l2tp/l2tp.c:5394-5398`：在 `load_config()` 中解析 `udp-rcvbuf/udp-sndbuf`

#### 9.2.2 2026-06-18 上线回归补充

- 首次上线时现场曾出现：

```text
/usr/sbin/accel-pppd: symbol lookup error: /usr/lib64/accel-ppp/libl2tp.so: undefined symbol: log_info
```

- 根因不是 `udp-rcvbuf/udp-sndbuf` 配置本身，而是模块内误用了未导出的 `log_info()` 符号；
- 本项目模块可安全使用的全局日志接口是 `log_error/log_warn/log_info1/log_info2/log_debug`，定义见 `accel-pppd/log.h`；
- 因此 `l2tp_apply_server_sockbuf()` 中的观测日志必须使用 `log_info1()`，否则 `libl2tp.so` 在 `dlopen()` 时会直接失败，表现为 `accel-ppp.service` 反复重启且无 `1701` 监听。

推荐配置：

```ini
[l2tp]
udp-rcvbuf=8388608
udp-sndbuf=8388608
```

推荐配套 sysctl：

```bash
sysctl -w net.core.rmem_max=33554432
sysctl -w net.core.wmem_max=33554432
sysctl -w net.core.rmem_default=4194304
sysctl -w net.core.wmem_default=4194304
sysctl -w net.ipv4.udp_rmem_min=262144
sysctl -w net.ipv4.udp_wmem_min=262144
```

上线后必须验证：

```bash
journalctl -u accel-ppp | grep -E "l2tp: server SO_(RCVBUF|SNDBUF)|invalid udp-|out of range"
ss -u -a -n -m | egrep -A2 '122.246.5.130:1701'
cat /proc/net/snmp | egrep 'Udp:'
```

验收标准：

- `journalctl` 能看到 `server SO_RCVBUF/SO_SNDBUF` 实际回读值；
- `1701` 主 socket 的 `rb` 大于原始默认值，且掉线窗口内不再长期 `r≈rb`；
- `1701` 主 socket 的 `d` 不再像此前一样快速增长到万级；
- `Udp RcvbufErrors` 增速明显下降。

审查结论补充：

- 这版实现的主要正面影响是把“显式 buffer 配置能力”收敛到最关键的 `1701` 主 socket；
- 它避免了对 per-tunnel socket 统一调大的内存放大风险；
- 当前剩余风险主要是：如果 `8MB` 级别的 server buffer 仍然会被打满，后续仍需结合 9.1 的 `EAGAIN` 语义修复和 1385 行所述的 `UDP/1701` 入口限速一起治理。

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

> **第三轮审核修订**：
>
> 1. 队列上限不能实现为“队列满就统一丢弃”。`StopCCN`、`CDN` 等关闭类控制消息是 L2TP 正常释放资源和避免 peer 持续重传的必要消息，简单丢弃会放大对端重传，并可能违反 RFC 2661 对控制消息可靠传输的设计意图。
>
> 2. 建议按消息类型分级：
>    - **最高优先级**：`StopCCN`、`CDN`、对已存在控制消息的 ACK，不应因普通队列水位直接丢弃；
>    - **中优先级**：`SCCRP/SCCCN/ICRP/ICCN/OCRP/OCCN` 等状态推进消息，应尽量发送，但在异常高水位时可以触发限流或拒绝新建 session；
>    - **低优先级**：`HELLO`，可以去重、跳过或延后。
>
> 3. `peer-window-cap` 是本端发送策略限制，协议上可以小于 peer 声明窗口；但不要过低，否则会人为降低 tunnel 吞吐，批量上线时反而拉长控制面排队时间。建议默认不低于 `16`，生产值可在 `32~256` 之间按规模压测。
>
> 4. 对新建 `ICRQ/OCRQ` 的 backpressure 优先级高于丢弃已排队的关闭类消息；也就是说，队列高水位时应优先拒绝/延后“新建”，而不是阻断“释放”。

审核补充：本地 `peer-window-cap` 不违背协议，本端可以少用对端声明的 receive window；但不能静默丢弃关键可靠控制消息。队列高水位时应优先对新建 session 做 backpressure/拒绝，对 HELLO 做去重或跳过，StopCCN/CDN/SCCRQ/ICRQ/ICRP/ICCN 等关键控制消息应尽量保留或返回明确错误。该项必须通过大并发 L2TP、弱网、ACK 延迟和 peer window 满场景压测。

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

审核补充：jitter 建议先作用于首次 HELLO、首次 LCP Echo 或低优先级保活，避免一开始就改变核心 retransmit 语义。HELLO 降敏的副作用是真实死 tunnel 发现可能变慢，因此应配置化或采用很小抖动范围。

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

> **第三轮审核结论**：该修复方向成立且风险低。`ap_session_read_stats()` 失败时，adaptive Echo 应退化为普通 LCP Echo，而不是使用未初始化统计值继续做 adaptive 判断。这符合 RFC 1661 对 LCP Echo 的语义：Echo 是链路活性检测机制，接口统计只是本实现的本地优化，不应改变协议正确性。

审核补充（二次审核更新）：该修复已在当前代码中实现（`stats = {}` 零初始化 + `ap_session_read_stats() == 0` 返回值检查），**无需额外修改**。修复后统计读取失败时不会再错误刷新 activity，这是正确行为。部分原本被未初始化值“误保活”的异常 session 可能更快进入 LCP Echo 检测路径，这是正确行为，不应视为负面影响。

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

> **第三轮审核修订**：
>
> 1. grace window 应与 `lcp-echo-interval`、`lcp-echo-failure` 关联，不能固定加很大的宽限，否则会显著延迟真实故障检测。建议初始值取 `min(2s, lcp-echo-interval / 10)`，或只在检测到 worker/event-loop 延迟超过阈值时临时启用。
>
> 2. 判死逻辑更稳妥的条件是：“`echo_sent > failure` 且距离最后一次 Echo Request 已超过 `interval + grace`，且最近没有数据/控制输入活动”。这样能覆盖“Echo Reply 已到 fd 但 handler 尚未执行”的窗口。
>
> 3. `send_echo_request()` 开头跳过 `terminating/terminated` session 是合理防御，但需确认其它路径仍有 termination timeout/cleanup 兜底，避免因跳过 timer 导致异常 session 永久挂起。
>
> 4. 不建议为这个问题调整 triton 全局“timer 优先于 fd handler”的调度顺序；全局调度语义影响面过大，应优先在 PPP/LCP 层做局部防抖。

审核补充（二次审核更新）：防抖方向合理，但 grace window 不宜过大，否则会延迟真实死链路回收。`send_echo_request()` 开头的 terminating/terminated 跳过判断尚未在代码中实现，9.6 整体仍为未完成项。“Echo Reply 已到 fd 但 timer 先执行”的误杀，而不是掩盖真实链路故障。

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

> **第三轮审核修订**：
>
> 1. `rtnl_talk()` 超时不是简单“返回失败”即可。超时发生时，用户态不知道内核是否已经执行了部分 TC 操作，可能出现“用户态认为失败、内核实际成功”或“部分成功”的状态不一致。因此超时后必须关闭并丢弃当前 netlink socket，不得放回缓存；后续应通过重新 dump/核对 TC 状态或 deferred cleanup 收敛。
>
> 2. shaper 异步化不宜作为第一阶段普通修复。异步 install 会产生 session 已上线但限速尚未安装的窗口；异步 remove 会延长 IFB/class/filter 占用时间，并与 `idx` 复用逻辑耦合。更稳妥顺序是：先加耗时统计、超时保护、分批限流和失败回滚，再评估专用 worker queue。
>
> 3. install 失败的默认策略需要明确：如果限速是强制计费/风控能力，建议默认终止 session 或阻止上线；如果限速只是 best-effort，可配置为允许上线但记录告警。不能在没有配置语义的情况下静默放行。
>
> 4. remove 失败不应阻塞 session 永久结束，但必须进入 deferred cleanup/retry，并记录 ifindex、ifname、idx、TC handle、errno 和耗时，避免残留状态影响后续用户。

审核补充：建议分阶段推进。第一阶段只加耗时统计、errno、warning 和慢 handler 指标，风险最低；第二阶段再增加 `nl-timeout-ms`，并注意 timeout 后内核侧操作可能已成功、旧 ACK 不能污染后续 netlink 请求；第三阶段才考虑 shaper 专用 worker queue。异步化涉及 session 生命周期、ifindex 复用、idx 复用和 deferred cleanup，不能直接全量上线。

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

> **第三轮审核修订**（已在 commit `dfd7fcaa` 中实现）：
>
> 1. 调整顺序时不要在持有 `shaper_lock` 的情况下执行 `remove_limiter()`，因为 TC/netlink 操作可能阻塞，持锁执行会放大全局 shaper 临界区。
>
> 2. 推荐顺序是：先在无 `shaper_lock` 状态下执行 `remove_limiter()`，随后短暂加写锁 `free_idx()` 并从链表删除。
>
> 3. 该方案的副作用是批量 finishing 期间 idx 释放会延后，可能短暂耗尽 IFB idx；但这比"老 session 误删新 session limiter"更可控。若规模很大，应配合 idx 水位监控和 deferred cleanup。

审核补充（二次审核更新）：**该修复已在当前代码中实现**。`ev_ppp_finishing()` 已改为：先保存 `idx` 到局部变量，在无锁状态下执行 `remove_limiter(ses, idx)`，再进入锁内 `free_idx(idx)` 和删除列表项。`idx_map` 位操作也已从 `1 <<` 改为 `1UL <<`。无需额外修改。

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

> **第三轮审核修订**：
>
> 1. 不建议无条件强制启用 PPTP echo。PPTP echo 检测的是 TCP 控制面；在部分 NAT、运营商链路或中间设备异常场景下，可能出现 GRE/PPP 数据面仍可用但控制面 echo 抖动，导致比 LCP Echo 更早断开仍可工作的会话。
>
> 2. 如果启用，建议从更保守参数开始，例如 `echo-interval=60`、`echo-failure=3~5`，并结合现场掉线窗口抓包确认 PPTP Echo Request/Reply 行为。`30/3` 可作为较敏感配置，但不应作为默认强制值。
>
> 3. TCP keepalive 也不应默认强制启用。它依赖内核 TCP 保活语义，穿越 NAT 时可能改善空闲连接保活，也可能因为 NAT 映射、运营商设备或防火墙策略导致误判。建议作为显式可选配置，并记录实际内核 keepalive 参数。
>
> 4. PPTP echo 与 LCP Echo 同时启用时，最终断线由更早判定失败的一层触发。运维文档需明确：PPTP echo 是控制面健康检查，LCP Echo 是 PPP/GRE 数据面健康检查，二者不是互相替代关系。

审核补充：该项应定位为控制面死连接清理和可观测性增强，不是 GRE/PPP 数据面稳定性的替代修复。`echo-interval=30`、`echo-failure=3` 对弱网、跨 NAT、慢链路用户可能偏激进，建议灰度启用并观察误断率；TCP keepalive 也应作为可选配置增强。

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

> **第三轮审核结论**：这是明确源码 bug，但影响范围主要是非整秒 timer。整数秒 timer 不受影响，因此不能把当前 PPTP/L2TP 批量掉线直接归因于该 bug。修复时应同时审计使用毫秒级 period 的调用点，并在 `triton_timer_mod()` 附近补充注释，明确 `period` 单位是毫秒、`tv_nsec` 单位是纳秒。

审核补充（二次审核更新）：该 bug 已在当前代码中修复。commit `dfd7fcaa` 将 `timer.c:187` 从 `* 1000` 修正为 `* 1000000`。所有非整秒 timer 只有 RADIUS acct_interim_jitter 路径（`radius/acct.c:259-262`），其余 timer 的 `period` 均为整千毫秒。修复前已无需额外全局审计。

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

> **第三轮审核修订**：
>
> 1. `show l2tp tunnels` 在 1000+ tunnel 场景下不能一次性无过滤全量输出，否则 CLI 本身可能成为控制面压力源。应支持分页、过滤和 TopN，例如按 `send_queue_len`、`rtms_queue_len`、`retransmit`、`last_ack_age` 排序。
>
> 2. session event 耗时监控应默认轻量化：只维护原子计数、最大值、滑动窗口均值或直方图，不应为每个 session 保留长历史列表。
>
> 3. 慢 handler warning 必须限频，并且阈值可配置；建议默认只在超过较高阈值时打印日志，低成本指标可一直保留。
>
> 4. 对外观测建议分层：CLI 用于现场交互诊断；SNMP/Prometheus/文本状态文件用于持续监控；不建议把高频内部队列指标塞入 RADIUS Accounting。

### 9.13 新增修复优先级建议

第一阶段，已完成的修复（commit `dfd7fcaa`）和剩余的观测增强：

**已在当前代码中实现的修复：**
- LCP Echo `ap_session_read_stats()` 返回值检查（`stats = {}` + `== 0` 检查） ✅
- shaper IFB idx 释放顺序改为先 remove 后 free ✅
- shaper `idx_map` 位移使用 `1UL` ✅
- L2TP `EAGAIN` 返回 `L2TP_SEND_AGAIN`，`push_sendqueue`/`retransmit_head`/`send_ZLB` 正确处理 ✅
- triton timer 毫秒转纳秒换算从 `* 1000` 改为 `* 1000000` ✅
- LCP 报文入口增加 `len > buf_len - 2` 截断检查 ✅

**仍需补充的增强项：**
1. 补齐 L2TP/PPP 报文其他 OOM 和长度检查；
2. 增加关键 EAGAIN/netlink/queue/replace 指标；
3. 增加 shaper install/remove、`rtnl_talk()`、session event 慢日志。

第二阶段，默认保守的配置能力和轻量协议增强：

1. 增加 L2TP UDP sndbuf/rcvbuf 配置能力，但默认保持系统默认值，不默认 4MB；
2. PPTP echo/TCP keepalive 作为可选配置灰度启用，参数不宜激进；
3. HELLO pending 去重和首次 hello/LCP Echo timer 轻微 jitter；
4. `remove_limiter()` 对非 `ENOENT` 错误补 warning 和统计；
5. ICRQ/OCRQ 超限时在能安全解析 peer sid 的前提下尽量返回 CDN，并配合入口限速；
6. ICRQ/OCRQ 状态和模式判断收紧；
7. 同一 tunnel 内检查 `peer_sid` 唯一性。

第三阶段，必须压测/灰度的协议状态机修复：

1. L2TP send_queue/rtms_queue 增加上限和 backpressure；
2. peer receive window 增加本地 cap；
3. rtimeout/hello/LCP Echo timer 周期性 jitter；
4. LCP Echo 判死前 grace window；
5. tunnel 删除时分批清理 session；
6. L2TP read loop 加处理预算。

第四阶段，架构稳健性和生命周期改造：

1. `rtnl_talk()` 增加 timeout；
2. shaper netlink 操作异步化或限流；
3. `single-session=replace` 拆出全局锁外执行并增加 cooldown/等待超时；
4. `pppd_compat` 脚本超时、队列取消和 NULL 防御；
5. 完善 per-tunnel/per-session 诊断 CLI。

审核补充：第三、第四阶段不应与第一阶段小补丁混合成一个大变更。特别需要注意的是，**L2TP `EAGAIN` 改写已在 `dfd7fcaa` 中完成**，不应再重复归入第三阶段。队列上限、shaper timeout/异步化、`single-session=replace` 生命周期调整仍需大量 L2TP/PPTP 并发拨号、弱网丢包、重传、批量上下线、shaper time-range/change-all 和长稳压测。

### 9.14 继续补充的源码修复点

以下是进一步读代码后建议补充的修复点，重点目标不是证明它们已触发本次事故，而是降低公网风暴、同账号重连和批量上下线时的自放大风险。

#### 9.14.1 L2TP `HELLO` 不应在拥塞时成为删除 tunnel 的主因

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`：`l2tp_send_HELLO()`、`l2tp_tunnel_send()`、`l2tp_rtimeout()`。

当前 `HELLO` 作为普通可靠控制消息进入 `send_queue/rtms_queue`，若 peer window 满、ACK 延迟或本端 socket 短时拥塞，`HELLO` 也会参与重传计数；超过 `retransmit` 后 `l2tp_rtimeout()` 删除整个 tunnel。

建议：

- 如果 `rtms_queue` 非空或 send queue 高水位，跳过本轮 HELLO，避免低优先级保活与业务控制包竞争；
- 同一 tunnel 只允许一个 pending HELLO，重复 HELLO 去重；
- 因 HELLO 触发的超时可使用更宽松阈值或单独计数，避免把短时控制面拥塞直接升级为 tunnel 删除；
- 指标中区分 “HELLO retransmit timeout” 和 “业务控制包 retransmit timeout”。

副作用：真实死 tunnel 的发现可能变慢，因此应只对 HELLO 降敏，不影响 StopCCN/CDN/SCCRQ/ICRQ 等关键控制消息。

#### 9.14.2 ICRQ/OCRQ 超限时不要静默丢弃，应尽量发送 CDN

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`：`l2tp_recv_ICRQ()`、`l2tp_recv_OCRQ()`、`l2tp_tunnel_send_CDN()`。

当前在 `ap_shutdown`、`max-starting`、`max-sessions`、`connlimit` 命中时直接 `return 0`。对端看起来像控制包丢失，可能持续重传 ICRQ/OCRQ，把容量不足放大成控制面重传风暴。

建议：

- 已能解析 `Assigned_Session_ID` 时，返回 CDN，Result Code 使用资源不足/管理拒绝语义；
- 对无效请求仍可丢弃，但需 rate-limit 日志；
- 增加计数：`icrq_dropped_max_starting`、`icrq_rejected_max_sessions`、`icrq_rejected_connlimit`。

副作用：短期下行控制包会增加；部分客户端收到明确拒绝后可能立即重试，需要配合入口限速或客户端退避。

#### 9.14.3 ICRQ/OCRQ 状态和模式判断需要收紧

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`：`l2tp_recv_ICRQ()`、`l2tp_recv_OCRQ()`。

当前判断形如：

```c
if (conn->state != STATE_ESTB && conn->lns_mode)
if (conn->state != STATE_ESTB && !conn->lns_mode)
```

这只在“非 ESTB 且某模式”下拒绝。建议复核 LNS/LAC 模式语义，改为同时满足：

- tunnel 必须 `STATE_ESTB`；
- 消息类型必须符合当前 tunnel 模式；
- 错误模式/错误状态返回明确日志和可选 CDN。

这能减少乱序、延迟或异常设备在半建立 tunnel 中创建 PPP session 的机会。

#### 9.14.4 同一 tunnel 内应检查 `peer_sid` 唯一性

代码路径：`accel-pppd/ctrl/l2tp/l2tp.c`：`l2tp_tunnel_alloc_session()`、`l2tp_recv_ICRQ()`、`l2tp_recv_OCRQ()`；当前 `sess_cmp()` 只按本地 `sid` 索引。

正常 L2TP Ns/Nr 去重能挡住同一控制包重传，但异常 peer 若用新 Ns 重发同一 call，可能创建多个本地 session 绑定同一个 peer sid。

建议：

- 在同一 tunnel 内新增按 `peer_sid` 查重；
- 重复时按 duplicate 处理或返回 CDN；
- 记录 peer 地址、tid、peer_sid、已有 local sid。

它可以减少重复 PPP 会话引发的认证冲突、IP 分配冲突、shaper 重复操作和 `single-session=replace` 连锁。

#### 9.14.5 L2TP `IP_PKTINFO` 获取失败时不能使用未初始化本地地址

代码路径：`accel-pppd/ctrl/l2tp/packet.c`：`l2tp_recv()`；`accel-pppd/ctrl/l2tp/l2tp.c`：UDP server read/SCCRQ 处理路径。

`l2tp_recv()` 通过 `recvmsg(..., MSG_PEEK)` 获取 `IP_PKTINFO`，但应确保 `pkt_info` 初始化并确认确实收到 `IP_PKTINFO`。多地址公网、VRF 或策略路由场景下，本地地址错误会导致 per-tunnel socket 绑定/回包异常。

建议：

- 初始化 `pkt_info`；
- 没拿到 `IP_PKTINFO` 时明确 fallback 到监听地址或拒绝并打日志；
- 增加计数 `pktinfo_missing`。

#### 9.14.6 L2TP/PPP 报文解析需要补齐 OOM 和长度防御

代码路径：

- `accel-pppd/ctrl/l2tp/packet.c`：`l2tp_recv()` 中 `attr = mempool_alloc(attr_pool)` 后直接 `memset()`；
- `accel-pppd/ppp/ppp_lcp.c`：`lcp_recv()` 对 `hdr->len` 和实际 `buf_size` 的统一边界检查不足。

建议：

- 所有 `mempool_alloc()` 后先判空；
- LCP 入口统一检查 `ntohs(hdr->len) <= ppp->buf_size - 2`，再进入各 code 分支；
- 畸形包只丢弃当前报文，不影响进程和其它 session。

这类修复对本次事故未必是直接原因，但能提升公网暴露服务面对异常包/扫描包的抗压能力。

#### 9.14.7 `single-session=replace` 不宜在全局 session 锁内做跨 context 终止

代码路径：`accel-pppd/session.c`：`ap_session_set_username()`。

当前持有 `ses_lock` 写锁遍历 session 时，会调用 `ap_session_ifdown()` 和 `triton_context_call()` 终止旧会话。重连风暴下，这会拉长全局锁临界区，并让新 session 等待旧 session finish。

建议：

- 锁内只收集需要替换的旧 session，并增加引用；
- 解锁后再执行 `ap_session_ifdown()` / `triton_context_call()`；
- 跳过已 `terminating/terminated` 的 session；
- 增加 replace wait 超时和日志：username、old sid、new sid、old/new calling-sid、等待耗时；
- 可配置 `replace-cooldown-ms`，限制同一 username 秒级反复替换。

这是与当前线上最明确现象最相关的源码修复点。

#### 9.14.8 LCP Echo timer 建议增加 per-session jitter

代码路径：`accel-pppd/ppp/ppp_lcp.c`：`start_echo()`。

批量重连后所有 session 的 `lcp-echo-interval` 高度同步，会造成 EchoReq、统计读取和超时判断同步尖峰。

建议：

- echo timer 首次启动增加 0~`lcp-echo-jitter` 随机延迟；
- 后续周期允许轻微 jitter；
- 新增配置：

```ini
[ppp]
lcp-echo-jitter=10
```

副作用是检测时间不再严格整齐，但能减少同步误杀和 CPU/netlink 尖峰。

#### 9.14.9 shaper `idx_map` 位操作应使用 unsigned long，避免 64 位移位 UB

代码路径：`accel-pppd/shaper/shaper.c`：`alloc_idx()`、`free_idx()`。

当前使用：

```c
1 << (idx % __BITS_PER_LONG)
```

`1` 是 `int`，在 64 位平台 shift >= 32 存在未定义行为或错误结果。建议改为：

```c
1UL << (idx % __BITS_PER_LONG)
```

并统一 `idx_map` 类型和 `ffs/ffsl` 使用。否则 IFB/class idx 可能重复或错误释放，批量上下线时会造成限速错绑或误删其它 session 的 TC class/filter。

#### 9.14.10 shaper install 失败应 rollback，remove 失败应进入 deferred cleanup

代码路径：`accel-pppd/shaper/limiter.c`：`install_limiter()`、`remove_limiter()`。

当前安装下行成功、上行失败时没有统一 rollback；删除 root/ingress/ifb class 的错误也基本被忽略。

建议：

- `install_limiter()` 任一步失败时清理已安装部分；
- 对 `EEXIST` 可先清理 accel-ppp 自己的 handle/class/filter 后重试；
- `remove_limiter()` 区分 `ENOENT` 和真正错误；
- 删除失败加入 deferred cleanup/retry 队列；
- 记录 ifname、ifindex、idx、handle、errno、耗时。

这能降低“半安装/残留 TC 状态 → 数据面黑洞 → LCP 超时 → 重连”的风险。

#### 9.14.11 `pppd_compat` 外部脚本应有执行超时、队列取消和 NULL 防御

代码路径：`accel-pppd/extra/pppd_compat.c`。

虽然当前线上脚本很轻，但源码层面仍建议修复：

- `ip-pre-up`、`ip-down`、`ip-change` 等同步等待路径增加超时配置，例如：

```ini
[pppd-compat]
script-timeout=5
```

- fork-limit 队列中的 `pd` 增加 queued 状态或引用计数，session finished 时先从 `queue0/queue1` 取消，避免唤醒已释放对象；
- `fill_env()` / `fill_argv()` 对 `username`、`calling_station_id`、`called_station_id` 做 NULL 防御，输出空字符串而不是依赖 libc 对 `%s(NULL)` 的行为。

这些修复可避免批量上下线时外部脚本或队列生命周期问题放大为 session finishing 堆积或进程异常。

#### 9.14.12 配置层应补齐有效日志和入口限速

当前线上 `/var/log/accel-ppp/*.log` 为空，导致无法确认协议级终止原因。配置建议：

```ini
[modules]
log_file
log_syslog

[log]
log-file=/var/log/accel-ppp/accel-ppp.log
log-fail-file=/var/log/accel-ppp/auth-fail.log
copy=1
level=3
```

同时建议配置/部署层：

- 修正 NAT MASQUERADE `iptables -C` 与 `-A` 参数不一致；
- 显式确认/放通 GRE `proto 47`；
- 对 UDP/1701、TCP/1723、UDP/500/4500 加 hashlimit/recent；
- 调高 `net.core.rmem_max/wmem_max` 后再配置 L2TP `udp-sndbuf/udp-rcvbuf`；
- 若暂不改源码，可先把 `[l2tp] rtimeout=2`、`hello-interval=180` 作为保守配置缓解，但不要把 `[l2tp] timeout` 当 established tunnel 保活参数。


### 9.15 新增可能根因链路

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

### 9.16 第三轮审核汇总：哪些建议可直接做，哪些需要调整

第三轮审核目标是检查第九章新增修复方向是否会引入新的协议风险、误杀风险或大规模部署副作用。结论如下。

#### 9.16.1 可作为低风险补丁优先合入

1. **LCP Echo `ap_session_read_stats()` 返回值检查**
   - 必须初始化 `struct rtnl_link_stats64 stats`；
   - 只有读取成功才使用 `rx_packets` 刷新 adaptive activity；
   - 读取失败时退化为普通 LCP Echo。

2. **triton timer 毫秒转纳秒修复**
   - `(period % 1000) * 1000` 应改为 `(period % 1000) * 1000000`；
   - 整数秒 timer 不受影响；
   - 需要单独审计非整秒 timer。

3. **shaper IFB idx 释放顺序调整**
   - 先 `remove_limiter()`，再 `free_idx()`；
   - 不要持有 `shaper_lock` 执行 netlink/TC 删除；
   - 注意批量 finishing 时 idx 可能短暂耗尽，需要指标观察。

4. **UDP socket buffer 可配置化**
   - 适合作为缓解项；
   - 必须 `getsockopt()` 回读实际值；
   - 需要提示 per-tunnel buffer 的内存成本，避免大量 tunnel 时盲目设过大。

#### 9.16.2 协议可靠性修复可做，但实现必须按审核约束调整

1. **L2TP `EAGAIN` 修复**
   - 方向成立，是最高优先级协议可靠性问题；
   - 不能把 `EAGAIN` 当 fatal error；
   - 必须引入 `OK / AGAIN / FATAL` 三态返回；
   - `AGAIN` 时不移动 packet、不推进 `Ns`；
   - 可通过 EPOLLOUT/write-ready 恢复发送。

2. **L2TP 队列上限**
   - 不能简单“满了就丢”；
   - 关闭类控制消息 `CDN/StopCCN` 应高优先级保留；
   - `HELLO` 可去重或跳过；
   - 新建 session 请求应在高水位时 backpressure；
   - `peer-window-cap` 默认不宜低于 `16`。

3. **LCP Echo grace window**
   - 可用于减少高负载下 fd handler 延迟造成的误杀；
   - 宽限应小且可配置，建议与 `lcp-echo-interval` 关联；
   - 不建议修改 triton 全局调度顺序。

4. **PPTP echo / TCP keepalive**
   - 可作为可选配置和诊断手段；
   - 不建议无条件默认强制启用；
   - PPTP echo 检测控制面，LCP Echo 检测数据面，二者同时启用会由更早失败的一层触发断线。

#### 9.16.3 需要谨慎设计，不能作为简单小补丁处理

1. **`rtnl_talk()` timeout**
   - timeout 后内核 TC 状态不确定；
   - 必须关闭并丢弃该 netlink socket；
   - 需要后续状态核对或 deferred cleanup 收敛；
   - 不能简单返回错误后继续复用 socket。

2. **shaper netlink 异步化**
   - 能降低 worker 阻塞，但会引入 session 上线与 limiter 安装之间的状态窗口；
   - 还会影响 idx 生命周期和 remove cleanup；
   - 建议先做耗时统计、超时保护、分批限流、失败回滚，再考虑专用 worker queue。

3. **大规模 CLI/诊断指标**
   - 指标本身必须轻量化、可限频；
   - CLI 必须支持分页/过滤/TopN；
   - 避免诊断命令在事故窗口成为新的控制面压力源。

#### 9.16.4 对当前事故结论的影响

第三轮审核没有推翻前文关于公网入口压力、重复重连、`single-session=replace`、日志缺失和配置缓解的主要结论，但进一步明确了两点：

1. 第九章新增修复项多数属于“降低批量掉线放大效应”的源码加固，不应被表述为已经由现场日志证明的直接根因；
2. 最值得优先验证和修复的源码链路是：
   - L2TP `sendto(EAGAIN)` 被当作发送成功；
   - shaper/netlink 同步阻塞放大 timer/fd handler 延迟；
   - LCP Echo adaptive stats 未初始化；
   - `single-session=replace` 在重连风暴下放大全局 session 锁和跨 context 终止成本。

因此，最终修复路线建议保持“三阶段”：先合入低风险正确性补丁和观测指标，再做 L2TP 控制面可靠性修复，最后处理 shaper/netlink 异步化、session replace 锁粒度和大规模诊断 CLI 等架构项。

### 9.17 `status=255/EXCEPTION` 与 `core.log` 为空的诊断补丁

2026-06-18 22:19 左右现场出现：

```text
accel-ppp.service: Main process exited, code=exited, status=255/EXCEPTION
```

`status=255` 与源码中的 `_exit(-1)` 高度吻合。当前运行期最值得关注的 `_exit(-1)` 路径集中在 triton 核心线程：

- `triton/md.c`：`md_run()` 创建线程失败、`md_thread()` 中 `epoll_wait()` 非 `EINTR` 失败；
- `triton/timer.c`：`timer_run()` 创建线程失败、`timer_thread()` 中 `epoll_wait()` 非 `EINTR` 失败；
- `triton/triton.c`：`triton_run()` 创建 worker 失败。

现场将 `[core] log-error` 从 `/dev/null` 改成 `/var/log/accel-ppp/core.log` 后，异常重启仍未产生内容，说明不能继续只依赖 `triton_log_error()`。原因是 `triton_log_error()` 在 `f_error` 未打开时直接返回；如果异常未命中这些路径、配置未被当前进程实际读取、文件打开失败、或退出发生在其他 `_exit()/abort()/signal` 路径，`core.log` 都可能为空。

为提高下一次事故的证据质量，新增 `triton_fatal_log(file, line, fmt, ...)`：

- 优先写入已打开的 `[core] log-error` 文件并 `fflush()`；
- 同步写入 `stderr`；
- 同步写入 `syslog(LOG_CRIT)`，让 `journalctl -u accel-ppp` 也能看到 fatal 退出点；
- 在上述 5 个 `_exit(-1)` 前调用，不改变原有退出语义。

上线后验证命令：

```bash
grep -n '^log-error=' /etc/accel-ppp.conf
systemctl restart accel-ppp.service
journalctl -u accel-ppp -n 100 --no-pager | grep -E 'accel-ppp fatal|fatal:'
tail -n 50 /var/log/accel-ppp/core.log
```

如果下一次仍只有 `status=255/EXCEPTION`，但 journal 和 `core.log` 均无 `fatal:`，则基本可以排除这 5 个 `_exit(-1)` 分支，后续应继续追查其他 `_exit(EXIT_FAILURE)`、`abort()`、SIGSEGV/SIGBUS/SIGABRT 或外部 kill/restart 路径。

### 9.18 `md:epoll_wait: Bad file descriptor` 的源码加固补丁

2026-06-20 09:46:55 现场进一步抓到：

```text
accel-ppp fatal:/root/accel-ppp/accel-ppp/accel-pppd/triton/md.c:78:
md:epoll_wait: Bad file descriptor
```

随后 systemd 记录：

```text
accel-ppp.service: Main process exited, code=exited, status=255/EXCEPTION
accel-ppp.service: Scheduled restart job, restart counter is at 10
```

这说明本次重启不是手工 `systemctl restart`，也不是 OOM 或普通 L2TP 参数问题，而是 **triton 的 `md` 线程在 `epoll_wait(epoll_fd, ...)` 上拿到了 `EBADF`，随后执行 `_exit(-1)`**。结合源码可得到更精确的结论：

- `triton/md.c` 自身没有正常关闭内部 `epoll_fd` 的路径；
- `md` 内部 `epoll_fd` 一旦出现 `EBADF`，更可能是：
  - 内部 `epoll_fd` 被其他代码误关；
  - 保存该 fd 的变量被内存破坏；
  - 或异常 restart/close 路径在未完成正确时序前关闭了关键 fd。

同时，2026-06-20 现场还出现过一个容易误判的现象：

- `journalctl -u accel-ppp` 能看到 fatal；
- `/var/log/accel-ppp/core.log` 仍可能为空；
- 但当前新进程通过 `/proc/<pid>/fd` 已确认确实打开了 `core.log`。

这说明 `core.log` 为空并不能否定 fatal 已发生，更可能表示：**旧进程在 fatal 当时，长期持有的 `f_error` 文件句柄本身已异常、被误关，或已失去可靠写入能力**。

针对这条新的重启链路，当前工作区补充了第二轮源码加固，重点不是“掩盖错误继续运行”，而是：

1. **降低内部 epoll fd 被误关的概率**

   - `triton/md.c` 和 `triton/timer.c` 的内部 `epoll_fd` 从默认低位 fd 改为：
     - 创建后显式设置 `FD_CLOEXEC`；
     - 再尽量通过 `F_DUPFD_CLOEXEC` / `F_DUPFD` 移动到 `>=1024` 的高位 fd 区间；
   - 启动时记录：

   ```text
   md: internal epoll fd=...
   timer: internal epoll fd=...
   ```

   这样可以避免 `core.log`、普通 socket、CLI fd、L2TP tunnel fd 等低位 fd 更容易与内部 epoll fd 号位重叠。

2. **在 fatal 日志中明确打印实际 fd**

   当前 `md_thread()` / `timer_thread()` 在 `epoll_wait()` 非 `EINTR` 失败时，日志改为：

   ```text
   md:epoll_wait(fd=XXXX): Bad file descriptor
   timer:epoll_wait(fd=XXXX): Bad file descriptor
   ```

   便于下一次直接比对现场 `/proc/<pid>/fd`、socket 分布和日志中的内部 fd 号。

3. **补齐内部 fd 误关保护**

   第一轮保护只覆盖了 `triton_md_unregister_handler(..., c=1)` 里由 triton 自己代关 handler fd 的路径；二次审核后确认这还不够，因为 L2TP 的真实销毁路径里存在：

   ```c
   triton_md_unregister_handler(&conn->hnd, 0);
   close(conn->hnd.fd);
   ```

   因此当前工作区进一步新增：

   - `triton_guard_internal_fd(fd, where)` 公共保护函数；
   - `md_is_internal_fd(fd)` / `timer_is_internal_fd(fd)` 内部判定；
   - L2TP 里 `conn->hnd.fd`、`udp_serv.hnd.fd` 的直接 `close()` 统一先经过 guard。

   如果未来再次出现“某个业务 fd 实际等于 triton 内部 epoll fd”，当前实现会：

   - 先写 fatal 日志；
   - 明确记录关闭动作发生位置，例如：

   ```text
   triton: refusing to close internal fd=1024 at l2tp:tunnel-destroy
   ```

   - 然后 `_exit(-1)`，避免在关键事件循环已损坏的情况下继续带病运行。

4. **fatal 旁路落盘不再只依赖长期持有的 `FILE *`**

   当前 `triton_fatal_log()` 除了继续尝试写 `[core] log-error` 和 `stderr` 外，还会额外：

   - 对配置中的 `log-error` 路径执行一次性 `open(..., O_APPEND)` 追加写；
   - 对 `/var/log/accel-ppp/fatal.log` 再追加一份兜底日志；
   - 继续发 `syslog(LOG_CRIT)`。

   这样即使 `f_error` 的底层 fd 已经异常，下一次 fatal 仍有较大概率在：

   - `journalctl -u accel-ppp`
   - `/var/log/accel-ppp/core.log`
   - `/var/log/accel-ppp/fatal.log`

   三处至少命中一处。

需要明确本补丁的边界：

- 它**不是**“修复 `EBADF` 后自动恢复运行”的补丁；
- 它也**不是**已经证明根因就是某一条 L2TP `close()` 语句；
- 它的目标是：
  - 先降低误关概率；
  - 再把下一次故障的证据钉牢；
  - 避免再次出现只有 `status=255/EXCEPTION`，却无法知道是谁关掉了内部 epoll fd 的情况。

上线后的重点验证项：

```bash
journalctl -u accel-ppp -n 200 --no-pager | grep -E 'internal epoll fd|epoll_wait|refusing to close|fatal'
tail -n 100 /var/log/accel-ppp/core.log
tail -n 100 /var/log/accel-ppp/fatal.log
```

正常启动时应能看到：

```text
md: internal epoll fd=1024 created
timer: internal epoll fd=1025 created
```

如果后续再次出现 `status=255/EXCEPTION`，则新的补丁应至少补齐以下其中一类证据：

- `md:epoll_wait(fd=...)` / `timer:epoll_wait(fd=...)`
- `triton: refusing to close internal fd=... at ...`
- `fatal.log` 中的同类记录

审核说明：

- 该补丁的主要副作用是：fatal 发生时，`core.log` 与 `fatal.log` 中可能出现**重复的同一条 fatal 记录**；
- 这是有意接受的取证代价，因为单次 fatal 远比平时普通日志稀少，重复一条日志的影响小于再次丢失证据的风险；
- 当前本地仅完成源码静态审查和 diff 检查，**仍需在目标 Linux 构建环境完成一次实际编译与启动验证**，重点确认 `libtriton` 导出符号、`libl2tp.so` 装载以及启动日志行为。
