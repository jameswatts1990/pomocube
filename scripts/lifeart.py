#!/usr/bin/env python3
"""Draw the life-support icons and write ESP32_S3_Pomodoro/LifeArt.h.

The marks' route (scripts/markart.py), taken by the four reminder icons: each
is drawn here, in code, as a small lit scene of filled shapes, and one scene
feeds both surfaces.

What differs from the marks is the ground. A mark always sits on ink; a
reminder sits on a ground that pulses from ink to its colour and back
(lifePulseTone() in CoreLogic.h), so its art cannot be anti-aliased against
one colour and cannot carry colours of its own either - the manual reminder's
colour is the owner's, and unknown until the glass draws it. So each icon is
drawn as a SHADE MAP: grey levels, 0 the deepest shadow and 1 the glint, which
the glass and the web both colour at the moment they draw through
lifeArtShade(), a ramp built from the reminder's own colour. The bitmap holds
three kinds of index:

- 0, nothing: skipped, so the pulse shows through, as it does through the eye's
  pupil;
- 1..LIFE_ART_LEVELS, a shade level;
- LIFE_ART_EDGE_LIGHT and LIFE_ART_EDGE_DARK, an edge pixel about half
  covered, which the glass blends with the tone it is painting that frame. That
  is how an edge is softened over a ground that will not hold still, at one
  slot per tone rather than an alpha channel.

The web gets the same scene as an SVG template: every colour in it is a level
token (~0 to ~8, or ~g for the ground) and every id carries an @ the server
replaces, so one template serves every reminder, every colour an owner picks,
and several copies on one page. LIFE_ART_LEVELS and the edge indices are read
from CoreLogic.h, which owns the ramp, so the two cannot disagree.

Requires numpy and Pillow, which only whoever changes the art needs; the
generated header is committed and scripts/verify_markart.py checks it with the
standard library alone.

    python scripts/lifeart.py            # write LifeArt.h and the review sheet
    python scripts/lifeart.py --sheet-only

DESIGN.md 20 has the reasoning behind the look.
"""

from __future__ import annotations

import argparse
import math
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import markart as M  # noqa: E402  (its renderer, so the two families light alike)

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "ESP32_S3_Pomodoro" / "LifeArt.h"
# CoreLogic.h is split across the Core*.h topic headers it includes.
CORE = sorted((ROOT / "ESP32_S3_Pomodoro").glob("Core*.h"))
SHEET = ROOT / "docs" / "images" / "life-art-sheet.png"

PX = 64          # LIFE_ART_PX: the old 56 px box, plus the reach of the legs
SS = 8           # rendered at 512 px and box-filtered down
# A pixel at least this covered is solid; between this and EDGE_MIN it is an
# edge, blended with the ground; below EDGE_MIN it is ground.
SOLID_MIN = 0.72
EDGE_MIN = 0.28
EDGE_SPLIT = 0.55   # an edge pixel this light or lighter takes the light edge
DITHER = 0.5
U = 100 / PX     # 100-unit box per glass pixel


def core_constant(name: str) -> int:
    m = re.search(rf"constexpr uint8_t {name} = (\d+);", "".join(p.read_text(encoding="utf-8") for p in CORE))
    if not m:
        raise SystemExit(f"{name} not found in CoreLogic.h")
    return int(m.group(1))


LEVELS = core_constant("LIFE_ART_LEVELS")
EDGE_LIGHT = core_constant("LIFE_ART_EDGE_LIGHT")
EDGE_DARK = core_constant("LIFE_ART_EDGE_DARK")


# ---------------------------------------------------------------------------
# Shapes: each carries the polygon the rasteriser fills and the SVG element
# the web draws, built from the same numbers - so a circle is a <circle> and
# a limb two arcs and two lines, rather than the 48-point polygons markart.py
# writes. The icons are inlined into pages, not served as one cached sprite,
# so their size is paid on every load.
# ---------------------------------------------------------------------------

