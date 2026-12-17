#!/usr/bin/env python3
"""
Generate the LVGL fonts used by AERIS.

Requirements:
  * Node.js + the lv_font_conv package in tools/font
    (cd tools/font && pnpm add lv_font_conv)
  * A Chinese TTF/OTF.  On Windows the script auto-detects Noto Sans SC
    or Microsoft YaHei.  Pass --font /path/to/font.otf to override.

The UI font contains GB2312 level-1 (3755 common hanzi), printable ASCII
and a few punctuation glyphs.  That covers normal Chinese city names and
weather words; rare characters are intentionally omitted to keep the
firmware small.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "fonts"
FONT_DIR = ROOT / "tools" / "font"
BUILD = FONT_DIR / "build"
CONVERTER = FONT_DIR / "node_modules" / "lv_font_conv" / "lv_font_conv.js"
WRAPPER = ROOT / "tools" / "fontgen.js"

FONT_CANDIDATES = [
    Path(r"C:\Windows\Fonts\Noto Sans SC Medium (TrueType).otf"),
    Path(r"C:\Windows\Fonts\NotoSansSC-VF.ttf"),
    Path(r"C:\Windows\Fonts\msyh.ttc"),
]

BOLD_CANDIDATES = [
    Path(r"C:\Windows\Fonts\Noto Sans SC Bold (TrueType).otf"),
    Path(r"C:\Windows\Fonts\NotoSansSC-VF.ttf"),
    Path(r"C:\Windows\Fonts\msyhbd.ttc"),
]


def find_node() -> str:
    candidates = [
        shutil.which("node"),
        Path(os.environ["DSH_NODE"]) / "node.exe" if os.environ.get("DSH_NODE") else None,
    ]
    for c in candidates:
        if c and Path(c).is_file():
            return str(c)
    raise SystemExit("node.exe not found; install Node.js or pass --node")


def gb2312_level1() -> str:
    chars: list[str] = []
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes((hi, lo)).decode("gb2312")
            except UnicodeDecodeError:
                continue
            chars.append(ch)
    return "".join(dict.fromkeys(chars))


def run(cmd: list[str]) -> None:
    print("+", " ".join(str(x) for x in cmd))
    subprocess.run(cmd, check=True)


def write_symbols(name: str, text: str) -> Path:
    BUILD.mkdir(parents=True, exist_ok=True)
    p = BUILD / name
    p.write_text(text, encoding="utf-8", newline="\n")
    return p


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--node")
    ap.add_argument("--font")
    ap.add_argument("--bold-font")
    args = ap.parse_args()

    node = args.node or find_node()
    if not CONVERTER.is_file():
        raise SystemExit(f"lv_font_conv not installed: {CONVERTER}\n"
                         "Run: cd tools/font && pnpm add lv_font_conv")

    font = Path(args.font) if args.font else next((p for p in FONT_CANDIDATES if p.is_file()), None)
    bold = Path(args.bold_font) if args.bold_font else next((p for p in BOLD_CANDIDATES if p.is_file()), None)
    if not font or not bold:
        raise SystemExit("No suitable Chinese font found; pass --font and --bold-font")

    OUT.mkdir(parents=True, exist_ok=True)
    cjk = gb2312_level1() + "°·—…“”‘’《》、，。！？：；（）【】"
    print(f"UI font: {font}")
    print(f"Hanzi count: {len(gb2312_level1())}")

    cjk_file = write_symbols("cjk.txt", cjk)
    num_file = write_symbols("num44.txt", "0123456789.-°%")
    clock_file = write_symbols("clock64.txt", "-0123456789:")

    run([node, str(WRAPPER), "18", str(font), str(cjk_file),
         str(OUT / "ui_18.c"), "ui_18", "ascii"])
    run([node, str(WRAPPER), "44", str(bold), str(num_file),
         str(OUT / "num_44.c"), "num_44"])
    run([node, str(WRAPPER), "64", str(bold), str(clock_file),
         str(OUT / "clock_64.c"), "clock_64"])  # file includes digits, colon, hyphen
    print("Done.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
