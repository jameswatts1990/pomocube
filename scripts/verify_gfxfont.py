#!/usr/bin/env python3
"""Render glyphs from a generated GFXfont header as ASCII art.

The bit packing in a GFXfont header is unforgiving: `Adafruit_GFX::drawChar`
walks the bitmap as a byte-indexed, MSB-first, continuous stream and a single
misplaced pad byte turns every later glyph into noise. There is no way to see
that on a device without flashing it, so this decoder reads a header back using
exactly drawChar's traversal and prints what the panel would draw.

Usage:
    python scripts/verify_gfxfont.py ESP32_S3_Pomodoro/FontNunitoBold24pt.h [chars]
"""

import re
import sys


def parse(path):
    text = open(path, encoding="utf-8").read()

    bitmap_block = re.search(r"Bitmaps\[\] PROGMEM = \{(.*?)\};", text, re.S).group(1)
    data = [int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", bitmap_block)]

    glyph_block = re.search(r"Glyphs\[\] PROGMEM = \{(.*?)\};", text, re.S).group(1)
    glyphs = [
        tuple(int(v) for v in row)
        for row in re.findall(
            r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}",
            glyph_block,
        )
    ]

    tail = re.search(r"GFXfont \w+ PROGMEM = \{.*?0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(\d+)",
                     text, re.S)
    first, last, y_advance = int(tail.group(1), 16), int(tail.group(2), 16), int(tail.group(3))
    return data, glyphs, first, last, y_advance


def render(data, glyph):
    offset, width, height, x_advance, x_offset, y_offset = glyph
    rows = []
    bit = 0
    bo = offset
    bits = 0
    for _ in range(height):
        line = []
        for _ in range(width):
            if not (bit & 7):
                bits = data[bo]
                bo += 1
            line.append("#" if bits & 0x80 else ".")
            bits = (bits << 1) & 0xFF
            bit += 1
        rows.append("".join(line))
    return rows, x_advance, x_offset, y_offset


def main():
    path = sys.argv[1]
    # An explicit empty string means "check the accounting, draw nothing",
    # which is how CI calls this.
    wanted = sys.argv[2] if len(sys.argv) > 2 else None
    data, glyphs, first, last, y_advance = parse(path)

    print(f"{path}: 0x{first:02X}-0x{last:02X}, {len(glyphs)} glyphs, "
          f"{len(data)} bitmap bytes, yAdvance {y_advance}")

    total = sum(((g[1] * g[2]) + 7) // 8 for g in glyphs)
    if total != len(data):
        print(f"  MISMATCH: glyph sizes sum to {total} bytes, array holds {len(data)}")
    else:
        print(f"  OK: glyph byte accounting agrees ({total} bytes)")

    for index, glyph in enumerate(glyphs):
        code = first + index
        if wanted is not None and chr(code) not in wanted:
            continue
        rows, x_advance, x_offset, y_offset = render(data, glyph)
        print(f"\n'{chr(code)}' 0x{code:02X}  {glyph[1]}x{glyph[2]}  "
              f"xAdvance {x_advance}  xOffset {x_offset}  yOffset {y_offset}")
        for row in rows:
            print("   " + row)


if __name__ == "__main__":
    main()
