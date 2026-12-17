# AERIS 监控 · Rust 版（v3.0）

用 **Rust + egui** 重写的电脑端程序，替代原来的 Python/tkinter 版本：

- **单文件 5.4 MB**（原 Python 打包版 70 MB），启动即用，无运行时依赖
- **Fluent 2 风格**：深/浅色、8dp 圆角卡片、Fluent 开关、强调色、Segoe UI Variable 字体
- **后台常驻**：系统托盘图标 + 右键菜单（显示主界面 / 暂停推送 / 退出）、关闭窗口最小化到托盘、
  开机自启（写 `HKCU\...\Run`，带 `--startup` 静默启动）
- **磁盘指标改为读写速率**（MB/s），不再是空间占用；时钟的「硬件监控」页同步修改
- 壁纸：静态图（→320×240 RGB565）与 **MP4 动态壁纸**（→8bpp 索引帧序列 AWF）都能直接发送
- 指标采样跑在独立线程，**未连接时界面也照常刷新**

## 构建

工具链是 `x86_64-pc-windows-gnu`，链接需要 mingw-w64 的 binutils：

```powershell
# 一次性：安装 WinLibs（提供 gcc/as/dlltool）
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT

# 把 mingw bin 加入 PATH 后编译
$bin = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs*" -Recurse -Filter dlltool.exe | Select-Object -First 1).DirectoryName
$env:PATH = "$bin;$env:PATH"
cargo build --release        # 产物：target\release\aeris-monitor.exe
```

> 用 MSVC 工具链（`x86_64-pc-windows-msvc`）则不需要 mingw，但需安装 VS Build Tools。

## 运行

```powershell
aeris-monitor.exe                 # 图形界面
aeris-monitor.exe --page settings # 直接打开某一页：monitor/wall/shot/settings
aeris-monitor.exe --startup       # 静默启动（开机自启用，最小化到托盘）
```

## 实现要点

| 功能 | 说明 |
|---|---|
| 指标 | `sysinfo` 采 CPU/内存/网络；`PDH` 计数器读 `\PhysicalDisk(_Total)\Disk Read/Write Bytes/sec`；`nvidia-smi` 采 GPU |
| BLE | `btleplug` + tokio 后台线程；协议与 Python 版一致（DATA 写 JSON / WALL 传图 / SHOT 通知） |
| 托盘 | `tray-icon`，主线程创建，`logic()` 里轮询菜单事件 |
| 开机自启 | `winreg` 写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` |
| 中文字体 | 自动加载 `msyh.ttc`（回退 `simhei.ttf`）+ `SegUIVar.ttf` |

## MP4 动态壁纸

壁纸页下半部分「动态壁纸（MP4）」：选视频 → 调帧数（2~30）→「发送动画」。

- 解码：调用 **ffmpeg 子进程**输出 rawvideo（不引入 ffmpeg 开发库）
- 量化：RGB555 直方图取前 256 色 + 32768→256 查表，纯 Rust，毫秒级
- 上传：AWF 协议 `0x10 begin → 0x13 调色板 → 0x11 帧数据 → 0x12 commit`，完成后回读校验
- ffmpeg 查找顺序：程序目录 `ffmpeg.exe` → PATH → imageio-ffmpeg 自带二进制
- 实测：8 帧 8fps（614,400 字节）约 75 秒传完并校验通过

命令行也能用：

```powershell
aeris-monitor.exe --anim D:\videos\loop.mp4
```

## 排查

动画流程的每一步都会写入程序目录的 anim.log（ffmpeg 路径、解码帧数、校验结果）。
界面上如果停在某一步，先看这个文件；同时确认右上角是「已连接」——未连接时点发送会立即提示，
不会静默排队。

## 已知限制

- **截图接收尚未打通**：btleplug 在当前 WinRT 后端收不到 SHOT 特征的通知，
  界面会停在「抓屏中…」。截图请继续用 Python 版：`python pc/hwmon_ble.py --shot`。
  后续可改为轮询读取或换 `bluest` 后端解决。

## 排查

动画流程的每一步都会写入程序目录的 anim.log（ffmpeg 路径、解码帧数、上传校验结果）。
界面停在某一步时先看它；另外确认右上角是「已连接」——未连接时点发送会立刻提示，不会静默排队。
