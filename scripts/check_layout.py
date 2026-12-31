#!/usr/bin/env python3
"""Check that every string the round display draws fits inside the glass.

Only the inscribed circle of the 240x240 panel is visible, and the panel simply
drops whatever falls outside it - no error, no warning, just a line that looks
mysteriously trimmed. That failure is invisible without hardware, so this reads
the layout back out of AppController.cpp, measures each string against the real
generated font metrics, and compares it with the chord available at that row.

Fitting is not enough on its own. A line that fits with a pixel to spare can
still sit hard against the ring or crowd the digits it describes, and on a
desk-distance glass that reads as cramped rather than as designed. So two
minimum gaps are measured as well: text to the progress ring, and any element
to the timer digits on the same screen (DESIGN.md 6).

Every screen is checked twice, once in each text size (DESIGN.md 8). Larger
text resolves the metadata role and pill labels to the 12 pt face; a layout
that cannot hold it passes its own geometry through sized(normal, larger), or
draws a row with centredSecondary(), which the larger pass leaves out because
the firmware does too.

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
    "Text::MetaStandard": "FontNunito9pt.h",  # the same face in both sizes
    "Text::Body": "FontNunitoBold12pt.h",
    "Text::Title": "FontNunitoBold18pt.h",
    "Text::Hero": "FontNunitoBold24pt.h",
}
PILL_FONT = "FontNunitoBold9pt.h"  # drawPill labels in the eyebrow face...
# ...unless larger text is on, when metadata and pill labels both take the
# 12 pt face. Eyebrows keep theirs: they trim themselves to the row, and a
# tracked capital at 12 pt would claim a row the circle does not have.
LARGER_ROLE_FONT = dict(ROLE_FONT, **{"Text::Meta": "FontNunitoBold12pt.h"})
LARGER_PILL_FONT = "FontNunitoBold12pt.h"
# The menu's ring leaves a much smaller circle than the glass: T_SAFE_R_MENU
# sits inside the hairline that closes the band's inner edge, and every row the
# menu draws is measured against it. An argument this map cannot resolve falls
# back to the LOOSEST radius below, so a menu row whose radius is not spelled
# out at the call site stops being checked rather than failing.
# A time of day drawn by centredClock(): the digits in the call's face and, on a
# 12-hour clock, "am" or "pm" in the 9 pt bold face after T_CLOCK_SUFFIX_GAP.
# Every digit advances alike in each face, so "12:59" is as wide as any
# five-character time and the two suffixes are the only other variable.
CLOCK_FORMS = [("00:00", ""), ("12:59", "am"), ("12:59", "pm")]
RADIUS = {"T_SAFE_R_PLAIN": 112, "T_SAFE_R_RING": 100, "T_SAFE_R_MENU": 92}
# The appearance marks from Theme.h. A mark is twice the height of the 9 pt face
# it sits beside and is centred on it, so a centredMarked() line is both wider
# and taller than its own text - which is the whole reason it needs measuring
# separately rather than being read as an ordinary centred() call.
MARK_RADIUS = 11
MARK_GAP = 6
# The two minimum gaps (A38), both T_SPACE_3. Text inside the progress ring
# keeps 12 px of clear glass between its farthest ink corner and T_RING_INNER -
# the 6 px T_SAFE_R_RING leaves is enough not to be clipped, and not enough not
# to look clipped. And nothing on a screen comes within 12 px, above or below,
# of the timer digits that screen draws.
RING_INNER = 106
RING_TEXT_GAP = 12
DIGITS_GAP = 12

# Stand-ins for text only known at runtime, chosen as the widest realistic case.
# A 24-character activity name is the configured maximum (ActivityConfig::name).
SAMPLES = {
    # Activity names are capped at 24 characters, but every screen that shows
    # one passes it through fitted() first, so the bound that matters is the
    # pixel budget given there - see FITTED below.
    # A list is every form the value can take, and each is measured: the
    # owner's clock format and date order (A39) choose between them at runtime.
    # Both date orders use the same characters, so they measure alike; both are
    # listed so that a change to either wording is checked rather than assumed.
    "connectivity_->dateText()": ["WED 30 SEP", "WED SEP 30"],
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
    # Larger text's shorter wording of the day's figure, at its widest.
    "standbyFocusShortText_": "24h 59m today",
    # The widest of the twelve labels (menuLabel() in CoreLogic.h). It was
    # "Wi-Fi password" at 171 px; the menu now writes WiFi without the hyphen
    # in its two network labels to buy back room on the name row, which inside
    # the ring's r=92 is the tightest row on the screen.
    "menuLabel(menuItem_)": "WiFi password",
    # The widest menu readout, and it moved when the battery row started
    # quoting time remaining instead of volts. At 207 px it beats both the
    # previous holder, "Sleep disabled in settings" (199), and the storage
    # line's longest form, "100% full, oldest deleted" (200).
    # This row wraps
    # rather than truncating, so it is the widest sample that bounds it - and
    # the wrap is exactly why the figure has to be right: a line that no longer
    # fits does not vanish, it silently takes a second row and pushes the rest
    # of the face down into the bezel. Since A50 the estimate leads, which
    # changes the order and not the width. The wrap itself is measured as a
    # budget per row - see centredWrapped in check().
    "detail": "About 89 minutes / 100%",
    # The appearance entry's own value, kept apart from "detail" above. That
    # stand-in is the widest line any of the twelve entries can show; the
    # marked row can only ever show one of these three words, so measuring it
    # against the other would fail a line that fits on a screen that never
    # draws it. "By time" (Follow the time, 1.9) is the widest of the three.
    "appearanceValue": "By time",
    # The away prompt (1.1.0), in each size: awayWindowShortText() gives
    # "N sec" from 30 to 59 and "N min" from 1 to 30. Every form is listed, so
    # the widest digits are measured whichever they are. These had no stand-in
    # before, and at 12 pt the old sentence ran off both sides of the glass.
    "awayLine": ["Away over %d sec" % n for n in range(30, 60)]
                + ["Away over %d min" % n for n in range(1, 31)],
    "awayLineShort": ["Away %d sec" % n for n in range(30, 60)]
                     + ["Away %d min" % n for n in range(1, 31)],
    # The calibration face's side, read from CoreLogic.h below so a reworded
    # side is measured as written - see core_strings().
    "sideText": [],
    "sideTextShort": [],
    # Setup's step face: the browser's step at its widest, and every name and
    # line the face can give it, read from CoreLayout.h below.
    "setupStepText": ["Signed in", "Step 5 of 5"],
    # Setup's practice: the running face's kind at its widest, and every
    # instruction the glass can give, standard and larger, from CoreTimer.h.
    "practiceKind": "Practice 5 of 5",
    "practiceCueText": [],
    "practiceCueShortText": [],
    "practiceClockCue": [],
    "practiceClockCueShort": [],
    "practiceWaitCue": [],
    "setupStepTitle(step)": [],
    "setupStepLine(step)": [],
    # The hold-to-sleep timer's figure: whole seconds left, 3 at most.
    "sleepHoldDigits": "3",
    # The menu's action hint, every wording: "Tap twice to sleep" was the
    # widest until Device PIN and Today took a press.
    "menuHint": ["Tap twice to end", "Tap again to end", "Tap twice to sleep",
                 "Tap again to sleep", "Tap to try now", "Tap for help code",
                 "Tap twice: offline", "Tap again: offline", "Tap to change",
                 "Tap for QR code", "Not on a network", "Tap for each side", "Tap for next side",
                 "Tap for the day"],
    # The Today entry's second line (todayMenuText() and todaySideText() in
    # CoreLogic.h), every wording it has; "Target not met yet" and "4 of 4
    # targets met" are the widest.
    "todayMet": ["Target met", "Target not met yet", "No daily targets",
                 "No daily target", "Rest day"]
                + ["%d of %d targets met" % (m, n) for n in range(2, 5)
                   for m in range(0, n + 1)],
    # The Storage entry's second line (storageMenuLines() in CoreLogic.h),
    # every wording: the space left at its widest in each unit, the three
    # states, the trimmed date at its widest, and the unreadable case.
    "storageLeft": ["1023 KB free", "888 KB free", "99.9 MB free",
                    "Not saving sessions", "Oldest deleted",
                    "Kept from 30 May", "Kept from May 30", "See Device page"],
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
    # A Marks view's name row: every mark's name, since the art chooses which.
    # "Cairn of seven" is the widest at 153 px in the body face.
    "markName": [
        "Halite", "Fluorite", "Galena", "Pyrite", "Spinel", "Garnet",
        "Diamond", "Gold", "Cairn of three", "Cairn of four", "Cairn of five",
        "Cairn of six", "Cairn of seven", "Cairn of eight", "Cairn of nine",
    ],
    # The line under it (markDistanceText() in CoreLogic.h, and the earned
    # date): the widest date in both orders, the undated wording, and the
    # longest distance each ladder can show - 1,500 hours or Pomodoros, from the
    # 1,000 mark to the 2,500.
    "markDetail": [
        "30 Sep 2026", "Sep 30, 2026", "Date unknown",
        "1500 hours to go", "59 minutes to go", "1500 to go",
    ],
    # The same line under larger text.
    "markDetailShort": [
        "30 Sep", "Sep 30", "Undated", "1500 h left", "59 min left",
        "1500 to go",
    ],
    # The completion screens' earned-mark line: one mark or several crossed by
    # the record just written, and the singular alone under larger text.
    "markLine": ["New mark", "New marks"],
    "markLineShort": ["New mark"],
    # The end-session confirmation's consequence line, which quotes the tracked
    # time the same way and so gains its third pair at the same point.
    "endConfirmDigits": "00:00:00",
    # The session summary's figure and the wall-time line under it, from
    # spanText() and sessionSpanText(): "99h 59m" is wider than any day a
    # session can stand open under the 24-hour inactivity ceiling.
    "summaryWork": "99h 59m",
    "summarySpan": "in a 99h 59m session",
    "summarySpanShort": "in 99h 59m",
    # The completion face's Keep pill, from overtimeKeepText(): whole minutes
    # up to the 99-minute overtime cap. Without this entry the name fell back
    # to the six-digit stand-in and under-measured the real label.
    "keep": "Keep +99m",
    # "Still on?"'s line: "Last seen" and the clock in either format, or
    # "End keeps" and the kept figure when there is no clock.
    "idleGuardSeenText": ["Last seen 00:00", "Last seen 12:59 pm",
                          "Last seen 12:59 am", "End keeps 00:00:00"],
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


def core_source():
    """CoreLogic.h as the compiler sees it: it is split across the Core*.h topic
    headers it includes, so a constant is found whichever one holds it."""
    return "".join(open(path, encoding="utf-8").read()
                   for path in sorted(glob.glob(SKETCH + "/Core*.h")))


def core_strings(function):
    """Every string literal returned by a constexpr helper in CoreLogic.h."""
    core = core_source()
    body = re.search(r"constexpr const char\* " + function + r"\(.*?\n\}",
                     core, re.S)
    if not body:
        raise SystemExit("CoreLogic.h has no " + function)
    return [t for t in QUOTED.findall(body.group(0)) if t]


SAMPLES["sideText"] = core_strings("sideDescription")
SAMPLES["sideTextShort"] = core_strings("sideDescriptionShort")
SAMPLES["setupStepTitle(step)"] = core_strings("setupStepTitle")
SAMPLES["setupStepLine(step)"] = core_strings("setupStepLine")
for _name in ("practiceCueText", "practiceClockCue", "practiceWaitCue"):
    SAMPLES[_name] = core_strings("practiceCue")
for _name in ("practiceCueShortText", "practiceClockCueShort"):
    SAMPLES[_name] = core_strings("practiceCueShort")


def wraps_whole(text, font_file, budget):
    """Mirror of AppController::wrapsWhole(): one row, or two broken at the last
    space whose head fits, with the tail fitting too. Anything else is what
    fitted() trims, and a trimmed address cannot be typed into a browser."""
    if advance_width(text, font_file) <= budget:
        return True
    split = -1
    for i, ch in enumerate(text):
        if ch == " " and advance_width(text[:i], font_file) <= budget:
            split = i
    return split >= 0 and advance_width(text[split + 1:], font_file) <= budget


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
    """Resolve a C++ argument to every widest realistic string it can hold.

    Returns a list of candidates - one unless a SAMPLES entry lists the forms a
    runtime setting chooses between - or None when the argument is unknown.
    """
    expr = expr.strip()
    if fitted_budget(expr) is not None:
        return None  # Handled by the caller as a pixel budget.
    literal = re.fullmatch(QUOTED, expr)
    if literal:
        return [literal.group(1)]
    candidates = [""]
    for part in expr.split("+"):
        part = part.strip()
        lit = re.fullmatch(QUOTED, part)
        if lit:
            options = [lit.group(1)]
        else:
            inner = part
            while inner.startswith("String(") and inner.endswith(")"):
                inner = inner[7:-1].strip()
            if inner in SAMPLES:
                value = SAMPLES[inner]
                options = value if isinstance(value, list) else [value]
            elif re.fullmatch(r"[\w:>\-\.\[\]()]+", inner):
                options = ["8" * 6]  # Short numeric stand-in.
            else:
                return None
        candidates = [c + o for c in candidates for o in options]
    return candidates if expr else None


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


THEME_SOURCE = open(SKETCH + "/Theme.h", encoding="utf-8").read()


def theme_value(name):
    match = re.search(r"constexpr int16_t " + name + r" = (-?\d+);", THEME_SOURCE)
    if not match:
        raise SystemExit("Theme.h has no %s" % name)
    return int(match.group(1))


FUNCTION = re.compile(r"\b\w[\w:<>\*& ]*?AppController::(\w+)\([^;{]*?\)\s*(?:const\s*)?\{")
# Split on the spaced colon: "Text::Title" carries two of its own.
TERNARY = re.compile(r"(.+?)\?(.+?) : (.+)")


def split_functions(flat):
    """(name, body) for each AppController member in the flattened source."""
    marks = [(m.start(), m.group(1)) for m in FUNCTION.finditer(flat)]
    out = []
    for i, (pos, name) in enumerate(marks):
        end = marks[i + 1][0] if i + 1 < len(marks) else len(flat)
        out.append((name, flat[pos:end]))
    return out


def resolve_sized(text, larger):
    """sized(normal, larger) is how a layout says it differs between sizes."""
    pick = 2 if larger else 1
    text = re.sub(r"\bsized\( *(-?\d+) *, *(-?\d+) *\)",
                  lambda m: m.group(pick), text)
    # The string form, for a wording that only the larger face shortens.
    lit = QUOTE + "[^" + QUOTE + "]*" + QUOTE
    text = re.sub(r"\bsized\( *(" + lit + r") *, *(" + lit + r") *\)",
                  lambda m: m.group(pick), text)
    # And two named locals, each resolved through SAMPLES - a runtime line
    # whose larger form is a different wording, such as a Marks view's.
    return re.sub(r"\bsized\( *([A-Za-z_]\w*) *, *([A-Za-z_]\w*) *\)",
                  lambda m: m.group(pick), text)


def variants(y_arg, role_arg):
    """A row and role, or the two of a ternary pair such as the countdown's."""
    y_t, r_t = TERNARY.fullmatch(y_arg), TERNARY.fullmatch(role_arg)
    if y_t and r_t:
        return [(y_t.group(2).strip(), r_t.group(2).strip()),
                (y_t.group(3).strip(), r_t.group(3).strip())]
    if y_t:
        return [(y_t.group(2).strip(), role_arg), (y_t.group(3).strip(), role_arg)]
    return [(y_arg, role_arg)]


