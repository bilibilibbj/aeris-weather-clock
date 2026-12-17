# AERIS 天气时钟

> **下载**：预编译固件（weather-clock.ino.merged.bin）与 PC 端程序 AERIS-Monitor.exe
> 见 [Releases](../../releases)；源码构建方法见第 2 节。


基于 **ESP32-S3-N16R8** 的桌面天气时钟：2.8 英寸 ILI9341 触摸屏、Open-Meteo 天气（实况 / 预警 / 逐小时 / 15 日 / 环境 / 生活指数）、IP 自动定位、SHT31 室内温湿度、NTP 自动校时，外加可下拉的控制中心、应用中心和设备内 WiFi 设置（屏幕键盘）。

![界面预览](docs/ui_preview.png)

> 上图是 v1 时期的三页 UI 设计预览（非实机截图）。v2.0 在 320×240 上共有六页：
> **主界面（时钟 + 实况 + 预警条）→ 逐小时 → 15 日 → 环境数据 → 生活指数 → 设备状态**，
> 底部六个页码点指示当前位置。

---

## 1. 功能

- **时间/日期**：WiFi 连接后 NTP 自动校时，每 6 小时重新同步；显示时、分、秒进度条、日期和星期。
- **实况天气**：温度、体感、湿度、风速 / 风向 / 阵风、气压、云量、能见度、紫外线、露点。
- **天气预警**：高温、寒潮、大风、暴雨、暴雪、雷电、大雾、道路结冰、霜冻，按中央气象台阈值在**本地推导**，主界面用彩色条显示（蓝 / 黄 / 橙 / 红）。
- **逐小时**：未来 24 小时温度、天气图标、降水概率、风速，可上下拖动。
- **15 日预报**：日期、星期、天气图标、最低 / 最高温、降水概率，可上下拖动。
- **环境数据页**：紫外线（当前 / 今日峰值）、湿度、体感、气压、风向、风速、阵风、云量、能见度、日出、日落。
- **生活指数**：穿衣、防晒、舒适度、运动、洗车、晾晒、感冒、雨伞，由当前预报实时计算。
- **IP 自动定位**：开机用出口 IP 定位城市（ip-api，返回中文城市名），结果存 NVS；时区也跟着切换。定位失败自动回退 `config.h` 坐标。
- **控制中心**：顶部下拉打开，WiFi / 蓝牙开关、亮度、音量（占位）、音乐控制（占位）、天气/应用/设置快捷入口。
- **应用中心**：左缘右滑打开，天气 / 设置 / 硬件监控 / 关于四个应用。
- **设置**：扫描附近 WiFi → 点网络名 → 屏幕键盘输密码 → 存 NVS 并自动重连；蓝牙开关、亮度、音量、重新定位、版本与内存。
- **硬件监控**：通过 BLE 接收 PC 端程序推送的 CPU / GPU / 内存 / 磁盘 / 网络占用并实时显示；PC 端为单文件 `pc/dist/AERIS-Monitor.exe`。
- **自定义壁纸**：5 个渐变预设（深空 / 晚霞 / 森林 / 极简 / 极光）；**4 个动态壁纸**（极光 / 星空 / 流云 / 呼吸，程序化生成、零存储）；也支持电脑通过 BLE 传图（静态图或 MP4 转成的动态帧）。
- **室内环境**：SHT31-D 温度与湿度，5 秒刷新。
- **设备状态**：WiFi 信号、IP、天气在线状态、可用内存。
- **交互**：
  - 触摸：左右滑动切页；点底部页码跳页；逐小时 / 15 日列表可上下拖动；点左上状态点立即刷新天气；长按状态点重新进入触摸校准。
  - 按键（备用）：短按切页，长按 1.2 秒强制刷新天气。
  - 首次上电自动进入 4 点触摸校准；上电时按住外接按键（GPIO6，界面里显示为 BOOT）可强制重新校准。板载 BOOT 只用于烧录，不参与校准。
- **可靠性**：WiFi 断线自动重连；天气失败 60 秒后重试；天气 / 网络状态用绿 / 黄 / 红点提示。
- **中文界面**：内置 GB2312 一级常用字（3755 字）LVGL 字体，城市名可用常见汉字。

不包含：闹钟、蜂鸣器、电池、RTC。相关升级方向见 [设计说明](docs/AERIS_天气时钟_设计说明.md)。

---

## 2. 物料

