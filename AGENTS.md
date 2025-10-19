# Repository Guidelines

## Rules
- 请一直使用简体中文交互

## Project Structure & Module Organization
- `accel-pppd/` contains the daemon core, protocol modules, and headers under `accel-pppd/include/`; keep new code near its protocol directory.
- `drivers/` holds kernel drivers (`ipoe`, `vlan_mon`, `pptp`); rebuild against your target kernel and never commit `.ko` artifacts.
- `crypto/` provides crypto helpers, `contrib/` bundles packaging scripts, and reference docs live in `docs/` and `rfc/`.
- `tests/` houses the pytest suite and `gcovr` config; build outputs belong under `build/`.

## Build, Test, and Development Commands
- `cmake -S . -B build -DBUILD_DRIVER=TRUE -DKDIR=/usr/src/linux-headers-$(uname -r) -DLUA=TRUE -DSHAPER=TRUE -DRADIUS=TRUE` prepares a full-featured build tree; tweak flags as needed.
- `cmake --build build -j$(nproc)` compiles userland binaries and kernel modules; follow with `sudo cmake --install build` or `cpack -G DEB`.
- `sudo python3 -m pytest -Wall --order-dependencies tests -v` runs integration tests; skip driver suites via `-m "not ipoe_driver and not vlan_mon_driver"`.
- Coverage: `gcovr --config=tests/gcovr.conf --html --output=tests/report/accel-ppp.html`; reset by recreating `build/` or using `gcovr -d`.

## Coding Style & Naming Conventions
- C sources follow a Linux kernel inspired style: tabs for indentation, braces on their own line, `snake_case` symbols, uppercase macros.
- Place shared declarations in `accel-pppd/include/`, prefer file-local `static` helpers, and note thread-safety when touching global state.
- Update docs when you change defaults (`accel-ppp.conf`, `docs/*`) and keep log messages terse.

## Testing Guidelines
- Tests assume binaries are installed under `/usr/sbin`; after building, insert kernel modules with `sudo insmod build/drivers/ipoe/driver/ipoe.ko` and `vlan_mon.ko`.
- Name pytest files `test_<feature>.py`, use `@pytest.mark.<driver>` markers for hardware-dependent cases.
- Cover new protocol paths before merging; extend `gcovr.conf` only when directories move.

## Commit & Pull Request Guidelines
- Follow the Conventional Commit pattern: `type(scope): summary` (e.g., `fix(auth): pass mschap_error to failure handler`); prefer English.
- Keep patches focused, bundle config and doc updates with the behavior change, and reference related issues or RFCs.
- PR descriptions should call out build flags, test commands (pytest, gcovr), and operational impact or restart needs.

## Runtime & Security Notes
- Version control only sanitized configuration samples under `contrib/` or `docs/examples`; never commit live secrets or node-specific IPs.
- Document capabilities or sudo requirements when adding services, and default to least privilege for telnet or CLI bindings.
