#!/usr/bin/env python3
"""AERIS 硬件监控 - PC 端采集器

通过 BLE 把本机的 CPU / GPU / 内存 / 磁盘 / 网络占用推送到 AERIS 天气时钟。

用法：
    hwmon.exe                 # 自动搜索名为 AERIS-Clock 的设备
    hwmon.exe --name XXX      # 指定 BLE 名称（在时钟「设置 → 蓝牙」里改）
    hwmon.exe --interval 0.5  # 推送间隔（秒）
"""

from __future__ import annotations

import argparse
import asyncio
import json
import os
import platform
import shutil
import socket
import subprocess
import sys
import time

try:
    import psutil
except ImportError:
    print("[!] 缺少 psutil，请先运行 install.bat 或 pip install psutil")
    sys.exit(1)

try:
    from bleak import BleakClient, BleakScanner
except ImportError:
    print("[!] 缺少 bleak，请先运行 install.bat 或 pip install bleak")
    sys.exit(1)

SERVICE_UUID = "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
DATA_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26a8"
WALL_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26a9"
SHOT_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26aa"
SCREEN_W, SCREEN_H = 320, 240
AWF_MAX_FRAMES = 30

PC_NAME = socket.gethostname()[:12]


# ---------------------------------------------------------------- 硬件数据
_HAS_NVIDIA_SMI = shutil.which("nvidia-smi") is not None


def read_gpu():
    """返回 (使用率%, 显存已用MB, 显存总量MB, 温度°C)，读不到就返回 None。"""
    if not _HAS_NVIDIA_SMI:
        return None
    try:
        out = subprocess.run(
            [
                "nvidia-smi",
                "--query-gpu=utilization.gpu,memory.used,memory.total,temperature.gpu",
                "--format=csv,noheader,nounits",
            ],
            capture_output=True,
            text=True,
            timeout=2,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        line = out.stdout.strip().splitlines()[0]
        util, mem_used, mem_total, temp = [p.strip() for p in line.split(",")]
        return float(util), float(mem_used), float(mem_total), float(temp)
    except Exception:
        return None


def read_net(prev, cur, dt):
    """按两次采样的字节差算 MB/s。"""
    if prev is None or dt <= 0:
        return 0.0, 0.0
    up = (cur.bytes_sent - prev.bytes_sent) / dt / 1048576.0
    down = (cur.bytes_recv - prev.bytes_recv) / dt / 1048576.0
    return max(up, 0.0), max(down, 0.0)


# ---------------------------------------------------------------- BLE
async def find_device(name: str, timeout: float = 8.0):
    print(f"[*] 搜索 BLE 设备：{name} ...")
    devices = await BleakScanner.discover(timeout=timeout)
    for d in devices:
        if d.name and d.name.strip().lower() == name.strip().lower():
            print(f"[+] 找到 {d.name}  {d.address}")
            return d
    for d in devices:
        if d.name and name.strip().lower() in d.name.strip().lower():
            print(f"[+] 找到 {d.name}  {d.address}")
            return d
    print("[!] 没找到设备。确认时钟已开机、蓝牙开关打开、且离电脑足够近。")
    return None


def build_wall_payload(path: str) -> bytes:
    """把图片按比例裁剪并缩放到 320x240，转成 RGB565 小端字节流。"""
    try:
        from PIL import Image
    except ImportError:
        print("[!] 缺少 Pillow，请运行 install.bat 或 pip install pillow")
        raise SystemExit(1)

    im = Image.open(path).convert("RGB")
    scale = max(SCREEN_W / im.width, SCREEN_H / im.height)
    nw = max(SCREEN_W, int(im.width * scale + 0.5))
    nh = max(SCREEN_H, int(im.height * scale + 0.5))
    im = im.resize((nw, nh), Image.LANCZOS)
    left = (nw - SCREEN_W) // 2
    top = (nh - SCREEN_H) // 2
    im = im.crop((left, top, left + SCREEN_W, top + SCREEN_H))

    rgb = im.tobytes()
    out = bytearray(SCREEN_W * SCREEN_H * 2)
    for i in range(SCREEN_W * SCREEN_H):
        r, g, b = rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]
        v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        out[i * 2] = v & 0xFF
        out[i * 2 + 1] = (v >> 8) & 0xFF
    return bytes(out)


