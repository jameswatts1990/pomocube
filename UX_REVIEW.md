# Pomo Cube on-device UX review (firmware 0.8.0)

## Status in firmware 0.9.0

| # | Finding | Status |
| --- | --- | --- |
| 1 | Hold to exit pressed the menu entry | **Fixed.** Every tap now fires on lift; a hold never taps |
| 2 | Swipes lost and turned into taps | **Fixed.** Swipes are classified from the last point at lift, the window runs from first movement, and touch is sampled around the web server |
| 3 | Gestures mean different things per screen | **Fixed.** Rim swipes work on paused timers too, and any unarmed drag does nothing |
| 4 | No press feedback, dropped taps | **Fixed.** Pressed pill look, 250 ms settle guard, 60 ms chatter filter in place of the 220 ms debounce |
| 5 | Cramped pill labels | **Fixed.** `check_layout.py` now requires height/3 clearance; every pill resized or relabelled |
| 6 | Small touch targets | **Fixed.** 12 px hit slop, nearest pill wins |
| 7 | Inconsistent turning | **Fixed.** Break over starts on turn; a movement-paused timer switches after the settle countdown unless Keep is pressed; a tap-paused one still asks |
| 8 | Custom break | **Fixed.** Hold to repeat (5, then 15), Back, 1–240 range |
| 9 | Jargon copy | **Fixed** (Starting, Keep, New timer, Detecting side, Cancel, matched finished-screen copy) |
| 10 | Invisible 10 s rule | **Fixed.** The eyebrow reads *Starting* until the timer is established |
| 11 | Double tap | **Added** for the face view. No triple tap, as recommended. Two-finger tap not added |
| 12 | Gestures not taught | **Fixed.** The running face rotates *Pull down for clock* / *Push up to end* until each has been used once per boot |
| 13 | Long-press length | **Fixed.** 700 ms measured in firmware; the controller's own long press is a fallback |
| 14 | Smaller items | Menu entries now say what the middle does; comments corrected. The break picker still has no Cancel (turning away is the exit) |

Everything touch-related still needs confirming on a board with the test
script at the end. The original review follows.

---

Scope: the round 240×240 glass and its touch handling only. The web app and
installer are out of scope. Reviewed from the source at `74bd31c`, the product
and design docs, and the layout tooling; no physical board was used, so every
finding about feel (timing, reliability) is a code-derived prediction that needs
confirming on hardware with the test script at the end.

Severity: **P0** would generate returns or support tickets, so fix before ship.
**P1** is visible polish a reviewer would call out. **P2** is worth doing.

---

## P0: fix before shipping

### 1. "Hold to exit" in the menu fires the selected entry first

The menu prints *Hold to exit* at y=180, which is 60 px from the centre. The
menu's press zone runs out to `T_MENU_TOUCH_INNER` = 72 px, so that text sits
inside the button that acts on the selection. The controller reports the tap on
first contact and the long press later in the same contact. On the menu, the tap
is dispatched straight to `activateMenuItem()`, and the long-press branch for
`DeviceMenu` simply closes the menu without undoing anything
(`AppController.cpp:1341`).

What an owner experiences when they hold the words the screen tells them to hold:

| Selected entry | What happens before the menu closes |
| --- | --- |
| Screen (the default whenever a session is running) | The brightness preset steps and is saved to flash |
| Appearance | Light and dark swap |
| Life support | Reminders switch on or off |
| Sleep now (no session) | The cube goes into deep sleep |
| End session, already armed by one press | **The session ends and is written to history** |
| Restart, already armed | The cube restarts |

The pre-tap undo that protects every other screen (`preTapState_`) does not
apply here. This is the most serious defect in the review because it is
reached by following the on-screen instruction.

**Fix:** treat a press in the menu's centre the way a press in an armed swipe
band is already treated: withhold its tap until the finger lifts (or
`SWIPE_MAX_MS` passes without a long press). A hold then produces only the long
press. The same deferral would also remove the brief tap-then-undo that the
pre-tap pairing exists to paper over on other screens.

### 2. Swipes are sampled too coarsely, and a lost swipe becomes a tap

This is the main cause of "swiping seems inconsistent".

- The touch interrupt only sets a flag. `pollTouch()` reads one coordinate per
  pass of `loop()`, and that pass also renders frames and serves the web app
  (`connectivity.loop()` runs on the same thread). A brisk flick can start and
  finish between two reads.
- When the lift arrives while a swipe is still "Watching", the lift report
  carries no usable coordinate, so the driver gives up and **releases the
  withheld tap** (`BoardHardware.cpp:363`). On a running timer that tap means
  pause. So a quick swipe down for the clock pauses the timer instead. The
  faster and more confident the swipe, the more likely this is.