def p(x, y):
    """The glass icons' own coordinates - pixels from the icon's centre - in
    the 100-unit box. The shapes keep the proportions that were tuned for the
    size when these were flat primitives."""
    return (50 + x * U, 50 + y * U)


def r_(r):
    return r * U


def num(v):
    return f"{round(v, 1):g}"


def xy(q):
    return f"{num(q[0])} {num(q[1])}"


class Shape:
    def __init__(self, pts, svg):
        self.pts = pts
        self.svg = svg   # an element with {a} where its attributes go


def circle(c, r, n=48):
    pts = [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + r * math.sin(2 * math.pi * i / n))
           for i in range(n)]
    return Shape(pts, f'<circle cx="{num(c[0])}" cy="{num(c[1])}" r="{num(r)}"{{a}}/>')


def ellipse(c, rx, ry, n=48):
    pts = [(c[0] + rx * math.cos(2 * math.pi * i / n), c[1] + ry * math.sin(2 * math.pi * i / n))
           for i in range(n)]
    return Shape(pts, f'<ellipse cx="{num(c[0])}" cy="{num(c[1])}" rx="{num(rx)}" '
                      f'ry="{num(ry)}"{{a}}/>')


class Outline:
    """Lines and circular arcs. An arc is given by centre, radius and angles
    (radians, y down, so increasing is clockwise on the page), and starts where
    the path already is."""

    def __init__(self, start):
        self.pts = [start]
        self.d = [f"M{xy(start)}"]

    def line(self, q):
        self.pts.append(q)
        self.d.append(f"L{xy(q)}")
        return self

    def arc(self, c, r, a0, a1):
        steps = max(4, int(abs(a1 - a0) / math.pi * 24))
        for i in range(1, steps + 1):
            a = a0 + (a1 - a0) * i / steps
            self.pts.append((c[0] + r * math.cos(a), c[1] + r * math.sin(a)))
        large = 1 if abs(a1 - a0) > math.pi else 0
        sweep = 1 if a1 > a0 else 0
        self.d.append(f"A{num(r)} {num(r)} 0 {large} {sweep} {xy(self.pts[-1])}")
        return self

    def shape(self):
        return Shape(self.pts, f'<path d="{"".join(self.d)}Z"{{a}}/>')


def on(c, r, a):
    return (c[0] + r * math.cos(a), c[1] + r * math.sin(a))


def taper(a, b, ra, rb):
    """Two circles joined along their outer tangents: a limb that narrows."""
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    d = math.hypot(b[0] - a[0], b[1] - a[1])
    phi = math.acos(max(-1.0, min(1.0, (ra - rb) / d)))
    return (Outline(on(a, ra, ang + phi))
            .arc(a, ra, ang + phi, ang + 2 * math.pi - phi)
            .line(on(b, rb, ang - phi))
            .arc(b, rb, ang - phi, ang + phi)
            .shape())


def rad(a):
    return math.radians(a)


# ---------------------------------------------------------------------------
# Scene: shapes with grey fills
# ---------------------------------------------------------------------------

def g(v):
    v = max(0.0, min(1.0, v))
    return (round(v * 255),) * 3


class Scene:
    def __init__(self):
        self.items = []   # (shape, fill, opacity, clip shape)
        self.hole = None  # a circle cut through to the ground: (centre, r)

    def add(self, shape, fill, opacity=1.0, clip=None):
        self.items.append((shape, fill, opacity, clip))


LX, LY = M.SCREEN_LIGHT   # the marks' light, on the page: upper left


