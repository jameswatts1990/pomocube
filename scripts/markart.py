#!/usr/bin/env python3
"""Draw the marks and write ESP32_S3_Pomodoro/MarkArt.h.

Every mark is drawn here, in code, as a small scene of filled shapes: lit
polyhedra for the crystals (hours) and shaded stone slabs for the cairns
(Pomodoros). One scene feeds both surfaces, so they cannot drift apart:

- the web gets it as SVG, at any size;
- the glass gets it rendered by this script at MARK_ART_PX, anti-aliased
  against the ink ground the Marks view always has, cut to 16 colours and
  run-length packed into MarkArt.h.

The renderer understands exactly what the SVG writer emits - polygons, solid
fills, linear and elliptical radial gradients with opacity, polygon clips - so
the bitmap is the SVG, not an approximation of it. No SVG library is needed.

Requires numpy and Pillow, which only whoever changes the art needs; the
generated header is committed and CI checks it with scripts/verify_markart.py,
which uses the standard library alone.

    python scripts/markart.py            # write MarkArt.h, the SVGs, the web's
                                         # sprite (MarkSprite.h) and the sheet
    python scripts/markart.py --sheet-only

DESIGN.md "Marks" has the reasoning behind the look.
"""

from __future__ import annotations

import argparse
import math
import random
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "ESP32_S3_Pomodoro" / "MarkArt.h"
SVG_DIR = ROOT / "docs" / "images" / "marks"

ART_PX = 112          # MARK_ART_PX on the glass
SUPERSAMPLE = 8       # rendered at 896 px and box-filtered down
COLOURS = 16          # palette entries per mark; index 0 is always the ink ground
POOL_HOURS = 32       # the crystals' share of the shared pool
POOL_POMODOROS = 15   # the cairns' share: one family of stones
POOL = 1 + POOL_HOURS + POOL_POMODOROS  # ink included (MARK_COLOUR_POOL)
INK = (0x14, 0x19, 0x16)
# Everything a mark draws stays inside this radius of the 100-unit box's centre,
# so a mark set in a round tile, or in the glass's own circle, never touches
# the edge. verify_markart.py checks the packed result against it.
FIT_RADIUS = 45.0
LIGHT = None  # set below, once vec helpers exist


# ---------------------------------------------------------------------------
# Scene
# ---------------------------------------------------------------------------

def hexrgb(h: str) -> tuple[int, int, int]:
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def mix(a, b, t):
    return tuple(max(0, min(255, round(x + (y - x) * t))) for x, y in zip(a, b))


def scale_rgb(c, k):
    return tuple(max(0, min(255, round(v * k))) for v in c)


WHITE = (255, 255, 255)
BLACK = (0, 0, 0)


@dataclass
class Grad:
    kind: str                     # "lin" or "rad"
    a: tuple                      # lin: (x1, y1, x2, y2); rad: (cx, cy, rx, ry)
    stops: list                   # [(offset, rgb, opacity)]


@dataclass
class Prim:
    pts: list
    fill: object                  # rgb tuple or Grad
    opacity: float = 1.0
    clip: list | None = None      # polygon the fill is clipped to


@dataclass
class Scene:
    prims: list = field(default_factory=list)

    def add(self, pts, fill, opacity=1.0, clip=None):
        if len(pts) >= 3 and opacity > 0:
            self.prims.append(Prim([tuple(p) for p in pts], fill, opacity,
                                   [tuple(p) for p in clip] if clip else None))

    def fit(self, radius=FIT_RADIUS, max_scale=None):
        """Centre the drawing in the 100-unit box and scale it so every point
        lies within radius of the centre."""
        pts = [p for prim in self.prims for p in prim.pts]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        far = max(math.hypot(x - cx, y - cy) for x, y in pts)
        s = radius / far
        if max_scale is not None:
            s = min(s, max_scale)
        tx, ty = 50 - cx * s, 50 - cy * s

        def tp(p):
            return (p[0] * s + tx, p[1] * s + ty)

        for prim in self.prims:
            prim.pts = [tp(p) for p in prim.pts]
            if prim.clip:
                prim.clip = [tp(p) for p in prim.clip]
            if isinstance(prim.fill, Grad):
                g = prim.fill
                if g.kind == "lin":
                    x1, y1 = tp(g.a[:2])
                    x2, y2 = tp(g.a[2:])
                    g.a = (x1, y1, x2, y2)
                else:
                    x, y = tp(g.a[:2])
                    g.a = (x, y, g.a[2] * s, g.a[3] * s)
        return self


# ---------------------------------------------------------------------------
# Small vector helpers
# ---------------------------------------------------------------------------

