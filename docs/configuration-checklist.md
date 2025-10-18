# ACCEL-PPP 配置检查清单

本文档提供配置检查清单，帮助确保 ACCEL-PPP 配置完整和正确。

## 目录

- [必需配置项](#必需配置项)
- [访问控制配置检查](#访问控制配置检查)
- [L2TP 配置检查](#l2tp-配置检查)
- [PPP 配置检查](#ppp-配置检查)
- [性能和安全优化](#性能和安全优化)
- [配置验证命令](#配置验证命令)

---

## 必需配置项

### 核心模块 `[modules]`

```ini
[modules]
# ✓ 必须启用需要的协议模块
l2tp              # L2TP 协议
pptp              # PPTP 协议
pppoe             # PPPoE 协议

# ✓ 必须启用认证模块
auth_mschap_v2    # MS-CHAP v2 认证
auth_mschap_v1    # MS-CHAP v1 认证
auth_chap_md5     # CHAP MD5 认证
auth_pap          # PAP 认证

# ✓ 必须启用认证源（二选一或同时启用）
radius            # RADIUS 认证
#chap-secrets     # 本地文件认证

# ✓ 必须启用 IP 地址分配模块
ippool            # IPv4 地址池

# ✓ 必须启用日志模块
log_file          # 文件日志
```

### 客户端 IP 范围 `[client-ip-range]`

```ini
# ✓ 必须配置：允许连接的客户端 IP 范围
[client-ip-range]
10.0.0.0/8
192.168.0.0/16
172.16.0.0/12

# ⚠ 警告：L2TP/PPTP 如果不配置此项，可能导致内核软锁死
```

### IP 地址池 `[ip-pool]`

```ini
# ✓ 必须配置：服务器端网关地址
[ip-pool]
gw-ip-address=192.168.100.1

# ✓ 必须配置：客户端 IP 地址范围
192.168.100.2-254
```

---

## 访问控制配置检查

### 基础访问控制 `[common]`

- [ ] **单会话控制**
  ```ini
  # 推荐：防止同一用户多次登录
  single-session=replace  # 或 deny
  ```
  - `replace` - 踢掉旧会话，允许新会话
  - `deny` - 拒绝新会话

- [ ] **大小写敏感性**
  ```ini
  # 可选：单会话验证是否忽略用户名大小写
  single-session-ignore-case=0  # 0=区分大小写，1=忽略大小写
  ```

- [ ] **最大会话数限制**
  ```ini
  # 推荐：限制总并发会话数
  max-sessions=5000  # 根据服务器能力调整
  ```

- [ ] **最大启动会话数**
  ```ini
  # 推荐：限制同时进行认证的会话数（防止认证洪水攻击）
  max-starting=100  # 根据认证服务器能力调整
  ```

- [ ] **IP 冲突检测**
  ```ini
  # 可选：防止 IP 地址冲突（有性能开销）
  check-ip=1  # 1=启用检测，0=禁用
  ```

### 连接速率限制 `[connlimit]`

- [ ] **启用 connlimit 模块**
  ```ini
  [modules]
  connlimit
  ```

- [ ] **配置速率限制**
  ```ini
  [connlimit]
  # 必须：连接速率限制
  limit=10/min      # 格式：count/time (s=秒, m=分钟, h=小时)
  
  # 必须：突发连接数
  burst=3           # 允许的瞬时连接数
  
  # 必须：速率限制重置超时
  timeout=60        # 秒
  ```

### 网络缓冲区配置 `[common]`

- [ ] **Netlink 缓冲区**（高并发场景建议调整）
  ```ini
  # 可选：增大缓冲区以避免数据丢失
  nl-snd-buffer=65536      # 默认 32768
  nl-rcv-buffer=2097152    # 默认 1048576
  ```

---

## L2TP 配置检查

### 基础配置 `[l2tp]`

- [ ] **启用 L2TP 模块**
  ```ini
  [modules]
  l2tp
  ```

- [ ] **绑定地址和端口**
  ```ini
  [l2tp]
  # 可选：绑定特定 IP（默认绑定所有地址）
  #bind=192.168.1.1
  
  # 可选：绑定端口（默认 1701）
  #port=1701
  ```

- [ ] **主机名配置**
  ```ini
  # 推荐：设置有意义的主机名
  host-name=my-l2tp-server  # 默认 accel-ppp
  ```

### 超时和重传配置

- [ ] **Hello 保活**
  ```ini
  # 推荐：启用隧道保活
  hello-interval=60  # 秒，0 表示禁用
  ```

- [ ] **超时配置**
  ```ini
  # 推荐：隧道协商超时
  timeout=60  # 秒
  ```

- [ ] **重传控制**
  ```ini
  # 推荐：配置重传参数
  rtimeout=1         # 初始重传超时（秒）
  rtimeout-cap=16    # 最大重传超时（秒），必须 >= rtimeout
  retransmit=5       # 最大重传次数
  recv-window=16     # 接收窗口大小（1-32768）
  ```

### 安全配置

- [ ] **隧道密钥**
  ```ini
  # 强烈推荐：启用隧道认证
  secret=your-secret-key
  ```

- [ ] **AVP 隐藏**
  ```ini
  # 推荐：加密敏感 AVP
  hide-avps=1  # 0=禁用，1=启用
  ```

- [ ] **数据序列化**
  ```ini
  # 可选：数据包序列化
  dataseq=allow  # deny|allow|prefer|require
  ```

- [ ] **AVP 宽容模式**
  ```ini
  # 推荐：严格模式（安全）
  avp_permissive=0  # 0=严格，1=宽容
  ```

### 兼容性配置

- [ ] **DIR-300 兼容**（仅在需要时启用）
  ```ini
  # 特殊：某些有缺陷的客户端
  #dir300_quirk=1
  ```

- [ ] **乱序处理**
  ```ini
  # 可选：乱序数据包重排序超时（毫秒）
  reorder-timeout=0  # 0=不重排序
  ```

### MTU 配置

- [ ] **最大 MTU**
  ```ini
  # 推荐：根据网络环境调整
  ppp-max-mtu=1420  # 默认 1420，考虑 L2TP/UDP/IP 开销
  ```

### IP 池配置

- [ ] **指定 IP 池**
  ```ini
  # 可选：使用特定的 IP 池
  #ip-pool=l2tp
  #ipv6-pool=l2tp
  #ipv6-pool-delegate=l2tp
  ```

---

## PPP 配置检查

### 基础配置 `[ppp]`

- [ ] **详细日志**
  ```ini
  [ppp]
  verbose=1  # 0=关闭，1=开启
  ```

- [ ] **MTU/MRU 配置**
  ```ini
  min-mtu=1280   # 最小允许的 MTU
  mtu=1400       # 服务器端 MTU
  mru=1400       # 首选 MRU
  ```

### 协议配置

- [ ] **IPv4/IPv6 配置**
  ```ini
  # 推荐：明确指定 IPv4/IPv6 策略
  ipv4=require  # deny|allow|prefer|require
  ipv6=deny     # 如果不需要 IPv6，建议禁用
  ```

- [ ] **加密配置**
  ```ini
  # 推荐：根据安全需求配置 MPPE
  #mppe=require  # deny|allow|prefer|require
  ```

### 心跳配置

- [ ] **LCP Echo 配置**（二选一）
  ```ini
  # 方式一：固定间隔
  lcp-echo-interval=30  # 秒
  lcp-echo-failure=3    # 最大失败次数
  
  # 方式二：自适应超时（推荐）
  lcp-echo-interval=30
  lcp-echo-timeout=120  # 秒，启用后 lcp-echo-failure 无效
  ```

### 接口管理

- [ ] **接口缓存**
  ```ini
  # 推荐：启用接口缓存以提高性能
  unit-cache=10  # 缓存的接口数量
  ```

---

## 性能和安全优化

### 认证配置 `[auth]`

- [ ] **认证超时**
  ```ini
  [auth]
  timeout=10        # 认证超时（秒）
  max-failure=3     # 最大失败次数
  ```

- [ ] **禁用测试模式**
  ```ini
  # 确保生产环境禁用这些选项
  noauth=0          # 0=需要认证，1=跳过认证
  any-login=0       # 0=正常认证，1=允许任意登录
  ```

### 日志配置 `[log]`

- [ ] **日志级别**
  ```ini
  [log]
  log-file=/var/log/accel-ppp/accel-ppp.log
  log-emerg=/var/log/accel-ppp/emerg.log
  log-fail-file=/var/log/accel-ppp/auth-fail.log
  
  # 日志级别：1=错误, 2=警告, 3=信息, 4=详细, 5=调试
  level=3  # 生产环境推荐 2 或 3
  ```

### RADIUS 配置 `[radius]`（如果使用）

- [ ] **RADIUS 服务器**
  ```ini
  [radius]
  nas-identifier=my-l2tp-server
  nas-ip-address=192.168.1.1
  
  # 必须：配置 RADIUS 服务器
  server=127.0.0.1,secret123,auth-port=1812,acct-port=1813
  
  # 推荐：启用 Message-Authenticator
  blast-protection=1
  ```

---

## 配置验证命令

### 检查配置语法

```bash
# 测试配置文件（不启动服务）
sudo accel-pppd -t -c /etc/accel-ppp.conf
```

### 查看运行状态

```bash
# 查看服务状态
sudo systemctl status accel-ppp

# 查看统计信息
accel-cmd show stat

# 查看活动会话
accel-cmd show sessions
```

### 检查日志

```bash
# 查看主日志
sudo tail -f /var/log/accel-ppp/accel-ppp.log

# 查看认证失败日志
sudo tail -f /var/log/accel-ppp/auth-fail.log

# 查看核心错误日志
sudo tail -f /var/log/accel-ppp/core.log
```

### 测试连接速率限制

```bash
# 从同一 IP 快速发起多个连接，观察是否被限制
# 应该看到类似 "connlimit: drop xxx" 的日志
```

---

## 常见配置问题

### 问题 1：客户端无法连接

**检查项**：
- [ ] `[client-ip-range]` 是否包含客户端 IP
- [ ] 防火墙是否开放端口（L2TP: UDP 1701）
- [ ] 服务是否正常运行
- [ ] 日志中是否有错误信息

### 问题 2：连接频繁断开

**检查项**：
- [ ] `lcp-echo-interval` 和 `lcp-echo-timeout` 配置是否合理
- [ ] 网络质量是否稳定
- [ ] MTU 配置是否正确

### 问题 3：认证失败

**检查项**：
- [ ] RADIUS 服务器是否可达
- [ ] 认证凭证是否正确
- [ ] 查看 `/var/log/accel-ppp/auth-fail.log`

### 问题 4：性能问题

**检查项**：
- [ ] `max-sessions` 是否设置过高
- [ ] 是否启用了 `check-ip`（有性能开销）
- [ ] 是否需要增大 netlink 缓冲区
- [ ] CPU 和内存资源是否充足

---

## 配置模板

### 最小化配置（测试用）

```ini
[modules]
l2tp
auth_mschap_v2
ippool
log_file

[core]
log-error=/var/log/accel-ppp/core.log
thread-count=4

[ppp]
ipv4=require

[l2tp]
verbose=1

[client-ip-range]
10.0.0.0/8

[ip-pool]
gw-ip-address=192.168.100.1
192.168.100.2-254

[log]
log-file=/var/log/accel-ppp/accel-ppp.log
level=3
```

### 生产环境配置（推荐）

请参考 `configuration-l2tp-ppp-access.md` 中的 "典型 L2TP 服务器配置" 和 "安全加固配置" 示例。

---

## 总结

使用本检查清单可以确保：

1. ✓ 所有必需配置项已设置
2. ✓ 访问控制措施已实施
3. ✓ 安全选项已启用
4. ✓ 性能参数已优化
5. ✓ 日志已正确配置

定期审查配置并根据实际运行情况调整参数。
