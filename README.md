# Cellular

为 LILYGO UI 开发的蜂窝网络与 GNSS 监测工具，信息组织参考
[Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play)，
采用 iOS 风格的大标题、分组卡片和导航，支持竖屏与横屏布局。
模组协议参考 [T-Display-K230 的 Cellular 实现](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher)。

![Cellular 横屏预览](assets/previews/preview-landscape.png)

应用通过串口连接运行 **Nordic Serial LTE Modem（SLM）固件的 nRF9151**。
监测范围对应单个模组提供的 LTE-M / NB-IoT、SIM、基站信号参数和 GNSS 数据。
真实模式中，硬件未提供的参数显示为未知，不用演示值填充。

| 页面 | 功能 |
| --- | --- |
| Cellular | 运营商、SIM、网络注册、服务小区参数、RSRP / RSRQ 与信号趋势 |
| Modem | IMEI、固件、SIM 标识、APN 配置、数据连接开关、Ping 和 AT 日志 |
| Location（GNSS） | 启停定位，查看经纬度、高度、UTC、HDOP、卫星天空图和 NMEA 数据 |

Cellular 页按 Cellular-Z 的 SIM、网络运营商、服务小区和信号信息分组，
展示 MCC / MNC、TAC、Cell ID、PCI、EARFCN 与 LTE Band。模组连接且空闲时，
应用每 5 秒触发只读监测，RSRP 趋势保留最近 60 次采样。参数以模组实际响应为准。

## 桌面预览

需要 CMake 3.21+、C/C++17 编译器、`pkg-config`、SDL2 和可通过 `PATH`
调用的 LPM。SDK 由 `third_party/cm0-appkit` 提供，通过
`find_package(LilyGoUI CONFIG REQUIRED)` 集成。

```sh
git submodule update --init --recursive
cmake --preset host-simulator
cmake --build --preset host-simulator --parallel
CELLULAR_DEMO=1 lpm start --no-build --foreground
```

桌面默认使用演示数据，界面会显示 Demo。演示模式下的网络、信号和定位结果
均为本地示例，不会连接网络或串口。设置 `CELLULAR_DEMO=1` 可显式启用演示模式。

## 连接真实模组

Linux AArch64 设备默认使用 `/dev/ttyACM0`，串口参数为 **115200、8N1**。
也可显式指定 USB 串口：

```sh
CELLULAR_DEMO=0 CELLULAR_PORT=/dev/ttyUSB0 lilygo-ui-cellular
```

`CELLULAR_PORT` 指定端口时会默认启用真实模组模式；`CELLULAR_DEMO` 的显式设置
优先。模组供电、串口引脚复用、SIM、天线及串口访问权限应先在系统上配置。
串口由应用独占，使用前关闭占用同一端口的串口终端或其他模组管理程序。
连接失败、SIM 未就绪和网络未注册会显示实际状态，不会自动切换为演示成功。

APN 应使用运营商提供的值；先断开数据连接，修改 APN 后再重新连接。
界面输入与日志保存在当前会话内。

## 测试

```sh
ctest --preset host-simulator
```

测试覆盖独立 Model / AT 协议解析、ViewModel 状态发布和无头 UI 交互。
PTY 伪终端用例验证模组查询、未知参数、只读监测、可选命令不支持、断线、
异步取消和串口缺失。渲染覆盖 `568×1232` 竖屏、`1232×568` 横屏和
`320×568` 紧凑视口，产物为：

```text
build/host-simulator/cellular-portrait.ppm
build/host-simulator/cellular-landscape.ppm
build/host-simulator/cellular-compact.ppm
```

自动化测试使用演示数据和模拟串口，不替代真实 nRF9151、SIM、网络与 GNSS
天线的设备联调。

## 设备构建与打包

需要 `aarch64-linux-gnu-gcc` 和 `aarch64-linux-gnu-g++`。交叉构建首次配置时
下载锁定版本的 CM0 BSP，验证 SHA-256 后缓存到 `.cache/cm0-bsp/`。

```sh
cmake --preset cm0-cross
cmake --build --preset cm0-cross --parallel
cpack --config build/cm0-cross/CPackConfig.cmake -B dist
```

已有 BSP 缓存时，可在配置命令中添加 `-DCM0_BSP_CACHE_DIR=/path/to/cm0-bsp`。
Debian 包包含可执行文件、Launcher manifest、图标、Desktop / AppStream 元数据
及 AppKit 字体许可证。

产品配置统一保存在 `lpm.toml`：包名 `lilygo-ui-cellular`，应用 ID
`cc.lilygo.ui.Cellular`。部署默认值也可在该文件中修改，再执行 `lpm deploy`。

## 开发

- [工程约束](docs/00-overview.md)
- [UI 开发规范](docs/01-user-interface.md)
- [Cellular 设计、协议与边界](docs/02-cellular.md)

页面遵循 `View → ViewModel → Model`。LVGL 只在主线程使用；独立工作线程负责
串口交换，完成后由主线程发布可观察状态。文本统一使用 AppKit 字体，布局
依据父容器实际尺寸自适应。格式化沿用仓库的 `.clang-format`。
