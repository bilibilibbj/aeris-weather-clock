#!/usr/bin/env python3
"""Draw the XPT2046 touch wiring diagram."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "wiring_touch_触摸图.png"
S = 2
W, H = 1600, 900

FONT_MED = r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
FONT_BOLD = r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(FONT_BOLD if bold else FONT_MED, size * S)


def xy(x: float, y: float) -> tuple[int, int]:
    return int(x * S), int(y * S)


def box(draw, x1, y1, x2, y2, radius, fill, outline=None, width=1):
    draw.rounded_rectangle([x1 * S, y1 * S, x2 * S, y2 * S], radius=radius * S,
                           fill=fill, outline=outline, width=max(1, int(width * S)))


def text(draw, x, y, s, size=24, fill="#182230", bold=False, anchor="la"):
    draw.text(xy(x, y), s, font=font(size, bold), fill=fill, anchor=anchor)


def line(draw, pts, fill, width=4):
    draw.line([(x * S, y * S) for x, y in pts], fill=fill,
              width=max(1, int(width * S)), joint="curve")


def pin(draw, x, y, side, label, color="#D6A84B", label_color="#F4F8FC"):
    if side == "right":
        box(draw, x - 20, y - 7, x + 2, y + 7, 2, color)
        text(draw, x - 30, y, label, 19, label_color, False, "rm")
    elif side == "left":
        box(draw, x - 2, y - 7, x + 20, y + 7, 2, color)
        text(draw, x + 30, y, label, 19, label_color, False, "lm")


def main():
    img = Image.new("RGB", (W * S, H * S), "#F7FAFC")
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W * S, 8 * S], fill="#0B1C2C")
    d.ellipse([1280 * S, -180 * S, 1800 * S, 340 * S], fill="#E8F3F8")

    text(d, 70, 46, "AERIS · XPT2046 触摸接线", 46, "#0B1C2C", True)
    text(d, 72, 108, "独立 GPIO 位操作，不占用屏幕 SPI 总线；触摸排针只有 5 根信号", 22, "#53687A")

    # ESP block
    box(d, 130, 200, 520, 730, 24, "#132A3B", "#0B1C2C", 2)
    text(d, 158, 224, "ESP32-S3-N16R8", 26, "#F4F8FC", True)
    text(d, 160, 262, "触摸排针单独走线", 17, "#9DB4C6")

    esp_pins = [
        (380, "IO16"), (430, "IO7"), (480, "IO17"), (530, "IO18"),
        (580, "IO15"),
    ]
    for y, label in esp_pins:
        pin(d, 520, y, "right", label)

    # Touch block
    box(d, 900, 200, 1320, 650, 24, "#E6EBF0", "#A9B8C6", 2)
    text(d, 930, 224, "XPT2046 触摸排针", 25, "#182230", True)
    text(d, 932, 262, "5 根信号，无独立 VCC/GND", 17, "#53687A")

    touch_pins = [
        (380, "T_CLK"), (430, "T_CS"), (480, "T_DIN"), (530, "T_DO"),
        (580, "T_IRQ"),
    ]
    for y, label in touch_pins:
        pin(d, 900, y, "left", label, label_color="#182230")

    wires = [
        (380, "#2E9E6B"), (430, "#D7A21C"), (480, "#3B82C4"),
        (530, "#8E6BC8"), (580, "#E5484D"),
    ]
    for y, color in wires:
        line(d, [(520, y), (900, y)], color, 5)

    labels = [
        (545, 370, "T_CLK"), (545, 420, "T_CS"), (545, 470, "T_DIN"),
        (545, 520, "T_DO"), (545, 570, "T_IRQ"),
    ]
    for x, y, s in labels:
        d.rounded_rectangle([x * S - 3 * S, (y - 12) * S, (x + 60) * S, (y + 12) * S],
                            radius=4 * S, fill="#F7FAFC")
        text(d, x, y, s, 16, "#26384A", False, "lm")

    # Notes
    box(d, 900, 700, 1510, 850, 16, "#0E2233", None)
    text(d, 928, 718, "接线提示", 20, "#F4F8FC", True)
    text(d, 928, 754, "触摸排针只有 T_CLK/T_CS/T_DIN/T_DO/T_IRQ，没有 VCC/GND。", 16, "#C7D8E6")
    text(d, 928, 784, "触摸芯片由屏幕 VCC/GND 供电；T_IRQ 不接时把 TOUCH_USE_IRQ 改成 0。", 16, "#C7D8E6")

    d.rectangle([0, (H - 44) * S, W * S, H * S], fill="#0B1C2C")
    text(d, 70, H - 30, "AERIS / XPT2046 触摸接线 v1.0  ·  逻辑电平 3.3V", 16, "#B9CBD9")
    text(d, 1300, H - 30, "以实物丝印为准", 15, "#88A0B4")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    img.resize((W, H), Image.LANCZOS).save(OUT, "PNG")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
