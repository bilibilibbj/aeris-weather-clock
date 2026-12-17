#!/usr/bin/env python3
"""AERIS 监控 · 图形界面

- 实时显示本机 CPU / GPU / 内存 / 磁盘 / 网络，并通过 BLE 推送到 AERIS 天气时钟
- 选一张图片，自动缩放到 320x240 后发送到时钟做壁纸
- 直接运行 = 图形界面；带参数运行 = 命令行模式（见 hwmon_ble.py）

依赖：psutil、bleak、pillow
"""

from __future__ import annotations

import asyncio
import os
import queue
import sys
import threading
import tkinter as tk
from tkinter import filedialog, font as tkfont

try:
    import psutil
except ImportError:
    print("[!] 缺少 psutil，请运行 install.bat")
    sys.exit(1)

try:
    import hwmon_ble as core
except ImportError:
    print("[!] 缺少 hwmon_ble.py（需与本程序同目录）")
    sys.exit(1)

try:
    from PIL import Image, ImageTk
except ImportError:
    print("[!] 缺少 Pillow，请运行 install.bat")
    sys.exit(1)


# ---------------------------------------------------------------- 外观
BG = "#0B1017"
CARD = "#121B26"
BORDER = "#1E2A38"
TEXT = "#E8EEF5"
DIM = "#7F93A8"
FAINT = "#4C5B6B"
ACCENT = "#5EE7FF"
GREEN = "#4ADE80"
AMBER = "#FBBF24"
RED = "#F87171"
BLUE = "#3B82F6"

FONT_UI = ("Microsoft YaHei UI", 10)
FONT_SMALL = ("Microsoft YaHei UI", 9)
FONT_TITLE = ("Microsoft YaHei UI", 13, "bold")
FONT_VALUE = ("Segoe UI", 20, "bold")


class MetricRow(tk.Frame):
    """一行指标：名称、数值、进度条。"""

    def __init__(self, parent, name, color, width=250):
        super().__init__(parent, bg=BG)
        self.color = color
        self.bar_w = width

        head = tk.Frame(self, bg=BG)
        head.pack(fill="x")
        tk.Label(head, text=name, font=FONT_UI, fg=DIM, bg=BG).pack(side="left")
        self.value = tk.Label(head, text="--", font=FONT_VALUE, fg=TEXT, bg=BG)
        self.value.pack(side="right")

        self.canvas = tk.Canvas(self, height=6, bg=BG, highlightthickness=0,
                                width=width)
        self.canvas.pack(fill="x", pady=(2, 6))
        self.track = self.canvas.create_rectangle(0, 0, width, 6, fill=BORDER,
                                                  outline="")
        self.fill = self.canvas.create_rectangle(0, 0, 0, 6, fill=color,
                                                 outline="")

    def set_value(self, text, ratio=None):
        self.value.configure(text=text)
        if ratio is None:
            return
        ratio = max(0.0, min(1.0, ratio))
        self.canvas.coords(self.fill, 0, 0, self.bar_w * ratio, 6)