完整采购清单（含单价、关键词、接线表、装配说明）：

**[BOM_采购清单.xlsx](docs/BOM_采购清单.xlsx)**

| 类别 | 物料 | 参考价 |
|---|---|---:|
| 核心 | ESP32-S3 DevKitC-1 N16R8（你已有） | ¥0（新购约 ¥45） |
| 显示 | 2.8" ILI9341 SPI 240×320，**带 XPT2046 电阻触摸** | ¥35 |
| 传感 | SHT31-D I2C 温湿度模块 | ¥15 |
| 交互 | 6×6×5 轻触按键 + 帽（备用） | ¥1.6 |
| 电源/辅料 | 5V/1A 电源、USB-C 线、电容、排母、洞洞板、螺丝等 | 约 ¥44 |
| **合计** | 不含已有开发板，含可选外壳 | **约 ¥126.5** |

价格是 2026-11 中国电商参考价，含税不含运费；下单前以店铺实时价为准。

---

## 3. 接线

一页看完所有模块（屏幕 + 触摸 + SHT31 + 按键 + 电源）：

![全部接线图](docs/wiring_all_全部接线.png)

分模块详图：

- [屏幕 / SHT31 主接线](docs/wiring_接线图.png)
- [XPT2046 触摸接线](docs/wiring_touch_触摸图.png)

### 3.1 引脚表

| ESP32-S3 | 接到 | 说明 |
|---|---|---|
| GPIO12 | 屏幕 SCK | SPI 时钟 |
| GPIO11 | 屏幕 MOSI / SDI | SPI 数据 |
| GPIO10 | 屏幕 CS | 片选 |
| GPIO9 | 屏幕 DC | 数据/命令 |
| GPIO8 | 屏幕 RST | 复位 |
| 3V3 | 屏幕 LED / BL **和** VCC | 背光 + 逻辑供电，都接 3.3V（见 3.2 说明） |
| 5Vin | 本机不使用 | 实测无输出，不要给屏幕供电（见 3.2） |
| GND | 屏幕 GND | 共地 |
| GPIO13 | 屏幕 MISO | 本程序不读屏幕，可不接 |
| GPIO4 | SHT31 SDA | I2C 数据 |
| GPIO5 | SHT31 SCL | I2C 时钟 |
| 3V3 | SHT31 VCC | 3.3V |
| GND | SHT31 GND | 共地 |
| GPIO6 | 按键一端 | 内部上拉，按下为低（备用） |
| GND | 按键另一端 | 短按切页，长按刷新 |
| GPIO16 | 触摸 T_CLK | 独立位操作 SPI 时钟 |
| GPIO7 | 触摸 T_CS | 片选，低有效 |
| GPIO17 | 触摸 T_DIN | 触摸数据输入 |
| GPIO18 | 触摸 T_DO | 触摸数据输出 |
| GPIO15 | 触摸 T_IRQ | 触摸中断，低有效；不接则改 `TOUCH_USE_IRQ 0` |

> 你照片里的红色 V1.2 模块，触摸排针只有 **5 根信号**（T_IRQ/T_DO/T_DIN/T_CS/T_CLK），**没有独立触摸 VCC/GND**。触摸芯片由屏幕模块的 VCC/GND 供电；屏幕 VCC 仍接 5Vin，触摸信号是 3.3V 逻辑。

你照片里这版模块的丝印顺序（从 VCC 到 T_IRQ）：

```text
VCC  GND  CS  RESET  DC  SDI(MOSI)  SCK  LED  SDO(MISO)  T_CLK  T_CS  T_DIN  T_DO  T_IRQ
```

这是**单排 14 针**，不是 5 针 + 9 针两组。按丝印名称接，不要按排针位置硬对。

### 3.2 电源注意事项

