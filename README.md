# LILYGO Cellular

**English** | [简体中文](README.zh-CN.md)

LILYGO Cellular is a cellular network, signal, modem, and GNSS monitor for LILYGO UI. It is built with C++17, [LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit), and LVGL 9.5. The interface uses iOS-inspired information cards and navigation, with layouts for portrait, landscape, and compact desktop viewports.

The application communicates with an nRF9151 running Nordic Serial LTE Modem (SLM) firmware. It provides a CM0 ARM64 Linux build and an SDL2 desktop simulator for development and testing. The protocol and information grouping are based on the [Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play) app and the [T-Display-K230 cellular implementation](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher).

## Preview

<p>
  <img src="assets/previews/preview1.png" alt="Cellular network and signal overview" width="240">
  <img src="assets/previews/preview-landscape.png" alt="Responsive landscape overview" width="240">
  <img src="assets/previews/preview-location.png" alt="GNSS position and satellite sky view" width="240">
  <img src="assets/previews/preview-at-logs.png" alt="AT command log search" width="240">
</p>

## Features

- **Cellular overview:** view the operator, SIM state, registration, serving-cell values, RSRP / RSRQ, and recent signal history. The page shows MCC / MNC, TAC, Cell ID, PCI, EARFCN, and LTE band when the modem provides them.
- **Modem and SIM:** inspect IMEI, firmware, ICCID, IMSI, APN, packet-data state, IP address, and raw modem activity. Set the APN, activate or deactivate data, and run a ping diagnostic.
- **GNSS location:** start and stop GNSS, view latitude, longitude, altitude, UTC, HDOP, visible satellites, a sky plot, and NMEA data.
- **AT command log:** review each command with its complete response and error text, search commands or response content, browse ten records per page, and clear the current session log. Search is case-insensitive and keeps complete multi-line transactions together.
- **Responsive interface:** use the same navigation and state model in portrait and landscape layouts. The Debug page includes an on-screen keyboard for command and response searches.
- **Demo and hardware modes:** the desktop simulator starts with explicit local demo data. Real mode reads the modem's responses and leaves unsupported or missing values unknown instead of filling them with demo values.
- **Background modem work:** serial exchanges and polling run outside the LVGL view code, while state updates are published on the UI thread.

The monitor targets the LTE-M / NB-IoT, SIM, serving-cell, signal, and GNSS capabilities exposed by one nRF9151 modem. Other modems may support basic AT commands but are not guaranteed to support Nordic `AT#X...` and `AT%X...` extensions. GNSS requires compatible SLM firmware, a modem UART, and a GNSS antenna with a usable view of the sky. Modem power, pin multiplexing, SIM installation, antenna wiring, and serial permissions are provided by the device system.

While a real modem is connected and idle, the application performs read-only monitoring every five seconds and keeps the most recent 60 RSRP samples. AT history is kept in memory for the current process, up to 200 transactions or 128 KiB of text. Demo mode does not open a serial port or transmit data. A real connection failure stays visible as an error and does not silently switch to demo mode.

## Development Environment

Project identity, version, package metadata, and build entry points come from [`lpm.toml`](lpm.toml) and [`CMakePresets.json`](CMakePresets.json). Run project commands from the repository root.

### Get the Source

```sh
git clone --recurse-submodules https://github.com/LILYGO-UI/cellular.git
cd cellular
```

For an existing checkout, initialize the pinned AppKit dependency:

```sh
git submodule update --init --recursive
```

The project consumes AppKit directly from `third_party/cm0-appkit`; a separate prebuilt AppKit installation is not required for the simulator. The bundled LVGL 9.5.0 source is used by the presets, and network fetching is disabled.

### Host Dependencies

Use CMake 3.21 or later, CTest and CPack, a C/C++ compiler with C++17 support, `pkg-config`, `patch`, SDL2, FreeType, Git, and LPM. The SDL2 simulator uses the host display; FreeType provides font rendering; AppKit supplies the bundled LVGL sources and shared UI fonts.

#### Debian 12 / Ubuntu 24.04 or Later

```sh
sudo apt update
sudo apt install build-essential cmake git pkg-config patch libsdl2-dev \
  libfreetype6-dev python3 python3-venv python3-pip
```

On older distributions, upgrade CMake and Python to the minimum versions above.

#### macOS

