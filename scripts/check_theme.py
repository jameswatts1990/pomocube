#!/usr/bin/env python3
"""Check that the light and dark appearances are both complete and legible.

Four failures this catches, none of which reports itself anywhere:

  * A ``var(--token)`` the palette never declares. CSS drops the declaration
    without a word, so the element keeps whatever it inherited - which on a
    dark ground is usually a light value, and often still readable enough in a
    screenshot to survive a glance.
  * A token given a light value and no dark one. The same silence, and the
    likelier of the two: light is the base and dark is the override, so every
    colour added from here on has to be given a value twice.
  * A text role under WCAG 1.4.3 on any ground it is set on, in either
    appearance: 4.5:1 for body text, 3:1 for large text (DESIGN.md 1).
    Contrast cannot be eyeballed, and the pair that needs measuring is never
    the one that looks wrong - the caption under "Focused today" was 2.5:1 in
    the light theme for as long as the light theme was only measured by eye.
  * A rule that hardcodes its text colour on a ground that moves. The site has
    three panels that are dark by structure rather than by preference - the
    hero card, the live panel, the chart card - and every child of them is
    styled light-on-dark, so the next author to add one copies
    `background:var(--ink);color:#fff` from a neighbour and ships a near-white
    card carrying white text in one appearance only. This one has already
    happened once, to the chart card, and got past the first three checks.

It also checks that the hex the browser is handed quantises to the RGB565
constant the panel is given, which is the direction that invariant runs in:
Theme.h holds the nearest encodable colour to the CSS value, not the value
itself. Get this wrong and the two surfaces are describing the same token in
two different colours, which is the drift DESIGN.md 1 exists to prevent.

Run from the repository root:
    python scripts/check_theme.py
"""

import re
import sys

CONNECTIVITY = "ESP32_S3_Pomodoro/ConnectivityShell.cpp"
THEME = "ESP32_S3_Pomodoro/Theme.h"
QUOTE = chr(34)

# Tokens deliberately the same on both grounds, with the reason. The hero card,
# the live panel and the dimming veil are dark by STRUCTURE rather than by
# preference - the site is a paper page carrying one ink card, and the cube's
# running timer is that card (DESIGN.md 2) - so the setting must not reach
# them. Anything not listed here has to be given a dark value.
FIXED_BY_DESIGN = {
    "ink-ground": "the hero card and live panel are dark on both grounds",
    "veil": "the veil darkens the page; as --ink it would whiten a dark one",
    "lime": "a side accent, one colour per side everywhere",
    "lilac": "a side accent, one colour per side everywhere",
    "coral": "a side accent, one colour per side everywhere",
    "mint": "a side accent, one colour per side everywhere",
    "apricot": "a side accent, one colour per side everywhere",
    "radius": "geometry, not colour",
    "muted-ink": "captions on the ink panels, which are ink on both grounds",
}

