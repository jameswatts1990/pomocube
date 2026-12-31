#!/usr/bin/env python3
"""Check ESP32_S3_Pomodoro/MarkArt.h the way the glass will read it.

A mis-packed mark is silent on hardware: drawIndexedBitmap() draws whatever
indices it is handed, so a run that crosses a row shears the rest of the image
and a stray pixel near the box edge sits against the Marks view's chevrons.
This decodes every mark with the same rules as MarkRunReader in CoreLogic.h
and fails if any mark

- does not decode to exactly MARK_ART_PX rows of MARK_ART_PX pixels,
- has a palette that is not 16 entries with index 0 the ink ground,
- or, across all of them, uses more distinct colours than MARK_COLOUR_POOL -
  the glass's indexed canvas never gives a colour slot back, so this is the
  most the marks may ever spend of its 255,
- draws anything outside the circle scripts/markart.py fits it to,
- or is out of step with the ladder names in CoreLogic.h;

and fails if MarkSprite.h, the web's gzipped copy of the SVGs, does not inflate
to exactly the sprite scripts/marksprite.py makes from docs/images/marks/, or
its key, its ids or its declared size disagree with it. A stale sprite would
show the web an older drawing than the glass, and nothing on either would say.

The life-support icons (LifeArt.h, from scripts/lifeart.py) take the same
route and get the same checks, against their own rules: each decodes to
exactly LIFE_ART_PX square, uses only the indices lifeArtColour() in
CoreLogic.h knows (0, the LIFE_ART_LEVELS shades, the two edges), leaves its
outer ring of pixels bare so the pulse shows round it, comes in
LifeSupportKind's order; and its web template holds only the tokens
Connectivity::appendLifeArt() fills - a shade level, the ground, an id - so a
template the server would serve half-filled fails here instead.

Standard library only, so CI needs nothing installed. scripts/markart.py,
which writes the header, needs numpy and Pillow; this does not.
"""

from __future__ import annotations

import gzip
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import marksprite  # noqa: E402  (standard library only, like this script)

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "ESP32_S3_Pomodoro" / "MarkArt.h"
LIFE_HEADER = ROOT / "ESP32_S3_Pomodoro" / "LifeArt.h"
# CoreLogic.h is split across the Core*.h topic headers it includes.
CORE = sorted((ROOT / "ESP32_S3_Pomodoro").glob("Core*.h"))
INK_565 = 0x10C2
# markart.py fits every drawing inside radius 45 of a 100-unit box. Anti-aliased
# edges and the ordered dither may reach a pixel past that, never more.
FIT_RADIUS = 45.0
TOLERANCE_PX = 1.5


def names(text: str, array: str) -> list[str]:
    m = re.search(array + r"\[[A-Z_]+\]\s*=\s*\{(.*?)\};", text, re.S)
    if not m:
        raise SystemExit(f"{array} not found in CoreLogic.h")
    return re.findall(r'"([^"]+)"', m.group(1))


