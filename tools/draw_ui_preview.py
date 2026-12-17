#!/usr/bin/env python3
"""Render a 3-page UI preview for the AERIS weather clock."""
from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "ui_preview.png"

W, H = 1920, 800
PANEL_W, PANEL_H = 600, 450
TOP = 162
XS = [60, 660, 1260]

FONT_MED = r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
FONT_BOLD = r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"

BG = "#060A0F"
CARD = "#0E1620"
BORDER = "#1B2A38"
TEXT = "#F2F6FA"
DIM = "#8FA3B5"
FAINT = "#5A6C7C"
ACCENT = "#5EE7FF"
LINE = "#1A2733"
GREEN = "#4ADE80"
SUN = "#FFD166"
CLOUD = "#DCEBFF"
CLOUD_DARK = "#8CA9C4"
RAIN = "#62D7FF"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(FONT_BOLD if bold else FONT_MED, size)


def ui(size=18) -> ImageFont.FreeTypeFont:
    return font(int(size * 1.875))


def draw_text(d, x, y, s, size=18, color=TEXT, bold=False, anchor="la"):
    d.text((x, y), s, font=ui(size) if not bold else font(int(size * 1.875), True),
           fill=color, anchor=anchor)


def circle(d, cx, cy, r, fill, outline=None, width=1):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fill, outline=outline, width=width)


def cloud(d, cx, cy, scale=1.0, color=CLOUD, shadow=CLOUD_DARK):
    def c(x, y, r):
        circle(d, cx + x * scale, cy + y * scale, r * scale, shadow)
    c(-8, 8, 9.5)
    c(4, 1, 13)
    c(16, 8, 9)
    d.rounded_rectangle([cx - 10 * scale, cy + 5 * scale, cx + 19 * scale, cy + 18 * scale],
                        radius=6.5 * scale, fill=shadow)
    def c2(x, y, r):
        circle(d, cx + x * scale - 1, cy + y * scale - 1, r * scale, color)
    c2(-8, 6, 9)
    c2(4, -1, 12.5)
    c2(16, 6, 8.5)
    d.rounded_rectangle([cx - 11 * scale - 1, cy + 3 * scale - 1,
                         cx + 18 * scale - 1, cy + 16 * scale - 1],
                        radius=6.5 * scale, fill=color)


def sun(d, cx, cy, r, rays=True):
    if rays:
        for i in range(8):
            a = i * math.pi / 4
            x1 = cx + math.cos(a) * (r + 10)
            y1 = cy + math.sin(a) * (r + 10)
            x2 = cx + math.cos(a) * (r + 22)
            y2 = cy + math.sin(a) * (r + 22)
            d.line([(x1, y1), (x2, y2)], fill=SUN, width=max(2, int(r * 0.13)))
    circle(d, cx, cy, r, SUN)


def moon(d, cx, cy, r):
    circle(d, cx, cy, r, SUN)
    # erase with a panel-coloured disc
    circle(d, cx + r * 0.62, cy - r * 0.48, r * 0.98, BG)
    circle(d, cx + 18, cy - 15, 2, "#C8EDFF")
    circle(d, cx + 22, cy - 2, 1.5, "#C8EDFF")


def panel_base():
    panel = Image.new("RGBA", (PANEL_W, PANEL_H), (0, 0, 0, 0))
    d = ImageDraw.Draw(panel)
    d.rounded_rectangle([0, 0, PANEL_W - 1, PANEL_H - 1], radius=24, fill=BG)
    d.rounded_rectangle([0, 0, PANEL_W - 1, PANEL_H - 1], radius=24, outline=BORDER, width=2)
    return panel, d


def dots(d, page):
    for i in range(3):
        circle(d, 262 + i * 38, 432, 5, ACCENT if i == page else "#263442")


def main_panel():
    img, d = panel_base()
    # header
    circle(d, 30, 34, 7, GREEN)
    draw_text(d, 56, 12, "杭州", 18, TEXT)
    draw_text(d, 570, 12, "11月22日 周六", 18, DIM, anchor="ra")

    # time
    draw_text(d, 28, 52, "14:36", 48, TEXT, bold=True)
    draw_text(d, 430, 120, "08", 18, DIM)
    d.rounded_rectangle([30, 180, 570, 186], radius=3, fill=LINE)
    d.rounded_rectangle([30, 180, 30 + 540 * 0.55, 186], radius=3, fill=ACCENT)

    # current weather
    sun(d, 94, 248, 34)
    draw_text(d, 169, 180, "17°", 36, TEXT, bold=True)
    draw_text(d, 172, 264, "晴", 18, DIM)
    draw_text(d, 570, 194, "体感 14°", 18, DIM, anchor="ra")
    draw_text(d, 570, 238, "湿度 34%", 18, DIM, anchor="ra")
    draw_text(d, 570, 282, "风速 2.5m/s", 18, DIM, anchor="ra")
    draw_text(d, 169, 326, "最高 18°    最低 3°", 18, DIM)

    d.rectangle([30, 371, 570, 372], fill=LINE)
    draw_text(d, 30, 382, "室内 22.6°C  51%", 18, DIM)
    draw_text(d, 570, 382, "15:00 更新", 18, FAINT, anchor="ra")
    dots(d, 0)
    return img