def decode_screenshot(data: bytes, width: int, height: int, fmt: int):
    """RGB565(或 RLE) -> PIL Image。"""
    from PIL import Image

    total = width * height
    rgb = bytearray(total * 3)

    def put(idx: int, v: int) -> None:
        o = idx * 3
        rgb[o] = ((v >> 11) & 0x1F) * 255 // 31
        rgb[o + 1] = ((v >> 5) & 0x3F) * 255 // 63
        rgb[o + 2] = (v & 0x1F) * 255 // 31

    if fmt == 1:  # RLE: 颜色(2) + 次数(1)
        pos = 0
        idx = 0
        n = len(data)
        while pos + 3 <= n and idx < total:
            v = data[pos] | (data[pos + 1] << 8)
            cnt = data[pos + 2]
            pos += 3
            for _ in range(cnt):
                if idx >= total:
                    break
                put(idx, v)
                idx += 1
    else:
        for i in range(min(total, len(data) // 2)):
            put(i, data[i * 2] | (data[i * 2 + 1] << 8))

    return Image.frombytes("RGB", (width, height), bytes(rgb))


async def capture_screen(client, timeout: float = 90.0, progress=None):
    """请求设备截屏，通过通知接收并解码为 PIL Image。"""
    import struct
    import time as _time

    state = {"header": None, "data": bytearray()}
    done = [False]

    def on_notify(_char, data: bytearray):
        raw = bytes(data)
        if state["header"] is None and len(raw) >= 16 and raw[:4] == b"SHT1":
            w, h = struct.unpack_from("<HH", raw, 4)
            fmt = raw[8]
            size = struct.unpack_from("<I", raw, 10)[0]
            state["header"] = {"w": w, "h": h, "fmt": fmt, "size": size}
            return
        state["data"].extend(raw)
        hdr = state["header"]
        if hdr and len(state["data"]) >= hdr["size"]:
            done[0] = True
            return
        if hdr and progress and hdr["size"]:
            progress(len(state["data"]) / hdr["size"])

    await client.start_notify(SHOT_UUID, on_notify)
    try:
        await client.write_gatt_char(WALL_UUID, bytes([0x20]), response=True)
        t0 = _time.time()
        while not done[0] and _time.time() - t0 < timeout:
            await asyncio.sleep(0.05)
    finally:
        try:
            await client.stop_notify(SHOT_UUID)
        except Exception:
            pass

    hdr = state["header"]
    if not hdr:
        raise RuntimeError("设备没有响应截屏请求")
    data = state["data"]
    if len(data) < hdr["size"]:
        raise RuntimeError(
            f"截图不完整：{len(data)}/{hdr['size']} 字节（靠近设备或重试一次）")
    return decode_screenshot(data[: hdr["size"]], hdr["w"], hdr["h"],
                             hdr["fmt"])


def screenshot_dir() -> str:
    """截图保存目录：打包后放在 exe 旁边，源码运行时放在脚本旁边。

    PyInstaller 单文件模式下 __file__ 指向临时解压目录，必须用 sys.executable，
    否则截图会写进临时目录、程序退出后消失。
    """
    if getattr(sys, "frozen", False):
        base = os.path.dirname(os.path.abspath(sys.executable))
    else:
        base = os.path.dirname(os.path.abspath(__file__))
    root = os.path.join(base, "screenshots")
    try:
        os.makedirs(root, exist_ok=True)
        if os.access(root, os.W_OK):
            return root
    except OSError:
        pass
    fallback = os.path.join(os.path.expanduser("~"), "Pictures", "AERIS截图")
    os.makedirs(fallback, exist_ok=True)
    return fallback


def deliver_screenshot(img, out_path: str | None = None):
    """保存 PNG 并复制到剪贴板（Windows）。返回 (路径, 是否已复制)。"""
    path = save_screenshot(img, out_path)
    copied = False
    if sys.platform == "win32":
        try:
            from clipboard_win import copy_image_to_clipboard

            copied = copy_image_to_clipboard(img)
        except Exception:
            copied = False
    return path, copied


def save_screenshot(img, out_path: str | None = None) -> str:
    import time as _time

    if out_path is None:
        root = screenshot_dir()
        out_path = os.path.join(
            root, "aeris_" + _time.strftime("%Y%m%d_%H%M%S") + ".png")
    else:
        parent = os.path.dirname(os.path.abspath(out_path))
        if parent:
            os.makedirs(parent, exist_ok=True)
    img.save(out_path)
    return out_path


async def shot_once(name: str, address: str | None, out_path: str | None):
    device = address
    if not device:
        found = await find_device(name)
        if found is None:
            return None
        device = found
    async with BleakClient(device, timeout=20) as client:
        img = await capture_screen(
            client, progress=lambda r: print(f"\r[*] 接收 {r * 100:3.0f}%",
                                             end="", flush=True))
        path, copied = deliver_screenshot(img, out_path)
        print(f"\n[+] 已保存：{path}  ({img.width}x{img.height})")
        print("[+] 已复制到剪贴板，可直接 Ctrl+V 粘贴" if copied
              else "[!] 剪贴板写入失败，但文件已保存")
        return path


def build_awf(source: str, fps: int = 10, max_frames: int = 10):
    """MP4/GIF -> AWF：8bpp 索引帧 + 256 色全局调色板。

    采样 max_frames 帧，均匀覆盖一段 max_frames/fps 秒的片段，循环播放。
    """
    import imageio
    from PIL import Image

    reader = imageio.get_reader(source)
    meta = reader.get_meta_data()
    src_fps = float(meta.get("fps") or 25.0)
    duration = float(meta.get("duration") or (max_frames / fps))
    window = min(duration, max_frames / fps)
    times = [window * i / max_frames for i in range(max_frames)]

    frames = []
    for tsec in times:
        idx = min(int(tsec * src_fps), max(0, int(duration * src_fps) - 1))
        try:
            arr = reader.get_data(idx)
        except Exception:
            break
        im = Image.fromarray(arr).convert("RGB")
        scale = max(SCREEN_W / im.width, SCREEN_H / im.height)
        nw = max(SCREEN_W, int(im.width * scale + 0.5))
        nh = max(SCREEN_H, int(im.height * scale + 0.5))
        im = im.resize((nw, nh), Image.LANCZOS)
        left = (nw - SCREEN_W) // 2
        top = (nh - SCREEN_H) // 2
        frames.append(im.crop((left, top, left + SCREEN_W, top + SCREEN_H)))
    reader.close()

    if not frames:
        raise SystemExit("[!] 没有读到视频帧")

    # 全局调色板：把所有帧缩略拼成一张图，量化出 256 色
    thumbs = [f.resize((64, 48)) for f in frames]
    sheet = Image.new("RGB", (64 * len(thumbs), 48))
    for i, th in enumerate(thumbs):
        sheet.paste(th, (i * 64, 0))
    pal_img = sheet.quantize(colors=256, method=Image.MEDIANCUT,
                             dither=Image.NONE)
    palette = pal_img.getpalette() or []
    palette += [0] * (768 - len(palette))

    pal_bytes = bytearray(512)
    for i in range(256):
        r, g, b = palette[i * 3], palette[i * 3 + 1], palette[i * 3 + 2]
        v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        pal_bytes[i * 2] = v & 0xFF
        pal_bytes[i * 2 + 1] = (v >> 8) & 0xFF

    indices = []
    for f in frames:
        q = f.quantize(palette=pal_img, dither=Image.FLOYDSTEINBERG)
        indices.append(q.tobytes())
    return indices, bytes(pal_bytes), len(indices), fps


async def send_animation(source: str, name: str, address: str | None,
                         fps: int = 10, frames: int = 10):
    frames = max(2, min(frames, AWF_MAX_FRAMES))
    indices, pal, count, fps = build_awf(source, fps, frames)
    total = sum(len(x) for x in indices)
    print(f"[*] {count} 帧 · {fps}fps · 每帧 {SCREEN_W}x{SCREEN_H} 8bpp")
    print(f"[*] 数据 {total} 字节，预计上传 {max(1, total // 6000)} 秒")

    device = address
    if not device:
        found = await find_device(name)
        if found is None:
            return
        device = found

    async with BleakClient(device, timeout=20) as client:
        mtu = getattr(client, "mtu_size", 23) or 23
        chunk = min(max(20, mtu - 3), 240)

        await client.write_gatt_char(
            WALL_UUID, bytes([0x10]) + count.to_bytes(2, "little") +
            bytes([fps]), response=True)
        for off in range(0, len(pal), chunk):
            await client.write_gatt_char(
                WALL_UUID, bytes([0x13]) + pal[off:off + chunk],
                response=True)
        await asyncio.sleep(3.0)  # 设备端要擦除分区

        sent = 0
        last_pct = -1
        for frame in indices:
            pos = 0
            while pos < len(frame):
                part = frame[pos:pos + chunk]
                await client.write_gatt_char(
                    WALL_UUID, bytes([0x11]) + part, response=False)
                pos += len(part)
                sent += len(part)
                pct = sent * 100 // total
                if pct != last_pct:
                    last_pct = pct
                    print(f"\r[*] 传输 {pct:3d}%  {sent}/{total}",
                          end="", flush=True)
                await asyncio.sleep(0.020)

        await asyncio.sleep(0.4)
        received = -1
        for _ in range(3):
            try:
                got = await client.read_gatt_char(WALL_UUID)
                if got and len(got) >= 4:
                    received = int.from_bytes(got[:4], "little")
                    break
            except Exception:
                pass
            await asyncio.sleep(0.25)

        if received != total:
            print(f"\n[!] 校验失败：设备收到 {received}/{total}，请重试")
            return

        await client.write_gatt_char(WALL_UUID, bytes([0x12]),
                                     response=True)
        print("\n[+] 动态壁纸已发送并校验")


async def send_wallpaper(path: str, name: str, address: str | None):
    payload = build_wall_payload(path)
    total = len(payload)
    print(f"[*] 已缩放为 {SCREEN_W}x{SCREEN_H}，共 {total} 字节")

    device = address
    if not device:
        found = await find_device(name)
        if found is None:
            return
        device = found

    async with BleakClient(device, timeout=20) as client:
        mtu = getattr(client, "mtu_size", 23) or 23
        # 窗口 10 实测：240 字节 + 20ms 节奏稳定；包太大或太快都会丢
        chunk = min(max(20, mtu - 3), 240)
        print(f"[+] 已连接，MTU={mtu}，分片 {chunk} 字节")

        header = bytes([0x01]) + total.to_bytes(4, "little") + \
            SCREEN_W.to_bytes(2, "little") + SCREEN_H.to_bytes(2, "little")
        await client.write_gatt_char(WALL_UUID, header, response=True)

        sent = 0
        last_pct = -1
        while sent < total:
            part = payload[sent:sent + chunk]
            await client.write_gatt_char(WALL_UUID, bytes([0x02]) + part,
                                         response=False)
            sent += len(part)
            pct = sent * 100 // total
            if pct != last_pct:
                last_pct = pct
                print(f"\r[*] 传输 {pct:3d}%  {sent}/{total}", end="", flush=True)
            await asyncio.sleep(0.020)

        await asyncio.sleep(0.35)  # 等设备把队列处理完

        # 回读已接收字节数（最多重试 3 次），确认完整后再提交
        received = -1
        for _ in range(3):
            try:
                got = await client.read_gatt_char(WALL_UUID)
                if got and len(got) >= 4:
                    received = int.from_bytes(got[:4], "little")
                    break
            except Exception:
                pass
            await asyncio.sleep(0.25)

        if received != total:
            print(f"\n[!] 校验失败：设备收到 {received}/{total} 字节，请重试")
            return

        await client.write_gatt_char(WALL_UUID, bytes([0x03]), response=True)
        print("\n[+] 已发送并校验通过，时钟上会显示「已接收」")


async def run(name: str, interval: float, address: str | None):
    psutil.cpu_percent(interval=None)
    net_last = psutil.net_io_counters()
    net_last_ts = time.time()

    while True:
        device = None
        if address:
            device = address
        else:
            found = await find_device(name)
            if found is None:
                await asyncio.sleep(5)
                continue
            device = found

        try:
            async with BleakClient(device, timeout=15) as client:
                if not client.is_connected:
                    raise RuntimeError("连接失败")
                print(f"[+] 已连接，开始推送（间隔 {interval}s），Ctrl+C 退出")

                while client.is_connected:
                    now = time.time()
                    counters = psutil.net_io_counters()
                    up, down = read_net(net_last, counters,
                                        max(now - net_last_ts, 0.2))
                    net_last = counters
                    net_last_ts = now

                    cpu = psutil.cpu_percent(interval=None)
                    ram = psutil.virtual_memory().percent
                    disk = psutil.disk_usage(os.environ.get("SystemDrive", "C:") + "\\").percent
                    gpu = read_gpu()

                    data = {
                        "cpu": round(cpu, 1),
                        "ram": round(ram, 1),
                        "disk": round(disk, 1),
                        "up": round(up, 2),
                        "down": round(down, 2),
                        "pc": PC_NAME,
                    }
                    if gpu:
                        data["gpu"], data["gmem"], data["gtotal"], data["gtemp"] = gpu

                    await client.write_gatt_char(
                        DATA_UUID, json.dumps(data).encode(), response=False
                    )

                    gpu_txt = f"{gpu[0]:.0f}%" if gpu else "--"
                    print(
                        f"\r[{time.strftime('%H:%M:%S')}] CPU {cpu:4.0f}%  "
                        f"GPU {gpu_txt:>4}  RAM {ram:4.0f}%  DISK {disk:4.0f}%  "
                        f"NET ↓{down:5.1f} ↑{up:4.1f} MB/s   ",
                        end="",
                        flush=True,
                    )
                    await asyncio.sleep(interval)
        except KeyboardInterrupt:
            raise
        except Exception as exc:
            print(f"\n[!] 连接断开：{exc}；3 秒后重试")
            await asyncio.sleep(3)


def main():
    parser = argparse.ArgumentParser(description="AERIS 硬件监控 BLE 采集器")
    parser.add_argument("--name", default="AERIS-Clock", help="时钟的 BLE 名称")
    parser.add_argument("--interval", type=float, default=1.0, help="推送间隔（秒）")
    parser.add_argument("--address", default=None, help="直接指定 BLE 地址")
    parser.add_argument("--wallpaper", default=None,
                        help="把图片发到时钟当壁纸（自动缩放到 320x240）")
    parser.add_argument("--shot", nargs="?", const="", default=None,
                        help="截取时钟屏幕并保存为 PNG（可指定路径）")
    parser.add_argument("--animate", default=None,
                        help="把 MP4/GIF 转成动态壁纸发到时钟")
    parser.add_argument("--frames", type=int, default=10, help="动态壁纸帧数")
    parser.add_argument("--fps", type=int, default=10, help="动态壁纸帧率")
    args = parser.parse_args()

    print("=" * 56)
    print(f" AERIS 硬件监控  ·  {PC_NAME}  ·  {platform.system()}")
    print("=" * 56)
    if not _HAS_NVIDIA_SMI:
        print("[i] 没找到 nvidia-smi，GPU 占用会显示 --（NVIDIA 显卡才有）")

    if args.shot is not None:
        out = args.shot or None
        try:
            asyncio.run(shot_once(args.name, args.address, out))
        except KeyboardInterrupt:
            print("\n[+] 已取消")
        return

    if args.animate:
        try:
            asyncio.run(send_animation(args.animate, args.name, args.address,
                                       args.fps, args.frames))
        except KeyboardInterrupt:
            print("\n[+] 已取消")
        return

    if args.wallpaper:
        try:
            asyncio.run(send_wallpaper(args.wallpaper, args.name, args.address))
        except KeyboardInterrupt:
            print("\n[+] 已取消")
        return

    try:
        asyncio.run(run(args.name, args.interval, args.address))
    except KeyboardInterrupt:
        print("\n[+] 已退出")


if __name__ == "__main__":
    main()
