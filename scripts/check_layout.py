#!/usr/bin/env python3
"""Check that every string the round display draws fits inside the glass.

Only the inscribed circle of the 240x240 panel is visible, and the panel simply
drops whatever falls outside it - no error, no warning, just a line that looks
mysteriously trimmed. That failure is invisible without hardware, so this reads
the layout back out of AppController.cpp, measures each string against the real
generated font metrics, and compares it with the chord available at that row.

Run from the repository root:
    python scripts/check_layout.py
"""

import glob
import re
import sys

QUOTE = chr(34)
QUOTED = re.compile(QUOTE + "([^" + QUOTE + "]*)" + QUOTE)

SKETCH = "ESP32_S3_Pomodoro"
CENTRE = 120

ROLE_FONT = {
    "Text::Eyebrow": "FontNunitoBold9pt.h",
    "Text::Meta": "FontNunito9pt.h",
    "Text::Body": "FontNunitoBold12pt.h",
    "Text::Title": "FontNunitoBold18pt.h",
    "Text::Hero": "FontNunitoBold24pt.h",
}
PILL_FONT = "FontNunitoBold9pt.h"  # drawPill always labels in the eyebrow face.
# The menu's ring leaves a much smaller circle than the glass: T_SAFE_R_MENU
# sits inside the hairline that closes the band's inner edge, and every row the
# menu draws is measured against it. An argument this map cannot resolve falls
# back to the LOOSEST radius below, so a menu row whose radius is not spelled
# out at the call site stops being checked rather than failing.
RADIUS = {"T_SAFE_R_PLAIN": 112, "T_SAFE_R_RING": 100, "T_SAFE_R_MENU": 92}
# The appearance marks from Theme.h. A mark is twice the height of the 9 pt face
# it sits beside and is centred on it, so a centredMarked() line is both wider
# and taller than its own text - which is the whole reason it needs measuring
# separately rather than being read as an ordinary centred() call.
MARK_RADIUS = 11
MARK_GAP = 6

