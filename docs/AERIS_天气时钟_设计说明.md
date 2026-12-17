# AERIS 天气时钟 · 设计与实现说明

版本：2.0（功能扩展版）  
日期：2026-11-26  
硬件平台：ESP32-S3-N16R8（16MB Flash / 8MB OPI PSRAM）  
显示：2.8 英寸 ILI9341 SPI TFT，240×320，横屏 320×240  
触摸：XPT2046 电阻触摸（独立 GPIO 位操作）  
天气源：Open-Meteo（无需 API Key）

![界面预览](ui_preview.png)

> 上图为 UI 设计预览，不是实机照片。实机为 320×240 像素。

---

## 1. 设计目标

做一台放在书桌上的、不折腾的天气时钟：

1. **一眼能读**：时间最大，天气和温度次之；主界面不滚动，只有逐小时 / 15 日这类长列表才允许上下拖动。
2. **无需账号**：天气源不要求注册 API Key，刷好固件、填 WiFi 和城市坐标即可用。
3. **有真实室内数据**：不是只显示室外天气，SHT31 提供室内温湿度。
4. **可靠**：断网自动重连；NTP 失败、天气失败都有明确状态提示与重试。
5. **可制造**：全部使用常见模块，单面洞洞板可焊；提供参数化 3D 外壳。
6. **可维护**：UI、网络、传感器、触摸分离；中文字体可重新生成；分区表预留 OTA。
7. **触摸可扩展**：滑动切页、页码跳转、点状态点刷新、长按状态点校准；后续加设置页、图表、配网页都复用同一套 LVGL 页面和事件。

### 非目标

- 不做闹钟/蜂鸣器/语音；
- 不做电池供电；
- 不做电容多点触控（本版用 XPT2046 电阻触摸，单点）；
- 不做复杂图表/历史曲线。

---

## 2. 方案与选型

### 2.1 显示：2.8 寸 ILI9341，而不是 1.28 寸圆屏

| 方案 | 优点 | 缺点 | 结论 |
|---|---|---|---|
| 1.28" GC9A01 240×240 圆屏 | 好看、体积小 | 同分辨率下更小，桌面可读性差；圆屏排版受限 | 备选 |
| 2.8" ILI9341 240×320（带 XPT2046 触摸） | 大、便宜、资料多、SPI 简单；触摸成本低 | TN 屏可视角度一般；电阻屏需校准、无多点触控 | **采用** |
| 2.0" ST7789 320×240 IPS | 色彩/视角好、体积小 | 模块尺寸和排线差异大；2.0 寸偏小 | 备选 |
| 2.8" IPS ST7789（电容触摸） | 视角好、触摸体验好 | 价格更高、偏移/触摸芯片因批次而异 | 预算充足可换 |

ILI9341 模块便宜、Arduino_GFX 支持成熟，240×320 横屏后 320×240 正好容纳三页信息。代码中的 `LCD_ROTATION` 和 `LCD_INVERT` 可适配不同批次。

### 2.2 传感器：SHT31-D，而不是 DHT22

- DHT22 便宜，但响应慢、精度一般、单总线时序对中断敏感。
- SHT31-D 是 I2C，±2%RH / ±0.3°C，带 CRC，适合长时间在线。
- 模块自带 3.3V 稳压和 I2C 上拉，接线只需 4 根线。
- 代价是贵约 ¥8–10，对一台桌面时钟可以接受。

### 2.3 天气源：Open-Meteo

- 免费、无需注册、支持当前天气 + 逐日预报 + 时区。
- 返回 WMO weather code，映射成中文天气现象。
- 免费额度面向非商业用途；商用需阅读其条款。
- 备选：和风天气、OpenWeatherMap（需要 Key，且免费额度/域名限制更多）。

### 2.4 触摸：XPT2046 电阻触摸

- 2.8 寸 ILI9341 的“带触摸”版本绝大多数是 **XPT2046** 电阻触摸，模块会多出 T_CLK/T_CS/T_DIN/T_DO/T_IRQ 五根线。
- 成本低（比无触摸版贵约 ¥7–15），单点、可用手指或触控笔。
- 需要 4 点校准；本设计把校准系数存 NVS，只在首次/手动触发时校准。
- 触摸 SPI 用独立 GPIO 位操作，不占屏幕 SPI，避免总线仲裁和读时序干扰。
- 如果以后换 FT6236/CST816S 电容屏，只需替换 `touch.cpp` 的读取层，`ui.cpp` 的页面/事件不用改。

### 2.5 软件：Arduino + LVGL 8，而不是 ESP-IDF

- 目标用户是 DIY 爱好者，Arduino IDE 上手成本最低。
- LVGL 8.4 提供布局、字体、动画、抗锯齿绘图，足够做三页 UI。
- 网络任务用 FreeRTOS 单独跑，避免 HTTPS 阻塞 UI。
- 如果后续要做产品化，可迁移到 ESP-IDF + esp_lvgl_port；UI 代码可复用。

---

## 3. 系统框图

