# WARP.md

This file provides guidance to WARP (warp.dev) when working with code in this repository.

## Rules

- 请一直使用简体中文交互
- 更新文档不要更新Rules
- 文档保存在 /docs 下

## Project Overview

ACCEL-PPP is a high-performance, multi-threaded PPP server daemon written in C. It implements PPTP, PPPoE, L2TPv2, SSTP, and IPoE protocols with its own PPP implementation (not using pppd). The daemon runs in userspace while leveraging kernel-mode protocol implementations.

## Build System

### Standard Build Process

```bash
# From project root
mkdir build && cd build

# Basic configuration
cmake -DBUILD_IPOE_DRIVER=TRUE \
      -DBUILD_VLAN_MON_DRIVER=TRUE \
      -DCMAKE_INSTALL_PREFIX=/usr \
      -DKDIR=/usr/src/linux-headers-$(uname -r) \
      -DLUA=TRUE \
      -DSHAPER=TRUE \
      -DRADIUS=TRUE \
      -DCPACK_TYPE=Ubuntu22 \
      ..

make
sudo make install
```

### CMake Build Options

- `BUILD_IPOE_DRIVER`: Build IPoE kernel driver (TRUE/FALSE)
- `BUILD_VLAN_MON_DRIVER`: Build VLAN monitoring kernel driver (TRUE/FALSE)
- `BUILD_PPTP_DRIVER`: Build PPTP kernel driver (TRUE/FALSE)
- `BUILD_DRIVER_ONLY`: Only build kernel drivers (TRUE/FALSE)
- `KDIR`: Kernel headers directory (default: /usr/src/linux)
- `CMAKE_INSTALL_PREFIX`: Installation prefix (default: /usr/local)
- `CMAKE_BUILD_TYPE`: Build type (Release/Debug)
- `RADIUS`: Enable RADIUS support (TRUE/FALSE, default TRUE)
- `SHAPER`: Enable traffic shaper (TRUE/FALSE)
- `LUA`: Enable Lua scripting (TRUE/FALSE)
- `LOG_PGSQL`: Enable PostgreSQL logging (TRUE/FALSE)
- `CRYPTO`: Crypto library (OPENSSL/TOMCRYPT/INTERNAL, default OPENSSL)
- `NETSNMP`: Enable SNMP support (TRUE/FALSE)
- `MEMDEBUG`: Enable memory debugging (TRUE/FALSE)

### Dependencies

- cmake >= 2.6
- Linux kernel >= 2.6.25
- libpcre2-dev
- libssl-dev (openssl >= 0.9.8)
- liblua5.1-dev (optional, for Lua support)
- net-snmp (optional, for SNMP support)
- Linux kernel headers (for building kernel drivers)

### Build for Development with Debug

```bash
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Debug \
      -DMEMDEBUG=TRUE \
      -DBUILD_IPOE_DRIVER=TRUE \
      -DBUILD_VLAN_MON_DRIVER=TRUE \
      ..
make
```

### Kernel Module Loading

After building with driver support, load the kernel modules:

```bash
sudo insmod build/drivers/vlan_mon/driver/vlan_mon.ko
sudo insmod build/drivers/ipoe/driver/ipoe.ko
```

## Testing

### Test Prerequisites

```bash
# Install pytest and dependencies
sudo apt install python3-pytest python3-pytest-dependency python3-pytest-order

# Or via pip
sudo pip3 install pytest pytest-dependency pytest-order

# Install test tools
sudo apt install iproute2 ppp pppoe isc-dhcp-client
```

### Running Tests

```bash
# From tests directory
sudo python3 -m pytest -Wall --order-dependencies -v

# Skip kernel driver tests
sudo python3 -m pytest -Wall --order-dependencies -v -m "not ipoe_driver and not vlan_mon_driver"
```

### Code Coverage

Build with coverage support:

```bash
rm -rf build && mkdir build && cd build
cmake -DBUILD_IPOE_DRIVER=TRUE \
      -DBUILD_VLAN_MON_DRIVER=TRUE \
      -DCMAKE_INSTALL_PREFIX=/usr \
      -DKDIR=/usr/src/linux-headers-$(uname -r) \
      -DLUA=TRUE \
      -DSHAPER=TRUE \
      -DRADIUS=TRUE \
      -DCMAKE_C_FLAGS="--coverage -O0" \
      ..
make
sudo make install
```

Run tests and generate coverage reports:

