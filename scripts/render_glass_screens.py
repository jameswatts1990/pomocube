#!/usr/bin/env python3
"""Regenerates the pictures of the round display in docs/images/glass/.

The README and the user guide show the glass itself, not a photograph of it.
A photograph goes stale the moment a string or a margin moves; these are drawn
by the firmware's own render code on the host, through the same harness that
tests/glass_render_test.py uses to check every frame, so rerunning this after a
layout change brings the pictures with it.

Each frame is cut to the 240 px circle the panel actually shows, given a thin
bezel so it reads as the device on a white or a dark page, and written at twice
size for high-density screens. The corners are transparent.

Usage:

    python scripts/render_glass_screens.py

Needs a host C++ compiler (as the glass render test does) and Pillow.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "images" / "glass"

# Output name -> the harness's frame label. The labels are the test's own case
# names, so a renamed case fails here loudly rather than leaving an old picture.
SCREENS = {
    "standby": "standby",
    "provisional": "provisional",
    "running": "running",
    "paused": "paused-by-tap",
    "in-the-hand": "paused-in-the-hand",
    "switching": "turn--the-new-side-counting-in",
    "glance": "timer-glance",
    "pomodoro-complete": "Pomodoro-complete",
    "break-length": "break-length",
    "break-over": "break-over",
    "timer-ended": "timer-ended",
    "session-ended": "session-ended",
    "face": "face-view",
    "marks": "hour-marks--earned",
    "menu": "menu-0--session",
    "life-support": "reminder-0",
    "in-the-air": "moving--in-the-air",
    "still-on": "still-on-",
    "hold-to-sleep": "hold-to-sleep",
    "asleep": "asleep",
    "calibrating": "calibrating-side-1-0",
    "setup-welcome": "setup--welcome",
    "setup-join": "setup--join-the-network",
    "running-larger": ("running", "larger"),
}

# The strip at the top of the README: one session, start to finish.
HERO = ["standby", "running", "pomodoro-complete", "break-length", "session-ended"]

# Pip's strip in the README, on ink as a new cube starts: standby, looking about
# beside a timer, a finished Pomodoro, a break, and asleep on a dimmed standby.
# Harness labels, drawn only into the strip.
PIP = ["face-view-on-standby--dark", "face-view--tilted-left--dark", "cameo--celebrating--dark",
       "face-view--break--dark", "standby-dimmed-on-Pip--asleep--dark"]

PANEL = 240
SCALE = 2
BEZEL = 6          # px at panel scale
BEZEL_COLOUR = (38, 41, 40, 255)


def glass(frame):
    from PIL import Image, ImageDraw

    size = (PANEL + 2 * BEZEL) * SCALE
    big = frame.convert("RGBA").resize((PANEL * SCALE, PANEL * SCALE), Image.LANCZOS)
    # Draw the masks at 4x and shrink, so the circle's edge is smooth.
    ss = 4
    mask = Image.new("L", (size * ss, size * ss), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, size * ss - 1, size * ss - 1), fill=255)
    mask = mask.resize((size, size), Image.LANCZOS)
    inner = Image.new("L", (PANEL * SCALE * ss,) * 2, 0)
    ImageDraw.Draw(inner).ellipse((0, 0, PANEL * SCALE * ss - 1, PANEL * SCALE * ss - 1),
                                  fill=255)
    inner = inner.resize((PANEL * SCALE,) * 2, Image.LANCZOS)

    out = Image.new("RGBA", (size, size), BEZEL_COLOUR)
    out.paste(big, (BEZEL * SCALE, BEZEL * SCALE), inner)
    out.putalpha(mask)
    return out


def save(image, path):
    # A palette PNG is a quarter the size and indistinguishable here: the glass
    # has a dozen theme colours plus their antialiased edges.
    from PIL import Image
    image.quantize(256, method=Image.Quantize.FASTOCTREE).save(path, optimize=True)


def main():
    try:
        from PIL import Image
    except ImportError:
        print("Pillow is not installed: pip install pillow", file=sys.stderr)
        return 2

    with tempfile.TemporaryDirectory() as frames:
        result = subprocess.run([sys.executable, str(ROOT / "tests" / "glass_render_test.py"),
                                 "--images", frames], stdout=subprocess.DEVNULL)
        if result.returncode:
            print("The glass render failed; run tests/glass_render_test.py to see why.",
                  file=sys.stderr)
            return result.returncode

        OUT.mkdir(parents=True, exist_ok=True)
        rendered = {}
        for name, source in SCREENS.items():
            label, size = source if isinstance(source, tuple) else (source, "standard")
            path = Path(frames) / ("%s-%s.ppm" % (label, size))
            if not path.exists():
                print("error: the harness drew no frame called '%s'" % path.name,
                      file=sys.stderr)
                return 1
            image = glass(Image.open(path))
            save(image, OUT / (name + ".png"))
            rendered[name] = image
            print("wrote", (OUT / (name + ".png")).relative_to(ROOT))

        pip = []
        for label in PIP:
            path = Path(frames) / ("%s-standard.ppm" % label)
            if not path.exists():
                print("error: the harness drew no frame called '%s'" % path.name,
                      file=sys.stderr)
                return 1
            pip.append(glass(Image.open(path)))

        for name, images in (("session-strip", [rendered[n] for n in HERO]),
                             ("pip-strip", pip)):
            save(strip(images), OUT / (name + ".png"))
            print("wrote", (OUT / (name + ".png")).relative_to(ROOT))
    return 0


def strip(images):
    from PIL import Image
    gap = 24 * SCALE
    side = images[0].width
    out = Image.new("RGBA", (len(images) * side + (len(images) - 1) * gap, side), (0, 0, 0, 0))
    for i, image in enumerate(images):
        out.paste(image, (i * (side + gap), 0), image)
    return out


if __name__ == "__main__":
    sys.exit(main())