Install the Xcode Command Line Tools if needed, then install dependencies with [Homebrew](https://brew.sh/):

```sh
xcode-select --install
brew install git cmake pkg-config patch sdl2 freetype python
```

Complete the Homebrew shell setup so that `brew` and its installed tools are on `PATH`.

#### LPM

CMake invokes `lpm metadata --format cmake` during configuration. Install LPM in a project-local Python environment:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "git+https://github.com/LILYGO-UI/lpm.git"
lpm --version
```

Reactivate the environment with `. .venv/bin/activate` in each new terminal before running `lpm`. CMake searches `.venv/bin` as well as `PATH`. An existing LPM installation can also be selected with `-DLPM_EXECUTABLE=/absolute/path/to/lpm` during configuration.

Check the host environment before building:

```sh
cmake --version
python --version
pkg-config --modversion sdl2 freetype2
lpm metadata --format cmake
```

### Device Cross Compiler

Skip this step when only building the desktop simulator. CM0 device builds require an AArch64 Linux cross compiler on the development machine.

**Debian / Ubuntu:**

```sh
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
```

**Apple Silicon macOS:**

```sh
brew install aarch64-unknown-linux-gnu
```

The BSP toolchain expects these executable names on `PATH`:

```sh
aarch64-linux-gnu-gcc --version
aarch64-linux-gnu-g++ --version
```

See [CM0BspBuilder](https://github.com/LILYGO-UI/CM0BspBuilder) for SDK host and compiler requirements. The BSP supplies target headers and libraries but does not install the host cross compiler.

## Build and Test

After completing the environment setup, use LPM from the repository root. It reads the build presets and package output directory from `lpm.toml`.

### Desktop Simulator

```sh
lpm start --foreground
```

This configures, builds, and starts the SDL2 simulator. To reuse an existing build:

```sh
CELLULAR_DEMO=1 lpm start --no-build --foreground
```

Desktop platforms default to local demo mode. Demo mode displays simulated modem, cellular, signal, and GNSS values without opening a serial port. A graphical desktop session is required.

To use a real modem on a Linux device, the AppKit platform profile selects the
default nRF9151 UART (`/dev/ttyACM0` on CM0 and `/dev/ttyS3` on K230), with 115200 baud,
8 data bits, no parity, and one stop bit. The port can be overridden and real
mode can be selected explicitly:

```sh
CELLULAR_DEMO=0 CELLULAR_PORT=/dev/ttyUSB0 lilygo-ui-cellular
```

`CELLULAR_PORT` selects real mode when `CELLULAR_DEMO` is not set; an explicit `CELLULAR_DEMO` value takes priority. Close other programs that use the same serial port. APN values should come from the network operator; disconnect data before changing the APN and reconnect afterward.

### Tests

Configure and build the host simulator, then run all tests:

```sh
lpm test
```

| Test | Coverage |
| --- | --- |
| `cellular-core` | Model validation, demo behavior, AT and NMEA parsing, modem state, GNSS state, serial protocol, and PTY modem exchanges |
| `cellular-view-model` | Navigation, commands, notifications, APN and ping forms, and periodic signal monitoring |
| `cellular-at-log` | Complete transaction association, response and error search, pagination, history limits, clearing, and state notifications |
| `cellular-render-portrait` | Rendering and interactions at `568 x 1232` |
| `cellular-render-landscape` | Rendering and interactions at `1232 x 568` |
| `cellular-render-compact` | Rendering and interactions at `320 x 568` |

The render tests write the main snapshots below to `build/host-simulator`:

```text
cellular-portrait.ppm
cellular-landscape.ppm
cellular-compact.ppm
```

The same runs also produce page snapshots such as `*-modem.ppm`, `*-gnss.ppm`, `*-sky.ppm`, `*-at-logs.ppm`, `*-at-logs-search.ppm`, and `*-at-logs-error.ppm`. Inspect the snapshots after UI changes; passing assertions alone does not verify visual layout. Automated tests use demo data and simulated serial devices and do not replace testing with a real nRF9151, SIM, network, or GNSS antenna.

### CM0 Device Build

The device preset targets CM0 Raspberry Pi OS on AArch64, uses a Release build, disables host tests, and installs under `/usr`. Cross-compile and create the Debian package:

```sh
lpm pack
```

The first `lpm pack` (or `cmake --preset cm0-cross`) uses the [CM0 BSP toolchain](cmake/cm0-bsp-toolchain.cmake) to download BSP `0.1.0`, verify its pinned SHA-256 checksum, and cache the sysroot under `.cache/cm0-bsp/0.1.0/sysroot`. The first download requires access to GitHub; later configurations reuse the cache. To choose another cache location, pass `-DCM0_BSP_CACHE_DIR=/absolute/path/to/cache` during configuration.

Cross compilation needs the target libraries and headers supplied by the SDK, including DRM and FreeType. CPack writes an ARM64 `.deb` to `dist/`. The package installs the executable, Launcher manifest, icon, desktop entry, AppStream metadata, and AppKit font license notices. The target system must provide the declared runtime dependencies, including `lilygo-ui-appkit-dev >= 0.1.0`.

<details>
<summary>Underlying CMake commands</summary>

LPM wraps the following steps. They can also be run directly when debugging the build configuration; LPM is still required to read project metadata.

Host build and tests:

```sh
cmake --preset host-simulator
cmake --build --preset host-simulator --parallel
ctest --preset host-simulator
```

Device build and packaging:

```sh
cmake --preset cm0-cross
cmake --build --preset cm0-cross --parallel
cpack --config build/cm0-cross/CPackConfig.cmake -B dist
```

</details>

### Troubleshooting

| Symptom | Action |
| --- | --- |
| `lpm is required to read project metadata` | Install LPM in `.venv`, put it on `PATH`, or set `LPM_EXECUTABLE`. |
| `LilyGoUI` or bundled LVGL cannot be found | Initialize the pinned AppKit submodule with `git submodule update --init --recursive`. |
| SDL2 or FreeType is missing | Install the host development packages and check `pkg-config --modversion sdl2 freetype2`. |
| Homebrew libraries are not found | Configure with `cmake --preset host-simulator -DCMAKE_PREFIX_PATH="$(brew --prefix)"`. |
| BSP download fails | Check access to GitHub releases and available disk space, then rerun configuration. |
| The real modem cannot be opened | Check the selected port, serial permissions, modem power, UART pin configuration, and whether another process owns the port. |
| SIM, network, or GNSS data is unavailable | Check the SIM, antenna, SLM firmware, network registration, and the Debug page for the complete AT response and error. |

## Documentation

| Guide | Contents |
| --- | --- |
| [Architecture overview](docs/00-overview.md) | Project constraints, module boundaries, data flow, build workflow, and acceptance requirements |
| [UI development guidelines](docs/01-user-interface.md) | Layout, typography, ownership, responsive behavior, and UI validation requirements |
| [Cellular design and protocol](docs/02-cellular.md) | Information architecture, AT commands, GNSS behavior, runtime configuration, logging, and device acceptance |

## Acknowledgments

The cellular information grouping is inspired by [Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play). Modem protocol behavior references the [T-Display-K230 cellular implementation](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher) and Nordic nRF9151 Serial LTE Modem behavior. The application uses [LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit) and [LVGL](https://lvgl.io/). The project is distributed under the MIT license; follow the modem firmware, network operator, and device platform requirements when running or distributing it.

## K230 Debian riscv64 packages

The `k230-debian` preset builds the application for T-Display-K230 Debian
riscv64. Use LPM with architecture selection support and an AppKit source SDK
that provides `cmake/k230-debian-toolchain.cmake`. The existing CM0 ARM64 and
host simulator presets remain available.

Install `gcc-riscv64-linux-gnu` and `g++-riscv64-linux-gnu` on Linux, or LLVM, LLD and dpkg on macOS (`brew install llvm lld dpkg`). From this application's repository, run the packaging command.

```sh
lpm pack --arch riscv64
```

The `k230-debian` CMake preset downloads the pinned Debian BSP from the `LILYGO-UI/canaan-gen` release and verifies its SHA-256. It keeps the archive and `sysroot/` in this project's `.cache/k230-bsp/20261116T104343Z/`. The next build reuses the cache offline, even with a new `build/` directory. Packages appear in `dist/`.

Run `lpm set-target k230` once to use `lpm pack` for subsequent builds. To use your own Debian sysroot, set `LILYGO_UI_DEBIAN_SYSROOT` before the first configure, or pass `-DLILYGO_UI_DEBIAN_SYSROOT=/path/to/sysroot` to CMake. The pinned `third_party/cm0-appkit` supplies the application SDK. `-DLilyGoUI_DIR=/path/to/appkit` selects another copy.
