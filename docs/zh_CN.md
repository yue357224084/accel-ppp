# 名称

**accel-ppp.conf** - ACCEL-PPP VPN 守护进程配置文件

# 描述

**accel-pppd**(8) 从此文件读取配置选项，通常位于 _/etc/accel-ppp.conf_

配置文件由多个配置段组成，格式如下：

```
[section1]
    name1=val1
    name2=val2
    name3

[section2]
    ....
```

# 配置段

## [modules]

包含要加载的模块列表

**log_file**
: 日志目标模块，将日志消息写入文件。支持按会话/按用户的日志功能。

**log_syslog**
: 日志目标模块，将日志消息发送到 syslog。

**log_tcp**
: 日志目标模块，通过 TCP/IP 发送日志消息。

**log_pgsql**
: 日志目标模块，将日志消息写入 PostgreSQL 数据库。

**pptp**
: PPTP 控制连接处理模块。

**pppoe**
: PPPoE 发现阶段处理模块。

**sstp**
: SSTP 控制连接处理模块。

**auth_pap**
: PAP 认证模块。

**auth_chap_md5**
: CHAP (md5) 认证模块。

**auth_mschap_v1**
: Microsoft CHAP (版本 1) 认证模块。

**auth_mschap_v2**
: Microsoft CHAP (版本 2) 认证模块。

**radius**
: RADIUS 交互模块。

**ippool**
: IPv4 地址分配模块。

**ipv6pool**
: IPv6 地址分配模块。

**ipv6_dhcp**
: IPv6 DHCP 模块。

**sigchld**
: 管理子进程的辅助模块，pppd_compat 需要此模块。

**pppd_compat**
: 此模块启动 pppd 兼容的 ip-up/ip-down 脚本和 ip-change 脚本来处理 RADIUS CoA 请求。

**connlimit**
: 此模块限制单个源的连接速率。

## [core]

核心模块配置

**log-error=\***path\*
: 核心模块错误日志文件路径。

**thread-count=\***n\*
: 工作线程数量，最佳值为处理器/核心数量。

## [common]

包含所有连接类型的通用参数

**single-session=\***replace|deny\*
: 指定 accel-ppp 是否应该控制会话数量。
如果此选项不存在，则关闭会话数量控制。
如果此选项为 **replace**，则当第二个会话被授权时，accel-ppp 将终止第一个会话。
如果此选项为 **deny**，则 accel-ppp 将拒绝第二个会话的授权。

**single-session-ignore-case=\***0|1\*
: 指定在单会话验证中比较用户名时 accel-ppp 是否应忽略大小写（默认 0）。

**sid-case=\***upper|lower\*
: 指定生成会话标识符的大小写（默认 lower）。

**sid-source=\***urandom|seq\*
: 指定会话 ID 分配方法（默认 urandom）。
**urandom** 使用随机方法分配会话 ID
**seq** 使用序列方法分配会话 ID

**seq-file=\***path\*
: 会话序列号文件路径。可以在此设置起始序列号（默认 /var/lib/accel-ppp/seq）。

**max-sessions=\***n\*
: 指定服务器可以处理的最大并发会话数（默认 0，禁用）

**max-starting=\***n\*
: 指定服务器可以处理的最大并发会话尝试次数（默认 0，禁用）

**check-ip=\***0|1\*
: 指定 accel-ppp 是否应检查 IP 地址是否已分配给其他客户端接口（默认 0）。

**nl-snd-buffer=\***n\*
: 指定 netlink 最大发送缓冲区大小（SO_SNDBUF 选项）（默认 32768）。

**nl-rcv-buffer=\***n\*
: 指定 netlink 最大接收缓冲区大小（SO_RCVBUF 选项）（默认 1048576）。

**session-timeout=\***n\*
: 指定最大会话时间（秒），超过此时间后会话将被终止。
此超时可以通过 radius 属性 Session-Timeout 重新定义。
0 值表示无限超时。

## [ppp]

PPP 模块配置。

**verbose=\***n\*
: 如果 n 不为零，ppp 模块将产生详细日志。

**min-mtu=\***n\*
: 最小可接受的 MTU。如果客户端尝试协商小于指定 MTU 的值，则会被 NAK 或在拒绝更大 MTU 时断开连接。

**mtu=\***n\*
: 如果客户端的 MRU 不可接受时将协商的 MTU。

**mru=\***n\*
: 首选的 MRU。

**accomp=\***allow|deny|n\*
: 地址/控制字段压缩协商。
**allow** - 在发送方向首选，在接收方向不拒绝
**deny** - 在两个方向禁用，默认行为

**pcomp=\***allow|deny|n\*
: 协议字段压缩协商。
**allow** - 在发送方向首选，在接收方向不拒绝
**deny** - 在两个方向禁用，默认行为

**ccp=\***n\*
: 如果此参数为零，则禁用 CCP 协商。

**mppe=\***require|prefer|deny\*
: 指定 mppe 协商偏好。
**require** - 要求客户端使用 mppe，如果拒绝则断开连接
**prefer** - 请求客户端使用 mppe，如果拒绝不失败
**deny** - 拒绝 mppe
默认行为 - 不主动请求客户端使用 mppe，但如果客户端需要则允许。
请注意，RADIUS 可以通过 MS-MPPE-Encryption-Policy 属性覆盖此选项。