- The 400 ms ceiling (`SWIPE_MAX_MS`) is measured from first contact, so a
  natural "press, then pull" swipe can expire and also become a pause.
- The controller already recognises swipes in hardware (gesture byte 0x01 to
  0x04 in register 0x01). The driver reads that byte and ignores everything but
  long press.

**Fix, in order of value:**
1. On a lift during `Deferred`, classify using the **last point seen** rather
   than abandoning. Anything that has covered at least half of
   `SWIPE_MIN_TRAVEL_PX` in the right direction is a swipe, never a tap.
2. Use the CST816S gesture byte as a second opinion, mapped through the panel
   rotation (put the mapping in `CoreLogic.h` with a host test, like the touch
   inverse).
3. Drain the controller on every interrupt rather than once per pass, or poll
   touch again between render and network work.
4. Measure the swipe window from the first point that moved, not from contact.

### 3. Gestures mean different things on different screens, and a miss acts

The rim and sideways swipes are armed on only some screens. On every other
screen the same finger movement becomes a tap on contact, and the result depends
on where the finger landed:

| Screen | Swipe down | Swipe up | Swipe sideways |
| --- | --- | --- | --- |
| Running timer or break | Clock glance | End session? | Face view |
| Standby | **tap** (nothing) | **tap** (nothing) | Face view |
| Manually paused | **tap = resume** | **tap = resume** | **tap = resume** |
| Moving-paused | tap (nothing, or a pill if it lands on one) | same | same |
| Pomodoro complete | tap (may hit *Start break*) | same | same |
| Menu | **tap = may select or act** | same | same |

The paused screen is the worst case. Someone who has learned "swipe up to end"
tries it on a paused timer, and it resumes instead, because a tap on empty space
there means resume.

**Fix:** pick one gesture model and arm it everywhere a session is live:

- **Swipe down** (clock glance) and **swipe up** (end session?) on every
  session screen, paused ones included. Neither does anything destructive, and
  end session already asks first.
- Where a gesture is not offered, still recognise the swipe and **do nothing**,
  rather than letting it decay into a tap. The rule becomes "a swipe is never a
  tap", which is what users already assume.

### 4. No visual acknowledgement of a press, and taps are silently dropped

The cube has no sound or vibration by design, so the glass is the only feedback.
Yet:

- Pills have no pressed state. Nothing changes until the next screen draws.
- A tap is **discarded** while a repaint is pending (`if (redraw_) return;`,
  `AppController.cpp:1453`). That is the right safety call, but it is invisible.
- A second tap within 220 ms is dropped (`TOUCH_EVENT_DEBOUNCE_MS`).
- Taps on running timers fire on lift (up to 400 ms later), but on every other
  screen they fire on contact. The same action feels instant on one screen and
  laggy on the next.

Together these teach people to tap twice. The second tap then lands on the
*next* screen. For example, *Start* is tapped twice, and the second tap pauses
the timer that has just started.

**Fix:** draw the pressed pill in its inverted fill for one frame on contact
(the hit rectangle is already known). Swallow taps for ~250 ms after any state
change rather than relying on the redraw flag alone. Once finding 1's deferral
exists, make tap timing consistent: on lift everywhere that offers a gesture,
on contact everywhere else, and document that.

---

## P1: polish a reviewer would call out

### 5. Button labels touch the ends of their pills

`check_layout.py` passes a label if it has 4 px each side. On a fully rounded
pill, 4 px puts the first and last letters on the curve of the end cap, which
reads as overflowing. The check passes but the buttons look cramped. Measured
against the real font metrics:

| Label | Pill width | Label width | Clearance each side |
| --- | --- | --- | --- |
| End timer (×3 screens) | 88 | 80 | **4 px** |
| Close and start | 136 | 127 | **4 px** |
| Resume | 72 | 64 | **4 px** |
| Not now (start and end confirmations) | 80 | 69 | **5 px** |
| Start session | 120 | 107 | 6 px |
| 240 min (break presets at maximum) | 78 | 66 | 6 px |
| Hold | 52 | 38 | 7 px |
| End session | 112 | 97 | 7 px |
| Start (paused offer) | 60 | 41 | 9 px |

**Fix:** raise the rule in `check_layout.py` to clearance ≥ `height / 3` (about
12 px for a 36 px pill), and let it fail CI. Then resize: *End timer* to 104,
*Resume* to 88, *Not now* to 92, and *Close and start* to *New timer* (or widen
it to 152, which the row allows). For break presets, drop " min" and put a
single "minutes" eyebrow above the grid.

### 6. Touch targets are less than half a fingertip

The firmware's own constant says a fingertip is 60 px (`FINGERTIP_PX`). Drawn
pills are 28 to 44 px tall, and the hit rectangle is exactly the drawn
rectangle. *Start session* and onboarding *Back* and *Next* are 28 px, which is
3.7 mm. On a 32 mm glass that is the most-pressed control on the device.

