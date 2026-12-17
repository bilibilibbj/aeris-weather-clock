#!/usr/bin/env python3
"""Draw the AERIS wiring diagram (PNG) with Pillow."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "wiring_接线图.png"
S = 2
W, H = 1800, 1250

FONT_MED = r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
FONT_BOLD = r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(FONT_BOLD if bold else FONT_MED, size * S)


def xy(x: float, y: float) -> tuple[int, int]:
    return int(x * S), int(y * S)


def box(draw: ImageDraw.ImageDraw, x1, y1, x2, y2, radius, fill, outline=None, width=1):
    draw.rounded_rectangle(
        [x1 * S, y1 * S, x2 * S, y2 * S],
        radius=radius * S,
        fill=fill,
        outline=outline,
        width=max(1, int(width * S)),
    )


def text(draw, x, y, s, size=24, fill="#182230", bold=False, anchor="la"):
    draw.text(xy(x, y), s, font=font(size, bold), fill=fill, anchor=anchor)


def line(draw, pts, fill, width=4):
    draw.line([(x * S, y * S) for x, y in pts], fill=fill, width=max(1, int(width * S)), joint="curve")


def dashed(draw, pts, fill, width=4, dash=12, gap=8):
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        length = max(abs(x2 - x1), abs(y2 - y1))
        if length == 0:
            continue
        dx = (x2 - x1) / length
        dy = (y2 - y1) / length
        pos = 0.0
        while pos < length:
            end = min(pos + dash, length)
            line(draw, [(x1 + dx * pos, y1 + dy * pos), (x1 + dx * end, y1 + dy * end)], fill, width)
            pos += dash + gap


def pin(draw, x, y, side, label, color="#D6A84B", label_color="#F4F8FC"):
    if side == "right":
        box(draw, x - 20, y - 7, x + 2, y + 7, 2, color)
        text(draw, x - 30, y, label, 19, label_color, False, "rm")
    elif side == "left":
        box(draw, x - 2, y - 7, x + 20, y + 7, 2, color)
        text(draw, x + 30, y, label, 19, label_color, False, "lm")
    elif side == "bottom":
        box(draw, x - 7, y - 2, x + 7, y + 20, 2, color)
        text(draw, x, y - 10, label, 19, label_color, False, "mb")
    elif side == "top":
        box(draw, x - 7, y - 20, x + 7, y + 2, 2, color)
        text(draw, x, y + 28, label, 19, label_color, False, "ma")


def wire_label(draw, x, y, s, color="#26384A"):
    bbox = draw.textbbox(xy(x, y), s, font=font(16), anchor="lm")
    draw.rounded_rectangle(
        [bbox[0] - 4 * S, bbox[1] - 2 * S, bbox[2] + 4 * S, bbox[3] + 2 * S],
        radius=4 * S,
        fill="#F7FAFC",
    )
    text(draw, x, y, s, 16, color, False, "lm")


def main() -> None:
    img = Image.new("RGB", (W * S, H * S), "#F7FAFC")
    d = ImageDraw.Draw(img)

    d.rectangle([0, 0, W * S, 8 * S], fill="#0B1C2C")
    d.ellipse([1450 * S, -220 * S, 2050 * S, 380 * S], fill="#E8F3F8")
    d.ellipse([-180 * S, 1030 * S, 420 * S, 1630 * S], fill="#EAF2F7")

    text(d, 80, 56, "AERIS 天气时钟 · 接线图", 52, "#0B1C2C", True)
    text(d, 82, 122, "ESP32-S3-N16R8  +  2.8\" ILI9341 SPI  +  SHT31-D", 24, "#53687A")

    # Legend
    legend_y = 178
    items = [("5Vin", "#E5484D"), ("3.3V", "#F08C46"), ("GND", "#1B2430"),
             ("SPI", "#2E9E6B"), ("I2C", "#1D8FA8")]
    lx = 1100
    for name, c in items:
        d.rounded_rectangle([lx * S, legend_y * S, (lx + 34) * S, (legend_y + 8) * S],
                            radius=4 * S, fill=c)
        text(d, lx + 44, legend_y - 8, name, 18, "#53687A")
        lx += 130

    # ESP32 block
    box(d, 150, 230, 570, 790, 24, "#132A3B", "#0B1C2C", 2)
    text(d, 178, 254, "ESP32-S3-N16R8", 27, "#F4F8FC", True)
    text(d, 180, 292, "开发板背面（引脚朝上）", 17, "#9DB4C6")

    for y, label in [(300, "5Vin"), (340, "GND"), (380, "IO10"), (420, "IO8"),
                     (460, "IO9"), (500, "IO11"), (540, "IO12"), (580, "3V3"),
                     (620, "IO13")]:
        pin(d, 570, y, "right", label)

    for x, label in [(190, "3V3"), (260, "GND"), (330, "IO4"), (400, "IO5"),
                     (470, "IO6"), (540, "GND")]:
        pin(d, x, 790, "bottom", label)

    # USB-C input
    line(d, [(70, 300), (140, 300)], "#E5484D", 7)
    d.polygon([xy(142, 300), xy(128, 292), xy(128, 308)], fill="#E5484D")
    text(d, 40, 190, "USB-C 5V / 1A", 18, "#E5484D", True)
    text(d, 40, 216, "与开发板 5Vin 同网", 15, "#7C8FA2")

    # Display block
    box(d, 1050, 230, 1650, 700, 22, "#E6EBF0", "#A9B8C6", 2)
    box(d, 1180, 262, 1600, 610, 8, "#263B4D")
    box(d, 1210, 292, 1570, 580, 4, "#0E1C29")
    text(d, 1210, 304, "2.8\" 240x320", 22, "#D8E6F1", True)
    text(d, 1210, 336, "ILI9341 · SPI", 18, "#96B1C7")
    text(d, 1220, 410, "14:36", 62, "#F4F8FC", True)
    text(d, 1220, 490, "晴  17°", 26, "#FFD166", True)
    text(d, 1050, 720, "屏幕模组背面（引脚朝左）", 18, "#53687A")
    text(d, 1050, 744, "正面朝外安装", 16, "#7C8FA2")

    for y, label in [(280, "VCC"), (320, "GND"), (360, "CS"), (400, "RST"),
                     (440, "DC"), (480, "MOSI"), (520, "SCK"), (560, "LED"),
                     (600, "MISO")]:
        pin(d, 1050, y, "left", label, label_color="#182230")

    wires = [
        (280, "5Vin", "#E5484D", 5, [(570, 300), (720, 300), (720, 280), (1050, 280)]),
        (320, "GND", "#1B2430", 5, [(570, 340), (740, 340), (740, 320), (1050, 320)]),
        (360, "CS", "#F08C46", 4, [(570, 380), (760, 380), (760, 360), (1050, 360)]),
        (400, "RST", "#8E6BC8", 4, [(570, 420), (780, 420), (780, 400), (1050, 400)]),
        (440, "DC", "#3B82C4", 4, [(570, 460), (800, 460), (800, 440), (1050, 440)]),
        (480, "MOSI", "#2E9E6B", 4, [(570, 500), (820, 500), (820, 480), (1050, 480)]),
        (520, "SCK", "#D7A21C", 4, [(570, 540), (840, 540), (840, 520), (1050, 520)]),
        (560, "LED", "#F08C46", 4, [(570, 580), (860, 580), (860, 560), (1050, 560)]),
    ]
    for _, _, color, width, pts in wires:
        line(d, pts, color, width)

    dashed(d, [(570, 620), (880, 620), (880, 600), (1050, 600)], "#9AA9B6", 3)
    text(d, 900, 585, "MISO 可不接", 16, "#7C8FA2")

    for x, y, s in [(608, 292, "5Vin"), (608, 348, "GND"), (608, 390, "CS"),
                    (608, 430, "RST"), (608, 470, "DC"), (608, 510, "MOSI"),
                    (608, 550, "SCK"), (608, 590, "LED 3.3V")]:
        wire_label(d, x, y, s)

    # SHT31 block
    box(d, 150, 930, 570, 1110, 20, "#E6EBF0", "#A9B8C6", 2)
    text(d, 178, 988, "SHT31-D", 25, "#182230", True)
    text(d, 178, 1020, "I2C 温湿度传感器", 17, "#53687A")
    text(d, 178, 1048, "ADDR -> GND = 0x44", 16, "#53687A")

    for x, label in [(190, "VCC"), (260, "GND"), (330, "SDA"), (400, "SCL")]:
        pin(d, x, 930, "top", label, label_color="#182230")

    line(d, [(190, 790), (190, 910)], "#F08C46", 5)
    line(d, [(260, 790), (260, 910)], "#1B2430", 5)
    line(d, [(330, 790), (330, 910)], "#1D8FA8", 4)
    line(d, [(400, 790), (400, 910)], "#1D8FA8", 4)
    wire_label(d, 195, 850, "3.3V")
    wire_label(d, 265, 850, "GND")
    wire_label(d, 335, 850, "SDA")
    wire_label(d, 405, 850, "SCL")

    # Button
    box(d, 760, 930, 1060, 1090, 20, "#E6EBF0", "#A9B8C6", 2)
    text(d, 790, 948, "轻触按键", 24, "#182230", True)
    text(d, 790, 982, "常开，按下接地", 16, "#53687A")
    d.rounded_rectangle([820 * S, 1028 * S, 930 * S, 1052 * S], radius=6 * S, fill="#CBD5DF")
    d.ellipse([850 * S, 1014 * S, 900 * S, 1064 * S], fill="#F7FAFC", outline="#53687A", width=2 * S)
    d.ellipse([842 * S, 1032 * S, 858 * S, 1048 * S], fill="#1B2430")
    d.ellipse([892 * S, 1032 * S, 908 * S, 1048 * S], fill="#1B2430")

    line(d, [(470, 790), (470, 850), (700, 850), (700, 980), (760, 980)], "#2E9E6B", 4)
    line(d, [(540, 790), (540, 870), (720, 870), (720, 1030), (760, 1030)], "#1B2430", 4)
    text(d, 476, 878, "IO6", 16, "#2E9E6B", True)
    text(d, 546, 896, "GND", 16, "#1B2430", True)

    # Notes
    box(d, 1050, 790, 1650, 1110, 20, "#0E2233", None)
    text(d, 1080, 812, "装配注意事项", 24, "#F4F8FC", True)
    notes = [
        "1. 屏幕 VCC 接 5Vin；逻辑、LED 接 3.3V。",
        "2. ESP32、屏幕、SHT31 必须共地。",
        "3. 5Vin/GND 并 470µF；传感器并 100nF。",
        "4. 屏幕 MISO 可不接，触摸引脚不用。",
        "5. 断电接线，检查后再上电。",
        "6. 传感器远离 ESP32 热源，放底部风口。",
        "7. 5Vin 非 GPIO；勿同时外接 5V 与 USB。",
    ]
    yy = 854
    for note in notes:
        text(d, 1080, yy, note, 17, "#C7D8E6")
        yy += 38

    d.rectangle([0, (H - 44) * S, W * S, H * S], fill="#0B1C2C")
    text(d, 80, H - 30, "AERIS / 接线图 v1.0  ·  逻辑电平 3.3V  ·  屏幕供电 5Vin", 17, "#B9CBD9")
    text(d, 1510, H - 30, "示意：以实物丝印为准", 15, "#88A0B4")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    img = img.resize((W, H), Image.LANCZOS)
    img.save(OUT, "PNG")
    print(f"wrote {OUT} ({img.size[0]}x{img.size[1]})")


if __name__ == "__main__":
    main()