```text
                 ┌──────────────────────────────┐
                 │        ESP32-S3-N16R8        │
                 │  16MB Flash / 8MB OPI PSRAM  │
                 │                              │
   USB-C 5V ────►│ 5Vin ──► 3.3V LDO           │
                 │                              │
                 │  Core 1: UI / LVGL / 触摸     │
                 │  Core 0: WiFi / NTP / HTTPS   │
                 └───┬──────────┬──────────┬────┘
                     │ SPI2     │ I2C      │ GPIO 16/7/17/18/15
                     ▼          ▼          ▼
              ┌────────────┐ ┌──────────┐ ┌────────────┐
              │ ILI9341    │ │ SHT31-D  │ │ XPT2046    │
              │ 320×240    │ │ 0x44     │ │ 电阻触摸    │
              └────────────┘ └──────────┘ └────────────┘
                     │
                Open-Meteo
             (HTTPS, 15 min)
```

数据流：

```text
Open-Meteo JSON ──► WeatherService(core 0) ──► mutex ──► UI snapshot(core 1)
SHT31 I2C ───────► SensorService(main loop) ──► UI
XPT2046 ─────────► TouchService ──► LVGL 点按 / 滑动 / 校准
按键 GPIO6 ──────► 短按/长按 ──► 切页 / 强制刷新（备用）
```

---

## 4. 硬件设计

### 4.1 开发板确认

照片中的板子丝印为 **S3-N16R8**，即：

- ESP32-S3，16MB Flash；
- 8MB **OPI PSRAM**（ Octal，占用 GPIO35–37）；
- 双 USB-C：一个原生 USB，一个 USB-UART；
- 板载 RGB LED、BOOT/RST 按键；
- 2×22 排针，3.3V 稳压；
- 底部电源脚丝印是 **5Vin**，不是 5V；它是板载 5V 电源轨（USB-C VBUS），不是 GPIO，本方案用它给屏幕 VCC 供电。

**重要**：N16R8 的 PSRAM 使用 GPIO35–37，绝对不能把这些脚分配给屏幕/传感器。Flash 使用 GPIO26–32，也不要碰。**5Vin 只作为 5V 电源网络使用，不能当 GPIO 读写。**

### 4.2 引脚分配

| 功能 | GPIO | 方向 | 备注 |
|---|---:|---|---|
| LCD SCK | 12 | 输出 | SPI2/HSPI |
| LCD MOSI | 11 | 输出 | |
| LCD CS | 10 | 输出 | |
| LCD DC | 9 | 输出 | |
| LCD RST | 8 | 输出 | |
| LCD MISO | 13 | 输入 | 本项目不读，可不接 |
| LCD LED | 3V3 | 电源 | 固定背光，不占 GPIO |
| LCD VCC | 5Vin | 电源 | 板载 5V 轨，来自 USB-C；不是 GPIO |
| I2C SDA | 4 | 双向 | SHT31 |
| I2C SCL | 5 | 输出 | 100kHz |
| 按键 | 6 | 输入 | 内部上拉，按下为低（备用） |
| 触摸 T_CS | 7 | 输出 | XPT2046 片选，低有效 |
| 触摸 T_IRQ | 15 | 输入 | 低有效；不接则 `TOUCH_USE_IRQ 0` |
| 触摸 T_CLK | 16 | 输出 | 位操作 SPI 时钟 |
| 触摸 T_DIN | 17 | 输出 | 触摸数据输入 |
| 触摸 T_DO | 18 | 输入 | 触摸数据输出 |
| 备用 | 21 | — | 扩展 |
| 禁用 | 0/3/45/46 | — | strapping |
| 禁用 | 19/20 | — | 原生 USB |
| 禁用 | 43/44 | — | UART0 |
| 禁用 | 26–37 | — | Flash/PSRAM |

SPI 时钟默认 40MHz；如果排线较长或屏幕批次体质差，把 `gfx->begin(40000000)` 降到 20MHz。

### 4.3 电源预算

| 负载 | 典型 | 峰值 | 说明 |
|---|---:|---:|---|
| ESP32-S3 WiFi | 80mA | 200mA | 发射瞬间 |
| ILI9341 逻辑 + 背光 | 60mA | 120mA | 背光 3.3V |
| SHT31-D | 1mA | 1.5mA | |
| XPT2046 触摸 | 0.5mA | 1mA | 3.3V |
| 指示灯/损耗 | 5mA | 10mA | |
| **5V 侧合计** | **约 0.15A** | **约 0.35A** | 1.75W 峰值 |

5V/1A（5W）有约 3 倍余量；推荐 5V/2A 以降低适配器发热。屏幕 VCC 走 **5Vin**，背光 LED 走 3.3V，避免把背光电流灌进 GPIO。
**警告**：本方案只通过 USB-C 给板子供电；不要把外部 5V 同时接到 5Vin 又插 USB，除非确认这块板没有电源倒灌风险。

### 4.4 屏幕接口

常见 2.8 寸 ILI9341 模块引脚：

```text
SDO(MISO)  LED  SCK  SDI(MOSI)  DC  RESET  CS  GND  VCC
GPIO13     3V3  12   11         9   8      10  GND  5Vin
```

注意：

- 模块的 `LED` 是背光正极（经限流电阻），接 3.3V；不要接 GPIO 直接驱动。
- 模块 `VCC` 接开发板 `5Vin`（板载 5V）；逻辑输入是 3.3V，ESP32 可以直接驱动。
- 这版模块的触摸排针**没有 VCC/GND**，不要额外给触摸排针供电；触摸芯片由屏幕 VCC/GND 供电。T_CLK/T_DIN/T_DO 不要接到屏幕的 SCK/MOSI/MISO 上，代码使用独立的 GPIO 位操作。
- 若买到 3.3V 单电源版本，则 VCC 接 3V3，并确认背光限流。
- 屏幕排线尽量短（<15cm），SCK/MOSI 远离 WiFi 天线。