**Fix:** keep the drawn sizes and grow the hit rectangles. Pad each to at least
48 px tall, and on screens with two or three pills split the space between them
so that a press anywhere goes to the nearest control. The menu ring already
works this way (wedges deeper than what is painted), so the codebase has the
precedent.

### 7. Turning the cube does different things depending on the screen

This is the main cause of "moving between timers seems inconsistent". What
happens when the cube is set down on a different, enabled side:

| From | Result |
| --- | --- |
| Running timer | Pauses, asks "Start *X*?", needs a tap |
| Manually paused | Asks "Start *X*?", needs a tap |
| Running break (side 5) | Pauses, asks "Start *X*?", needs a tap |
| Provisional (under 10 s) | Discards, starts *X* automatically |
| Timer ended ("Saved") | Starts *X* automatically |
| Pomodoro complete | Starts *X* automatically |
| Choosing a break length | Starts *X* automatically |
| **Break over** | **Nothing.** Says "Place on an activity, then tap to resume" |
| Standby | Nothing (needs *Start session*) |

To a buyer the product promise is "flip the cube to change activity". It works
without a tap on four screens and needs one on three. *Break over* even says the
opposite of *Saved* ("tap for another timer **or turn the cube**").

**Recommendation** (a behaviour decision, so it belongs in
`PRODUCT_GUIDELINES.md` first):

- **Always:** make *Break over* behave like *Saved* and *Pomodoro complete*,
  so turning to an activity starts it. Then the rule after anything finishes is
  simply "turn to start". This is low risk and needs no further discussion.
- **Decide:** for a *running* timer, keep asking, but make the asking cheaper.
  Show the offer as a settle ring that completes after the provisional threshold
  (3 s) and switches automatically, with *Keep* as the only button. A manually
  paused timer keeps asking forever, because the owner deliberately stopped it.
  The guideline that "nothing on it is time-limited" protects against a cube
  moved out of the way. The 3 s ring still protects against that, since lifting
  the cube cancels the ring, without taxing the common case of a real switch.

### 8. Custom break entry is slow and has no way back

- From 10 min, steps are ±5. Reaching 90 min takes 16 taps, and taps within
  220 ms are dropped, so fast tapping loses presses.
- There is no Back or Cancel to return to the presets. The only exit is to
  turn the cube away.
- *−5* and *+5* are 44 px pills at the far left and right of the row, where the
  glass curves away.

**Fix:** press-and-hold repeat on ±, with an accelerating step (1 → 5 → 15).
Alternatively, use a drag around the ring to set minutes, which fits a round
screen and reuses the progress ring as the readout. Add a small *Back* in the
eyebrow row. Clamp the lower bound to 1 to match the web form's 1 to 240.

### 9. Copy that only makes sense to whoever designed the device

| On the glass | What a first-time owner reads | Suggest |
| --- | --- | --- |
| **Settling** / 3s | Is it calibrating? Broken? | **Starting** / in 3 |
| **Hold** (moving-paused pill) | The running face also says "hold for menu", so the same word means two things | **Keep paused** |
| **Away over 5 min** / *Close and start* | Close what? | **Away a while** / *New timer* |
| **On the desk** / *Place on a side* | It *is* on a side | **Detecting side…** only |
| Break over: "Place on an activity / then tap to resume" | Two steps; and resume what? | **Turn to an activity** (once finding 7 lands) |
| Saved: "Tap for another timer / or turn the cube" | Fine, but different from the above | Use one sentence for both |
| Running: "Tap to pause / hold for menu" | Good | Keep it |

### 10. The ten-second rule is invisible

A timer moved within 10 s is discarded, but the provisional screen counts down
only the 3 s settle. After that there is a running timer that will silently
disappear if the cube is nudged in the next 7 s. **Fix:** keep the eyebrow
muted, or keep the ring dashed, until the timer is established at 10 s, so the
owner can see it has not stuck yet.

---

## P2: worth doing

### 11. Double tap and triple tap

At present a double tap cannot happen: the second tap of a pair always falls
inside the 220 ms debounce and is dropped. The controller's own double-click
recognition (register 0xEC, `EnDClick`) is never switched on.

My recommendation is to add **double tap** for one thing only, and not to add
triple tap:

- **Double tap: switch between the timer view and the face view**, on running
  timers and on standby. The sideways drag is the least reliable gesture on the
  device (see finding 2), and a double tap is the one gesture every smartwatch
  owner already tries. Running timers already hold their tap back until lift, so
  waiting another ~250 ms for a possible second tap costs a little pause latency
  and nothing else. Keep the drag as well.
