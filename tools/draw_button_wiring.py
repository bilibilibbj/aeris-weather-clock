#!/usr/bin/env python3
"""Draw a 4-pin tactile switch wiring note."""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "button_4pin_接线.png"
S = 2
W, H = 1400, 900

FONT_MED = r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"
FONT_BOLD = r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"


def font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(FONT_BOLD if bold else FONT_MED, size * S)


def xy(x, y):
    return int(x * S), int(y * S)


def box(d, x1, y1, x2, y2, r, fill, outline=None, width=1):
    d.rounded_rectangle([x1 * S, y1 * S, x2 * S, y2 * S], radius=r * S,
                        fill=fill, outline=outline, width=max(1, int(width * S)))


def text(d, x, y, s, size=20, fill="#182230", bold=False, anchor="la"):
    d.text(xy(x, y), s, font=font(size, bold), fill=fill, anchor=anchor)


def line(d, pts, fill, width=4):
    d.line([(x * S, y * S) for x, y in pts], fill=fill, width=max(1, int(width * S)),
           joint="curve")


def main():
    img = Image.new("RGB", (W * S, H * S), "#F7FAFC")
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W * S, 8 * S], fill="#0B1C2C")
    d.ellipse([1100 * S, -160 * S, 1600 * S, 320 * S], fill="#E8F3F8")

    text(d, 60, 42, "4 脚轻触按键 · 接线说明", 42, "#0B1C2C", True)
    text(d, 62, 100, "4 个脚不是 4 个独立接点；内部只有 A、B 两个节点。", 20, "#53687A")

    # Switch body
    box(d, 170, 300, 450, 520, 18, "#E6EBF0", "#53687A", 2)
    text(d, 195, 318, "6×6 轻触开关", 20, "#182230", True)
    text(d, 195, 348, "顶视图（示意）", 15, "#7C8FA2")

    # 4 legs
    legs = [(150, 330), (150, 490), (470, 330), (470, 490)]
    for x, y in legs:
        d.rounded_rectangle([(x - 10) * S, (y - 8) * S, (x + 10) * S, (y + 8) * S],
                            radius=3 * S, fill="#D6A84B")

    # group A left, group B right
    line(d, [(150, 330), (135, 330), (135, 490), (150, 490)], "#E5484D", 4)
    line(d, [(470, 330), (485, 330), (485, 490), (470, 490)], "#1D8FA8", 4)
    text(d, 120, 280, "A 组", 18, "#E5484D", True)
    text(d, 470, 280, "B 组", 18, "#1D8FA8", True)

    # internal connection hint
    line(d, [(190, 320), (190, 360), (230, 360)], "#E5484D", 3)
    line(d, [(190, 500), (190, 460), (230, 460)], "#E5484D", 3)
    line(d, [(430, 320), (430, 360), (390, 360)], "#1D8FA8", 3)
    line(d, [(430, 500), (430, 460), (390, 460)], "#1D8FA8", 3)
    # button contact symbol
    line(d, [(230, 410), (270, 410)], "#E5484D", 4)
    line(d, [(350, 410), (390, 410)], "#1D8FA8", 4)
    line(d, [(270, 410), (300, 380), (330, 410)], "#53687A", 3)
    text(d, 300, 430, "按下导通", 14, "#53687A", False, "ma")

    # ESP block
    box(d, 820, 260, 1290, 570, 22, "#132A3B", "#0B1C2C", 2)
    text(d, 848, 284, "ESP32-S3-N16R8", 24, "#F4F8FC", True)
    text(d, 850, 320, "内部上拉，按下为低", 16, "#9DB4C6")

    # ESP pins on left
    for y, label, color in [(400, "GPIO6", "#F4F8FC"), (480, "GND", "#F4F8FC")]:
        d.rounded_rectangle([(820 - 20) * S, (y - 7) * S, (820 + 2) * S, (y + 7) * S],
                            radius=2 * S, fill="#D6A84B")
        text(d, 850, y, label, 19, color, False, "lm")

    # wires from switch groups to ESP; route around the body, not through it
    line(d, [(150, 330), (150, 240), (620, 240), (620, 400), (820, 400)],
         "#2E9E6B", 5)
    line(d, [(470, 330), (590, 330), (590, 480), (820, 480)],
         "#1B2430", 5)
    text(d, 640, 230, "A 组 → GPIO6", 16, "#2E9E6B", True)
    text(d, 610, 500, "B 组 → GND", 16, "#1B2430", True)

    # Notes
    box(d, 80, 610, 1290, 820, 18, "#0E2233", None)
    text(d, 110, 630, "接线要点", 22, "#F4F8FC", True)
    notes = [
        "1. 4 个脚内部分成 A/B 两组，同组两脚常通；按下时 A、B 才导通。",
        "2. 从 A 组任取一脚接 GPIO6，从 B 组任取一脚接 GND；不要同组两脚分别接信号和地。",
        "3. 用万用表确认：不按，同组两脚蜂鸣；按下，两组之间蜂鸣。",
        "4. 代码用 INPUT_PULLUP，不需要外部上拉；可选 100nF 跨 GPIO6–GND 做硬件消抖。",
    ]
    yy = 670
    for n in notes:
        text(d, 110, yy, n, 16, "#C7D8E6")
        yy += 34

    d.rectangle([0, (H - 38) * S, W * S, H * S], fill="#0B1C2C")
    text(d, 60, H - 26, "AERIS / 4 脚按键接线  ·  仅需两个电气连接  ·  以万用表实测分组为准", 15, "#B9CBD9")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    img.resize((W, H), Image.LANCZOS).save(OUT, "PNG")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