**电容位置与取舍：**

- **470µF/10V**：与 5Vin/GND 并联，尽量靠近屏幕 VCC/GND 排针；正极接 5Vin，负极接 GND。可临时省略，但开背光重启/闪屏/连 WiFi 复位时应补上。
- **100nF**：与 SHT31 的 VCC/GND 并联，靠近传感器；模块自带去耦时可省略。只能留一只时，保留 470µF。

### 4.5 SHT31-D

- 地址：ADDR 接 GND 时为 **0x44**；接 VCC 时为 0x45。代码用 0x44。
- 模块自带 4.7k–10k 上拉；如果买裸芯片，需要外加上拉。
- 测量命令：单次高重复性、无时钟拉伸 `0x2400`；读取 6 字节，CRC8 多项式 `0x31`、初值 `0xFF`。
- 温度换算：`-45 + 175 * raw / 65535`；湿度：`100 * raw / 65535`。
- 传感器远离 ESP32、稳压器和屏幕背光；建议放在外壳底部进风口，必要时加泡棉隔热。
- 板子发热会让读数偏高 0.5–2°C，可用 `config.h` 的 `SENSOR_TEMP_OFFSET` 校准（例如 `-0.8f`）。

### 4.6 按键

- 6×6×5 轻触开关有 4 脚，但内部只有 A/B 两组节点：同组两脚常通，按下时两组导通。
- 接法：A 组任取一脚接 GPIO6，B 组任取一脚接 GND；不要同组两脚分别接信号和地。
- 用万用表确认分组：不按，同组蜂鸣；按下，两组之间蜂鸣。内部上拉由 ESP32 提供，软件 25ms 消抖。
- 短按 <1.2s 切页；长按 >1.2s 强制刷新，松开不切页。
- 外壳顶部 6.2mm 孔，配 6mm 圆帽。

![四脚按键接线](button_4pin_接线.png)

### 4.7 XPT2046 触摸

2.8 寸 ILI9341 的“带触摸”版本通常是 XPT2046 电阻触摸，额外有 5 根信号线：

| 触摸排针 | ESP32-S3 | 说明 |
|---|---|---|
| T_CLK | GPIO16 | 位操作 SPI 时钟 |
| T_CS | GPIO7 | 片选，低有效 |
| T_DIN | GPIO17 | 数据输入 |
| T_DO | GPIO18 | 数据输出 |
| T_IRQ | GPIO15 | 低有效中断；不接则 `TOUCH_USE_IRQ 0` |

照片中的红色 **V1.2** 模块是**单排 14 针**，不是 5 针 + 9 针两组；XPT2046 由屏幕模块的 VCC/GND（板载 3.3V 稳压）供电。14 针丝印顺序为：

```text
VCC  GND  CS  RESET  DC  SDI(MOSI)  SCK  LED  SDO(MISO)  T_CLK  T_CS  T_DIN  T_DO  T_IRQ
```

按丝印名称接线，不要按排针位置硬对。特别注意 `LED` 是第 8 针，`SDO(MISO)` 是第 9 针，触摸从第 10 针开始。

设计要点：

- **独立 GPIO 位操作**：不复用屏幕 SPI，避免总线仲裁、读时序和 CS 冲突；触摸读取约 250µs/次，15ms 轮询，足够点按和滑动。
- **4 点校准**：屏幕显示 4 个十字，依次点击；用最小二乘拟合仿射变换：
  `screen_x = a*raw_x + b*raw_y + c`，`screen_y = d*raw_x + e*raw_y + f`。
- **NVS 保存**：校准系数存 `aeris/tcal`；换屏幕/重新组装才需要重校。
- **失败保护**：拟合残差 >45px 判失败；短按外接按键重试，长按跳过。
- **触摸交互**：左右滑动 >55px 且纵向 <45px 判为切页；点页码跳页；点左上状态点刷新；长按状态点重新校准。
- **可替换驱动**：`touch.cpp` 只暴露 `begin/loop/read/consumeSwipe/startCalibration`，以后换 FT6236/CST816S 只需替换读取层，`ui.cpp` 不动。

![XPT2046 触摸接线](wiring_touch_触摸图.png)

### 4.8 接线图

全部模块一页图：

![全部接线图](wiring_all_全部接线.png)

分模块详图：[屏幕/SHT31](wiring_接线图.png)、[XPT2046 触摸](wiring_touch_触摸图.png)。完整逐线表在 [BOM_采购清单.xlsx](BOM_采购清单.xlsx) 的“接线表”页。

---

## 5. 结构与装配

### 5.1 外壳参数

参数化模型：[hardware/enclosure.scad](../hardware/enclosure.scad)

| 前框 | 后壳 |
|---|---|
| ![](../hardware/enclosure_front.png) | ![](../hardware/enclosure_back_iso.png) |