def sprite_failures(core: str) -> list[str]:
    path = marksprite.SPRITE_HEADER
    if not path.exists():
        return ["MarkSprite.h is missing: run scripts/marksprite.py"]
    text = path.read_text(encoding="utf-8")
    m = re.search(r"MARK_SPRITE_GZ\[(\d+)\] PROGMEM = \{(.*?)\};", text, re.S)
    if not m:
        return ["MarkSprite.h: MARK_SPRITE_GZ missing"]
    packed = bytes(int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", m.group(2)))
    out = []
    if len(packed) != int(m.group(1)):
        out.append(f"MarkSprite.h: {len(packed)} bytes, declared {m.group(1)}")
    try:
        raw = gzip.decompress(packed)
    except OSError as e:
        return out + [f"MarkSprite.h does not inflate: {e}"]
    if raw.decode("utf-8") != marksprite.sprite_text():
        out.append("MarkSprite.h is stale: it is not the sprite docs/images/marks/ "
                   "makes. Run scripts/marksprite.py")
    raw_m = re.search(r"MARK_SPRITE_RAW_BYTES = (\d+)", text)
    if not raw_m or int(raw_m.group(1)) != len(raw):
        out.append("MarkSprite.h: MARK_SPRITE_RAW_BYTES is wrong")
    key_m = re.search(r'MARK_SPRITE_KEY\[\] = "([0-9a-f]{8})"', text)
    if not key_m or int(key_m.group(1), 16) != marksprite.fnv1a32(packed):
        out.append("MarkSprite.h: MARK_SPRITE_KEY is not the bytes' FNV-1a")
    ids_m = re.search(r"MARK_SPRITE_IDS\[MARK_SPRITE_COUNT\] = \{(.*?)\};", text, re.S)
    ids = re.findall(r'"([^"]+)"', ids_m.group(1)) if ids_m else []
    if ids != marksprite.KEYS:
        out.append(f"MarkSprite.h ids {ids} are not {marksprite.KEYS}")
    hours = [n.lower() for n in names(core, "HOUR_MARK_NAMES")]
    if marksprite.HOUR_KEYS != hours:
        out.append(f"marksprite.py hour keys {marksprite.HOUR_KEYS} are not {hours}")
    if len(marksprite.POMODORO_KEYS) != len(names(core, "POMODORO_MARK_NAMES")):
        out.append("marksprite.py has a different number of cairns from CoreLogic.h")
    return out


def core_int(core: str, name: str) -> int | None:
    m = re.search(rf"constexpr uint8_t {name} = (\d+);", core)
    return int(m.group(1)) if m else None


def decode(data: list[int], px: int) -> tuple[list[list[int]] | None, str]:
    rows, row = [], []
    for b in data:
        n, v = (b >> 4) + 1, b & 15
        if len(rows) >= px or len(row) + n > px:
            return None, f"a run crosses the end of row {len(rows)}"
        row += [v] * n
        if len(row) == px:
            rows.append(row)
            row = []
    if len(rows) != px or row:
        return None, f"decodes to {len(rows)} rows and {len(row)} pixels, not {px} x {px}"
    return rows, ""


def life_failures(core: str) -> tuple[list[str], str]:
    if not LIFE_HEADER.exists():
        return ["LifeArt.h is missing: run scripts/lifeart.py"], ""
    text = LIFE_HEADER.read_text(encoding="utf-8")
    out = []
    px_m = re.search(r"LIFE_ART_PX\s*=\s*(\d+)", text)
    levels = core_int(core, "LIFE_ART_LEVELS")
    edge_dark = core_int(core, "LIFE_ART_EDGE_DARK")
    if not px_m or levels is None or edge_dark is None:
        return ["LIFE_ART_PX, LIFE_ART_LEVELS or LIFE_ART_EDGE_DARK missing"], ""
    px = int(px_m.group(1))
    declared = {k: int(n) for k, n in re.findall(r"LIFE_ART_RUNS_(\w+)\[(\d+)\]", text)}
    runs = {k: [int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", body)]
            for k, _, body in re.findall(r"LIFE_ART_RUNS_(\w+)\[(\d+)\] PROGMEM = \{(.*?)\};",
                                         text, re.S)}
    svgs = {k: "".join(re.findall(r'"([^"]*)"', body))
            for k, body in re.findall(r"LIFE_ART_SVG_(\w+)\[\] PROGMEM =(.*?);\n", text, re.S)}
    m = re.search(r"LIFE_SUPPORT_ART\[\] = \{(.*?)\};", text, re.S)
    table = re.findall(r'\{"([^"]+)"', m.group(1)) if m else []
    kinds = re.search(r"enum class LifeSupportKind : uint8_t \{([^}]*)\}", core)
    want = [k.strip().lower() for k in kinds.group(1).split(",")] if kinds else []
    want = ["hydration" if k == "hydration" else k for k in want]
    if table != want:
        out.append(f"LIFE_SUPPORT_ART is {table}, not LifeSupportKind's {want}")
    for key, data in runs.items():
        if len(data) != declared[key]:
            out.append(f"{key}: {len(data)} run bytes, declared {declared[key]}")
        rows, why = decode(data, px)
        if rows is None:
            out.append(f"{key}: {why}")
            continue
        if max(max(r) for r in rows) > edge_dark:
            out.append(f"{key}: an index past LIFE_ART_EDGE_DARK {edge_dark}")
        ring = rows[0] + rows[-1] + [r[0] for r in rows] + [r[-1] for r in rows]
        if any(ring):
            out.append(f"{key}: draws on the outermost pixels of its box")
        if not any(levels in r for r in rows):
            out.append(f"{key}: never reaches the top shade, so has no glint")
        svg = svgs.get(key)
        if svg is None:
            out.append(f"{key}: no LIFE_ART_SVG_{key}")
            continue
        stray = re.sub(r"~[0-%dg]|@\d+" % (levels - 1), "", svg)
        if "~" in stray or "@" in stray:
            out.append(f"{key}: the web template has a token appendLifeArt() cannot fill")
        if "\\" in svg or '"' in svg:
            out.append(f"{key}: the web template needs escaping")
        ids = set(re.findall(r"id='(@\d+)'", svg))
        refs = set(re.findall(r"url\(#(@\d+)\)", svg))
        if refs - ids:
            out.append(f"{key}: the web template refers to {sorted(refs - ids)} it never defines")
    total = sum(len(d) for d in runs.values())
    return out, f"LifeArt.h: {len(runs)} icons decode to {px} x {px}, {total} bytes of runs"


def main() -> int:
    text = HEADER.read_text(encoding="utf-8")
    px_m = re.search(r"MARK_ART_PX\s*=\s*(\d+)", text)
    if not px_m:
        print("MarkArt.h: MARK_ART_PX missing")
        return 1
    px = int(px_m.group(1))
    palettes = {k: [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{4})", body)]
                for k, body in re.findall(r"MARK_PALETTE_(\w+)\[16\] PROGMEM = \{(.*?)\};",
                                          text, re.S)}
    runs = {k: [int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", body)]
            for k, n, body in re.findall(r"MARK_RUNS_(\w+)\[(\d+)\] PROGMEM = \{(.*?)\};",
                                         text, re.S)}
    declared = {k: int(n) for k, n in re.findall(r"MARK_RUNS_(\w+)\[(\d+)\]", text)}

    failures = []
    pool_m = re.search(r"MARK_COLOUR_POOL\s*=\s*(\d+)", text)
    pool = set(c for pal in palettes.values() for c in pal)
    if not pool_m:
        failures.append("MARK_COLOUR_POOL missing")
    elif len(pool) > int(pool_m.group(1)):
        failures.append(f"the marks use {len(pool)} colours, more than "
                        f"MARK_COLOUR_POOL {pool_m.group(1)}")
    limit = FIT_RADIUS / 100.0 * px + TOLERANCE_PX
    centre = px / 2.0
    for key, data in runs.items():
        pal = palettes.get(key)
        if pal is None or len(pal) != 16:
            failures.append(f"{key}: palette is not 16 entries")
            continue
        if pal[0] != INK_565:
            failures.append(f"{key}: palette index 0 is 0x{pal[0]:04X}, not ink 0x{INK_565:04X}")
        if len(data) != declared[key]:
            failures.append(f"{key}: {len(data)} run bytes, declared {declared[key]}")
        x = y = 0
        far = 0.0
        ok = True
        for b in data:
            n, v = (b >> 4) + 1, b & 15
            if y >= px or x + n > px:
                failures.append(f"{key}: a run crosses the end of row {y}")
                ok = False
                break
            if v:
                for i in range(x, x + n):
                    far = max(far, math.hypot(i + 0.5 - centre, y + 0.5 - centre))
            x += n
            if x == px:
                x, y = 0, y + 1
        if ok and (y != px or x != 0):
            failures.append(f"{key}: decodes to {y} rows and {x} pixels, not {px} x {px}")
        if far > limit:
            failures.append(f"{key}: draws {far:.1f} px from the centre, beyond {limit:.1f}")

    core = "".join(p.read_text(encoding="utf-8") for p in CORE)
    for table, array in (("HOUR_MARK_ART", "HOUR_MARK_NAMES"),
                         ("POMODORO_MARK_ART", "POMODORO_MARK_NAMES")):
        m = re.search(table + r"\[\d+\] = \{(.*?)\};", text, re.S)
        art = re.findall(r'\{"([^"]+)"', m.group(1)) if m else []
        if art != names(core, array):
            failures.append(f"{table} names {art} do not match {array} in CoreLogic.h")

    failures += sprite_failures(core)
    life, life_summary = life_failures(core)
    failures += life

    if failures:
        print("MarkArt.h or LifeArt.h failed:")
        for f in failures:
            print("  " + f)
        return 1
    total = sum(len(d) for d in runs.values())
    print(f"MarkArt.h: {len(runs)} marks decode to {px} x {px}, inside the circle, "
          f"{len(pool)} colours, {total} bytes of runs; the sprite matches the SVGs")
    print(life_summary + "; every template token is one appendLifeArt() fills")
    return 0


if __name__ == "__main__":
    sys.exit(main())