**ipv4=\***deny|allow|prefer|require\*
: 指定 IPv4 (IPCP) 协商算法：
**deny** - 不协商 IPv4
**allow** - 仅当客户端请求时才协商 IPv4
**prefer** - 请求客户端进行 IPv4 协商，如果拒绝不失败
**require** - 要求 IPv4 协商

**ipv6=\***deny|allow|prefer|require\*
: 参数与上述相同。

**ipv6-intf-id=\***x:x:x:x|random\*
: 指定 IPv6 的固定或随机接口标识符。

**ipv6-peer-intf-id=\***x:x:x:x|random|ipv4|calling-sid\*
: 指定 IPv6 的对端接口标识符。
**ipv4** - 从 IPv4 地址计算接口标识符，例如 192:168:0:1
**calling-sid** - 从 Calling-Station-Id 计算接口标识符

**ipv6-accept-peer-intf-id=\***0|1\*
: 指定是否接受对端的接口标识符。

**lcp-echo-interval=\***n\*
: 如果给定此选项且大于 0，则 lcp 模块将每 **n** 秒发送一次 echo-request。

**lcp-echo-failure=\***n\*
: 指定在没有有效 echo-reply 的情况下可以发送的最大 echo-request 数量，如果超过，连接将被终止。

**lcp-echo-timeout=\***sec\*
: 指定等待任何对端活动的超时时间（秒）。如果指定此选项，它将开启自适应 lcp echo 功能，"lcp-echo-failure" 将不被使用。

**unit-cache=\***n\*
: 指定要保留在缓存中的接口数量。这意味着在相应会话销毁后不销毁接口，而是将其放入缓存并在稍后反复用于新会话。这应该减少内核级接口创建/删除速率不足。

**unit-preallocate=\***0|1\*
: 如果设置为 1，则在授权之前分配 ppp 单元（接口），这样 Nas-Port 和 Nas-Port-Id 将在 Access-Request 阶段定义。

## [auth]

包含认证参数

**timeout=\***n\*
: 如果 n 不为零，指定等待 PAP、CHAP、Microsoft CHAP v1/v2 认证的超时时间（秒）。

**interval=\***n\*
: 如果 n 不为零，指定重新启动 CHAP 和 Microsoft CHAP v1/v2 认证的超时时间（秒）。

**max-failure=\***n\*
: 如果 n 不为零，指定 CHAP 和 Microsoft CHAP v1/v2 认证的最大失败次数。

**any-login=\***0|1\*
: 如果设置为 1，允许使用任意登录名通过 PAP、CHAP 和 Microsoft CHAP v1 认证。

**noauth=\***0|1\*
: 如果设置为 1，跳过任何 PPP 和 IPOE 认证。

**challenge-name=\***name\*
: 指定 CHAP 认证的挑战名称。

## [ipoe]

**verbose=\***n\*
: 如果 n 不为零，ipoe 模块将产生详细日志。

**username=\***ifname|lua:function\*
: 指定如何确定用户的用户名。
如果 username= **ifname**，则将使用数据包到达的接口名称作为用户名。
如果 username= **lua:username**，则将调用名为 **username** 的 lua 函数从 dhcp 数据包字段构造用户名。

**password=\***username|csid|empty|<string>\*
: 指定如何生成密码。
如果 password= **username**，则密码将与用户名相同。
如果 password= **empty**，则密码将为空字符串。
如果 password= **csid**，则密码将与 Calling-Station-Id 相同。
或者您可以在 **<string>** 中指定固定密码。

**session-timeout=\***n\*
: 指定最大会话时间（秒）。超过此时间后，会话将被终止。可以通过 radius 属性 Session-Timeout 重新定义。

**idle-timeout=\***n\*
: 指定等待客户端任何数据包的超时时间（秒），超过此时间后，如果客户端不发送任何数据包，会话将被终止。通常与 mode=L3 一起使用。

**lease-time=\***n\*
: 指定要发送给 dhcp 客户端的租约时间（秒）。

**renew-time=\***n\*
: 指定要发送给 dhcp 客户端的租约续订时间（选项 58）（秒）。

**rebind-time=\***n\*
: 指定要发送给 dhcp 客户端的租约重新绑定时间（选项 59）（秒）。

**max-lease-time=\***n\*
: 指定最大租约时间（秒），超过此时间后，如果客户端不续订，会话将被终止。

**unit-cache=\***n\*
: 指定要保留在缓存中的接口数量。这意味着在相应会话销毁后不销毁接口，而是将其放入缓存并在稍后反复用于新会话。这应该减少内核级接口创建/删除速率不足。

**l4-redirect-table=\***n\*
: 指定表号。如果收到 L4-Redirect radius 属性且其值不为 0 或 '0'，则 accel-ppp 将添加以下规则：ip rule add from client_ip table **n**

**l4-redirect-ipset=\***name\*
: 指定 ipset 列表的名称。如果收到 L4-Redirect radius 属性且其值不为 0 或 '0'，则 accel-ppp 将把客户端的 ip 添加到该 ipset 名称。

**l4-redirect-on-reject=\***n\*
: 如果指定，则当 radius 拒绝访问时，将创建 'ip rule add from ip_addr table l4-redirect-table' 规则，持续 **n** 秒。

**l4-redirect-ip-pool=\***name\*
: 如果指定，则当 radius 拒绝访问且会话为 DHCP 时，将从指定的池名称分配 ip。

**gw-ip-address=\***x.x.x.x/mask\*
: 指定当 radius 只能分配客户端地址时用作服务器 ip 地址的地址。在这种情况下，如果客户端地址与网络和掩码匹配，则将使用指定的地址和掩码。您可以指定多个此类选项。