# Every text role on every ground it is set on, measured in BOTH appearances.
# Each entry is (text, ground, what, size). Text and ground are a token name or
# a literal colour; a translucent ground is laid over that appearance's paper,
# which is what the reader sees through it. Size is "body" (4.5:1) or "large"
# (3:1, WCAG's 18.66 px bold and up), and "large" is claimed only where every
# use of the pair is that big.
#
# The ink panels are measured separately, below, because their roles are not
# the palette's: they are ink on both grounds and restate their own captions.
CONTRAST = [
    # On paper and the surfaces raised from it.
    ("ink", "paper", "body text on the page", "body"),
    ("muted", "paper", "captions and units on the page", "body"),
    ("label", "paper", "form labels on the page", "body"),
    ("ink", "surface", "body text on a raised card", "body"),
    ("muted", "surface", "captions on a raised card", "body"),
    ("label", "surface", "form labels on a card", "body"),
    ("ink", "card-bg", "body text on a translucent card", "body"),
    ("muted", "card-bg", "captions on a translucent card", "body"),
    ("muted", "inset", "captions in a recessed panel", "body"),
    ("ink", "field-bg", "what you type into a field", "body"),
    ("muted", "field-bg", "placeholder and hint in a field", "body"),
    ("chip-ink", "chip-bg", "a status chip", "body"),
    ("on-invert", "ink", "a filled primary button", "body"),
    # On the accent fills, which carry paper ink in both appearances (§3).
    ("#141916", "lime", "ink on a lime fill", "body"),
    ("#141916", "lilac", "ink on a lilac fill", "body"),
    ("#141916", "coral", "ink on a coral fill", "body"),
    ("#141916", "mint", "ink on a mint fill", "body"),
    ("#141916", "apricot", "ink on an apricot fill", "body"),
    ("#525952", "lilac", "a caption on the lilac metric card", "body"),
    ("#525952", "mint", "a caption on the mint metric card", "body"),
    ("#525952", "#ffe0d9", "a caption on the blush metric card", "body"),
    # The danger register and the confirmations beside it.
    ("#8d281e", "#ffe3df", "a refusal on the danger fill", "body"),
    ("#1f5130", "#e2f0e4", "a ready calendar on its fill", "body"),
    # The bar, which is ink by structure on both grounds.
    ("#aeb5af", "navbar", "a tab label on the bar", "body"),
    ("#141916", "#f3f1eb", "the current tab", "body"),
]
BODY_FLOOR = 4.5
LARGE_FLOOR = 3.0
FLOOR = BODY_FLOOR  # The hardcoded-colour rule below holds everything to body.

# The panels that are ink by structure (DESIGN.md 2), and the prefix that marks
# a rule as drawn inside one. Their own text colour, the caption colour as it
# resolves inside them, and every colour a rule under them sets are measured
# against --ink-ground, unless that rule paints its own ground.
INK_PANELS = {
    ".hero-card": ".hero-",
    ".live-panel": ".live-",
    ".chart-card": ".chart-",
    ".gesture": ".gesture",
    ".cube-card": ".cube-",
}
# Rules inside an ink panel whose class does not carry the panel's prefix.
INK_DESCENDANTS = {".seg": ".chart-card"}
# Text on an ink panel that is only ever set large: the live panel's activity
# name and figure, which are bold and at least 18.66 px at every width.
LARGE_ON_INK = {".live-name", ".live-figure"}

# The device constants that have to agree with a dark CSS token, since both
# surfaces are describing the same colour.
SHARED = [("T_INK_SURFACE", "surface"), ("T_INK", "paper")]
# And the side accents, which have no dark value: the same colour on both
# grounds, so it is the light declaration the panel has to agree with. A side
# default changed in Theme.h and not here, or the reverse, is a side that is
# one colour on the glass and another in the browser.
SHARED_LIGHT = [("T_LIME", "lime"), ("T_LILAC", "lilac"),
                ("T_CORAL", "coral"), ("T_MINT", "mint"),
                ("T_APRICOT", "apricot"), ("T_MUTED_INK", "muted-ink")]


def css_source(path):
    """The CSS as the browser receives it: the C++ literals, concatenated."""
    text = open(path, encoding="utf-8").read()
    # Bounded by the opening quote of the first literal and the one that closes
    # the block, so the quote pairing below starts on a real string boundary
    # rather than partway through one.
    start = text.index(QUOTE + ":root{")
    # The literal that closes the block opens with the last rule's own brace,
    # so the region stops just before it and the brace is put back by hand.
    end = text.index(QUOTE + "}</style></head><body")
    region = re.sub(r"^[ \t]*//.*$", "", text[start:end], flags=re.M)
    return "".join(
        re.findall(QUOTE + "([^" + QUOTE + "]*)" + QUOTE, region)) + "}"