def across(a, b, r, lo, mid, hi):
    """A cylinder's light: a gradient across the axis, lit side towards the
    light, a bright band a quarter in and a little light thrown back at the
    shadowed edge."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    m = math.hypot(dx, dy) or 1
    nx, ny = -dy / m, dx / m
    if nx * LX + ny * LY < 0:
        nx, ny = -nx, -ny
    cx, cy = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
    return M.Grad("lin", (cx + nx * r, cy + ny * r, cx - nx * r, cy - ny * r),
                  [(0, g(mid + 0.12), 1), (0.25, g(hi), 1), (0.5, g(mid + 0.04), 1),
                   (0.86, g(lo), 1), (1, g(lo + 0.1), 1)])


def limb(sc, a, b, ra, rb, lo=0.22, mid=0.62, hi=0.98):
    s = taper(a, b, ra, rb)
    sc.add(s, across(a, b, max(ra, rb), lo, mid, hi))
    return s


def sphere(sc, c, r, lo=0.22, mid=0.62, hi=1.0, spec=True):
    sc.add(circle(c, r), M.Grad("rad", (c[0] - 0.38 * r, c[1] - 0.42 * r, 1.45 * r, 1.45 * r),
                                [(0, g(hi), 1), (0.28, g(mid + 0.18), 1),
                                 (0.62, g(mid), 1), (1, g(lo), 1)]))
    if spec:
        sc.add(circle((c[0] - 0.36 * r, c[1] - 0.4 * r), 0.22 * r), g(1.0), 0.9)


# -- the four ---------------------------------------------------------------

def stretch():
    """Someone reaching up with both arms - the pose the flat icon settled on,
    after a flexed arm read as a thumb and arms out level as a star jump.

    Lit, the first version read oddly: every limb the same weight and melting
    into the torso, ball hands that looked like knobs, the head sunk between
    the arms. So the limbs taper, shoulder to a soft point at the wrist; the
    torso is wider at the shoulders than the hips; a dark seam, the torso's
    own outline grown a little and clipped to each limb, parts them where they
    cross; and the head sits clear above the shoulders."""
    sc = Scene()
    legs = [limb(sc, p(s * 2.6, 8), p(s * 9.5, 27), r_(4.3), r_(2.9), lo=0.18, mid=0.52)
            for s in (-1, 1)]
    arms = [limb(sc, p(s * 5.5, -7.5), p(s * 19.5, -28), r_(4.0), r_(2.5)) for s in (-1, 1)]
    top, hip = p(0, -6.5), p(0, 9)
    seam = taper(top, hip, r_(6.6) + 2.4, r_(4.6) + 2.4)
    for under in arms + legs:
        sc.add(seam, g(0.1), 0.85, clip=under)
    sc.add(taper(top, hip, r_(6.6), r_(4.6)), across(top, hip, r_(6.6), 0.22, 0.62, 0.98))
    sphere(sc, p(0, -19), r_(6.2), lo=0.3, mid=0.66)
    return sc


def drop():
    """A drop of water seen as glass: lit on the upper left, darkening to the
    right, with the light it gathers pooled low on the far side and a curved
    window highlight where the flat icon had its cut. The outline is the flat
    icon's: a circle with a point pulled along its tangents."""
    sc = Scene()
    c, r = p(0, 7), r_(17)
    body = Outline(p(0, -27)).line(on(c, r, rad(-30))).arc(c, r, rad(-30), rad(210)).shape()
    sc.add(body, M.Grad("rad", (c[0] - 0.35 * r, c[1] - 0.5 * r, 1.7 * r, 1.9 * r),
                        [(0, g(0.9), 1), (0.35, g(0.6), 1), (0.75, g(0.32), 1), (1, g(0.12), 1)]))
    pool = (c[0] + 0.25 * r, c[1] + 0.45 * r)
    sc.add(ellipse(pool, 0.55 * r, 0.32 * r),
           M.Grad("rad", (pool[0], pool[1] + 0.05 * r, 0.6 * r, 0.36 * r),
                  [(0, g(1.0), 0.85), (1, g(1.0), 0)]))
    window = (Outline(on(c, 0.78 * r, rad(195))).arc(c, 0.78 * r, rad(195), rad(250))
              .line(on(c, 0.56 * r, rad(250))).arc(c, 0.56 * r, rad(250), rad(195)).shape())
    sc.add(window, g(1.0), 0.95)
    sc.add(circle(p(-6, -9), r_(2.2)), g(1.0))
    return sc