| 参数 | 默认值 | 说明 |
|---|---:|---|
| 外形 | 92 × 72 × 32 mm | 横屏桌面时钟 |
| 前框 | 4 mm | 屏幕窗口 60 × 46 mm |
| 壁厚 | 2.4 mm | PETG 打印 |
| 屏幕 PCB | 69.2 × 50 × 1.6 mm | 常见 2.8 寸模块，横放 |
| 显示 shelf 开口 | 62 × 46 mm | 托住 PCB 四边 |
| 主板 cradle | 27 × 53 mm | ESP32-S3 开发板 |
| 螺丝 | 4 × M2.5 | 前框 → 热熔铜螺母 |
| USB 口 | 14 × 8 mm | 底部出线 |
| 按键孔 | 6.2 mm | 顶部，配 6mm 帽 |
| 通风 | 底部 5 条 + 侧面 2 条 | SHT31 进风 |

> 不同厂家的 2.8 寸模块 PCB 尺寸可能相差 1–2mm。**打印前先用卡尺量实际模块**，改 `disp_w`/`disp_h`/`win_w`/`win_h` 后再切片。
>
> **触摸版**：触摸玻璃会让模块正面再厚 1.5–2.5mm。默认 `bezel_t=4` 是按无触摸模块留的；装触摸版时把 `bezel_t` 加到 6、recess 深度改成 3.0–4.0mm，或用泡棉垫高，不要硬压触摸玻璃。

### 5.2 打印建议

- 材料：PETG（哑光黑）或 ABS；PLA 在夏季车内/窗边可能变形。
- 层高 0.2mm，3 圈壁，20% 填充。
- 前框：正面朝下打印，无需支撑。
- 后壳：背板朝下（绕 X 轴旋转 180°），内部显示 shelf 需要树状支撑；打印后清理支撑。
- 热熔铜螺母：烙铁 250–280°C，压入前框四个 boss，保持垂直。
- 屏幕与前框之间贴 1mm 泡棉双面胶，防尘、缓冲。

### 5.3 装配步骤

1. 打印前框、后壳；压入 4 个 M2.5 热熔铜螺母。
2. 在洞洞板上焊屏幕排母、SHT31 排母、触摸排母、按键、470µF 与 100nF。
3. 用万用表确认 5Vin–GND、3.3V–GND 不短路。
4. 先只给开发板上电，确认 3.3V/5Vin 正常；再插屏幕和传感器。
5. 烧录固件，完成 4 点触摸校准，确认点屏、触摸、WiFi、时间、天气都正常。
6. 用泡棉胶把 SHT31 固定在后壳底部 shelf，靠近通风槽，远离主板。
7. 用泡棉/双面胶把开发板固定在背板 cradle 内，USB 口对准底部开孔。
8. 屏幕放入前框，贴泡棉，扣到后壳上；先不要拧紧，通电确认无短路。
9. 四颗 M2.5 螺丝对角逐步拧紧；装按键帽；底部贴橡胶脚垫。
10. 连续运行 24 小时，观察温度读数和是否重启。

### 5.4 没有 3D 打印机

- 嘉立创/淘宝找 PETG 打印服务，上传 STL 或 SCAD 导出的 STL。
- 或使用 3mm 亚克力板 + M2.5 铜柱做“三明治”外壳：
  - 前板开 60×46 窗口；
  - 中层用 4 根 30mm 铜柱；
  - 后板开 USB/通风孔。
- BOM 中已列出亚克力面板选项。

---

## 6. 软件设计

### 6.1 任务划分

| 执行体 | 核心 | 栈 | 职责 |
|---|---|---:|---|
| Arduino `loop()` | 1 | 8KB | LVGL tick/handler、触摸轮询、按键、传感器、UI 快照 |
| `weather` FreeRTOS task | 0 | 20KB | WiFi 状态机、NTP、HTTPS、JSON 解析 |

网络任务不直接操作 LVGL；它只更新受互斥锁保护的数据结构，主循环用 `snapshot()` 取副本后更新 UI。这样 HTTPS 握手 1–3 秒时，秒针和动画仍然流畅。

### 6.2 网络状态机

```text
BOOT
  │
  ├─ 未配置 WiFi ──► 常驻提示 "请修改 config.h"
  │
  ▼
WIFI_CONNECTING ──失败/断开──► 每 20s 重连
  │
  ▼
WIFI_CONNECTED
  │
  ├─ NTP 每 30s 重试，成功后每 6h 再同步
  │
  ▼
WEATHER_FETCH
  │
  ├─ 成功：更新 WeatherData，状态点绿
  ├─ 失败：保留旧数据，状态点黄，60s 后重试
  │
  ▼
每 15 分钟刷新；长按强制刷新
```

### 6.3 UI 与触摸

三个 LVGL screen，用 `lv_scr_load_anim(..., MOVE_LEFT/MOVE_RIGHT, 180ms)` 切换：

1. **主界面**
   - 左上状态点 + 城市；
   - 右上日期/星期；
   - 大号时间 + 秒 + 秒进度条；
   - 天气图标 + 当前温度 + 天气现象；
   - 体感/湿度/风速；
   - 最高/最低；
   - 室内温湿度 + 天气更新时间；
   - 底部三个页码点。

2. **未来三天**
   - 表头：日期 / 天气 / 降水 / 高低温；
   - 三张卡片：今天/明天/后天，天气图标、现象、降水概率、最高/最低。

3. **设备状态**
   - 室内温度、室内湿度；
   - WiFi 信号、IP；
   - 天气在线状态；
   - 可用内存；
   - 操作提示 / 错误信息。

触摸事件分两层：

