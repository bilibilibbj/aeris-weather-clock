# AERIS 天气时钟

基于 **ESP32-S3** 的桌面天气时钟：2.8 英寸触摸屏、六页天气、室内温湿度、自定义壁纸与动态壁纸，配一套可选的 Windows 桌面端程序 **AERIS Monitor**（Rust + egui），用于蓝牙硬件监控、壁纸传输和屏幕截图。

天气数据来自 [Open-Meteo](https://open-meteo.com/)，无需 API Key；电脑端通过 BLE 与时钟直连，不经过网络或云端。

- **下载**（固件 + 电脑端程序）：[Releases](../../releases)
- **更新记录**：[CHANGELOG.md](CHANGELOG.md)
- **电脑端源码说明**：[pc-rust/README.md](pc-rust/README.md)

![主界面](docs/screenshot_main.png)

| 逐小时 | 应用中心 | 硬件监控 |
|---|---|---|
| ![逐小时](docs/screenshot_hourly.png) | ![应用中心](docs/screenshot_apps.png) | ![硬件监控](docs/screenshot_hwmon.png) |

![电脑端监控页](docs/screenshot_desktop.png)

> 以上均为实机截图（320×240 屏幕原始画面 + 电脑端窗口）。

---

## 目录

1. [特性](#1-特性)
2. [物料清单](#2-物料清单)
3. [接线](#3-接线)
4. [快速开始](#4-快速开始)
5. [使用说明](#5-使用说明)
6. [电脑端 AERIS Monitor](#6-电脑端-aeris-monitor)
7. [壁纸与动态壁纸](#7-壁纸与动态壁纸)
8. [屏幕截图](#8-屏幕截图)
9. [目录结构](#9-目录结构)
10. [实现说明](#10-实现说明)
11. [常见问题](#11-常见问题)
12. [许可与致谢](#12-许可与致谢)

---

## 1. 特性

**时钟与天气**

- NTP 自动校时（每 6 小时重新同步），秒进度条、日期、星期
- 实况：温度、体感、湿度、风速 / 风向 / 阵风、气压、云量、能见度、紫外线、露点
- 天气预警：按中央气象台公开阈值在本地推导（高温、寒潮、大风、暴雨、暴雪、雷电、大雾、道路结冰、霜冻），主界面用蓝 / 黄 / 橙 / 红条显示
- 逐小时：未来 24 小时温度、天气图标、降水概率、风速，可上下拖动
- 15 日预报：日期、星期、天气图标、最低 / 最高温、降水概率
- 环境数据：紫外线（当前 / 今日峰值）、湿度、体感、气压、风向、风速、阵风、云量、能见度、日出、日落
- 生活指数：穿衣、防晒、舒适度、运动、洗车、晾晒、感冒、雨伞，由当前实况与预报实时计算
- IP 自动定位：开机用出口 IP 定位城市（ip-api，中文城市名），结果存 NVS，时区自动跟随；失败时回退 `config.h` 中的固定坐标

**桌面外壳**

- **控制中心**：屏幕顶部下滑打开 —— WiFi / 蓝牙开关、亮度、音量（占位）、音乐控制（占位）、天气 / 应用 / 设置快捷入口，并显示当前时间
- **应用中心**：左缘右滑打开 —— 天气、设置、硬件监控、关于
- **设置**：扫描附近 WiFi → 点网络名 → 屏幕键盘输入密码 → 存 NVS 并自动重连；蓝牙开关、亮度、音量、重新定位、壁纸入口、触摸校准、版本与内存
- **常驻时间**：在非主界面（应用中心 / 设置 / 关于 / 壁纸 / 硬件监控 / 天气子页）顶部显示当前时间，主界面自动隐藏，控制中心打开时隐藏

**硬件监控（需电脑端）**

- 时钟通过 BLE 接收电脑推送的实时数据，按硬件分组显示：
  - **CPU**：占用率、实时频率、温度、功耗
  - **GPU**：占用率、温度、显存、功耗
  - **内存**：占用率与已用 / 总量
  - **磁盘**：读 / 写速率（KB/s、MB/s、GB/s 自适应）
  - **网络**：下行 / 上行速率（自适应单位）
  - **运行**：系统运行时间与进程数
- 电脑端可逐项选择要推送的内容（11 个开关），关闭的项不占蓝牙带宽，时钟上对应行**整行隐藏**
- 电脑端监控页采用信息密集的 AIDA64 风格单列布局：系统信息、处理器（含每核心占用）、显卡、温度 / 功耗、内存、磁盘读写、网络（总计 + 各网卡）、分区

**壁纸与截图**

- 5 个静态渐变预设（深空 / 晚霞 / 森林 / 极简 / 极光）+ 4 个程序化动态预设（极光 / 星空 / 流云 / 呼吸），不占 Flash
- 电脑经 BLE 传静态图片（裁剪为 320×240 RGB565），或传 MP4 转成的动态壁纸（AWF 8 位索引帧）
- 蓝牙截图：把时钟整屏（含壁纸）以原始 RGB565 传回电脑，电脑端渲染预览、保存 PNG 或复制到剪贴板，带实时进度条

**交互与可靠性**

- 触摸：左右滑动切页、点底部页码跳页、列表上下拖动、顶部下滑控制中心、左缘右滑应用中心
- 备用按键（GPIO6）：短按切页，长按 1.2 秒刷新天气 / 跳过校准
- 首次上电进入 4 点触摸校准，校准数据存 NVS；可随时重新校准
- WiFi 断线自动重连；天气失败 60 秒后重试；绿 / 黄 / 红状态点提示
- 中文界面：内置 GB2312 一级常用字（3755 字）LVGL 字体

**不包含**：闹钟、蜂鸣器、电池、RTC。相关扩展方向见[设计说明](docs/AERIS_天气时钟_设计说明.md)。

---

## 2. 物料清单

完整采购清单（含单价、关键词、接线表、装配说明）：**[docs/BOM_采购清单.xlsx](docs/BOM_采购清单.xlsx)**

| 类别 | 物料 | 参考价 |
|---|---|---:|
| 核心 | ESP32-S3 DevKitC-1 N16R8（16MB Flash + 8MB OPI PSRAM） | 约 ¥45 |
| 显示 | 2.8" ILI9341 SPI 320×240，带 XPT2046 电阻触摸 | ¥35 |
| 传感 | SHT31-D I2C 温湿度模块 | ¥15 |
| 交互 | 6×6×5 轻触按键 + 帽（备用） | ¥1.6 |
| 电源 / 辅料 | 5V/1A 电源、USB-C 线、470µF / 100nF 电容、排母、洞洞板、螺丝等 | 约 ¥44 |
| **合计** | 含可选外壳，不含税费运费 | **约 ¥126.5** |

价格为 2026 年中国电商参考价；下单前以店铺实时价为准。外壳见 [`hardware/enclosure.scad`](hardware/enclosure.scad)（参数化 OpenSCAD 模型，按实际屏幕尺寸微调）。

---

## 3. 接线

一页看完所有模块（屏幕 + 触摸 + SHT31 + 按键 + 电源）：

![全部接线图](docs/wiring_all_全部接线.png)

分模块详图：[屏幕 / SHT31 主接线](docs/wiring_接线图.png) · [XPT2046 触摸接线](docs/wiring_touch_触摸图.png) · [四脚按键接线](docs/button_4pin_接线.png)

### 3.1 引脚表

| ESP32-S3 | 接到 | 说明 |
|---|---|---|
| GPIO12 | 屏幕 SCK | SPI 时钟 |
| GPIO11 | 屏幕 MOSI / SDI | SPI 数据 |
| GPIO10 | 屏幕 CS | 片选 |
| GPIO9 | 屏幕 DC | 数据 / 命令 |
| GPIO8 | 屏幕 RST | 复位 |
| 3V3 | 屏幕 LED / BL **和** VCC | 背光 + 逻辑供电，都接 3.3V（见 3.2） |
| 5Vin | 不使用 | 某些克隆板上无输出，不要给屏幕供电（见 3.2） |
| GND | 屏幕 GND | 共地 |
| GPIO13 | 屏幕 MISO | 本程序不读屏幕，可不接 |
| GPIO4 | SHT31 SDA | I2C 数据 |
| GPIO5 | SHT31 SCL | I2C 时钟 |
| 3V3 / GND | SHT31 VCC / GND | 3.3V 供电、共地 |
| GPIO6 | 按键一端 | 内部上拉，按下为低（备用） |
| GND | 按键另一端 | 短按切页，长按刷新 |
| GPIO16 | 触摸 T_CLK | 独立位操作 SPI 时钟 |
| GPIO7 | 触摸 T_CS | 片选，低有效 |
| GPIO17 | 触摸 T_DIN | 触摸数据输入 |
| GPIO18 | 触摸 T_DO | 触摸数据输出 |
| GPIO15 | 触摸 T_IRQ | 触摸中断，低有效；不接则把 `TOUCH_USE_IRQ` 改为 0 |

> **常见 2.8" ILI9341 红色 V1.2 模块**：触摸排针只有 5 根信号（T_IRQ / T_DO / T_DIN / T_CS / T_CLK），**没有独立触摸 VCC / GND**，触摸芯片由屏幕模块的 VCC / GND 供电，信号为 3.3V 逻辑。
>
> 该模块为**单排 14 针**，丝印顺序（VCC → T_IRQ）：
> `VCC  GND  CS  RESET  DC  SDI(MOSI)  SCK  LED  SDO(MISO)  T_CLK  T_CS  T_DIN  T_DO  T_IRQ`
> 请按丝印名称接线，不要按排针位置硬对。不同批次模块引脚顺序可能不同，以背面丝印为准。

### 3.2 电源注意事项

- **屏幕 VCC 接 3V3**。部分 ESP32-S3 克隆板的 `5Vin` 引脚对 GND 为 0V（无输出），此时屏幕接 5Vin 的现象是「只有背光亮、全屏黑」：背光 LED 直连 3V3 所以亮着，而 ILI9341 / XPT2046 因 VCC 没电完全不工作。
- 板载 3V3 排针通常只有两个：一个接屏幕 LED + VCC（两根并接，模块本身是 3.3V 单电源器件），另一个接 SHT31。需要一分二时用面包板、Y 型一分二杜邦线或焊一段分线。
- 3V3 上总电流约 100mA 量级（背光 + 屏幕控制器），板载 AMS1117 足够；SHT31 不到 1mA。
- 不要把外部 5V 灌进 5Vin；不要在插 USB 的同时从 5Vin 外部供电。所有模块必须共地。
- 背光闪 / 屏幕闪烁 / 开背光瞬间重启时，在 **3V3–GND** 之间并一只 **470µF/10V** 电解电容（尽量靠近屏幕 VCC/GND，正极接 3V3、负极接 GND）；SHT31 的 VCC/GND 并 **100nF**（无极性）。只能保留一只时，保留 470µF。
- 触摸排针没有 VCC/GND 的版本不要额外供电；触摸信号使用独立 GPIO 位操作，不共用屏幕 SPI。
- 建议 5V/1A 以上 USB-C 电源，线较长或背光较亮时用 5V/2A；接线、改线前先拔掉 USB。

### 3.3 四脚按键

6×6 轻触开关有 4 根脚，但内部只有 A / B 两个节点：同组两脚常通，按下时 A、B 才导通。

- A 组任取一脚接 **GPIO6**，B 组任取一脚接 **GND**
- 不要把同一组两脚分别接 GPIO6 和 GND（按键失效或常短路）
- 万用表确认：不按，同组两脚导通；按下，两组之间导通

---

## 4. 快速开始

### 4.1 准备配置

把 [`config.example.h`](config.example.h) 复制为 `config.h`（`config.h` 含 WiFi 密码，已列入 `.gitignore`，不会提交到仓库），修改以下几项：

```cpp
#define WIFI_SSID       "YOUR_WIFI_SSID"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

#define WEATHER_LAT      30.2741      // 纬度
#define WEATHER_LON      120.1551     // 经度
#define WEATHER_CITY     "杭州"        // 显示在左上角

#define WEATHER_TZ       "Asia%2FShanghai"
#define LOCAL_TZ         "CST-8"
```

- ESP32-S3 只支持 **2.4GHz WiFi**，不支持 5GHz。
- 城市坐标可在 [Open-Meteo Geocoding](https://open-meteo.com/en/docs/geocoding-api) 查询；默认示例为杭州 `30.2741, 120.1551`。
- `WEATHER_AUTO_LOCATE 1`（默认）会在开机后用出口 IP 定位城市，上面的坐标仅作定位失败时的后备；之后改 WiFi 也可以在「应用中心 → 设置」里完成，无需重新编译。
- `WEATHER_TZ` 是 API 参数，`/` 必须写成 `%2F`。`LOCAL_TZ` 是 POSIX 时区串：中国 `CST-8`；东京 `JST-9` + API `Asia%2FTokyo`；纽约 `EST5EDT,M3.2.0,M11.1.0` + `America%2FNew_York`；伦敦 `GMT0BST,M3.5.0/1,M10.5.0` + `Europe%2FLondon`。
- 天气刷新间隔、重试间隔、传感器周期、屏幕方向 / 反相、触摸开关也在 `config.h` 中。
  - `TOUCH_ENABLE 1`：启用 XPT2046；没有触摸模块时改为 0
  - `TOUCH_USE_IRQ 1`：使用 T_IRQ；没接 T_IRQ 时把 GPIO15 空着并改为 0（驱动改为轮询）
- 版本号宏 `FW_VERSION` 显示在「关于」页与启动日志。

### 4.2 编译与烧录

#### Arduino IDE（推荐，已验证）

验证环境：**Arduino-ESP32 core 3.3.11**，Arduino IDE 2.x。

1. 开发板管理器安装 **esp32 by Espressif Systems 3.3.11**（3.x 兼容版本亦可）。
2. 库管理器安装：
   - **GFX Library for Arduino** 1.6.7 或更新
   - **lvgl** 8.4.0（必须 8.x，不能用 9.x）
   - **ArduinoJson** 7.4.3 或更新
3. 打开根目录的 [`weather-clock.ino`](weather-clock.ino)。
4. 开发板设置：

| 选项 | 值 |
|---|---|
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | Custom |
| CPU Frequency | 240MHz |
| Flash Mode | QIO 80MHz |
| USB CDC On Boot | 原生 USB 口选 Enabled；UART 口选 Disabled |
| Upload Speed | 921600（不稳定就 460800） |

5. 选择串口上传。识别不到时：按住 **BOOT**，点一下 **RST**，松开 BOOT 再上传；或换另一个 USB-C 口（板上有原生 USB 与 UART 两个口）。
6. 上传后打开串口监视器 **115200**，应能看到 `AERIS weather clock` 与 WiFi 连接日志。

> `build_opt.h`、`partitions.csv`、`lv_conf.h` 都是构建所需文件，不要移动。`build_opt.h` 为 LVGL 传入 `LV_CONF_INCLUDE_SIMPLE`；`partitions.csv` 是 16MB 双 OTA 分区表。

#### PlatformIO

```bash
pio run
pio run -t upload
pio device monitor
```

`platformio.ini` 已配置 `esp32-s3-devkitc-1`、16MB flash、OPI PSRAM、`partitions_16MB.csv`（4MB APP × 2）以及上述库版本。国内下载工具链较慢时，可改用 Arduino IDE 或为 PlatformIO 配置代理 / 镜像。

### 4.3 烧录后首次启动

1. 首次上电进入 **4 点触摸校准**：依次点击屏幕上的 4 个十字中心，每次点击后十字变绿。
   - 校准数据存 NVS，断电或重新烧录（不擦除 NVS）都会保留。
   - 触摸没接好时：**长按外接按键（GPIO6）1.2 秒**跳过校准，先用按键操作。
   - 校准失败：短按按键重试，长按跳过。
   - 重新校准：上电时按住外接按键再插 USB / 按 RST；或正常运行时**长按左上角状态点**。
2. 屏幕先显示占位界面，左上角状态点为红 / 黄。
3. 连上 WiFi 后 NTP 同步，时间变为当前时间，状态点变绿。
4. 首次天气请求成功后显示温度 / 天气；点状态点或长按按键可手动刷新。

> 代码注释与界面里的 “BOOT” 指外接在 GPIO6 的按键，**不是开发板上的 BOOT 键**（板载 BOOT 只用于进入下载模式）。

---

## 5. 使用说明

| 操作 | 效果 |
|---|---|
| 触摸左右滑动 | 天气页切到下一页 / 上一页 |
| 顶部 60px 内向下滑 | 打开控制中心（再上滑关闭） |
| 左缘 40px 内向右滑 | 打开应用中心 |
| 应用内向右滑 | 返回应用中心 |
| 触摸上下拖动列表 | 逐小时 / 15 日 / 设置页滚动 |
| 点底部页码 | 直接跳到对应天气页 |
| 点左上角状态点 | 立即刷新天气 |
| 长按左上角状态点 | 重新进入触摸校准 |
| 短按外接按键（备用） | 主界面 → 逐小时 → 15 日 → 环境 → 生活指数 → 设备状态 → 主界面 |
| 长按外接按键 1.2 秒（备用） | 立即刷新天气（页面不切换） |
| 顶部下滑（主界面） | 控制中心：WiFi / 蓝牙开关、亮度、音量、快捷入口 |

**六个天气页**：主界面（时钟 + 实况 + 预警条）→ 逐小时 → 15 日 → 环境数据 → 生活指数 → 设备状态。

**状态点**：绿色 = WiFi、时间、天气均正常；黄色 = WiFi 已连接但正在同步 / 刷新，或天气暂时失败；红色 = 未配置 WiFi 或 WiFi 未连接。

**UART0 调试命令**（`UART_DEBUG_LOG=1`，波特率 115200）：

| 命令 | 作用 | 命令 | 作用 |
|---|---|---|---|
| `w` | 天气页 | `a` | 应用中心 |
| `s` | 设置 | `h` | 硬件监控 |
| `b` | 关于 | `c` | 控制中心开 / 关 |
| `g` | 壁纸页 | `r` | 重新进入触摸校准 |
| `n` | 扫描 WiFi | `p` | 打印当前监控快照 |

另有调试命令：`H` 打开硬件监控页、`P` 天气下一页、`T` 注入一份监控测试样本、`S` 经 USB 串口回传 RLE 截图、`V` 回 `AERIS1` 探测串口（供工具使用）。

---

## 6. 电脑端 AERIS Monitor

源码在 [`pc-rust/`](pc-rust/)，**Rust + egui** 编写的单文件 Windows 程序（约 5.6 MB，Fluent 2 风格，深 / 浅色主题）。

![电脑端监控页](docs/screenshot_desktop.png)

### 6.1 下载与运行

- 从 [Releases](../../releases) 下载 `AERIS-Monitor.exe`，双击即可（Windows 10/11，需要蓝牙）。
- 时钟端：应用中心 → 设置 → 蓝牙 → 打开。
- 电脑端右上角出现「已连接」后，时钟「硬件监控」页即开始显示数据。
- 关闭窗口默认最小化到系统托盘（托盘菜单：显示主界面 / 暂停推送 / 退出）。

```powershell
AERIS-Monitor.exe                  # 图形界面
AERIS-Monitor.exe --page shot      # 直接打开某一页：monitor / wall / shot / settings
AERIS-Monitor.exe --startup        # 开机自启方式（静默启动到托盘）
AERIS-Monitor.exe --capture-once   # 启动后自动抓一张时钟截图
AERIS-Monitor.exe --anim D:\videos\loop.mp4   # 命令行传 MP4 动态壁纸
AERIS-Monitor.exe --notify-test 10 # 调试：只测试 BLE 通知通道
```

### 6.2 功能

**监控页（AIDA64 风格）**

| 分区 | 内容 |
|---|---|
| 系统 | 主机名、系统版本、运行时间、进程数、已推送帧数 |
| 处理器 | 型号、核心 / 线程数、**实时频率** + 基频、总占用、每核心占用条 |
| 显卡 | 型号、占用率、显存、温度 |
| 温度 / 功耗 | CPU 温度、GPU 温度、CPU 功耗、GPU 功耗 |
| 内存 | 总量 / 已用 / 可用 / 占用率 |
| 磁盘读写 | 读、写速率（B/s、KB/s、MB/s、GB/s 自适应） |
| 网络 | 下行 / 上行总计 + 各网卡速率（自适应单位） |
| 分区 | 各盘已用 / 总量 |

数据来源：`sysinfo` 采 CPU / 内存 / 网络 / 进程；PDH 计数器读磁盘读写速率与实时 CPU 频率；PDH 的 RAPL 计数器（`\Energy Meter(RAPL_Package0_PKG)\Power`）读 CPU 封装功耗（无需管理员权限）；`nvidia-smi` 采 GPU 占用、显存、温度、功耗；CPU 温度来自 PDH 热区计数器（部分机器不可用，显示 `--`）。

**推送到时钟（11 项开关）**

CPU 占用 · CPU 频率 · CPU 温度 · CPU 功耗 · GPU 占用 · 显存 · GPU 温度/功耗 · 内存 · 磁盘读写 · 网络速率 · 运行时间/进程

关闭的项不写进 BLE JSON，时钟对应行整行隐藏（没有数据时显示完整骨架与 `--`）。JSON 为手写紧凑格式（1 位小数），全开约 230 字节，设备 MTU 500、单包有效载荷 ≤244 字节。

**壁纸与截图**：见第 7、8 节。

**托盘与自启**：`--startup` 会写入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`；托盘菜单可暂停推送。

### 6.3 从源码构建

需要 Rust（stable）与 Windows GNU 工具链（`x86_64-pc-windows-gnu`，依赖 mingw-w64 的 `dlltool`）：

```powershell
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
$bin = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*" -Recurse -Filter dlltool.exe | Select-Object -First 1).DirectoryName
$env:PATH = "$bin;$env:PATH"
cd pc-rust
cargo build --release     # 产物 target\release\aeris-monitor.exe
```

依赖、模块划分与协议细节见 [`pc-rust/README.md`](pc-rust/README.md)。

### 6.4 旧版 Python 工具

`pc/` 保留了更早的 Python / tkinter 版本（`pc/hwmon_ble.py`、`pc/aeris_gui.py`，依赖 psutil + bleak），命令行仍可用于传壁纸 / 动画 / 截图；新功能以 Rust 版为准。

---

## 7. 壁纸与动态壁纸

壁纸显示在主界面、应用中心与硬件监控页背景上（自带 50% 暗色蒙版保证文字可读）。

**内置预设**：设置 → 壁纸 → 点「深空 / 晚霞 / 森林 / 极简 / 极光」，立即生效。

**电脑传静态图片**（Windows + 蓝牙）：

```powershell
AERIS-Monitor.exe --wallpaper D:\pics\sunset.jpg
```

PC 端把图片按比例裁剪并缩放到 320×240，转成 RGB565 原始数据（153,600 字节）分片发送，约 25 秒；提交前回读字节数校验。设备把图写进 SPIFFS 分区的裸数据区（不挂文件系统，开机无需格式化）。壁纸页的「电脑传输」行显示接收进度；切换预设不会丢失电脑传来的图。

**内置动态壁纸**（壁纸页带「动」标记）：极光 / 星空 / 流云 / 呼吸。由代码实时生成，不占 Flash，每帧只做查表和填充。

**自定义 MP4 动态壁纸**：

```powershell
AERIS-Monitor.exe --anim D:\videos\loop.mp4
```

也可在电脑端「壁纸」页选择 MP4、调帧数（2~30）后点「发送动画」。

- 设备端格式 **AWF：8 位索引 + 256 色全局调色板**，每帧 76.8KB（RGB565 的一半）。ESP32-S3 没有 JPEG 硬解，AWF 播放只需一次查表展开（约 1ms）
- PC 端用 ffmpeg 解码为 rawvideo，裁剪缩放为 320×240，均匀采样不超过 30 帧，RGB555 直方图量化出全局调色板
- 上传约 6KB/s：6 帧约 1 分钟，8 帧约 1.5 分钟；帧序列存在独立分区，可随时切回静态壁纸
- 短序列会乒乓播放（正放再倒放）

---

## 8. 屏幕截图

电脑端可以直接抓取时钟当前整屏画面（含壁纸与浮层）：

![截图页](docs/screenshot_capture.png)

- **图形界面**：电脑端「截图」页 → 点「抓取画面」；期间显示进度条与已收字节数。完成后可「保存 PNG」（存到程序目录 `screenshots/aeris_年月日_时分秒.png`）或「复制到剪贴板」
- **协议**：设备将整屏抓成 **原始 RGB565**（320×240×2 = 153,600 字节），电脑端按偏移读取分片（每次 ≤244 字节）并负责渲染
  - 写 `0x20 [raw=1]` 到 WALL 特征触发抓屏
  - 读 SHOT 特征得到 16 字节头 `SHT1` + w + h + fmt + size
  - 循环：写 `0x21` + u32 偏移（无响应写），读 SHOT 特征取该偏移处的数据
  - 整屏约 **45 秒**（瓶颈是 BLE 往返延迟）。设备不做 RLE 编码，没有编码 CPU 开销，画面无损
- 旧版 Python 工具同样支持：`python pc/hwmon_ble.py --shot`

---

## 9. 目录结构

```
aeris-weather-clock/
├─ weather-clock.ino        Arduino IDE 入口（实际代码在 src/main.cpp）
├─ platformio.ini           PlatformIO 配置
├─ config.example.h         配置模板（复制为 config.h 使用）
├─ config.h                 本机配置（不入库）
├─ board_pins.h             引脚定义
├─ lv_conf.h                LVGL 配置
├─ build_opt.h              Arduino IDE 构建选项
├─ partitions.csv           Arduino IDE 分区表
├─ partitions_16MB.csv      PlatformIO 分区表
├─ src/
│  ├─ main.cpp              初始化、主循环、按键、触摸 / 校准调度
│  ├─ ui.cpp / .h           六页天气 UI、矢量天气图标、校准页
│  ├─ shell.cpp / .h        应用中心 / 控制中心 / 设置 / 关于 / 壁纸 / 硬件监控 / 常驻时间
│  ├─ hwmon.cpp / .h        BLE GATT 服务：硬件数据接收、壁纸 / 动画、截图
│  ├─ screenshot.cpp / .h   整屏抓取、RLE / 原始输出
│  ├─ wallpaper.cpp / .h    壁纸预设、PSRAM 缓冲、分区存储、BLE 接收
│  ├─ system_settings.cpp   NVS 设置：WiFi 凭据、蓝牙、亮度、音量
│  ├─ touch.cpp / .h        XPT2046 位操作驱动、4 点校准、NVS、滑动
│  ├─ weather.cpp / .h      WiFi、NTP、Open-Meteo、JSON、预警与生活指数
│  ├─ sensor.cpp / .h       SHT31 驱动（含 CRC）
│  ├─ app_data.h            共享数据结构
│  └─ fonts/                生成的 LVGL 字体 C 文件
├─ pc-rust/                 Rust 电脑端（源码 + 构建说明）
│  ├─ src/main.rs           界面（egui）、托盘、页面
│  ├─ src/ble.rs            BLE 会话、JSON 推送、壁纸 / 动画 / 截图协议
│  ├─ src/metrics.rs        系统指标采集（sysinfo、PDH、nvidia-smi）
│  ├─ src/theme.rs          Fluent 2 主题与控件
│  ├─ src/video.rs          MP4 解码（ffmpeg）与量化
│  └─ src/serial_shot.rs    备用：经 USB 串口的截图路径
├─ pc/                      旧版 Python 工具
├─ docs/                    设计说明、BOM、接线图、实机截图
├─ hardware/                3D 打印外壳（scad + stl）
└─ tools/                   字体生成 / 缺字检查 / 接线图与 BOM 生成脚本
```

---

## 10. 实现说明

- **网络任务**：FreeRTOS 任务固定在 core 0，负责 WiFi、NTP、HTTPS 请求；UI 在主循环 / core 1，网络阻塞不会冻结秒针。
- **触摸**：`TouchService` 用独立 GPIO 位操作读取 XPT2046，四点校准存 NVS；LVGL 只处理点按，滑动由 `consumeSwipe()` 在主循环处理。
- **数据共享**：`WeatherData` / `NetInfo` 用互斥锁快照，UI 只读副本。
- **天气源**：Open-Meteo，一次请求同时取 `current`、`hourly`（未来 24 小时）、`daily`（15 日）；`forecast_hours` 让逐小时从当前小时开始。
- **预警**：Open-Meteo 不提供官方预警，`weather.cpp` 按中央气象台公开阈值（高温 35/37/40℃、24h 降水 50/100/250mm、阵风 6/7/8/9 级、48h 降温 8/10/12℃ 等）本地推导，按蓝→黄→橙→红取前 3 条。**仅作参考**，正式预警以当地气象台发布为准；要接官方预警可替换 `deriveAlerts()`。
- **生活指数**：穿衣 / 防晒 / 舒适度（THI）/ 运动 / 洗车 / 晾晒 / 感冒 / 雨伞，算法在 `weather.cpp` 的 `buildLifeIndices()`。
- **内存**：`WeatherData` 约 1KB（逐小时 / 逐日用定点整数）；LVGL 384KB 内存池通过 `LV_MEM_POOL_ALLOC(ps_malloc)` 放在 8MB PSRAM 上，内部 RAM 静态占用约 24%。
- **设置持久化**：`system_settings.cpp` 用 NVS（namespace `aeris`）保存 WiFi 凭据、蓝牙开关、亮度、音量；凭据变化时网络任务自动重连。
- **IP 定位**：启动时请求 `http://ip-api.com/json/?lang=zh-CN`，经纬度 / 城市 / 时区存 NVS（namespace `geo`），并按 UTC 偏移设置 POSIX `TZ`。
- **BLE GATT**（`hwmon.cpp`）：

  | 特征 | UUID 后缀 | 属性 | 用途 |
  |---|---|---|---|
  | 服务 | `…26a8` 所在服务 `4fafc201-1fb5-459e-8fcc-c5c9c331914b` | — | AERIS 天气时钟服务 |
  | DATA | `…26a8` | WRITE / WRITE_NR | JSON 指标（≤244 字节） |
  | WALL | `…26a9` | WRITE / WRITE_NR / READ | `0x01/0x02/0x03` 静态壁纸；`0x10/0x13/0x11/0x12` AWF 动画；`0x20` 截图请求；`0x21 + u32` 设读偏移 |
  | SHOT | `…26aa` | READ + NOTIFY | 截图头 / 分片读取 |

  JSON 字段：`cpu`（%）、`mhz`（MHz）、`ctemp`（℃）、`cpower`（W）、`ram`（%）、`memu`/`memt`（MB）、`dread`/`dwrite`（MB/s）、`up`/`down`（MB/s）、`gpu`（%）、`gmem`/`gtotal`（MB）、`gtemp`（℃）、`gpower`（W）、`uptime`（s）、`procs`。缺失字段按「关闭推送」处理。设备每 0.9 秒刷新，超过 10 秒无数据判为断开。
- **常驻时间**：`lv_layer_top()` 上的时间胶囊（顶部居中，128,4），由 `shell_loop()` 每 250ms 检查可见性、每分钟更新文本。
- **字体**：`src/fonts/ui_18.c` 含 GB2312 一级 3755 字 + ASCII；时间用 `clock_64.c`，温度用 `num_44.c`。修改界面文案后运行 `python tools/check_glyphs.py` 检查缺字。
- **图标**：天气图标是 LVGL 自绘矢量图形，不依赖图片资源。
- **TLS**：`WiFiClientSecure::setInsecure()`（公开只读天气数据、无账号 token）；需要严格校验时换成 `setCACert(...)` 并内置根证书。
- **调试串口**：`config.h` 的 `UART_DEBUG_LOG`（默认 1）每 10 秒把运行状态打到 UART0（`[stat] valid=1 …`），原生 USB 口可看到完整 `[wifi] / [ntp] / [weather]` 日志。

更完整的设计取舍、状态机、功耗与测试计划见 **[设计说明](docs/AERIS_天气时钟_设计说明.md)**。

---

## 11. 常见问题

| 现象 | 排查 |
|---|---|
| 白屏 / 花屏 | 检查 CS / DC / RST / SCK / MOSI、3.3V 逻辑、共地；把 SPI 降到 20MHz 测试；确认 `LCD_ROTATION` |
| 颜色反相 | `config.h` 里 `LCD_INVERT` 改为 `1` |
| 只有背光、全屏黑 | 屏幕 VCC 没上电（背光 LED 直连 3V3 所以亮着）。把 VCC 改接 3V3，量模块 VCC–GND 应为 3.3V |
| 屏幕能显示但没有预警条 | 当前预报未达到预警阈值，属正常；该位置会显示今日最高 / 最低温 |
| 城市 / 定位不对 | 设置页点「重新定位」；仍不对就把 `WEATHER_AUTO_LOCATE` 改 0 用固定坐标 |
| 亮度滑块没反应 | 背光直连 3V3；把 LED 改接 GPIO14 才能 PWM 调光 |
| 音量滑块没反应 | 板上暂无发声硬件，数值已存 NVS，接上蜂鸣器 / I2S 后生效 |
| 硬件监控一直 `--` | 先运行电脑端 `AERIS-Monitor.exe`；时钟「设置 → 蓝牙」要打开；电脑端右上角应显示「已连接」 |
| 硬件监控某几行不显示 | 对应推送开关被关掉，或该机型不支持（GPU 需要 NVIDIA 显卡；CPU 温度 / 功耗需要 PDH 计数器可用） |
| 电脑端搜不到设备 | 时钟蓝牙是否打开、距离 5 米内、蓝牙名是否被改过（默认 `AERIS-Clock`） |
| 电脑端监控 CPU 频率 / 功耗不对 | 实时频率来自 PDH `Processor Frequency`；功耗来自 RAPL（`RAPL_Package0_PKG`），部分笔记本 / 台式机没有该计数器时显示 `--` |
| 截图很慢 | 整屏 153,600 字节经 BLE 分片读取，约 45 秒；截图期间不要同时进行壁纸 / 动画传输 |
| 截图失败 / 卡住 | 确认已连接且时钟未处于休眠；查看程序目录 `shot.log`。旧版 Python 工具可作备用 |
| 传图 / 动画很慢或失败 | BLE 实测约 6KB/s；动画 6 帧约 1 分钟；`anim.log` 记录每一步，未连接时发送会立即报错 |
| 逐小时 / 15 日只看到前几行 | 列表可上下拖动；也可用按键逐页切换 |
| SHT31 读不到 | 确认 ADDR 接 GND（0x44）、SDA / SCL 不反、3.3V 供电、模块上拉正常 |
| WiFi 连不上 | 只支持 2.4GHz；检查 SSID / 密码、AP 隔离、MAC 过滤；串口会打印重连日志 |
| 时间不同步 | 检查 `LOCAL_TZ` 与 NTP 端口；公司 / 校园网可能封 UDP 123 |
| 天气不更新 | 看串口 `[weather]` 日志；确认能访问 `api.open-meteo.com`；黄色状态点会 60 秒重试 |
| 触摸完全没反应 | 检查 T_CLK / T_CS / T_DIN / T_DO / T_IRQ 五根信号与屏幕 VCC / GND；确认 `TOUCH_ENABLE 1`；T_IRQ 没接时 `TOUCH_USE_IRQ 0`；长按外接按键可先跳过校准 |
| 触摸坐标偏 | 长按左上角状态点，或上电按住外接按键，重新做 4 点校准 |
| 触摸和屏幕 SPI 冲突 | 触摸使用 GPIO16 / 7 / 17 / 18 / 15 独立位操作，不共用屏幕 SPI，不要接到屏幕 SPI 上 |
| 校准一直失败 | 确认点击的是十字中心、触摸排线没有松动；短按外接按键重试，长按跳过 |
| 中文缺字 | 城市名生僻字不在 GB2312 一级；运行 `tools/gen_fonts.py` 重新生成字体 |
| 上电反复重启 | 换 5V/2A 电源和短 USB-C 线；在 3V3–GND 并 470µF 电容；避免劣质线 |
| Arduino 编译找不到 `lv_conf.h` | 确认根目录 `lv_conf.h`、`build_opt.h` 存在，且 LVGL 为 8.4.0 |

---

## 12. 许可与致谢

本项目以 [MIT License](LICENSE) 发布。

- 天气数据：[Open-Meteo](https://open-meteo.com/)（免费非商用；商用请阅读其条款）
- 字体：Noto Sans SC，SIL Open Font License（见 `docs/字体许可_Noto_Sans_SC_OFL.txt`）
- 界面库：LVGL 8.4（MIT）；图形库：GFX Library for Arduino；JSON：ArduinoJson
- 电脑端：egui / eframe、btleplug、sysinfo、tray-icon、image 等（见 `pc-rust/Cargo.toml`）
- 设计文件：`hardware/enclosure.scad` 为参数化模型，按实际屏幕尺寸微调后打印

---

## English

**AERIS Weather Clock** is a DIY desktop weather clock built on an ESP32-S3 (16 MB flash, 8 MB PSRAM) with a 2.8" ILI9341 touch display. It shows a six-page weather UI (current conditions + alerts, 24 h hourly, 15-day forecast, environment, life indices, device status) powered by Open-Meteo (no API key needed), indoor temperature/humidity from an SHT31, plus a desktop shell (control centre, app centre, on-device WiFi setup). It supports static and animated wallpapers (custom images or MP4-derived frames pushed over BLE) and a BLE hardware-monitor mode that displays the PC's CPU/GPU/memory/disk/network stats.

A companion Windows app, **AERIS Monitor** (Rust + egui, single ~5.6 MB exe, source in [`pc-rust/`](pc-rust/)), pushes those metrics (with 11 selectable data toggles, real-time CPU frequency via PDH, CPU package power via RAPL, GPU data via nvidia-smi), transfers images / MP4 animations, and pulls full-screen screenshots over BLE as raw RGB565.

Prebuilt firmware (`weather-clock.ino.merged.bin`, flash at 0x0) and `AERIS-Monitor.exe` are available in [Releases](../../releases). Wiring diagrams, BOM, build steps and FAQ are in the Chinese sections above; the documentation is in Chinese, but code identifiers and the PC app's source comments make the structure easy to follow. Contributions and issues are welcome.
