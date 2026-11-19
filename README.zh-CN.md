# LILYGO Cellular

[English](README.md) | **简体中文**

LILYGO Cellular 是面向 LILYGO UI 的蜂窝网络、信号、模组和 GNSS 监测工具，基于 C++17、[LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit) 和 LVGL 9.5 构建。界面采用 iOS 风格的信息卡片与导航，支持竖屏、横屏和紧凑桌面视口。

应用通过串口连接运行 Nordic Serial LTE Modem（SLM）固件的 nRF9151，提供 CM0 ARM64 Linux 设备构建和用于开发、测试的 SDL2 桌面模拟器。信息组织参考 [Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play)，协议参考 [T-Display-K230 的 Cellular 实现](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher)。

## 预览

<p>
  <img src="assets/previews/preview1.png" alt="蜂窝网络与信号概览" width="240">
  <img src="assets/previews/preview-landscape.png" alt="响应式横屏概览" width="240">
  <img src="assets/previews/preview-location.png" alt="GNSS 位置与卫星天空图" width="240">
  <img src="assets/previews/preview-at-logs.png" alt="AT 指令日志搜索" width="240">
</p>

## 功能

- **蜂窝概览：** 查看运营商、SIM 状态、网络注册、服务小区参数、RSRP / RSRQ 和近期信号趋势。模组提供数据时显示 MCC / MNC、TAC、Cell ID、PCI、EARFCN 和 LTE Band。
- **Modem 与 SIM：** 查看 IMEI、固件、ICCID、IMSI、APN、分组数据状态、IP 地址和模组原始活动记录；可设置 APN、启停数据连接并执行 Ping 诊断。
- **GNSS 定位：** 启停 GNSS，查看经纬度、高度、UTC、HDOP、可见卫星、卫星天空图和 NMEA 数据。
- **AT 指令日志：** 查看每条指令及其完整响应和错误信息，搜索指令或响应内容，每页浏览 10 条记录，并清空当前会话日志。搜索不区分大小写，完整保留多行事务。
- **响应式界面：** 竖屏和横屏使用相同的导航与状态模型。Debug 页面提供用于搜索指令和响应的屏幕键盘。
- **演示与硬件模式：** 桌面模拟器默认使用明确标识的本地演示数据。真实模式读取模组实际响应，未提供或不支持的参数保持未知，不使用演示值填充。
- **后台模组处理：** 串口交换和周期监测在 LVGL 视图之外执行，状态更新回到 UI 线程发布。

监测范围对应单个 nRF9151 模组提供的 LTE-M / NB-IoT、SIM、服务小区、信号和 GNSS 能力。其他模组即使支持基础 AT 指令，也不保证兼容 Nordic 的 `AT#X...` 和 `AT%X...` 扩展。GNSS 需要兼容的 SLM 固件、模组串口和接收条件良好的 GNSS 天线。模组供电、引脚复用、SIM 安装、天线连接和串口权限由设备系统负责。

真实模组连接且空闲时，应用每 5 秒执行一次只读监测，并保留最近 60 个 RSRP 采样点。AT 历史仅保存在当前进程内，最多保留 200 条事务或 128 KiB 文本。演示模式不会打开串口或发送数据。真实连接失败会显示实际错误，不会静默切换为演示模式。

## 开发环境搭建

项目标识、版本、软件包元数据和构建入口由 [`lpm.toml`](lpm.toml) 与 [`CMakePresets.json`](CMakePresets.json) 提供。所有项目命令均在仓库根目录执行。

### 获取源码

```sh
git clone --recurse-submodules https://github.com/LILYGO-UI/cellular.git
cd cellular
```

已有仓库可使用以下命令初始化锁定版本的 AppKit 依赖：

```sh
git submodule update --init --recursive
```

项目直接使用 `third_party/cm0-appkit` 中的 AppKit，桌面模拟器无需单独安装预编译 AppKit。构建预设默认使用其中附带的 LVGL 9.5.0 源码，并禁用网络下载。

### 主机依赖

需要 CMake 3.21 或更高版本、CTest 和 CPack、支持 C++17 的 C/C++ 编译器、`pkg-config`、`patch`、SDL2、FreeType、Git 和 LPM。SDL2 提供桌面模拟器显示，FreeType 负责字体渲染，AppKit 提供附带的 LVGL 源码和公共 UI 字体。

#### Debian 12 / Ubuntu 24.04 或更高版本

```sh
sudo apt update
sudo apt install build-essential cmake git pkg-config patch libsdl2-dev \
  libfreetype6-dev python3 python3-venv python3-pip
```

较旧发行版需要先将 CMake 和 Python 升级到上述最低版本。

#### macOS