def block(css, selector):
    """The custom properties inside one rule, as {token: value}."""
    at = css.index(selector + "{")
    body = css[at + len(selector) + 1:css.index("}", at)]
    out = {}
    for part in re.split(r";(?![^(]*\))", body):
        match = re.match(r"\s*--([\w-]+)\s*:\s*(.+)$", part, re.S)
        if match:
            out[match.group(1)] = match.group(2).strip()
    return out


def channels(value):
    """The RGB of a hex or rgb()/rgba() colour, or None if it is neither."""
    value = (value or "").strip()
    hexed = re.fullmatch(r"#([0-9a-fA-F]{3}|[0-9a-fA-F]{6})", value)
    if hexed:
        digits = hexed.group(1)
        if len(digits) == 3:
            digits = "".join(c * 2 for c in digits)
        return tuple(int(digits[i:i + 2], 16) for i in (0, 2, 4))
    call = re.fullmatch(r"rgba?\(([^)]*)\)", value)
    if call:
        parts = [p.strip() for p in call.group(1).split(",")]
        if len(parts) >= 3:
            return tuple(int(float(p)) for p in parts[:3])
    return None


def alpha(value):
    """The alpha of an rgba() colour, 1 for anything opaque."""
    call = re.fullmatch(r"rgba\(([^)]*)\)", (value or "").strip())
    if call:
        parts = [p.strip() for p in call.group(1).split(",")]
        if len(parts) == 4:
            return float(parts[3])
    return 1.0


def resolve(value, palette, scope=None, depth=0):
    """A colour value to RGB, following var() through a scope then a palette.

    `scope` holds custom properties a rule restates for its subtree, which is
    how the ink panels give --muted its value on their own ground. Translucent
    colours come back as (rgb, alpha) so the caller can lay them over a ground.
    """
    value = (value or "").strip()
    if depth > 8:
        return None
    if value.startswith("#") or value.startswith("rgb"):
        rgb = channels(value)
        return None if rgb is None else (rgb, alpha(value))
    call = re.fullmatch(r"var\(--([\w-]+)\s*(?:,\s*(.+))?\)", value)
    if call:
        token, fallback = call.group(1), call.group(2)
        for source in (scope or {}, palette):
            if token in source:
                return resolve(source[token], palette, scope, depth + 1)
        if fallback:
            return resolve(fallback, palette, scope, depth + 1)
        return None
    if value in palette:
        return resolve(palette[value], palette, scope, depth + 1)
    return None


def over(colour, ground):
    """`colour` as (rgb, alpha) composited over an opaque `ground`."""
    rgb, a = colour
    return tuple(int(round(a * c + (1 - a) * g)) for c, g in zip(rgb, ground))


def luminance(rgb):
    def channel(v):
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4

    red, green, blue = (channel(c) for c in rgb)
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(a, b):
    first, second = luminance(a), luminance(b)
    return (max(first, second) + 0.05) / (min(first, second) + 0.05)


def to_rgb565(rgb):
    """hex24ToRgb565 from CoreLogic.h: the nearest colour the panel can hold."""
    red, green, blue = rgb
    return ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)


def literal_on_token(css):
    """Rules pairing a hardcoded text colour with a tokenised background.

    Yields (selector, colour literal, background token). Only a plain single
    colour counts on either side: a gradient, a layered background or a
    `color` that is itself a var() is not this mistake and cannot be measured
    as one.
    """
    for rule in re.finditer(r"([^{}]+)\{([^{}]*)\}", css):
        selector, body = rule.group(1).strip(), rule.group(2)
        if selector.startswith("@") or selector.startswith(":root"):
            continue
        fore = re.search(r"(?:^|;)\s*color\s*:\s*(#[0-9a-fA-F]{3,6})\s*(?:;|$)",
                         body)
        back = re.search(
            r"(?:^|;)\s*background(?:-color)?\s*:\s*var\(--([\w-]+)\)\s*(?:;|$)",
            body)
        if fore and back:
            yield selector, fore.group(1), back.group(1)


