#!/usr/bin/env python3
"""Draw the focus lock's mark: the one mark (DESIGN.md 5) as a padlock.

    python scripts/focuslockicons.py

The Pomocube mark is an ink disc carrying a lime ring open at the top, haloed
in translucent lime. The focus lock wears it as the body of a padlock, with an
ink shackle over the top inside the same halo - the ring reads as the dial of
a combination lock, so the mark is still the mark and the shape says "lock".

Two states, because the toolbar button is the one place the owner glances at:

- closed: the shackle seated in the body. The lock is holding sites back.
- open: the shackle lifted and its left leg out. Watching, on a break, or
  not set up.

Writes into web/focus-extension:

- icon{16,32,48,128}.png and icon-open{16,32}.png - the manifest's icons and
  the two toolbar states. Chrome will not take an SVG for either.
- mark.svg and mark-open.svg - the same geometry as SVG, and mark.js, which
  holds both for the pages to set inline, so a page can lift the disc off a
  dark ground as the web app's --brand-disc does. One geometry above draws
  all of them, so the toolbar and the pages cannot drift apart.

And into ESP32_S3_Pomodoro, LockMark.h: the shut mark as two string-literal
macros, so the web app's focus link pages and the /focus figure of the
browser toolbar draw the very padlock the add-on wears.

The PNGs keep their transparency: a toolbar is light or dark at the browser's
whim, and the halo is what keeps an ink shackle visible on a dark one, which
is why it is at the brand mark's web strength (.5) rather than the app icon's.

Standard library only, as the other generators are: each pixel is sampled
eight by eight and written with zlib. Run it after changing the geometry and
commit what it writes.
"""

from __future__ import annotations

import json
import math
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "web" / "focus-extension"
SKETCH = ROOT / "ESP32_S3_Pomodoro"

INK = (0x14, 0x19, 0x16)
LIME = (0xDF, 0xFF, 0x72)
HALO_ALPHA = 0.5

# In a 64-unit box, y down. The disc and ring keep /icon.svg's proportions
# (disc r27, ring r19 wide 6, halo r31), scaled to a disc of r20 so a shackle
# fits above it.
CX, CY = 32.0, 40.5
DISC_R = 20.0
HALO = 3.0
RING_R = DISC_R * 19.0 / 27.0
RING_HALF = DISC_R * 3.0 / 27.0
# /icon.svg's gap: its caps sit at (24.5, 14.6) and (39.5, 14.6) about (32, 32).
GAP_FROM = math.atan2(14.6 - 32.0, 24.5 - 32.0)
GAP_TO = math.atan2(14.6 - 32.0, 39.5 - 32.0)
CAP_A = (CX + RING_R * math.cos(GAP_FROM), CY + RING_R * math.sin(GAP_FROM))
CAP_B = (CX + RING_R * math.cos(GAP_TO), CY + RING_R * math.sin(GAP_TO))

SHACKLE_R = 11.0  # centre line
SHACKLE_HALF = 3.0
# Thinner round the shackle than the disc, so the halo does not fill the
# opening under the arch and close the lock into a blob at 16 px.
SHACKLE_HALO = 2.0
# (arch centre y, left leg's lower end, right leg's lower end). A leg that
# ends inside the disc is hidden by it; the open shackle's left leg stops
# above the body, which is the whole of "unlocked".
STATES = {
    "closed": (21.0, 26.0, 26.0),
    "open": (14.0, 16.0, 26.0),
}


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy or 1)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def shackle_dist(x, y, state):
    arch_y, left_end, right_end = STATES[state]
    if y <= arch_y:
        arch = abs(math.hypot(x - CX, y - arch_y) - SHACKLE_R)
    else:
        arch = float("inf")
    left = seg_dist(x, y, CX - SHACKLE_R, arch_y, CX - SHACKLE_R, left_end)
    right = seg_dist(x, y, CX + SHACKLE_R, arch_y, CX + SHACKLE_R, right_end)
    return min(arch, left, right)


def sample(x, y, state):
    """(colour, alpha) of the topmost layer at (x, y), or None."""
    r = math.hypot(x - CX, y - CY)
    if r <= DISC_R:
        if RING_R - RING_HALF <= r <= RING_R + RING_HALF:
            angle = math.atan2(y - CY, x - CX)
            if not (GAP_FROM < angle < GAP_TO):
                return LIME, 1.0
        for cx, cy in (CAP_A, CAP_B):
            if math.hypot(x - cx, y - cy) <= RING_HALF:
                return LIME, 1.0
        return INK, 1.0
    d = shackle_dist(x, y, state)
    if d <= SHACKLE_HALF:
        return INK, 1.0
    if r <= DISC_R + HALO or d <= SHACKLE_HALF + SHACKLE_HALO:
        return LIME, HALO_ALPHA
    return None