| 层 | 实现 | 用途 |
|---|---|---|
| 原生点按 | `TouchService::read()` 注册为 LVGL pointer indev | 点页码、点状态点、长按状态点 |
| 手势 | `TouchService::consumeSwipe()` 在主循环读取 | 左右滑动切页，不依赖具体对象 |

- 点按页码：底部 3 个 5px 点设置了 8px 扩展点击区，点中直接 `ui_goto_page()`。
- 点状态点：左上 7px 点设置 10px 扩展点击区，点按刷新天气，长按进入校准。
- 滑动判定：横向位移 >55px 且纵向 <45px；左滑下一页，右滑上一页。
- 校准页独立于三页 UI：`ui_show_calibration()` 画 4 个十字；`touch.loop()` 读取原始坐标，不经过 LVGL，避免校准点击误触 UI。

### 6.4 触摸校准

```text
上电 / 长按状态点 / 按住外接按键上电
        │
        ▼
  显示 4 个十字，等待点击
        │ 每次按下记录 raw(x,y)，释放后进入下一个
        ▼
  最小二乘拟合 6 个系数
        │
        ├─ 残差 >45px ──► 失败：短按外接键重试，长按跳过
        ▼
  写入 NVS "aeris/tcal"
        │
        ▼
  切回主界面，LVGL 坐标映射生效
```

- 坐标映射：`screen = A * raw + B`，可同时处理旋转、镜像、XY 交换。
- 校准数据只存 NVS；重新烧录固件但保留 NVS 时不会丢失。
- 上电时按住外接按键（GPIO6）会强制进入校准；校准页长按外接按键可跳过。**这不是开发板上的 BOOT 键**，板载 BOOT 只用于烧录。
- 这版触摸排针没有 VCC/GND；触摸芯片由屏幕模块供电。T_IRQ 不接时把 `TOUCH_USE_IRQ` 改 0，驱动改为轮询。

### 6.5 天气 API

请求（示例，杭州）——一次拿全三组数据：

```text
https://api.open-meteo.com/v1/forecast
  ?latitude=30.2741&longitude=120.1551
  &current=temperature_2m,relative_humidity_2m,apparent_temperature,
           is_day,precipitation,weather_code,cloud_cover,pressure_msl,
           wind_speed_10m,wind_direction_10m,wind_gusts_10m,uv_index,
           visibility,dew_point_2m
  &hourly=temperature_2m,weather_code,precipitation_probability,
          wind_speed_10m,uv_index,is_day
  &daily=weather_code,temperature_2m_max,temperature_2m_min,
         sunrise,sunset,uv_index_max,precipitation_sum,
         precipitation_probability_max,wind_speed_10m_max,wind_gusts_10m_max
  &timezone=Asia%2FShanghai&forecast_days=15&forecast_hours=24
  &wind_speed_unit=ms
```

- `forecast_days` 上限 16，这里取 15 天。
- `forecast_hours` 让 `hourly` 从**当前小时**开始，只返回 24 个点，
  报文约 5~8KB，对 ESP32 的堆很友好。
- `current` 支持 `uv_index` / `visibility` / `dew_point_2m`（不在 hourly 里取）。
- 逐日没有气压，气压取 `current.pressure_msl`。

WMO code → 中文/图标映射（节选）：

| code | 天气 | 图标 |
|---:|---|---|
| 0 | 晴 | 太阳 / 月亮 |
| 1–2 | 晴间多云 / 多云 | 太阳+云 |
| 3 | 阴 | 云 |
| 45/48 | 雾 | 云+横线 |
| 51/53/55 | 毛毛雨 | 云+短雨线 |
| 56/57/66/67 | 冻雨 | 云+雨线 |
| 61/63/65 | 小/中/大雨 | 云+雨线 |
| 71/73/75/77 | 小/中/大雪/米雪 | 云+雪花 |
| 80/81/82 | 阵雨/强阵雨/暴雨 | 云+雨线 |
| 85/86 | 阵雪/强阵雪 | 云+雪花 |
| 95/96/99 | 雷阵雨/雷暴冰雹 | 云+闪电 |

### 6.5.1 预警（本地推导）

Open-Meteo 不提供官方预警，`deriveAlerts()` 按中央气象台公开的门限在本地推导，
按蓝 → 黄 → 橙 → 红排序取前 3 条，主界面用彩色条显示：

| 类型 | 门限 | 等级 |
|---|---|---|
| 高温 | 日最高 ≥35 / ≥37 / ≥40℃ | 黄 / 橙 / 红 |
| 寒潮 | 48h 内最低温降幅 ≥8 / ≥10 / ≥12℃ | 蓝 / 黄 / 橙 |
| 大风 | 阵风 ≥10.8 / ≥13.9 / ≥17.2 / ≥20.8 m/s | 蓝 / 黄 / 橙 / 红 |
| 暴雨 | 24h 累计 ≥50 / ≥100 / ≥250 mm | 蓝 / 黄 / 红 |
| 暴雪 / 道路结冰 / 大雾 | 对应 WMO code（75/86、56/57/66/67、45/48） | 黄 |
| 雷电 | 未来 3 天出现 95/96/99 | 黄 |
| 霜冻 / 低温 | 最低温 ≤0℃ / ≤-10℃ | 蓝 / 黄 |