def forecast_panel():
    img, d = panel_base()
    draw_text(d, 30, 12, "未来三天", 18, TEXT)
    draw_text(d, 570, 12, "逐日预报", 18, DIM, anchor="ra")
    d.rectangle([30, 56, 570, 57], fill=LINE)

    draw_text(d, 48, 60, "日期", 16, FAINT)
    draw_text(d, 214, 60, "天气", 16, FAINT)
    draw_text(d, 414, 60, "降水", 16, FAINT, anchor="ra")
    draw_text(d, 522, 60, "高/低", 16, FAINT, anchor="ra")

    rows = [
        ("今天", "11/22", "雾", "0%", "18/3°", "fog"),
        ("明天", "11/23", "毛毛雨", "37%", "17/10°", "drizzle"),
        ("后天", "11/24", "阴", "41%", "13/5°", "cloudy"),
    ]
    y = 108
    for name, date, desc, rain, temp, icon in rows:
        d.rounded_rectangle([26, y, 574, y + 88], radius=22, fill=CARD, outline=BORDER, width=2)
        draw_text(d, 44, y + 6, name, 18, TEXT)
        draw_text(d, 44, y + 44, date, 18, FAINT)

        ix, iy = 166, y + 44
        if icon == "fog":
            cloud(d, ix, iy - 10, 0.66)
            for yy in [iy + 14, iy + 24, iy + 34]:
                d.line([(ix - 24, yy), (ix + 26, yy)], fill=CLOUD_DARK, width=4)
        elif icon == "drizzle":
            cloud(d, ix, iy - 10, 0.68)
            for dx in (-16, 0, 16):
                d.line([(ix + dx, iy + 16), (ix + dx - 3, iy + 28)], fill=RAIN, width=4)
        else:
            cloud(d, ix, iy - 2, 0.70)

        draw_text(d, 214, y + 24, desc, 18, DIM)
        draw_text(d, 414, y + 24, rain, 18, ACCENT, anchor="ra")
        draw_text(d, 522, y + 24, temp, 18, TEXT, anchor="ra")
        y += 100

    dots(d, 1)
    return img


def info_panel():
    img, d = panel_base()
    draw_text(d, 30, 12, "设备状态", 18, TEXT)
    draw_text(d, 570, 12, "AERIS 1.1.0", 18, DIM, anchor="ra")
    d.rectangle([30, 56, 570, 57], fill=LINE)

    rows = [
        ("室内温度", "22.6 °C"),
        ("室内湿度", "51.2 %"),
        ("WiFi 信号", "已连接 -58 dBm"),
        ("IP 地址", "192.168.1.23"),
        ("天气数据", "在线"),
        ("可用内存", "146KB / 8MB"),
    ]
    y = 74
    for label, value in rows:
        draw_text(d, 34, y, label, 18, DIM)
        draw_text(d, 570, y, value, 18, TEXT, anchor="ra")
        y += 50

    draw_text(d, 300, 382, "滑动切页 · 点状态点刷新", 15, FAINT, anchor="ma")
    dots(d, 2)
    return img


def main() -> None:
    canvas = Image.new("RGBA", (W, H), "#E9EEF3")
    d = ImageDraw.Draw(canvas)
    # decorative background
    d.ellipse([1450, -260, 2100, 390], fill="#DCE9F1")
    d.ellipse([-240, 530, 500, 1270], fill="#E2EBF2")

    d.text((60, 32), "AERIS 天气时钟 · 界面预览", font=font(50, True), fill="#0B1C2C")
    d.text((62, 100), "2.8 英寸 / 320×240 / XPT2046 电阻触摸 / 一页一焦点", font=font(22), fill="#53687A")

    panels = [main_panel(), forecast_panel(), info_panel()]
    titles = ["01  主界面", "02  未来三天", "03  设备状态"]
    for x, panel, title in zip(XS, panels, titles):
        d.text((x, TOP - 38), title, font=font(22, True), fill="#0B1C2C")
        # shadow
        sh = Image.new("RGBA", (PANEL_W + 30, PANEL_H + 30), (0, 0, 0, 0))
        sd = ImageDraw.Draw(sh)
        sd.rounded_rectangle([12, 14, PANEL_W + 12, PANEL_H + 14], radius=28, fill=(10, 25, 40, 55))
        canvas.alpha_composite(sh, (x - 15, TOP - 15))
        canvas.alpha_composite(panel, (x, TOP))
        d.text((x, TOP + PANEL_H + 12), "AERIS / 实时天气 · 室内温湿度", font=font(17), fill="#7C8FA2")

    d.text((60, H - 46), "Open-Meteo 实时天气  ·  SHT31 室内传感器  ·  NTP 自动校时  ·  触摸滑动切页 / 点页码跳转 / 点状态点刷新",
           font=font(18), fill="#53687A")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    canvas.convert("RGB").save(OUT, "PNG")
    print(f"wrote {OUT} ({W}x{H})")


if __name__ == "__main__":
    main()