class App:
    def __init__(self, root: tk.Tk):
        self.root = root
        self.ui_queue: queue.Queue = queue.Queue()
        self.worker: BleWorker | None = None
        self.image_path: str | None = None
        self.thumb = None

        root.title("AERIS 监控")
        root.configure(bg=BG)
        root.geometry("860x560")
        root.minsize(800, 520)

        self._build_header()
        body = tk.Frame(root, bg=BG)
        body.pack(fill="both", expand=True, padx=16, pady=(4, 0))
        self._build_metrics(body)
        self._build_wallpaper(body)
        self._build_log(root)

        root.protocol("WM_DELETE_WINDOW", self.on_close)
        root.after(120, self._drain)
        root.after(600, self.toggle_connect)  # 启动即自动连接

    # ------------------------------------------------------------ 布局
    def _build_header(self):
        bar = tk.Frame(self.root, bg=BG, height=56)
        bar.pack(fill="x", padx=16, pady=(14, 6))

        tk.Label(bar, text="AERIS 监控", font=FONT_TITLE, fg=TEXT,
                 bg=BG).pack(side="left")
        tk.Label(bar, text="CPU · GPU · 内存 · 磁盘 · 网络", font=FONT_SMALL,
                 fg=FAINT, bg=BG).pack(side="left", padx=(10, 0))

        self.btn_conn = tk.Button(
            bar, text="连接", font=FONT_UI, bg=ACCENT, fg="#08121A",
            activebackground=ACCENT, activeforeground="#08121A",
            relief="flat", bd=0, padx=16, pady=6, cursor="hand2",
            command=self.toggle_connect)
        self.btn_conn.pack(side="right")

        self.dot = tk.Canvas(bar, width=12, height=12, bg=BG,
                             highlightthickness=0)
        self.dot_id = self.dot.create_oval(2, 2, 10, 10, fill=RED, outline="")
        self.dot.pack(side="right", padx=(0, 8))
        self.status = tk.Label(bar, text="未连接", font=FONT_UI, fg=DIM, bg=BG)
        self.status.pack(side="right", padx=(0, 12))

        self.entry_name = tk.Entry(
            bar, font=FONT_SMALL, bg=CARD, fg=TEXT, insertbackground=TEXT,
            relief="flat", width=14, justify="center")
        self.entry_name.insert(0, "AERIS-Clock")
        self.entry_name.pack(side="right", padx=(0, 10), ipady=4)
        tk.Label(bar, text="设备名", font=FONT_SMALL, fg=FAINT,
                 bg=BG).pack(side="right", padx=(0, 6))

    def _build_metrics(self, parent):
        left = tk.Frame(parent, bg=CARD, highlightbackground=BORDER,
                        highlightthickness=1)
        left.pack(side="left", fill="both", expand=True, padx=(0, 12))

        inner = tk.Frame(left, bg=CARD)
        inner.pack(fill="both", expand=True, padx=16, pady=14)

        self.rows = {
            "cpu": MetricRow(inner, "CPU", ACCENT),
            "gpu": MetricRow(inner, "GPU", GREEN),
            "ram": MetricRow(inner, "内存", AMBER),
            "disk": MetricRow(inner, "磁盘", RED),
        }
        for row in self.rows.values():
            row.pack(fill="x")

        net = tk.Frame(inner, bg=CARD)
        net.pack(fill="x", pady=(0, 2))
        tk.Label(net, text="网络", font=FONT_UI, fg=DIM, bg=CARD).pack(
            side="left")
        self.net_label = tk.Label(net, text="↓ --   ↑ --", font=FONT_UI,
                                  fg=TEXT, bg=CARD)
        self.net_label.pack(side="right")

        self.pc_label = tk.Label(inner, text="", font=FONT_SMALL, fg=FAINT,
                                 bg=CARD)
        self.pc_label.pack(anchor="w", pady=(10, 0))

    def _build_wallpaper(self, parent):
        right = tk.Frame(parent, bg=CARD, highlightbackground=BORDER,
                         highlightthickness=1, width=300)
        right.pack(side="right", fill="y")
        right.pack_propagate(False)

        tk.Label(right, text="壁纸", font=FONT_UI, fg=TEXT, bg=CARD).pack(
            anchor="w", padx=14, pady=(12, 6))

        # 固定像素的预览容器（tk.Label 的 width/height 是字符单位，不能直接用像素）
        box = tk.Frame(right, bg="#05080C", width=252, height=189)
        box.pack(padx=14)
        box.pack_propagate(False)
        self.preview = tk.Label(box, bg="#05080C",
                                text="320 × 240", font=FONT_SMALL, fg=FAINT)
        self.preview.pack(fill="both", expand=True)

        row = tk.Frame(right, bg=CARD)
        row.pack(fill="x", padx=14, pady=(10, 4))
        self.btn_pick = tk.Button(
            row, text="选择图片", font=FONT_SMALL, bg=BORDER, fg=TEXT,
            activebackground=BORDER, activeforeground=TEXT, relief="flat",
            bd=0, padx=10, pady=5, cursor="hand2", command=self.pick_image)
        self.btn_pick.pack(side="left")
        self.btn_send = tk.Button(
            row, text="发送到时钟", font=FONT_SMALL, bg=ACCENT, fg="#08121A",
            activebackground=ACCENT, activeforeground="#08121A", relief="flat",
            bd=0, padx=10, pady=5, cursor="hand2", command=self.send_wallpaper,
            state="disabled")
        self.btn_send.pack(side="right")

        self.progress = tk.Canvas(right, height=6, bg=CARD,
                                  highlightthickness=0, width=252)
        self.progress.pack(padx=14, pady=(4, 2))
        self.p_track = self.progress.create_rectangle(0, 0, 252, 6,
                                                      fill=BORDER, outline="")
        self.p_fill = self.progress.create_rectangle(0, 0, 0, 6, fill=ACCENT,
                                                     outline="")

        self.wall_status = tk.Label(right, text="未选择图片", font=FONT_SMALL,
                                    fg=FAINT, bg=CARD, wraplength=260,
                                    justify="left")
        self.wall_status.pack(anchor="w", padx=14, pady=(2, 4))

        self.btn_shot = tk.Button(
            right, text="截屏到电脑", font=FONT_SMALL, bg=BORDER, fg=TEXT,
            activebackground=BORDER, activeforeground=TEXT, relief="flat",
            bd=0, padx=10, pady=5, cursor="hand2", command=self.take_screenshot)
        self.btn_shot.pack(fill="x", padx=14, pady=(0, 8))

    def _build_log(self, parent):
        self.log = tk.Label(parent, text="", font=FONT_SMALL, fg=FAINT, bg=BG,
                            anchor="w")
        self.log.pack(fill="x", padx=18, pady=(6, 10))

    # ------------------------------------------------------------ BLE
    def toggle_connect(self):
        if self.worker and self.worker.running:
            self.worker.stop()
            self.worker = None
            self.set_status("未连接", RED)
            self.btn_conn.configure(text="连接")
            return

        name = self.entry_name.get().strip() or "AERIS-Clock"
        self.worker = BleWorker(name, self.ui_queue)
        self.worker.start()
        self.btn_conn.configure(text="断开")
        self.set_status("扫描中…", AMBER)

    def _drain(self):
        try:
            while True:
                msg = self.ui_queue.get_nowait()
                self._apply(msg)
        except queue.Empty:
            pass
        self.root.after(120, self._drain)

    def _apply(self, msg):
        kind = msg[0]
        if kind == "metrics":
            _, data = msg
            self.rows["cpu"].set_value(f"{data['cpu']:.0f}%",
                                       data["cpu"] / 100.0)
            if data.get("gpu") is not None:
                self.rows["gpu"].set_value(f"{data['gpu']:.0f}%",
                                           data["gpu"] / 100.0)
            else:
                self.rows["gpu"].set_value("--", 0)
            self.rows["ram"].set_value(f"{data['ram']:.0f}%",
                                       data["ram"] / 100.0)
            self.rows["disk"].set_value(f"{data['disk']:.0f}%",
                                        data["disk"] / 100.0)
            self.net_label.configure(
                text=f"↓ {data['down']:.1f}   ↑ {data['up']:.1f} MB/s")
            self.pc_label.configure(text=f"本机：{core.PC_NAME}")
        elif kind == "status":
            _, text, color = msg
            self.set_status(text, color)
        elif kind == "wall_progress":
            _, ratio, text = msg
            self.progress.coords(self.p_fill, 0, 0, 252 * ratio, 6)
            self.wall_status.configure(text=text)
        elif kind == "wall_done":
            _, ok, text = msg
            self.progress.coords(self.p_fill, 0, 0, 252 if ok else 0, 6)
            self.wall_status.configure(text=text, fg=GREEN if ok else RED)
            self.btn_send.configure(state="normal" if self.image_path else
                                    "disabled")
        elif kind == "shot_done":
            _, img, info = msg
            self.btn_shot.configure(state="normal")
            if img is not None:
                path, copied = info if isinstance(info, tuple) else (info, False)
                scale = min(252 / img.width, 189 / img.height)
                w = max(1, int(img.width * scale))
                h = max(1, int(img.height * scale))
                shown = img.resize((w, h), Image.LANCZOS)
                self.thumb = ImageTk.PhotoImage(shown)
                self.preview.configure(image=self.thumb, text="")
                self.progress.coords(self.p_fill, 0, 0, 252, 6)
                tip = "已保存并复制到剪贴板" if copied else "已保存（剪贴板写入失败）"
                self.wall_status.configure(text=f"{tip}：{os.path.basename(path)}",
                                           fg=GREEN if copied else AMBER)
                self.log.configure(text=f"截图已保存 {path}")
            else:
                self.wall_status.configure(text=info, fg=RED)
        elif kind == "log":
            self.log.configure(text=msg[1])
        elif kind == "connected":
            self.btn_send.configure(state="normal" if self.image_path else
                                    "disabled")

    def set_status(self, text, color):
        self.status.configure(text=text, fg=color)
        self.dot.itemconfigure(self.dot_id, fill=color)

    # ------------------------------------------------------------ 壁纸
    def pick_image(self):
        path = filedialog.askopenfilename(
            title="选择壁纸图片",
            filetypes=[("图片或视频", "*.jpg *.jpeg *.png *.bmp *.webp *.mp4 *.mov *.mkv *.avi *.gif"),
                       ("所有文件", "*.*")])
        if not path:
            return
        self.image_path = path
        self.is_anim = path.lower().endswith((".mp4", ".mov", ".mkv", ".avi", ".gif"))
        if self.is_anim:
            self._preview_video(path)
            return
        try:
            im = Image.open(path).convert("RGB")
            scale = max(252 / im.width, 189 / im.height)
            im = im.resize((int(im.width * scale + 0.5),
                            int(im.height * scale + 0.5)), Image.LANCZOS)
            left = (im.width - 252) // 2
            top = (im.height - 189) // 2
            im = im.crop((left, top, left + 252, top + 189))
            self.thumb = ImageTk.PhotoImage(im)
            self.preview.configure(image=self.thumb)
        except Exception as exc:
            self.wall_status.configure(text=f"无法读取图片：{exc}", fg=RED)
            return

        self.wall_status.configure(
            text=f"{os.path.basename(path)}\n将自动裁剪缩放为 320×240 后发送",
            fg=FAINT)
        self.progress.coords(self.p_fill, 0, 0, 0, 6)
        if self.worker and self.worker.connected:
            self.btn_send.configure(state="normal")

    def _preview_video(self, path):
        try:
            import imageio
            reader = imageio.get_reader(path)
            arr = reader.get_data(0)
            reader.close()
            im = Image.fromarray(arr).convert("RGB")
            scale = max(252 / im.width, 189 / im.height)
            im = im.resize((int(im.width * scale + 0.5),
                            int(im.height * scale + 0.5)), Image.LANCZOS)
            left = (im.width - 252) // 2
            top = (im.height - 189) // 2
            im = im.crop((left, top, left + 252, top + 189))
            self.thumb = ImageTk.PhotoImage(im)
            self.preview.configure(image=self.thumb)
        except Exception as exc:
            self.wall_status.configure(text=f"无法读取视频：{exc}", fg=RED)
            return
        self.wall_status.configure(
            text=f"{os.path.basename(path)}\n动态壁纸：8 帧 · 8fps（自动转换）",
            fg=FAINT)
        self.progress.coords(self.p_fill, 0, 0, 0, 6)
        if self.worker and self.worker.connected:
            self.btn_send.configure(state="normal")

    def send_wallpaper(self):
        if not self.image_path or not self.worker or not self.worker.connected:
            self.wall_status.configure(text="请先连接时钟", fg=AMBER)
            return
        self.btn_send.configure(state="disabled")
        if getattr(self, "is_anim", False):
            self.wall_status.configure(text="转换中…", fg=AMBER)
            self.worker.send_animation(self.image_path, 8, 8)
        else:
            self.worker.send_wallpaper(self.image_path)

    def take_screenshot(self):
        if not self.worker or not self.worker.connected:
            self.wall_status.configure(text="请先连接时钟", fg=AMBER)
            return
        self.btn_shot.configure(state="disabled")
        self.wall_status.configure(text="正在抓屏…", fg=AMBER)
        self.progress.coords(self.p_fill, 0, 0, 0, 6)
        self.worker.send_screenshot()

    def on_close(self):
        if self.worker:
            self.worker.stop()
        self.root.destroy()