```bash
# From project root
sudo python3 -m pytest -Wall --order-dependencies tests -v
mkdir tests/report
gcovr --config=tests/gcovr.conf
gcovr --config=tests/gcovr.conf --html --html-details --output=tests/report/accel-ppp.html
```

## Architecture

### Core Components

#### Triton Framework (`accel-pppd/triton/`)

Multi-threaded I/O framework that powers the daemon. Uses context switching and thread pools for high-performance event handling. This is the foundation of all I/O operations.

#### Protocol Controllers (`accel-pppd/ctrl/`)

Each subdirectory implements a specific protocol:

- `pptp/`: PPTP protocol implementation
- `pppoe/`: PPPoE protocol implementation (including TR-101 extensions)
- `l2tp/`: L2TPv2 protocol implementation
- `sstp/`: SSTP protocol implementation
- `ipoe/`: IPoE (IP over Ethernet) implementation

#### PPP Implementation (`accel-pppd/ppp/`)

Custom PPP implementation (not using pppd). Handles PPP negotiation, LCP, IPCP, IPv6CP, authentication protocols (PAP, CHAP, MS-CHAPv1/v2), and MPPE encryption.

#### Authentication (`accel-pppd/auth/`)

Extensible authentication modules. Supports RADIUS, chap-secrets files, and custom authentication sources.

#### RADIUS (`accel-pppd/radius/`)

RADIUS client implementation supporting authentication, accounting, DM/CoA extensions, and integration with IP pools and shaper.

#### Traffic Shaper (`accel-pppd/shaper/`)

Built-in traffic shaper supporting tbf/htb qdiscs and clsact policers. Integrates with RADIUS attributes for rate limiting.

#### CLI (`accel-pppd/cli/`)

Telnet-based command-line interface for runtime management. Client tool: `accel-cmd`.

#### Kernel Drivers (`drivers/`)

- `ipoe/`: IPoE kernel module
- `vlan_mon/`: VLAN monitoring kernel module
- `pptp/`: PPTP kernel module (optional, conflicts with ip_gre)

### Module System

accel-pppd uses a modular architecture where functionality is loaded as modules. Modules are enabled in the configuration file under `[modules]` section.

### Threading Model

- Multi-threaded using triton framework
- Context-based execution (not one thread per session)
- High-performance I/O using epoll
- Thread pool dynamically handles contexts

## Development Workflow

### Starting the Daemon

```bash
# With default config
sudo accel-pppd -d -c /etc/accel-ppp.conf

# In foreground for debugging
sudo accel-pppd -c /etc/accel-ppp.conf
```

### Using CLI

```bash
# Show statistics
accel-cmd show stat

# Show active sessions
accel-cmd show sessions

# Terminate session
accel-cmd terminate if ppp0

# Reload configuration
accel-cmd reload
```

### Configuration

Main configuration file: `/etc/accel-ppp.conf`
Reference: `man accel-ppp.conf` after installation

### Debugging

- Use `CMAKE_BUILD_TYPE=Debug` for debug builds
- Enable `MEMDEBUG` for memory debugging with stack protection
- Check logs in `/var/log/accel-ppp/` (if file logging is enabled)
- Use CLI to inspect runtime state

## Important Warnings

1. **PPTP driver conflicts**: The pptp kernel driver conflicts with ip_gre driver. Ensure ip_gre is not loaded when using PPTP.
2. **Don't mix with poptop**: Do not mix accel-ppp connections with poptop's pptpd. Ensure no pptpd connections exist before starting accel-ppp.
3. **chap-secrets encryption**: Password encryption is incompatible with auth_chap_md5 module. Use MS-CHAP variants instead.
4. **Kernel headers required**: Building with driver support requires matching kernel headers installed.

## Code Conventions

- Written in C with GNU extensions (-D_GNU_SOURCE)
- Uses list.h-style linked lists
- Memory pools (mempool_t) for efficient allocation
- Spinlocks and mutexes for synchronization
- Thread-local storage (\_\_thread) for per-thread context

## CI/CD

GitHub Actions workflows:

- `build-and-run.yml`: Build and basic smoke test
- `run-tests.yml`: Full pytest test suite
- `run-tests-asan-ubsan.yml`: Tests with AddressSanitizer and UndefinedBehaviorSanitizer
- `run-tests-32bit.yml`: 32-bit architecture tests
- `run-tests-bigendian.yml`: Big-endian architecture tests

Packages are built for: Debian, Ubuntu, Alpine, Gentoo, Fedora