**shared=\***0|1\*
: 指定每接口 **shared** 参数的默认值。

**mode=\***L2|L3\*
: 指定每接口 **mode** 参数的默认值。

**start=\***dhcpv4|up|auto\*
: 指定每接口 **start** 参数的默认值。

**ifcfg=\***0|1\*
: 指定每接口 **ifcfg** 参数的默认值。

**relay=\***ipv4_address\*
: 指定每接口 **relay** 参数的默认值。

**proxy-arp=\***n\*
: 指定每接口 **proxy-arp** 参数的默认值。

**weight=\***n\*
: 指定此服务器的全局权重（用于负载均衡）

**ip-unnumbered=\***0|1\*
: 指定每接口 **ip-unnumbered** 参数的默认值。
如果 ip-unnumbered=1，accel-ppp 将始终分配 /32 掩码。
默认值为 1。

**agent-remote-id=\***string\*
: 指定 DHCP 中继要插入的 DHCP 选项 82 子选项 2。
子选项的目的记录在 RFC3046 的第 3.2 节中。
如果既没有 **link-selection** 选项也没有此选项，则 DHCP 中继代理不会插入选项 82。

**link-selection=\***ipv4_address\*
: 根据 RFC3527 指定 dhcp 中继要添加的选项 82 子选项 5。该值代表 DHCP 服务器要选择的子网，以将请求关联到特定子网。
子选项的目的记录在 RFC3527 中。
如果既没有 **agent-remote-id** 选项也没有此选项，则 DHCP 中继代理不会插入选项 82。

**interface=\***[re:]name[,mode=L2|L3][,shared=0|1][,start=dhcpv4|up|auto]_
: _[,range=x.x.x.x/mask][,ifcfg=0|1]\* _[,relay=x.x.x.x]_
_[,giaddr=x.x.x.x]_ _[,src=x.x.x.x]_ _[,proxy-arp=0|1|2]_
_[,username=ifname|lua:function]_ _[,ipv6=0|1]_ _[,mtu=N]_
_[,weight=N]_ _[,ip-unnumbered=0|1]_
指定要监听 dhcp 或未分类数据包的接口。您可以指定多个 **interface** 选项。
如果 **name** 以 **re:** 为前缀，则 **name** 被视为正则表达式。
**mode** 参数指定客户端连接模式。如果 mode= **L2**，则表示客户端与接口在同一网络上。**L3** 表示客户端在某个路由器后面。
**shared** 参数指定接口是由多个用户共享还是每用户一个 vlan。
**start** 参数指定会话启动的方式（up - 未分类数据包）。
auto - 表示自动启动会话，用户名 = 接口名称。与 vlan_mon 一起使用。
**range** 参数指定要提供给 dhcp 客户端的本地 ip 地址范围。范围中的第一个 IP 是路由器 IP。
**ifcfg** 参数指定 accel-ppp 是否应将路由器 IP 地址和到客户端的路由添加到接口，或者它是显式配置的。
**relay** 参数指定要将请求传递到的 DHCPv4 中继 IP 地址。如果指定，则还需要 **giaddr**。
**giaddr** 参数指定中继代理 IP 地址。
**src** 参数指定添加到客户端的路由时用作源的 ip 地址。
**proxy-arp** 参数指定 accel-ppp 是否应回复 arp 请求。

**local-net=\***x.x.x.x/mask\*
: 指定将被视为未分类的数据包的网络。您可以指定多个 local-net 选项。

**proto=\***n\*
: 指定用于插入路由的协议号。

**offer-delay=\***delay[,delay1:count1[,delay2:count2[,...]]]\*
: 指定发送 DHCPOFFER 的延迟（也根据连接数量条件）（毫秒）。列表中的最后一个延迟可以是 -1，表示不接受新连接。列表必须按计数键排序。

**offer-timeout=\***n\*
: 指定等待客户端 DHCP-Request 的超时时间（秒）（默认 10）。

**vlan-mon=\***[re:]name[,filter]\*
: 在指定接口上启动 vlan 监视器（需要 vlan_mon 内核模块）。
**filter** 参数指定要监视的 vlan 列表或 vlan 范围，格式如下：
vlan-mon=eth1,2,5,10,20-30

**vlan-timeout=\***n\*
: 指定 vlan 不活动后被删除的时间（秒）（默认 60）。值为 0 将禁用不活动 vlan 的删除。

**vlan-name=\***pattern\*
: 指定 vlan 接口名称的模式。模式可能包含以下宏：
**%I** - 模式接口的名称
**%N** - vlan 号
**%P** - 父接口的 vlan 号
默认情况下 vlan-name=%I.%N。

**soft-terminate=\***0|1\*
: 启用软终止模式。软终止意味着会话不会立即终止，而是在收到下一个租约续订请求时终止。

**check-mac-change=\***0|1\*
: 如果启用，accel-ppp 将在检测到客户端的 mac 地址更改时终止会话（默认启用）。

**calling-sid=\***mac|ip\*
: 指定 Calling-Station-Id 属性的值。

## [dns]

**dns1=\***x.x.x.x\*
: 指定要发送给对端的主 DNS。

**dns2=\***x.x.x.x\*
: 指定要发送给对端的辅助 DNS。

## [wins]

**wins1=\***x.x.x.x\*
: 指定要发送给对端的主 NBNS。

**wins2=\***x.x.x.x\*
: 指定要发送给对端的辅助 NBNS。

## [ipv6-dns]

