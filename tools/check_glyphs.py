#!/usr/bin/env python3
"""Check that every CJK character used by the firmware exists in ui_18.c."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / "src" / "fonts" / "ui_18.c"
SOURCES = list((ROOT / "src").glob("*.cpp")) + list((ROOT / "src").glob("*.h")) + [
    ROOT / "config.h"
]

CJK = re.compile(r"[\u3400-\u9fff\uf900-\ufaff]")


def gb2312_level1() -> set[str]:
    chars: set[str] = set()
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                chars.add(bytes((hi, lo)).decode("gb2312"))
            except UnicodeDecodeError:
                pass
    return chars


def main() -> int:
    allowed = gb2312_level1()
    used: dict[str, set[str]] = {}
    for path in SOURCES:
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8")
        found = set(CJK.findall(text))
        if found:
            used[str(path.relative_to(ROOT))] = found

    all_used = set().union(*used.values()) if used else set()
    missing = sorted(all_used - allowed)
    print(f"source files: {len(used)}")
    print(f"unique hanzi used: {len(all_used)}")
    print(f"gb2312 level-1 glyphs: {len(allowed)}")

    if missing:
        print("MISSING from the generated UI font:")
        for ch in missing:
            where = [p for p, chars in used.items() if ch in chars]
            print(f"  {ch} U+{ord(ch):04X}  {', '.join(where)}")
        return 1

    font_text = FONT.read_text(encoding="utf-8")
    font_codes = set(int(x, 16) for x in re.findall(r"U\+([0-9A-Fa-f]{4,6})", font_text))
    absent = sorted(ch for ch in all_used if ord(ch) not in font_codes)
    if absent:
        print("Hanzi are in GB2312 but not present in ui_18.c:")
        print("  " + " ".join(f"{ch}(U+{ord(ch):04X})" for ch in absent))
        return 1

    print("OK: all source hanzi are present in src/fonts/ui_18.c")
    return 0


if __name__ == "__main__":
    sys.exit(main())
