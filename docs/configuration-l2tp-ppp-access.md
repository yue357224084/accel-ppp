# ACCEL-PPP 配置说明 - L2TP、PPP 和访问控制

本文档详细说明了 ACCEL-PPP 中 L2TP、PPP 和访问限制相关的配置项。

## 目录

- [PPP 配置](#ppp-配置)
- [L2TP 配置](#l2tp-配置)
- [访问控制配置](#访问控制配置)
- [认证配置](#认证配置)
- [客户端 IP 范围配置](#客户端-ip-范围配置)

---

## PPP 配置

**配置段**: `[ppp]`

PPP 模块负责 PPP 协议的协商和管理。

### 基础配置

```ini
[ppp]
# 详细日志级别，0 表示关闭详细日志，非 0 表示开启
verbose=1

# 最小 MTU 值，如果客户端尝试协商小于此值的 MTU，将被拒绝或断开连接
min-mtu=1280

# 服务器端 MTU 值，如果客户端的 MRU 不可接受时使用此值
mtu=1400

# 首选的 MRU 值（Maximum Receive Unit）
mru=1400
```

### 压缩和加密

```ini
# 地址/控制字段压缩协商
# allow - 发送方向启用，接收方向不拒绝
# deny - 双向禁用（默认行为）
#accomp=deny

# 协议字段压缩协商
# allow - 发送方向启用，接收方向不拒绝
# deny - 双向禁用（默认行为）
#pcomp=deny

# CCP 协商开关，0 表示禁用 CCP 协商
#ccp=0

# MPPE 加密协商策略
# require - 要求客户端使用 MPPE，如果拒绝则断开连接
# prefer - 请求客户端使用 MPPE，如果拒绝不断开连接
# deny - 拒绝 MPPE
# 默认 - 不主动要求 MPPE，但如果客户端请求则允许
# 注意：RADIUS 可以通过 MS-MPPE-Encryption-Policy 属性覆盖此选项
#mppe=require
```

### IPv4 和 IPv6 配置

```ini
# IPv4（IPCP）协商算法
# deny - 不协商 IPv4
# allow - 仅当客户端请求时才协商 IPv4
# prefer - 请求客户端协商 IPv4，如果拒绝不断开连接
# require - 要求 IPv4 协商
ipv4=require

# IPv6（IPv6CP）协商算法，参数同上
ipv6=deny

# IPv6 接口标识符，可以是固定值（x:x:x:x 格式）或 random（随机）
ipv6-intf-id=0:0:0:1

# 对端 IPv6 接口标识符
# x:x:x:x - 固定值
# random - 随机值
# ipv4 - 从 IPv4 地址计算（例如 192:168:0:1）
# calling-sid - 从 Calling-Station-Id 计算
ipv6-peer-intf-id=0:0:0:2

# 是否接受对端的接口标识符，1 表示接受，0 表示不接受
ipv6-accept-peer-intf-id=1
```

### LCP Echo（心跳）配置

```ini
# LCP Echo-Request 发送间隔（秒）
# 如果设置且大于 0，将每隔 n 秒发送一次 echo-request
lcp-echo-interval=20

# 最大 Echo-Request 失败次数
# 如果超过此次数未收到有效的 echo-reply，连接将被终止
#lcp-echo-failure=3

# 对端活动超时（秒）
# 如果指定此选项，将启用自适应 LCP echo 功能
# 在此时间内未检测到任何对端活动将终止连接
# 此选项与 lcp-echo-failure 互斥
lcp-echo-timeout=120
```

### 接口管理

```ini
# 接口缓存数量
# 保留指定数量的接口在缓存中，避免频繁创建/销毁接口
# 0 表示不使用缓存
unit-cache=1

# 是否在认证前预分配 PPP 接口
# 设置为 1 时，在 Access-Request 阶段就会定义 Nas-Port 和 Nas-Port-Id
#unit-preallocate=1
```

---

## L2TP 配置

**配置段**: `[l2tp]`

L2TP（Layer 2 Tunneling Protocol）模块配置。

### 基础配置

```ini
[l2tp]
# 详细日志级别，0 表示关闭详细日志，非 0 表示开启
verbose=1

# 绑定的 IP 地址，如果不指定则绑定所有地址（INADDR_ANY）
#bind=x.x.x.x
# 示例：bind=192.168.1.1

# 绑定的端口号，默认为 1701
#port=1701
# 注意：必须大于 0 才生效

# 主机名，将在 Host-Name 属性中发送给客户端
# 默认值为 "accel-ppp"
#host-name=accel-ppp

# 字典文件路径，用于解析 L2TP AVP（Attribute-Value Pair）
#dictionary=/usr/local/share/accel-ppp/l2tp/dictionary
```

### 隧道保活和超时

```ini
# Hello 消息发送间隔（秒）
# 用于保持连接活跃，如果对端不响应 Hello，连接将被终止
#hello-interval=60

# 隧道和会话协商超时（秒）
# 等待对端完成隧道和会话协商的超时时间
#timeout=60
```

### 重传控制

```ini
# 消息确认超时（秒）
# 等待消息确认的超时时间，超时后将重传消息
# 每次重传后超时时间翻倍，例如设置为 1 时：
# 第一次重传在 1 秒后，第二次在 2 秒后，第三次在 4 秒后...
# 直到收到回复或达到 retransmit 次数
#rtimeout=1

# 重传间隔上限（秒）
# rtimeout 的指数退避间隔不会超过此值
# 必须大于 rtimeout，根据 RFC 2661 不应小于 8（但 accel-ppp 不强制）
#rtimeout-cap=16

# 最大重传次数，超过此次数连接将被终止
#retransmit=5

# 接收窗口大小
# 只接受序列号在 [last-Nr + 1, last-Nr + recv-window] 范围内的消息
# 最小值为 1，最大值为 32768，默认为 16
#recv-window=16
```

### 安全和高级功能

```ini
# 连接密钥（secret）
# 用于 L2TP 隧道认证
#secret=

# 是否隐藏 AVP 属性
# 如果大于 0，支持隐藏的 AVP 将被加密传输
#hide-avps=0

# 数据包序列化协商
# deny - 不使用序列号发送数据包
# allow - 仅当对端请求时才使用序列号
# prefer - 使用序列号并请求对端也使用
# require - 使用序列号并强制对端使用
#dataseq=allow

# 乱序数据包等待超时（毫秒）
# 设置为 0 表示不尝试重排序
#reorder-timeout=0

# 是否使用临时端口
# 设置为 1 时，回复隧道建立请求时使用任意源端口
# 设置为 0 时，使用传入请求的目标端口作为源端口
#use-ephemeral-ports=0
```

### 兼容性和高级选项

```ini
# DIR-300 路由器兼容模式
# 启用此选项以兼容某些有缺陷的 L2TP 客户端实现（如 D-Link DIR-300）
# 0 表示禁用，非 0 表示启用
#dir300_quirk=0

# AVP 宽容模式
# 启用后对无效或未知的 AVP 采取更宽容的处理策略
# 0 表示严格模式，非 0 表示宽容模式（默认为 0）
#avp_permissive=0
```

### MTU 和接口

```ini
# PPP over L2TP 的最大 MTU 值
# 可以协商的最大 MTU，默认值为 1420
#ppp-max-mtu=1420

# 接口命名模板
# 例如 l2tp%d 将创建 l2tp0, l2tp1 等接口
#ifname=l2tp%d
```

### IP 池

```ini
# L2TP 使用的 IP 地址池名称
# 对应 [ip-pool] 配置段中定义的池
#ip-pool=l2tp

# IPv6 地址池名称
#ipv6-pool=l2tp

# IPv6 前缀委派池名称
#ipv6-pool-delegate=l2tp
```

---

## 访问控制配置

### 通用访问控制

**配置段**: `[common]`

```ini
[common]
# 单会话控制
# replace - 当同一用户第二次登录时，终止第一个会话
# deny - 拒绝同一用户的第二次登录
# 不设置此选项（或设置为其他值）表示不控制会话数量
#single-session=replace

# 单会话验证时是否忽略用户名大小写
# 1 表示忽略大小写，0 表示区分大小写（默认）
#single-session-ignore-case=0

# 会话 ID 生成方式
# upper - 大写字母
# lower - 小写字母（默认）
#sid-case=upper

# 会话 ID 分配方法
# urandom - 随机方式（默认）
# seq - 顺序方式
#sid-source=seq

# 顺序文件路径（当使用 seq 方式时）
# 可以在此文件中设置起始序列号
#seq-file=/var/lib/accel-ppp/seq

# 最大并发会话数
# 0 表示不限制（默认）
#max-sessions=1000

# 最大并发会话启动数
# 限制同时进行认证的会话数量，0 表示不限制（默认）
#max-starting=0

# 是否检查 IP 地址是否已分配给其他客户端接口
# 1 表示检查，0 表示不检查（默认）
# 此配置可以在 [common] 或 [ppp] 段中设置
#check-ip=0

# Netlink 发送缓冲区大小（字节）
# 用于与内核通信的 netlink socket 的 SO_SNDBUF 选项
# 默认值：32768
#nl-snd-buffer=32768

# Netlink 接收缓冲区大小（字节）
# 用于与内核通信的 netlink socket 的 SO_RCVBUF 选项
# 默认值：1048576 (1MB)
#nl-rcv-buffer=1048576

# 网络命名空间运行目录
# 指定网络命名空间（netns）挂载点的目录
# 默认值：/var/run/netns
#netns-run-dir=/var/run/netns
```

### 连接速率限制

**配置段**: `[connlimit]`

此模块限制来自单一源的连接速率，防止连接洪水攻击。

```ini
[connlimit]
# 连接速率限制
# 格式：count/time
# 例如：
# limit=1/s  - 每秒最多 1 个连接
# limit=10/m - 每分钟最多 10 个连接
limit=10/min

# 突发连接数
# 允许的瞬时连接数量
burst=3

# 超时时间（秒）
# 在此时间后，模块将不再检查速率，直到有 burst 数量的连接到达
timeout=60
```

### 客户端 IP 范围配置

**配置段**: `[client-ip-range]`

必须明确指定允许客户端连接的 IP 地址范围。

```ini
[client-ip-range]
# IP 地址范围格式：
# 1. CIDR 格式：x.x.x.x/mask
10.0.0.0/8

# 2. 范围格式：x.x.x.x-y
#10.0.0.1-254

# 可以指定多个范围
192.168.0.0/16
#172.16.0.0/12
```

---

## 认证配置

**配置段**: `[auth]`

```ini
[auth]
# 认证超时（秒）
# 等待 PAP、CHAP、MS-CHAP v1/v2 认证的超时时间
# 0 表示不限制
#timeout=5

# 认证重试间隔（秒）
# CHAP 和 MS-CHAP v1/v2 认证的重试间隔
# 0 表示不重试
#interval=0

# 最大认证失败次数
# CHAP 和 MS-CHAP v1/v2 认证的最大失败次数
# 0 表示不限制
#max-failure=3

# 允许任意登录
# 设置为 1 时，允许通过任意用户名的 PAP、CHAP 和 MS-CHAP v1 认证
# 主要用于测试目的
#any-login=0

# 跳过认证
# 设置为 1 时，跳过所有 PPP 和 IPoE 认证
# 主要用于测试目的
#noauth=0

# CHAP 挑战名称
# 指定 CHAP 认证的挑战名称
#challenge-name=accel-ppp
```

---

## 会话超时配置

会话超时可以在多个配置段中设置：

### 全局会话超时

**配置段**: `[common]`

```ini
# 全局会话超时（秒）
# 达到此时间后会话将被终止
# 可以被 RADIUS 的 Session-Timeout 属性覆盖
# 0 表示无限超时
#session-timeout=0
```

### 协议特定会话超时

可以在各协议配置段中单独设置超时：

```ini
# PPTP 会话超时
[pptp]
#session-timeout=0

# L2TP 会话超时
[l2tp]
#session-timeout=0

# PPPoE 会话超时
[pppoe]
#session-timeout=0

# SSTP 会话超时
[sstp]
#session-timeout=0
```

---

## 配置示例

### 典型 L2TP 服务器配置

```ini
[modules]
l2tp
auth_mschap_v2
auth_mschap_v1
auth_chap_md5
auth_pap
radius
ippool
connlimit

[core]
log-error=/var/log/accel-ppp/core.log
thread-count=4

[common]
single-session=replace
max-sessions=5000
max-starting=100

[ppp]
verbose=1
min-mtu=1280
mtu=1400
mru=1400
ipv4=require
ipv6=deny
lcp-echo-interval=30
lcp-echo-timeout=120
unit-cache=10

[l2tp]
verbose=1
hello-interval=60
timeout=60
rtimeout=1
rtimeout-cap=16
retransmit=5
recv-window=16

[auth]
timeout=5
max-failure=3

[connlimit]
limit=10/min
burst=3
timeout=60

[client-ip-range]
10.0.0.0/8
192.168.0.0/16

[ip-pool]
gw-ip-address=192.168.100.1
192.168.100.2-254
```

### 安全加固配置

```ini
[common]
single-session=deny
max-sessions=1000
max-starting=50
check-ip=1

[ppp]
mppe=require
ipv4=require
ipv6=deny
lcp-echo-interval=20
lcp-echo-timeout=90

[l2tp]
secret=your-secure-secret
hide-avps=1
dataseq=prefer

[auth]
timeout=10
max-failure=3
noauth=0
any-login=0

[connlimit]
limit=5/min
burst=2
timeout=120
```

---

## 注意事项

1. **单会话控制**：`single-session` 配置对于防止同一用户多次登录很重要，建议根据实际需求设置为 `replace` 或 `deny`。注意此选项的值必须准确为 "replace" 或 "deny"，其他值将被视为禁用单会话控制。

2. **连接速率限制**：`connlimit` 模块是防御 DoS 攻击的第一道防线，应根据服务器性能和预期负载合理配置。
   - `limit` 格式支持 `/s`（秒）、`/m`（分钟）、`/h`（小时）
   - `burst` 定义突发连接数，允许短时间内超过速率限制
   - `timeout` 定义速率限制重置的超时时间

3. **心跳配置**：`lcp-echo-interval` 和 `lcp-echo-timeout` 用于检测死连接，建议启用以及时清理断开的会话。
   - `lcp-echo-timeout` 启用时会使用自适应模式，此时 `lcp-echo-failure` 不生效
   - 两者不应同时使用，选择其一即可

4. **MTU 配置**：L2TP 的 `ppp-max-mtu` 默认为 1420（考虑 L2TP/UDP/IP 开销），根据网络环境可能需要调整。

5. **重传控制**：L2TP 的 `rtimeout`、`rtimeout-cap` 和 `retransmit` 参数影响隧道的可靠性和响应速度，应根据网络质量调整。
   - `rtimeout` 使用指数退避算法，每次重传超时时间翻倍
   - `rtimeout-cap` 必须大于等于 `rtimeout`，系统会自动调整不合理的值
   - RFC 2661 建议 `rtimeout-cap` 不小于 8 秒

6. **安全性**：
   - 使用 `secret` 选项为 L2TP 隧道启用认证
   - 启用 `hide-avps` 加密敏感的 AVP 属性
   - 配置 `mppe=require` 强制加密数据传输
   - 考虑使用 `avp_permissive=0`（严格模式）以拒绝不符合规范的客户端

7. **资源限制**：`max-sessions` 和 `max-starting` 应根据服务器硬件资源设置，防止资源耗尽。
   - `max-sessions` 限制总并发会话数
   - `max-starting` 限制同时进行认证的会话数，可防止认证洪水攻击

8. **客户端 IP 范围**：必须正确配置 `[client-ip-range]`，这是一个安全要求。对于非 PPPoE 协议（如 L2TP、PPTP），如果不配置此范围，可能导致内核软锁死（soft lockup）。

9. **Netlink 缓冲区**：在高并发场景下，可能需要调整 `nl-snd-buffer` 和 `nl-rcv-buffer` 以避免与内核通信时的数据丢失。

10. **IP 地址冲突检测**：`check-ip` 选项可以防止同一 IP 被分配给多个会话，但会带来额外的性能开销。在可信环境中可以禁用此选项。

---

## 相关文档

- `man accel-ppp.conf` - 完整的配置文件手册
- `/etc/accel-ppp.conf.dist` - 默认配置文件示例
- WARP.md - 项目开发指南