**dns=\***IPv6_address\*
: 指定要发送给对端的 IPv6 DNS。您最多可以指定 3 个 dns 选项。

**dnssl=\***name\*
: 指定 DNS 搜索列表。您可以指定多个 dns 和 dnssl 选项。

## [client-ip-range]

您必须明确指定客户端可以连接到服务器的 ip 地址范围，格式如下：
**x.x.x.x/mask**（例如 10.0.0.0/8）
**x.x.x.x-y**（例如 10.0.0.1-254）

## [pptp]

PPTP 模块配置。

**bind=\***x.x.x.x\*
: 如果给定此选项，则 pptp 服务器将绑定到指定的 IP 地址。

**port=\***n\*
: 如果给定此选项，则 pptp 服务器将绑定到指定的端口。

**verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 pptp 模块将产生详细日志。

**echo-interval=\***n\*
: 如果给定此选项且大于零，则 pptp 模块将每 **n** 秒发送一次 echo-request。

**echo-failure=\***n\*
: 指定在没有有效 echo-reply 的情况下可以发送的最大 echo-request 数量，如果超过，连接将被终止。

**timeout=\***n\*
: 等待客户端回复的超时时间（秒）（默认 5）。

**mppe=\***deny|allow|prefer|require\*

**ifname=\***ifname\*
: 如果给定此选项，ppp 接口将使用 **ifname** 作为模板重命名，即 pptp%d => pptp0。

**ppp-max-mtu=\***n\*
: 设置 PPP over PPTP 会话可以协商的最大 MTU 值。默认值为 1436。

**session-timeout=\***n\*
: 指定最大会话时间（秒），超过此时间后，会话将被终止。
此超时可以通过 radius 属性 Session-Timeout 重新定义。0 值表示无限超时。

## [pppoe]

PPPoE 模块配置。

**interface=\***[re:]ifname[,padi-limit=n]\*
: 指定要监听/发送发现数据包的接口名称。您可以指定多个 **interface** 选项。如果 **ifname** 以 **re:** 为前缀，则 ifname 被视为正则表达式。可选的 **padi-limit** 参数指定在 1 秒内在此接口上回复的 PADI 数据包限制。

**vlan-mon=\***[re:]name[,filter]\*
: 在指定接口上启动 vlan 监视器（需要 vlan_mon 内核模块）。
**filter** 参数指定要监视的 vlan 列表或 vlan 范围，格式如下：
vlan-mon=eth1,2,5,10,20-30

**vlan-timeout=\***n\*
: 指定 vlan 不活动后被删除的时间（秒）（默认 60）。值为 0 将禁用不活动 vlan 的删除。

**vlan-name=\***pattern\*
: 指定 vlan 接口名称的模式。模式可能包含以下宏：
**%I** - 模式接口的名称
**%N** - vlan 号
**%P** - 父接口的 vlan 号
默认情况下 vlan-name=%I.%N。

**ac-name=\***ac-name\*
: 指定 AC-Name 标签值。如果不存在，则不会发送标签。

**service-name=\***service-name\*
: 指定要响应的 Service-Name。如果不存在，则接受任何 Service-Name，并将客户端的 Service-Name 发送回去。

**accept-any-service=\***n\*
: 如果指定了 service-name，仍将使用服务名称回答，但接受 PADR 请求中的任何服务名称。对于由客户端根据 PADO 中的服务名称选择 PPPoE 的场景很有用。

**accept-blank-service=\***n\*
: 即使配置了 Service-Name，也允许响应空白 Service-Name。当需要仅允许配置中描述的 Service-Name 以及空白 Service-Name 时很有用。

**pado-delay=\***delay[,delay1:count1[,delay2:count2[,...]]]\*
: 指定发送 PADO 的延迟（也根据连接数量条件）（毫秒）。列表中的最后一个延迟可以是 -1，表示不接受新连接。列表必须按计数键排序。

**mac-filter=\***filename,type\*
: 指定 mac-filter 文件名和类型，类型可能是 **allow** 或 **deny**

**called-sid=\***ifname|mac|ifname:mac\*
: 指定如何表示 Called-Station-ID。
**ifname** - Called-Station-ID 将包含接受请求的接口名称
**mac** - Called-Station-ID 将包含接受请求的接口的 mac 地址
**ifname:mac** - Called-Station-Id 将包含接口的名称和 mac

**verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 pppoe 模块将产生详细日志。

**tr101=\***0|1\*
: 指定是否处理 TR101 标签。

**padi-limit=\***n\*
: 指定 1 秒内回复的 PADI 数据包的总体限制（默认 0 - 无限制）。每个 mac 的 PADI 数据包速率限制为不超过每秒 1 个数据包。

**mppe=\***deny|allow|prefer|require\*

**ifname=\***ifname\*
: 如果给定此选项，ppp 接口将使用 **ifname** 作为模板重命名，即 pppoe%d => pppoe0。

**session-timeout=\***n\*
: 指定最大会话时间（秒），超过此时间后，会话将被终止。
此超时可以通过 radius 属性 Session-Timeout 重新定义。0 值表示无限超时。

## [l2tp]

L2TP 模块配置。

**bind=\***x.x.x.x\*
: 指定要绑定的 IP 地址。

**port=\***n\*
: 指定要绑定的端口。

**host-name=\***string\*
: 此名称将在 Host-Name 属性中发送给客户端。

**hello-interval=\***n\*
: 指定发送 Hello 控制消息的间隔（秒）。用于保持连接活跃。如果对端不响应 Hello，连接将被终止。