def draw(size, state):
    scale = 64.0 / size
    n = 8
    rows = []
    for py in range(size):
        row = bytearray([0])
        for px in range(size):
            pr = pg = pb = pa = 0.0
            for sy in range(n):
                for sx in range(n):
                    hit = sample((px + (sx + 0.5) / n) * scale, (py + (sy + 0.5) / n) * scale, state)
                    if hit:
                        (cr, cg, cb), a = hit
                        pr += cr * a
                        pg += cg * a
                        pb += cb * a
                        pa += a
            k = n * n
            a = pa / k
            if a > 0:
                row += bytes((round(pr / pa), round(pg / pa), round(pb / pa), round(a * 255)))
            else:
                row += b"\0\0\0\0"
        rows.append(bytes(row))
    return png(size, b"".join(rows))


def png(size, raw):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def fmt(v):
    return ("%.2f" % v).rstrip("0").rstrip(".")


def shackle_path(state):
    arch_y, left_end, right_end = STATES[state]
    lx, rx = CX - SHACKLE_R, CX + SHACKLE_R
    return "M%s %sV%sa%s %s 0 0 1 %s 0V%s" % (
        fmt(lx), fmt(left_end), fmt(arch_y), fmt(SHACKLE_R), fmt(SHACKLE_R),
        fmt(2 * SHACKLE_R), fmt(right_end))


def shapes(state):
    """The mark's elements without the <svg> around them. The disc and shackle
    take class names so a page can lift them off its own dark ground, as the
    web app's --brand-disc does."""
    ring = "M%s %sA%s %s 0 1 0 %s %s" % (
        fmt(CAP_A[0]), fmt(CAP_A[1]), fmt(RING_R), fmt(RING_R), fmt(CAP_B[0]), fmt(CAP_B[1]))
    return (
        "<g class='lock-halo' fill='#dfff72' stroke='#dfff72' opacity='%s'>"
        "<circle cx='%s' cy='%s' r='%s' stroke='none'/>"
        "<path d='%s' fill='none' stroke-width='%s' stroke-linecap='round'/></g>"
        "<path class='lock-body' d='%s' fill='none' stroke='#141916' stroke-width='%s' stroke-linecap='round'/>"
        "<circle class='lock-body' cx='%s' cy='%s' r='%s' fill='#141916'/>"
        "<path d='%s' fill='none' stroke='#dfff72' stroke-width='%s' stroke-linecap='round'/>" % (
            fmt(HALO_ALPHA), fmt(CX), fmt(CY), fmt(DISC_R + HALO), shackle_path(state),
            fmt(2 * (SHACKLE_HALF + SHACKLE_HALO)), shackle_path(state), fmt(2 * SHACKLE_HALF),
            fmt(CX), fmt(CY), fmt(DISC_R), ring, fmt(2 * RING_HALF)))


def svg(state):
    return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'>%s</svg>\n" % shapes(state)


def header():
    # Single quotes throughout, so the shapes sit in a C literal unescaped.
    assert '"' not in shapes("closed") and "\\" not in shapes("closed")
    return (
        "// Generated by scripts/focuslockicons.py - never hand-edited.\n"
        "// The focus lock's mark, shut, for the web app. String-literal macros so\n"
        "// they join the literals around them at compile time and cost no heap:\n"
        "// LOCK_MARK_SHAPES inside an SVG of its own (the /focus toolbar figure),\n"
        "// LOCK_MARK_SVG inline in a page, where .lock-mark in the sheet lifts the\n"
        "// disc off the dark ground with --brand-disc.\n"
        "#pragma once\n\n"
        "#define LOCK_MARK_SHAPES \"%s\"\n\n"
        "#define LOCK_MARK_SVG \\\n"
        "  \"<svg class='lock-mark' viewBox='0 0 64 64' aria-hidden='true' focusable='false'>\" \\\n"
        "  LOCK_MARK_SHAPES \"</svg>\"\n" % shapes("closed"))


def main() -> int:
    for size in (16, 32, 48, 128):
        (OUT / ("icon%d.png" % size)).write_bytes(draw(size, "closed"))
    for size in (16, 32):
        (OUT / ("icon-open%d.png" % size)).write_bytes(draw(size, "open"))
    (OUT / "mark.svg").write_text(svg("closed"), encoding="utf-8")
    (OUT / "mark-open.svg").write_text(svg("open"), encoding="utf-8")
    (OUT / "mark.js").write_text(
        "// Generated by scripts/focuslockicons.py - never hand-edited.\n"
        "// The lock's mark, shut and open, for the pages to set inline.\n"
        "const LOCK_MARKS = {\n  closed: %s,\n  open: %s,\n};\n" % (
            json.dumps(svg("closed").strip()), json.dumps(svg("open").strip())),
        encoding="utf-8")
    (SKETCH / "LockMark.h").write_text(header(), encoding="utf-8")
    print("focus lock mark written to %s and %s" % (OUT, SKETCH / "LockMark.h"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