> 这只是本地提示，**不是官方预警**。要接官方预警（如和风天气）
> 只需替换 `deriveAlerts()`，其余数据结构不变。

### 6.5.2 生活指数

`buildLifeIndices()` 用实况 + 预报计算 8 项，不额外消耗请求：
穿衣（按体感）、防晒（按紫外线峰值）、舒适度（THI 温湿指数）、
运动（降水/风/温度）、洗车（未来 2 天降水）、晾晒（湿度/云量/风）、
感冒（温差/湿度/降温幅度）、雨伞（降水概率）。

### 6.6 字体

- `ui_18.c`：18px、4bpp、GB2312 一级 3755 字 + ASCII + `° · — …` 等。
- `clock_64.c`：64px，数字、冒号和连字符；实际字高约 50px。
- `num_44.c`：44px，数字、`.`、`-`、`°`、`%`；实际字高约 35px。
- 生成脚本：`tools/gen_fonts.py`，依赖 `lv_font_conv`。
- 字体 C 文件约 3.9MB 源码，编译后固件 1.89MB；16MB Flash 足够。
- 改 UI 文案后运行：

```bash
python tools/check_glyphs.py
```

它会扫描 `src/*.cpp`、`src/*.h`、`config.h` 中的汉字，确认都在 `ui_18.c` 里。

### 6.7 分区表

```text
nvs       20KB
otadata    8KB
app0       4MB   ← 当前固件 1.89MB
app1       4MB   ← OTA 预留
spiffs     7.9MB ← 当前未使用
```

`partitions.csv`（Arduino IDE）与 `partitions_16MB.csv`（PlatformIO）内容一致。Arduino IDE 选择 `Partition Scheme: Custom` 时会使用 sketch 根目录的 `partitions.csv`。

### 6.8 内存

编译结果（Arduino-ESP32 3.3.11）：

```text
Flash:  1,930,271 bytes (11% of 16MB)
RAM:    79,364 bytes (24%) static
         248,316 bytes free for stack/heap
```

- LVGL 池 384KB 位于 PSRAM（`LV_MEM_POOL_ALLOC(ps_malloc)`）、双 12.8KB 绘制缓冲、WiFi/TLS 动态堆；
- 8MB PSRAM 目前未显式使用；如后续加大图/历史曲线，可把 LVGL 池或图片移入 PSRAM（`LV_MEM_CUSTOM`）；
- 24KB 网络任务栈 + 8KB loop 栈，剩余内部 RAM 足够；启动日志会打印 LVGL 池占用。

---

### 6.9 桌面外壳与手势

`shell.cpp` 把原来的 6 页天气变成“天气应用”，外面套一层桌面外壳：

| 区域 | 入口 | 内容 |
|---|---|---|
| 控制中心 | 顶部 60px 内向下滑 | WiFi / 蓝牙开关、亮度、音量、音乐占位、天气/应用/设置入口 |
| 应用中心 | 左缘 40px 内向右滑 | 天气 / 设置 / 硬件监控 / 关于 |
| 设置 | 应用中心 → 设置 | WiFi 扫描 + 屏幕键盘、蓝牙开关、亮度 / 音量、重新定位、版本与内存 |

- 手势路由：`main.cpp` 把 `TouchService::Swipe`（新增上下方向与起点坐标）交给
  `shell_handle_swipe()`；只有外壳返回 false 时才轮到天气翻页，
  这样“列表上下拖动”不会被误判成切页。
- 控制中心和密码浮层都建在 `lv_layer_top()` 上，不改动底层屏幕，关闭即隐藏。
- 设置存 NVS（namespace `aeris`）；WiFi 凭据变化后，网络任务比对
  `settings::revision()` 自动重连，不需要重启。
- UART0 调试命令（`UART_DEBUG_LOG=1` 时）：`w a s h b c n k x`，
  可以在不摸屏的情况下逐页自测（本项目就是用它验证所有页面不崩）。

### 6.10 IP 自动定位

- 开机联网后请求
  `http://ip-api.com/json/?lang=zh-CN&fields=status,city,regionName,lat,lon,timezone,offset`。
- 结果（经纬度 / 城市 / IANA 时区 / UTC 偏移）存 NVS（namespace `geo`），
  之后开机直接用缓存，不再请求。
- Open-Meteo 的 `timezone` 用定位返回的时区（`/` 编码成 `%2F`）；
  本地时间用偏移生成 POSIX `TZ`（如 `LOC-8`），让时钟和天气的“今天”一致。
- 失败重试间隔 5 分钟；设置页「重新定位」清缓存后重拉。
- 关闭：`config.h` 里 `WEATHER_AUTO_LOCATE 0`，改用固定坐标，不产生任何定位请求。

### 6.11 BLE 硬件监控

时钟作为 BLE GATT 服务端，电脑作为客户端主动写数据（无需配对，Windows/macOS 直接连接）：

```text
Service  4fafc201-1fb5-459e-8fcc-c5c9c331914b
Data     beb5483e-36e1-4688-b7f5-ea07361b26a8   WRITE / WRITE_NR
```

- 电脑每秒写入一段 JSON：
  `{"cpu":12.3,"gpu":45,"gmem":2048,"gtotal":8192,"ram":63.2,"disk":72,"up":1.2,"down":8.4,"gtemp":55,"pc":"DESKTOP"}`