def eye():
    """An eye, for the 20-20-20 rule. Each lid is a slice of a ring centred
    off the other side of the eye (the flat icon's geometry), now a lit rim
    over a shaded eyeball, the upper lid casting a little shadow. The iris is
    a lens, dark at its rim with light gathered opposite the light; the pupil
    is a hole through to the ground, as it always was."""
    sc = Scene()
    up, lo = p(0, 19), p(0, -19)
    a_up0, a_up1 = rad(220.9), rad(319.1)
    a_lo0, a_lo1 = rad(40.9), rad(139.1)
    almond = (Outline(on(up, r_(29), a_up0)).arc(up, r_(29), a_up0, a_up1)
              .arc(lo, r_(29), a_lo0, a_lo1).shape())
    sc.add(almond, M.Grad("lin", (*p(0, -10), *p(0, 10)),
                          [(0, g(0.45), 1), (0.3, g(0.85), 1), (0.65, g(0.95), 1), (1, g(0.7), 1)]))
    ic, ir = p(0, 0), r_(10.5)
    sc.add(circle(ic, ir), M.Grad("rad", (ic[0] + 0.25 * ir, ic[1] + 0.3 * ir, 1.25 * ir, 1.25 * ir),
                                  [(0, g(0.6), 1), (0.55, g(0.32), 1), (1, g(0.1), 1)]))
    shadow = (Outline(on(up, r_(29), a_up0)).arc(up, r_(29), a_up0, a_up1)
              .line(on(up, r_(25), rad(315))).arc(up, r_(25), rad(315), rad(225)).shape())
    sc.add(shadow, g(0.2), 0.5)
    rim_up = (Outline(on(up, r_(32), a_up0)).arc(up, r_(32), a_up0, a_up1)
              .line(on(up, r_(26.5), rad(318))).arc(up, r_(26.5), rad(318), rad(222)).shape())
    rim_lo = (Outline(on(lo, r_(32), a_lo0)).arc(lo, r_(32), a_lo0, a_lo1)
              .line(on(lo, r_(26.5), rad(138))).arc(lo, r_(26.5), rad(138), rad(42)).shape())
    sc.add(rim_up, M.Grad("lin", (*p(0, -13), *p(0, -7)), [(0, g(1.0), 1), (1, g(0.6), 1)]))
    sc.add(rim_lo, M.Grad("lin", (*p(0, 7), *p(0, 13)), [(0, g(0.4), 1), (1, g(0.75), 1)]))
    for s in (-1, 1):
        sphere(sc, p(s * 22, 0), r_(3), spec=False, lo=0.5)
    sc.add(circle(p(-3.5, -3.5), r_(2.4)), g(1.0))
    sc.hole = (ic, r_(4.2))
    return sc


