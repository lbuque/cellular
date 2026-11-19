# Cellular 设计与实现

## 参考来源

信息组织参考 [Cellular-Z](https://play.google.com/store/apps/details?id=make.more.r2d2.cellular_z.play)，
聚焦蜂窝网络、基站与信号参数监测，并保留 GNSS 定位；视觉沿用 iOS 风格。

模组协议参考 [Xinyuan-LilyGO/T-Display-K230](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/main/k230_launcher)
的 `k230_launcher/k230_phone_ui/src/ui_cellular.c` 及
`ui_nrf9151_manager.c/.h`，审阅版本为
[`bb831ab358b6`](https://github.com/Xinyuan-LilyGO/T-Display-K230/tree/bb831ab358b66f5bd9a87ecd7c580fee4537492e/k230_launcher)。
本应用通过 Nordic nRF9151 Serial LTE Modem（SLM）获取真实数据，使用独立
C++17 Model、串口服务及 LVGL 9.5 页面实现，不依赖 Launcher 源码。
数据范围以单个 nRF9151 的 LTE-M / NB-IoT 与 GNSS 能力为准，界面不模拟
设备不具备的无线制式、额外 SIM 或无线接口。

CM0 和 K230 上的模组供电、GPIO 电源控制及串口引脚复用由设备系统负责，
应用使用系统准备好的串口设备。

## 信息架构与视觉

应用提供 Cellular（内部 Overview）、Modem、Location、Debug 四个导航页面。
Cellular 页参考 Cellular-Z 的 SIM、Network operator、Serving cell、Signal strength
信息分组，将运营商和注册状态、服务小区参数、信号数值与趋势放在同一视图。
Modem 页提供 SIM / 模组身份、数据连接、APN、诊断与原始活动记录，Location 页提供 GNSS。
Debug 页按独立指令展示发送时间、指令文本、完整返回内容与错误，支持查找和翻页。
横竖屏使用同一套对象和数据模型，依据父容器可用尺寸重新组织导航及内容，
保留输入与业务状态。

视觉采用 iOS 设置类工具的分组卡片、明确的信息层级、简短标签和充足触摸区域。
页面底色与容器色复用公共语义颜色；绿色用于蜂窝服务与积极状态，蓝色用于链接
和交互强调。应用图标为 128×128 RGBA 的绿色圆角方块与白色蜂窝天线。
文本使用 AppKit 的 Inter / Source Han Sans CN / Font Awesome 字体链。
Location 页根据卫星的方位角和仰角绘制天空图：中心代表天顶，外圈代表地平线，
卫星点显示 PRN 并以信号状态区分。天空图与列表使用同一份模组数据。

## 蜂窝监测数据

模组已连接、空闲且没有待处理错误时，应用每 5 秒触发一次只读监测。
趋势保存最近 60 个 RSRP 采样点，RSRQ 显示当前测量值；命令执行期间的串口
操作由后台统一调度。连接失败后可通过 Refresh 重试。

| 参数 | 含义 |
| --- | --- |
| MCC / MNC | 移动国家码与移动网络码 |
| TAC | 跟踪区码 |
| Cell ID | 服务小区标识 |
| PCI | 物理小区标识 |
| EARFCN | LTE 绝对射频信道编号 |
| LTE Band | 当前 LTE 频段 |
| RSRP（dBm） | 参考信号接收功率 |
| RSRQ（dB） | 参考信号接收质量 |

数据来自 nRF9151 的实际 AT 响应。演示模式提供明确标识的样例数据；真实模式
未提供的字段保持未知，避免将未实现的测量或其他无线接口伪装成设备能力。

## AT 指令日志

Debug 页按每次串口交换关联指令和返回结果，自动监测与手动操作产生的 AT 指令
均进入当前会话历史。失败记录保留收到的响应和错误信息，便于检查 `ERROR`、
超时或断线；没有发送指令的输入校验失败不创建虚假的 AT 记录。

在搜索框输入 `AT+CEREG?` 可定位网络注册查询，输入 `+CESQ:` 可按返回内容查找
信号查询。查找对指令、完整响应及错误执行子串匹配，忽略 ASCII 大小写与首尾空格；
匹配后仍展示整条记录，不会丢失同次交换的其他响应行。切换页面和调整窗口尺寸
保留搜索输入与结果，输入复用应用键盘。

记录按最新优先排列，每页最多 10 条。左右箭头分别查看较新、较早记录；搜索框旁的
叉号清除搜索条件，垃圾桶按钮清空当前会话日志。历史最多保留 200 条、128 KiB 文本，
达到上限时先移除最早记录；日志仅保存在进程内。Modem 页的原始活动记录仍用于查看其他活动文本。

## 代码边界

| 模块 | 职责 |
| --- | --- |
| `src/app.cpp` | 应用生命周期，拥有 ViewModel 和 View |
| `src/pages/cellular/cellular_model.*` | 会话状态、输入校验、命令调度、演示数据 |
| `src/services/cellular_protocol.*` | AT 响应、NMEA 及网络参数解析 |
| `src/services/serial_transport.*` | 串口打开、配置、独占、限时交换与关闭 |
| `src/pages/cellular/cellular_view_model.*` | 导航、用户命令与 LVGL Subject 发布 |
| `src/pages/cellular/cellular_view.*` | LVGL 组件、响应式布局与事件转发 |
| `src/pages/at_log/at_log_model.*` | AT 记录查找、最新优先排序与分页 |
| `src/pages/at_log/at_log_view_model.*` | 日志筛选状态与 LVGL Subject 发布 |
| `src/pages/at_log/at_log_view.*` | AT 日志列表、查找输入、分页与响应展示 |

Model 不依赖 LVGL。串口工作线程只持有后端资源，不访问 widget 或 Subject；
主线程轮询完成结果后更新展示状态。ViewModel 的生命周期覆盖 View 的绑定，
应用关闭时移除页面、定时器与观察者，再结束后端工作。

## 模组与协议

目标设备为运行 Nordic SLM 固件的 nRF9151。AppKit 通过
`LILYGO_UI_DEFAULT_MODEM_PATH` 提供默认串口：CM0 为 `/dev/ttyACM0`，
K230 为 `/dev/ttyS3`。固定
115200 baud、8 data bits、无校验、1 stop bit。其他模组即使提供基础 AT
命令，也不一定兼容 Nordic 的 `AT#X...` 和 `AT%X...` 扩展。

K230 的 `/dev/ttyS1` 连接 nRF52840，其 AT 响应不能用于确认 nRF9151 就绪。
nRF9151 还需要系统持续拉高 GPIO2 使能脚；参考 Launcher 会在拉高后等待
600 ms 再打开串口。设备树须将 UART3 配到 IO28/IO29，并将 IO50/IO51 切回
GPIO 以避免 RX 冲突。Cellular 直接使用系统准备的串口，不执行这些板级初始化。
具体来源与手动验证方法见 [AppKit K230 nRF9151 bring-up](../third_party/cm0-appkit/docs/hardware.md#k230-nrf9151-bring-up)。

`%XMONITOR` 的字段位置参照 Nordic SDK v2.9.0 的
[link_api.c](https://github.com/nrfconnect/sdk-nrf/blob/v2.9.0/samples/cellular/modem_shell/src/link/link_api.c#L244)，
RSRP / RSRQ 编码换算参照
[modem_info.h](https://github.com/nrfconnect/sdk-nrf/blob/v2.9.0/include/modem/modem_info.h#L81)。
自动采样与 Run network check 均只读取状态；数据连接和 APN 设置由相应的
用户操作显式触发。

| 功能 | 协议来源 |
| --- | --- |
| 模组身份 | `AT+CGSN`、`AT+CGMR` |
| SIM | `AT+CPIN?`、`AT%XICCID`、`AT+CIMI` |
| 蜂窝状态 | `AT+CEREG?`、`AT+CESQ`、`AT+COPS?`、`AT+CGATT?` |
| 服务小区与信号监测 | `AT%XMONITOR` 与网络测量响应 |
| IP / APN | `AT+CGPADDR`、`AT+CGDCONT?` |
| 数据连接 / APN 设置 | `AT+CGATT`、`AT+CGACT`、`AT+CGDCONT` |
| Ping | `AT#XPING` 与统计结果 |
| GNSS | `AT#XGNSS`、`AT#XNMEA`、GGA / RMC / GSV NMEA 与 `#XGNSSPOS` 定位数据 |

GNSS 界面区分“正在运行”和“已有定位”。无 fix 的数据不应显示为已定位；
可见卫星数量与用于定位的卫星信息按实际响应更新。网络注册、分组附着和
PDP 数据连接保留独立状态；串口断开后清除当前连接与定位有效状态。

GNSS 启动先读取 `AT%XSYSTEMMODE?`，保留当前 LTE-M、NB-IoT 和网络优先级配置；
GNSS 已启用时不重复写入 system mode。若 GNSS 未启用，仅在 `CFUN=0/4` 离线状态下
开启对应位，避免在线修改被模组拒绝。随后用 `AT+CFUN=31` 单独激活 GNSS，
启用 `AT#XNMEA=1`，并兼容参考固件的三参数启动命令和四参数回退形式。
重复启动会复用正在运行的会话；单次定位休眠结束后可重新启动连续定位。
`#XGNSS: <service>,<status>` 按第二个字段判断运行状态，`1,0` 表示已停止。

NMEA 解析同时接收裸语句与 `#XGNSSNMEA:` 包装形式，并验证语句校验和。
Modem 页可配置 APN、启停 PDP 数据连接及执行 Ping；这些操作会向真实模组发送
设置或网络命令。

网络参数应明确区分有效值、未提供和未注册状态。信号指标保留其物理单位，
未收到模组响应时不把缺失数据解释为零。后台查询在独立线程中执行，
等待可随应用关闭中断。

## 运行配置

| 环境变量 | 行为 |
| --- | --- |
| `CELLULAR_DEMO=1` | 强制本地演示，不打开串口或发出网络请求 |
| `CELLULAR_DEMO=0` | 强制真实模组 |
| `CELLULAR_PORT=/dev/ttyUSB0` | 覆盖串口；未显式设置 Demo 时启用真实模组 |

没有环境变量时，桌面模拟器默认演示，CM0 和 K230 的 Linux 设备构建默认真实模组。界面明确
展示 Demo 状态；演示数据与真实模组失败状态不混用。APN、Ping 目标和
界面输入仅保存在进程内，当前版本不持久化设置。

## 验证范围

主机测试覆盖模型规则、协议解析、异步命令、ViewModel 绑定，以及
`568×1232`、`1232×568`、`320×568` 三种视口的界面。PTY 伪终端验证
模组查询、未知参数、可选监测命令不支持、只读监测约束、断线、异步取消和缺失
串口错误。渲染产物必须人工检查文字、触摸操作与布局。交叉编译和 Debian 打包验证
设备产物与安装路径，不代表真实网络已验证。

AT 日志测试覆盖指令与响应关联、错误记录、历史边界和清空，以及 UI 中的
大小写与首尾空格查找、返回内容查找、空结果、分页、切页和旋转时的搜索保留。
三种视口均输出日志列表、查找结果及长响应错误预览，检查多行响应可读性、
长响应末尾可滚动到达，以及导航、输入和按钮布局。

设备验收需连接真实 nRF9151，分别检查：SIM 插入与拔出、无网络与漫游状态、
串口断开、基站参数读取、不同信号条件下的测量以及 GNSS 室外首次定位。
使用时应避免其他程序同时打开同一串口。
