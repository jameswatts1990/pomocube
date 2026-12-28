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
  * A dark text-on-ground pair under the 4.5:1 the palette holds itself to
    (DESIGN.md 1). Contrast cannot be eyeballed, and the pair that needs
    measuring is never the one that looks wrong.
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

CONNECTIVITY = "ESP32_S3_Pomodoro/Connectivity.cpp"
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
}

# Text-on-ground pairs the dark appearance has to clear: the token holding the
# text colour, the token holding the ground under it, and what the pair is.
DARK_CONTRAST = [
    ("ink", "paper", "body text on the page"),
    ("muted", "paper", "captions and units on the page"),
    ("muted", "surface", "captions on a raised card"),
    ("muted", "inset", "captions in a recessed panel"),
    ("label", "surface", "form labels on a card"),
    ("ink", "field-bg", "what you type into a field"),
    ("chip-ink", "chip-bg", "a status chip"),
    ("on-invert", "ink", "a filled primary button"),
]
FLOOR = 4.5

# The device constants that have to agree with a dark CSS token, since both
# surfaces are describing the same colour.
SHARED = [("T_INK_SURFACE", "surface"), ("T_INK", "paper")]
# And the side accents, which have no dark value: the same colour on both
# grounds, so it is the light declaration the panel has to agree with. A side
# default changed in Theme.h and not here, or the reverse, is a side that is
# one colour on the glass and another in the browser.
SHARED_LIGHT = [("T_LIME", "lime"), ("T_LILAC", "lilac"),
                ("T_CORAL", "coral"), ("T_MINT", "mint"),
                ("T_APRICOT", "apricot")]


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
    print("dark appearance contrast:")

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

    # 4. The dark pairs have to be readable.
    for text, ground, what in DARK_CONTRAST:
        fore = channels(dark.get(text, light.get(text)))
        back = channels(dark.get(ground, light.get(ground)))
        if fore is None or back is None:
            problems.append(
                "cannot measure %s (--%s on --%s)" % (what, text, ground))
            continue
        measured += 1
        ratio = contrast(fore, back)
        # Printed whether it passes or not. A margin that has been quietly
        # shrinking is worth seeing before it crosses the floor.
        print("  %5.2f:1  %s (--%s on --%s)" % (ratio, what, text, ground))
        if ratio < FLOOR:
            problems.append("%s: --%s on --%s is %.2f:1, under %.1f:1"
                            % (what, text, ground, ratio, FLOOR))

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