def bell():
    """The manual reminder's, and deliberately generic: its subject is whatever
    the owner named it, so the mark says "you asked to be reminded". A bell
    turned on a lathe: a dome flaring to its rim, lit as metal is, in a band
    down the left; the mouth seen from a little below; the clapper and the
    crown as small spheres."""
    sc = Scene()
    flare = [(13 + 6 * t ** 1.8, -4 + 17 * t) for t in np.linspace(0, 1, 7)]
    path = Outline(p(-flare[-1][0], flare[-1][1]))
    for x, y in reversed(flare[:-1]):
        path.line(p(-x, y))
    path.arc(p(0, -4), r_(13), rad(180), rad(360))
    for x, y in flare[1:]:
        path.line(p(x, y))
    x1, x2 = p(-19, 0)[0], p(19, 0)[0]
    sc.add(path.shape(), M.Grad("lin", (x1, 0, x2, 0),
                                [(0, g(0.5), 1), (0.22, g(0.98), 1), (0.4, g(0.8), 1),
                                 (0.75, g(0.38), 1), (1, g(0.5), 1)]))
    shine = p(-6, -9)
    sc.add(circle(shine, r_(3.5)), M.Grad("rad", (*shine, r_(3.5), r_(3.5)),
                                          [(0, g(1), 1), (1, g(1), 0)]))
    sc.add(ellipse(p(0, 14.5), r_(19.5), r_(3.6)), g(0.08))
    sc.add(ellipse(p(0, 13.2), r_(21), r_(3.6)),
           M.Grad("lin", (p(-21, 0)[0], 0, p(21, 0)[0], 0),
                  [(0, g(0.55), 1), (0.25, g(1.0), 1), (0.6, g(0.7), 1), (1, g(0.35), 1)]))
    sc.add(ellipse(p(0, 13.9), r_(16.5), r_(2.2)), g(0.12))
    sphere(sc, p(0, 21), r_(5))
    sphere(sc, p(0, -20), r_(3.6), lo=0.35)
    return sc


# In LifeSupportKind order: Stretch, Hydration, Screen, Manual.
ICONS = [("STRETCH", stretch), ("HYDRATION", drop), ("SCREEN", eye), ("MANUAL", bell)]


# ---------------------------------------------------------------------------
# The glass: shade map to indices
# ---------------------------------------------------------------------------

def shade_map(sc: Scene):
    """Grey (0..1, un-premultiplied) and coverage at PX, the hole cut."""
    ms = M.Scene()
    for shape, fill, opacity, clip in sc.items:
        ms.prims.append(M.Prim(shape.pts, fill, opacity, clip.pts if clip else None))
    rgb, a = M.render(ms, PX, SS)
    if sc.hole:
        (hx, hy), hr = sc.hole
        n = PX * SS
        grid = (np.arange(n) + 0.5) * (100 / n)
        xs, ys = np.meshgrid(grid, grid)
        keep = ((xs - hx) ** 2 + (ys - hy) ** 2 > hr ** 2).astype(np.float32)
        keep = keep.reshape(PX, SS, PX, SS).mean(axis=(1, 3))
        a = a * keep
        rgb = rgb * keep[..., None]
    v = np.where(a > 1e-4, rgb[..., 0] / np.maximum(a, 1e-4), 0)
    return np.clip(v, 0, 1), a