def ring_gap(top, height, width):
    """Clear glass between a centred box's farthest ink corner and the ring."""
    dy = max(abs(top - CENTRE), abs(top + height - 1 - CENTRE))
    return RING_INNER - (dy * dy + (width / 2.0) ** 2) ** 0.5


def check(flat, larger):
    role_font = LARGER_ROLE_FONT if larger else ROLE_FONT
    pill_font = LARGER_PILL_FONT if larger else PILL_FONT
    size = "larger text" if larger else "standard text"
    problems, checked, skipped, kept = [], 0, 0, []
    flat = resolve_sized(flat, larger)

    for function, body in split_functions(flat):
        # Each element as (top, height, label); digits kept apart so the gap
        # rule can compare every other element on the same screen with them.
        boxes, digits = [], []

        def fail(message):
            problems.append("%s, %s: %s" % (function, size, message))

        for call, args_text in re.findall(
            r"\b(centredMarked|centredClock|centredEyebrow|centredSecondary|"
            r"centredLarger|centredWrapped|centred|drawPill)"
            r"\(([^;]*?)\);", body
        ):
            args = split_args(args_text)
            if call in ("centredSecondary", "centredLarger"):
                # centredSecondary is the row a layout gives up to hold larger
                # text, and centredLarger the row drawn only under it. Each
                # pass sees exactly the rows the firmware draws in that size.
                if larger != (call == "centredLarger"):
                    continue
                call = "centred"
                if len(args) > 2 and args[2] == "Text::Eyebrow":
                    call = "centredEyebrow"
                    args = args[:2] + args[3:]

            # centredClock(clock, y, role, colour[, safeRadius]) draws whichever
            # CLOCK_FORMS the owner's setting gives, as one centred group. The
            # suffix is in the eyebrow face, which larger text leaves alone.
            if call == "centredClock":
                if len(args) < 4 or not re.fullmatch(r"-?\d+", args[1]) \
                        or args[2] not in role_font:
                    skipped += 1
                    continue
                y, font = int(args[1]), role_font[args[2]]
                radius_arg = args[4] if len(args) > 4 else "T_SAFE_R_PLAIN"
                radius = RADIUS.get(radius_arg, 112)
                gap = theme_value("T_CLOCK_SUFFIX_GAP")
                # The hero face's line is 34 rows tall, as heroDigits() reports it.
                height = 34 if args[2] == "Text::Hero" else measure("0", font)[1]
                for digits_text, suffix in CLOCK_FORMS:
                    width = advance_width(digits_text, font)
                    if suffix:
                        width += gap + advance_width(suffix, role_font["Text::Eyebrow"])
                    label = (digits_text + " " + suffix).strip()
                    available = safe_width(y, height, radius)
                    checked += 1
                    if width > available:
                        fail("centredClock %r needs %d px at y=%d (h %d, r %d) but "
                             "%d px is visible"
                             % (label, width, y, height, radius, available))
                    if radius_arg == "T_SAFE_R_RING" and args[2] != "Text::Hero":
                        gap_px = ring_gap(y, height, width)
                        if gap_px < RING_TEXT_GAP:
                            fail("%r at y=%d is %.1f px from the ring; the minimum "
                                 "is %d" % (label, y, gap_px, RING_TEXT_GAP))
                (digits if args[2] == "Text::Hero" else boxes).append(
                    (y, height, "clock"))
                continue

            if call == "centredWrapped":
                # centredWrapped(text, y, role, colour, budget, lineHeight[, r])
                # breaks a line across two rows of at most budget px. Both rows
                # must be that wide where they land, and the second must start
                # below the first one's ink.
                if len(args) < 6 or not all(
                        re.fullmatch(r"-?\d+", a) for a in (args[1], args[4], args[5])):
                    skipped += 1
                    continue
                role = args[2]
                if role not in role_font:
                    skipped += 1
                    continue
                y, budget, line = int(args[1]), int(args[4]), int(args[5])
                radius_arg = args[6] if len(args) > 6 else "T_SAFE_R_PLAIN"
                _w, height, _a = measure("Agy", role_font[role])
                for row in (y, y + line):
                    available = safe_width(row, height, RADIUS.get(radius_arg, 112))
                    checked += 1
                    if budget > available:
                        fail("centredWrapped budget %d px at y=%d exceeds the %d px "
                             "visible" % (budget, row, available))
                if line < height:
                    fail("centredWrapped rows %d px apart overlap %d px of text"
                         % (line, height))
                # Measuring the budget says nothing about the words in it: a
                # value with no space to break at is cut short by fitted(), and
                # the glass reads "192.168.10.1.." with nothing in the log.
                for text in sample(args[0]) or []:
                    if not wraps_whole(text, role_font[role], budget):
                        fail("centredWrapped would cut %r: it does not go whole "
                             "into two rows of %d px" % (text, budget))
                boxes.append((y, line + height, "wrapped"))
                continue

            if call == "centredMarked":
                if len(args) < 5 or not re.fullmatch(r"-?\d+", args[1]):
                    skipped += 1
                    continue
                role = args[2]
                texts = sample(args[0])
                if texts is None or role not in role_font:
                    skipped += 1
                    continue
                y = int(args[1])
                for text in texts:
                    width, height, _adv = measure(text, role_font[role])
                    span = width + 2 * MARK_RADIUS + MARK_GAP
                    centre_y = y + height // 2
                    top = min(y, centre_y - MARK_RADIUS)
                    bottom = max(y + height - 1, centre_y + MARK_RADIUS)
                    radius_arg = args[5] if len(args) > 5 else "T_SAFE_R_PLAIN"
                    available = safe_width(top, bottom - top + 1,
                                           RADIUS.get(radius_arg, 112))
                    checked += 1
                    boxes.append((top, bottom - top + 1, text))
                    if span > available:
                        fail("centredMarked %r plus its mark needs %d px at y=%d "
                             "(rows %d..%d) but %d px is visible"
                             % (text, span, y, top, bottom, available))
                continue

            if call == "drawPill":
                if len(args) < 6 or not all(re.fullmatch(r"-?\d+", a) for a in args[:4]):
                    skipped += 1
                    continue
                x, y, w, h = (int(a) for a in args[:4])
                boxes.append((y, h, "pill"))
                texts = sample(args[4])
                if texts is None:
                    skipped += 1
                    continue
                checked += 1
                # Every form is checked against the pill; the widest stands for
                # the label in the messages below.
                text = max(texts, key=lambda t: measure(t, pill_font)[0])
                width, _height, _adv = measure(text, pill_font)
                # A third of the pill's height clear on each side of the label. A
                # fully rounded pill's end caps curve in from there, so a label held
                # only 4 px from the ends - the old rule - sat on the curve and read
                # as overflowing even though every pixel of it was inside.
                clearance = 2 * (h // 3)
                if larger and width > w - clearance:
                    # AppController::pillFont() keeps the 9 pt face for a label
                    # its pill cannot hold at 12 pt, by this same rule. Listed,
                    # so a pill that stops growing is a visible decision.
                    text = max(texts, key=lambda t: measure(t, PILL_FONT)[0])
                    width, _height, _adv = measure(text, PILL_FONT)
                    kept.append("%s: %r in a %d px pill" % (function, text, w))
                if width > w - clearance:
                    fail("pill %r needs %d px of label plus %d px of clearance "
                         "inside a %d px pill" % (text, width, clearance, w))
                # drawPill's optional 9th argument is the radius it must stay
                # inside. A screen that fills the progress ring passes the ring's
                # inner bound, because a pill drawn over a filled ring is not
                # clipped by the panel and so fails silently on hardware.
                radius_arg = args[8] if len(args) > 8 else "T_SAFE_R_PLAIN"
                available = safe_width(y, h, RADIUS.get(radius_arg, 112))
                left, right = CENTRE - available // 2, CENTRE + available // 2
                if x < left or x + w > right:
                    fail("pill %r spans x %d..%d at y=%d, but the glass allows %d..%d"
                         % (text, x, x + w, y, left, right))
                continue

            if len(args) < 3:
                skipped += 1
                continue
            role_arg = args[2] if call != "centredEyebrow" else "Text::Eyebrow"
            for y_arg, role in variants(args[1], role_arg):
                if not re.fullmatch(r"-?\d+", y_arg):
                    skipped += 1
                    continue
                y = int(y_arg)
                budget = fitted_budget(args[0])
                texts = sample(args[0])
                if call == "centredEyebrow":
                    font = role_font["Text::Eyebrow"]
                    radius_arg = args[3] if len(args) > 3 else "T_SAFE_R_PLAIN"
                    if texts is None or budget is not None:
                        # centredEyebrow trims itself against the row it draws on,
                        # so it cannot overflow; it still occupies its row.
                        _w, height, _a = measure("AG", font)
                        boxes.append((y, height, "eyebrow"))
                        skipped += 1
                        continue
                else:
                    if role not in role_font:
                        skipped += 1
                        continue
                    font = role_font[role]
                    radius_arg = args[4] if len(args) > 4 else "T_SAFE_R_PLAIN"
                    if texts is None and budget is None:
                        skipped += 1
                        continue
                    if budget is not None:
                        _w, height, _a = measure("Ag", font)
                        available = safe_width(y, 25, RADIUS.get(radius_arg, 112))
                        checked += 1
                        boxes.append((y, height, args[0]))
                        if budget > available:
                            fail("%s fitted budget %d px at y=%d exceeds the %d px visible"
                                 % (call, budget, y, available))
                        if radius_arg == "T_SAFE_R_RING":
                            gap = ring_gap(y, height, budget)
                            if gap < RING_TEXT_GAP:
                                fail("%s fitted to %d px at y=%d is %.1f px from the "
                                     "ring; the minimum is %d"
                                     % (call, budget, y, gap, RING_TEXT_GAP))
                        continue
                is_digits = call != "centredEyebrow" and (
                    role == "Text::Hero" or (TERNARY.fullmatch(args[2]) is not None
                                             and "Text::Hero" in args[2]))

                for text in texts:
                    if call == "centredEyebrow":
                        text = text.upper()
                        width = advance_width(text, font) + 2 * max(0, len(text) - 1)
                        _iw, height, _a = measure(text, font)
                    elif role == "Text::Hero":
                        width, height = advance_width(text, font), 34
                    else:
                        width, height, _a = measure(text, font)
                    (digits if is_digits else boxes).append((y, height, text))

                    radius = RADIUS.get(radius_arg, 112)
                    available = safe_width(y, height, radius)
                    checked += 1
                    if width > available:
                        fail("%s %r needs %d px at y=%d (h %d, r %d) but %d px is visible"
                             % (call, text, width, y, height, radius, available))
                    if radius_arg == "T_SAFE_R_RING" and role != "Text::Hero":
                        gap = ring_gap(y, height, width)
                        if gap < RING_TEXT_GAP:
                            fail("%r at y=%d is %.1f px from the ring; the minimum is %d"
                                 % (text, y, gap, RING_TEXT_GAP))

        for d_top, d_height, d_text in digits:
            for top, height, label in boxes:
                if top >= d_top:
                    gap = top - (d_top + d_height)
                else:
                    gap = d_top - (top + height)
                if gap < DIGITS_GAP:
                    fail("%r at y=%d is %d px from the digits %r at y=%d; the "
                         "minimum is %d" % (label, top, gap, d_text, d_top, DIGITS_GAP))

    return problems, checked, skipped, kept


# The functions whose rows and pills are all drawn together. Most renderers draw
# a pill on one branch and a row in the same place on another - the boot
# screen's Continue against its retry line, the break selector's pills against
# its custom figure - and a static pass cannot tell branches apart, so checked
# everywhere this reports forty overlaps that never share a frame. A function
# joins this set once every row and pill in it is drawn together.
PILL_OVERLAP_CHECKED = {"renderMenu"}


def pill_overlaps(flat, larger):
    """Rows whose ink box runs into a pill drawn by the same function.

    The panel draws a row over a pill without complaint, so a hint whose
    descenders reach a button's top edge looks merely crowded on the glass and
    is never reported. The menu's hint did exactly that for as long as it sat
    at 162 over the Close pill at 176 (Close has since moved above the name).
    """
    role_font = LARGER_ROLE_FONT if larger else ROLE_FONT
    size = "larger text" if larger else "standard text"
    problems = []
    for function, body in split_functions(resolve_sized(flat, larger)):
        if function not in PILL_OVERLAP_CHECKED:
            continue
        rows, pills = [], []
        for call, args_text in re.findall(
            r"\b(centredSecondary|centredLarger|centredWrapped|centredMarked|"
            r"centred|drawPill)\(([^;]*?)\);", body
        ):
            args = split_args(args_text)
            if call == "drawPill":
                if len(args) >= 5 and all(re.fullmatch(r"-?\d+", a) for a in args[:4]):
                    pills.append(tuple(int(a) for a in args[:4]) + (args[4],))
                continue
            if call in ("centredSecondary", "centredLarger") and \
                    larger != (call == "centredLarger"):
                continue
            if len(args) < 3 or not re.fullmatch(r"-?\d+", args[1]) \
                    or args[2] not in role_font:
                continue
            y, font = int(args[1]), role_font[args[2]]
            if call == "centredWrapped":
                # Both rows, at the full budget: the wrap can fill either.
                if len(args) < 6 or not all(
                        re.fullmatch(r"-?\d+", a) for a in (args[4], args[5])):
                    continue
                height = measure("Agy", font)[1]
                rows.append((CENTRE - int(args[4]) // 2, y,
                             int(args[4]), int(args[5]) + height, "wrapped value"))
                continue
            texts = sample(args[0])
            if not texts:
                continue
            text = max(texts, key=lambda t: measure(t, font)[0])
            width, height, _a = measure(text, font)
            rows.append((CENTRE - width // 2, y, width, height, text))
        for rx, ry, rw, rh, text in rows:
            for px, py, pw, ph, label in pills:
                if ry < py + ph and py < ry + rh and rx < px + pw and px < rx + rw:
                    problems.append(
                        "%s, %s: %r (rows %d..%d) overlaps pill %s at %d..%d"
                        % (function, size, text, ry, ry + rh - 1, label, py,
                           py + ph - 1))
    return problems


def main():
    source = open(SKETCH + "/AppController.cpp", encoding="utf-8").read()
    source = re.sub(r"\n\s*//[^\n]*", "", source)  # Drop comment lines.
    flat = re.sub(r"\s+", " ", source)
    # The menu's rows and its value row's geometry are named in Theme.h, for
    # the help page and the rule below; the loop above needs the numbers.
    for name in ("T_MENU_VALUE_BUDGET_LARGER", "T_MENU_VALUE_LINE_LARGER",
                 "T_MENU_VALUE_BUDGET", "T_MENU_VALUE_LINE", "T_MENU_NAME_Y",
                 "T_MENU_VALUE_Y", "T_MENU_SECOND_Y", "T_MENU_HINT_Y",
                 "T_MENU_CLOSE_Y"):
        flat = re.sub(r"\b" + name + r"\b", str(theme_value(name)), flat)

    problems, checked, skipped, kept = [], 0, 0, []
    for larger in (False, True):
        p, c, k, f = check(flat, larger)
        problems += p
        checked += c
        skipped += k
        kept += f

    # ------------------------------------------------------ life-support names
    # renderLifeSupport() draws its name from runtime values, so the loop above
    # skips it. It picks one of four layouts by measuring, and the glass once
    # read "Screen.." because no layout was tried before the cut. So each
    # built-in name is measured here against the rows and budgets in Theme.h,
    # and must land in one of the two TITLE layouts - never on body text and
    # never trimmed. The budgets themselves are re-derived from the rows, so a
    # row that moves without its budget is caught too.
    theme = open(SKETCH + "/Theme.h", encoding="utf-8").read()
    core = core_source()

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

    # ---------------------------------------------------------- menu value row
    # The menu's value row holds whatever an entry reports, so its worst cases
    # are runtime values the call cannot name: the station address, and offline
    # the reason with the MAC. Neither has a space to break at. Under larger
    # text renderMenu() draws a value the 12 pt pair cannot hold whole in the
    # 9 pt face and the standard pair instead; this applies the same rule to
    # every realistic value, and fails if the firmware stops applying it.
    render_menu = dict(split_functions(flat)).get("renderMenu", "")
    if "wrapsWhole(shown, Text::Meta, %d)" % theme_value(
            "T_MENU_VALUE_BUDGET_LARGER") not in render_menu \
            or "centredWrapped(shown, %d, Text::MetaStandard" % theme_value(
                "T_MENU_VALUE_Y") not in render_menu:
        problems.append("renderMenu no longer keeps the 9 pt face for a value "
                        "the 12 pt one would cut")
    widest_hex = max("0123456789ABCDEF",
                     key=lambda c: advance_width(c, ROLE_FONT["Text::Meta"]))
    mac = widest_hex * 12
    # Today's value at its widest (tests/core_logic/history_test.cpp asserts the wording):
    # almost a day of work against four sides of a day's target each.
    menu_values = (["192.168.100.200", "255.255.255.255", SAMPLES["detail"],
                    "100% full, oldest deleted", "100% full, from 30 May",
                    "23h 59m of 95h 56m", "23h 59m today"]
                   + [cause + " " + mac
                      for cause in core_strings("disconnectCauseShort")]
                   + ["Retrying every 15m " + mac])
    standard = (ROLE_FONT["Text::Meta"], theme_value("T_MENU_VALUE_BUDGET"))
    larger_pair = (LARGER_ROLE_FONT["Text::Meta"],
                   theme_value("T_MENU_VALUE_BUDGET_LARGER"))
    for value in menu_values:
        checked += 2
        if not wraps_whole(value, *standard):
            problems.append("menu value %r is cut at 9 pt in %d px" %
                            ((value,) + standard[1:]))
        elif not wraps_whole(value, *larger_pair):
            kept.append("renderMenu: %r in the 9 pt face" % value)

    for larger in (False, True):
        problems += pill_overlaps(flat, larger)
    print("checked %d drawn elements in both text sizes (%d dynamic calls skipped)"
          % (checked, skipped))
    for note in kept:
        print("  larger text keeps the 9 pt face:", note)
    for problem in problems:
        print("  FAIL:", problem)
    if problems:
        print("\n%d layout problem(s)" % len(problems))
        return 1
    print("all elements fit the visible circle")
    return 0


if __name__ == "__main__":
    sys.exit(main())