- **屏幕 VCC 接 3V3**，不是 5Vin。本项目实测这块 ESP32-S3 克隆板的 `5Vin` 引脚对 GND 为 0V（没有输出），屏幕接 5Vin 时表现为「只有背光亮、全屏黑」：背光 LED 直连 3V3 所以一直亮着，而 ILI9341 / XPT2046 因为 VCC 没电完全不工作。
- 板载 3V3 排针只有两个：**一个接屏幕 LED + VCC（两根并接，模块本身就是 3.3V 单电源器件）**，另一个接 SHT31。需要一分二时用面包板、Y 型一分二杜邦线，或焊一段分线；不要把两根线硬塞进一个母头。
- 3V3 上总电流约 100mA 量级（背光 + 屏幕控制器），板载 AMS1117 完全够用；SHT31 不到 1mA。
- **不要**往 5Vin 灌外部 5V，也不要在插 USB 的同时从 5Vin 外部供电。
- 所有模块必须共地。
- 背光闪 / 屏幕闪烁时，在 **3V3/GND** 之间并一只 **470µF/10V** 电解电容（尽量靠近屏幕 VCC/GND）；SHT31 的 VCC/GND 并 **100nF**。
- 这版触摸排针没有 VCC/GND，**不要额外给触摸排针供电**；触摸芯片由屏幕 VCC 经模块板载稳压供电。触摸的 T_CLK/T_DIN/T_DO 使用独立 GPIO 位操作，不和屏幕 SPI 共用。
- 用 5V/1A 以上 USB-C 电源；背光较亮或线较长时建议 5V/2A。
- 接线、改线前先拔掉 USB。

**电容怎么放、能不能不放：**

- **470µF**：正极接 **3V3**，负极接 **GND**，和屏幕 VCC/GND **并联**，尽量靠近屏幕的 VCC/GND 排针。正极是长脚/无条纹一侧，负极是短脚/有条纹一侧，别接反。
  - 可以**临时不放**，但不建议长期省略。若出现开背光瞬间重启、屏幕闪、WiFi 连接时复位，优先补上它。
  - 用质量好的 5V/2A 电源、短线时，不放也可能正常；但它只是几毛钱的保险。
- **100nF**：无极性，直接并在 SHT31 的 VCC/GND 两端，尽量靠近传感器模块。
  - 可以不放，SHT31 模块通常自带去耦；如果湿度/温度读数在 WiFi 发射时跳动，再补一只。
  - 如果只能保留一只电容，保留 **470µF** 那只。

> 不同批次 2.8 寸 ILI9341 模块的引脚顺序可能不同，务必以模块背面丝印为准。若模块标注为 3.3V 单电源版本，则 VCC 接 3V3，并确认背光限流。

### 3.3 四脚按键怎么接

你照片里的 6×6 轻触开关有 4 根脚，但**内部只有 A/B 两个节点**：同一组的两脚常通，按下时 A、B 才导通。接法：

- 从 A 组任取一脚接 **GPIO6**；
- 从 B 组任取一脚接 **GND**；
- 不要同一组两脚分别接 GPIO6 和 GND，否则按键不起作用或一直短路；
- 万用表确认：不按，同组两脚蜂鸣；按下，两组之间蜂鸣。

![四脚按键接线](docs/button_4pin_接线.png)

---

## 4. 配置