- 时钟在 `hwmon.cpp` 的 `onWrite` 里用 ArduinoJson 解析，写入受临界区保护的快照；
  UI 每 0.9 秒读一次，超过 10 秒没有新数据就判定为断开并显示 `--`。
- 蓝牙开关变化时调用 `BLEDevice::init()` / `deinit(true)`，可以运行时开关；
  断开连接后自动重新广播，等电脑重连。
- 电脑端：`pc/aeris_gui.py` 用 tkinter 做图形界面（暗色卡片、实时数值与进度条、
  壁纸选择/发送），`pc/hwmon_ble.py` 提供采集与传图的 CLI 逻辑；
  两者用 PyInstaller 打成**同一个** `AERIS-Monitor.exe`：无参数启动 GUI，带参数走 CLI。
- GUI 的 BLE 逻辑跑在独立线程的 asyncio 事件循环里，UI 线程只通过队列接收数据刷新，
  避免 tkinter 跨线程调用；启动即自动扫描连接，断线自动重连。

### 6.12 自定义壁纸

- 5 个渐变预设由代码生成（320×240 RGB565，直接写 PSRAM 缓冲），不占 Flash 空间。
- 电脑传图：PC 用 Pillow 按比例裁剪缩放到 320×240 → RGB565（153,600 字节）→ BLE 分片。
  分片走**无响应写**（240 字节/片，20ms 节奏），提交前 PC 回读已收字节数校验；
  实测约 25 秒传完，比带响应写快 8 倍以上。
- 设备端：第二块 PSRAM 缓冲接收 → commit 时擦写 SPIFFS 分区裸区
  （偏移 0，8 字节头 + 153,600 字节数据）→ 通知 UI 重绘。不用文件系统，开机无格式化开销。
- 显示：lv_img + LV_IMG_CF_TRUE_COLOR 直接指向 PSRAM 缓冲，主界面和应用中心各挂一层，
  上面覆盖 50% 黑色蒙版；切换壁纸只做 lv_obj_invalidate()，不额外分配内存。

### 6.13 动态壁纸

- 格式取舍：ESP32-S3 没有 JPEG 硬解，MJPEG/GIF 每帧解码 50~100ms，会拖垮 LVGL；
  原始 RGB565 每帧 150KB，7.9MB 分区只够 50 帧。折中选 **8bpp 索引 + 256 色全局调色板（AWF）**：
  每帧 76.8KB，播放只需一次查表展开（76,800 次查表 ≈1ms），体积减半、解码几乎免费。
- AWF 布局：`magic 'AWF1' + w/h + fps + frames + palette[256] + 连续 8bpp 帧`，
  放在数据分区 0x28000 之后（前 160KB 给静态壁纸），最多 30 帧。
- 播放：`wallpaper::tick()` 每帧从 flash 读一帧到 PSRAM 索引缓冲 → 查表展开到 RGB565
  显示缓冲 → 失效壁纸图层；乒乓播放（正反向）让短序列循环更自然。实测 8fps 稳定，
  堆与 LVGL 池无增长。
- 内置程序化动画（极光 / 星空 / 流云 / 呼吸）：零存储，每帧只用查表与行填充生成，
  是最省资源的方案，适合常驻。
- PC 端：`imageio + imageio-ffmpeg` 解码 MP4（内置 ffmpeg 静态二进制），
  均匀采样 ≤30 帧、拼图量化出全局调色板、逐帧 `quantize(palette=...)` 得索引，
  再用 0x10 / 0x13 / 0x11 / 0x12 四个操作码分片上传并回读校验。

### 6.14 屏幕截图（电脑抓图）

- 设备没有整屏 framebuffer（LVGL 分块刷屏），抓屏办法：临时打开 flush 回调里的拷贝开关，
  把每块像素同时写进 PSRAM 的 320×240 缓冲，再整屏失效并 `lv_refr_now()` 强制重绘一次，
  拼出完整一屏。
- 编码：RLE（3 字节记录 = RGB565 颜色 + 1 字节重复次数）；压不小就直接发原始 RGB565，
  头里带格式标记。界面纯色多时压缩率很高。
- 传输：新增特征 `…26aa`（READ + NOTIFY）。先发 16 字节头（`SHT1` + 宽 + 高 + 格式 + 长度），
  再按 244 字节 / 4ms 推送；电脑端订阅通知、收齐后解码成 PNG。
- 线程：抓屏必须在主循环执行（LVGL 非线程安全），BLE 回调里只置标志位；早期在回调里直接抓屏
  触发过 LoadProhibited 崩溃。
- 实测：320×240、照片壁纸 + 预警条 → RLE 104KB → 约 19 秒传完；纯色界面更小更快。
- 电脑端收到后写 PNG，并用 Win32 `CF_DIB` 直接写入剪贴板（ctypes 实现，不引第三方库），
  打包成单文件时同样可用。

## 7. 测试计划

> 代码已编译通过，字体/CRC/API 做了离线检查；**实机功能需要按下面清单验证**。

