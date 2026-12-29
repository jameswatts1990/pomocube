# CLAUDE.md

Working guide for the Pomocube firmware. `docs/PRODUCT_GUIDELINES.md`
is the authority on *what* the product does; this file records *how* work on it
is done, and `docs/DESIGN.md` records how it should look and read. Where they
disagree, `PRODUCT_GUIDELINES.md` wins on behaviour and `DESIGN.md` wins on
presentation. Wherever a code comment cites "DESIGN.md N", it means `docs/DESIGN.md`.

## What this is

An ESP32-S3 desk cube that tracks focus time. Resting a numbered face on the
desk selects an activity; the round 240x240 glass shows the timer; a local,
CDN-free web app on the device handles configuration, history, and the
dashboard. Hardware is the Waveshare ESP32-S3-Touch-LCD-1.28.

## Project shape

- `ESP32_S3_Pomodoro/` — the Arduino sketch. Conventional Arduino IDE layout,
  multiple `.ino`/`.h`/`.cpp` files in the one sketch folder.
  - `AppController` — state machine, screen drawing, touch dispatch
  - `BoardHardware` — display, touch, IMU, battery, brightness, sleep
  - `Connectivity` — Wi-Fi, NTP, HTTP server, the on-device site
  - `ConfigStore` — Preferences/NVS settings and schema migration
  - `HistoryStore` — LittleFS session records
  - `DiagnosticLog` — the serial log kept through crashes, the start history
    and the crash dump, for the Device page's diagnostic report; log through
    `Log`, never `Serial`
  - `CoreLogic.h` — hardware-independent logic, shared with the host tests
  - `Theme.h` — the palette and geometry, shared with the web surfaces
  - `FocusGuide.h` — the fixed guides and figures on `/focus`, streamed from flash
  - `SlideCanvas.h` — the back buffer, able to shift and clip a whole screen for the slide
  - `Font*.h` — generated GFXfont headers, never hand-edited
- `web/flash/` — the browser installer and the printable box card
- `web/focus-extension/` — the optional browser focus lock
- `docs/` — the product spec, design rules, user guide, developer guide,
  hardware notes and the bench test plan; `docs/images/` holds README screenshots
- `scripts/` — font generation and verification, layout, theme and web-shell
  checks, release build
- `tests/` — host C++ core-logic tests, release-metadata test

## Principles

**No PlatformIO.** The project stays a conventional Arduino IDE sketch so an
owner can open, edit, and flash it without a toolchain of their own.

**Verify hardware claims against Waveshare's documentation.** Pins, I²C
addresses, registers, wake capability, and the battery conversion formula are
looked up, not guessed. Never invent unsupported hardware behaviour; if
something cannot be done reliably, document the limitation and implement the
safest fallback (see the deep-sleep note in `docs/HARDWARE_NOTES.md`).

**Logic that can be tested off-hardware lives in `CoreLogic.h`.** Anything
pure — elapsed-time arithmetic, progress, rotation mapping, safe-area chords,
colour conversion — belongs there with a host test in `tests/core_logic_test.cpp`.
The rotation inverse bug is the standing example: it was invisible on two of
four sides and only a host test made it cheap to catch.

**Failures that are silent on hardware get a check in CI.** The panel drops
content outside the inscribed circle without complaint, and a mis-packed font
header renders as noise. A page the heap cannot allocate is not an error
either - Arduino's `String operator+` empties the whole temporary rather than
truncating it, so the owner is served a document with its body missing and the
serial log stays clean. Hence `scripts/check_layout.py`,
`scripts/verify_gfxfont.py` and `scripts/check_web_shell.py` run on every push.

**Explicit states, not scattered booleans.** The device state machine is the one
in `docs/PRODUCT_GUIDELINES.md`; new behaviour is a state or a transition, not
another flag consulted from three places.

**Never block the main loop.** No `delay()` in normal operation, no blocking
network calls on the render path. All time arithmetic is rollover-safe —
`elapsedMs(now, since, interval)` rather than comparisons of raw `millis()`.

**A page is streamed, never assembled.** Responses go out through
`Connectivity::sendPage()`, which writes the shell around the body in pieces;
nothing holds a finished document and a copy of its body at the same instant.
Build every fragment with `+=`, never with a chain of `String operator+` — a
failed reallocation inside `operator+` empties the whole accumulated temporary
rather than truncating it, which is how Settings and Help came to be served as
a bare footer timestamp with no error anywhere. Anything large and fixed —
the stylesheet above all — lives in flash and is served from its own versioned,
cached route rather than pasted into every response.