def main():
    css = css_source(CONNECTIVITY)
    light = block(css, ":root")
    dark = block(css, "html[data-theme=dark]")
    problems, measured = [], 0

    # 1. Every token the rules reference has to resolve to something. A var()
    #    carrying a fallback already does, whatever the palette says - which is
    #    how the live panel's accent, sweep and spin work: the server sets them
    #    on the element, and the fallback covers the frame before it does. Only
    #    a bare reference can go silently unresolved.
    bare = set(re.findall(r"var\(--([\w-]+)\)", css))
    declared = set(light) | set(re.findall(r"--([\w-]+)\s*:", css))
    for token in sorted(bare - declared):
        problems.append("var(--%s) is used with no fallback and never declared"
                        % token)

    # 2. Every colour in the light palette needs a dark value or a reason.
    for token, value in sorted(light.items()):
        if token in FIXED_BY_DESIGN or token in dark:
            continue
        if channels(value) is None and "rgba" not in value:
            continue  # A length or a keyword rather than a colour.
        problems.append(
            "--%s: %s has no dark value and no entry in FIXED_BY_DESIGN"
            % (token, value))

    # 3. A dark override of something never declared light is a typo.
    for token in sorted(set(dark) - set(light)):
        problems.append(
            "--%s is overridden for dark but not declared in :root" % token)

    # 4. Every text role has to be readable on every ground, in both
    #    appearances. Printed whether it passes or not: a margin that has been
    #    quietly shrinking is worth seeing before it crosses the floor.
    palettes = (("light", light), ("dark", dict(light, **dark)))
    print("text contrast, light / dark (floor 4.5:1 body, 3:1 large):")

    def measure(what, size, pairs):
        nonlocal measured
        floor = LARGE_FLOOR if size == "large" else BODY_FLOOR
        cells = []
        for appearance, fore, back in pairs:
            if fore is None or back is None:
                problems.append("cannot measure %s in %s" % (what, appearance))
                cells.append("  ?   ")
                continue
            measured += 1
            ratio = contrast(fore, back)
            cells.append("%5.2f" % ratio)
            if ratio < floor:
                problems.append("%s is %.2f:1 in %s, under %.1f:1 for %s text"
                                % (what, ratio, appearance, floor, size))
        print("  %s / %s  %s%s" % (cells[0], cells[1], what,
                                   " (large)" if size == "large" else ""))

    for text, ground, what, size in CONTRAST:
        pairs = []
        for appearance, palette in palettes:
            paper = resolve("paper", palette)[0]
            fore, back = resolve(text, palette), resolve(ground, palette)
            if back is not None:
                back = over(back, paper)
            if fore is not None and back is not None:
                fore = over(fore, back)
            pairs.append((appearance, fore, back))
        measure("%s (%s on %s)" % (what, text, ground), size, pairs)

    # 4a. The ink panels. Each one's own text colour and its caption colour as
    #     it resolves inside it - which is where a shared class like
    #     .metric-note lands when it is reused on ink - then every colour a
    #     rule under it sets.
    rules = [(m.group(1).strip(), m.group(2))
             for m in re.finditer(r"([^{}]+)\{([^{}]*)\}", css)
             if not m.group(1).strip().startswith("@")]

    def props(body):
        out = {}
        for part in re.split(r";(?![^(]*\))", body):
            match = re.match(r"\s*([\w-]+)\s*:\s*(.+)$", part, re.S)
            if match:
                out[match.group(1)] = match.group(2).strip()
        return out

    for panel, prefix in INK_PANELS.items():
        scope, own = {}, None
        for selector, body in rules:
            if panel in [part.strip() for part in selector.split(",")]:
                declared = props(body)
                scope.update({k[2:]: v for k, v in declared.items()
                              if k.startswith("--")})
                own = declared.get("color", own)
        for role, value in (("text", own), ("captions", "var(--muted)")):
            pairs = []
            for appearance, palette in palettes:
                ground = resolve("ink-ground", palette, scope)[0]
                fore = resolve(value, palette, scope)
                pairs.append((appearance,
                              None if fore is None else over(fore, ground),
                              ground))
            measure("%s on %s (%s)" % (role, panel, value), "body", pairs)

        for selector, body in rules:
            parts = [part.strip() for part in selector.split(",")]
            inside = [part for part in parts if prefix in part and
                      part != panel] + \
                [part for part in parts for cls, host in INK_DESCENDANTS.items()
                 if host == panel and part.startswith(cls)]
            declared = props(body)
            if not inside or "color" not in declared:
                continue
            value = declared["color"]
            if value in ("inherit", "currentColor", "transparent"):
                continue
            size = "large" if any(part.split(" ")[-1].split(":")[0] in
                                  LARGE_ON_INK for part in inside) else "body"
            pairs = []
            for appearance, palette in palettes:
                ground = resolve("ink-ground", palette, scope)[0]
                painted = declared.get("background",
                                       declared.get("background-color"))
                own_ground = resolve(painted, palette, scope) if painted \
                    else None
                if own_ground is not None:
                    ground = over(own_ground, ground)
                fore = resolve(value, palette, scope)
                pairs.append((appearance,
                              None if fore is None else over(fore, ground),
                              ground))
            measure("%s on %s (%s)" % (inside[0], panel, value), size, pairs)

    # 5. A rule that hardcodes its text colour must not draw that text on a
    #    ground that moves. This is the mistake --ink-ground exists to prevent
    #    and the one the eye does not catch: the site has three panels that are
    #    dark by structure and style every child light-on-dark, so the fourth
    #    author to add one copies `background:var(--ink);color:#fff` from a
    #    neighbour and ships a near-white card carrying white text - which is
    #    invisible rather than merely wrong, and only in one appearance.
    #
    #    Measured in BOTH appearances rather than argued about, which also
    #    clears the accent-filled cards: their fill does not move either, and
    #    restating the paper ink on them is exactly how they stay readable.
    for selector, fore_css, back_token in literal_on_token(css):
        fore = channels(fore_css)
        if fore is None:
            continue
        for appearance, palette in (("light", light), ("dark", dark)):
            value = palette.get(back_token, light.get(back_token))
            back = channels(value)
            if back is None:
                continue
            measured += 1
            ratio = contrast(fore, back)
            if ratio < FLOOR:
                problems.append(
                    "%s sets color:%s on background:var(--%s), which is %s in "
                    "%s - %.2f:1, under %.1f:1"
                    % (selector, fore_css, back_token, value, appearance,
                       ratio, FLOOR))

    # 6. The device's values must be the browser's values.
    theme = open(THEME, encoding="utf-8").read()
    pairs = [(n, t, dark) for n, t in SHARED] + \
        [(n, t, light) for n, t in SHARED_LIGHT]
    for name, token, palette in pairs:
        match = re.search(
            r"constexpr uint16_t %s = 0x([0-9A-Fa-f]{4})" % name, theme)
        if not match:
            problems.append("Theme.h no longer declares %s" % name)
            continue
        panel = int(match.group(1), 16)
        page = channels(palette.get(token))
        measured += 1
        if page is None:
            problems.append(
                "--%s has no hex to compare %s against" % (token, name))
        elif to_rgb565(page) != panel:
            problems.append(
                "--%s is #%02x%02x%02x, which the panel holds as 0x%04X, but "
                "%s is 0x%04X" % ((token,) + page + (to_rgb565(page), name,
                                                     panel)))

    print("checked %d light tokens against %d dark overrides, %d pairs measured"
          % (len(light), len(dark), measured))
    for problem in problems:
        print("  FAIL:", problem)
    if problems:
        print("\n%d appearance problem(s)" % len(problems))
        return 1
    print("both appearances are complete and clear the contrast floor")
    return 0


if __name__ == "__main__":
    sys.exit(main())