def v_sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def v_add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def v_mul(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def v_dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def v_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def v_norm(a):
    m = math.sqrt(v_dot(a, a))
    return (a[0] / m, a[1] / m, a[2] / m)


# x right, y up, z towards the viewer. Light from the upper left and in front,
# the direction every mark and the face's glow already agree on.
LIGHT = v_norm((-0.55, 0.78, 0.62))
HALF = v_norm(v_add(LIGHT, (0, 0, 1)))
SCREEN_LIGHT = (-0.58, -0.81)   # LIGHT on the page: up is negative y


def rotate(v, yaw, pitch, roll=0.0):
    x, y, z = v
    cr, sr = math.cos(roll), math.sin(roll)
    x, y = x * cr - y * sr, x * sr + y * cr
    cy_, sy = math.cos(yaw), math.sin(yaw)
    x, z = x * cy_ + z * sy, -x * sy + z * cy_
    cp, sp = math.cos(pitch), math.sin(pitch)
    y, z = y * cp - z * sp, y * sp + z * cp
    return (x, y, z)


def hull_faces(points):
    """Faces of the convex hull of a small point set, each as vertex indices
    wound anticlockwise seen from outside. Brute force: n is at most ~30."""
    n = len(points)
    planes = []
    faces = []
    eps = 1e-6
    for i in range(n):
        for j in range(i + 1, n):
            for k in range(j + 1, n):
                nrm = v_cross(v_sub(points[j], points[i]), v_sub(points[k], points[i]))
                if v_dot(nrm, nrm) < eps:
                    continue
                nrm = v_norm(nrm)
                d = v_dot(nrm, points[i])
                side = [v_dot(nrm, p) - d for p in points]
                if all(s <= eps for s in side):
                    pass
                elif all(s >= -eps for s in side):
                    nrm, d = v_mul(nrm, -1), -d
                else:
                    continue
                if any(v_dot(nrm, q[0]) > 1 - 1e-5 and abs(d - q[1]) < 1e-5 for q in planes):
                    continue
                planes.append((nrm, d))
                on = [m for m in range(n) if abs(v_dot(nrm, points[m]) - d) < 1e-5]
                c = v_mul(tuple(map(sum, zip(*[points[m] for m in on]))), 1 / len(on))
                u = v_norm(v_sub(points[on[0]], c))
                w = v_cross(nrm, u)
                on.sort(key=lambda m: math.atan2(v_dot(v_sub(points[m], c), w),
                                                 v_dot(v_sub(points[m], c), u)))
                faces.append((on, nrm))
    return faces


# ---------------------------------------------------------------------------
# Crystals
# ---------------------------------------------------------------------------

@dataclass
class Solid:
    verts: list               # model space
    base: tuple               # rgb
    offset: tuple = (0, 0, 0)
    scale: float = 1.0
    metal: bool = False       # opaque, hard contrast, sharp specular
    glass: float = 0.0        # 0 opaque; above that, back faces show through
    stripes: int = 0          # pyrite striations per face
    hopper: int = 0           # halite's stepped faces
    fire: bool = False        # diamond's coloured inner facets
    zone: tuple | None = None # a second colour the faces shade towards at their centre


def cube_verts():
    return [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]


def octa_verts():
    return [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]


def dodeca_verts():
    return cube_verts() + [(2, 0, 0), (-2, 0, 0), (0, 2, 0), (0, -2, 0), (0, 0, 2), (0, 0, -2)]


def cubocta_verts(t):
    """A cube with its corners cut by the octahedron: t is how far along each
    edge the cut reaches (0 a cube, 1 the cuboctahedron)."""
    out = []
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                out += [(x * (1 - t), y, z), (x, y * (1 - t), z), (x, y, z * (1 - t))]
    return out


def shade(base, nrm, metal, ambient=0.34):
    lam = max(0.0, v_dot(nrm, LIGHT))
    spec = max(0.0, v_dot(nrm, HALF)) ** (40 if metal else 22)
    if metal:
        # Metal keeps its colour into the highlight: the sheen is a pale tint
        # of the metal itself, not white, or gold reads as brass and brass as tin.
        k = 0.2 + 1.0 * lam
        c = scale_rgb(base, k)
        return mix(c, mix(base, WHITE, 0.55), min(0.9, spec * 1.2))
    k = ambient + 0.78 * lam
    c = scale_rgb(base, k)
    return mix(c, WHITE, min(0.6, spec * 0.7))


def face_gradient(pts2, c_light, c_dark):
    """A linear gradient across a face, from the corner nearest the light to
    the one furthest from it - the cue that makes a flat facet read as lit."""
    proj = [p[0] * SCREEN_LIGHT[0] + p[1] * SCREEN_LIGHT[1] for p in pts2]
    lo = pts2[proj.index(max(proj))]
    hi = pts2[proj.index(min(proj))]
    return Grad("lin", (lo[0], lo[1], hi[0], hi[1]),
                [(0, c_light, 1), (1, c_dark, 1)])


def strip(p, q, w):
    """A line from p to q as a thin quad, so a stroke is a polygon like
    everything else and renders identically on both surfaces."""
    dx, dy = q[0] - p[0], q[1] - p[1]
    m = math.hypot(dx, dy) or 1
    nx, ny = -dy / m * w / 2, dx / m * w / 2
    return [(p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny),
            (q[0] - nx, q[1] - ny), (p[0] - nx, p[1] - ny)]


def star(x, y, r):
    pts = []
    for i in range(8):
        a = math.pi / 4 * i - math.pi / 2
        rr = r if i % 2 == 0 else r * 0.22
        pts.append((x + rr * math.cos(a), y + rr * math.sin(a)))
    return pts


def lerp2(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)


def ground_shadow(sc: Scene, cx, cy, rx, ry, strength=0.6):
    pts = [(cx + rx * math.cos(a), cy + ry * math.sin(a))
           for a in np.linspace(0, 2 * math.pi, 48, endpoint=False)]
    sc.add(pts, Grad("rad", (cx, cy, rx, ry),
                     [(0, BLACK, strength), (0.55, BLACK, strength * 0.45), (1, BLACK, 0)]))


def draw_solids(solids, yaw, pitch, roll=0.0, shadow=True):
    sc = Scene()
    polys = []   # (depth, kind, pts2, solid, nrm, extra)
    all2 = []
    for s in solids:
        verts = [v_add(rotate(v_mul(v, s.scale), yaw, pitch, roll), s.offset) for v in s.verts]
        faces = hull_faces([v_mul(v, 1 / s.scale) for v in s.verts])
        for idx, nrm_model in faces:
            nrm = v_norm(rotate(nrm_model, yaw, pitch, roll))
            pts3 = [verts[i] for i in idx]
            pts2 = [(p[0] * 40, -p[1] * 40) for p in pts3]
            depth = sum(p[2] for p in pts3) / len(pts3)
            polys.append((depth, nrm[2] > 1e-4, pts2, s, nrm, pts3))
            all2 += pts2

    if shadow:
        xs = [p[0] for p in all2]
        ys = [p[1] for p in all2]
        w = max(xs) - min(xs)
        ground_shadow(sc, (min(xs) + max(xs)) / 2 + w * 0.06, max(ys) + w * 0.02,
                      w * 0.62, w * 0.13)

    # Back faces of the glassy solids first, faint, so the far edges show
    # through the near faces the way they do in a real crystal.
    for depth, front, pts2, s, nrm, _ in sorted(polys, key=lambda t: t[0]):
        if not front and s.glass > 0:
            c = shade(s.base, v_mul(nrm, -1), False, ambient=0.12)
            sc.add(pts2, scale_rgb(c, 0.55), opacity=0.9)
            for a, b in zip(pts2, pts2[1:] + pts2[:1]):
                sc.add(strip(a, b, 0.45), mix(s.base, WHITE, 0.4), opacity=0.25)

    best_spec = None
    for depth, front, pts2, s, nrm, pts3 in sorted(polys, key=lambda t: t[0]):
        if not front:
            continue
        c = shade(s.base, nrm, s.metal)
        if s.metal:
            g = face_gradient(pts2, mix(c, mix(s.base, WHITE, 0.5), 0.35), scale_rgb(c, 0.6))
        else:
            g = face_gradient(pts2, mix(c, WHITE, 0.16), scale_rgb(c, 0.8))
        sc.add(pts2, g, opacity=(1 - s.glass * 0.55) if s.glass else 1.0)
        cen = (sum(p[0] for p in pts2) / len(pts2), sum(p[1] for p in pts2) / len(pts2))

        if s.zone:
            inner = [lerp2(cen, p, 0.62) for p in pts2]
            zc = shade(s.zone, nrm, False)
            sc.add(inner, Grad("rad", (cen[0], cen[1], 22, 22),
                               [(0, zc, 0.85), (1, zc, 0.0)]), clip=pts2)

        if s.glass:
            # The facet's inner reflection: a smaller copy, lighter where the
            # face is lit and darker where it is not, which is most of what
            # makes a cut or grown gem read as transparent.
            lam = max(0.0, v_dot(nrm, LIGHT))
            inner = [lerp2(cen, p, 0.5) for p in pts2]
            tone = mix(c, WHITE, 0.45) if lam > 0.45 else scale_rgb(c, 0.6)
            sc.add(inner, tone, opacity=0.45)

        if s.fire:
            hues = [hexrgb("#d8d0ff"), hexrgb("#c9efe1"), hexrgb("#ffce94"), hexrgb("#ff826d")]
            for k, p in enumerate(pts2):
                q = pts2[(k + 1) % len(pts2)]
                tri = [cen, lerp2(cen, p, 0.72), lerp2(cen, q, 0.72)]
                sc.add(tri, hues[(k + int(depth * 7)) % len(hues)], opacity=0.32)

        if s.stripes:
            # Striations run parallel to one edge, and turn through a right
            # angle on each neighbouring face - the mark of pyrite's cubes.
            a, b, cc, d = pts2[:4] if len(pts2) >= 4 else (pts2 * 2)[:4]
            flip = (int(round(abs(nrm[0]) * 3)) + int(round(abs(nrm[1]) * 5))) % 2
            if flip:
                a, b, cc, d = b, cc, d, a
            for k in range(1, s.stripes):
                t = k / s.stripes
                p = lerp2(a, d, t)
                q = lerp2(b, cc, t)
                sc.add(strip(p, q, 0.45), scale_rgb(c, 0.72), opacity=0.45)

        if s.hopper:
            # Halite grows fastest along its edges, leaving each face stepped
            # inwards: nested frames, alternately lit and shadowed.
            for k in range(1, s.hopper + 1):
                t = 1 - k / (s.hopper + 1.2)
                ring = [lerp2(cen, p, t) for p in pts2]
                tone = scale_rgb(c, 0.86) if k % 2 else mix(c, WHITE, 0.25)
                sc.add(ring, tone, opacity=0.7)

        # Edges: a fine light line on every visible edge, brighter on the lit
        # side - on a dark ground this is the rim of light that gives the solid
        # its shape.
        lam = max(0.0, v_dot(nrm, LIGHT))
        for p, q in zip(pts2, pts2[1:] + pts2[:1]):
            sc.add(strip(p, q, 0.55), mix(c, WHITE, 0.55),
                   opacity=0.25 + 0.4 * lam if not s.metal else 0.18 + 0.3 * lam)

        sp = max(0.0, v_dot(nrm, HALF))
        if best_spec is None or sp > best_spec[0]:
            hi = min(pts2, key=lambda p: p[0] * SCREEN_LIGHT[0] * -1 + p[1] * SCREEN_LIGHT[1] * -1)
            best_spec = (sp, lerp2(cen, hi, 0.55))

    if best_spec:
        x, y = best_spec[1]
        sc.add(star(x, y, 6.5), WHITE, opacity=0.9)
        sc.add(star(x, y, 2.6), WHITE, opacity=1.0)
    return sc


def halite():
    return draw_solids([Solid(cube_verts(), hexrgb("#eceae4"), glass=0.35, hopper=3)],
                       math.radians(32), math.radians(24))


def fluorite():
    purple = hexrgb("#b9a8ff")
    return draw_solids([
        Solid(cube_verts(), purple, offset=(0.55, 0.38, -0.3), scale=0.78, glass=0.45,
              zone=hexrgb("#c9efe1")),
        Solid(cube_verts(), purple, offset=(-0.4, -0.3, 0.35), scale=0.86, glass=0.45,
              zone=hexrgb("#c9efe1")),
    ], math.radians(28), math.radians(24))


def galena():
    # Lead-grey cubes, their corners cut by small octahedral faces.
    lead = hexrgb("#a9b0b8")
    return draw_solids([
        Solid(cubocta_verts(0.22), lead, offset=(0.75, -0.35, -0.6), scale=0.55, metal=True),
        Solid(cubocta_verts(0.22), lead, offset=(-0.15, 0.35, -0.2), scale=0.7, metal=True),
        Solid(cubocta_verts(0.22), lead, offset=(-0.55, -0.45, 0.6), scale=0.6, metal=True),
    ], math.radians(30), math.radians(22))


def pyrite():
    return draw_solids([Solid(cube_verts(), hexrgb("#e0c068"), metal=True, stripes=12)],
                       math.radians(28), math.radians(24))


def spinel():
    return draw_solids([Solid(octa_verts(), hexrgb("#ff4f6e"), glass=0.4)],
                       math.radians(22), math.radians(14), math.radians(4))


def garnet():
    return draw_solids([Solid(dodeca_verts(), hexrgb("#b3263f"), glass=0.35, scale=0.55)],
                       math.radians(16), math.radians(38), math.radians(12))


def diamond():
    return draw_solids([Solid(octa_verts(), hexrgb("#f2f6f4"), glass=0.5, fire=True)],
                       math.radians(30), math.radians(18), math.radians(-6))


def gold():
    # Native gold grows as octahedra, often in clusters; drawn bright and
    # hard-lit so it reads as metal, not as the red and clear octahedra above.
    g = hexrgb("#ffc84a")
    return draw_solids([
        Solid(octa_verts(), g, offset=(0.42, 0.28, -0.5), scale=0.66, metal=True),
        Solid(octa_verts(), g, offset=(-0.42, -0.1, 0.1), scale=0.76, metal=True),
        Solid(octa_verts(), g, offset=(0.38, -0.5, 0.55), scale=0.5, metal=True),
    ], math.radians(24), math.radians(16), math.radians(6))


# ---------------------------------------------------------------------------
# Cairns
# ---------------------------------------------------------------------------
#
# Each stone is a rounded slab seen from a little above: a domed outline, its
# top plane catching the light, its flank falling into shadow, a contact
# shadow where the stone above presses on it, and a crescent of rim light on
# the upper left. Stone n is the same stone in every cairn, so a cairn of five
# is the cairn of four with one more stone laid on top - which is the idea.

# Two stone families laid alternately - cool slate and warm sandstone - with a
# pale cap. Alternation is what separates one stone from the next at 112 px,
# and two families are what 16 colours can shade properly: each needs its
# light, body, flank and shadow, and nine unrelated stone colours would leave
# every one of them banded.
SLATE = "#7c8790"
SAND = "#c2a079"
CAP = "#e4ddd0"
STONES = [
    # half-width, height, colour, roundness (superellipse power above)
    (31.0, 19.0, SLATE, 2.6),
    (27.0, 17.5, SAND, 2.2),
    (23.6, 16.0, SLATE, 2.5),
    (20.6, 14.6, SAND, 2.1),
    (18.0, 13.4, SLATE, 2.4),
    (15.8, 12.2, SAND, 2.1),
    (13.8, 11.2, SLATE, 2.3),
    (12.0, 10.4, SAND, 2.0),
    (10.6, 9.8, CAP, 2.0),
]


def stone_outline(cx, cy, a, c, seed, tilt, round_top=2.3):
    """A pebble's silhouette: domed where it faces up, flatter where it rests,
    with a little low-frequency lumpiness so no two stones are the same."""
    rnd = random.Random(seed)
    p1, p2 = rnd.uniform(0, 6.28), rnd.uniform(0, 6.28)
    k1, k2 = rnd.uniform(0.015, 0.03), rnd.uniform(0.01, 0.02)
    lean = rnd.uniform(-0.08, 0.08)
    pts = []
    for i in range(48):
        th = 2 * math.pi * i / 48
        ct, st = math.cos(th), math.sin(th)
        up = st < 0
        p = round_top if up else 3.4
        x = math.copysign(abs(ct) ** (2 / p), ct) * a
        y = math.copysign(abs(st) ** (2 / p), st) * c * (1.0 if up else 0.86)
        x += lean * y            # a slight lean, so the stack does not read as turned
        r = 1 + k1 * math.sin(2 * th + p1) + k2 * math.sin(3 * th + p2)
        x, y = x * r, y * r
        x, y = x * math.cos(tilt) - y * math.sin(tilt), x * math.sin(tilt) + y * math.cos(tilt)
        pts.append((cx + x, cy + y))
    return pts


def ellipse_pts(cx, cy, rx, ry, n=40):
    return [(cx + rx * math.cos(t), cy + ry * math.sin(t))
            for t in np.linspace(0, 2 * math.pi, n, endpoint=False)]


def draw_stone(sc, cx, cy, a, c, base, seed, tilt, round_top=2.3, above=None):
    outline = stone_outline(cx, cy, a, c, seed, tilt, round_top)
    top, bot = cy - c, cy + c * 0.86
    hi = mix(base, WHITE, 0.42)
    lit = mix(base, WHITE, 0.16)
    flank = scale_rgb(base, 0.6)
    deep = scale_rgb(base, 0.3)
    # Body: lit from above, falling away down the flank to the ground.
    sc.add(outline, Grad("lin", (cx - a * 0.25, top, cx + a * 0.1, bot),
                         [(0, lit, 1), (0.42, base, 1), (0.75, flank, 1), (1, deep, 1)]))
    # Turning away from the light on the right.
    sc.add(outline, Grad("rad", (cx + a * 0.95, cy + c * 0.2, a * 0.8, c * 1.6),
                         [(0, deep, 0.85), (0.55, deep, 0.35), (1, deep, 0)]), clip=outline)
    # The upper surface, facing the light: a broad soft pool, brightest up
    # and to the left.
    sc.add(outline, Grad("rad", (cx - a * 0.22, top + c * 0.42, a * 0.78, c * 0.62),
                         [(0, hi, 0.95), (0.5, mix(base, WHITE, 0.26), 0.6), (1, lit, 0)]),
           clip=outline)
    # A small sheen, the stone's polish.
    sc.add(ellipse_pts(cx - a * 0.38, top + c * 0.3, a * 0.16, c * 0.1),
           Grad("rad", (cx - a * 0.38, top + c * 0.3, a * 0.16, c * 0.1),
                [(0, WHITE, 0.55), (1, WHITE, 0)]), clip=outline)
    if above is not None:
        # The next stone presses a soft shadow into this one's top.
        ax, ay, aa, ac = above
        sx, sy = ax + aa * 0.12, ay + ac * 0.72
        sc.add(ellipse_pts(sx, sy, aa * 1.15, ac * 0.7),
               Grad("rad", (sx, sy, aa * 1.15, ac * 0.7),
                    [(0, BLACK, 0.75), (0.55, BLACK, 0.4), (1, BLACK, 0)]), clip=outline)
    # Reflected light from the stone below, along the underside: a faint
    # lift that separates a dark flank from the dark ground.
    sc.add(outline, Grad("rad", (cx - a * 0.1, bot + c * 0.2, a * 0.9, c * 0.45),
                         [(0, lit, 0.28), (1, lit, 0)]), clip=outline)
    return outline


def cairn(n):
    sc = Scene()
    rnd = random.Random(23)
    placed = []
    sway = [0.0, 0.10, -0.06, 0.12, -0.09, 0.07, -0.12, 0.08, -0.04]
    for i in range(9):
        a, h, colour, rt = STONES[i]
        c = h / 2
        tilt = math.radians(rnd.uniform(-6, 6))
        if i == 0:
            cx, cy = 0.0, -c * 0.86
        else:
            _, pa, pc, pcx, pcy, _ = placed[-1]
            # Each stone settles into the top of the one below, rather than
            # balancing on its very crown.
            cy = (pcy - pc) + pc * 0.42 - c * 0.86
            cx = pcx * 0.35 + sway[i] * STONES[0][0]
        placed.append((i, a, c, cx, cy, tilt))
    placed = placed[:n]

    a0 = placed[0][1]
    ground_shadow(sc, a0 * 0.15, 0.6, a0 * 1.55, a0 * 0.3, 0.75)
    draw_stone(sc, -a0 * 1.08, -3.4, 6.4, 3.6, hexrgb(SAND), 101, math.radians(-8), 2.2)
    for i, a, c, cx, cy, tilt in placed:
        above = None
        if i + 1 < len(placed):
            _, na, nc, ncx, ncy, _ = placed[i + 1]
            above = (ncx, ncy, na, nc)
        # Each stone a shade apart from its family, so alternate stones of
        # one family are not twins.
        tone = scale_rgb(hexrgb(STONES[i][2]), 1.0 + (0.07 if (i // 2) % 2 else -0.05))
        draw_stone(sc, cx, cy, a, c, tone, 11 + i * 17, tilt, STONES[i][3], above)
    draw_stone(sc, a0 * 1.12, -2.6, 4.6, 2.7, hexrgb(SLATE), 202, math.radians(10), 2.3)
    return sc


# ---------------------------------------------------------------------------
# The two ladders, in CoreLogic.h's order
# ---------------------------------------------------------------------------

HOURS = [
    ("HALITE", "Halite", halite), ("FLUORITE", "Fluorite", fluorite),
    ("GALENA", "Galena", galena), ("PYRITE", "Pyrite", pyrite),
    ("SPINEL", "Spinel", spinel), ("GARNET", "Garnet", garnet),
    ("DIAMOND", "Diamond", diamond), ("GOLD", "Gold", gold),
]
POMODOROS = [(f"CAIRN_{n}", f"Cairn of {w}", (lambda n=n: cairn(n)))
             for n, w in zip(range(3, 10),
                             ["three", "four", "five", "six", "seven", "eight", "nine"])]


def build(fn, cairn_mark):
    sc = fn()
    # A cairn of three would otherwise be blown up to fill the circle; capping
    # the scale keeps its stones near the size they have in taller cairns.
    return sc.fit(FIT_RADIUS, max_scale=1.25 if cairn_mark else None)


# ---------------------------------------------------------------------------
# Rendering
# ---------------------------------------------------------------------------

def poly_mask(pts, n):
    s = n / 100.0
    img = Image.new("L", (n, n), 0)
    ImageDraw.Draw(img).polygon([(x * s, y * s) for x, y in pts], fill=255)
    return np.asarray(img, dtype=np.float32) / 255.0


def paint(g: Grad, xs, ys):
    """Colour and opacity of a gradient at the given unit-space coordinates."""
    if g.kind == "lin":
        x1, y1, x2, y2 = g.a
        dx, dy = x2 - x1, y2 - y1
        d2 = dx * dx + dy * dy or 1e-9
        t = ((xs - x1) * dx + (ys - y1) * dy) / d2
    else:
        cx, cy, rx, ry = g.a
        t = np.sqrt(((xs - cx) / rx) ** 2 + ((ys - cy) / ry) ** 2)
    t = np.clip(t, 0, 1)
    offs = np.array([s[0] for s in g.stops], dtype=np.float32)
    cols = np.array([s[1] for s in g.stops], dtype=np.float32) / 255.0
    alph = np.array([s[2] for s in g.stops], dtype=np.float32)
    rgb = np.stack([np.interp(t, offs, cols[:, k]) for k in range(3)], axis=-1)
    a = np.interp(t, offs, alph)
    return rgb, a


def render(sc: Scene, px: int, ss: int = SUPERSAMPLE):
    """Premultiplied RGB and alpha at px, from a render at px * ss."""
    n = px * ss
    rgb = np.zeros((n, n, 3), np.float32)
    alpha = np.zeros((n, n), np.float32)
    grid = (np.arange(n, dtype=np.float32) + 0.5) * (100.0 / n)
    xs, ys = np.meshgrid(grid, grid)
    for prim in sc.prims:
        m = poly_mask(prim.pts, n)
        if prim.clip:
            m *= poly_mask(prim.clip, n)
        ys_i, xs_i = np.nonzero(m)
        if len(ys_i) == 0:
            continue
        y0, y1, x0, x1 = ys_i.min(), ys_i.max() + 1, xs_i.min(), xs_i.max() + 1
        mm = m[y0:y1, x0:x1]
        if isinstance(prim.fill, Grad):
            col, ga = paint(prim.fill, xs[y0:y1, x0:x1], ys[y0:y1, x0:x1])
        else:
            col = np.array(prim.fill, np.float32) / 255.0
            ga = 1.0
        a = mm * prim.opacity * ga
        rgb[y0:y1, x0:x1] = rgb[y0:y1, x0:x1] * (1 - a[..., None]) + col * a[..., None]
        alpha[y0:y1, x0:x1] = alpha[y0:y1, x0:x1] * (1 - a) + a
    rgb = rgb.reshape(px, ss, px, ss, 3).mean(axis=(1, 3))
    alpha = alpha.reshape(px, ss, px, ss).mean(axis=(1, 3))
    return rgb, alpha


def on_ground(rgb, alpha, ground=INK):
    g = np.array(ground, np.float32) / 255.0
    out = rgb + g * (1 - alpha[..., None])
    return Image.fromarray(np.clip(out * 255 + 0.5, 0, 255).astype(np.uint8), "RGB")


def rgb565(c):
    r, g, b = c
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def from565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


BAYER4 = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]],
                   np.float32) + 0.5) / 16.0 - 0.5