# Stand-ins for text only known at runtime, chosen as the widest realistic case.
# A 24-character activity name is the configured maximum (ActivityConfig::name).
SAMPLES = {
    # Activity names are capped at 24 characters, but every screen that shows
    # one passes it through fitted() first, so the bound that matters is the
    # pixel budget given there - see FITTED below.
    "connectivity_->timeText()": "00:00",
    "connectivity_->dateText()": "WED 30 SEP",
    # Normally POMO-CUBE- and four hex digits from the MAC (cubeSetupSsid() in
    # CoreLogic.h), at most 170 px with A, the widest hex glyph. The fallback
    # for a board whose MAC cannot be read, POMO-CUBE-SETUP, is wider at 175,
    # so it is the one measured.
    "connectivity_->setupSsid()": "POMO-CUBE-SETUP",
    # Ten characters from the narrow alphabet in ConfigStore::generatePassword;
    # q is the widest glyph it can now produce.
    "connectivity_->setupPassword()": "q" * 10,
    "config_->data().devicePin": "000000",
    # The standby figures, at the widest wording CoreLogic.h can produce: a
    # full day of tracked work, and the widest streak wording. The storage warning is not measured here - it is a drawn mark rather
    # than a line of text, precisely so that it costs the face no row.
    "standbyFocusText_": "24h 59m focused today",
    # "No focus this week" is the widest of the three wordings the row can
    # carry; "400 day streak" and "7 of last 7 days" both measure narrower.
    "standbyStreakText_": "No focus this week",
    # The widest of the twelve labels (menuLabel() in CoreLogic.h). It was
    # "Wi-Fi password" at 171 px; the menu now writes WiFi without the hyphen
    # in its two network labels to buy back room on the name row, which inside
    # the ring's r=92 is the tightest row on the screen.
    "menuLabel(menuItem_)": "WiFi password",
    # The widest menu readout, and it moved when the battery row started
    # quoting time remaining instead of volts. At 207 px it beats both the
    # previous holder, "Sleep disabled in settings" (199), and the storage
    # line's longest form, "100% full, oldest deleted" (200); the trimmed
    # form that names a date, "100% full, from 30 May", is narrower (189).
    # This row wraps
    # rather than truncating, so it is the widest sample that bounds it - and
    # the wrap is exactly why the figure has to be right: a line that no longer
    # fits does not vanish, it silently takes a second row and pushes the rest
    # of the face down into the bezel.
    "detail": "100% / About 89 minutes",
    # The appearance entry's own value, kept apart from "detail" above. That
    # stand-in is the widest line any of the twelve entries can show; the
    # marked row can only ever show one of these two words, so measuring it
    # against the other would fail a line that fits on a screen that never
    # draws it. "Light" is the wider of the pair at 38 px against 34.
    "appearanceValue": "Light",
    # The hold-to-sleep timer's figure: whole seconds left, 3 at most.
    "sleepHoldDigits": "3",
    # The menu's action hint, at its widest wording.
    "menuHint": "Tap twice: restart",
    "status": "100%  Setup AP",
    "elapsed": "00:00",
    # The face view shows time PUT IN rather than time left, so unlike the
    # countdown it only grows: an open-ended timer left running all day reaches
    # a third pair of digits and stays there. renderFace() steps the face down
    # past five characters for exactly that, and this is the widest form the
    # smaller face has to hold.
    "faceElapsed": "24:59:59",
    "saved": "00:00",
    # The glance chip's label is the timer's own digits, which gain a third pair
    # at one hour - so the eight-character form is the widest it can hold. This
    # entry is load-bearing: without it sample() falls back to a six-character
    # numeric stand-in and under-measures the real worst case by 6 px.
    "glanceDigits": "00:00:00",
    # The end-session confirmation's consequence line, which quotes the tracked
    # time the same way and so gains its third pair at the same point.
    "endConfirmDigits": "00:00:00",
    # The completion face's Keep pill, from overtimeKeepText(): whole minutes
    # up to the 99-minute overtime cap. Without this entry the name fell back
    # to the six-digit stand-in and under-measured the real label.
    "keep": "Keep +99m",
    # "Still on?"'s line: "Last seen 00:00" with a clock, "End keeps" and
    # the kept figure without one. The second is the wider.
    "idleGuardSeenText": "End keeps 00:00:00",
    # Bounded by the web form: presets and custom breaks 1-240, provisional
    # threshold 2-60, sides 1-5, onboarding pages 1-3, battery 0-100.
    "c.breakPresets[0]": "240",
    "c.breakPresets[1]": "240",
    "c.breakPresets[2]": "240",
    "c.breakPresets[3]": "240",
    "customBreakMinutes_": "240",
    # The break selector's four, which are the presets or the long break
    # (5-60), so the presets' bound is the wider.
    "breakChoices[0]": "240",
    "breakChoices[1]": "240",
    "breakChoices[2]": "240",
    "breakChoices[3]": "240",
    "remaining": "60",
    "calibrationSide_": "5",
    "calibrationResultSide_": "5",
    "onboardingPage_ + 1": "3",
    "hardware_->batteryPercent()": "100",
}


def load_font(path):
    text = open(path, encoding="utf-8").read()
    first = int(re.search(r"0x([0-9A-Fa-f]+), 0x[0-9A-Fa-f]+, \d+ \};", text).group(1), 16)
    block = re.search(r"Glyphs\[\] PROGMEM = \{(.*?)\};", text, re.S).group(1)
    rows = re.findall(
        r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", block
    )
    return first, [tuple(int(v) for v in r) for r in rows]


FONTS = {}
for header in glob.glob(SKETCH + "/FontNunito*.h"):
    FONTS[header.replace("\\", "/").split("/")[-1]] = load_font(header)


def measure(text, font_file):
    """Ink width and height, mirroring Adafruit_GFX::getTextBounds."""
    first, glyphs = FONTS[font_file]
    x = 0
    minx, maxx = 1 << 30, -(1 << 30)
    miny, maxy = 1 << 30, -(1 << 30)
    for ch in text:
        index = ord(ch) - first
        if index < 0 or index >= len(glyphs):
            continue
        _, w, h, xa, xo, yo = glyphs[index]
        if w:
            minx = min(minx, x + xo)
            maxx = max(maxx, x + xo + w - 1)
            miny = min(miny, yo)
            maxy = max(maxy, yo + h - 1)
        x += xa
    if maxx < minx:
        return 0, 0, x
    return maxx - minx + 1, maxy - miny + 1, x


