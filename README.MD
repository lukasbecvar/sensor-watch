# Sensor Watch
SensorWatch is a native Linux desktop hardware monitoring application written in C++20. It provides a lightweight custom dark UI for monitoring CPU, GPU, storage, motherboard, and other temperature sensors exposed by the Linux kernel.

> [!IMPORTANT]
> **This project has been discontinued and is no longer maintained.**
>
> Development has moved to a new project:
>
> **[Computer Center](https://github.com/lukasbecvar/computer-center)**
>
> Please use the new repository for all future updates and development.

## Preview
![preview](.github/assets/preview.png)

## Features
- Native Linux desktop app (C++20 + SDL3 custom UI)
- Read-only hardware monitoring (never writes to hwmon / system settings)
- Automatic sensor discovery from `/sys/class/hwmon`, `/sys/class/thermal`, and NVMe sysfs
- CPU, GPU, storage, motherboard, and other sensor categories
- Per-sensor current / minimum / maximum temperature tracking
- Configurable refresh interval (500 ms, 1 s, 2 s, 5 s, 10 s)
- In-memory temperature history (5 / 15 / 30 minutes, 1 / 3 / 12 hours or the whole session)
- Configurable warning/critical alarms with cooldown and recovery notifications
- Desktop notifications via DBus (Freedesktop Notifications)
- System tray integration via StatusNotifierItem (SNI) over DBus with right-click context menu: open/hide dashboard, pause/resume monitoring, toggle start-with-system, exit
- Background monitoring when the main window is hidden
- Start-with-system support via XDG autostart desktop entry
- Lightweight file logging with rotation
- TOML config persistence in XDG config directory
- Docker-only dependency installation for builds/packaging
- DEB/RPM packaging via CPack
- GitHub Actions workflows for Debian/Fedora release packaging (created, not executed)

## Build (Host, no dependency installation)
The project includes a `--docker` build path so dependencies are installed only inside Docker containers.
### Native binary via Docker (recommended for clean build)
```bash
./build.sh --docker --no-tests
```
Output:

```text
build/sensorwatch
```
### Native binary on host (only if dependencies are already present)
```bash
./build.sh --no-tests
```
Common options:
```bash
./build.sh --clean
./build.sh --no-tests
./build.sh --werror
./build.sh -j 8
./build.sh --help
```

## Run
```bash
./build/sensorwatch
```
Options:
```bash
./build/sensorwatch --minimized
./build/sensorwatch --version
./build/sensorwatch --help
```

## Packaging
Docker-based packaging (no host package manager installs):
```bash
./package.sh --docker -p DEB
./package.sh --docker -p RPM
```
Local packaging (requires packaging tools already present):
```bash
./package.sh
./package.sh -p DEB
./package.sh -p RPM
./package.sh --version 1.1.1
```
Package outputs are written to:
```text
dist/
```

## Docker Images
- `docker/debian.Dockerfile` – Ubuntu/Debian build + DEB packaging environment
- `docker/fedora.Dockerfile` – Fedora build + RPM packaging environment

## Configuration
User config:
```text
~/.config/sensorwatch/config.toml
```
Logs:
```text
~/.local/share/sensorwatch/logs/sensorwatch.log
```
The app creates default config/log directories at runtime in user XDG locations. Malformed config values fall back to safe defaults.

## GitHub Actions
Created workflows (not executed by this agent):
- `.github/workflows/distribute-release-debian.yml`
- `.github/workflows/distribute-release-fedora.yml`
They are configured for release/manual dispatch, build/test/package validation, and artifact/release attachment. The user should push and test them independently.

## License
MIT (see `LICENSE`).