# ---------------------------------------------------------------- BLE 线程
class BleWorker(threading.Thread):
    def __init__(self, name: str, ui_queue: queue.Queue):
        super().__init__(daemon=True)
        self.device_name = name
        self.ui = ui_queue
        self.running = True
        self.connected = False
        self._stop_event = threading.Event()
        self._loop: asyncio.AbstractEventLoop | None = None
        self._client = None
        self._wall_req: queue.Queue = queue.Queue()

    # ---- 对外接口（UI 线程调用）
    def stop(self):
        self.running = False
        self._stop_event.set()
        if self._loop:
            self._loop.call_soon_threadsafe(lambda: None)

    def send_wallpaper(self, path: str):
        self._wall_req.put(("static", path, 0, 0))

    def send_animation(self, path: str, frames: int, fps: int):
        self._wall_req.put(("anim", path, frames, fps))

    def send_screenshot(self):
        self._wall_req.put(("shot", "", 0, 0))

    # ---- 线程主体
    def run(self):
        self._loop = asyncio.new_event_loop()
        asyncio.set_event_loop(self._loop)
        try:
            self._loop.run_until_complete(self._main())
        except Exception as exc:  # 线程不能静默死掉
            self.ui.put(("log", f"线程异常：{exc}"))
        finally:
            try:
                self._loop.close()
            except Exception:
                pass

    async def _main(self):
        from bleak import BleakClient, BleakScanner

        while not self._stop_event.is_set():
            self.ui.put(("status", "扫描中…", AMBER))
            device = None
            try:
                devs = await BleakScanner.discover(timeout=6.0)
                for d in devs:
                    if d.name and d.name.strip().lower() == \
                            self.device_name.strip().lower():
                        device = d
                        break
                if device is None:
                    for d in devs:
                        if d.name and self.device_name.strip().lower() in \
                                d.name.strip().lower():
                            device = d
                            break
            except Exception as exc:
                self.ui.put(("log", f"扫描失败：{exc}"))

            if device is None:
                self.ui.put(("status", "未找到设备", RED))
                await asyncio.sleep(3)
                continue

            try:
                async with BleakClient(device, timeout=20) as client:
                    self._client = client
                    self.connected = True
                    self.ui.put(("status", "已连接", GREEN))
                    self.ui.put(("connected",))
                    self.ui.put(("log", f"已连接 {device.name} {device.address}"))
                    await self._session(client)
            except Exception as exc:
                self.ui.put(("log", f"连接断开：{exc}"))
            finally:
                self.connected = False
                self._client = None
                self.ui.put(("status", "未连接", RED))

            await asyncio.sleep(2)

    async def _session(self, client):
        from bleak import BleakClient  # noqa: F401  (类型提示用)

        psutil.cpu_percent(interval=None)
        last = psutil.net_io_counters()
        last_ts = __import__("time").time()

        while not self._stop_event.is_set():
            # 1) 采样并推送
            now = __import__("time").time()
            counts = psutil.net_io_counters()
            dt = max(now - last_ts, 0.2)
            up = max((counts.bytes_sent - last.bytes_sent) / dt / 1048576.0, 0)
            down = max((counts.bytes_recv - last.bytes_recv) / dt / 1048576.0,
                       0)
            last, last_ts = counts, now

            cpu = psutil.cpu_percent(interval=None)
            ram = psutil.virtual_memory().percent
            disk = psutil.disk_usage(
                os.environ.get("SystemDrive", "C:") + "\\").percent
            gpu = core.read_gpu()

            data = {"cpu": round(cpu, 1), "ram": round(ram, 1),
                    "disk": round(disk, 1), "up": round(up, 2),
                    "down": round(down, 2), "pc": core.PC_NAME,
                    "gpu": None}
            if gpu:
                data.update({"gpu": gpu[0], "gmem": gpu[1],
                             "gtotal": gpu[2], "gtemp": gpu[3]})
            self.ui.put(("metrics", data))

            try:
                import json
                payload = {k: v for k, v in data.items() if v is not None}
                await client.write_gatt_char(
                    core.DATA_UUID, json.dumps(payload).encode(),
                    response=False)
            except Exception as exc:
                self.ui.put(("log", f"推送失败：{exc}"))
                return

            # 2) 处理壁纸请求
            try:
                job = self._wall_req.get_nowait()
            except queue.Empty:
                job = None
            if job:
                kind, path, frames, fps = job
                if kind == "anim":
                    await self._push_animation(client, path, frames, fps)
                elif kind == "shot":
                    await self._push_screenshot(client)
                else:
                    await self._push_wallpaper(client, path)

            await asyncio.sleep(1.0)

    async def _push_screenshot(self, client):
        try:
            img = await core.capture_screen(
                client,
                progress=lambda r: self.ui.put(("wall_progress", r,
                                               f"接收截图 {r * 100:3.0f}%")))
            path, copied = core.deliver_screenshot(img)
            self.ui.put(("shot_done", img, (path, copied)))
        except Exception as exc:
            self.ui.put(("shot_done", None, f"截屏失败：{exc}"))

    async def _push_animation(self, client, path, frames, fps):
        try:
            self.ui.put(("wall_progress", 0.0, "转换视频…"))
            indices, pal, count, fps = core.build_awf(path, fps, frames)
        except SystemExit:
            self.ui.put(("wall_done", False, "缺少 imageio / ffmpeg 依赖"))
            return
        except Exception as exc:
            self.ui.put(("wall_done", False, f"转换失败：{exc}"))
            return

        total = sum(len(x) for x in indices)
        self.ui.put(("wall_progress", 0.0,
                     f"{count} 帧 · {fps}fps · {total} 字节"))
        try:
            mtu = getattr(client, "mtu_size", 23) or 23
            chunk = min(max(20, mtu - 3), 240)

            await client.write_gatt_char(
                core.WALL_UUID,
                bytes([0x10]) + count.to_bytes(2, "little") + bytes([fps]),
                response=True)
            for off in range(0, len(pal), chunk):
                await client.write_gatt_char(
                    core.WALL_UUID, bytes([0x13]) + pal[off:off + chunk],
                    response=True)
            self.ui.put(("wall_progress", 0.02, "设备正在写入…"))
            await asyncio.sleep(3.0)

            sent = 0
            for frame in indices:
                pos = 0
                while pos < len(frame):
                    part = frame[pos:pos + chunk]
                    await client.write_gatt_char(
                        core.WALL_UUID, bytes([0x11]) + part,
                        response=False)
                    pos += len(part)
                    sent += len(part)
                    ratio = sent / total
                    self.ui.put(("wall_progress", ratio,
                                 f"传输中 {ratio * 100:.0f}%  {sent}/{total}"))
                    await asyncio.sleep(0.020)

            await asyncio.sleep(0.4)
            received = -1
            for _ in range(3):
                try:
                    got = await client.read_gatt_char(core.WALL_UUID)
                    if got and len(got) >= 4:
                        received = int.from_bytes(got[:4], "little")
                        break
                except Exception:
                    pass
                await asyncio.sleep(0.25)

            if received != total:
                self.ui.put(("wall_done", False,
                             f"校验失败：收到 {received}/{total}，请重试"))
                return

            await client.write_gatt_char(core.WALL_UUID, bytes([0x12]),
                                         response=True)
            self.ui.put(("wall_done", True,
                         f"动态壁纸已发送（{count} 帧 {fps}fps）"))
        except Exception as exc:
            self.ui.put(("wall_done", False, f"发送失败：{exc}"))

    async def _push_wallpaper(self, client, path):
        try:
            payload = core.build_wall_payload(path)
        except SystemExit:
            self.ui.put(("wall_done", False, "缺少 Pillow"))
            return
        except Exception as exc:
            self.ui.put(("wall_done", False, f"图片处理失败：{exc}"))
            return

        total = len(payload)
        self.ui.put(("wall_progress", 0.0, "准备发送…"))
        try:
            mtu = getattr(client, "mtu_size", 23) or 23
            chunk = min(max(20, mtu - 3), 240)
            header = bytes([0x01]) + total.to_bytes(4, "little") + \
                core.SCREEN_W.to_bytes(2, "little") + \
                core.SCREEN_H.to_bytes(2, "little")
            await client.write_gatt_char(core.WALL_UUID, header,
                                         response=True)

            sent = 0
            while sent < total:
                part = payload[sent:sent + chunk]
                await client.write_gatt_char(
                    core.WALL_UUID, bytes([0x02]) + part, response=False)
                sent += len(part)
                ratio = sent / total
                self.ui.put(("wall_progress", ratio,
                             f"传输中 {ratio * 100:.0f}%  {sent}/{total}"))
                await asyncio.sleep(0.020)

            await asyncio.sleep(0.35)

            received = -1
            for _ in range(3):
                try:
                    got = await client.read_gatt_char(core.WALL_UUID)
                    if got and len(got) >= 4:
                        received = int.from_bytes(got[:4], "little")
                        break
                except Exception:
                    pass
                await asyncio.sleep(0.25)

            if received != total:
                self.ui.put(("wall_done", False,
                             f"校验失败：收到 {received}/{total}，请重试"))
                return

            await client.write_gatt_char(core.WALL_UUID, bytes([0x03]),
                                         response=True)
            self.ui.put(("wall_done", True, "已发送并校验通过"))
        except Exception as exc:
            self.ui.put(("wall_done", False, f"发送失败：{exc}"))


def hide_console():
    try:
        import ctypes
        ctypes.windll.user32.ShowWindow(
            ctypes.windll.kernel32.GetConsoleWindow(), 0)
    except Exception:
        pass


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == "__main__":
    # 带参数时走命令行模式（--wallpaper / --interval ...）
    if len(sys.argv) > 1:
        core.main()
    else:
        hide_console()
        main()