**recv-window=\***n\*
: 设置本地接收窗口的大小。只接受序列号在 [last-Nr + 1, last-Nr + recv-window] 范围内的消息（其中 last-Nr 是最后确认的消息的序列号）。最小值为 1，最大值为 32768，默认为 16。

**timeout=\***n\*
: 指定等待对端完成隧道和会话协商的超时时间（秒）。

**rtimeout=\***n\*
: 指定等待消息确认的超时时间（秒），如果超时将执行消息重传。每次重传后超时时间乘以 2。因此，如果 **rtimeout** 设置为 1，第一次重传将在 1 秒后发生，第二次重传在 2 秒后，第三次在 4 秒后，依此类推，直到收到回复或达到 **retransmit** 值。默认值为 1。

**rtimeout-cap=\***n\*
: 设置重传之间的最大间隔。**rtimeout** 使用的指数退避间隔永远不会超过 **rtimeout-cap**。**rtimeout-cap** 必须高于 **rtimeout**，并且根据 RFC 2661，不得小于 8（尽管 accel-ppp 不强制执行此规则）。默认值为 16。

**retransmit=\***n\*
: 指定消息重传的最大次数，如果超过，连接将被终止。

**verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 l2tp 模块将产生详细日志。

**mppe=\***deny|allow|prefer|require\*

**secret=\***string\*
: 指定连接到服务器的密钥。

**hide-avps=\***n\*
: 如果给定此选项且 **n** 大于 0，则 L2TP 数据包中发送的属性将被隐藏（对于支持的 AVP）。

**dataseq=\***deny|allow|prefer|require\*
: 指定数据序列化协商算法：
**deny** - 不使用序列号发送数据包
**allow** - 仅当对端请求时才使用序列号发送数据包
**prefer** - 使用序列号发送数据包并为对端启用相同功能
**require** - 使用序列号发送数据包并强制对端使用相同功能

**reorder-timeout=\***ms\*
: 指定等待乱序数据包的超时时间（毫秒）。如果为 0，则不尝试重新排序。

**use-ephemeral-ports=\***0|1\*
: 指定在回复隧道建立请求时是否使用任意源端口。当禁用此选项时，传入请求（SCCRQ）的目标端口将用作回复（SCCRP）的源端口。默认值为 0。

**ppp-max-mtu=\***n\*
: 设置 PPP over L2TP 会话可以协商的最大 MTU 值。默认值为 1420。

**ifname=\***ifname\*
: 如果给定此选项，ppp 接口将使用 **ifname** 作为模板重命名，即 l2tp%d => l2tp0。

**session-timeout=\***n\*
: 指定最大会话时间（秒），超过此时间后，会话将被终止。
此超时可以通过 radius 属性 Session-Timeout 重新定义。0 值表示无限超时。

**pre-auth-script=\***file\*
: 指定 L2TP 会话建立前调用的外部脚本路径。脚本在收到 ICRQ 时执行，`ACCEL_L2TP_USERNAME` 环境变量提供 Proxy-Authen-Name，退出码为 0 表示允许会话，其他返回值将拒绝会话并发送 CDN。

**pre-auth-timeout=\***n\*
: 指定前置脚本允许的最大执行时间（秒）。超时或脚本异常退出将视为验证失败并拒绝会话。

## [sstp]

SSTP 模块配置。

**bind=\***x.x.x.x|ipv6address|unix:pathname|unix:@abstract\*
: 如果给定此选项，则 sstp 服务器将绑定到指定的 IP 地址或 unix pathname/abstract socket。

**port=\***n\*
: 如果给定此选项，则 sstp 服务器将绑定到指定的端口。默认为 443。

**verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 sstp 模块将产生详细日志。

**timeout=\***n\*
: 等待客户端回复的超时时间（秒）。默认为 60。

**hello-interval=\***n\*
: 如果给定此选项且大于零，则 sstp 将每 **n** 秒发送一次 echo-request，并在没有回复时断开连接。默认为 60。

**accept=\***ssl,proxy\*
: 指定传入连接接受模式。
**ssl** - 启用 SSL/TLS 支持
**proxy** - 启用 PROXY 协议 1 和 2 支持

**ssl-protocol=\***ssl2|ssl3|tls1|tls1.1|tls1.2|tls1.3\*
: 指定 OpenSSL 库支持的启用的 SSL/TLS 协议。

**ssl-dhparam=\***pemfile\*
: 指定具有 DHE 密码的 DH 参数的文件。

**ssl-ecdh-curve=\***string\*
: 指定 ECDHE 密码的曲线。值以 OpenSSL 库理解的格式指定。

**ssl-ciphers=\***string\*
: 指定启用的密码。密码以 OpenSSL 库理解的格式指定。

**ssl-prefer-server-ciphers=\***n\*
: 如果给定此选项且 **n** 大于零，则服务器密码应优先于客户端密码。默认为 0。

**ssl-pemfile=\***pemfile\*
: 指定 sstp 服务器的 PEM 格式证书文件。证书还用于计算初始 SHA1 和 SHA256 证书哈希。

**ssl-keyfile=\***keyfile\*
: 指定 sstp 服务器的 PEM 格式密钥文件。如果未设置，密钥将从 **pemfile** 证书加载。

**cert-hash-proto=\***sha1,sha256\*
: 指定可用于计算加密绑定属性中的复合 MAC 的哈希方法。默认为 sha1 和 sha256。

