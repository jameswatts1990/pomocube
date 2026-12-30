#!/usr/bin/env python3
"""Fails any spacing or font size in the web sheets that is not on the scale.

DESIGN.md 1a gives the site one scale for space and one for type, and the
sheets had drifted from both before it existed: 26 different margins, paddings
and gaps and 25 font sizes, so two boxes side by side started their text on
different lines and nobody had decided that they should. Moving every value
onto the scale fixed that once. This check stops it coming back, because a
value one step off is invisible in review and only shows when two cards are
next to each other in a browser.

What it reads: the device stylesheet (the STYLESHEET literal in
ConnectivityShell.cpp, as the browser receives it) and the installer's <style> block
in web/flash/index.html.

What it holds to the scale:

  * margin, padding, gap and their longhands. A length is a --space-* step
    (or --stack, or --card-pad), 0, auto, a percentage or a viewport unit, or
    a px literal equal to a step. calc() and env() are read term by term, so
    `calc(var(--space-7) + env(safe-area-inset-bottom))` passes and
    `calc(var(--space-4) + 3px)` does not.
  * font-size, and the size in the font shorthand. A --text-* token, a px or
    rem literal equal to a step, or a relative size: em and % follow a parent
    that is itself on the scale, and calc() over the live face's --face is a
    fraction of a drawing, not a reading size. clamp() is fluid display type -
    the headline figures and titles - and its bounds are the viewport's
    business rather than the scale's, so it is exempt.

Radii, borders and the dimensions of drawn things (a dial, a chip, a stripe)
are geometry and not checked here.

Usage: python scripts/check_tokens.py
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEVICE = ROOT / "ESP32_S3_Pomodoro" / "ConnectivityShell.cpp"
INSTALLER = ROOT / "web" / "flash" / "index.html"

BACKSLASH = chr(92)

SPACE_PX = {0, 4, 8, 12, 16, 24, 32, 48}
TEXT_PX = {13, 14, 15, 17, 20, 24, 32, 48}
SPACE_TOKENS = {f"--space-{n}" for n in range(1, 8)} | {"--stack", "--card-pad"}
TEXT_TOKENS = {"--text-" + s for s in
               ("xs", "sm", "base", "lg", "xl", "2xl", "3xl", "4xl")}

SPACING = re.compile(r"^(margin|padding)(-(top|right|bottom|left|inline|block)"
                     r"(-(start|end))?)?$|^(row-|column-)?gap$")


def literal_text(lines):
    """The concatenated content of the C string literals on these lines."""
    out = []
    for line in lines:
        i, in_string, escaped = 0, False, False
        while i < len(line):
            char = line[i]
            if in_string:
                if escaped:
                    escaped = False
                    out.append(char)
                elif char == BACKSLASH:
                    escaped = True
                elif char == '"':
                    in_string = False
                else:
                    out.append(char)
            else:
                if char == '"':
                    in_string = True
                elif char == "/" and line[i + 1:i + 2] == "/":
                    break
            i += 1
    return "".join(out)


def device_css():
    lines = DEVICE.read_text(encoding="utf-8").splitlines()
    start = next(i for i, l in enumerate(lines)
                 if l.startswith("static const char STYLESHEET[] ="))
    end = next(i for i in range(start, len(lines)) if lines[i].strip() == ";")
    return literal_text(lines[start + 1:end])


def installer_css():
    text = INSTALLER.read_text(encoding="utf-8")
    css = "".join(re.findall(r"<style>(.*?)</style>", text, re.S))
    return re.sub(r"/\*.*?\*/", "", css, flags=re.S)


def declarations(css):
    """(selector, property, value) for every declaration, at-rules unwrapped."""
    out = []
    selectors = []
    buf = ""
    depth_selectors = []
    for char in css:
        if char == "{":
            depth_selectors.append(buf.strip())
            buf = ""
        elif char == "}":
            body = buf
            buf = ""
            selector = depth_selectors.pop() if depth_selectors else ""
            for part in re.split(r";(?![^(]*\))", body):
                if ":" not in part:
                    continue
                prop, value = part.split(":", 1)
                out.append((selector, prop.strip().lower(), value.strip()))
        else:
            buf += char
    del selectors
    return out


def terms(value):
    """The top-level-ish length terms of a value, with var()/env() kept whole."""
    return re.findall(r"var\([^)]*\)|env\([^)]*\)|-?[\d.]+[a-z%]*|[a-z-]+",
                      value)


def spacing_ok(value):
    # A fraction of the live face's diameter is part of a drawing that scales
    # as one piece (DESIGN.md 2a), like the font sizes inside it.
    if "var(--face)" in value:
        return []
    bad = []
    for term in terms(value.replace("!important", "")):
        if term.startswith("var("):
            name = term[4:-1].split(",")[0].strip()
            if name not in SPACE_TOKENS:
                bad.append(term)
        elif term.startswith("env("):
            continue
        elif re.fullmatch(r"-?[\d.]+px", term):
            if abs(float(term[:-2])) not in SPACE_PX:
                bad.append(term)
        elif re.fullmatch(r"-?[\d.]+(rem|em)", term):
            if float(re.match(r"-?[\d.]+", term).group()) != 0:
                bad.append(term)
        elif re.fullmatch(r"-?[\d.]+", term):
            # A bare number: 0, or the multiplier in calc(... * -1).
            if float(term) not in (0, 1, -1):
                bad.append(term)
        # %, vh, vw, auto, calc, keywords: not the scale's concern.
    return bad


def size_ok(value):
    if value.startswith("clamp("):
        return []
    bad = []
    for term in terms(value):
        if term.startswith("var("):
            name = term[4:-1].split(",")[0].strip()
            if name not in TEXT_TOKENS and name != "--face":
                bad.append(term)
        elif re.fullmatch(r"[\d.]+px", term):
            if float(term[:-2]) not in TEXT_PX:
                bad.append(term)
        elif re.fullmatch(r"[\d.]+rem", term):
            if round(float(term[:-3]) * 16, 3) not in TEXT_PX:
                bad.append(term)
    return bad


def font_shorthand_size(value):
    """The size in `font:800 1rem/1 inherit` - the term before any slash."""
    match = re.search(r"(?:^|\s)([\d.]+(?:px|rem|em|%))(?:/|\s|$)", value)
    return match.group(1) if match else None


def check(name, css):
    failures = []
    for selector, prop, value in declarations(css):
        if prop.startswith("--"):
            continue
        if SPACING.match(prop):
            bad = spacing_ok(value)
        elif prop == "font-size":
            bad = size_ok(value)
        elif prop == "font":
            size = font_shorthand_size(value)
            bad = size_ok(size) if size else []
        else:
            continue
        if bad:
            failures.append(f"{name}: {selector} {{{prop}:{value}}} - "
                            f"off the scale: {', '.join(bad)}")
    return failures


def main():
    failures = check("device sheet", device_css())
    failures += check("installer", installer_css())
    if failures:
        for line in failures:
            print("FAIL:", line)
        print(f"{len(failures)} declaration(s) off the scale; see DESIGN.md 1a")
        return 1
    print("every margin, padding, gap and font size in both sheets is on the scale")
    return 0


if __name__ == "__main__":
    sys.exit(main())
