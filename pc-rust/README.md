# AERIS Monitor · 电脑端（Rust）

AERIS 天气时钟的 Windows 桌面端程序，**Rust + egui** 编写，单文件约 **5.6 MB**，无运行时依赖。
功能：BLE 硬件监控推送、实时监控页、壁纸与 MP4 动态壁纸传输、蓝牙截图、系统托盘常驻。

> 旧版 Python / tkinter 实现保留在 [`../pc/`](../pc/)，新功能以本目录为准。

## 功能

- **实时监控页（AIDA64 风格）**：单列密排，一屏可见系统 / CPU（实时频率、基频、每核心占用）/ GPU（占用、显存、温度）/ 温度与功耗 / 内存 / 磁盘读写 / 网络（总计 + 各网卡）/ 分区
- **推送到时钟（11 个独立开关）**：CPU 占用、CPU 频率、CPU 温度、CPU 功耗、GPU 占用、显存、GPU 温度/功耗、内存、磁盘读写、网络速率、运行时间/进程。关闭的项不写入 BLE JSON，时钟对应行整行隐藏
- **单位自适应**：磁盘与网络速率按量级显示 B/s、KB/s、MB/s、GB/s
- **壁纸**：静态图片（裁剪为 320×240 RGB565）与 MP4 动态壁纸（8bpp 索引帧 AWF，支持 2~30 帧）
- **蓝牙截图**：设备回传原始 RGB565，电脑端渲染预览、保存 PNG、复制到剪贴板，带实时进度条
- **Fluent 2 风格界面**：深 / 浅色主题、圆角卡片、Fluent 开关、Segoe UI Variable + 微软雅黑中文字体
- **后台常驻**：托盘图标（显示主界面 / 暂停推送 / 退出）、关闭窗口最小化到托盘、开机自启（`--startup`）
- 采样在独立线程，未连接时监控页也照常刷新

## 运行

从 [Releases](../../releases) 下载 `AERIS-Monitor.exe`，双击运行；或在源码目录构建后运行 `target\release\aeris-monitor.exe`。

```powershell
aeris-monitor.exe                        # 图形界面
aeris-monitor.exe --page shot            # 启动后直接打开某一页：monitor / wall / shot / settings
aeris-monitor.exe --startup              # 静默启动到托盘（供开机自启使用）
aeris-monitor.exe --capture-once         # 启动、连接后自动抓取一张时钟截图
aeris-monitor.exe --anim D:\videos\loop.mp4   # 命令行发送 MP4 动态壁纸
aeris-monitor.exe --notify-test 10       # 调试：只测试 BLE 通知通道
```

**使用步骤**：时钟「应用中心 → 设置 → 蓝牙」打开 → 运行本程序 → 右上角显示「已连接」→ 时钟打开「硬件监控」页。

## 实现要点

| 功能 | 说明 |
|---|---|
| 指标 | `sysinfo` 采 CPU / 内存 / 网络 / 进程；PDH `\PhysicalDisk(_Total)\Disk Read/Write Bytes/sec` 读磁盘速率 |
| CPU 实时频率 | PDH `\Processor Information(_Total)\Processor Frequency` |
| CPU 功耗 | PDH `\Energy Meter(RAPL_Package0_PKG)\Power`（RAPL，普通权限可读，单位 mW） |
| CPU 温度 | PDH `\Thermal Zone Information(*)\Temperature`（按数值范围判断 K×10 / ℃×10 / ℃；部分机器无此计数器） |
| GPU | `nvidia-smi --query-gpu=name,utilization.gpu,memory.used,memory.total,temperature.gpu,power.draw` |
| BLE | `btleplug` + tokio 后台线程：DATA 写 JSON、WALL 传图 / 协议控制、SHOT 读取截图分片 |
| 托盘 | `tray-icon`，主线程创建，`logic()` 中轮询菜单事件 |
| 开机自启 | `winreg` 写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 的 `AERIS-Monitor` 值 |
| 中文字体 | 自动加载 `msyh.ttc`（回退 `simhei.ttf`）+ `SegUIVar.ttf` |

### BLE 协议

- **DATA 特征**（服务 `4fafc201-1fb5-459e-8fcc-c5c9c331914b`，特征 `…26a8`，WRITE_NR）：每秒写一段**手写紧凑 JSON**（1 位小数），全开约 230 字节；设备 MTU 500、单包有效载荷 ≤244 字节，超长会被拒收故不做多余字段：

  `{"cpu":25.9,"mhz":2030,"ctemp":29.2,"cpower":56.0,"ram":72.7,"memu":23617,"memt":32461,"dread":0.00,"dwrite":3.50,"up":0.00,"down":0.00,"gpu":37.0,"gmem":1977,"gtotal":8188,"gtemp":52.4,"gpower":12.1,"uptime":19352,"procs":393}`