**cert-hash-sha1=\***hexstring\*
: 给定的十六进制值覆盖从 **pemfile** 证书计算的 SHA1 哈希或直接用于非 ssl 模式。

**cert-hash-sha256=\***hexstring\*
: 给定的十六进制值覆盖从 **pemfile** 证书计算的 SHA256 哈希或直接用于非 ssl 模式。

**host-name=\***string\*
: 如果给定此选项，则只允许到指定主机且具有相同 TLS SNI 的 sstp 连接。

**http-error=\***deny|allow|http[s]://host.tld[/path]\*
: 指定非 sstp 请求的 http 层错误行为。
**deny** - 重置连接而不发送任何错误响应
**allow** - 使用 http 特定状态代码响应
**http[s]://host.tld[/path]** - 使用 http 重定向到指定位置响应。如果未指定 **/path**，请求的 uri 将自动附加
默认值为 allow。

**ifname=\***ifname\*
: 如果给定此选项，ppp 接口将使用 **ifname** 作为模板重命名，即 sstp%d => sstp0。

**ppp-max-mtu=\***n\*
: 设置 PPP over SSTP 会话可以协商的最大 MTU 值。默认值为 1452，最大为 4087。

**session-timeout=\***n\*
: 指定最大会话时间（秒），超过此时间后，会话将被终止。
此超时可以通过 radius 属性 Session-Timeout 重新定义。0 值表示无限超时。

## [radius]

RADIUS 模块配置。

**nas-identifier=\***identifier\*
: 指定在 NAS-Identifier 属性中发送到 RADIUS 服务器并在 DM/CoA 请求中匹配的值。

**nas-ip-address=\***x.x.x.x\*
: 指定在 NAS-IP-Address 属性中发送到 RADIUS 服务器并在 DM/CoA 请求中匹配的值。DM/CoA 服务器也将绑定到该地址。

**gw-ip-address=\***x.x.x.x\*
: 指定如果从 RADIUS 服务器接收到 Framed-IP-Address，则用作 ppp 接口的本地地址。

**auth-server=\***x.x.x.x:port,secret\*
: 指定认证 RADIUS 服务器的 IP 地址、端口和密钥。（已过时）

**acct-server=\***x.x.x.x:port,secret\*
: 指定计费 RADIUS 服务器的 IP 地址、端口和密钥。（已过时）

**server=\***address,secret[,auth-port=1812][,acct-port=1813][,bind-device=][,req-limit=0][,fail-timeout=0,max-fail=0,][,weight=1][,backup]\*
: 指定 RADIUS 服务器的 IP 地址、密钥、端口。
**bind-device** - 绑定连接的设备名称或 VRF。默认情况下，设备名称未定义。
**req-limit** - 到服务器的同时请求数（0 - 无限制）。
**fail-time** - 如果服务器不响应，将其标记为不可用此时间（秒）。
**max-fail** - 连续未回复请求数，之后将服务器标记为不可用。
**weight** - 指定多服务器配置的服务器权重。
**backup** - 将服务器标记为备份服务器，即仅当所有其他服务器失败时才使用此服务器。
如果您只想指定认证或计费服务器，则将 auth-port/acct-port 设置为零。您可以指定多个 radius 服务器。

**dae-server=\***x.x.x.x:port,secret[,bind-device=]\*
: 指定动态授权扩展服务器（DM/CoA）的 IP 地址、要绑定的端口和密钥。
**bind-device** - 绑定连接的设备名称或 VRF。默认情况下，设备名称未定义。

**dm_coa_secret=\***secret*\*\*（已弃用，使用 dae-server 代替）*
: 指定在 DM/CoA 通信中使用的密钥。

**acct-interim-interval=\***n\*
: 指定发送计费信息的间隔（秒）（可以被 radius Acct-Interim-Interval 属性覆盖）

**acct-interim-jitter=\***n\*
: 指定应用于计费信息间隔的绝对最大抖动值（秒）。

**verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 radius 模块将产生详细日志。

**interim-verbose=\***n\*
: 如果给定此选项且 **n** 大于零，则 radius 模块将产生中间 radius 数据包的详细日志。

**timeout=\***n\*
: 等待服务器响应的超时时间（秒）

**max-try=\***n\*
: 指定发送 Access-Request/Accounting-Request 查询的尝试次数。

**acct-timeout=\***n\*
: 指定计费中间更新的超时时间。

**acct-delay-time=\***0|1\*
: 指定 radius 客户端是否应在计费请求中包含 Acct-Delay-Time 属性（默认 0）。

**acct-delay-start=\***n\*
: 指定发送计费启动数据包的延迟（默认 0）。

**acct-on=\***0|1\*
: 指定 radius 客户端是否应在启动时发送 Acct-Status-Type=Accounting-On 的 Account-Request，并在关闭时发送 Acct-Status-Type=Accounting-Off。

**attr-tunnel-type=\***name\*
: 指定用于发送隧道类型（作为字符串）的自定义属性名称。

**default-realm=\***realm\*
: 如果没有域，则将指定的域附加到用户名。

**strip-realm=\***0|1\*
: 从用户名中剥离域，可以与 **default-realm** 选项一起使用进行域替换。

**sid-in-auth=0|1**
: 指定 accel-ppp 是否应在 Access-Request 数据包上生成并发送 Acct-Session-Id。

**nas-port-id-in-req=\***0|1\*
: 指定 accel-ppp 是否应在 Access-Request 和 Accounting-Request 数据包上发送 NAS-Port-Id（默认 1）。