| # | 测试 | 方法 | 通过标准 |
|---:|---|---|---|
| T1 | 点屏 | 烧录后观察 | 无花屏/白屏，320×240 方向正确 |
| T2 | 颜色 | 显示纯红/绿/蓝测试图 | 颜色不反相；反相则 `LCD_INVERT=1` |
| T3 | I2C | 串口看 `SHT31 found` | 地址 0x44，温湿度合理 |
| T4 | WiFi | 串口看 IP/RSSI | 2.4GHz 连接成功，断网 20s 内重连 |
| T5 | NTP | 看时间 | 与手机时间误差 <2s；断电重启后再次同步 |
| T6 | 天气 | 看主界面/串口 | 实况、逐小时、15 日预报与 Open-Meteo 网页一致；预警条与生活指数正常出现 |
| T7 | 触摸校准 | 首次上电点 4 个十字 | 4 点都变绿，自动进主界面；断电重启不重复校准 |
| T8 | 触摸交互 | 滑动、点页码、点/长按状态点 | 滑动切页；页码跳页；点状态点刷新；长按进入校准 |
| T9 | 按键 | 短按/长按 | 短按切页；长按刷新且不切页 |
| T10 | 传感器 | 对比温湿度计 | 温度偏差 <1°C，湿度 <5%RH（校准后） |
| T11 | 24h 烤机 | 连续运行 | 不重启、不花屏、内存不持续下降 |
| T12 | 外壳 | 装配 | 屏幕不偏、触摸可点、按键可触发、USB 可插拔、传感器通风 |
| T13 | 长列表 | 触摸上下拖动逐小时 / 15 日页 | 能滚到最后一行，切页不误触发 |

串口日志关键字：

```text
[wifi] connected, ip=... rssi=...
[ntp] time synced: ...
[weather] 20.8 C, code=3, days=15, hours=24, alerts=0, life=8, free heap=...
[alert] 暴雨黄色预警 (level=1)
[life] 穿衣: 长袖
[sensor] SHT31 found at 0x44
[ui] 6 pages, lvgl mem free=... B
[ui] page -> 1
```

---

## 8. 已知限制与风险

1. **未做实机长时间测试**：代码在 Arduino-ESP32 3.3.11 下编译通过，API/字体/CRC 做了离线验证；实机需按第 7 节测试。
2. **TLS 不校验证书**：`setInsecure()` 只用于公开天气数据。若要严格安全，改 `setCACert()` 并内置根证书；代价是证书轮换时需更新固件。
3. **无 RTC**：断电后依赖 NTP；没有 WiFi 时时间会回到 1970。需要断电走时可加 DS3231/PCF8563。
4. **仅 2.4GHz WiFi**：ESP32-S3 不支持 5GHz；校园网/公司网可能需要网页认证，本机不处理。
5. **字体为子集**：只含 GB2312 一级常用字；生僻城市名会缺字，需要重新生成字体。
6. **背光固定**：LED 直接接 3.3V，没有自动调光；夜间觉得亮可换低亮度背光或加 MOSFET 调光。
7. **屏幕批次差异**：引脚顺序、是否需要反相、SPI 最高频率都可能不同；以实物丝印和实测为准。
8. **SHT31 热偏置**：开发板和稳压器发热会让温度高 0.5–2°C；结构上远离热源，软件可加偏移。
9. **Open-Meteo 条款**：免费非商用；商用需确认许可和署名要求。
10. **电阻触摸的限制**：XPT2046 是单点、需校准；戴厚手套/湿手效果差，不能做多点缩放。要更好的手感可换 FT6236/CST816S 电容屏，驱动层可替换。
11. **触摸校准依赖 NVS**：擦除整个 Flash 或 `erase_flash` 后需要重新校准；校准数据在 `aeris/tcal`。
12. **外壳未实机打印验证**：`enclosure.scad` 是按常见 2.8 寸模块尺寸建的参数化模型，打印前务必量实物；内部 shelf 需要支撑。

---

## 9. 成本

| 项目 | 金额 |
|---|---:|
| 必选物料（不含已有开发板） | ¥96.50 |
| 可选：3D 打印外壳 + 亚克力面板 | ¥30.00 |
| **合计（含可选，不含已有开发板）** | **¥126.50** |
| 若新购 ESP32-S3-N16R8 | 约 +¥45 → **¥171.50** |

明细与购买关键词见 [BOM_采购清单.xlsx](BOM_采购清单.xlsx)。

---

## 10. 后续升级

1. **RTC**：DS3231（3.3V，I2C 0x68）做断电走时；NTP 可用时校准 RTC。
2. **自动亮度**：BH1750（0x23）+ 背光 MOSFET/PWM；夜间降到 10%。
3. **电容触摸**：换 FT6236/CST816S 面板，免校准、多点触控；替换 `touch.cpp` 读取层即可。
4. **OTA**：分区表已留双 4MB 槽；加 ArduinoOTA 或 HTTPS OTA。
5. **外壳**：加 12° 后仰底座、可拆后盖、传感器独立风道。
6. **数据**：加日出/日落、紫外线、空气质量（Open-Meteo Air Quality API）。

---

## 11. 参考资料

- Open-Meteo 文档：<https://open-meteo.com/en/docs>
- Open-Meteo Geocoding：<https://open-meteo.com/en/docs/geocoding-api>
- Arduino-ESP32：<https://docs.espressif.com/projects/arduino-esp32/>
- LVGL 8.4：<https://docs.lvgl.io/8.4/>
- Arduino_GFX：<https://github.com/moononournation/Arduino_GFX>
- SHT31 数据手册：Sensirion SHT3x-DIS
- XPT2046 数据手册：XPTEK XPT2046（TI ADS7846 兼容）
- Noto Sans SC：SIL Open Font License