def to_linearish(c):
    """A cheap perceptual space for choosing colours: sRGB weighted the way the
    eye weighs the channels. Good enough to stop the palette spending entries
    on blues nobody can tell apart while a stone's warm grey goes unmatched."""
    return c * np.array([0.30, 0.59, 0.11], np.float32) ** 0.5


CHANNEL_WEIGHT = np.array([0.30, 0.59, 0.11], np.float32) ** 0.5


def kmeans(x, w, k, rounds=40):
    """Weighted k-means in to_linearish() space, seeded from the brightness-
    sorted cumulative weight so the seeds spread over the whole tonal range
    rather than clustering in its commonest tone."""
    order = np.argsort(x.sum(axis=1))
    cum = np.cumsum(w[order]) / w.sum()
    centres = np.array([x[order][min(len(x) - 1, np.searchsorted(cum, (i + 0.5) / k))]
                        for i in range(k)])
    for _ in range(rounds):
        d = ((x[:, None, :] - centres[None, :, :]) ** 2).sum(-1)
        lab = d.argmin(1)
        for j in range(k):
            m = lab == j
            if m.any():
                centres[j] = (x[m] * w[m, None]).sum(0) / w[m].sum()
    return centres


def drawn_colours(img: Image.Image):
    """The drawing's own colours and how often each occurs, the empty ground
    left out."""
    flat = np.asarray(img, np.float32).reshape(-1, 3)
    ground = np.all(np.abs(flat - np.array(INK, np.float32)) < 1.5, axis=1)
    cols, counts = np.unique(flat[~ground].round(), axis=0, return_counts=True)
    return cols, counts.astype(np.float32)