先把根目录的 [`config.example.h`](config.example.h) 复制一份改名为 `config.h`（`config.h` 含 WiFi 密码，已加入 `.gitignore`，不会提交到仓库），然后只需要改这几项：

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
- 城市坐标可以在 [Open-Meteo Geocoding](https://open-meteo.com/en/docs/geocoding-api) 查询。杭州默认坐标约为 `30.2741, 120.1551`。
- `WEATHER_AUTO_LOCATE 1`（默认）会在开机后用出口 IP 定位城市，上面的坐标只作为定位失败时的后备；改 WiFi 也不用再编辑 `config.h`，去「应用中心 → 设置」即可。
- `WEATHER_TZ` 是 API 参数，`/` 必须写成 `%2F`。
- `LOCAL_TZ` 是 POSIX 时区串。中国用 `CST-8`；其他示例：
  - 东京：`JST-9`，API `Asia%2FTokyo`
  - 纽约：`EST5EDT,M3.2.0,M11.1.0`，API `America%2FNew_York`
  - 伦敦：`GMT0BST,M3.5.0/1,M10.5.0`，API `Europe%2FLondon`
- 天气刷新间隔、重试间隔、传感器周期、屏幕方向/反相也在 `config.h` 中。
- 触摸相关：
  - `TOUCH_ENABLE 1`：启用 XPT2046；没有触摸模块时改成 0。
  - `TOUCH_USE_IRQ 1`：使用 T_IRQ；如果触摸排针没有 T_IRQ，把它接的 GPIO15 空着，并把这里改成 0，驱动会改为轮询。

### 4.1 第一次触摸校准

首次上电（或强制校准）会进入四角校准：

1. 屏幕显示 4 个十字，依次点击十字中心；每次点击后十字变绿。
2. 校准数据保存在 NVS，断电/重新烧录（不擦除 NVS）都会保留。
3. 如果触摸没接好，**长按外接按键 1.2 秒**跳过校准，先用按键操作。
4. 想重新校准：
   - 上电时先按住外接按键（GPIO6），再插 USB / 按 RST，进入校准后松开；
   - 或正常运行时**长按左上角状态点**。
5. 如果校准失败：短按外接按键重试，长按外接按键跳过。

> 界面和代码注释里的“BOOT”指外接在 GPIO6 的按键，**不是开发板上的 BOOT 键**。板载 BOOT 只负责进入下载模式。

---

## 5. 编译与烧录

### 5.1 Arduino IDE（推荐，已验证）

已验证环境：**Arduino-ESP32 core 3.3.11**，编译后固件约 **1.90MB**（RAM 63%）。

1. 安装 Arduino IDE 2.x，Board Manager 安装 **esp32 by Espressif Systems 3.3.11**（或 3.x 兼容版本）。
2. Library Manager 安装：
   - **GFX Library for Arduino** 1.6.7 或更新
   - **lvgl** 8.4.0（必须 8.x，不能装 9.x）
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

5. 选择正确的串口，点上传。若识别不到：
   - 按住 **BOOT**，点一下 **RST**，松开 BOOT 再上传。
   - 换另一个 USB-C 口试试（板上有原生 USB 和 UART 两个口）。
6. 上传后打开串口监视器 **115200**，应能看到 `AERIS weather clock` 和 WiFi 连接日志。

> 工程根目录的 `build_opt.h`、`partitions.csv` 和 `lv_conf.h` 都是构建所需文件，不要移动。`build_opt.h` 负责给 LVGL 传入 `LV_CONF_INCLUDE_SIMPLE`；`partitions.csv` 是 16MB 双 OTA 分区表。

### 5.2 PlatformIO

```bash
cd weather-clock
pio run
pio run -t upload
pio device monitor
```

`platformio.ini` 已配置：

- `esp32-s3-devkitc-1`
- 16MB flash、OPI PSRAM
- `partitions_16MB.csv`（4MB APP × 2）
- 库版本：GFX Library for Arduino 1.6.x、LVGL 8.4.0、ArduinoJson 7.4.x

> 国内下载 PlatformIO 工具链可能较慢；如果卡在 `toolchain-xtensa-esp32s3`，可以改用 Arduino IDE，或给 PlatformIO 配置代理/镜像。

### 5.3 烧录后首次启动

1. 先完成触摸校准（见 4.1）；如果没接触摸，长按外接按键跳过。
2. 屏幕先显示占位界面，左上角状态点为红色/黄色。
3. 连上 WiFi 后，NTP 同步，时间变为当前时间，状态点变绿。
4. 首次天气请求成功后，主界面显示温度/天气；点状态点或长按按键可手动刷新。
5. 如果状态点一直红色，看串口日志；常见原因是 2.4GHz WiFi、密码、或路由器 AP 隔离。

---

## 6. 操作

| 操作 | 效果 |
|---|---|
| 触摸左右滑动 | 天气应用内切到下一页 / 上一页 |
| 顶部 60px 内向下滑 | 打开控制中心（再上滑关闭） |
| 左缘 40px 内向右滑 | 打开应用中心 |
| 应用内向右滑 | 返回应用中心 |
| 触摸上下拖动列表 | 逐小时 / 15 日 / 设置页滚动 |
| UART0 调试命令 | `w`天气 `a`应用 `s`设置 `h`硬件监控 `b`关于 `c`控制中心 `n`扫描WiFi `k`键盘自测 `x`关闭浮层（需 `UART_DEBUG_LOG=1`） |
| 点底部页码 | 直接跳到对应页 |
| 点左上角状态点 | 立即刷新天气 |
| 长按左上角状态点 | 重新进入触摸校准 |
| 短按按键（备用） | 主界面 → 逐小时 → 15 日 → 环境 → 生活指数 → 设备状态 → 主界面 |
| 长按按键 1.2 秒（备用） | 立即刷新天气（页面不切换） |
| 上电 | 自动连接 WiFi、NTP、拉取天气；失败会周期性重试 |

状态点含义：

- **绿色**：WiFi、时间、天气都正常。
- **黄色**：WiFi 已连接，但正在同步时间/刷新天气，或天气暂时失败。
- **红色**：未配置 WiFi 或 WiFi 未连接。

---

## 7. 目录结构

```
weather-clock/
├─ weather-clock.ino        Arduino IDE 入口（真正代码在 src/main.cpp）
├─ platformio.ini           PlatformIO 工程配置
├─ config.example.h         WiFi / 城市 / 时区 / 刷新周期（模板，复制为 config.h 使用）
├─ config.h                 本机配置（不入库）
├─ board_pins.h             引脚定义
├─ lv_conf.h                LVGL 配置
├─ build_opt.h              Arduino IDE 构建选项
├─ partitions.csv           Arduino IDE 分区表
├─ partitions_16MB.csv      PlatformIO 分区表
├─ src/
│  ├─ main.cpp              初始化、主循环、按键、触摸/校准调度
│  ├─ ui.cpp / ui.h         LVGL 六页天气 UI、矢量天气图标、校准页
│  ├─ shell.cpp / .h        应用中心 / 控制中心 / 设置 / 关于 / 硬件监控页
│  ├─ hwmon.cpp / .h        BLE GATT 服务端，接收 PC 硬件数据
│  ├─ wallpaper.cpp / .h    壁纸预设 / PSRAM 缓冲 / 分区存储 / BLE 接收
│  ├─ system_settings.cpp/.h NVS 设置：WiFi 凭据、蓝牙、亮度、音量
│  ├─ touch.cpp / .h        XPT2046 位操作驱动、4 点校准、NVS、滑动
│  ├─ weather.cpp / .h      WiFi、NTP、Open-Meteo、JSON、预警与生活指数
│  ├─ sensor.cpp / .h       SHT31 驱动（含 CRC）
│  ├─ app_data.h            共享数据结构
│  └─ fonts/                生成的 LVGL 字体 C 文件
├─ docs/
│  ├─ AERIS_天气时钟_设计说明.md
│  ├─ BOM_采购清单.xlsx
│  ├─ wiring_all_全部接线.png
│  ├─ wiring_接线图.png
│  ├─ wiring_touch_触摸图.png
│  ├─ button_4pin_接线.png
│  ├─ ui_preview.png
│  └─ build_report.txt
├─ pc/
│  ├─ hwmon_ble.py          PC 端 BLE 采集器源码（psutil + bleak）
│  ├─ dist/hwmon.exe        打包好的单文件程序
│  ├─ install.bat           安装依赖
│  ├─ build_exe.bat         重新打包 exe
│  └─ README.md
├─ hardware/
│  └─ enclosure.scad        参数化 3D 打印外壳
└─ tools/
   ├─ gen_fonts.py          重新生成中文字体
   ├─ check_glyphs.py       检查 UI 用字是否都在字体里
   ├─ draw_ui_preview.py    生成界面预览图
   ├─ draw_all_wiring.py    生成全部模块接线图
   ├─ draw_wiring.py        生成屏幕/传感器接线图
   ├─ draw_touch_wiring.py  生成 XPT2046 触摸接线图
   ├─ draw_button_wiring.py 生成四脚按键接线图
   └─ build_bom_xlsx.py     生成 BOM
```

---

## 8. 软件说明

- **网络任务**：FreeRTOS 任务固定在 core 0，负责 WiFi、NTP、HTTPS 请求；UI 在主循环/core 1，网络阻塞不会冻结秒针。
- **触摸**：`TouchService` 用独立 GPIO 位操作读 XPT2046，四点校准后存 NVS；LVGL 只负责点按，滑动由 `consumeSwipe()` 在主循环处理，互不干扰。
- **数据共享**：`WeatherData` / `NetInfo` 用互斥锁快照，UI 只读副本。
- **天气源**：Open-Meteo，无需 API Key；一次请求同时取回 `current`（实况 + 环境）、`hourly`（未来 24 小时）和 `daily`（15 日）。`forecast_hours` 让逐小时数据从当前小时开始，报文只有几 KB。`timezone` 使用配置值。
- **预警**：Open-Meteo 不提供官方预警，`weather.cpp` 按中央气象台公开阈值（高温 35/37/40℃、24h 降水 50/100/250mm、阵风 6/7/8/9 级、48h 降温 8/10/12℃ 等）在本地推导，按蓝→黄→橙→红排序取前 3 条。**仅作参考**，正式预警以当地气象台发布为准；要接官方预警可替换 `deriveAlerts()`。
- **生活指数**：穿衣 / 防晒 / 舒适度（THI）/ 运动 / 洗车 / 晾晒 / 感冒 / 雨伞，全部由实况与预报计算，算法在 `weather.cpp` 的 `buildLifeIndices()`。
- **内存**：`WeatherData` 约 1KB（逐小时 / 逐日用定点整数），主循环快照拷贝无压力；LVGL 的 384KB 内存池通过 `LV_MEM_POOL_ALLOC(ps_malloc)` 放在 **8MB PSRAM** 上，内部 RAM 静态占用从 63% 降到 **24%**，空闲堆约 198KB。
- **桌面外壳**：`shell.cpp` 管理应用中心 / 控制中心 / 设置 / 关于；天气仍是 `ui.cpp` 的 6 页，两者用触摸手势路由（见第 6 节）。
- **设置持久化**：`system_settings.cpp` 用 NVS（namespace `aeris`）保存 WiFi 凭据、蓝牙开关、亮度、音量；WiFi 凭据一变，网络任务自动重连。
- **IP 定位**：`weather.cpp` 启动时请求 `http://ip-api.com/json/?lang=zh-CN`，经纬度 / 城市 / 时区存 NVS（namespace `geo`），并按 UTC 偏移设置 POSIX `TZ`。
- **硬件监控**：ESP32 作 BLE GATT 服务端（`hwmon.cpp`，服务 `4fafc201-…`，写特征 `beb5483e-…`）；PC 程序每秒写入一段 JSON（`cpu/gpu/gmem/gtotal/ram/disk/up/down/pc`），UI 每 0.9 秒刷新；超过 10 秒无数据自动判为断开。
- **TLS**：使用 `WiFiClientSecure::setInsecure()`，因为这是公开只读天气数据且不发送账号 token；这样可避免 Let's Encrypt 证书轮换导致设备离线。若要严格校验证书，请把 `weather.cpp` 中的 `setInsecure()` 换成 `setCACert(...)` 并内置根证书。
- **调试串口**：`config.h` 里的 `UART_DEBUG_LOG`（默认 1）每 10 秒把运行状态打到 **UART0**，也就是开发板上 CH343（USB-UART）那个 USB-C 口：
  `[stat] valid=1 days=15 hours=24 alerts=0 life=8 heap=68428 lvfree=48860`，随后列出预警和生活指数明细。原生 USB 口则能看到完整的 `[wifi] / [ntp] / [weather] / [life]` 日志。不需要时把 `UART_DEBUG_LOG` 改成 0。
- **字体**：`src/fonts/ui_18.c` 含 GB2312 一级 3755 字 + ASCII；时间用 `clock_64.c`，温度用 `num_44.c`。修改 UI 文案后运行 `python tools/check_glyphs.py` 检查缺字。
- **图标**：天气图标是 LVGL 自绘矢量图形，不依赖图片资源，颜色和大小随控件缩放。

更完整的设计取舍、状态机、功耗、测试计划见 **[设计说明](docs/AERIS_天气时钟_设计说明.md)**。

---

## 9. 常见问题

| 现象 | 排查 |
|---|---|
| 白屏/花屏 | 检查 CS/DC/RST/SCK/MOSI、3.3V 逻辑、共地；把 SPI 降到 20MHz 测试；确认 `LCD_ROTATION` |
| 颜色反相 | `config.h` 里 `LCD_INVERT` 改为 `1` |
| 屏幕亮但无内容 | 优先测屏幕 VCC 是否有电；实测本板 5Vin 无输出，VCC 必须接 3V3 |
| 只有背光、全屏黑 | 屏幕 VCC 没上电（背光 LED 直连 3V3 所以亮着）。把 VCC 改接 3V3；用万用表量模块 VCC–GND 应为 3.3V |
| 屏幕能显示但没有预警条 | 当前预报未达到预警阈值，属正常；该位置会显示今日最高/最低温 |
| 城市 / 定位不对 | 设置页点「重新定位」；仍不对就把 `config.h` 的 `WEATHER_AUTO_LOCATE` 改 0，直接用固定坐标 |
| 亮度滑块没反应 | 背光现在直连 3V3，要把 LED 改接 GPIO14 才能 PWM 调光（见 3.2） |
| 音量滑块没反应 | 板上暂无发声硬件，数值已存 NVS，接上蜂鸣器 / I2S 后生效 |
| 设置 → 壁纸 | 选预设壁纸，或查看电脑传图状态 |
| 怎么在设备上连 WiFi | 应用中心 → 设置 → 「扫描」→ 点网络名 → 屏幕键盘输密码 → 「连接」，存 NVS，重启自动连 |
| 硬件监控一直 `--` | 先在电脑上运行 `pc/dist/AERIS-Monitor.exe`；时钟「设置 → 蓝牙」要打开；确认控制台出现「已连接」 |
| 硬件监控 GPU 显示 `--` | GPU 数据来自 `nvidia-smi`，只有 NVIDIA 显卡支持 |
| PC 端搜不到设备 | 时钟蓝牙是否打开、距离 5 米内、蓝牙名是否被改过（默认 `AERIS-Clock`） |
| 逐小时 / 15 日只看到前几行 | 列表可以上下拖动；也可用按键逐页切换 |
| SHT31 读不到 | 确认 ADDR 接 GND（0x44）、SDA/SCL 不反、3.3V 供电、模块上拉正常 |
| WiFi 连不上 | 只支持 2.4GHz；检查 SSID/密码、AP 隔离、MAC 过滤；串口会打印重连日志 |
| 时间不同步 | 检查 `LOCAL_TZ` 与 NTP 端口；公司/校园网可能封 UDP 123 |
| 天气不更新 | 看串口 `[weather]` 日志；确认能访问 `api.open-meteo.com`；状态点黄色会 60 秒重试 |
| 触摸完全没反应 | 检查 T_CLK/T_CS/T_DIN/T_DO/T_IRQ 五根信号和屏幕 VCC/GND；触摸排针本身没有 VCC/GND；确认 `TOUCH_ENABLE 1`；T_IRQ 没接时把 `TOUCH_USE_IRQ` 改 0；长按外接按键可先跳过校准 |
| 触摸坐标偏 | 长按左上角状态点，或上电按住外接按键，重新做 4 点校准；校准数据存在 NVS |
| 触摸和屏幕 SPI 冲突 | 本方案触摸用 GPIO16/7/17/18/15 独立位操作，不共用屏幕 SCK/MOSI/MISO；不要把它们接到屏幕 SPI 上 |
| 校准一直失败 | 确认点击的是十字中心、触摸排线没有松动；短按外接按键重试，长按跳过 |
| 中文缺字 | 城市名生僻字不在 GB2312 一级；运行 `tools/gen_fonts.py` 重新生成字体 |
| 上电反复重启 | 换 5V/2A 电源和短 USB-C 线；检查 5Vin 上 470µF 电容；避免背光/屏幕与开发板共用劣质线 |
| Arduino 编译找不到 `lv_conf.h` | 确认根目录 `lv_conf.h`、`build_opt.h` 存在，且 LVGL 是 8.4.0 |

---

## 10. 资料与许可

- 天气数据：[Open-Meteo](https://open-meteo.com/)，免费非商用；商用请阅读其条款。
- 字体：Noto Sans SC，SIL Open Font License；生成脚本见 `tools/gen_fonts.py`。
- 代码：可自由修改用于个人学习与作品制作；如再分发，请保留本说明和字体许可。
- 设计文件：`hardware/enclosure.scad` 为参数化模型，按你的实际屏幕尺寸微调后打印。

如果这是你第一次做 ESP32 项目：建议先只接屏幕和开发板，烧录一个点屏测试，再逐步加 SHT31 和按键。这样出问题时最容易定位。

---

## 11. PC 端硬件监控（可选）

时钟的「硬件监控」页显示电脑的 CPU / GPU / 内存 / 磁盘 / 网络占用，数据由电脑通过 BLE 推送，不经过网络。

| 步骤 | 操作 |
|---|---|
| 1 | 时钟：应用中心 → 设置 → 蓝牙 → 打开 |
| 2 | 电脑（Windows 10/11，需蓝牙）：双击 `pc/dist/AERIS-Monitor.exe` |
| 3 | 控制台出现「已连接」后，时钟：应用中心 → 硬件监控 |

```bat
AERIS-Monitor.exe            :: 双击 = 图形界面
AERIS-Monitor.exe --interval 0.5  :: 无界面推送
AERIS-Monitor.exe --name AERIS-Clock  :: 改蓝牙名匹配
```

- 源码在 `pc/hwmon_ble.py`，依赖 `psutil` + `bleak`；`pc/install.bat` 装依赖，`pc/build_exe.bat` 重新打包 exe。
- GPU 占用来自 `nvidia-smi`（只有 NVIDIA 显卡有），其它显卡显示 `--`。
- 电脑端断线会自动重连；时钟端超过 10 秒收不到数据会退回 `--`。

---

## 12. 自定义壁纸

壁纸显示在「主界面」和「应用中心」背景上（自带 50% 暗色蒙版，保证文字可读）。

**用预设**：设置 → 壁纸 → 点「深空 / 晚霞 / 森林 / 极简 / 极光」，立即生效。

**用电脑里的图片**（Windows，需蓝牙）：

```bat
AERIS-Monitor.exe --wallpaper D:\pics\sunset.jpg
```

- PC 端先把图片按比例裁剪并缩放到 **320×240**，再转成 RGB565 原始数据（153,600 字节）分片发送；
  实测约 **25 秒**传完，并在提交前回读字节数校验。
- 设备把图写进 SPIFFS 分区的裸数据区（不挂文件系统，开机无需格式化）。
- 壁纸页的「电脑传输」行会显示 接收中 xx% / 已接收，切换预设不会丢失电脑图。

### 12.1 动态壁纸

**内置动态预设**（壁纸页里带「动」标记）：极光 / 星空 / 流云 / 呼吸。由代码实时生成，
不占 Flash、不用上传，每帧只做查表和填充，是最省资源的形式。

**用自己的 MP4**：

```bat
AERIS-Monitor.exe --animate D:\videos\loop.mp4
AERIS-Monitor.exe --animate loop.mp4 --frames 8 --fps 8
```

也可以在图形界面里「选择图片」直接选一个 MP4，会自动转换并上传。

- 采用的格式是 **AWF：8 位索引 + 256 色全局调色板**，每帧 76.8KB（RGB565 的一半）。
  ESP32-S3 没有 JPEG 硬解，MJPEG/GIF 每帧要解码 50~100ms；AWF 播放只需一次查表展开（约 1ms）。
- PC 端用内置 ffmpeg 解码，裁剪缩放成 320×240，均匀采样不超过 30 帧，拼图量化出全局调色板。
- 上传速度约 6KB/s：6 帧约 1 分钟，8 帧约 1.5 分钟；帧序列存在独立分区，可随时切回静态壁纸。
- 短序列会乒乓播放（正放再倒放），1 秒素材也能看起来连续。

---

## 13. 屏幕截图

电脑端可以直接抓时钟当前画面存成 PNG：

- **图形界面**：点「截屏到电脑」，抓到的图会显示在预览框，并自动保存到
  `pc/screenshots/aeris_年月日_时分秒.png`
- **命令行**：`AERIS-Monitor.exe --shot`（自动命名）或 `AERIS-Monitor.exe --shot D:\shots\clock.png`

截图会**同时复制到剪贴板**，直接在微信/文档里 Ctrl+V 就能粘贴。

原理：设备把当前整屏抓成 RGB565，按 RLE 压缩后通过 BLE 通知推送，电脑端解码成 PNG。
耗时约 10~25 秒，画面越「平」（纯色多）越快，照片壁纸会慢一些。

截图包含壁纸、弹层和状态栏在内的整屏内容；动态壁纸正在播放时抓到的是当帧。

---

## 14. 电脑端（Rust 版 v3.0）

电脑端已用 **Rust + egui** 重写，源码在 `pc-rust/`：

| | Python 版（`pc/`） | Rust 版（`pc-rust/`） |
|---|---|---|
| 体积 | 70 MB（含 ffmpeg） | **5.4 MB** 单文件 |
| 界面 | tkinter | **Fluent 2**（深/浅色、圆角卡片、Fluent 开关） |
| 常驻 | 无 | **托盘图标 + 关闭最小化 + 开机自启** |
| 磁盘指标 | 空间占用 % | **读写速率 MB/s** |
| 壁纸（静态） | ✅ | ✅ |
| 壁纸（MP4 动画） | ✅ | ✅（ffmpeg 子进程解码 + 纯 Rust 量化） |
| 截图 | ✅ | ⚠️ 接收路径待修（用 Python 版） |

构建：见 [`pc-rust/README.md`](pc-rust/README.md)（需要 mingw-w64，`cargo build --release`）。

**时钟侧同步修改**：硬件监控页的「硬盘」改为「磁盘读写」，显示 `读 x.x · 写 y.y MB/s`
（固件解析 JSON 里的 `dread` / `dwrite`，旧的 `disk` 百分比仍兼容）。