def indices(v, a):
    """Levels with a light ordered dither - regular, so it reads as texture
    rather than crawl, as on the marks - and the half-covered edge split into
    its light and dark kinds by the shade it would have had."""
    h, w = v.shape
    thr = np.tile(M.BAYER4, (h // 4 + 1, w // 4 + 1))[:h, :w]
    q = np.clip(np.floor(v * (LEVELS - 1) + 0.5 + thr * DITHER), 0, LEVELS - 1).astype(np.uint8) + 1
    out = np.zeros_like(q)
    solid = a >= SOLID_MIN
    edge = (a >= EDGE_MIN) & ~solid
    out[solid] = q[solid]
    out[edge] = np.where(v[edge] >= EDGE_SPLIT, EDGE_LIGHT, EDGE_DARK)
    return out


# ---------------------------------------------------------------------------
# The web: the same scene as an SVG template
# ---------------------------------------------------------------------------

def token(rgb):
    return "~" + str(int(round(rgb[0] / 255 * (LEVELS - 1))))


def svg_template(sc: Scene) -> str:
    """Defs and shapes for a 100-unit box, with no <svg> of its own: the pages
    set it inside a glass or a card at whatever transform they need. Colours
    are level tokens and ids start with @ (see the module docstring)."""
    defs, body, clips = [], [], {}
    for i, (shape, fill, opacity, clip) in enumerate(sc.items):
        attrs = []
        if isinstance(fill, M.Grad):
            gid = f"@{len(defs)}"
            stops = "".join(f'<stop offset="{o:g}" stop-color="{token(c)}"'
                            + (f' stop-opacity="{round(al, 2):g}"' if al < 1 else "") + "/>"
                            for o, c, al in fill.stops)
            if fill.kind == "lin":
                x1, y1, x2, y2 = (num(v) for v in fill.a)
                defs.append(f'<linearGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                            f'x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}">{stops}</linearGradient>')
            else:
                cx, cy, rx, ry = (num(v) for v in fill.a)
                defs.append(f'<radialGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                            f'cx="0" cy="0" r="1" gradientTransform="translate({cx} {cy}) scale({rx} {ry})">'
                            f'{stops}</radialGradient>')
            attrs.append(f'fill="url(#{gid})"')
        else:
            attrs.append(f'fill="{token(fill)}"')
        if opacity < 1:
            attrs.append(f'fill-opacity="{round(opacity, 2):g}"')
        if clip:
            if id(clip) not in clips:
                cid = f"@{len(defs)}"
                clips[id(clip)] = cid
                defs.append(f'<clipPath id="{cid}">{clip.svg.format(a="")}</clipPath>')
            attrs.append(f'clip-path="url(#{clips[id(clip)]})"')
        body.append(shape.svg.format(a=" " + " ".join(attrs)))
    if sc.hole:
        # The web's icon always sits on its own ground, so the pupil is that
        # ground rather than a mask: the same picture for less markup.
        (hx, hy), hr = sc.hole
        body.append(circle((hx, hy), hr).svg.format(a=' fill="~g"'))
    # Single quotes, as the rest of the site's markup in C strings has them.
    return f'<defs>{"".join(defs)}</defs>{"".join(body)}'.replace('"', "'")


# ---------------------------------------------------------------------------
# Output
# ---------------------------------------------------------------------------

def c_bytes(data: bytes, indent="    ") -> str:
    return "\n".join(indent + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ","
                     for i in range(0, len(data), 16))


def c_string(text: str, indent="    ") -> str:
    assert '"' not in text and "\\" not in text, "the template must not need escaping"
    # Split at tag boundaries so a diff of the art reads one element a line.
    parts = re.findall(r"<[^>]*>|[^<]+", text)
    return "\n".join(f'{indent}"{part}"' for part in parts)


def write_header(icons):
    out = [
        "// Generated by scripts/lifeart.py. Do not edit: change the script and run it.",
        "//",
        "// The life-support icons, one entry per reminder in LifeSupportKind order.",
        "// Each is a SHADE MAP, LIFE_ART_PX square, and carries no colour of its",
        "// own: lifeArtColour() in CoreLogic.h colours it from the reminder's ground",
        "// at the moment it is drawn, so the owner's colour for the manual reminder",
        "// is followed and nothing here needs to know it. Indices: 0 is nothing",
        "// (the pulse shows through), 1..LIFE_ART_LEVELS a shade, LIFE_ART_EDGE_LIGHT",
        "// and LIFE_ART_EDGE_DARK an edge blended with the tone under it. Rows are",
        "// run-length packed as MarkArt.h's are and decode through MarkRunReader.",
        "//",
        "// svg is the same scene for the web: a fragment for a 100-unit box, every",
        "// colour a token (~0..~8 a shade level, ~g the ground) and every id",
        "// starting with @, both filled in by Connectivity::appendLifeArt().",
        "//",
        "// inline rather than static: AppController.cpp draws the runs and",
        "// the Connectivity pages serve the templates, and a static table would put a",
        "// copy of both into each.",
        "#pragma once",
        "",
        "#include <stdint.h>",
        "#ifndef PROGMEM",
        "#define PROGMEM",
        "#endif",
        "",
        f"constexpr uint16_t LIFE_ART_PX = {PX};",
        "",
        "struct LifeArt {",
        "  const char* name;",
        "  const uint8_t* runs;",
        "  uint16_t runBytes;",
        "  const char* svg;",
        "};",
        "",
    ]
    total = 0
    for key, runs, svg in icons:
        total += len(runs)
        out.append(f"inline const uint8_t LIFE_ART_RUNS_{key}[{len(runs)}] PROGMEM = {{")
        out.append(c_bytes(runs))
        out.append("};")
        out.append(f"inline const char LIFE_ART_SVG_{key}[] PROGMEM =")
        out.append(c_string(svg) + ";")
        out.append("")
    out.append("inline const LifeArt LIFE_SUPPORT_ART[] = {")
    for key, runs, _ in icons:
        out.append(f'    {{"{key.lower()}", LIFE_ART_RUNS_{key}, {len(runs)}, LIFE_ART_SVG_{key}}},')
    out.append("};")
    out.append("constexpr uint8_t LIFE_SUPPORT_ART_COUNT =")
    out.append("    sizeof(LIFE_SUPPORT_ART) / sizeof(LIFE_SUPPORT_ART[0]);")
    HEADER.write_text("\n".join(out) + "\n", encoding="utf-8")
    return total


# The ramp, mirrored from lifeArtShade() in CoreLogic.h, for the review sheet
# only: the header carries levels, never colours.
INK = (0x14, 0x19, 0x16)
PAPER = (0xF3, 0xF1, 0xEB)
GROUNDS = [0xB220, 0x02BF, 0x03C8, 0x901F]


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def shade_rgb(level, ground565):
    t = level / (LEVELS - 1)
    lo = mix(M.from565(ground565), PAPER, 0.38)
    return mix(lo, PAPER, t / 0.82) if t < 0.82 else mix(PAPER, (255, 255, 255), (t - 0.82) / 0.18)


def sheet(arrs, path):
    """Each icon on ink and at the top of its pulse, four times size."""
    scale, gap = 4, 8
    img = Image.new("RGB", (len(arrs) * (PX * scale * 2 + gap * 2), PX * scale), (40, 40, 40))
    for i, (arr, ground) in enumerate(zip(arrs, GROUNDS)):
        for j, tone in enumerate((M.rgb565(INK), ground)):
            lut = np.zeros((16, 3), np.uint8)
            lut[0] = M.from565(tone)
            for k in range(LEVELS):
                lut[k + 1] = M.from565(M.rgb565(tuple(int(round(c)) for c in shade_rgb(k, ground))))
            for idx, level in ((EDGE_LIGHT, 7), (EDGE_DARK, 2)):
                lut[idx] = (lut[level + 1].astype(int) + lut[0].astype(int)) // 2
            tile = Image.fromarray(lut[arr], "RGB").resize((PX * scale,) * 2, Image.NEAREST)
            img.paste(tile, (i * (PX * scale * 2 + gap * 2) + j * PX * scale, 0))
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--sheet-only", action="store_true",
                    help="draw the review sheet without touching LifeArt.h")
    ap.add_argument("--sheet", default=str(SHEET))
    args = ap.parse_args()
    icons, arrs = [], []
    for key, fn in ICONS:
        sc = fn()
        arr = indices(*shade_map(sc))
        runs = M.pack_runs(arr)
        svg = svg_template(sc)
        assert "~" not in re.sub(r"~[0-9g]", "", svg) and "@" not in re.sub(r"@\d+", "", svg)
        icons.append((key, runs, svg))
        arrs.append(arr)
        print(f"{key.lower():10s} {len(runs):5d} bytes on the glass, {len(svg):5d} of SVG")
    sheet(arrs, Path(args.sheet))
    if not args.sheet_only:
        total = write_header(icons)
        print(f"wrote {HEADER.relative_to(ROOT)}: {total} bytes of runs")


if __name__ == "__main__":
    main()
