# ACCEL-PPP 文档目录

本目录包含 ACCEL-PPP 项目的中文配置文档。

## 文档列表

### 配置文档

- **[configuration-l2tp-ppp-access.md](./configuration-l2tp-ppp-access.md)** - L2TP、PPP 和访问控制配置
  - PPP 协议配置（MTU、加密、IPv4/IPv6、心跳）
  - L2TP 隧道配置（重传控制、安全、超时）
  - 访问控制配置（会话限制、连接速率限制）
  - 认证配置
  - 客户端 IP 范围配置

- **[configuration-checklist.md](./configuration-checklist.md)** - 配置检查清单
  - 必需配置项
  - 访问控制配置检查
  - L2TP 和 PPP 配置检查
  - 性能和安全优化
  - 配置验证命令
  - 常见配置问题排查

- **[accel-ppp-manual-zh_CN.md](./accel-ppp-manual-zh_CN.md)** - ACCEL-PPP 配置手册（完整版）
  - 所有模块的完整配置参考
  - 包括 PPTP、PPPoE、L2TP、SSTP、IPoE 所有协议
  - RADIUS、认证、日志、IP 池等所有模块
  - 流量整形、CLI 等高级功能
  - 从 accel-ppp.md 翻译而来

## 其他资源

### 项目根目录文档

- **[/README](../README)** - 项目主要说明文档（英文）
- **[/WARP.md](../WARP.md)** - Warp 开发环境指南

### 配置文件

- **[/accel-pppd/accel-ppp.conf](../accel-pppd/accel-ppp.conf)** - 配置文件示例
- **[/accel-pppd/accel-ppp.conf.5](../accel-pppd/accel-ppp.conf.5)** - 配置文件 man 手册（英文）

### 测试文档

- **[/tests/README.md](../tests/README.md)** - 测试说明文档

## 文档说明

- 所有配置文档均以简体中文编写，便于中文用户理解和使用
- 配置项包含详细的参数说明、默认值和使用建议
- 提供实际的配置示例和安全加固建议
- 配置文档基于 ACCEL-PPP 最新版本编写

## 贡献

如果您发现文档中有错误或需要补充的内容，欢迎提交 PR 或 Issue。

## 许可

本文档遵循与 ACCEL-PPP 项目相同的许可协议。