按需安装 Xcode Command Line Tools，然后通过 [Homebrew](https://brew.sh/) 安装依赖：

```sh
xcode-select --install
brew install git cmake pkg-config patch sdl2 freetype python
```

完成 Homebrew 的 Shell 配置，确保 `brew` 及其安装的工具位于 `PATH` 中。

#### LPM

CMake 在配置阶段调用 `lpm metadata --format cmake`。建议在项目虚拟环境中安装 LPM：

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install "git+https://github.com/LILYGO-UI/lpm.git"
lpm --version
```

每次打开新终端后，先执行 `. .venv/bin/activate` 再使用 `lpm`。CMake 会同时搜索 `.venv/bin` 和 `PATH`。如需指定其他位置的 LPM，可在配置时传入 `-DLPM_EXECUTABLE=/absolute/path/to/lpm`。

构建前检查主机环境：

```sh
cmake --version
python --version
pkg-config --modversion sdl2 freetype2
lpm metadata --format cmake
```

### 设备交叉编译器

仅构建桌面模拟器时可跳过此步骤。CM0 设备构建需要在开发机上单独安装 AArch64 Linux 交叉编译器。

**Debian / Ubuntu：**

```sh
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
```

**Apple Silicon macOS：**

```sh
brew install aarch64-unknown-linux-gnu
```

BSP 工具链要求 `PATH` 中存在以下名称的可执行文件：

```sh
aarch64-linux-gnu-gcc --version
aarch64-linux-gnu-g++ --version
```

SDK 对主机和编译器的要求详见 [CM0BspBuilder](https://github.com/LILYGO-UI/CM0BspBuilder)。BSP 提供目标平台的头文件和库，但不会安装开发机所需的交叉编译器。

## 构建与测试

完成环境搭建后，在仓库根目录使用 LPM。它会从 `lpm.toml` 读取构建预设和软件包输出目录。

### 桌面模拟器

```sh
lpm start --foreground
```

此命令会配置、构建并启动 SDL2 模拟器。如需复用已有构建产物：

```sh
CELLULAR_DEMO=1 lpm start --no-build --foreground
```

桌面模拟器默认进入本地演示模式。演示模式显示模拟的模组、蜂窝网络、信号和 GNSS 数据，不会打开串口。运行应用需要图形桌面会话。

在 Linux 设备上使用真实模组时，AppKit 按平台提供 nRF9151 的默认串口（CM0 为
`/dev/ttyACM0`，K230 为 `/dev/ttyS3`），串口参数为 115200、8 数据位、无校验、1
个停止位。也可以覆盖串口并显式启用真实模式：

```sh
CELLULAR_DEMO=0 CELLULAR_PORT=/dev/ttyUSB0 lilygo-ui-cellular
```

未设置 `CELLULAR_DEMO` 时，指定 `CELLULAR_PORT` 会启用真实模式；显式设置的 `CELLULAR_DEMO` 优先级更高。使用前关闭其他占用同一串口的程序。APN 应使用运营商提供的值；修改 APN 前先断开数据连接，修改后再重新连接。

### 测试

配置、构建主机模拟器并运行全部测试：

```sh
lpm test
```

| 测试 | 覆盖内容 |
| --- | --- |
| `cellular-core` | Model 校验、演示行为、AT 与 NMEA 解析、模组状态、GNSS 状态、串口协议和 PTY 模拟模组交换 |
| `cellular-view-model` | 导航、命令、通知、APN 与 Ping 表单及周期性信号监测 |
| `cellular-at-log` | 完整事务关联、响应与错误搜索、翻页、历史上限、清空和状态通知 |
| `cellular-render-portrait` | `568 x 1232` 竖屏渲染和交互 |
| `cellular-render-landscape` | `1232 x 568` 横屏渲染和交互 |
| `cellular-render-compact` | `320 x 568` 紧凑视口渲染和交互 |

渲染测试将以下主要快照写入 `build/host-simulator`：

```text
cellular-portrait.ppm
cellular-landscape.ppm
cellular-compact.ppm
```

同一批测试还会生成 `*-modem.ppm`、`*-gnss.ppm`、`*-sky.ppm`、`*-at-logs.ppm`、`*-at-logs-search.ppm` 和 `*-at-logs-error.ppm` 等页面快照。修改 UI 后应检查这些快照；断言通过并不能验证视觉布局。自动化测试使用演示数据和模拟串口，不替代真实 nRF9151、SIM、网络与 GNSS 天线的设备联调。

### CM0 设备构建

设备预设面向 AArch64 架构的 CM0 Raspberry Pi OS，使用 Release 构建，禁用主机测试，并将安装前缀设为 `/usr`。交叉编译并生成 Debian 软件包：

```sh
lpm pack
```

首次执行 `lpm pack`（或 `cmake --preset cm0-cross`）时，[CM0 BSP 工具链](cmake/cm0-bsp-toolchain.cmake)会下载 BSP `0.1.0`，校验锁定的 SHA-256，并将 sysroot 缓存到 `.cache/cm0-bsp/0.1.0/sysroot`。首次下载需要访问 GitHub，后续配置会复用缓存。如需修改缓存位置，可在配置时传入 `-DCM0_BSP_CACHE_DIR=/absolute/path/to/cache`。

交叉编译需要 SDK 提供的目标平台库和头文件，包括 DRM 与 FreeType。CPack 将 ARM64 `.deb` 输出到 `dist/`。软件包安装可执行文件、Launcher manifest、图标、Desktop 条目、AppStream 元数据和 AppKit 字体许可声明。目标系统需要提供声明的运行时依赖，包括 `lilygo-ui-appkit-dev >= 0.1.0`。

<details>
<summary>底层 CMake 命令</summary>

LPM 封装了以下步骤。调试构建配置时也可以直接执行这些命令，但读取项目元数据仍需要 LPM。

主机构建与测试：

```sh
cmake --preset host-simulator
cmake --build --preset host-simulator --parallel
ctest --preset host-simulator
```

设备构建与打包：

```sh
cmake --preset cm0-cross
cmake --build --preset cm0-cross --parallel
cpack --config build/cm0-cross/CPackConfig.cmake -B dist
```

</details>

### 常见问题

| 现象 | 处理方法 |
| --- | --- |
| `lpm is required to read project metadata` | 在 `.venv` 中安装 LPM，将其加入 `PATH`，或设置 `LPM_EXECUTABLE`。 |
| 找不到 `LilyGoUI` 或附带的 LVGL | 执行 `git submodule update --init --recursive`，初始化锁定版本的 AppKit 子模块。 |
| 缺少 SDL2 或 FreeType | 安装主机开发依赖，并检查 `pkg-config --modversion sdl2 freetype2`。 |
| 找不到 Homebrew 库 | 使用 `cmake --preset host-simulator -DCMAKE_PREFIX_PATH="$(brew --prefix)"` 配置。 |
| BSP 下载失败 | 检查 GitHub Releases 访问情况和可用磁盘空间，然后重新配置。 |
| 无法打开真实模组 | 检查串口路径、串口权限、模组供电、UART 引脚配置，以及是否有其他程序占用串口。 |
| SIM、网络或 GNSS 数据不可用 | 检查 SIM、天线、SLM 固件和网络注册状态，并在 Debug 页面查看完整 AT 响应和错误。 |

## 文档

| 指南 | 内容 |
| --- | --- |
| [工程总览](docs/00-overview.md) | 工程约束、模块边界、数据流、构建流程和验收要求 |
| [UI 开发规范](docs/01-user-interface.md) | 布局、字体、所有权、响应式行为和 UI 验收要求 |
| [Cellular 设计与协议](docs/02-cellular.md) | 信息架构、AT 指令、GNSS 行为、运行配置、日志和设备验收 |

## 致谢

蜂窝信息分组参考 [Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play)。模组协议行为参考 [T-Display-K230 的 Cellular 实现](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher)和 Nordic nRF9151 Serial LTE Modem 行为。界面使用 [LILYGO UI AppKit](https://github.com/LILYGO-UI/cm0-appkit) 和 [LVGL](https://lvgl.io/)。项目使用 MIT 许可证；运行或分发应用时，请遵守模组固件、运营商网络和设备平台的相关要求。

## K230 Debian riscv64 打包

`k230-debian` preset 用于 T-Display-K230 的 Debian riscv64 应用构建。
需要支持架构选择的 LPM，以及包含 `cmake/k230-debian-toolchain.cmake` 的
AppKit 源码 SDK。原有 CM0 ARM64 和桌面模拟器 preset 仍可使用。

Linux 主机安装 `gcc-riscv64-linux-gnu` 和 `g++-riscv64-linux-gnu`，macOS 主机用 `brew install llvm lld dpkg` 安装交叉编译和打包工具。在应用仓库根目录运行打包命令。

```sh
lpm pack --arch riscv64
```

`k230-debian` CMake 预设首次配置时从 `LILYGO-UI/canaan-gen` Release 下载固定版本的 Debian BSP，校验 SHA-256，并将压缩包和 `sysroot/` 保存在当前项目的 `.cache/k230-bsp/20261116T104343Z/`。之后可以离线打包，重新生成 `build/` 也会复用缓存。生成的 `.deb` 在 `dist/` 目录。

执行一次 `lpm set-target k230` 后，后续直接运行 `lpm pack`。如需自定义 Debian sysroot，在首次配置前设置 `LILYGO_UI_DEBIAN_SYSROOT`，或向 CMake 传入 `-DLILYGO_UI_DEBIAN_SYSROOT=/path/to/sysroot`。AppKit 默认使用 `third_party/cm0-appkit`，可用 `-DLilyGoUI_DIR=/path/to/appkit` 指定其他版本。

执行 `lpm set-target k230` 可将 K230 保存为默认打包目标，此后直接运行
`lpm pack` 即会选择 riscv64。