**Time that was not tracked is not counted.** Movement, pauses, and idle time
never accrue to an activity. Session wall time may include them; work and break
totals may not.

**Persisted data is defended.** Settings go through `ConfigStore` with a schema
version and a migration; history is appended, not rewritten each tick, and must
survive a reset or power loss mid-write. Validate every configuration value
before saving and provide sensible first-boot defaults.

**Treat owner input as hostile.** Escape activity names before rendering them in
HTML, bound their length, and range-check numeric settings on the device rather
than trusting the form.

**Comment the why, not the what.** The existing headers explain reasoning that
is not recoverable from the code — why the 24 pt face carries digits only, why
accents may not be text on paper, why the eyebrow tracking is per character.
Match that density; do not narrate the obvious.

**A gesture or a screen is not finished until the help page draws it.** The
running faces deliberately do not advertise the swipes - their rows carry the
timer, not a third instruction - so `/help` in the web app is the only place the
cube teaches itself. A gesture that exists in `AppController` and not in
`Connectivity::handleHelp` is one the owner has no way to discover. Its figures
are built from the firmware's own constants - `SWIPE_BAND_ROWS` for the bands,
the `FACE_*` geometry for the face, the pill rectangles and text rows the render
functions pass - rather than redrawn by eye, so a threshold that moves takes its
drawing with it. Adding a side, a reminder, a screen, or a menu entry means
adding it there too.

**Keep the three surfaces in step.** A change to the palette, a side colour, or
a piece of copy is made in `Theme.h` *and* both web surfaces, or it is a
regression. See `docs/DESIGN.md`.

**Stage work rather than replacing working code with placeholders.** If a change
is too large to validate in one pass, land a compile-ready milestone, say which
milestone is complete, and continue.

## Verification

Run before calling any change done:

```powershell
pwsh tests/run-tests.ps1              # host core-logic tests
python tests/release_metadata_test.py # version/manifest agreement
python scripts/check_layout.py        # every drawn string fits, in both text sizes
python tests/glass_render_test.py     # every screen drawn: nothing clipped, cut or touching
python scripts/check_theme.py         # light and dark are both complete
python scripts/check_web_shell.py     # pages stream, the sheet stays cached
python scripts/check_tokens.py        # spacing and type stay on the scale
python scripts/check_partitions.py    # app slots match the huge_app limit
python scripts/verify_gfxfont.py ESP32_S3_Pomodoro/FontNunitoBold24pt.h ""
```

`scripts/verify_all.ps1` (or `scripts/verify_all.sh`) runs all nine, checking
every generated font header as CI does, and prints one summary.

Then compile with Arduino CLI, ESP32 core 3.3.11, GFX Library for Arduino 1.6.7,
Adafruit GFX 1.12.6, FQBN and flags exactly as in `.github/workflows/verify.yml`.
If a compiler is unavailable, say so explicitly rather than implying the build
passed, and state that hardware upload and physical testing remain required.

Report hardware-dependent assumptions plainly. Anything that needs a physical
board — touch wake, battery readings, orientation stability — is flagged, not
claimed.

## Documentation

The README is for owners, not developers: keep it short and limited to what
the cube does, what it needs, getting it set up, and troubleshooting. Detail
goes in `docs/`.

- Behaviour change → `docs/PRODUCT_GUIDELINES.md`
- Look, copy, palette, type, geometry → `docs/DESIGN.md`
- Getting started, hardware needed, troubleshooting → `README.md`
- Everyday use in full - settings, gestures, reminders, history, exports →
  `docs/USER_GUIDE.md`
- Building from source, board settings, tests, releases, migrations →
  `docs/DEVELOPMENT.md`
- Power, battery, deep sleep and other board research → `docs/HARDWARE_NOTES.md`
- Anything still needing a physical board → `docs/HARDWARE_TEST_PLAN.md`
- Anything the owner has to learn to use the cube - a gesture, a screen, a side,
  a reminder → the `/help` page in `Connectivity.cpp`, as well as the file above

Prose is British English, sentence case, calm and specific — the same register
as the product copy.
