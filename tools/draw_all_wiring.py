#!/usr/bin/env python3
"""One-page complete wiring diagram for AERIS (display + touch + SHT31 + button)."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "wiring_all_全部接线.png"
S = 2
W, H = 2200, 1500

FONT_MED = r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
FONT_BOLD = r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(FONT_BOLD if bold else FONT_MED, size * S)


def xy(x: float, y: float) -> tuple[int, int]:
    return int(x * S), int(y * S)


def box(d, x1, y1, x2, y2, radius, fill, outline=None, width=1):
    d.rounded_rectangle([x1 * S, y1 * S, x2 * S, y2 * S], radius=radius * S,
                        fill=fill, outline=outline, width=max(1, int(width * S)))


def text(d, x, y, s, size=20, fill="#182230", bold=False, anchor="la"):
    d.text(xy(x, y), s, font=font(size, bold), fill=fill, anchor=anchor)


def line(d, pts, fill, width=4):
    d.line([(x * S, y * S) for x, y in pts], fill=fill,
           width=max(1, int(width * S)), joint="curve")


def dashed(d, pts, fill, width=4, dash=14, gap=9):
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        length = max(abs(x2 - x1), abs(y2 - y1))
        if length == 0:
            continue
        dx = (x2 - x1) / length
        dy = (y2 - y1) / length
        pos = 0.0
        while pos < length:
            end = min(pos + dash, length)
            line(d, [(x1 + dx * pos, y1 + dy * pos),
                     (x1 + dx * end, y1 + dy * end)], fill, width)
            pos += dash + gap


def pin(d, x, y, side, label, pad="#D6A84B", fg="#F4F8FC", size=18):
    if side == "right":
        box(d, x - 20, y - 7, x + 2, y + 7, 2, pad)
        text(d, x - 30, y, label, size, fg, False, "rm")
    elif side == "left":
        box(d, x - 2, y - 7, x + 20, y + 7, 2, pad)
        text(d, x + 30, y, label, size, fg, False, "lm")
    elif side == "bottom":
        box(d, x - 7, y - 2, x + 7, y + 20, 2, pad)
        text(d, x, y - 10, label, size, fg, False, "mb")
    elif side == "top":
        box(d, x - 7, y - 20, x + 7, y + 2, 2, pad)
        text(d, x, y + 28, label, size, fg, False, "ma")


def wire(d, pts, color, width=5):
    line(d, pts, color, width)


def main():
    img = Image.new("RGB", (W * S, H * S), "#F7FAFC")
    d = ImageDraw.Draw(img)

    # Header
    d.rectangle([0, 0, W * S, 8 * S], fill="#0B1C2C")
    d.ellipse([1750 * S, -260 * S, 2350 * S, 350 * S], fill="#E8F3F8")
    text(d, 70, 42, "AERIS 天气时钟 · 全部接线图", 48, "#0B1C2C", True)
    text(d, 72, 104, "ESP32-S3-N16R8  +  2.8\" ILI9341 + XPT2046  +  SHT31-D  +  按键", 22, "#53687A")
    text(d, 72, 136, "按引脚名接线（不是按模块物理顺序）；线色仅用于区分，实际用同规格导线即可。", 17, "#7C8FA2")

    # ---------------- ESP32 ----------------
    box(d, 100, 180, 600, 1050, 24, "#132A3B", "#0B1C2C", 2)
    text(d, 128, 204, "ESP32-S3-N16R8", 26, "#F4F8FC", True)
    text(d, 130, 240, "5Vin / 3V3 / GND 为电源网络", 16, "#9DB4C6")

    display_pins = [
        (230, "5Vin"), (280, "GND"), (330, "3V3"), (390, "IO10"),
        (440, "IO8"), (490, "IO9"), (540, "IO11"), (590, "IO12"),
        (640, "IO13"),
    ]
    for y, label in display_pins:
        pin(d, 600, y, "right", label)

    touch_pins = [
        (800, "IO16"), (840, "IO7"), (880, "IO17"), (920, "IO18"),
        (960, "IO15"),
    ]
    for y, label in touch_pins:
        pin(d, 600, y, "right", label)

    for x, label in [(160, "IO4"), (240, "IO5"), (320, "IO6"),
                     (400, "3V3"), (480, "GND")]:
        pin(d, x, 1050, "bottom", label)

    # ---------------- Display ----------------
    box(d, 1450, 180, 2110, 650, 22, "#E6EBF0", "#A9B8C6", 2)
    # screen area, leaving a pin-label strip on the left
    box(d, 1600, 210, 2070, 600, 8, "#263B4D")
    box(d, 1630, 240, 2040, 570, 4, "#0E1C29")
    text(d, 1630, 252, "2.8\" 240×320", 21, "#D8E6F1", True)
    text(d, 1630, 284, "ILI9341 · SPI", 17, "#96B1C7")
    text(d, 1640, 370, "14:36", 62, "#F4F8FC", True)
    text(d, 1640, 450, "晴  17°", 25, "#FFD166", True)

    display_pin_names = [
        (230, "VCC"), (280, "GND"), (330, "LED"), (390, "CS"),
        (440, "RST"), (490, "DC"), (540, "MOSI"), (590, "SCK"),
        (640, "MISO"),
    ]
    for y, label in display_pin_names:
        pin(d, 1450, y, "left", label, fg="#182230")

    # ---------------- Touch ----------------
    box(d, 1450, 700, 2110, 1020, 22, "#E6EBF0", "#A9B8C6", 2)
    text(d, 1480, 724, "XPT2046 触摸排针", 23, "#182230", True)
    text(d, 1482, 760, "5 根信号，无独立 VCC/GND", 16, "#53687A")
    text(d, 1482, 982, "T_IRQ 可不接", 15, "#7C8FA2")

    touch_pin_names = [
        (800, "T_CLK"), (840, "T_CS"), (880, "T_DIN"), (920, "T_DO"),
        (960, "T_IRQ"),
    ]
    for y, label in touch_pin_names:
        pin(d, 1450, y, "left", label, fg="#182230")

    # ---------------- SHT31 ----------------
    box(d, 100, 1150, 520, 1320, 20, "#E6EBF0", "#A9B8C6", 2)
    text(d, 128, 1210, "SHT31-D", 24, "#182230", True)
    text(d, 130, 1242, "I2C 温湿度 · 0x44", 16, "#53687A")
    text(d, 130, 1270, "ADDR → GND", 15, "#53687A")

    sht_pins = [(160, "SDA"), (240, "SCL"), (400, "VCC"), (480, "GND")]
    for x, label in sht_pins:
        pin(d, x, 1150, "top", label, fg="#182230")

    # ---------------- Button ----------------
    box(d, 650, 1150, 900, 1300, 20, "#E6EBF0", "#A9B8C6", 2)
    text(d, 678, 1168, "轻触按键", 22, "#182230", True)
    text(d, 678, 1202, "4脚：A/B组各取一脚", 14, "#53687A")
    # button symbol
    d.rounded_rectangle([760 * S, 1240 * S, 870 * S, 1264 * S], radius=6 * S, fill="#CBD5DF")
    d.ellipse([790 * S, 1226 * S, 840 * S, 1276 * S], fill="#F7FAFC", outline="#53687A", width=2 * S)
    d.ellipse([782 * S, 1244 * S, 798 * S, 1260 * S], fill="#1B2430")
    d.ellipse([832 * S, 1244 * S, 848 * S, 1260 * S], fill="#1B2430")
    pin(d, 650, 1235, "left", "IO6", fg="#182230")
    pin(d, 650, 1275, "left", "GND", fg="#182230")

    # ---------------- Wires: display ----------------
    # logical order matched on both sides, so these are straight and easy to follow
    disp_colors = ["#E5484D", "#1B2430", "#F08C46", "#D7A21C",
                   "#8E6BC8", "#3B82C4", "#2E9E6B", "#E0B020"]
    for idx, y in enumerate([230, 280, 330, 390, 440, 490, 540, 590]):
        wire(d, [(600, y), (1450, y)], disp_colors[idx], 5)
    dashed(d, [(600, 640), (1450, 640)], "#9AA9B6", 4)
    text(d, 790, 660, "MISO 可不接", 16, "#7C8FA2")

    # ---------------- Wires: touch ----------------
    touch_colors = ["#2E9E6B", "#D7A21C", "#3B82C4", "#8E6BC8", "#E5484D"]
    for idx, y in enumerate([800, 840, 880, 920, 960]):
        wire(d, [(600, y), (1450, y)], touch_colors[idx], 5)

    # ---------------- Wires: SHT31 ----------------
    wire(d, [(160, 1050), (160, 1150)], "#1D8FA8", 5)   # SDA
    wire(d, [(240, 1050), (240, 1150)], "#0E7490", 5)   # SCL
    wire(d, [(400, 1050), (400, 1150)], "#F08C46", 5)   # VCC
    wire(d, [(480, 1050), (480, 1150)], "#1B2430", 5)   # GND

    # ---------------- Wires: button ----------------
    wire(d, [(320, 1050), (320, 1135), (610, 1135), (610, 1235), (650, 1235)],
         "#2E9E6B", 5)
    wire(d, [(480, 1050), (480, 1120), (635, 1120), (635, 1275), (650, 1275)],
         "#1B2430", 5)

    # ---------------- USB-C input ----------------
    line(d, [(20, 230), (90, 230)], "#E5484D", 8)
    d.polygon([xy(92, 230), xy(76, 221), xy(76, 239)], fill="#E5484D")
    text(d, 12, 184, "USB-C 5V", 15, "#E5484D", True)
    text(d, 12, 204, "1A → 5Vin", 13, "#7C8FA2")

    # Group labels
    d.rounded_rectangle([760 * S, 195 * S, 1160 * S, 225 * S], radius=5 * S, fill="#FFFFFF")
    text(d, 780, 202, "显示 9 线：按两端引脚名一一对应", 15, "#53687A")
    d.rounded_rectangle([760 * S, 710 * S, 1160 * S, 738 * S], radius=5 * S, fill="#FFFFFF")
    text(d, 780, 716, "触摸 5 线：独立 GPIO 位操作", 15, "#53687A")

    # ---------------- Notes ----------------
    box(d, 1100, 1120, 2150, 1450, 18, "#0E2233", None)
    text(d, 1130, 1142, "电源与装配注意", 23, "#F4F8FC", True)
    notes = [
        "1. 屏幕 VCC 接 5Vin；屏幕逻辑和 LED 接 3.3V。5Vin 不是 GPIO。",
        "2. 触摸排针只有 5 根信号，没有 VCC/GND；由屏幕 VCC/GND 供电。",
        "3. 所有模块必须共地；5Vin/GND 并 470µF，SHT31 电源并 100nF。",
        "4. SHT31 ADDR 接 GND = 0x44；I2C 上拉模块自带。",
        "5. T_IRQ 不接时，把 config.h 的 TOUCH_USE_IRQ 改成 0。",
        "6. 不要同时从 5Vin 外接 5V 又插 USB；本方案只从 USB-C 取电。",
        "7. 屏幕 MISO 可不接；触摸与屏幕 SPI 不共用。",
        "8. 线色：红=5Vin，橙=3V3，黑=GND，其余为信号线。",
    ]
    yy = 1182
    for note in notes:
        text(d, 1130, yy, note, 16, "#C7D8E6")
        yy += 34

    # Footer
    d.rectangle([0, (H - 40) * S, W * S, H * S], fill="#0B1C2C")
    text(d, 70, H - 27, "AERIS / 全部接线图 v1.1  ·  逻辑 3.3V  ·  屏幕供电 5Vin  ·  以实物丝印为准", 16, "#B9CBD9")
    text(d, 1880, H - 27, "先断电再接线", 15, "#FCA5A5")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    img.resize((W, H), Image.LANCZOS).save(OUT, "PNG")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