## [log]

log 和 log_file 模块的配置。

**blast-protection=\***0|1\*
: 如果给定此选项且指定为 **1**，则 radius 模块将在 Access-Request 数据包中包含 Message-Authenticator 属性。

**log-file=\***file\*
: 写入常规日志的文件路径。

**log-emerg=\***file\*
: 写入紧急消息的文件路径。

**log-fail-file=\***file\*
: 写入认证失败会话日志的文件路径。

**log-tcp=\***x.x.x.x:port\*
: 将日志发送到指定的主机。

**syslog=\***ident[,facility]\*
: 将日志发送到系统日志记录器。Facility 可以是：daemon、local0-local7 或数值。

**copy=\***n\*
: 如果给定此选项且大于零，日志引擎将在常规日志中复制会话日志。（当不使用按会话/按用户日志时很有用）

**per-session-dir=\***dir\*
: 会话日志的目录。如果指定，每个会话将单独记录到文件，文件名是唯一的会话标识符。

**per-user-dir=\***dir\*
: 用户日志的目录。如果指定，同一用户的所有会话将记录到文件，文件名是用户名。

**per-session=\***n\*
: 如果指定且 n 大于零，同一用户的每个会话将单独记录到由 "per-user-dir" 指定的目录和以用户名命名的子目录以及以唯一会话标识符命名的文件。

**level=\***n\*
: 指定日志级别，值为：
**0** 关闭所有日志记录
**1** 仅记录错误消息
**2** 记录错误和警告消息
**3** 记录错误、警告和最少信息消息（如果需要详细日志记录，请与其他模块的 verbose 选项结合使用此级别）
**4** 记录错误、警告和完整信息消息（如果需要详细日志记录，请与其他模块的 verbose 选项结合使用此级别）
**5** 记录包括调试消息在内的所有消息

## [log-pgsql]

log_pgsql 模块的配置。

**conninfo=\***conninfo\*
: 连接到 PostgreSQL 服务器的 Conninfo。

**log-table=\***table\*
: 发送日志消息的表。表必须包含以下字段：
**timestamp** timestamp
**username** text
**sessionid** text
**msg** text

## [pppd_compat]

pppd_compat 模块的配置。

**ip-pre-up=\***file\*
: ip-pre-up 脚本的路径，在 ppp 接口启动之前执行，用于在任何流量通过接口之前设置防火墙规则。

**ip-up=\***file\*
: ip-up 脚本的路径，当 ppp 接口完全配置并启动时执行。

**ip-down=\***file\*
: ip-down 脚本的路径，当会话即将终止时执行。

**ip-change=\***file\*
: ip-change 脚本的路径，用于处理 RADIUS CoA 时执行。

**radattr-prefix=\***prefix\*
: radattr 文件的前缀（例如 /var/run/radattr，生成的文件将是 /var/run/radattr.pppX）

**verbose=\***n\*
: 如果指定且大于零，pppd_module 将产生详细日志。

## [chap-secrets]

chap-secrets 模块的配置。

**gw-ip-address=\***x.x.x.x[/mask]\*
: 指定如果使用 chap-secrets 进行 IP 地址分配时用作 ppp 接口的本地地址。Mask 用于 IPoE。

**chap-secrets=\***file\*
: 指定备用 chap-secrets 文件位置（默认为 /etc/ppp/chap-secrets）。

**encrypted=\***0|1\*
: 指定 chap-secrets 是否加密（阅读 README）。

**username-hash=\***hash1[,hash2]\*
: 指定用于计算用户名哈希的哈希链。
**hash1**、**hash2** 是 openssl 已知的摘要名称（md5、sha1 等）。

## [ip-pool]

ippool 模块的配置。

**gw-ip-address=\***x.x.x.x\*
: 指定用作 ppp 接口的本地地址的单个 IP 地址。

**shuffle=\***1|0\*
: 指定是否打乱初始地址列表。

**gw=\***range\*
: 指定 ppp 接口的本地地址范围，格式如下：
**x.x.x.x/mask[,name=pool_name][,next=next_pool_name]**（例如 10.0.0.0/8）
**x.x.x.x-y[,name=pool_name][,next=next_pool_name]**（例如 10.0.0.1-254）

**tunnel=\***range\*
: 指定 ppp 接口的远程地址范围，格式如下：
**x.x.x.x/mask[,name=pool_name][,next=next_pool_name]**
**x.x.x.x-y[,name=pool_name][,next=next_pool_name]**

**x.x.x.x/mask[,name=pool_name][,next=next_pool_name] or x.x.x.x-y[,name=pool_name][,next=next_pool_name]**
: 也指定 ppp 接口的远程地址范围。

**attr=\***attribute\*
: 指定包含池名称的 Radius 属性。

**vendor=\***vendor\*
: 如果属性是供应商特定的，则在此选项中指定供应商名称。

## [ipv6-dhcp]

**aftr-gw=\***name\*
: 指定在客户端请求时在 DHCPv6 回复中返回的 AFTR-Name 选项值。

## [ipv6-pool]

ipv6pool 模块的配置。

**ipv6prefix/mask,prefix_len[,name=pool_name][,next=next_pool_name]**
: **fc00:0:1::/48,64 - 通过将前缀 fc00:0:1::/48 划分为具有 64 前缀长度的网络来指定地址池，例如：**
fc00:0:1:0::/64
fc00:0:1:1::/64
...
fc00:0:1:ffff::/64