- **WALL 特征**（`…26a9`）：`0x01~0x03` 静态壁纸传输；`0x10~0x13` AWF 动画传输；`0x20 [raw]` 请求截图（`raw=1` 表示只发原始 RGB565）；`0x21 + u32 偏移` 设置截图读取偏移
- **SHOT 特征**（`…26aa`，READ）：偏移 `0xFFFFFFFF` 时返回 16 字节头 `SHT1` + w(u16) + h(u16) + fmt(u8) + rsv + size(u32) + rsv；其他偏移返回该偏移处 ≤244 字节分片

### 截图流程

1. 写 `0x20 0x01` 到 WALL 触发抓屏
2. 轮询读 SHOT，直到拿到 `SHT1` 头（320×240，fmt=0 原始 RGB565，size=153,600）
3. 循环：写 `0x21` + 当前偏移（无响应写）→ 读 SHOT 取分片 → 追加
4. 收齐后在电脑端解码 RGB565 并显示，进度每 1% 上报一次界面

整屏约 **45 秒**（瓶颈是 BLE 往返延迟）。设备不做 RLE 编码，无编码开销、画面无损。
进度与耗时写入程序目录 `shot.log`。

### MP4 动态壁纸

壁纸页「动态壁纸（MP4）」：选视频 → 调帧数（2~30）→「发送动画」。

- 解码：调用 **ffmpeg 子进程**输出 rawvideo（不引入 ffmpeg 开发库）
- 量化：RGB555 直方图取前 256 色 + 32768→256 查表，纯 Rust
- 上传：AWF 协议 `0x10 begin → 0x13 调色板 → 0x11 帧数据 → 0x12 commit`，完成后回读校验
- ffmpeg 查找顺序：程序目录 `ffmpeg.exe` → PATH → imageio-ffmpeg 自带二进制
- 实测：8 帧 8fps（614,400 字节）约 75 秒传完并校验通过

## 构建

工具链为 `x86_64-pc-windows-gnu`，链接需要 mingw-w64 的 binutils：

```powershell
# 一次性：安装 WinLibs（提供 gcc / as / dlltool）
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT

# 把 mingw bin 加入 PATH 后编译
$bin = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*" -Recurse -Filter dlltool.exe | Select-Object -First 1).DirectoryName
$env:PATH = "$bin;$env:PATH"
cargo build --release        # 产物：target\release\aeris-monitor.exe
```

> 使用 MSVC 工具链（`x86_64-pc-windows-msvc`）则不需要 mingw，但需安装 VS Build Tools。

## 源码结构

```
src/
├─ main.rs         界面（egui）、托盘、各页面、命令行参数、单实例状态
├─ ble.rs          BLE 会话、JSON 构建与推送、壁纸 / 动画 / 截图协议、截图 .log
├─ metrics.rs      指标采集（sysinfo、PDH、nvidia-smi）、格式化（字节 / 速率 / 运行时间）
├─ theme.rs        Fluent 2 调色板、字体、卡片 / 开关 / 进度条 / 按钮等控件
├─ video.rs        ffmpeg 查找、解码、采样与量化
└─ serial_shot.rs  备用：经 USB 串口的截图路径（当前截图默认走 BLE）
```

## 排查

- 每个模块的状态写入程序目录日志：`ble.log`（实际发送的 JSON；发送失败会记录 `[write err len=…]`）、`shot.log`（截图偏移读写与进度）、`anim.log`（动画每一步）、`notify_test.log`（通知通道测试）
- 界面右上角必须为「已连接」；未连接时发送类命令会立即提示，不会静默排队
- 硬件监控一直 `--`：确认时钟「设置 → 蓝牙」已打开、电脑端已连接；再看 `ble.log` 的 JSON 长度是否 ≤244

## 已知限制

- 截图约 45 秒；期间不要同时传壁纸 / 动画（共用同一 BLE 连接）
- 动态壁纸上传约 6KB/s（6 帧约 1 分钟）
- GPU 数据仅支持 NVIDIA（依赖 `nvidia-smi`）；CPU 温度与功耗依赖 PDH 计数器，部分机器不可用
- 仅在 Windows 10/11 上测试；BLE 依赖系统蓝牙栈