def advance_width(text, font_file):
    first, glyphs = FONTS[font_file]
    total = 0
    for c in text:
        index = ord(c) - first
        if 0 <= index < len(glyphs):
            total += glyphs[index][3]
    return total


def integer_sqrt(v):
    if v <= 0:
        return 0
    g = v
    n = (g + 1) // 2
    while n < g:
        g, n = n, (n + v // n) // 2
    return g


def safe_width(top, height, radius):
    top_dy = top - CENTRE
    bot_dy = top + height - 1 - CENTRE
    worst = top_dy if abs(top_dy) > abs(bot_dy) else bot_dy
    d = abs(worst)
    return 0 if d >= radius else 2 * integer_sqrt(radius * radius - d * d)


FITTED = re.compile(r"fitted\( *([^,]+), *(\d+), *(Text::\w+) *\)")


def fitted_budget(expr):
    """Return the pixel budget of a fitted() call, or None."""
    match = FITTED.fullmatch(expr.strip())
    return int(match.group(2)) if match else None


def sample(expr):
    """Resolve a C++ argument to the widest realistic string it can hold."""
    expr = expr.strip()
    if fitted_budget(expr) is not None:
        return None  # Handled by the caller as a pixel budget.
    literal = re.fullmatch(QUOTED, expr)
    if literal:
        return literal.group(1)
    parts = []
    for part in expr.split("+"):
        part = part.strip()
        lit = re.fullmatch(QUOTED, part)
        if lit:
            parts.append(lit.group(1))
            continue
        inner = part
        while inner.startswith("String(") and inner.endswith(")"):
            inner = inner[7:-1].strip()
        if inner in SAMPLES:
            parts.append(SAMPLES[inner])
        elif re.fullmatch(r"[\w:>\-\.\[\]()]+", inner):
            parts.append("8" * 6)  # Short numeric stand-in.
        else:
            return None
    return "".join(parts) if parts else None


def split_args(text):
    args, depth, current, in_string = [], 0, "", False
    for ch in text:
        if ch == QUOTE:
            in_string = not in_string
        if not in_string:
            if ch in "([":
                depth += 1
            elif ch in ")]":
                depth -= 1
            elif ch == "," and depth == 0:
                args.append(current)
                current = ""
                continue
        current += ch
    if current.strip():
        args.append(current)
    return [a.strip() for a in args]


def main():
    source = open(SKETCH + "/AppController.cpp", encoding="utf-8").read()
    source = re.sub(r"\n\s*//[^\n]*", "", source)  # Drop comment lines.
    flat = re.sub(r"\s+", " ", source)

    problems, checked, skipped = [], 0, 0

    for call, args_text in re.findall(
        r"\b(centredMarked|centredEyebrow|centred|drawPill)\(([^;]*?)\);", flat
    ):
        args = split_args(args_text)

        # centredMarked(text, y, role, colour, moon[, safeRadius]) draws a sun
        # or moon and a word as one centred group, so the box to compare
        # against the chord is the pair's rather than the text's.
        if call == "centredMarked":
            if len(args) < 5 or not re.fullmatch(r"-?\d+", args[1]):
                skipped += 1
                continue
            role = args[2]
            text = sample(args[0])
            if text is None or role not in ROLE_FONT:
                skipped += 1
                continue
            y = int(args[1])
            width, height, _adv = measure(text, ROLE_FONT[role])
            span = width + 2 * MARK_RADIUS + MARK_GAP
            centre_y = y + height // 2
            top = min(y, centre_y - MARK_RADIUS)
            bottom = max(y + height - 1, centre_y + MARK_RADIUS)
            radius_arg = args[5] if len(args) > 5 else "T_SAFE_R_PLAIN"
            available = safe_width(top, bottom - top + 1,
                                   RADIUS.get(radius_arg, 112))
            checked += 1
            if span > available:
                problems.append(
                    "centredMarked %r plus its mark needs %d px at y=%d "
                    "(rows %d..%d) but %d px is visible"
                    % (text, span, y, top, bottom, available)
                )
            continue

        if call == "drawPill":
            if len(args) < 6 or not all(re.fullmatch(r"-?\d+", a) for a in args[:4]):
                skipped += 1
                continue
            x, y, w, h = (int(a) for a in args[:4])
            text = sample(args[4])
            if text is None:
                skipped += 1
                continue
            checked += 1
            width, _height, _adv = measure(text, PILL_FONT)
            # A third of the pill's height clear on each side of the label. A
            # fully rounded pill's end caps curve in from there, so a label held
            # only 4 px from the ends - the old rule - sat on the curve and read
            # as overflowing even though every pixel of it was inside.
            clearance = 2 * (h // 3)
            if width > w - clearance:
                problems.append(
                    "pill %r needs %d px of label plus %d px of clearance "
                    "inside a %d px pill" % (text, width, clearance, w)
                )
            # drawPill's optional 9th argument is the radius it must stay
            # inside. A screen that fills the progress ring passes the ring's
            # inner bound, because a pill drawn over a filled ring is not
            # clipped by the panel and so fails silently on hardware.
            radius_arg = args[8] if len(args) > 8 else "T_SAFE_R_PLAIN"
            available = safe_width(y, h, RADIUS.get(radius_arg, 112))
            left, right = CENTRE - available // 2, CENTRE + available // 2
            if x < left or x + w > right:
                problems.append(
                    "pill %r spans x %d..%d at y=%d, but the glass allows %d..%d"
                    % (text, x, x + w, y, left, right)
                )
            continue

        if len(args) < 3:
            skipped += 1
            continue
        budget = fitted_budget(args[0])
        text = sample(args[0])
        if (text is None and budget is None) or not re.fullmatch(r"-?\d+", args[1]):
            skipped += 1
            continue
        y = int(args[1])

        if call == "centredEyebrow":
            font = ROLE_FONT["Text::Eyebrow"]
            # centredEyebrow trims itself against the row it draws on, so it
            # cannot overflow; only its callers passing literals are checked.
            if budget is not None:
                skipped += 1
                continue
            if text in (SAMPLES.get("connectivity_->dateText()"),):
                pass
            text = text.upper()
            radius_arg = args[3] if len(args) > 3 else "T_SAFE_R_PLAIN"
            width = advance_width(text, font) + 2 * max(0, len(text) - 1)
            _iw, height, _a = measure(text, font)
        else:
            role = args[2]
            if role not in ROLE_FONT:
                skipped += 1
                continue
            font = ROLE_FONT[role]
            radius_arg = args[4] if len(args) > 4 else "T_SAFE_R_PLAIN"
            if budget is not None:
                available = safe_width(y, 25, RADIUS.get(radius_arg, 112))
                checked += 1
                if budget > available:
                    problems.append(
                        "%s fitted budget %d px at y=%d exceeds the %d px visible"
                        % (call, budget, y, available)
                    )
                continue
            if role == "Text::Hero":
                width, height = advance_width(text, font), 34
            else:
                width, height, _a = measure(text, font)

        radius = RADIUS.get(radius_arg, 112)
        available = safe_width(y, height, radius)
        checked += 1
        if width > available:
            problems.append(
                "%s %r needs %d px at y=%d (h %d, r %d) but %d px is visible"
                % (call, text, width, y, height, radius, available)
            )

    # ------------------------------------------------------ life-support names
    # renderLifeSupport() draws its name from runtime values, so the loop above
    # skips it. It picks one of four layouts by measuring, and the glass once
    # read "Screen.." because no layout was tried before the cut. So each
    # built-in name is measured here against the rows and budgets in Theme.h,
    # and must land in one of the two TITLE layouts - never on body text and
    # never trimmed. The budgets themselves are re-derived from the rows, so a
    # row that moves without its budget is caught too.
    theme = open(SKETCH + "/Theme.h", encoding="utf-8").read()
    core = open(SKETCH + "/CoreLogic.h", encoding="utf-8").read()

    def theme_int(name):
        match = re.search(r"constexpr int16_t " + name + r" = (\d+);", theme)
        if not match:
            problems.append("Theme.h has no %s" % name)
            return 0
        return int(match.group(1))

    name_y, row1, row2, box = (theme_int(n) for n in (
        "LIFE_NAME_Y", "LIFE_ROW_1_Y", "LIFE_ROW_2_Y", "LIFE_TITLE_BOX"))
    one_row = safe_width(name_y, box, 112)
    two_row = safe_width(row2, box, 112)
    title = ROLE_FONT["Text::Title"]
    body = re.search(r"lifeSupportName\(LifeSupportKind kind\) \{(.*?)\n\}",
                     core, re.S)
    names = QUOTED.findall(body.group(1)) if body else []
    names = [n for n in names if n]
    if len(names) < 3:
        problems.append("could not read the built-in life-support names")
    for name in names:
        checked += 1
        if advance_width(name, title) <= one_row:
            continue
        words = name.split(" ")
        fits = any(
            advance_width(" ".join(words[:i]), title) <= two_row
            and advance_width(" ".join(words[i:]), title) <= two_row
            for i in range(1, len(words)))
        if not fits:
            problems.append(
                "life-support name %r fits neither one title row (%d px) nor "
                "two (%d px each)" % (name, one_row, two_row))

    # ------------------------------------------------- text sitting on a pill
    # The panel draws a row over a pill without complaint, so a hint whose
    # descenders reach a button's top edge looks merely crowded on the glass
    # and is never reported. The menu's hint did exactly that for as long as
    # it sat at 162 over the Close pill at 176. Within each render function,
    # every centred() row whose box can be measured is checked against every
    # drawPill() rectangle drawn by the same function.
    #
    # Only the functions named here. Most renderers draw a pill on one branch
    # and a row in the same place on another - the boot screen's Continue
    # against its retry line, the break selector's pills against its custom
    # figure - and a static pass cannot tell branches apart, so checked
    # everywhere this reports forty overlaps that never share a frame. A
    # function joins this list once every row and pill in it is drawn together.
    PILL_OVERLAP_CHECKED = {"renderMenu"}
    overlaps = 0
    for body in re.split(r"\n(?=[A-Za-z][^\n]*\bAppController::\w+\()", source):
        name = re.match(r"[^\n]*AppController::(\w+)\(", body)
        name = name.group(1) if name else "?"
        if name not in PILL_OVERLAP_CHECKED:
            continue
        body_flat = re.sub(r"\s+", " ", body)
        rows, pills = [], []
        for call, args_text in re.findall(r"\b(centred|drawPill)\(([^;]*?)\);", body_flat):
            args = split_args(args_text)
            if call == "drawPill":
                if len(args) >= 5 and all(re.fullmatch(r"-?\d+", a) for a in args[:4]):
                    x, y, w, h = (int(a) for a in args[:4])
                    pills.append((x, y, w, h, args[4]))
                continue
            if len(args) < 3 or not re.fullmatch(r"-?\d+", args[1]):
                continue
            if args[2] not in ROLE_FONT or args[2] == "Text::Hero":
                continue
            text = sample(args[0])
            if text is None:
                continue
            width, height, _a = measure(text, ROLE_FONT[args[2]])
            y = int(args[1])
            rows.append((CENTRE - width // 2, y, width, height, text))
        for rx, ry, rw, rh, text in rows:
            for px, py, pw, ph, label in pills:
                if ry < py + ph and py < ry + rh and rx < px + pw and px < rx + rw:
                    overlaps += 1
                    problems.append(
                        "%s: %r (rows %d..%d) overlaps pill %s at %d..%d"
                        % (name, text, ry, ry + rh - 1, label, py, py + ph - 1)
                    )
    print("checked %d drawn elements (%d dynamic calls skipped)" % (checked, skipped))
    for problem in problems:
        print("  FAIL:", problem)
    if problems:
        print("\n%d layout problem(s)" % len(problems))
        return 1
    print("all elements fit the visible circle")
    return 0


if __name__ == "__main__":
    sys.exit(main())