**delegate=\***ipv6prefix/mask,prefix_len[,name=pool_name][,next=next_pool_name]\*
: 指定通过 DHCPv6 前缀委派（rfc3633）委派给客户端的前缀范围。格式与上述相同。

**gw-ip6-address=\***ipv6address\*
: 指定网关地址（仅用于 /128 前缀）

**attr-prefix=\***attribute\*
: 指定包含委派前缀池名称的 Radius 属性。

**attr-address=\***attribute\*
: 指定包含有状态地址池名称的 Radius 属性。

**vendor=\***vendor\*
: 如果属性是供应商特定的，则在此选项中指定供应商名称。

## [connlimit]

此模块限制单个源的连接速率。

**limit=\***count/time\*
: 指定可接受的连接速率，例如 limit=1/s 或 limit=10/m。

**burst=\***count\*

**timeout=\***n\*
: 指定超时时间（秒），之后模块不检查速率，直到到达 burst 数量的连接。

## [shaper]

此模块控制流量整形器。

**attr=\***name\*
: 指定包含速率信息的 radius 属性。默认 - Filter-ID。

**attr-up=\***name\*

**attr-down=\***name\*
: 分别指定包含上行和下行速率信息的 radius 属性。

**burst-factor=\***n\*
: Burst 将计算为速率乘以 burst-factor。

**up-burst-factor=\***n\*

**down-burst-factor=\***n\*
: 分别指定上行和下行的 burst 因子。

**latency=\***n\*
: 指定 tbf qdisc 的延迟参数（毫秒）。

**mpu=\***n\*
: 指定 tbf qdisc 和 policer 的 mpu 参数。

**r2q=\***n\*
: 指定根 htb qdisc 的 r2q 参数。

**quantum=\***n\*
: 指定 htb 类的 quantum 参数。

**moderate-quantum=\***1|0\*
: 如果未指定固定 quantum 并且指定了此选项，则 shaper 模块将检查 quantum 值是否有效（在 1000-200000 范围内）。

**fwmark=\***n\*
: 指定不会通过 shaper 的流量的 fwmark。

**up-limiter=\***police|htb\*
: 指定上行速率限制方法。

**down-limiter=\***tbf|htb|clsact*
: 指定下行速率限制方法。*clsact\* 是一个 policer

**leaf-qdisc=\***qdisc parameters\*
: 如果 tbf 用作 down-limiter 或 htb 用作 up-limiter 或 down-limiter，可以自动附加指定的叶 qdisc。目前实现了 sfq 和 fq_codel qdiscs。参数与 tc 相同：
sfq [ limit NUMBER ] [ perturn SECS ] [ quantum BYTES ]
fq_codel [ limit PACKETS ] [flows NUMBER ] [ target TIME ] [ interval TIME ] [quantum BYTES ] [ [no]ecn ]

**rate-multiplier=\***n\*
: 由于 accel-ppp 以千比特为基础操作速率，如果您以不同基础发送速率，则可以使用此选项将值转换为千比特。

**rate-limit=\***download_speed/upload_speed\*
: 指定 accel-ppp 是否应为客户端设置默认速率限制。客户端速率限制将被 RADIUS 过滤器属性或 chap-secrets 速率限制参数覆盖。

## [cli]

命令行接口的配置。

**verbose=\***n*
: 如果 *n* = 1，则 cli 模块将记录每个连接的 IP 地址。
如果 *n\* = 2，则 cli 模块还将记录传递的命令。

**tcp=\***host:port*
: 定义 TCP 模块将监听传入连接的 IP 地址和端口。当 *host\* 为空时，TCP 模块在所有本地接口上监听。如果未定义此选项，则不加载。

**telnet=\***host:port*
: 定义 Telnet 模块将监听传入连接的 IP 地址和端口。当 *host\* 为空时，Telnet 模块在所有本地接口上监听。如果未定义此选项，则不加载。

**password=\***passwd\*
: 定义 TCP 和 Telnet 模块用于验证客户端的密码。如果未定义此选项，则不执行认证。

**prompt=\***prompt*
: 定义 Telnet 模块使用的提示字符串（默认为 *accel-ppp\*）。

**history-file=\***filename*
: 定义 Telnet 模块用于加载和存储其命令历史记录的文件（默认为 */var/lib/accel-ppp/history\*）。

**sessions-columns=\***column_list*
: 定义 "show sessions" 命令显示的默认列集（默认为 *ifname,username,calling-sid,ip,rate-limit,type,comp,state,uptime\*）。
**可用列：**
**ifname** - 接口名称
**username** - 用户名
**ip** - IP 地址
**ip6** - IPv6 地址
**ip6-dp** - IPv6 委派前缀
**type** - 连接类型 [pppoe|ipoe|pptp|l2tp|sstp]
**state** - 会话状态
**uptime** - 在线时间（人类可读）
**uptime-raw** - 在线时间（秒）
**calling-sid** - 主叫站 ID
**called-sid** - 被叫站 ID
**sid** - 会话 ID
**comp** - 压缩/加密方法
**inbound-if** - 入站接口
**service-name** - PPPoE 服务名称
**rx-bytes** - 接收字节数（人类可读）
**tx-bytes** - 发送字节数（人类可读）
**rx-bytes-raw** - 接收字节数
**tx-bytes-raw** - 发送字节数
**rx-pkts** - 接收数据包数
**tx-pkts** - 发送数据包数
**netns** - 网络命名空间
**vrf** - 虚拟路由和转发
无效的列名将被静默丢弃。
