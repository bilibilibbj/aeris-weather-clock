# AERIS 监控 · PC 端

`AERIS-Monitor.exe`（单文件，免安装 Python）同时提供**图形界面**和**命令行**两种用法。

## 图形界面（推荐）

1. 时钟开机 → 应用中心 → 设置，确认「蓝牙」为开启。
2. 双击 `dist/AERIS-Monitor.exe`，程序会自动搜索并连接 `AERIS-Clock`。
3. 界面实时显示本机 CPU / GPU / 内存 / 磁盘 / 网络，时钟同步显示同样数据。
4. 「壁纸」：点「选择图片」→ 自动裁剪缩放到 320×240 → 「发送到时钟」，约 25 秒完成并校验。

设备名可在右上角修改；启动即自动连接，断线自动重连。

## 命令行

```bat
AERIS-Monitor.exe                           :: 无参数 = 图形界面
AERIS-Monitor.exe --wallpaper D:\pic.jpg    :: 直接把图片发成时钟壁纸
AERIS-Monitor.exe --interval 0.5            :: 无界面模式，0.5 秒推送一次
AERIS-Monitor.exe --name My-Clock           :: 指定时钟蓝牙名
AERIS-Monitor.exe --shot                    :: 截屏，存到 pc/screenshots/
AERIS-Monitor.exe --shot D:\shots\clock.png :: 截屏到指定路径
```

## 从源码运行

```bat
install.bat          :: 安装 psutil / bleak / pillow
python aeris_gui.py  :: 图形界面
python hwmon_ble.py  :: 纯命令行采集
build_exe.bat        :: 重新打包 dist\AERIS-Monitor.exe
```

## 说明

- GPU 占用来自 `nvidia-smi`，只有 NVIDIA 显卡支持；其它显卡在时钟上显示 `--`。
- 时钟同一时间只接受一个 BLE 连接：图形界面和命令行不要同时开。
- 若时钟上一直 `--`，检查：时钟蓝牙是否开启、距离是否在 5 米内、设备名是否被改过。
- Windows Defender / 360 可能对未签名 exe 提示，选择「仍要运行」。

## 动态壁纸（MP4）

1. GUI 里点「选择图片」，直接选一个 **MP4**（或 GIF）。
2. 程序用内置 ffmpeg 解码，转成 8 位索引帧序列（AWF），显示帧数/帧率/进度。
3. 点「发送到时钟」，约 1~1.5 分钟传完并校验；时钟上「设置 → 壁纸」里会显示为「电脑动画」。

命令行等价用法：

```bat
AERIS-Monitor.exe --animate D:\videos\loop.mp4
AERIS-Monitor.exe --animate loop.mp4 --frames 8 --fps 8
```

说明：
- 帧数上限 30（设备端分区限制），默认 10 帧 10fps；帧越少上传越快。
- 格式选 8bpp 索引的原因：ESP32-S3 无 JPEG 硬解，MJPEG/GIF 解码太慢；
  AWF 播放只做一次查表，体积又是 RGB565 的一半。
- 想零等待可以用壁纸页内置的「极光 / 星空 / 流云 / 呼吸」动态预设（程序化生成，不占存储）。

## 截屏

点界面右下方的「**截屏到电脑**」：设备会把当前整屏编码后推给电脑，收到的图会显示在预览框，
并保存到 `screenshots/aeris_年月日_时分秒.png`，**同时复制到剪贴板**（直接 Ctrl+V 可用）。约 10~25 秒。

- 截图是 320×240 的整屏画面（含壁纸、预警条等）。
- 命令行 `--shot` 也会自动复制到剪贴板；用 `--shot 路径` 可指定保存位置。
- 传输中请保持连接；失败会提示重试（靠近电脑、不要同时跑别的客户端）。