def mark_centres(img: Image.Image):
    """The 15 colours this mark would choose for itself, with their weights."""
    cols, w = drawn_colours(img)
    x = to_linearish(cols)
    centres = kmeans(x, w, COLOURS - 1)
    lab = ((x[:, None, :] - centres[None, :, :]) ** 2).sum(-1).argmin(1)
    weight = np.array([w[lab == j].sum() for j in range(len(centres))], np.float32)
    return centres, weight / weight.sum()


def from_linearish(x):
    rgb = np.clip(x / CHANNEL_WEIGHT, 0, 255)
    return [from565(rgb565(tuple(int(v + 0.5) for v in c))) for c in rgb]


def to_lab(rgb):
    """CIELAB, for judging which of two colours the eye would miss least. The
    pool is cut here rather than in to_linearish(): that space underweights
    blue and red, and lilac and garnet are the colours it then gives away."""
    c = np.asarray(rgb, np.float64) / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    xyz = c @ np.array([[0.4124, 0.2126, 0.0193], [0.3576, 0.7152, 0.1192],
                        [0.1805, 0.0722, 0.9505]])
    xyz /= np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]),
                     200 * (f[..., 1] - f[..., 2])], -1)


def shared_pool(per_mark, size):
    """One set of colours for a ladder's marks.

    The glass draws through Arduino_Canvas_Indexed, which gives each distinct
    RGB565 value a slot of 255 and never gives one back; past that, every colour
    on the device is coarsened. Fifteen marks choosing 15 colours each would
    spend 225 slots - the whole table - so the marks choose from a shared pool
    instead. Each ladder has its own share: the cairns are seven marks built
    from the same stones, and pooled with the crystals their sandstone outvoted
    gold and pyrite into one tan.

    Within a ladder, every colour any mark asked for starts as its own entry,
    and the two whose merging costs least - Ward's criterion, the weighted
    squared distance in Lab - are merged until the share is reached. Merging
    rather than k-means, because k-means averages a lone saturated colour into
    its grey neighbours, and a lone saturated colour is what makes fluorite
    fluorite."""
    rgb = np.concatenate([np.array(from_linearish(c), np.float64) for c, _ in per_mark])
    w = np.concatenate([wt for _, wt in per_mark]).astype(np.float64)
    lab = list(to_lab(rgb))
    col = list(rgb)
    wt = list(w)
    while len(lab) > size:
        best, pair = None, None
        n = len(lab)
        L = np.array(lab)
        W = np.array(wt)
        d = ((L[:, None, :] - L[None, :, :]) ** 2).sum(-1)
        cost = d * (W[:, None] * W[None, :]) / (W[:, None] + W[None, :])
        cost[np.diag_indices(n)] = np.inf
        i, j = np.unravel_index(np.argmin(cost), cost.shape)
        a, b = wt[i], wt[j]
        col[i] = (col[i] * a + col[j] * b) / (a + b)
        lab[i] = to_lab(col[i])
        wt[i] = a + b
        for lst in (lab, col, wt):
            del lst[j]
    pool = []
    for c in col:
        c = from565(rgb565(tuple(int(v + 0.5) for v in c)))
        if c not in pool and c != from565(rgb565(INK)):
            pool.append(c)
    return pool