- **Do not use triple tap.** On a screen where a single tap pauses, a triple tap
  is "pause, resume, pause" whenever detection misses. Nobody discovers triple
  taps, and the device has no menu entry that needs a faster route than a long
  press.
- If an alternative to long press is wanted for accessibility, use a
  **two-finger tap** for the menu instead. The CST816S reports a point count, so
  this can be detected.

Making room for double tap means replacing the 220 ms global debounce with
per-gesture logic, which finding 4 needs anyway.

### 12. Nothing on the cube teaches the gestures

The running face deliberately does not advertise the swipes, and they are taught
only on the web help page. Most owners will never find the clock glance or the
face view. **Suggest** a fourth onboarding page, or a one-time hint drawn once
over the first running timer ("Swipe down for the clock"), that dismisses itself
after one use.

### 13. Long-press length is whatever the controller defaults to

The firmware never sets the CST816S long-press time (register 0xFC), so how long
"hold for menu" takes depends on the part's default. Measure it on a board, then
set it explicitly. About 700 ms suits a menu that is also the only way out of
itself.

### 14. Smaller items

- The break picker has no *Cancel*. Turning away is the only exit, which is
  fine once known but undiscoverable.
- *Back* on onboarding pages 1 and 2 sits at y=52, high on the curve, and is
  28 px tall. It is easy to miss, and on page 1 easy to hit while aiming for the
  step dots.
- The menu centre gives no sign that it is a button until something is
  selected. A faint "Tap to change" or "Tap to confirm" under an action entry
  would help, and readouts would omit it.
- Code comments in `renderMenu()`/`RingHit` still say "fourteen" entries
  (there are twelve).

---

## What is already good

The circle-safe layout discipline (every static string is measured in CI), the
tabular hero digits, the arm-then-act on destructive entries, never interrupting
a running timer, and the care over tracked time against wall time are all
better than most shipped products in this category. Most of the issues above
are at the edges where two of those good rules meet.

---

## Suggested fix order

1. Menu hold-to-exit (finding 1). A small change with the biggest risk removed.
2. Swipe sampling, plus "a swipe is never a tap" (findings 2 and 3).
3. Pressed state and post-transition tap guard (finding 4).
4. Pill clearance rule in CI and resized labels, then larger hit targets
   (findings 5 and 6).
5. *Break over* turns to start, plus copy pass (findings 7 and 9).
6. Custom break, double tap, onboarding hint (findings 8, 11 and 12).

Each step has to update `/help` in `Connectivity.cpp`, `PRODUCT_GUIDELINES.md`
and `DESIGN.md` as `CLAUDE.md` requires, and every touch-timing change needs
confirming on a physical board.

---

## Hardware test script

Run this on a physical board, on the current firmware to confirm the findings,
and again after each fix. Open Serial Monitor at 115200 first: `[ui] … needs N px`
lines report any text that overflows the circle at runtime.

| # | Steps | Expected today (the defect) | Expected after the fix |
| --- | --- | --- | --- |
| 1 | Start a session. Hold to open the menu. Hold again on the words *Hold to exit* | The Screen preset changes (brightness steps) | The menu closes and nothing changes |
| 1b | Menu, select *End session*, tap the centre once (armed). Now hold on *Hold to exit* | The session ends | The menu closes and the session continues |
| 2 | On a running timer, do 20 quick flicks down from the top edge | Some pause the timer | All 20 open the clock glance |
| 3 | Same, flicking up from the bottom edge | Some pause the timer | All 20 ask "End this session?" |
| 4 | Pause a timer. Swipe up from the bottom | The timer resumes | "End this session?" appears |
| 5 | On *Ready to start?*, double-tap *Start* | The timer starts and is then paused | The timer starts and keeps running |
| 6 | Look closely at *End timer*, *Resume* and *Not now* | Letters touch the rounded ends | Visible margin on both sides |
| 7 | Tap *Start session* ten times with a thumb, without looking | Several misses | No misses |
| 8 | Finish a break, then turn the cube to side 1 | Nothing happens until you tap | Side 1 starts |
| 9 | Custom break: go from 10 to 90 minutes | 16 taps, and fast taps are lost | Hold +, and it reaches 90 in about 2 s |
| 10 | Time how long a hold takes to open the menu | Note the value | About 700 ms |
| 11 | Start a timer, lift the cube, set it on another side and wait | Asks "Start *X*?" until tapped | Counts "*X* in 3", then switches; **Keep** holds the old timer instead |
| 12 | Double-tap a running timer, then double-tap again | Pauses, then resumes | Face view, then back to digits |
| 13 | Menu: select Screen, then select Device PIN | No difference shown | Screen shows *Tap to change*; Device PIN shows nothing |
| 14 | Press and hold any pill, then slide off it | Nothing visible | Pill changes colour on contact, then reverts and does nothing |