def palette_from_pool(centres, pool):
    """A mark's 16 entries: ink, then the pool colour nearest each colour the
    mark wanted, distinct and in pool order. Fewer than 16 is padded with ink,
    which costs nothing - it is already a slot."""
    pl = to_lab(np.array(pool, np.float64))
    want = to_lab(np.array(from_linearish(centres), np.float64))
    picks = sorted({int(((pl - c) ** 2).sum(1).argmin()) for c in want})
    palette = [INK] + [pool[i] for i in picks]
    return palette + [INK] * (COLOURS - len(palette))


def dither_to(img: Image.Image, palette, dither=0.55):
    """Each pixel matched to the palette with a light ordered dither: enough to
    break a facet's gradient into steps finer than 16 colours allow, and
    regular, so it reads as texture on the glass rather than the crawling noise
    error diffusion leaves at this size. Dithered along each pixel's own spread
    to its two nearest entries."""
    a = np.asarray(img, np.float32)
    h, wd, _ = a.shape
    px = a.reshape(-1, 3)
    ground = np.all(np.abs(px - np.array(INK, np.float32)) < 1.5, axis=1)
    # Padding entries repeat ink; only the first ink may be matched.
    live = [0] + [i for i, c in enumerate(palette) if i and c != INK]
    pal = np.array([palette[i] for i in live], np.float32)
    thr = np.tile(BAYER4, (h // 4 + 1, wd // 4 + 1))[:h, :wd]
    d = ((to_linearish(px)[:, None, :] - to_linearish(pal)[None, :, :]) ** 2).sum(-1)
    near = np.argsort(d, axis=1)[:, :2]
    c0, c1 = pal[near[:, 0]], pal[near[:, 1]]
    seg = c1 - c0
    t = ((px - c0) * seg).sum(1) / np.maximum((seg * seg).sum(1), 1e-6)
    t = np.clip(t, 0, 1)
    pick = np.where(t + thr.reshape(-1) * dither > 0.5, near[:, 1], near[:, 0])
    arr = np.array(live, np.uint8)[pick].reshape(h, wd)
    arr[ground.reshape(h, wd)] = 0
    return arr


def pack_runs(arr):
    """Rows of (run - 1) << 4 | index bytes, runs of 1-16, never crossing a
    row: each row decodes alone, which is how the glass draws it."""
    out = bytearray()
    for row in arr:
        i = 0
        w = len(row)
        while i < w:
            v = int(row[i])
            j = i + 1
            while j < w and j - i < 16 and int(row[j]) == v:
                j += 1
            out.append(((j - i - 1) << 4) | v)
            i = j
    return bytes(out)


def svg_text(sc: Scene, key: str, size=None) -> str:
    """A self-contained SVG in a 100-unit box. Ids carry the mark's key so the
    marks can share one sprite on the web without their gradients colliding."""
    k = key.lower()
    defs = []
    body = []

    def pts(ps):
        return " ".join(f"{round(x, 1):g},{round(y, 1):g}" for x, y in ps)

    def hx(c):
        return "#%02x%02x%02x" % c

    # A shape drawn more than once - a stone's outline is its body, its
    # shading layers and their clip - is written once and referenced.
    uses = {}
    for prim in sc.prims:
        for ps in (prim.pts, prim.clip):
            if ps:
                key = tuple((round(x, 1), round(y, 1)) for x, y in ps)
                uses[key] = uses.get(key, 0) + 1
    shapes = {}

    def shape(ps):
        key = tuple((round(x, 1), round(y, 1)) for x, y in ps)
        if uses.get(key, 0) < 2:
            return None
        if key not in shapes:
            shapes[key] = f"{k}s{len(shapes)}"
            defs.append(f'<polygon id="{shapes[key]}" points="{pts(ps)}"/>')
        return shapes[key]

    clips = {}
    for i, prim in enumerate(sc.prims):
        attrs = []
        if isinstance(prim.fill, Grad):
            g = prim.fill
            gid = f"{k}g{i}"
            stops = "".join(
                f'<stop offset="{o:g}" stop-color="{hx(c)}"'
                + (f' stop-opacity="{round(a, 3):g}"' if a < 1 else "") + "/>"
                for o, c, a in g.stops)
            if g.kind == "lin":
                x1, y1, x2, y2 = (round(v, 2) for v in g.a)
                defs.append(f'<linearGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                            f'x1="{x1:g}" y1="{y1:g}" x2="{x2:g}" y2="{y2:g}">{stops}</linearGradient>')
            else:
                cx, cy, rx, ry = (round(v, 2) for v in g.a)
                defs.append(f'<radialGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                            f'cx="0" cy="0" r="1" gradientTransform="translate({cx:g} {cy:g}) '
                            f'scale({rx:g} {ry:g})">{stops}</radialGradient>')
            attrs.append(f'fill="url(#{gid})"')
        else:
            attrs.append(f'fill="{hx(prim.fill)}"')
        if prim.opacity < 1:
            attrs.append(f'fill-opacity="{round(prim.opacity, 3):g}"')
        if prim.clip:
            ck = tuple((round(x, 1), round(y, 1)) for x, y in prim.clip)
            if ck not in clips:
                cid = f"{k}c{len(clips)}"
                clips[ck] = cid
                ref = shape(prim.clip)
                inner = (f'<use href="#{ref}"/>' if ref
                         else f'<polygon points="{pts(prim.clip)}"/>')
                defs.append(f'<clipPath id="{cid}">{inner}</clipPath>')
            attrs.append(f'clip-path="url(#{clips[ck]})"')
        ref = shape(prim.pts)
        if ref:
            body.append(f'<use href="#{ref}" {" ".join(attrs)}/>')
        else:
            body.append(f'<polygon points="{pts(prim.pts)}" {" ".join(attrs)}/>')
    dim = f' width="{size}" height="{size}"' if size else ""
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"{dim}>'
            f'<defs>{"".join(defs)}</defs>{"".join(body)}</svg>')


# ---------------------------------------------------------------------------
# Output
# ---------------------------------------------------------------------------

def c_bytes(data: bytes, indent="    ") -> str:
    lines = []
    for i in range(0, len(data), 16):
        lines.append(indent + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
    return "\n".join(lines)


def write_header(marks):
    out = [
        "// Generated by scripts/markart.py. Do not edit: change the script and run it.",
        "//",
        "// The marks' art, one entry per mark in CoreLogic.h's ladder order. Each mark",
        "// is MARK_ART_PX square, drawn against the ink ground and cut to 16 colours",
        "// (index 0 is ink) chosen from one pool shared by every mark, so the glass's",
        "// indexed canvas spends at most MARK_COLOUR_POOL slots on all of them. Rows",
        "// are run-length packed: one byte per run, the run's",
        "// length less one in the high nibble and its colour index in the low. A row",
        "// never continues into the next, so a row decodes on its own into a",
        "// buffer, or straight to the glass as horizontal runs - the glass never",
        "// holds the whole image. MarkRunReader in CoreLogic.h decodes it.",
        "//",
        "// The web's SVGs of the same drawings are in docs/images/marks/, and in flash",
        "// as one gzipped sprite in MarkSprite.h.",
        "#pragma once",
        "",
        "#include <stdint.h>",
        "#ifndef PROGMEM",
        "#define PROGMEM",
        "#endif",
        "",
        f"constexpr uint16_t MARK_ART_PX = {ART_PX};",
        f"constexpr uint8_t MARK_COLOUR_POOL = {POOL};",
        "",
        "struct MarkArt {",
        "  const char* name;",
        "  const uint16_t* palette;  // 16 RGB565 colours",
        "  const uint8_t* runs;",
        "  uint16_t runBytes;",
        "};",
        "",
    ]
    total_runs = 0
    total_svg = 0
    for key, name, arr, palette, runs, svg in marks:
        total_runs += len(runs) + 32
        total_svg += len(svg)
        out.append(f"static const uint16_t MARK_PALETTE_{key}[16] PROGMEM = {{")
        out.append("    " + ", ".join(f"0x{rgb565(c):04X}" for c in palette) + "};")
        out.append(f"static const uint8_t MARK_RUNS_{key}[{len(runs)}] PROGMEM = {{")
        out.append(c_bytes(runs))
        out.append("};")
        out.append("")

    def table(name, entries):
        out.append(f"static const MarkArt {name}[{len(entries)}] = {{")
        for key, label, *_ in entries:
            out.append(f'    {{"{label}", MARK_PALETTE_{key}, MARK_RUNS_{key}, '
                       f"sizeof(MARK_RUNS_{key})}},")
        out.append("};")

    table("HOUR_MARK_ART", marks[:len(HOURS)])
    table("POMODORO_MARK_ART", marks[len(HOURS):])
    out.append("")
    out.append(f"// {len(marks)} marks, {total_runs} bytes of flash.")
    HEADER.write_text("\n".join(out) + "\n", encoding="utf-8")
    return total_runs, total_svg


def decode(runs, px=ART_PX):
    arr = np.zeros((px, px), np.uint8)
    y = x = 0
    for b in runs:
        n, v = (b >> 4) + 1, b & 15
        arr[y, x:x + n] = v
        x += n
        if x >= px:
            x = 0
            y += 1
    return arr


def sheet(marks, path):
    """Each mark twice: the web drawing rendered large, and the glass bitmap
    decoded from its packed runs and enlarged, so what is reviewed is exactly
    what ships."""
    tile, gap = 224, 18
    cols = len(HOURS)
    rows = 2
    w = cols * (tile + gap) + gap
    h = rows * 2 * (tile + gap) + gap + 40
    img = Image.new("RGB", (w, h), INK)
    for i, (key, name, arr, palette, runs, svg, hi) in enumerate(marks):
        r, c = divmod(i, cols) if i < len(HOURS) else (1, i - len(HOURS))
        x = gap + c * (tile + gap)
        y = gap + r * 2 * (tile + gap)
        img.paste(hi.resize((tile, tile), Image.LANCZOS), (x, y))
        dec = decode(runs)
        glass = Image.fromarray(np.array(palette, np.uint8)[dec], "RGB")
        img.paste(glass.resize((tile, tile), Image.NEAREST), (x, y + tile + gap // 2))
    img.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--sheet-only", action="store_true",
                    help="draw the review sheet without touching MarkArt.h")
    ap.add_argument("--sheet", default=str(SVG_DIR / "sheet.png"))
    args = ap.parse_args()

    SVG_DIR.mkdir(parents=True, exist_ok=True)
    drawn = []
    for ladder, cairns in ((HOURS, False), (POMODOROS, True)):
        for key, name, fn in ladder:
            sc = build(fn, cairns)
            rgb, alpha = render(sc, ART_PX)
            img = on_ground(rgb, alpha)
            drawn.append((key, name, sc, img, mark_centres(img)))
    hours = shared_pool([d[4] for d in drawn[:len(HOURS)]], POOL_HOURS)
    cairns = shared_pool([d[4] for d in drawn[len(HOURS):]], POOL_POMODOROS)
    pool = hours + [c for c in cairns if c not in hours]
    marks = []
    for i, (key, name, sc, img, (centres, _)) in enumerate(drawn):
        palette = palette_from_pool(centres, hours if i < len(HOURS) else cairns)
        arr = dither_to(img, palette)
        runs = pack_runs(arr)
        svg = svg_text(sc, key)
        hrgb, halpha = render(sc, 448, 2)
        marks.append((key, name, arr, palette, runs, svg, on_ground(hrgb, halpha)))
        if not args.sheet_only:
            (SVG_DIR / f"{key.lower()}.svg").write_text(svg, encoding="utf-8")
        used = len({c for c in palette})
        print(f"{name:15s} {len(runs):5d} bytes on the glass, {used:2d} colours, "
              f"{len(svg):6d} of SVG")
    print(f"{len(pool) + 1} colours across every mark")
    sheet(marks, args.sheet)
    if not args.sheet_only:
        runs, _ = write_header([m[:6] for m in marks])
        print(f"wrote {HEADER.relative_to(ROOT)}: {runs} bytes of flash")
        # The web's copy: the SVGs just written, as one gzipped sprite.
        from marksprite import SPRITE_HEADER, write_sprite_header
        raw, packed = write_sprite_header()
        print(f"wrote {SPRITE_HEADER.relative_to(ROOT)}: {raw} bytes of SVG, "
              f"{packed} gzipped")


if __name__ == "__main__":
    main()
