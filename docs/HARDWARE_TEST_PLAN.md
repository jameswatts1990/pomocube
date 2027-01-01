# Pomocube hardware test plan (firmware 2.1.2)

One ordered checklist for a single Waveshare ESP32-S3-Touch-LCD-1.28, to work
through after flashing 2.1.2. 2.1.2 changes nothing on the glass; its checks
are in *Checks for 2.1.2* below - setup from a phone now that forms from other
websites are refused, the PIN off Device, reminders outside sessions across
deep sleep, a long export, and focus lock 0.8.2 - with C1 to C4, an update
from 2.1.1 that keeps everything, which every later release runs too. 2.1.1
changed nothing on the glass; its check is
3.6f with focus lock 0.8.1, that Chrome holds sites back at all. 2.1.0 added 3.6f, focus lock 0.8.0's look,
Check now and the local network; 3.7a, a lifted timer and a break from the
pill set back down (the first of two steps numbered 3.7a); 4.2a, the finish
flood; and *Moved with Pip up* under 5.15. It also changed 3.3f, 3.3g and
4.6d2, the larger QR codes at full backlight, and 4.3a, the menu's Close at
the top. None of them has run on a board. 2.0.0 added U1 to U8, updates from the Device
page and their rollback, in *Checks for 2.0.0* below; none of them has run on
a board, and the updater's rollback is not claimed until U5 to U7 have passed.
1.9.0 added 4.6i to 4.6l (one countdown on a
turn, Pip's day cameos, the appearance by the time of day, the night levels)
and 5.16 (whether the night levels read); none of them is claimed until run.
1.8.0 added the smoke check for 1.8 below, and 3.6c to 3.6e, the focus lock
per side, in Firefox and its break badge. Focus lock 0.8.0 added 3.6f, its
new look, Check now before Save and the local network left open; 0.8.1
changed 3.6f's expectation, that Chrome holds sites back at all. Neither 1.8.0 nor 1.9.0 changes a
stored format, so 1.1 still checks the cut 1.6.0 made. 1.7.0 added rest days,
weekly targets, the year at a glance, patterns and the weekly review, and its
steps are in *Checks for 1.7.0* below, after the 1.6.0 smoke check. 1.6.0 is
the clean cut: it reads settings schema
22 only and clears the history store once, so the old update steps (1.1 to
1.1b, which checked migrations) are retired and 1.1 is now first-time setup
after the cut; the smoke check below is rewritten for it. 1.5.0 added its own
steps (4.5h, 4.5n, 4.6h). 1.4.0 added 3.3d to 3.3f, the setup network on
its own, the offline reasons and About's help code; 3.3g and 3.3h, the taps on
Device PIN and Today; 3.6b, the focus lock's allow and block modes; 4.5m, the
swing onto a new wall; 5.10 to 5.14, the battery estimate and the browser's
warnings; and 5.15, Pip and external power. 1.3.0 added 1.5a, the session list by day; 4.5h,
4.5j and 4.5k, the lessons from the Watch; 4.5l, the lit reminder icons; 4.6f, the
standby polish; and 4.6g, the factory reset. 1.2.0 added the
day rim and Today; 3.7, rewritten for no timers outside a session; 3.13, the
diagnostic report; 3.14, the board check; 4.5e to 4.5g, the marks; and 4.6a
to 4.6e, the lessons, the session summary, setup's previews and practice, and
Show on the cube. 1.5 now also covers sealing at the new segment size, and
4.1a expects a wake from off to log no panel sleep. 1.1.0 added 2.7b, glass down to sleep; the deep
sleep wakes in 4.1a; 4.3c2, the larger-text rows that moved; 4.5b, the boot
reveal; 4.5c, the ground dip; and 4.5d, the slide and the menu deal. 1.0.1 added 3.7b, for the finished
screens' set-down rule; the rest is as 1.0.0 left it. It began as everything the second user-journey
review (batches A to J, firmware 0.13.0) left for a board and the old README's
"Hardware-dependent checks still required", with the duplicates merged, and
the 1.0.0 release batches added their steps to it. On the owner's board, touch
wake (5.7), the dimmed timer's legibility at 30 and the side-3 mounting have
been confirmed; everything else is still to run.

The order is by risk. Part 1 is the owner's data, part 2 is anything that
could lock the owner out, part 3 is timing, power and the network, part 4 is
the look of the glass. Part 5 is the bench measurements - battery runtime,
current draw, touch wake and legibility - and can be run on its own, in
elapsed time alongside everything else. Stop at the first failure in parts 1
and 2 and report it before going on; failures in parts 3 and 4 can be noted
and passed over.

Each step says what to do, what should happen (quoting the firmware's own copy
where there is one, in quotation marks or as a log line), and what to note if
it does not. The results template at the end is the thing to paste back into a
session.

## What is and is not verified about the board

Taken from Waveshare's wiki for the board
(<https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28>) and its schematic
(<https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28/ESP32-S3-Touch-LCD-1.28-Sch.pdf>,
"Rev3" in the title block; the `_Rev3.pdf` beside it draws the same circuit),
as cited in [DEVELOPMENT.md](DEVELOPMENT.md) and [HARDWARE_NOTES.md](HARDWARE_NOTES.md):

- The USB-C port goes through a CH343P USB-to-UART bridge to UART0
  (GPIO43/44), "for firmware flashing and log printing". The schematic wires
  the connector's data lines to the CH343P only: the native USB pins (GPIO19,
  GPIO20) are not connected, so the USB Mode setting has no effect. The serial
  log in this plan is read on the CH343 port, at 115200 baud.
- No 32.768 kHz crystal: only the 40 MHz one is fitted, and the chip's
  `XTAL_32K` pins are brought out to the GPIO header as GPIO15 and GPIO16.
- No power switch: the only keys are BOOT and RESET. "Remove power" means
  unplug USB *and* the cell.
- No buzzer or vibration motor: the two MOSFET footprints Waveshare offers for
  one (gates on GPIO4 and GPIO5) are marked not fitted.
- The cell is on GPIO1 through a 200k/100k divider, on an MX1.25 connector "for
  3.7V Lithium battery". The charger is an ETA6098 (the wiki's text says
  ETA6096; the schematic is followed here), set to 1 A by a 160 kΩ resistor
  per the schematic's own table. Its STAT pin is not connected, so there is no
  charge-status line. There is no protection IC on the board: any
  over-discharge cut-off is in the cell's own pack. With USB plugged in, the
  cube runs from USB through a diode and a MOSFET takes the cell off the load.
- CST816S touch, with INT on GPIO5, an RTC-capable pin.

Not verified against Waveshare's documentation, and marked *unverified* where
the plan relies on them:

- The port names the computer shows for the CH343 (`USB-Enhanced-SERIAL
  CH343`, `USB Serial Device`, `/dev/cu.usbmodem…`, `/dev/cu.wchusbserial…`).
  Waveshare says only "Select COM Port"; the schematic names only the chip.
- Cell capacity, any protection cut-off (it depends on the cell, if it has a
  protection circuit at all), the charger's termination voltage, and ADC
  attenuation. The 3.45 V critical line and the 60 s hold rest on generic
  single-cell lithium behaviour.
- Which board revision a given unit is. Waveshare also sells an
  `ESP32-S3-Touch-LCD-1.28-B` (SKU 26959), and neither schematic says which
  SKU it draws.
- The CST816S's own gesture and long-press behaviour (its configuration
  registers are documented only in a datasheet this project has not read).

## Before you start

1. **Have a serial console.** Arduino IDE Serial Monitor (or any terminal) at
   115200 baud on the CH343 port, with **Show timestamp** ticked: several steps
   are timed from the log. If the monitor stays silent, see
   "Reaching the serial console" in [DEVELOPMENT.md](DEVELOPMENT.md) before concluding anything.
2. **Export everything from the cube as it is now.** In the web app, History:
   a JSON export (the one that can be imported again) and a full CSV. Keep both
   files until part 1 has passed. This is the safety net for step 1.
3. **Note what the cube holds now.** From History and the dashboard: the record
   count or storage percentage, today's and this week's focus figures, and the
   oldest date shown. From Device: the browsers you are signed in on and
   whether the focus link (extension) works. You compare against these after
   the update.
4. **Get 0.13.0.** Built from `main` (see `RELEASE_NOTES.md`), with the FQBN
   and flags in
   `.github/workflows/verify.yml`, or its release files.
5. **Useful to have:** a phone and a laptop on the same network as the cube; a
   second Wi-Fi network you can switch off (a phone hotspot will do); `curl`; a
   small HTTP listener for the webhook (anything that prints the requests it
   receives); a multimeter; and for the battery steps, a bench supply that can
   be set between 3.3 and 4.2 V. Part 5 lists its own: a laptop that can be
   left on for the runtime runs, and a current meter for 5.6 only.

---

## Smoke check for 1.6.0

**Not yet run on a board.** 1.6.0 removes code - every settings migration,
the older history readers - and adds settings fields that nothing reads yet.
The host tests, the script checks and the compile all pass. Run 1.1 first:
it is the one step that checks what the cut does to a cube in use. This is the
short check that what is left behaves as before on a new cube. If anything
here fails, stop and report it with the serial log.

1. **Boot.** After 1.1, the glass rises out of dark as before, the serial log
   shows the version as 1.6.0 and `(config schema 22)` and no reset loop, and
   after setup the cube joins its network. Restart it once: the second boot
   logs neither the `[config] no schema 22 record` line nor the `[history]
   store from before 1.6` line, and the settings and history from the first
   boot are still there.
2. **One session.** Rest a work side down and let a short Pomodoro run to its
   bell (or set a side to a couple of minutes for this). The timer counts,
   the bell and *Pomodoro complete* come up, and answering it starts the
   break. The session appears on History with the right side and minutes.
3. **Every web page opens, whole.** Signed in, open each of these and check
   each arrives complete - navigation at the top, the footer with its
   timestamp at the bottom, and the page's own body between them:
   Today (`/`), History (`/history`, and its printed week), Sides (`/sides`),
   Settings (`/config`), Device (`/status`), Help (`/help`), and the focus link
   page (`/focus`). Open `/setup` too: it shows the setup steps. Then
   `/live`, `/focus.json?token=...` (the link on `/focus`) and
   `/summary.json?token=...` answer with JSON, and History's JSON and CSV
   exports download. Sign out, and the sign-in page comes up.
4. **Appearance.** Toggle light and dark from the menu and from Settings, and
   restart: the choice is kept, and the glass and the browser agree.

Note: boot fine / version and schema shown; second boot quiet; session
recorded with side and minutes; any page that arrived short or not at all.

## Checks for 1.7.0

**Not yet run on a board.** The rest-day streak, the year, the patterns and
the weekly review are host-tested in `tests/core_logic/targets_test.cpp`, the
glass's strings and screens pass the layout and render checks, and the
firmware compiles. Nothing below has been seen on the cube or in a browser
served by it. 1.7.0 adds no settings fields and no history format: schema 22
already held the rest days and weekly targets, so flashing it over 1.6.0 keeps
both.

1. **A rest day on the glass.** On **Sides**, tick today's weekday as a rest
   day and save. Return the cube to standby. *Expect:* the rim is the 1 px
   hairline, not the day's quarters, within a frame of the save. Open the
   menu: **Today** reads the day's work and *Rest day*; tap through the sides
   and each reads its time and *Rest day*. Untick the day and save: the rim's
   quarters come back. *Note:* a rim that keeps its quarters, or a Today line
   that clips.
2. **A streak across rest days.** Over a real weekend (or any two days):
   tick two days you will not work as rest days, work at least a minute on
   the day before them and the day after. *Expect:* on the day after, the
   streak row counts on past the two rest days (*3 day streak* from three
   working days running), and below three days the week row reads *N of last
   M days* with the rest days left out of M. The streak reaches the glass on
   the next return to standby, not the moment the box is saved. *Note:* the
   row's wording each morning.
3. **Today with a weekly target.** Switch on a weekly target for one side and
   run a timer on it with Today open. *Expect:* a ring for that side on the
   **This week** figure, stepping with the timer like the day's rings, and
   still right after the timer ends and the page swaps its figures.
4. **The weekly review.** On the first day of your week (Monday, or Sunday if
   set), with work recorded last week, open Today. *Expect:* the *Last week*
   card above the figures, with the week's work, the best day, the streak and
   each side. **Done** removes it; a reload keeps it away; a second browser
   still shows it. Open `/history?print=week&week=last`: the same card heads
   the page, without the buttons, and prints. *Note:* any figure that
   disagrees with the History charts.
5. **History, whole, with the year.** With a store holding several months
   (import a large JSON export into an empty cube, as in 1.5), open History
   on a phone and on a computer, in both appearances, and note the free heap
   on Device before and after. *Expect:* the page arrives whole - charts, the
   year, Patterns, Recent sessions and the folds below - and the year's
   squares are shaded in the side colours, rest days ringed and today
   outlined. Tap a square: the page reloads with that day's sessions under
   the card, editable. **Show a day** does the same. *Note:* a page cut short
   (the heap refusing it), how long it took to arrive, and the heap figures.
6. **Patterns after two weeks.** On a store whose oldest work is under two
   weeks old, Patterns says it will appear once there are two weeks. On one
   older than that, it reads in sentences with the table beneath, in the
   clock format set in Settings.
7. **Scan time (measurement).** 1.7 adds full reads of the store: History
   now reads it four times (the charts, the year and patterns, the marks, the
   session list) and five with a day chosen; the printed week reads it three
   times (its table, the charts, the summary for its streak and marks). Today
   reads it as often as 1.6 did - the weekly review and the week rings come out
   of the pass it already made. Time History on the large store of step 5 and
   compare with the dashboard. *Note:* the seconds each takes, with the storage
   percentage.

Note: rest-day rim and Today line seen / missed; streak wording each morning;
week ring steps; review card and Done; History whole or cut short, with heap
and time; patterns wording.

---

## Smoke check for 1.8.0

**Not yet run on a board, a phone or Firefox.** The host tests, the script
checks, the focus lock's scripted run and the compile pass; everything here
needs the real thing. Run it after the 1.6.0 check above.

1. **Today's buttons.** Signed in, start a work timer on the cube and open
   Today. Press **Pause**: within a poll the line under the buttons reads *The
   cube has paused the timer.*, the glass pauses, and **Resume** replaces
   Pause. Press **Resume**, then **End session**: the glass resumes, then
   shows the session summary. Then open the cube's menu on the glass and press
   **Pause** in the browser: it is refused with *The cube's menu is open…*
   and nothing changes on the glass. Repeat one press with script switched
   off in the browser: the page reloads with the answer at the top. Sign out
   in another tab and press a button: the page says it is signed out.
2. **Backup and restore.** On Device, *Keeping your settings*, download the
   settings. Open the file: it names schema 22 and firmware 1.8.0, and holds
   no PIN, setup password, Wi-Fi network or token. Rename side 1 and change a
   reminder on the board, then restore the file: Device says the settings were
   restored, the glass shows side 1's old name at its next turn, and the
   browser is still signed in on the same network. Edit the file so
   `side1WorkMinutes` is 999 and restore it: refused, naming that field, and
   nothing changed. Change `"schema"` to 21: refused as another schema.
   Restore a 20 KB file: refused as too large, and the cube stays responsive.
   Restore while a timer runs: the timer keeps running.
3. **Home screen.** On an iPhone in Safari, add Today to the home screen: the
   icon is the mark on paper, the name reads *Pomocube*, and it opens without
   the browser's bars at Today, signed in. On Android in Chrome, **Add to Home
   screen** or **Install app**: note which it offers over the cube's plain
   `http` (a full app or a shortcut) and that the icon's corners are cut by the
   phone's mask without clipping the mark. Update the firmware afterwards and
   check the page head now names the new `?v=`.
4. **Help search.** On a phone and a desktop, type *battery* then *battery
   low* in Help's search: the page narrows, matching answers open, the count
   reads sensibly, and **Esc** or clearing the box brings everything back.
   With script off, the box is absent and the jump list links still work.

Note: each refusal's wording; the Android install behaviour; any delay
between a press and the glass.

---

## Checks for the pick-a-side step and the break selector swipe

**Not yet run on a board.** The wait is host-tested (`sidePickStep()` in
`tests/core_logic/sides_test.cpp`) and the screen passes the layout and render
checks; how it feels in the hand has not been seen.

1. **Start in the hand.** With the cube standing on side 1, tip it back
   towards you, press **Start session** and **Start**, and keep holding it
   tipped for a moment. *Expect:* **Pick a side**, not the break selector.
   Let go so it settles on side 1: about a second and a half later the
   *Starting* count begins on side 1. *Note:* a break selector, or a wait that
   feels long enough to wonder whether the cube saw the side.
2. **Already on a side.** Press Start with the cube resting square on side 2
   and not touching it again. *Expect:* side 2 starts after the short wait.
3. **The base on purpose.** After Start, set the cube down on its base.
   *Expect:* the break selector after the wait.
4. **Cancel.** After Start, tap **Cancel**. *Expect:* the clock, and no new
   session on History.
5. **Ending from the break selector.** Rest the cube on its base, tap
   **Custom**, and swipe up from the bottom edge. *Expect:* the question rises
   with the finger over the selector and asks **End this session?** with no
   *will be saved* line. Pull down: the custom stepper returns at the length it
   showed. Swipe up again and tap **End**: the session summary, then the clock.
   Repeat on the preset selector. *Note:* a swipe that presses **Start** or
   **Custom** on its way.

## Checks for 2.0.0: updates without a cable

**Not yet run on a board.** The image check, the refusals, the start-up
decisions and the version comparison are host-tested
(`tests/core_logic/update_test.cpp`); the write, the restart, the
self-confirmation and the bootloader's rollback have not been seen. The
research behind them is in `HARDWARE_NOTES.md`, *Updates and rollback*. Run
them on two boards if you have them - one on battery, one on USB - and note
which ran which.

*Set-up.* Install 2.0.0 from the browser installer (Erase device unticked if
the cube is set up). Have three files to hand, all built with the pinned core
and flags or taken from releases:

- **A** - a good image with a higher version, for example 2.0.0 rebuilt with
  `POMO_FIRMWARE_VERSION` set to `2.0.1-test` (`build/ESP32_S3_Pomodoro.ino.bin`);
- **B** - a deliberately broken image that passes every check but cannot
  confirm itself: 2.0.0 rebuilt with a higher test version and
  `Connectivity::reachable()` (`Connectivity.h`) returning `false`, so it never
  counts as having reached a network;
- **C** - a crashing image: a higher test version with `abort();` as the first
  line of `loop()`.

Keep the serial console open (115200) throughout; the `[update]` lines are
what to note.

- **U1 Refusals before a byte.** On Device, open **Firmware update**. (a)
  Choose the release's `-full.bin`. *Expect:* the page refuses it before
  sending, naming the full image; nothing in the log. (b) Rename a `-full.bin`
  to end `-app.bin` and choose it. *Expect:* the same refusal, from the bytes.
  (c) Choose a settings backup `.json`. *Expect:* "That is not a firmware
  file". (d) Choose A with a wrong PIN. *Expect:* "That PIN did not match",
  and `[security] wrong PIN for an update`; five wrong in a row bring the
  sign-in back-off. (e) Start a session on the cube and choose A with the
  right PIN. *Expect:* "A session is open on the cube"; end it. (f) On
  battery below 30%, unplugged. *Expect:* "The battery is too low". *Note:*
  any refusal that arrives only after the bar has run, or any `[update]
  writing` line.
- **U2 An update.** Plugged in, choose A and the PIN, press **Install
  update**. *Expect:* the bar fills while the glass holds still; "Arrived";
  "Written and checked"; `[update] slot N written and set to boot`; the cube
  restarts within a second or two; about 6 s later the page polls and
  reloads Device. Time the upload. *Note:* a watchdog reset during the
  upload, the glass doing anything but holding still, a page that never
  reloads.
- **U3 Self-confirmation.** On A's first start the log shows `[update] new
  image 2.0.1-test on slot N; confirming within 300 s`, then, once Wi-Fi joins,
  `[update] 2.0.1-test confirmed itself after S s`. Device's fold says
  "Updated from 2.0.0 to 2.0.1-test". Settings, history, sign-in and Wi-Fi
  are as they were. Restart from Device. *Expect:* still 2.0.1-test - the
  confirmation held. *Note:* S, and whether Device ever showed "confirming
  itself".
- **U4 Back the other way, and the other slot.** From A, install 2.0.0's
  `-app.bin`. *Expect:* it installs into the other slot (the log names it),
  confirms, and Device says "Updated from 2.0.1-test to 2.0.0" - a lower
  version is allowed and is not a rollback.
- **U5 Rollback from no network.** Install B. *Expect:* it starts on the new
  slot, `[update] new image ... confirming`, no network, and at five minutes
  `[update] no network within the bound; rolling back`, then a restart onto
  the previous firmware, `[update] rolled back: slot N did not confirm`, and
  Device's fold open with "The last update did not confirm itself, so the
  cube went back". During the five minutes, try to sleep the cube from the
  menu. *Expect:* it does not sleep (`[power] deep sleep refused: the update
  is still confirming`). *Note:* the time to roll back, and the menu's word
  for the refused sleep.
- **U6 Rollback from a crash.** Install C. *Expect:* a panic on its first
  pass, the bootloader starting the previous slot on the next start, and the
  same Device notice. This is the test of the bootloader's own rollback (as
  opposed to U5, the firmware's): it is what shows the prebuilt bootloader
  really has `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` on. *Note:* how many
  restarts it took, and anything the boot ROM printed.
- **U7 Unplugged before confirming.** Install A with the cube's Wi-Fi router
  switched off (the setup network will still come up, so this is about
  timing). Unplug and re-plug the cube within ten seconds of the restart,
  before `confirmed itself`. *Expect:* the previous firmware, and the Device
  notice. Then with the router on, install A again and let it confirm.
- **U8 The release notice.** On a new cube the notice is on; on a cube set
  up under 1.9 it is off until switched. With it on, Device shows "This cube
  runs 2.0.0, the newest release" or names a newer one with a link; the
  browser's network panel shows one request to `api.github.com` and none from
  the cube. Switch it off: reload Device, *expect* no request. With the
  laptop offline and the notice on, *expect* "Could not reach GitHub".

## Check for every release after 2.1.1: an update from 2.1.1 keeps everything

**Run before each release.** Every later build reads what 2.1.1 left behind,
and `tests/compat/v2.1.1/` holds it to that on the host; this is the same
promise on a board, through the real NVS, LittleFS and bootloader.

*Set-up.* Install 2.1.1 from its release with Erase device ticked, and set it
up: two networks, a side renamed with an accent, a colour and a daily target
changed, a reminder on, quiet hours on. Run a few timers across two sessions,
then on History exclude one, trim one and write a note. Download the settings
backup and export the history. Note the week's figures on Today and History,
and the marks on Marks.

- **C1 The update.** From Device, install the new release's `.bin`. *Expect:*
  the cube restarts, confirms itself, and Device says *Updated from 2.1.1 to
  …* and *It started, read its settings …*, or, for a release that moved the
  settings format, *It moved your settings to a new format …*. The serial log
  has no `[config] no settings record` line and no `[history] store from
  before 1.6` line.
- **C2 Everything kept.** *Expect:* no first-time setup; the same PIN, both
  networks, the signed-in browser still signed in; the side names, colours,
  targets, reminders and quiet hours as set; the same figures on Today and
  History, the exclusion, the trim and the note in place; the same marks.
- **C3 The old files.** Restore the 2.1.1 settings backup on Device. *Expect:*
  *Restored*. Import the 2.1.1 history export over a deleted history.
  *Expect:* every record accepted and the same figures as before.
- **C4 The focus lock.** With the lock set up on 0.8.1, install the new
  release's lock over it. *Expect:* the settings page stays shut, and the
  link, lists and options are as they were.

## Checks for 2.1.2

None of these has run on a board. Run C1 to C4 above first, then these on the
same cube.

- **R1 Setup from a phone.** 2.1.2 refuses any form sent from a page that is
  not the cube's own, and the sign-in pop-up a phone opens on joining the
  setup network is the page most likely to be taken for another one. On a
  spare board, or after **Factory reset** on Device (restore the backup
  afterwards), run first-time setup from an iPhone through that pop-up, then
  again from an Android phone. *Expect:* every step saves. Any step answering
  *This form came from another website* is a release blocker: note the phone,
  its system version and the step.
- **R2 Another website is refused.** On a computer on the cube's network, save
  a file holding `<form method=post action="http://pomocube.local/login"><input
  name=pin value=0000><button>Send</button></form>` (use the cube's own name),
  open it in a browser and press **Send** five times. *Expect:* each answer is
  *This form came from another website, so the cube refused it*; the serial log
  has no `[security] wrong PIN` line, and signing in from the cube's own page
  straight after works at once, with no wait. Shortcuts and scripts using the
  control link still start and stop timers.
- **R3 The PIN stays on the glass.** *Expect:* Device no longer shows the PIN.
  Long-press the glass and tap **Device PIN** on the ring: it is there.
- **R4 Reminders outside sessions across deep sleep** (only after 2.7 has
  passed). Turn on **Deep sleep when idle** with a short **Deep sleep after**,
  **Remind me outside sessions too**, and working hours that include now. End
  any session and leave the cube untouched for longer than the sleep delay.
  *Expect:* the cube stays out of deep sleep and the reminders keep coming.
  Move the end of working hours to a minute from now and wait. *Expect:* once
  working hours are over, the cube deep sleeps after the delay, and a touch
  wakes it as in 2.7.
- **R5 A long export.** On the full store from 1.5, export the history on
  History over Wi-Fi, ideally from a phone at the far end of the house.
  *Expect:* the file downloads whole and imports back; the cube does not
  restart, and Device's start history shows no watchdog restart.
- **R6 Focus lock 0.8.2: back to the page.** With the lock holding sites back,
  open a held-back page at an address with a path and a query (a search
  results page, say). Let the timer end. *Expect:* **Reload the page** on the
  pause page opens that address, path and query included, not the pause page.
  Restart the browser while a timer runs and a held-back tab is open, let the
  timer end and press the button again. *Expect:* the same.
- **R7 Focus lock 0.8.2: the popup after a rest.** With a timer running and
  sites held back, leave the browser alone for ten minutes so it stops the
  lock's background worker, then open the popup. *Expect:* it says what the
  lock is doing, never *Starting…*. Turn the cube off and open the popup.
  *Expect:* it says the cube cannot be reached while sites are still held
  back, not OFF.

---

## Part 1. Data safety

### 1.1 First-time setup after the cut

*Do.* Start from a cube on 1.5.x that has been in use: history on it, a renamed
side with its own colour, a browser signed in. Export the JSON history first
(History, *Move your history to a new cube*). Flash 1.6.0 over it with **Erase
device unticked** in the browser installer, or with esptool writing only the
app image (`PomoCube-esp32s3-app.bin` at 0x10000), and watch the serial log
through the first boot. Then go through setup, and import the export.

*Expect.* The installer page says, before you flash, that moving to 1.6 starts
first-time setup and clears the history. The first boot logs `[boot] Pomocube
v1.6.0 (config schema 22)`, `[config] no schema 22 record (N bytes stored);
starting first-time setup` and `[history] store from before 1.6 formatted`.
No reset loop, no `[history] LittleFS mount failed`, no `[boot] history
storage unavailable`. The cube opens the setup network and the glass shows
setup, as a new cube does; setup asks for calibration again. The browser that
was signed in is signed out and its old session no longer works. Once set up,
the sides are on the defaults, History is empty and Today shows nothing
tracked. Importing the export brings back every session, timer and amendment
in it: the import reports them accepted and none rejected, and History and the
CSV match the export. A second import of the same file adds nothing.

Battery learning is kept: Device's battery estimate is no worse than before
the flash.

*If not.* Stop. Keep the full boot log and the export, and note which item
differs. A cube that came up on its old settings, or with history still there,
means the cut did not run; one that loops at boot is a fault in the loader.

*Note:* going back to 1.5 or earlier after this is first-time setup on that
firmware too: it does not know schema 22.

### 1.2 A power cut mid-session is recovered

*Do.* Start a session and let a timer run for at least three minutes. Remove
all power (USB out and the cell unplugged), wait ten seconds, restore it.

*Expect.* The log shows `[history] recovered an open session id=… tracked=… s`
with a tracked figure within a minute of what ran (the checkpoint can only
vouch for the last whole minute). History shows the timer and the session,
the session marked `interrupted`. If the cut landed in the middle of a write,
`[history] N damaged line(s), rewriting` may appear once and History still
reads; that is the repair working.

*If not.* Note the boot log, what History shows for that session, and the
tracked figure against the time you saw on the glass. A recovery that writes
the timer twice (two identical rows) is the item 21 check failing.

### 1.3 A cut straight after a session ends is not recorded twice

*Do.* Start a session, let a timer establish, end the session from the menu
("Tap twice to end", then "Tap again to end"), and remove power within a
second or two. Restore it.

*Expect.* One copy of the session in History. The log may say `[history]
checkpoint's session is already recorded; cleared` or `[history] checkpoint's
timer is already recorded; not written again`; either means the duplicate
guard worked. If the cut was too slow to catch it, neither line appears and
there is still one copy.

*If not.* Note the duplicate rows (start times and durations) and the boot log.

### 1.4 Exports read correctly

*Do.* Export the full CSV, `/export-work.csv` and `/export-summary.csv`, and
open each in Excel (and, if you use one, the other spreadsheet you bill from).
Then start a JSON export and pull the network (switch the laptop's Wi-Fi off)
part way through; reconnect and look at the delete form on History.

*Expect.* Names with accents read correctly in Excel (the UTF-8 BOM), the
`utc_offset` and `end_utc_offset` columns match your zone, the duration
columns sum, and the summary has one row per local day, side and name - none
repeated, including the day of the session 1.2 recovered. The summary
downloads rather than showing "The cube is short of memory for the daily
summary just now" (it holds a few kilobytes while it runs; if the message
appears, note the Memory card on Device). After the interrupted
export, the delete form's count of records "added since your last export" is
unchanged: an export only marks when the browser was still there at the end.

*If not.* Note which file, which column, and a sample row. For the interrupted
export, note the count before and after.

### 1.5 History scan time on a large store (measurement M1)

*Do.* Return to standby and read the log line `[history] standby figures:
summary scan N ms, storage P%`. Do it on the store as it is now. Then, if you
can, fill the store near its trim target: the quick way is an import of a
large JSON export into an empty cube (History, "Move your history to a new
cube"; the cube must be empty, so export first). Return to standby again and
read the line once more. Also open the dashboard and note whether it feels
slow.

*Expect.* A figure for each store size. Item 14's daily index is only worth
building if the figure on a near-full store is more than a frame or two.

*If not.* If no store large enough can be made, record the figure with its
storage percentage anyway; that is still useful. If the line never appears,
note it.

### 1.5a The session list by day, on a full page

*Do.* With at least twenty sessions in the history, several of them long
Pomodoro runs with breaks, open **History** on a phone and on a computer, in
both appearances. Note the free heap the Device page reports before and after.

*Expect.* **Recent sessions** arrives whole: every day under its heading with
its ring, every session with its strip, and the Export section below it. The
rings agree with the standby rim for today. A pale side (lilac above all) is
still visible as a strip segment and a ring slot on paper.

*If not.* A page that ends after the heading with nothing below, or a list cut
short, is the heap refusing the page - note the free heap and how many
sessions and timers the history holds.

### 1.6 The menu's storage line after a trim

*Only if 1.5 filled the store far enough to trim.* The log says `[history]
trimmed segment N to make room`.

*Do.* Open the menu and turn to **Storage**.

*Expect.* A reading like "84% full, from 3 Mar", where the date is the oldest
record still held, and the line fits the row.

*If not.* Note what it says and the oldest date History shows.

### 1.7 The history keeps its places through an export and import (record version 5)

History is amendable from this firmware on: an exclusion, trim or note is a
line that names its record by place, so a restore has to put every line back
at the offset it had. The host tests prove the rule on an in-memory store; this
is the same round trip on LittleFS, where the importer closes and reopens the
segment it is writing to read a target back. This checks the places
themselves; 1.7a repeats it with corrections made from the history page.

*Do.* On a cube with a few weeks of history, so the store has sealed at least
one segment (the export below shows it: more than one marker), note the dashboard's
figures, the History charts' table and the standby total. Export the JSON, and
check the file: between some records it has small objects such as
`{"seg":3,"offset":0}`, one at the start of each segment. Delete the history,
import the file, and restart the cube once.

*Expect.* The import outcome says every record imported and verified, with
nothing refused. The dashboard, the History table and the standby total read
exactly as before. A second export of the restored cube is identical to the
first apart from the segment numbers in the markers, which now start at 1.
1.5's scan time is no more than a few per cent above the figure before this
firmware: every figure now reads through the amendments, which costs a little
parsing per line and one extra pass the first time after a restart.

*If not.* Keep both exports and note the outcome message, and which figure
differs.

### 1.7a Corrections made on History survive an export and import (B11)

The same round trip, with real corrections made from the page. This is the
case the history editing batch has to pass on a board before it is merged.

*Do.* On the same cube, open **History**, choose **Show sessions** and, in
sessions that sit in different segments (an old one and one from today):

1. **Remove** a work timer. Check the notice at the top says it was removed,
   the day came back with its sessions shown, the row is struck through and
   marked *removed*, and the session's work and the day's Work figure dropped
   by its minutes.
2. **Edit** another timer: move its **End** ten minutes before the recorded
   end and choose **Save**. Check the notice names the kept times in your clock
   format and the row reads *edited*, ten minutes shorter. Edit it again,
   moving its **Start** five minutes later: it is fifteen minutes shorter than
   recorded, and **Restore recorded times** puts both ends back.
3. Remove a third timer, then **Undo** it. Check it counts again.
4. **Add note** on a session, with an accent, an apostrophe and a `<b>` in
   it. Check the note shows on the session exactly as typed, with no bold.
5. **Edit** with an end after the recorded end, and again with a start before
   the recorded start: each notice says nothing was changed and why. Save with
   both times untouched: the notice says nothing was changed. Reload a history
   tab opened before step 1 and submit an old row from it: the notice says the
   record is not where the page saw it.
6. On a phone, check **Edit** and **Remove** sit on their own line under each
   timer, the Edit form opens under its row, and **Cancel** closes it.

Note the dashboard, the History table, the standby total and the work-only
CSV's `SUM(duration_hours)`. Export the JSON, delete the history, import the
file and restart the cube.

*Expect.* The import outcome counts every record and every correction, with
none unmatched. The removed timer is still struck through with **Undo**, the
edited one still reads *edited* at its new length, the restored one counts,
and the note reads as typed. Every figure noted above is unchanged, and the
CSV's `amended` and `notes` columns read as they did before the round trip.
**Undo** on the imported removed timer brings it back, which shows the
correction still names its record on the new segments.

*If not.* Keep both exports, the CSV from before and after, and the outcome
message.

---

## Part 2. Lock-out risks

### 2.1 The PIN back-off

*Do.* In a private browser window, open the cube's sign-in page and enter a
wrong PIN four times, then the right PIN straight away, then the right PIN
again after the wait has passed.

*Expect.* The first three: "That PIN did not match. Try again." The fourth:
"That PIN did not match. After several wrong PINs the cube waits before it
checks another. Try again in 2 seconds." Each further wrong PIN doubles the
wait, to five minutes at most. During a wait, even the right PIN is not
checked and the page repeats the wait. After it, the right PIN signs in. The
log says `[security] wrong PIN (N in a row)` for each.

*If not.* Note the wait the page gave after each attempt, and whether the
right PIN was ever refused after the wait had passed. A wait longer than five
minutes, or a right PIN refused once the wait is over, is a lock-out bug.

### 2.2 The menu closes on its own

*Do.* Long-press the glass to open the menu, turn to **Device PIN**, then leave
the cube alone.

*Expect.* The PIN shows as soon as the entry is reached, with no tap. After
60 s untouched the menu closes back to the screen it was opened from.

*If not.* Note the times you saw, and which screen it returned to.

### 2.3 Offline mode on, off, and across a restart

*Do.* Menu, **WiFi status**. Tap once, then once more. Confirm the web app is
unreachable. Restart the cube (Device, **Restart cube**). Then menu,
**WiFi status**, one tap.

*Expect.* The hint reads "Tap twice: offline", then "Tap again: offline";
after the second tap the detail line reads "Radio off" and the log says
`[network] offline mode: radio off`. It stays off after the restart. One tap
brings it back: `[network] offline mode off: reconnecting`, and the web app
answers again within about thirty seconds.

*If not.* Note the step at which it stuck. A cube that will not bring its
radio back from the menu is reachable only by reflashing with Erase ticked,
which loses data: report this before going on.

### 2.4 The setup network as a way back

*Do.* With the cube on your network, switch the access point off (or move the
cube out of range). Watch the log and the menu's **WiFi status** for ten
minutes. Then join `POMO-CUBE-XXXX` from a phone (XXXX from the last two bytes
of the cube's MAC) and leave the phone on it.

*Expect.* The setup network appears while the cube is looking for the lost
one. With nobody joined, after ten minutes the log says `[network] recovery
window over: radio off, retrying every 15 min` and WiFi status reads
"Retrying every 15m" with the MAC. With the phone joined, the window does not
close. Tapping WiFi status during back-off says "Tap to try now", then
"Trying now". Switching the access point back on brings `[network] home
network back`.

*If not.* Note how long the setup network stayed up, and whether a phone that
has joined it once auto-joins again during the outage and holds the window
open indefinitely (the review's open question). Note whether the phone was
dropped when the cube's station changed channel.

### 2.5 Network changes from Device are tried first

*Do.* On Device, Wi-Fi: save a network you can reach with a wrong password.
Then save it with the right one. Keep the "Trying" page open throughout. Then
change networks 3 and 4 in one save (one reachable, one with a wrong password),
and clear network 3 in a later save.

*Expect.* With the wrong password, the cube returns to the old network and
Device names the refusal above the form. With the right one, it stays on the
new network. The "Trying" page survives the cube stepping away and gives a
verdict. The log shows `[network] trying … as network N before saving it` and
`[network] change trial of … -> …`. The two changed in one save are tried one
after the other, network 3 first; the page reports the last one's verdict, and
Device afterwards shows the reachable one saved and the refused one unchanged.
Clearing network 3 says "Network removed." with no trial.

*If not.* Note which network the cube ended on, what the page showed, and the
log lines.

### 2.6 New PIN only, and the signed-in browsers

*Do.* Sign in on a phone and a laptop. On Device, **Signed-in browsers**:
check both are listed with sensible labels, and revoke the phone from the
laptop. Then **New PIN only**, typing NEW PIN.

*Expect.* The phone is signed out on its next request; the laptop stays. After
the new PIN, the setup password and both tokens are unchanged: the focus
extension keeps working without being given anything new, and a `/control`
call with the old control token still works.

*If not.* Note which browser kept or lost access and what the extension shows.

### 2.7 Touch wake from deep sleep (only if you will turn deep sleep on)

Automatic deep sleep is on by default for a new cube since the owner reported
touch wake working on their board (5.7). The full check is 5.7: fifty cycles
with the cube in its body, on USB and on the cell, through **Sleep now** and
automatic sleep, and one night. Run that rather than this step on any other
board or enclosure. **Sleep now** answers "Sleep disabled in settings" while
**Deep sleep when idle** is unticked on Settings.

If it does not wake, remove power to recover, and leave deep sleep off.

### 2.7a Hold to sleep (only after 2.7 has passed)

Depends on touch wake, so only once 2.7 woke the cube every time.

*Do.* With the serial console open and sleep turned on in Settings, hold the
glass on standby. Keep holding through the menu opening and the ring filling,
then let go. Wake it. Repeat with a session running, and check the history
afterwards. Then try each way out early: let go at two seconds; slide the
finger a centimetre once the ring is filling; with the ring half full, tip the
cube onto another wall. Finally hold for a full ten seconds before letting go.

*Expect.* The menu opens at about 0.7 s, the ring empties and starts filling at
about 1.5 s, and is full at about 4.5 s; the cube sleeps a moment after the
lift, never while the finger is still down. With a session running the face
reads *Ends the session* throughout, and history shows that session ended at
the moment of the lift. Each early way out leaves the menu as it was, and the
session still running. The ten-second hold still sleeps on the lift - the
controller kept reporting the finger the whole time. No
`touch INT stuck low` line appears.

*If not.* Note how long the finger was held, whether the ring stalled or
jumped back to the menu mid-hold (the controller dropping a still finger, or
resetting itself on its own long-press timer), and any *Touch wake
unavailable* on the glass. Leave sleep turned off until it is understood.

### 2.7b Glass down to sleep (only after 2.7 has passed)

Depends on touch wake, so only once 2.7 woke the cube every time.

*Do.* With the serial console open and sleep turned on in Settings, lay the
cube on its glass on standby, on the desk you normally use, and wait. Wake it.
Repeat on a metal surface, if there is one nearby. Then start a session, lay
the cube on its glass and wait ten seconds; pick it up. Lay it down again and
leave it past **End an inactive session after**. Finally untick **Deep sleep when idle**
and lay it down on standby once more.

*Expect.* About three seconds after the cube settles on its glass the serial
log reads `[power] glass down: sleeping` and the cube sleeps; a tap once it is
turned over wakes it. A glass that never settles - turned over and straight
back - does nothing. With a session open the log reads `glass down: session
held, glass dark`, the glass goes dark and the timer is paused; picking the
cube up lights the paused timer, which resumes when set down on its side.
Left past the inactivity timeout, the session closes and the cube then sleeps.
With deep sleep off the glass goes dark and the web app still answers.

*If not.* Note whether the glass ever woke by itself while lying face down (the
desk surface registering as a touch, which would wake a sleeping cube and put
it back to sleep three seconds later), and any `touch INT stuck low` line - on
that surface the cube should stay at screen off, not sleep.

---

## Part 3. Timing, power and the network

### 3.1 Time from a time server, and the zone offline

*Do.* Boot with the network up. Then restart the cube with the network off,
set the clock from a browser, and open the web app from a second browser whose
clock is five minutes out.

*Expect.* With the network, `[time] clock set by a time server` (this is the
SNTP callback batch C added after `configTzTime()`), and pages stop offering
the browser's clock. Offline, after a browser sets it, `[time] clock set from a
browser; NTP will correct it when reachable` ("corrected" for the second
browser) and the standby clock shows
local time; the second browser corrects it. When a clock arrives or steps
mid-session, `[time] clock arrived: open starts brought into line` (or "stepped").

*If not.* If the time-server line never appears, pages keep offering the
browser's clock: harmless, but note it. Note whether the clock survived the
soft restart, and how far it had drifted after a day without a time server
(the board has no 32 kHz crystal, so time kept through deep sleep runs on the
chip's internal RC oscillator).

### 3.1a Cairo, Jerusalem and Santiago

These three zones change their clocks at hours past 24 (Jerusalem's rule is
"the fourth Thursday of March plus 26 hours"). Espressif's newlib source reads
that hour with no range check, and the host tests model it, but which newlib
core 3.3.11's toolchain was built from is not stated anywhere, so check it on
the cube.

*Do.* On Settings, choose **UTC+2 · Jerusalem (IST/IDT)** and save; read the
standby clock against a phone set to Jerusalem time. Repeat with **UTC+2 ·
Cairo (EET/EEST)** and **UTC-4 · Santiago (summer UTC-3)**. Put your own zone
back afterwards.

*Expect.* The standby clock reads each place's local time now: UTC+2 for
Jerusalem and Cairo in winter, UTC-3 for Santiago in its summer. A zone newlib
refused would read UTC.

*Optional, for the change itself.* With offline mode on and the cube
restarted, set a laptop's clock to 26 March 2026, 23:58 UTC, open a page from
it, accept its clock, and with Jerusalem chosen watch the standby clock go
from 01:59 to 03:00 at 00:00 UTC. Then set the laptop's clock right again.

*If not.* Note the zone, what the cube read, and what the phone read.

### 3.2 The name

*Do.* Read the boot log for the cube's names, then open `http://pomocube.local/`
from a laptop, a phone (Android and iPhone if you have them), and the
extension.

*Expect.* `[network] this cube is POMO-CUBE-XXXX / pomocube.local (MAC …)` and
`[network] dashboard http://pomocube.local/`. That address opens the web app
on every device that resolves `.local` names; the setup network carries the
board's own four characters.

*If not.* Note which device failed to resolve the name.

### 3.3 Four networks, the order and the settled retry

Needs up to four networks you can switch on and off: the home router, a phone
hotspot, a second phone or a travel router, and one more if you have it. The
timings this checks are host-tested in `CoreLogic.h`; what only a board can
show is whether the driver gives the verdicts in time, and whether a verdict
from the network just let go leaks into the next stage.

*Do.*

1. Save two networks (home, and a phone hotspot as network 2). Switch home off.
   Later, while the cube is in back-off (2.4), pick it up, carry it across the
   room and set it down.
2. Save all four. With **Always try network 1 first** unticked, let the cube
   join network 3 (only network 3 switched on), then switch every network on
   and restart the cube.
3. Tick **Always try network 1 first** and restart again.
4. Switch off every network but network 4 and restart. Time the join from the
   first `[network] connecting to` line.
5. Change network 2's password on the router (or the hotspot) so the cube's
   copy is wrong, leave only network 2 and network 4 on, and restart.
6. With all four networks off, let the cube reach back-off and wait for one
   fifteen-minute retry with the radio on.

*Expect.*

1. The cube joins network 2 within about thirty seconds. In back-off, after
   setting it down: `[network] set down after moving: retrying now`.
2. After the restart the first `[network] connecting to` line names network 3,
   and the cube joins it without trying another. `[network] joined network 3`
   is logged once when it first joined, and not again on later reconnects to
   the same network. Device marks network 3 *joined now*.
3. The first line now names network 1, and the cube joins network 1.
4. Each absent network gives way to the next in a few seconds rather than
   fifteen (the "not found" verdict), and the cube joins network 4 well inside
   a minute. Note the gap between each `connecting to` line.
5. Network 2 is left on its refusal in a few seconds and network 4 joined; the
   menu does not say "No known network" at any point (a refusal is not
   "not found").
6. The radio stays on for the whole retry - about 75 seconds with four saved -
   and every network gets its `connecting to` line before it goes off.

*If not.* Note the order of the `connecting to` lines, the gaps between them,
which network the cube ended on, and whether any stage ended within a second
of starting (a stale verdict from the network before).

### 3.3a "No known network here"

*Do.* With the cube set up and on a saved network, carry it (on the cell)
somewhere none of its saved networks reaches, or switch all of them off. Watch
the standby face and the menu's **WiFi status** for the first minute and
through the ten-minute window. Then join the setup network from a phone, sign
in, and add the network there on Device.

*Expect.* Within about thirty seconds (a minute with four saved) the setup
network comes up and the standby face's row under the clock reads **No known
network here** in the muted colour; **WiFi status** reads *No known network*
above `POMO-CUBE-XXXX`, with no part of either cut off by the glass or the
ring. With one saved network switched off but a second network present with a
wrong password, neither line appears. Once the new network is saved and joined
both lines go, and the streak row comes back. When the window closes with
nobody joined, the line goes from standby and the entry reads *Retrying every
15m*.

*If not.* Note which line appeared or did not, the menu's reason line before
the window opened, and the log around `[network] connecting to`.

### 3.3d The setup network on its own

*Do.* With the cube on its saved network, change the router's password (or
save a wrong one for the cube) so the cube can no longer join. Wait for its
setup network and check whether a phone lists it, refreshing the phone's Wi-Fi
list every few seconds for a minute. Then open the menu, select **WiFi
status**, and tap the middle three times at a natural pace. Refresh the phone's
list again, join the setup network, sign in at `http://192.168.4.1/`, and stay
on the Device page for two minutes. Leave the setup network, wait a minute,
and rejoin it. Finally tap **WiFi status** once. Repeat the three taps from
offline mode, and from a cube on a working network.

*Expect.* The three taps never switch the radio off on the way: the entry goes
straight to *Setup network only* above `POMO-CUBE-XXXX`, the hint reads *Tap to
try now*, and the standby face reads **Setup network on**. The phone lists the
setup network within a few seconds and keeps it listed, and once joined it
stays joined with no drop while the Device page is open. The serial log shows
`setup network only, from the menu` and no `connecting to` line until the one
tap, which logs `recovery window restarted from the menu`. In an ordinary
recovery window (no three taps), joining the setup network logs `phone on the
setup network: saved networks paused`, and leaving it logs `saved networks
resumed`. From a cube that was on a network, the three taps leave it.

*If not.* Note whether the phone ever listed the setup network before and after
the three taps, any drop while joined, and the `[network]` lines from the log.

### 3.3e Why it is offline

*Do.* Save the right network name with a wrong password, and read **WiFi
status** and the Device page. Then restore the right password and carry the
cube to the far edge of the router's reach, where it joins only now and then.

*Expect.* A wrong WPA2 password reads *Password or signal* (a handshake that
timed out) or *Password refused*, whole, with the MAC under it. At the edge of
range, failures read *Password or signal* or *Network lost*, never *Password
refused*. Device says the same at more length.

*If not.* Note the reason shown and the disconnect reason number from the log.

### 3.3f About: help code and restart

*Do.* Open the menu, select **About** and tap the middle once. Scan the code
from a phone at a hand's width, in both appearances. Tap the glass. Start a
timer, open the menu, and tap **About** twice quickly.

*Expect.* One tap turns the whole glass paper, in both appearances, and shows
the code with *Scan for help* under it (*For help* under larger text), whole
inside the glass, at full backlight even with the brightness set low or at
night. An iPhone's Camera app reads it at 15 to 25 cm and opens the installer page with
*Help with a cube that is already set up* open. A tap puts the menu back on
About. Two taps show *Restarting*, and within a second the cube restarts; the
timer is in history as stopped, with its time up to the taps.

*If not.* Note the distance and appearance the code failed in, and the phone.

### 3.3g Device PIN: web app code

*Do.* With the cube on your home network and a phone on the same network, open
the menu, select **Device PIN** and tap the middle once. Scan the code from the
phone at a hand's width, in both appearances. Sign in with the PIN under the
code. Tap the glass. Turn offline mode on under **WiFi status**, then select
**Device PIN** again and tap the middle.

*Expect.* The entry shows the PIN, and the hint under it reads *Tap for QR code*. One tap shows the code with *PIN*
and the six digits under it, whole inside the glass, on a paper glass at full
backlight. An iPhone's Camera app reads it at 15 to 25 cm and opens the web app's sign-in page at the cube's address; the PIN
signs in. A tap puts the menu back on Device PIN. Offline, the PIN and hint
still show, and the tap turns the hint to *Not on a network* with the PIN still
above it.

*If not.* Note the distance, appearance and phone the code failed with, and the
address it opened.

### 3.3h Today: a side at a time

*Do.* With the clock set, two sides counted (one target met, one not) and a
third enabled with its target switched off, open the menu, select **Today**
and tap the middle until the day comes back. Then select another entry and
Today again.

*Expect.* The day first, with *Tap for each side*. Each tap shows the next
enabled side by name, with its time against its own target and *Target met*
or *Target not met yet*; the side without a target shows its time and *No
daily target*. The last side's hint reads *Tap for the day*, and the next tap
shows the day. Selecting Today again opens on the day.

*If not.* Note which side was skipped or shown out of turn, and its settings
on the Sides page.

### 3.3b The clock from the setup network (A15)

*Do.* Let the cell run flat (or unplug a cube with no cell) somewhere no saved
network reaches, so it boots with **SYNC REQUIRED**. When the setup network is
up, join it from a phone and open `http://192.168.4.1/` without signing in.
Then sign in and open Today. Later, take the cube home, let it reach a time
server, and open a page from a phone whose clock is set five minutes wrong.

*Expect.* The sign-in page reloads itself once and the glass shows the time
and date within a second or two; the log says `[time] clock set from a
browser`. Today shows the day's figures. At home the time server's answer
stands: the wrong phone's page does not move the clock, and the log has no
`corrected from a browser` line.

*If not.* Note whether the sign-in page reloaded, what the glass showed, and
whether the phone's captive window or its full browser was used.

### 3.3c "Can't open? See Help" (A17)

*Do.* With the cube online, open the menu and turn to **WiFi status**. Then
switch offline mode on and back, and take the cube out of range.

*Expect.* Online, the address is followed by *Can't open? See Help* in the
muted colour, inside the ring, with *Tap twice: offline* below it and the
Close pill clear of both. Offline, out of range or in back-off the line is
not drawn: the reason and the MAC take both rows as before.

*If not.* Note the state and photograph the glass.

### 3.4 The webhook

*Do.* Point Device > Automation at your listener. Change phase (start, pause,
resume, end). Stop the listener, change phase, start it again. Restart the
cube mid-session. Leave a timer untouched until "Still on?" asks.

*Expect.* One POST per phase change, and an unreachable address costs the glass
nothing (no stutter in the timer). After the outage, the current phase arrives
within 30 seconds of the listener coming back. After the restart, the phase is
posted once Wi-Fi is up. "Still on?" posts `asking`. Device > Automation shows
the last attempt, how long ago, and its result; **Send now** posts at once.
The log shows `[webhook] … -> status` for each.

*If not.* Note the listener's timestamps against the phase changes.

### 3.5 Remote control refusals

*Do.* With the control token from Device, send
`curl -X POST -d action=pause -d token=… http://pomocube.local/control`
(and `resume`, `end`) in each of these states: the menu open; "Still on?" on
the glass; the cube moving in your hand; a timer dimmed while paused, then
resume.

*Expect.* `202` only when the glass will carry it out. Otherwise `409` with a
`reason` and the message, for example `menu-open` with "The cube's menu is
open. Close it on the cube, then try again.", `asking` with "The cube is
asking a question on the glass. Answer it there.", and `moving` with "The cube
is moving. Set it down to carry on." Resume of a dimmed paused timer is
accepted and wakes it.

*If not.* Note the state, the verb, and the reply.

### 3.5a Remote start

*Do.* With the cube resting on side 1 at the clock, send
`curl -X POST -d action=start -d side=1 -d token=… http://pomocube.local/control`.
Then, in turn: send `side=2` with the cube still on side 1; send `side=1`
while the timer runs; pick the cube up and send `side=1` from your hand; switch
side 1 off on Sides and send it; end the timer from the glass and send `side=1`
from the Saved screen; and, on a cell near its cut-off and off charge, send it
once more.

*Expect.* The first `202` starts side 1 at once, with no three-second wait, and
a session opens. Then `409` with `other-face` and `"resting":1`;
`timer-running`; `moving` with `"resting":0`; `side-disabled`; `202` from the
Saved screen, which starts a new timer on side 1; and `battery-low`. A timer
started this way pauses when the cube is lifted, and setting the cube back on
side 1 resumes it - no "Start …?" offer appears.

*If not.* Note the state, the side sent, the reply, and what the glass showed.

### 3.6 The focus extension when the cube goes away

*Do.* With a session open and the extension's lock on, unplug the cube (USB
out and the cell unplugged).

*Expect.* On the first failed poll, a "Cube unreachable" notice saying whether
the lock is off or holding; the badge reads OFF. With no session open,
unplugging raises no notice.

*If not.* Note what the extension showed and how long it took.

### 3.6b The focus lock's allow and block modes (focus lock 0.6.0)

*Do.* In Chrome, load the extension unpacked, paste the focus link and keep
**Allow only these** with its starter groups. Save, select **Allow**, and start
a work timer on the cube. Open `docs.google.com`, `bbc.co.uk/news` and the
cube's own dashboard by its numeric address. Then switch to **Block only
these**, tick **News**, save, and open the same three plus `wikipedia.org`.
Finally, in Edge, repeat the allow-mode half.

*Expect.* Allow mode: Docs opens; BBC News lands on *Back to it.* naming
`www.bbc.co.uk`; the dashboard opens. Block mode: only BBC News is held back.
Ending the timer opens everything within about 30 seconds.

*If not.* Note which page went where, and any *Focus lock rules refused* line
in the extension's service worker console (`chrome://extensions`, **Inspect
views**).

### 3.6c Lists per side (focus lock 0.7.0)

*Do.* In Chrome, load the 0.7.0 folder over an installed 0.6.0. Then paste the
link, keep the shared list on **Allow only these** with its starter groups,
and on the **Side 2** tab choose **Its own list**, **Block only these**, with
**News** ticked. Save. Start side 1 on the cube and open `bbc.co.uk/news` and
`wikipedia.org`; turn the cube to side 2 and open both again. Then take a
break from the glass.

*Expect.* Updating opens the lock's settings with no link and the defaults:
nothing from 0.6.0 is kept. Side 1: Wikipedia opens and BBC News is held back
(the shared allow list). Side 2: only BBC News is held back. On the break,
both open; with **During a break** set to **The shared list**, side 1's result
holds through the break.

*If not.* Note the side and break the glass showed, the badge, and
`/focus.json`'s `side` at the time.

### 3.6d The focus lock in Firefox

*Do.* In Firefox 128 or later, load `focus-lock-firefox.zip` (unzipped) from
`about:debugging`, **This Firefox**, **Load Temporary Add-on**. Paste the
link and save, granting the host permission if asked (or in `about:addons`,
**Permissions**). Repeat 3.6b's allow-mode half and 3.6c's side 2 step, let a
Pomodoro finish, and unplug the cube with a session open.

*Expect.* The same results as Chrome; the Pomodoro complete and Cube
unreachable notices appear (silently, as Firefox draws them); the pause page
names the site. Lag after a timer starts stays under about a minute. Restart
Firefox: the temporary add-on is gone, as documented.

*If not.* Note any error in the add-on's console (`about:debugging`,
**Inspect**) and which step stopped.

### 3.6e The break badge

*Do.* In Chrome or Edge, and in Firefox, take a five-minute break on the cube.

*Expect.* The toolbar badge reads *5m* on the mint break colour with dark text,
counting down, and its tooltip says the break is on; it clears when the break
ends. In Firefox, note whether the text is dark (Firefox may draw its own text
colour).

*If not.* Note the badge text and colours in each browser.


### 3.6f The lock's look, Check now and the local network (focus lock 0.8.0)

*Do.* In Chrome, load the 0.8.1 folder over 0.7.0. Look at the toolbar button,
then select it. Open **Settings**, clear the link field, paste the link again
and select **Check now** without saving; then save. Start a work timer on the
cube, select the button again, and open `reddit.com`, the cube's web app by
`pomocube.local` and by its numeric address, and your router's page. On the
pause page, select **Open the cube's web app**. Switch the page to **Light**
and reload it. Repeat the Check now and the numeric-address steps in Firefox.

*Expect.* 0.7.0's link and lists are kept. The toolbar shows the lock's mark
with its shackle open; the popup shows the Now panel, **Check now**,
**Settings** and the web app button, and Settings opens in a tab, dark. Check
now asks for **Allow** once, then says *Connected* and what the cube is doing
before anything is saved, and *Save to start the lock with this link* while
the field differs from the saved link. With the timer running the shackle
shuts; Reddit lands on *Back to it.* with the lock's mark; the cube by either
address and the router page open; the pause page's button opens the web app.
The Now panel never says *Locked* while Reddit still opens: in 0.8.0 Chrome
refused the local-network rule and every site stayed open behind a Locked
badge. A refusal now reads *Not held* with a "!" badge.
Light survives the reload. In Firefox, Check now answers rather than reporting
no answer (the Firefox build no longer upgrades the cube's `http://` to
`https://`).

*If not.* Note which address was held back, the words Check now gave, and
any error in the extension's console.

### 3.7 No session, no timer; cancelling the count; the break side

*Do.* From standby, with no session open, turn the cube to each wall in turn
and knock the desk beside it. Then press **Start session**, and while the
glass counts *Starting in 3* tap it. Leave the cube where it is for ten
seconds, then lift it and set it back on the same side. Cancel again, and
within three seconds turn it to another wall; then wait and turn once more.
Finally turn it onto the break side.

*Expect.* From standby nothing starts and no `[session]` line appears. The tap
logs `[session] starting timer cancelled by tap` and the glass reads
*Cancelled*, *Not started*; left alone the same side never counts in again,
and once lifted and set down it does. A turn within three seconds of a cancel
starts nothing until the three seconds are up. The break side shows the break
selector at once, with no *Starting* count.

*If not.* Note which movement started what, and whether the tap on the count
was ever missed (the count repaints once a second).

### 3.7a A lifted timer, and a break from the pill, set back down

The rules are host-tested (`liftedRest()`, `onOwnFace()`, `breakOverHolds()`);
what is not known is whether a hand held still at reading angle stays outside
the set-down test on a built cube.

*Do.* Run a timer on side 1. Pick it up and hold it still at reading angle for
ten seconds, then set it back on side 1. Then let a short Pomodoro finish on
side 1, pick the cube up, press **Start break** in the hand, and set it back
down on side 1. Let that break run out with the cube left there, wait ten
seconds, then pick the cube up and set it down on side 1 again.

*Expect.* Held still, the timer stays on the paused screen (no "Start a
break?", no resume) until it is set down; on side 1 it resumes. The break runs
on side 1 and is not closed, and no side 1 countdown starts over it. Break over
stays on the glass with the cube resting on side 1; lifted and set down
again, side 1's countdown starts.

### 3.7b A finished screen in the hand (1.0.1)

The rule is geometry, host-tested on synthetic readings: on Saved, Pomodoro
complete, the break selector and Break over, a turn counts only with the face
within about 20 degrees of level (`SET_DOWN_MIN_ALIGNMENT`, 0.94, in
`CoreLogic.h`). Whether a hand at reading angle stays outside that, and
whether every face of a built cube on a desk stays inside it, is not known.

*Do.* Let a short Pomodoro finish. Pick the cube up and hold it to read,
glass tilted up towards you, for ten seconds; then tip it further until it is
nearly flat in your palm and hold that for ten seconds; then press **Start
break** in the hand. Repeat the finish and, holding the cube, turn your wrist
so another wall points at the floor, and hold that for ten seconds. Then set
the cube down square on another wall. Do the same from Break over, lifted off
the base.

*Expect.* In the hand at reading angle, and with a twisted wrist, the finished
screen stays on the glass, no `[session]` line starts another side, and Start
break starts the break. Set down square on another wall, that side's
countdown starts as before. Flat in the palm may count as set down; if it
does, setting it back on the side that finished returns to the finished screen
(`[state] returned to the finished screen`).

*If not.* Note which pose started a side, and if a face of the cube set down
on a desk does not start its side from a finished screen, which face. Those
decide whether 0.94 moves.

### 3.7a Travel quiet: a real commute (A49)

The rule is host-tested on synthetic movement; whether a bag on a body
actually reads as movement is not. The gyro threshold behind "moving" is
80 dps, and a bag on a lap or a seat may sit under it for long stretches.

*Do.* With **Stay dark while carried** on (the default) and no session open,
put the cube in a bag with the serial console on a laptop, or with the glass
facing a window you can see. Walk for two minutes, sit for a while, walk
again, then set the cube on a desk on a different side from the one it left
on. Repeat once with the Wi-Fi switched off at the router, so the cube is in
back-off. Separately, on one desk, pick the cube up for five seconds every
twenty seconds for five minutes.

*Expect.* About a minute into the walk: `[power] travelling: glass held dark`,
and the glass dark if it was lit. Nothing lights it, and no `[network] set
down after moving` while travelling, even
at stops. A minute after setting it down: `[power] rested a minute: travel
over`, then (in back-off) `[network] set down after moving: retrying now`. The
glass stays dark until touched, lifted or turned, and the side it was set down
on starts nothing. The desk fidget never logs `travelling`.

*If not.* Note how long into the walk the line came, or that it never did,
and the longest still stretches you can recall (sitting, a bus stop). Those
are what TRAVEL_GAP_MS and TRAVEL_REST_MS in `CoreLogic.h` are tuned from.

### 3.8 "Still on?", Keep and overtime

*Do.* Let a timer run untouched until "Still on?" asks; answer End once and
Yes once. Let a Pomodoro finish and stay in overtime; press Keep as soon as it
appears, and again deliberately a few seconds later.

*Expect.* "Still on?" shows "Last seen HH:MM" (or "End keeps H:MM:SS" without a
clock). End keeps time only up to the last sighting; Yes keeps everything. A
Keep in the first second after the pill changes job is ignored; a deliberate
Keep after that is not swallowed.

*If not.* Note the times on the glass and in History, and whether a deliberate
Keep was lost.

### 3.8a Quiet hours, insistent finish and reminders outside a session

*Do.* With the clock set, turn on **Quiet hours** from a minute ago to an hour
from now, let a short Pomodoro finish, and watch the glass for three minutes
without touching it. Turn quiet hours off and **Flash an unanswered finish every
minute from the first** on, and repeat. Then restart the cube with Wi-Fi off and no
browser open, so it has no valid clock, with quiet hours on over the current
hour, and repeat once more. Finally, end the
session, turn on **Remind me outside sessions too** with working hours around
now and only the screen break on at a 1-minute interval and a 20-second
**Show for**, and leave the cube on the standby clock until the glass goes dark.

*Expect.* In quiet hours: the opening bell on the backlight only, with no ground
swap, then the glass holds the
dim level with no breathing and no flash at two or three minutes. Insistent:
the first once-a-minute flash comes at about one minute, not two. With no clock,
quiet hours change nothing: the finish breathes and flashes as usual. Outside a
session: the screen break arrives about three and a half minutes after the
session ended (one minute plus its stagger, then each minute), lights a dim or
dark glass at full brightness for about 20 seconds, and the clock then dims or
goes dark again by itself. A turn onto an activity while it stands starts a
session. The serial log says `[life] Screen break after 1 min of working hours`.

*If not.* Note the clock time, the setting, and what the backlight did minute
by minute.

### 3.9 Heap with Wi-Fi up, and while serving `/help` (measurements M2, M3)

*Do.* Open Device and read the **Memory** card ("N KB block", "N KB free in
total"). Then load `/help` on a phone and on a desktop browser, and Settings
on both, and read Device again straight after each. Repeat on a cube that has
been running for a day.

*Expect.* Every page arrives complete, ending in its footer. The memory card
gives the largest block and the total with Wi-Fi up. There is no firmware
readout taken *during* a page; the block figure just after `/help` and whether
`/help` arrived whole are the measurement. For item 16, a TLS handshake wants
roughly 40 to 50 KB on the webhook task while pages stream (the review's
estimate, not measured), so the block figure with Wi-Fi up is the number that
decides it.

*If not.* A page that arrives as a bare footer timestamp, or cut short, is the
known silent failure: note which page, which browser, and the memory card just
before and after.

### 3.9a Optional: the HTTPS webhook spike (measurement M9)

Only if HTTPS for the webhook is being reconsidered: see "HTTPS for the
webhook" in [DEVELOPMENT.md](DEVELOPMENT.md).

*Do.* Flash the spike build and set the webhook to an `https://` address that
answers, for example a request-bin service. With the serial console open, turn
the cube to start and stop timers so that it posts, and while a post is in
flight load `/help` and then Settings on a phone. Repeat ten times.

*Expect.* Each post logs `[webhook] … -> 200 (largest block N before, M with
the connection open, free F, stack left S)`. Record the smallest M, and
whether every page arrived whole, ending in its footer.

*If not.* A failed handshake logs a negative status. Note it with M. A page cut
short while a post was in flight is the result that rules HTTPS out.

### 3.10 80 MHz idle and a day associated

*Do.* Leave the cube untouched until the log says `[power] cpu 160 -> 80 MHz`.
Then watch the timer, touch the glass, and load Settings and `/help`. Leave the
cube associated with modem sleep on for a day.

*Expect.* The timer still ticks once a second, the backlight does not flicker,
the first tap is not noticeably slower, and both pages arrive complete. After
a day it is still reachable, or it reconnects on its own.

*If not.* Note what you saw and, for the day, when it dropped and whether it
came back.

### 3.10a A hidden dashboard tab (measurement M11)

*Do.* Power the cube from the cell with a multimeter in series (or from a USB
power meter with the cell removed, so nothing is charging). Start a long
Pomodoro, wait for `[power] cpu 160 -> 80 MHz`, and read the average current
over two minutes with **no** browser tab open on the cube. Then open the
dashboard in a desktop browser, switch to another tab in the same window, wait
for the `[power]` line again, and read two minutes more. Repeat with the
dashboard tab visible, for comparison. Last, switch back to the hidden tab.

*Expect.* With the tab hidden the log falls back to 80 MHz within about twelve
seconds of switching away and stays there, and the current matches the no-tab
reading to within the meter's noise. With the tab visible it stays at 160 MHz
and draws more. On switching back, the face is dimmed and says "Catching up
with the cube." for no more than a moment, then shows the cube's own figure -
not the one it held when it was hidden.

*If not.* Note the three currents, whether the `[power]` line came back while
hidden, and the browser and version: a browser that reports a background tab
as visible keeps polling, which is a browser finding, not a firmware one.

### 3.11 The battery critical line and the 60 s hold (measurement M5)

The figures here rest on generic cell behaviour, not on Waveshare's
documentation (*unverified*). When feeding the battery connector from a bench
supply, unplug USB first: with USB in, the schematic's power path runs the cube
from USB, takes the supply off the load, and puts the 1 A charger across it.
The board has no protection IC, so on a real cell, whatever stops the
discharge below the firmware's line is the cell's own protection circuit;
use a protected cell.

*Do, on a bench supply.* Check the gauge at 4.10, 3.85, 3.70 and 3.45 V
against Device's volts reading and a multimeter. Then start a session at
3.60 V, step the supply to 3.40 V, and time from the step to the log line.
Step back above 3.45 V within 30 s once, to see that a brief dip does not
close the session.

*Do, on a real cell.* Run one full discharge with a session open. Note when
the battery line closes it, and the meter reading across the cell at that
moment. Then plug in.

*Expect.* `[battery] N mV: closing the session before the cell gives out`, no
sooner than 60 s after the reading reached 3450 mV (the filter adds its own
lag on top). A dip shorter than that closes nothing. Standby then says
"Session closed: battery" and "Charge to start"; turning the cube starts
nothing; both clear on charge, with `[battery] charge ended at N mV` when
unplugged later. The percentage converges rather than wanders.

*If not.* Note the meter voltage at the close, the time from step to close,
any `[battery] gauge stuck … ms; was … mV, resampling at … mV` lines (and the
reseed figure against the meter), and whether the cube browned out before the
line closed the session. A consistent offset at every bench step points at the
divider's tolerance rather than the ADC.

### 3.12 Charging while plugged in at full

The charging state is inferred from the voltage (`batteryChargeStep()`); the
rule for a full cell rests on generic cell behaviour (*unverified*).

*Do.* Charge the cube until Device reads 100 % and *charging*, then leave it
plugged in for two hours, checking Device every 15 minutes. Then unplug it
and watch Device and the serial log for ten minutes.

*Expect.* *Charging* the whole time it is plugged in. After unplugging,
`[battery] charge ended at N mV` within about five minutes.

*If not.* Note the mV reading at each check, when *charging* dropped while
plugged in, and the mV readings each minute after unplugging. The five-minute
window and the 4100 mV floor in `CoreLogic.h` are what to tune.

### 3.13 The diagnostic report across restarts, a crash and sleep

What the kept log survives, and the reset reason the chip gives for each kind
of restart, come from ESP-IDF's documentation for the S3 in general, not from
anything Waveshare publishes (*unverified* on this board). Two assumptions
matter most: that RTC slow memory keeps its contents through the RESET button
and a brownout, and that the RESET button reads as *power-on* rather than
*external reset pin*.

*Do.* Each step: open **Device → Diagnostic report → Copy report** afterwards
and paste it somewhere to compare.

1. Unplug USB and the cell, then power up. Read the report.
2. Restart from the cube's menu. Read the report.
3. Tap **RESET** on the board. Read the report.
4. With deep sleep on, let the cube sleep, then tap the glass to wake it. Read
   the report.
5. Cause a crash. A debug build is easiest: add `abort();` behind a temporary
   menu entry, flash it, and use it. Read the report.
6. Press **Clear crash records**. Read the report.
7. On a bench supply with USB unplugged, lower the voltage until the cube
   browns out, then raise it again. Read the report.

*Expect.*

1. *This start*: power-on or RESET button. The run before is empty.
2. *Restarted by the firmware*. The run before holds the earlier log, ending at
   the restart.
3. *Power-on or RESET button* (or *external reset pin*), and the run before
   still holds the earlier log.
4. No new start in the list. *Log since this start* carries on from before the
   sleep, and *Awake since* has not gone back to zero.
5. *Crash (panic)*, one more crash in the counts, a **Crash dump** section with
   a reason, a task, a PC and a backtrace marked *(this firmware)*, and the log
   from before the crash under *Log kept from the last crash*. The backtrace
   decodes to the `abort()` call with `addr2line` (see DEVELOPMENT.md,
   **Diagnostics and bug reports**).
6. *No start history stored yet* until the next start, *None stored* for the
   dump, *None kept* for the log. Settings and history untouched.
7. *Supply voltage dropped (brownout)*, counted as a power fault, with the log
   from before it kept.

In every report, no Wi-Fi network name, setup network name, MAC address or IP
address, and no activity name.

*If not.* Note which step, and the reset reason the report gave. If the run
before is empty after step 3 or 7, RTC memory did not survive that reset on
this board: the LittleFS copy still covers crashes, and DEVELOPMENT.md and the
user guide need to say the RESET button clears the log. If step 3 reads
*external reset pin*, nothing breaks, but `resetCauseText()` in `CoreLogic.h`
should stop claiming the button for *power-on*.

### 3.14 The board check on the right board, and on another

*Do.* Boot this board and read the serial log and the report. If you have
another ESP32-S3 board, or the Waveshare ESP32-S3-LCD-1.28 without touch,
install Pomocube on it from the installer and read **Logs & Console** after
**Reset Device**. If you have a board with a plain ESP32 or an ESP32-C3, try
installing on it too.

*Expect.* This board: `[board] ok: matches the Waveshare
ESP32-S3-Touch-LCD-1.28`, and the report's touch controller line gives ID bytes
(the CST816S reports chip 0xB5 in the commonly published register map, which
this project has not checked against a datasheet: note what this board gives).
Another S3 board: a `[board] WARNING` line at boot, repeated every fifteen
seconds on the console, and **Unknown board** on the glass if it lights. The
version without touch: a warning naming the touch controller. A plain ESP32 or
C3: the installer stops with *Your ESP32 board is not supported* (or that
chip's name) before writing.

*If not.* Note the board, the `[hardware]` and `[board]` lines, and whether the
glass lit.

---

## Part 4. The glass

### 4.1 Calibration, colour and rotation

*Do.* Mount the board with its USB-C edge towards side 3, as
`USER_GUIDE.md` (Mounting the board) tells owners to. Run the face calibration
in the web app and check the result; look at the glass on all four walls;
check colours against the web app. Then choose **Skip and use the standard
layout** from **Sides** and rest the cube on each numeral in turn, and once
screen-down.

*Expect.* Each numeral starts its own activity on the standard layout, side 5
opens the break selector, and screen-down pauses rather than opening it. (The
standard layout before this release was a quarter turn and a mirror out: it
swapped 1 with 2 and 3 with 4, and took screen-down for the base.) The summary reads `1 left`, `2 above`, `3 right`, `4 below`,
`5 base` against the printed inserts. The mirrored calibration screen shows
the same numeral as the browser; with the phone put down, each side is captured
about a second and a half after the cube settles on it, the rim filling round
the glass's edge, and the page moves to the next side by itself. Turning the
cube mid-hold restarts the rim; the face just captured, still down, reads
*Already captured*. Nothing is clipped by the bezel. Text is upright on every wall. Colours match
(no red and blue swapped), and touches land where the finger is, including
near the rim.

*If not.* Note the side, the screen, and a photo if you can. If the summary
disagrees with the printed inserts in that mounting, check first that the
USB-C edge really faces side 3; if it does, record which sides disagree and
how (see `defaultSideAxis()` in `CoreLogic.h`), so the mounting note and the
standard layout can be corrected together.

### 4.1a Wake from dim and from off shows true black

*Do.* On the cell, with the serial log open, leave the cube on the idle
clock until it dims and then tap it. Then leave it until the screen goes fully
dark (screen off) and tap it. Repeat the wake from off five times, and once more
with the dark appearance chosen so the whole ground is ink. Then do one wake
from off on USB. Last, with the dark appearance still chosen, put the cube
into deep sleep with **Sleep now** and tap it awake three times, on the cell.

*Expect.* Every wake shows the same near-black as a face that has never
slept: no red-purple or other tint on the dark areas, from dim or from off,
on the cell or on USB. Screen off no longer puts the panel to sleep, so going
dark logs no `[panel] <ms> SLPIN` and a wake from off logs no `SLPOUT` or
`frame re-sent` - like a wake from dim, it logs none of the panel lines and
the glass fades straight up. A wake from deep sleep
stays dark until the boot page appears whole - never a lit black screen
first - and logs `[panel] <ms> init done (touch wake)`,
`[panel] <ms> first face sent` and `[panel] <ms> backlight may rise`, in that
order.

*If not.* Note whether it was from dim, off or deep sleep, whether on the
cell or USB, how long the tint lasted, and whether it cleared by itself or
only when the face changed. Paste the `[boot]`, `[panel]` and `[power]` lines
around the wake. See `HARDWARE_NOTES.md` (Waking the panel) for the
fallbacks.

### 4.2 The completion face: cycle dots and "Complete" (measurement M4)

*Do.* With long breaks on, finish a Pomodoro and look at the completion face
from your seat, then up close.

*Expect.* The cycle dots sit in the eyebrow's row above "Complete". By the
code, the dots end at row 63 and "Complete" starts at row 68, a 5 px gap.
Filled and outlined dots are told apart at a glance, and the dots do not read
as touching the title. The backlight bell at the finish, its slow breath, and
the flashes after two minutes are visible from a monitor's distance.

*If not.* Note whether the gap looks too tight or too loose and, if you can,
by how much (a close photo helps). Note whether the bell or flashes went
unnoticed.

*Then.* Let a break run out and watch the Break over screen from your seat
without reading it. It should flash twice, slowly - each lit for about a
second and a quarter - where the Pomodoro flashed ten times quickly, and the
difference should be clear from the corner of an eye. If the two looked alike,
note it: the slow beat is `COMPLETION_SWELL_MS` in `CoreTimer.h`.

### 4.2a The finish flood

*Do.* Set a side to a one-minute Pomodoro, let it finish, and watch from your
seat, then from across the room, then with the cube at the edge of your vision
while looking at a monitor. Let the following break run out the same way.
Then let a finish ring and, during the five seconds, tap the glass once.

*Expect.* Pomodoro complete: for five seconds the completion face alternates
between its ink ground and paper, twice a second, ten light flashes in all,
each crisp rather than smeared. The ring keeps its colour and the words stay
put and readable on both grounds (ink text on the paper beats). Break over:
two slow flashes of about a second and a quarter each, its paper face swinging
to ink in the light appearance and its ink face to paper in the dark one. Neither dips to black between
beats (the ground dip is held off). The tap stops the flashing at once and
shows the choices. The once-a-minute ring after two minutes floods the same
way. In quiet hours, no flood at all. Nothing flickers or tears mid-flash.

*If not.* Note whether a flash was missed or doubled, any word or dot that
vanished on either ground, any tearing, and whether the flashing felt too strong for
the room - the rate is `COMPLETION_PULSE_MS` and the bell length
`COMPLETION_BELL_MS` in `CoreTimer.h`.

### 4.3 The new rows and pills

*Do.* Look at: "Still on?" and its "Last seen" line (13 px text); the
completion face with **+5** and **Keep +Nm** side by side; a gentle-start
completion with **+10 minutes**; the break selector with *Long break* owed;
the menu's **Close** pill.

*Expect.* Every line fits inside the round glass. Tapping Close closes the
menu rather than counting as a press on the middle.

*If not.* Note the screen and what was clipped or mis-tapped.

### 4.3a Touch targets (A6)

*Do.* On standby, press just above and just below **Start session**, about a
fingertip's width from its edge. In the menu, press **Close** from above,
towards the ring, and press the entry's name below it. On a paused timer, tap
empty space a little above and below **End**. If you can, have someone with a
less steady hand try the same.

*Expect.* The near misses on Start session and Close still press them. The
entry's name below Close presses the middle, not Close. On the paused timer,
empty space does nothing, a press on Resume resumes and only a press close to
End ends.

*If not.* Note which press went where. The targets are 68 px (9 mm) on each
axis, the menu's Close about 50 px tall.

### 4.3c Larger text and the moved rows (A38, A52)

*Do.* With **Larger text on the glass** off, start a timer and look at the
running face, then pause it, then set it down on another side to see the
hand-over count (*Writing in 3*). Turn **Larger text** on in Settings and,
without restarting, look at the same three faces, then at: standby, with and
without a timer behind it; **Ready to start?** and **End this session?**;
"Still on?"; a completed Pomodoro, with and without **Keep +Nm**; the break
selector and its Custom page; the menu on **End session**, **Battery** and
**Today**.

*Expect.* The glass repaints within a second of saving, with no restart. On
the running face the kind, *Tap to pause* and *hold for menu* (standard size)
sit clear of the ring with visible glass between the last line and the band;
the hand-over count sits clear of the digits. Under larger text every note and
button label is visibly larger except **Resume** on a paused timer and
**Keep +Nm** on the finished face; *hold for menu* and the standby figure
above the clock are gone; nothing is cut at the rim. In the menu, one tap on
**Sleep now** or **End session** replaces the value with *Tap again ...*, and a
second tap acts.

*If not.* Note the screen, the size, and what was clipped, crowded or missing.

### 4.3c2 Larger text on the rows that moved in 1.1.0

*Do.* With **Larger text** on: set the resume window to 7 minutes, start a
timer, pause it, lift the cube for longer than that and set it back on the
same side. Run **Calibrate sides** and stop on each side in turn. Open the menu
on **WiFi status** while joined, with the cube's address showing, and on
**Battery** while it is not charging. Look at standby while the battery is low
and after a session was closed by the battery, and at **Ready to start?**,
**End this session?** and the hold-to-sleep screen. Then turn **Larger text**
off and look at **End this session?** once more.

*Expect.* The away line reads *Away 7 min* (*Away over 7 min* at the standard
size) and sits inside the ring. Calibration names each side briefly - *on your
left*, *above the glass* - and nothing runs off the glass. The address and the
battery estimate are whole, in the smaller face where they would not fit the
larger one. No two lines touch anywhere, and *will be saved* sits clear of the
question at the standard size.

*If not.* Note the screen, the size, and the line that was cut or crowded.

### 4.3d Touch targets under larger text

*Do.* With **Larger text** on, repeat 4.3a. Then press each re-sized pill near
its new ends: **Start** on standby; **Cancel** and **Start** on the start
question, **Cancel** and **End** on the end question, from the outside edge of
each; **Start** and **End** on the hand-over face under *Only when I press
Start*, and a tap anywhere on a turn's count; **Resume** and
**End** on a paused timer; **Start break** and **+5 minutes** on a finished
Pomodoro; **Custom** and the Custom page's **Back**; the menu's **Close**;
**End session** on the moving face; **Continue** and **Back** during setup, if
you can spare a factory reset.

*Expect.* Each press lands on the pill that was drawn under the finger: the
targets come from what was painted, so a wider pill answers across its whole
width, and the press shows its pressed look before the lift. Neither question
pair can be pressed by a touch outside the glass's edge. Turning the setting
off returns every pill to its old rectangle and its old target.

*If not.* Note the pill, where you pressed, and what answered instead.

### 4.3e The battery mark and the Battery entry (A50)

*Do.* Run the cube on battery until it reads 20% on the Device page, then on
to 19%, watching standby. Plug it in at 19% and unplug it. Open the menu's
**Battery** entry at each step, and once soon after unplugging.

*Expect.* At 20% standby shows no battery mark and a running timer reads
*Battery low*. At 19% a small red battery appears beside the connection mark at
the top, the two centred together, on the bright and the dim face; it leaves
within a minute or two of plugging in. **Battery** reads *About N hours / 19%*
(or *minutes*, or *Under 10 minutes*) with an estimate, *19% / Charging* on
charge, and *N% / Estimating* while there is none.

*If not.* Note the percentage on the Device page when the mark came or went,
and what the menu said.

### 4.3b Setup and the side colours

*Do.* Run first-time setup on a phone (factory reset first, if you can spare
the cube's data). Look at the welcome animation on the sign-in page, the time zone list, the
Pomodoro-or-timer step and the reminder switches. Afterwards open the
dashboard on a default cube.

*Expect.* The animations play and stay inside their frames on a phone. The
zone list offers your offset, including part-hour ones, and preselects it.
Reminders arrive as set on their switches. Side 1 is apricot and the break is
mint, on the glass and in the browser alike.

*If not.* Note the step and what was wrong.

### 4.3b2 The whole wizard on a phone (B12)

*Set up.* A cube installed with **Erase device** ticked, and a phone whose
language writes the clock differently from the cube's factory (24-hour, day
first, Monday): an English (United States) phone is the clearest, since it
should change all three. A second run with a phone in English (United Kingdom)
or German, which should change none, is worth the ten minutes.

*Do.* Join the setup network from the phone and go through all five steps
without a laptop (skip the practice here, which finishes setup; 4.6d covers it). On step 1, read the
**Time and date** card - time zone, **Clock**, **Dates** and **Weeks start on**, each named in words -
before opening it, then save with your Wi-Fi. On step 2,
answer **Count up until I stop**, **Yes, keep it bright** and **Longest
battery**, and switch one reminder on. On step 3, check every side card, then
switch side 1 back to **Pomodoro**. Press **Back** from step 3 to step 2 and
look at the first question, then go forward again. Skip the practice to finish, rejoin home Wi-Fi
and open the cube's address. Afterwards rest side 2 and leave it untouched for
a minute; open **Settings** and **Sides**.

*Expect.* Step 1 shows *12-hour*, *Month first* and *Sunday* on the US phone,
with a line saying they came from the browser's language; nothing changes on
the UK or German phone. On step 2 the Pomodoro question has no answer chosen
on a fresh cube, and **Save and continue** will not go on until it has one.
On step 3 every card's Pomodoro switch is off and its minutes hidden. Back on
step 2, the first question is unanswered again, since the sides now mix;
answering **Some of each** and going forward keeps side 1 a Pomodoro and the
rest counting up. The standby clock and the dashboard use the 12-hour clock and
month-first dates from the first minute. Side 2's timer counts up and, after
20 seconds untouched, stays at full brightness rather than fading. Settings
shows **Longest battery**, *Stays at full brightness* and the reminder as set;
the Screen and battery rows say what the timer looks like before what it costs.
No step's page drops the phone off the setup network except, at most, the
Wi-Fi check on step 1, which says how to come back.

*If not.* Note the step, the phone and its language, and what was wrong.

### 4.3c The 12-hour clock and month-first dates (A39, A40)

*Do.* In **Settings → Appearance** choose **12-hour**, **Month first** and
**Sunday**, and save. Look at the standby clock between 12:00 and 12:59 in the
afternoon if you can (the widest time), and again after one o'clock; drag the
standby face sideways to the face view and on to both marks views; leave a timer with no end untouched
until "Still on?" asks; on a cube whose storage has trimmed, open the menu's
storage entry. Then open the dashboard, History (weekly) and Help.

*Expect.* The digits stay the large clock face and *pm* sits small beside them
on the same baseline, the pair centred, nothing near the rim. The date reads
*WED SEP 30* order. "Last seen" says *1:05 pm* style; the menu says *from
Sep 30*. The weekly chart's labels are month first and its weeks start on a
Sunday; the dashboard's tile reads *This week*. Help's standby and battery
pictures show the 12-hour clock. Switch back to 24-hour and the glass changes
within a second.

*If not.* Note the screen, the time shown and what was clipped or out of order.

### 4.4 Readable across a desk

*Do.* At arm's length and across the desk, in office light and in daylight,
look at: the standby status mark online (filled dot) and offline (open ring);
a running name with *Larger text* on; the timer at each *timer level*, and the
dim level (30/255 on Balanced); the pastel side colours.

*Expect.* Each is readable from where you sit, and the online and offline
marks are told apart.

*If not.* Note which, in which light, and the brightness you had to raise it
to. The timer levels have a finer check of their own, at three distances and
on two presets, in 5.8.

### 4.5 Swipes and the rim

*Do.* Many times each: the downward swipe from the top rim (clock glance), the
upward pull from the bottom rim (end session), including a pull that starts at
the very bottom row. Use a firm swipe on a cube resting on the desk.

*Expect.* Each is recognised, the two are not mistaken for each other, and a
firm swipe does not trip the movement test and pause the timer.

*If not.* Note how many of how many were recognised, which was mistaken for
which, and whether the timer went to moving or paused.

### 4.5n A knock is not a lift, on the timer or on Pip

*Do.* Start a Pomodoro and swipe to Pip. Nudge the cube once with a finger
so it rocks but stays on its side; knock the desk beside it; tap Pip firmly
several times; double tap home to the timer and back again; swipe back and
forth between Pip and the timer. Then, on Pip, give the cube three quick
nudges within two seconds; then pick it up and set it back; then tip it
about 60 degrees and hold it still.

*Expect.* The single nudge, the knock, the taps, the double taps and the
swipes never pause the timer: no surprised Pip, no paused card, the view
stays where it was and the countdown keeps going. The three quick nudges, the
pick-up and the held tip each pause it at once, with the surprised Pip and
*Set it back to resume*; setting it back resumes it on the view it left.

*If not.* Note which handling paused when it should not have, or which lift
was missed, and the `[state]` lines the serial monitor printed.

### 4.5d The slide and the menu deal (measurement M12)

*Do.* With the serial monitor open, on a running Pomodoro: drag slowly across
the middle about a fingertip and a half, then let go. Drag a short way and let
go. Do the same from the top rim and from the bottom rim. Flick each one. Then
on standby, drag across. Last, hold to open the menu.

*Expect.* Each slow drag moves the picture with the finger and carries on to
the other view once let go past halfway; a short drag slides back and changes
nothing. On the timer, the ring and the activity's name do not move while the
face slides inside the ring. Flicks slide all the way without hesitation. Each
slide prints `[slide] N frames, U us each`: record U for each kind - under
about 40 000 us reads as smooth; over 60 000 reads as stepped. The menu's
segments appear clockwise from the top in under a fifth of a second.

*If not.* Note which slide stuttered, tore or left marks behind, the frame time
it printed, and whether a short drag ever went through or a long one ever
fell back.
### 4.5m The swing onto a new wall (measurement M13)

*Do.* With the serial monitor open, start a timer on side 1 and roll the cube
onto side 2, then on round 3, 4 and back to 1, pausing on each until the
new side's count appears. Roll it back the other way. Then roll from 1 straight
over to 3 in one quick movement. Last, let the screen go off, turn the cube
and wake it.

*Expect.* On each wall the picture starts at the angle the cube left it at -
no jump first - and swings upright in about a quarter of a second, turning the
opposite way to the roll; the quick roll over two walls swings half a turn,
smoothly. Type is a little rough while it moves and sharp once it lands. No
streaks or stale pixels are left at the rim. Each swing prints `[swing] N
frames, U us each`: record U - under about 20 000 us is the frame rate the
swing was written for. Woken after a turn in the dark, the screen is simply
upright, with no swing. Touches straight after a swing land where the finger is.

*If not.* Note the walls, which way the picture turned, the frame time, and
whether it ever started from the wrong angle - half a turn out on two walls
would be a sign error, and is worth a photo.

### 4.5e The four views and the marks

*Do.* On a running Pomodoro, drag left across the middle three times, then once
more; drag right the other way round; double tap from the face, then from a
marks view. On each marks view drag up and down from the middle several times,
including past both ends, and then swipe down from the top rim and up from the
bottom rim. Repeat the sideways drags on standby, and tap a marks view there.
On a cube with marks earned but never viewed, restart it before opening a marks
view; then open one, restart again, and look at the dots. Browse a ladder with
the glass dimming towards its timeout, and with a reminder due.

*Expect.* The timer, the face, the hour marks and the Pomodoro marks in that
order, coming back round to the timer; the filled dot follows, and the dots do
not move between views. A double tap goes timer to face, and from a marks view
straight to the timer. An upright drag in the middle moves one mark and never
turns the view, and a drag past either end does nothing; the rim swipes still
open the clock and raise *End this session?*. On standby a tap on a marks view
brings the clock back. The art is clean against the ink - no speckle in the
dark corners, no colour cast across the rest of the glass after many marks have
been browsed (the colour table, DESIGN.md §10) - and the next mark is a dim
shape with a line of what is left. A mark not yet seen lights its dot in
apricot on every view, survives the first restart, goes out once its view is
opened and stays out after the second. The ring keeps moving on a marks view.

*If not.* Note the view, the gesture, what happened instead, and whether a
drag up or down was ever taken as a rim swipe or as a view change.

### 4.5f The earned-mark line

*Do.* With history close below a mark (9 h 55 min tracked, or 24 completed
Pomodoros - a test history or a short Pomodoro length gets there), finish a
Pomodoro that crosses it; then end a counting timer
that crosses an hour mark, in both appearances and in both text sizes. Press
Keep on a Pomodoro complete that is a minute short of an hour mark. Separately,
restart the cube and finish a timer that crosses a mark before standby has
ever been shown.

*Expect.* *New mark* under the pills on Pomodoro complete, in apricot, and
under *or tap to go again* on Saved - apricot on ink, the text colour on paper;
under larger text, in the larger face in place of that line. A record that
crosses both ladders reads *New marks* (*New mark* on Pomodoro complete under
larger text). The Keep adds the line when it crosses. The dot lights as the
line appears. After a restart with no scan yet, no false line - a cube with
earned marks must never announce them again as new.

*If not.* Note the screen, the appearance, the text size and the counts in
`summary.json` before and after.

### 4.5g The marks on the web

*Do.* On a cube with marks on both ladders, open Today and History in a
desktop browser and on a phone, in both appearances; reload each twice with the
browser's network panel open. Exclude, from History, a timer that a mark
depended on, and reload. Open `/marks.svg?v=` with the key from a page's
source, signed out.

*Expect.* On History, both ladders: earned marks in colour with their dates,
the next dimmed with the distance left, later marks fainter with their names
and thresholds, counts from 1,000 written with a comma - the same marks and the
same next mark the glass shows. On Today, the two next
marks in rings, and the ring's share matching the distance. The sprite is
fetched once, gzipped (about 45 KB on the wire), and served from the cache on
every later load with no request to the cube; signed out it still loads. After
the exclusion, that mark is back as the next on both pages and on the glass.
Pages load in about the time they did before the marks; note the time if not.

*If not.* Note the page, the browser, what was drawn, the response headers for
`/marks.svg`, and whether the cube's serial log shows a restart.

### 4.5a The menu over a moving cube, and reminder length

*Do.* Open the menu over a running timer, pick the cube up and set it down on
the same side, then close the menu. Separately, raise each life-support
reminder.

*Expect.* The menu stays while the cube moves, the timer reads paused behind
it, and closing the menu on the same side resumes it. Each reminder stands
about ten seconds (the screen break for its own **Show for**), and *Screen break* and *Hydration break* draw on two rows,
uncut, clear of the icon.

*If not.* Note whether the menu closed, whether the timer resumed, and which
reminder was cut or overlapped its icon.

### 4.5b The boot reveal

*Do.* Restart the cube (Device, Restart cube, or unplug and replug with the battery
off) in a dim room, at the shipped brightness and again at the lowest preset.
Watch the glass from the moment it is powered.

*Expect.* The glass stays dark, then the brand mark page rises out of black
over about a second and a half: no flash of noise or of a black but lit panel
first, no visible steps at the dark end, and no jump at the end where it meets
the ordinary level. A set-up cube then stands on the lit page for about a
second before the clock.

*If not.* Note whether the start looked stepped or late (the backlight driver
not following small duties - see `HARDWARE_NOTES.md`), whether the end jumped,
and at which brightness.

### 4.5c The ground dip

*Do.* At the shipped brightness in an ordinary room, press **Start session**
and **Start** so the paper standby face hands over to the ink timer; finish or
end it to come back. Open the menu over a running timer and close it. Repeat
at the brightest preset, at the lowest, and with the timer dimmed (untouched
for a minute). Then once with the dark appearance.

*Expect.* Each paper-to-ink cut, and each one back, arrives under a short dip
of the light - the new screen comes up out of slightly darker over about a
fifth of a second, and the scan of the new frame down the glass is no longer
seen. It never goes brighter than the level before it and never reads as the
screen going off. A dimmed timer and the dark appearance's ink-to-ink cuts do
not dip at all.

*If not.* Note which cut flickered, flashed brighter, or looked like a
blackout, and at which brightness. The floor is `GROUND_DIP_FLOOR_LIGHTNESS`
and the length `GROUND_DIP_MS` in `CoreLogic.h`.

### 4.5h The dimmed timer

*Do.* Start a Pomodoro and leave it untouched until it dims (a minute on
*Balanced*). Read it from your seat and from across the desk. Then tap the
middle of the dimmed glass once, and wait for it to dim again. Then start an
open timer and let that dim too.

*Expect.* Dimmed, the glass shows the same full timer face as before it dimmed
- the seconds still counting, the ring, the kind, *Tap to pause*, *hold for
menu* and the dots - only in less light. The tap brings it back to full
brightness and does not pause the timer; a second tap then pauses it as usual.
The open timer behaves the same way.

*If not.* Note whether the face changed when it dimmed and whether the tap
paused the timer. The rule is `timerTouchWakesFirst()` in `CoreLogic.h`.

### 4.5j The grabbers and the rim bounce

*Do.* On a cube whose rim lessons are not yet learned (a fresh setup, or
compare with a friend's), start a timer and watch the glass for the first few
seconds after it starts counting. Let it dim, then tap to wake it. Pull down
for the clock and tap back. Then touch the glass in the middle of a bounce.
Finally use each pull twice and start a new timer.

*Expect.* A short bar sits in the top and bottom band of the running and
tap-paused faces, clear of the ring and the view dots, dimmed or not. About a second after
the timer starts, the face dips a little to show a line of the clock, lifts a
little to show a line of the end question, and does both again, then stands
still; the count never pauses. Waking from dim within two minutes does not
bounce again. A touch mid-bounce lands it at once. Once both pulls are
learned no bounce plays, and the bars stay.

*If not.* Note whether the bounce read as a fault (a flicker or a jump) rather
than a hint, and whether the bars looked like buttons. The depth and timing are
`PEEK_HINT_*` in `CoreLogic.h`; the bars are `T_GRABBER_*` in `Theme.h`.

### 4.5j2 The way back from a pull, and a knock on a paused timer

*Do.* With a timer running, pull down for the clock. Push up from the bar at
the foot of the clock, slowly, letting go before halfway; then push it all the
way. Pull up for *End this session?*, then pull down from the bar at its top,
the same two ways. Then tap a running timer to pause it, knock the desk beside
the cube a few times, firmly enough to shake it, and tap empty glass away from
both pills.

*Expect.* The clock carries one bar at the bottom, below the timer's chip,
and *End this session?* one bar at the top, with clear glass under the
question before the line saying what will be saved. A short push or pull slides
back; a full one slides the timer back in, still counting, and the question
pulled down saves nothing. The paused timer stays paused through the knocks and
the tap on empty glass; only **Resume** starts it again.

*If not.* Note whether a knock still resumed it (and whether the glass showed
a press), or whether a pull back did nothing. The rows are
`T_GRABBER_TOP_Y` and `T_GRABBER_GLANCE_Y` in `Theme.h`.

### 4.5k Short look, then long look

*Do.* Let a short countdown finish with the cube resting and untouched. Read
the glass from a couple of metres away. Then pick the cube up. Repeat, but tap
the glass instead of lifting it - tap where the Start break pill will appear.
Repeat once more, touching the glass and keeping the finger down while lifting
the cube, then lift the finger over where Start break appears.

*Expect.* The finish shows "Complete", the activity's name in its colour and
"Tap or lift for choices", with no pills, and the bell rings as before. Lifting
the cube brings the pills up at once. A tap does the same and nothing else: no
break starts, even when the tap was over Start break. The finger held through
the lift starts nothing either. Turning the cube to another activity from the
short look still starts that activity.

*If not.* Note whether an ordinary lift failed to open it (the threshold is the
movement one, gyro above 80 dps), or whether a knock on the desk opened it
unasked. The rows are in `renderCompletion()`; the rules are
`completionShowsChoices()` and `pressPredates()` in `CoreLogic.h`.

### 4.5l The lit reminder icons

*Do.* With reminders switched on, raise each of the four over a running timer
(a short interval on each is quickest), in a lit room and again with the glass
dimmed. Give the manual reminder a pale colour and a dark one in Settings and
raise it after each. Then open Settings, the setup wizard's reminder step and
`/help` on a phone.

*Expect.* Each icon reads as a lit form from across a desk at every step of the
pulse: the figure, the drop, the eye and the bell, shaded in their reminder's
colour, their lit side near white. No dark or bright fringe round any icon at
any step, the pulse visible through the eye's pupil, and the manual bell's
shadows following each colour picked. The three pages show the same drawings
in the same colours as the glass. Then browse every mark and every screen once
more: nothing elsewhere has lost colour fidelity (the icons spend about sixty
of the indexed canvas's 256 slots).

*If not.* Note which icon, which pulse step, and whether the fault is the edge,
the shading or a colour elsewhere on the device.

### 4.6 The dashboard updates in place

*Do.* Scroll down the dashboard, then pause a timer on the cube; later, let a
Pomodoro complete.

*Expect.* The top, the strip and the figures update without the page
reloading, and the scroll position is kept.

*If not.* Note whether the page reloaded or jumped.

### 4.6a Lessons on the glass retire, and stay retired

*Do.* On a cube fresh from setup: look at standby; turn a side down and lift
it inside the settle; turn it down again and let it run; lift it and set it
back, twice; end the session from the Saved screen, twice; pull down and push
up twice each. Then restart the cube, and separately let it deep-sleep and
wake it.

*Expect.* The settle count always says *Tap to cancel*; a
lifted timer says *Set it back to resume* until it has been set back twice;
Saved and Break over alternate *Session still open* every four seconds until
two sessions are ended; the swipe hints go after two uses each. None comes
back after the restart or the wake.

*If not.* Note which line, and whether it returned after a restart or a wake.

### 4.6b The session summary on every way out

*Do.* Run a short session with a pause in it and end it four ways: the menu's
End session, the swipe up, the sleep hold (with sleep turned on), and
`POST /control` end. Then let one close on the inactivity timeout. On one of
the summaries, turn the cube to another side within the 15 seconds; on
another, tap it.

*Expect.* Each manual end shows *Session ended*, the focused figure and *in a
… session* larger than it by the pause, then the clock after 15 seconds; a tap
brings the clock at once and starts nothing; a turn starts a session. The
sleep hold sleeps rather than waiting on the card. The timeout goes straight
to the clock. The figure matches the dashboard's session row.

*If not.* Note the route, the figures shown and the history's.

### 4.6c The glass previews setup's choices

*Do.* In first-time setup, on step 2 pick *Count down*, then *Count up*, then
*Some of each*. On step 3, type a long name into side 2, switch its Pomodoro
off and on, and change its work minutes. Then stop touching the page for a
minute, tap the glass, and go back to step 2. Switch the stretch reminder on,
then off and on three times quickly, then the hydration reminder on.
Throughout, watch the glass between steps: on step 1 with a real password, and
on each step after it.

*Expect.* Each choice appears on the glass within a second: side 1 filling
for a countdown, an orbiting pip counting up for a count-up; side 2 in its own
colour with the name as typed, switching between the two as the switch moves.
*Preview* under the kind. The preview stays after a minute untouched; the tap
brings the PIN page back. Switching a reminder on shows it once, in its colour
with its icon and name, for about two and a half seconds; the quick run shows
one pulse, and switching off shows nothing. Between previews the PIN page
names the browser's step (*Step 2 of 5*, *How it works*), and on step 1 it
reads *Trying your Wi-Fi* with the network's name while the password is
checked, then *Wi-Fi joined*. The page stays responsive while the soft-AP
serves it.

*If not.* Note the step, the change, and how long the glass took.

### 4.6d Setup's practice session

*Set up.* A cube in first-time setup with calibration done, the phone on
step 5.

*Do.* With the phone on the desk, follow the glass: press **Start session**;
turn side 1 down; lift it once before it starts, then let it start; pick it up
and set it back; pull down from the top edge, then push up; rest it on break,
side 5, and choose the minutes; push up from the bottom and press **Continue**,
then push up again and press **End**. After the summary, press **See a
Pomodoro finish** on the phone. Afterwards run a real timer and watch the row
under its kind for a minute. Then, on a second run:
lock the phone for two minutes mid-practice; and on a third, press **Finish
setup** with a practice timer still running. Afterwards open **History**.

*Expect.* The glass leaves the PIN page within a couple of seconds of the step
opening. The glass names each next step - *Press Start session*, *Turn side 1
down*, *Lift the cube*, *Pull down for clock*, *Push up to go back* on the
clock, *Rest on break*, *Push up to end* - and the running face reads
*Practice N of 5*, counting with the beats. The page's beat moves within a
second of the cube's; the early lift does not move it on, and **Continue**
returns to the break still running. The end question reads *Practice: nothing
saved*. After the practice the real timer's row says *Tap to pause* only: the
pull-down and push-up hints do not take turns there. The summary card
shows the practice's figures. The finish preview shows Pomodoro complete for
ten seconds in side 1's colour, then the clock; pressing it while a timer runs
does nothing. With the phone locked, the glass returns to the PIN page about a
minute later, and unlocking and reloading starts the practice again from the
first beat. Finishing mid-practice lands on the clock with nothing running,
and the phone goes straight to *Setup saved*, with the `.local` address on its
own card; there is no page between the practice and it.
History is empty after all three runs. *Set it back to resume* and the
session-open hint, used once in practice, show once more in real use and then
go; the two rim hints are already gone.

*If not.* Note the beat the page was on, what the glass showed, and the
serial log's `[practice]` lines.

### 4.6d2 The hand-over code on the first standby

*Set up.* A cube just through first-time setup on home Wi-Fi, with nothing
yet opened from home: the phone still on the *Setup saved* page.

*Do.* Rejoin home Wi-Fi on the phone. Before opening any address, look at the
cube, then scan the code on its glass from where you would sit at the desk.
On a second run, tap the glass instead of scanning, then restart the cube.
On a third, open the dashboard by typing its address on a laptop.

*Expect.* The setup sign-in page showed the animated cube and *Begin setup*,
and the wizard started at *Step 1 of 5*, the network. Once setup is done and
the cube is on home Wi-Fi, its standby shows the code with *PIN* and the PIN
under it, the same face as the menu's Device PIN, at full backlight until the
standby dims. The code scans from a desk's distance and opens the sign-in page at the
cube's address by number. Signing in there takes the code away for good: the
standby goes back to the clock within a second or two and stays there after a
restart. A tap puts it away until the restart, when it comes back. Opening the
dashboard from the laptop takes it off the glass too.

*If not.* Note the phone, the distance, the brightness level and whether the
code scanned or the address it opened.

### 4.6e Show on the cube from Help

*Do.* With the cube on its clock and no session open, press **Show on the
cube** on *Pomodoro complete*, then on the *Break selector*, then on *Session
ended*, tapping the glass between them. Then start a session and press one
again; open the cube's menu and press one again.

*Expect.* Each screen appears within a second, in side 1's colour and name,
and the clock returns after ten seconds or at a tap; pressing its pills does
nothing but bring the clock back. With a session open the page says *A session
is open…* and the timer is untouched; with the menu open it says the menu is
open. History is unchanged.

*If not.* Note the screen, what the glass showed, and the page's sentence.

### 4.6f The 1.2.1 standby polish

*Do.* Erase the device and set it up from new. Then, with targets on all four
sides and a few minutes worked on each, look at standby with the cube on side
4, then on 1, 2 and 3 in turn (the turn starts a timer; end it and let it
settle back to standby on that wall). Walk away from the router until the
signal falls, and switch the router off for a minute. Fill the history store,
or use a build with a small store, so the storage mark shows.

*Expect.* A new cube comes up dark. On every wall each side's colour fills
the quarter of the rim next to that side's own wall - on side 4, side 2's
colour at the top. The Wi-Fi mark at the top shows three arcs near the router,
fewer further away without flickering between two counts, and a grey fan over
a small red cross with the router off; it reads as a Wi-Fi mark from across the
desk in both appearances. The four view dots have clear glass between them and
the rim, and the storage mark sits between the button and the dots touching
neither.

*If not.* Note the wall, which quarter took which colour, and the side
rotations shown on the calibration page; for the mark, the RSSI from the
diagnostic report at the moment it flickered.

### 4.6g Factory reset from the Device page

*Do.* On a cube with settings, a calibrated side, a saved network, two signed-in
browsers and some history, open **Device**, then **Factory reset**. Press
**Continue to the last check** with the box unticked, then with `reset` in
lower case. Start a timer and try again with both right. End it, try again, and
on the *Last check* page wait six minutes before pressing **Erase everything and
restart**. Start over, open the last check, and press its button from the other
browser by pasting the form into it (or replay the POST). Finally go through
both steps in one browser and press **Erase everything and restart**, timing how
long until the glass shows first-time setup.

*Expect.* The browser refuses the empty box and the wrong case before sending.
With a timer running the Device page says a session is open and nothing is
erased; the timer is untouched. The late press and the other browser's press
both land back on Device with *That last check had run out…*, and nothing is
erased. The last check names the cube's export state correctly. The real press
shows *Erasing the cube*, and within about ten seconds the glass shows the boot
mark and first-time setup with a different PIN and setup password; the firmware
version on the setup page is the one that was running. Neither the old Wi-Fi
nor any old browser is recognised; the History page is empty, the sides are
uncalibrated, the hints show again, and the diagnostic report starts with one
software restart and no crash records. Note how long the glass held the last
frame while the file system formatted.

*If not.* Note the step, the page's sentence, and the serial log's `[reset]`
lines - the NVS namespace count and whether the file system formatted.

### 4.6h The loop watchdog, and the swing that froze 1.4.0

*Do.* On standby, roll the cube from wall to wall and back, then lay it down
and stand it up again, fifty times, both straight after a start and after a few
minutes. Each roll swings the picture, which is what froze 1.4.0.

*Expect.* No freeze, no watchdog restart, and every swing ends upright.

*Then.* Flash the build and watch the serial log through start-up. Use the cube
on standby on USB power: swipe between the clock, Pip and the marks views for a
few minutes, and leave it between swipes. That is where 1.4.0 froze. If it
freezes, time how long until the boot mark returns. Then open **Device**,
**Diagnostic report**.

*Expect.* `[boot] loop watchdog 60 s` is the last boot line. Each swipe logs
`[slide] ... , <where it went>` and each change of view `[view] ...`. After the
restart, the second boot line reads `[diag] the run before ended <step>, on
<screen>, <view>`, with a step start well before its last whole pass. The Device
page opens with *The cube restarted itself because it stopped responding*. A freeze lasts no
more than a minute and ends in a restart. The report's last start reads *crash
(task watchdog)*. The crash dump's reason is *Task watchdog got triggered*, its
task is `loopTask`, and its build is *this firmware*. The kept log ends with the
lines before the freeze. A factory reset (4.6g) still completes without a
watchdog restart.

Press **RESET** once during normal use. The next start's `[diag] the run before
ended` line names a step, most often *idle between passes*, and the Device page
shows no crash notice. Over a day of ordinary use, note any `[loop] slow pass`
and `[display] palette full` lines.

*If not.* If the cube stays frozen past a minute, note whether the log still
shows `[boot] loop watchdog unavailable`. In every case, attach the report and
decode the backtrace (`docs/DEVELOPMENT.md`, *Decoding a backtrace*) against
this build's ELF.

### 4.6i One countdown on a turn (1.9, E0)

*Needs the board; not yet run.* Settings → Pausing and walking away, switch
after the usual few seconds.

*Do.* Start a session and a timer on side 1, let it establish and run a
minute. Pick the cube up and turn it straight onto side 2 in one movement, as
quickly as feels natural, and set it down.

*Expect.* The glass shows side 1's running face, frozen, while the cube is in
the hand, then side 2's circle count (*Reading*, *Starting*, *in 3*, *Tap to
cancel*), then side 2's timer. No paused face, no *Reading in 3*, no **Keep**
or **Start** pill, and no Pip cameo anywhere in the turn. The serial log shows
`[session] turned to side 2; side 1 held for its count` and then `the
turned-from timer closed as switched`. History shows side 1's record as
*switched*, ending at the moment of the lift, and side 2's starting after it
with no overlap.

*Do.* Pick the cube up and hold it still in the hand, glass towards you, for
three seconds.

*Expect.* The frozen running face for about a second and a half, then the
paused face (*Set it back to resume* or *Paused*, **Keep** and **End**) with
Pip's picked-up cameo. The figure does not move at any point in the hand.

*Do.* Turn to side 3 and, while it counts, tap the glass. Then turn to side 4
and, while it counts, lift the cube and set it back on the side the first
timer was on. Then turn to side 2 and, during the count, open the menu and
end the session.

*Expect.* The tap brings the first timer back paused by a tap, asking *Start
Writing?* (side 3's name) with **Start** and **End**; nothing is written. The
lift brings it back paused in the hand, and setting it on its own side resumes
it where it stopped. Ending the session during a count writes the first timer
as ended and nothing for the side that was counting.

*Do.* Turn a running timer onto the base, side 5; set it back on its own side;
then turn it onto the base again and press a break length. Last, set **Only
when I press Start** and turn a running timer to side 2.

*Expect.* The break selector opens at once each time; set back, the first
timer resumes; a length pressed writes it as switched and starts the break.
Under *Only when I press Start* the paused face asks *Start Reading?* with
**Start** and **End** and nothing counts.

*If not.* Note which screen appeared between the two timers, how long the cube
was in the hand, and the serial lines around it.

### 4.6j Pip notices the day (1.9, E1)

*Needs the board and a clock; not yet run.* Buddy cameos and **Pip notices
the day** on; side 1's daily target set a few minutes above today's total on
the dashboard.

*Do.* Run a timer on side 1 past the target. Then end a timer long enough to
cross an hour mark (or import a history a few minutes short of one). Then
switch **Pip notices the day** off and repeat the first step on side 2.

*Expect.* On the second the target is crossed, Pip looks up at the ring and
nods, for no more than a second and a half, framed by the timer's ring and
name, and the timer keeps counting behind it; `[pip] side 1 met its target`
in the log. It does not play again on side 1 that day, even across a restart
of the timer. The mark earned plays three hops on the Saved screen (not on
Pomodoro complete, which celebrates instead). With the switch off neither
plays; with Buddy cameos off neither plays whatever the other switch says. On
a dimmed timer nothing plays.

*If not.* Note the totals on the dashboard before and after, and the log.

### 4.6k Appearance by the time of day (1.9, E2)

*Needs the board; not yet run.* Settings → Appearance, *Follow the time*,
**Light from** and **Dark from** set two minutes and four minutes ahead of the
cube's clock.

*Do.* Leave the cube on the standby clock and watch both hours pass. Keep a
page of the web app open and reload it after each. Then power the cube with
Wi-Fi off (offline mode), so it has no clock, and look at the clock.

*Expect.* At the light hour the glass changes from ink to paper under the
brief ground dip, within a pass of the minute; at the dark hour it changes
back the same way. A reload shows the page in the glass's appearance each
time. The menu's Appearance entry reads *By time* with the mark of the
appearance the glass is in. Without a clock it stays dark. A running timer
looks the same throughout.

*If not.* Note the clock, the two hours and what the glass showed.

### 4.6l Dimmer at night (1.9, E3)

*Needs the board; not yet run.* Screen and battery, **Dimmer at night** on, a
quarter, **Night from** a minute ahead of the clock.

*Do.* Watch standby, then a running timer, then a finished Pomodoro, across
the start of the window.

*Expect.* Each level drops to about a quarter at the start of the window
without the glass going dark; a finish's flashes rise to a softer peak in the
same rhythm. Switching it off, or the window ending, restores the daytime
levels. Without a clock nothing changes. 5.16 is the legibility half.

### 4.7 Week-long impressions

Not pass-or-fail; note them in the template when you have them. A life-support
notice on the real glass (does the ten-second notice read as a flash, is the arrival
welcome). Which way the glass faces on each side, and whether a colleague
could read it (item 19).

---

## Part 5. Bench measurements: power, wake and legibility

Parts 1 to 4 ask whether something works. This part asks how much and how
long, and its figures replace the word *estimated* in
[HARDWARE_NOTES.md](HARDWARE_NOTES.md) "Where the current goes" and give the
README its battery hours. It is written for firmware 0.15.0 or later and does
not depend on the rest of the plan having been run, except 2.3 (offline mode
comes back) before 5.4, and 4.1 (calibration) before anything that turns the
cube.

Four kinds of protocol are here, and they need different equipment:

| | Needs | Runs |
| --- | --- | --- |
| Runtime, 5.1 to 5.5 | The cube, a charged cell, a laptop left on | One at a time, about a day each |
| Current draw, 5.6 | An inline USB-C power meter, or a multimeter in the cell lead | About two hours in all |
| Touch wake, 5.7 | The cube in its body, a serial console | An evening, plus one night |
| Legibility, 5.8 | The cube on your desk, and ideally a second pair of eyes | Twenty minutes in each light |

The runtime runs need no meter: the time is the measurement. The current-draw
protocol is for whoever has one, the owner later or a contributor (5.9).

### 5.0 Common set-up

**Why the cell has to be on its own.** With USB plugged in, the cube runs from
USB and a MOSFET takes the cell off the load (see "What is and is not verified
about the board"). Anything measured with USB in, other than in 5.6's USB
method, measures the USB supply, not the cell. Every runtime run is on the cell
alone, which also means there is no serial log during it.

**The cell.** A 1000 mAh single-cell lithium polymer pack with a protection
circuit and an MX1.25 plug. Write down its make and model, what is printed on
it, and roughly how many times it has been charged. The board has no protection
of its own, so an unprotected cell is not to be used for runs that go to the
end. Use the same cell for every run, so the runs compare with each other.

**The settings, for every run unless the run says otherwise.** Note any you
had to leave different.

- Settings, **Screen and battery**: the preset the run names.
  **A running timer, once untouched**: *Dims to the timer level below*.
  **Deep sleep when idle**: off (a new cube ships with it on; untick it, or
  the idle runs end in sleep rather than at the cell's end).
- Settings, **Reminders**: off. A reminder lights the glass on its
  own schedule, and the runs should measure the cube left alone.
- Settings: **Ask whether an open timer is still in use after**:
  *Never*; **Suggest stepping away after one unbroken timer of**: *Never*.
  Either would otherwise stop or interrupt a timer that runs all day.
- Sides: one side with **Pomodoro countdown** unticked, so its timer is
  open-ended and runs until something ends it. A Pomodoro would finish after
  its work minutes and the run would turn into a test of the completion face.
- Device, **Automation**: no webhook address.
- The focus extension switched off in every browser, since it polls the cube.
- No page of the web app left open anywhere, unless the run says so. Close the
  tabs rather than leaving them in the background: 5.5 is the run that measures
  what a background tab costs.

**A full charge, without a meter.** The board has no charge-status line and
the cube infers charging from the voltage, so the reliable sign of a full cell
is time on the charger. The charger is set to 1 A, so a 1000 mAh cell from
empty is in constant current for a little under an hour and then tapers.

1. Fit the cell, plug USB in, and leave it at least three hours from flat, or
   until Device has read 100 % for an hour, whichever is longer.
2. Just before unplugging, open Device and note the volts line ("… V at the
   cell"). Expect 4.15 V or more. Close the tab.
3. Unplug USB. That moment is the start of the run: note the time to the
   minute. Begin the run within five minutes.

After every run, plug the cube back in at once. A protected cell that has cut
out should not be left flat for days.

**The laptop log.** For every run on Wi-Fi, a laptop on the same network pings
the cube every two minutes and writes the time and the answer to a file. Use
the cube's IP address from Device rather than `pomocube.local`, so that a name
lookup failing is not mistaken for the cube going dark. A ping is answered by
the radio stack without the web server, so it does not lift the CPU to
160 MHz the way a page does; the cost is one reply every two minutes, which is
small, and is the same in every run. Stop the laptop from sleeping for the
length of the run and keep it on mains.

macOS (prefix `caffeinate -i` keeps it awake; replace the address):

```bash
caffeinate -i sh -c 'while true; do if ping -c 1 -t 5 192.168.1.50 >/dev/null 2>&1; then s=up; else s=down; fi; echo "$(date "+%Y-%m-%d %H:%M:%S") $s" | tee -a cube-ping.log; sleep 120; done'
```

Linux (use `-w 5` rather than macOS's `-t 5`; set the power settings so it does
not suspend):

```bash
while true; do if ping -c 1 -w 5 192.168.1.50 >/dev/null 2>&1; then s=up; else s=down; fi; echo "$(date '+%Y-%m-%d %H:%M:%S') $s" | tee -a cube-ping.log; sleep 120; done
```

Windows PowerShell (set **Sleep** to *Never* while plugged in):

```powershell
while ($true) { $up = Test-Connection -ComputerName 192.168.1.50 -Count 1 -Quiet; "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $(if ($up) {'up'} else {'down'})" | Tee-Object -FilePath cube-ping.log -Append; Start-Sleep -Seconds 120 }
```

A single *down* among *up*s is a ping lost to modem sleep and means nothing.
The cube has gone dark at the first *down* of a run that never comes back up.

**Two end points, and why.** Each runtime run reports two times from the
unplug:

- **To the close**: when the cube decided the cell was spent, at 3.45 V held
  for a minute. With a timer running it is the end time of that session in
  History, and standby then reads "Session closed: battery". This is the
  figure an owner lives with, and the one the README quotes.
- **To dark**: when the cube stopped answering at all, because the cell's
  protection circuit cut it off or the board browned out. This comes from the
  laptop log.

The idle runs have no session for the close to end, so they report *to dark*
only. Runs 5.1 and 5.2 give both, and the gap between them, as a fraction of
the run, is what turns an idle *to dark* into an estimated *to close*. Report
that estimate as derived, not measured.

**Looking in during a run.** Every look costs something: a touch lights the
glass, and a page lifts the CPU to 160 MHz for twelve seconds. Look as little
as you can, and write down every time you did and what you did, so the result
can carry it. Three or four looks over a day make no measurable difference;
a tab left open does.

**The room.** Note roughly how warm the room was. A cell gives less in the
cold.

### 5.1 Runtime, Balanced, with a timer running (R1)

The README's headline figure.

*Do.* Settings as in 5.0, **Screen and battery**: *Balanced*. Charge in full,
start the laptop log, unplug, and start a session on the open-ended side.
Leave the cube on the desk untouched. After a minute the timer dims to the
Balanced timer level (30/255) and stays there; it never switches off on its
own.

*Expect.* Some time the next day, History shows the session ended and standby
reads "Session closed: battery" and "Charge to start". The laptop log shows the
cube answering for a while after that, then going dark.

*Record.* Unplug time, start-of-session time, end-of-session time from History
(*to the close*), the last *up* in the log (*to dark*), the volts read before
unplugging, any looks, and the room. If you happened to see the cube's own
estimate on the menu's **Battery status** during a look ("… % / about N
hours"), note it and when: it shows how well the gauge's estimate matches
what happened.
When the run is over and the cube is back on charge, the Device page's
**Battery** card should read *Last charge lasted …* with a length close to
unplug-to-dark. Note both; the difference is what the half-hour sighting
interval (5.12) costs.

*If not.* If the session ended for another reason (it shows in History as
shorter, or the glass shows a question), note what was on the glass and which
setting allowed it, then repeat the run. If the cube went dark *before*
closing the session, it browned out above the 3.45 V line; that is a finding
for 3.11 and is worth noting on its own.

If time allows, run R1 a second time on another day. With one board, a repeat
is the only way to know how much two runs of the same thing differ, and that
is the error bar on every other figure in this part.

### 5.2 Runtime, Longest battery, with a timer running (R2)

*Do.* As 5.1, with **Screen and battery**: *Longest battery*. The timer dims
after 20 seconds to 20/255.

*Expect and record.* As 5.1. Longest battery changes only the backlight and the
dim and off delays, so the difference from R1 is what the backlight costs on a
running timer; if the radio dominates as HARDWARE_NOTES expects, the two will
be close.

### 5.3 Runtime, screen-off idle on Wi-Fi (R3)

The cube left on a desk with no session open, the way it spends most nights
and weekends.

*Do.* Settings as in 5.0, *Balanced*. Charge, start the laptop log, unplug,
and leave the cube on standby. On Balanced the clock dims after two minutes
and the screen switches off after ten. Do not start a session.

*Expect.* The cube answers pings for well over a day, then goes dark.

*Record.* Unplug time, the last *up* (*to dark*), any looks, the room. A touch
during the run lights the glass for up to ten minutes; note each one.

*If not.* If the log shows a long stretch of *down* that later comes back *up*,
the cube lost the network and found it again, which is a finding for 2.4.
Note when, and use the final going-dark for the result.

### 5.4 Runtime, offline idle (R4)

The same as R3 with the radio off. The difference between R3 and R4 is the
cost of staying on the network.

*Do.* As 5.3, then on the cube: long-press, select **WiFi status**, press the
middle twice ("Tap twice: offline", "Tap again: offline"); the detail line
reads "Radio off". Leave the cube alone.

The laptop cannot see an offline cube, so this run is timed by looking.
Choose a start time so that the end is likely to fall while you are awake: if
R3 has been run, R4 should last longer than it did. Each look is one touch on
the glass, which wakes the standby clock; long-press and select **Battery
status** to read the cube's own figure, then leave it.

*Expect.* The cube still wakes to a touch for longer than R3 lasted.

*Record.* Unplug time; the time of every look and what **Battery status** said;
the last look at which it woke and the first at which it did not. The result is
*to dark, between* those two times. Afterwards, on charge, turn offline mode off
again (one press on **WiFi status**).

*If not.* If the gap between the last two looks is more than two hours, say so:
the result is then a range, not a figure, and is still worth having.

### 5.5 Runtime, one hidden dashboard tab (R5, A03)

What an open-but-forgotten dashboard costs. Run it on the cube as it is now,
and again once the dashboard stops polling from a hidden tab (A02), noting the
firmware version each time: the difference between the two is the gain A02
was meant to make.

*Do.* As 5.3, with one change: on the laptop that runs the log, sign in and
open the dashboard, then open a second tab in the same window and leave that
one in front for the whole run. Note the browser and its version: browsers slow
the timers of a background tab by their own rules, so the answer is per
browser.

*Record.* As 5.3. The difference from R3 is the hidden tab's cost.

### 5.6 Current draw for each row of the table

For whoever has a meter. This turns HARDWARE_NOTES's modelled table into
measured figures. A row in that table cannot be switched off on its own, so
each is measured as the difference between two states of the cube that differ
in that row and as little else as can be arranged.

**Two ways to put a meter in.** Use one; if you can, cross-check one state
with both.

- *Inline USB-C meter, cell unplugged.* The meter goes between the USB supply
  and the cube, and the cell is unplugged, or the meter would mostly be reading
  the charger. Use the meter's running mAh total over ten minutes and divide by
  one-sixth of an hour for the average: the radio's bursts make the live mA
  figure jump, and the total averages them properly. The figure is at 5 V,
  includes anything on the board powered from USB only, and passes through the
  USB diode, so it is not exactly the cell's current; how close it is has not
  been checked against the schematic (*unverified*), which is why the
  cross-check matters. If the cube with no cell reads its battery as spent
  ("Charge to start", or a session closes at once), this method cannot measure
  the running states on this board: note that, and use the cell lead.
- *Multimeter in the cell lead, USB unplugged.* Break one wire of an MX1.25
  extension lead and bring both ends out to the meter, or use an inline adapter;
  do not cut the cell's own lead. Use the meter's 10 A (or 400 mA) range, not
  the microamp one: the radio draws a few hundred milliamps for a few
  milliseconds at a time, and a high-resistance range drops enough voltage on
  those peaks to brown the board out. A plain multimeter under-reads bursty
  loads; if yours has an AVG or MIN/MAX mode, use it and note which. Otherwise
  watch for thirty seconds and note the typical reading and the range it moves
  over. Changing range breaks the circuit on most meters and will reset the
  cube: clip a lead across the meter's terminals while switching, and take it
  off afterwards.

**Before each state:** settings as in 5.0, *Balanced*; no tab open except in
C8 and C9; leave the
cube two minutes in the state before measuring. The CPU drops to 80 MHz eight
seconds after a touch and twelve after a page, and two minutes clears both.
Then measure for ten minutes. On Balanced, *Dims to a quarter* and *Dims to
half* now both come to 30/255, the same as the timer level, so C2 and C3 set
the level by hand instead to give the curve its lower points.

| State | Set up | |
| --- | --- | --- |
| C1 | Timer running, **A running timer, once untouched**: *Stays at full brightness* (60/255) | The table's total, before the dim |
| C2 | Timer running, under **Advanced** **Timer brightness** 12 (the old Balanced level) | Pick *Balanced* again afterwards |
| C3 | Timer running, **Timer brightness** 20 (Longest battery's level) | As C2 |
| C4 | Timer running, *Dims to the timer level below* (30/255 on Balanced) | The table's total, once dimmed |
| C5 | No session, standby, screen off (wait the ten minutes), on Wi-Fi | |
| C6 | As C5, with offline mode on | |
| C7 | As C4, with offline mode on | |
| C8 | As C5, with one dashboard tab open and in front | |
| C9 | As C5, with one dashboard tab open behind another tab, ten minutes after it went behind | A03 |
| C10 | Deep sleep (5.7's settings), only with the multimeter method | The board's floor |

For C10, put the clip across the meter, wait until the cube is asleep, take
the clip off, read, and put the clip back before touching the glass. A USB
meter that reads in whole milliamps cannot see this state; say so rather than
recording zero.

**What each row of the table becomes.**

| Row in HARDWARE_NOTES | From | Notes |
| --- | --- | --- |
| Total, timer running, before the dim | C1 | |
| Total, timer running, dimmed | C4 | |
| Backlight | C1 - C4, with C2 and C3 for the curve below it | 60/255 down to 12/255 |
| Panel and SPI | C4 - C5 | Includes the dimmed backlight and the once-a-second repaint |
| SoC, Wi-Fi (the radio's share) | C5 - C6, and C4 - C7 | The radio in modem sleep, idle and timing |
| SoC with the radio off, IMU, touch, rails | C6 | Not separable from each other without changing the board |
| Rails, charger quiescent, divider | C10 at most | Whatever stays powered in deep sleep sits on this floor |
| A visible dashboard | C8 - C5 | Includes the CPU held at 160 MHz by the five-second poll |
| A hidden dashboard (A03) | C9 - C5 | Per browser |

Say in the results which rows stayed estimates. The IMU, touch and rail rows
will, unless someone measures the parts on a board with a lifted pin, which
this plan does not ask for.

*Check against the runtime runs.* If R1 has been run, 900 mAh (the table's 90 %
of 1000 mAh) divided by C4's
figure should come out near R1's hours *to the close*; if it is far off, either
the cell holds much more or less than its label, or the meter is under-reading
the bursts. Note the comparison either way.

### 5.7 Touch wake from deep sleep, fifty cycles (A47)

**Owner-reported result (28 December 2026): pass.** The owner reports that a
touch wakes the cube from deep sleep reliably on their board. The cycles were
not counted, so this is recorded as an owner-reported pass, not as fifty of
fifty; no night, power source or enclosure detail was given. On that report
deep sleep is on by default for a new cube. The protocol below still stands
for anyone with another board or enclosure, and a counted run would replace
this note.

It replaces the twenty-cycle check in 2.7.

*Set up.* Assemble the cube in its body as it will be used, with the glass in
place and the cell fitted. Before the first cycle, work out how you will
recover a cube that does not wake: RESET, or unplugging both USB and the cell.
If neither can be reached with the cube closed, do the cycles with the body
open enough to reach the cell's plug, and say so. On Settings, check that
**Deep sleep when idle** is ticked (it is on a new cube) and save. End any
session: **Sleep now** refuses with "End session first" while one is open.

*Do, cycles 1 to 15: Sleep now, on USB, with the serial console open.*
Long-press the glass, select **Sleep now**, press the middle twice (the first
press arms it: *Tap again to sleep*). The glass goes dark. Wait the time the cycle calls for, then touch the glass at the place it
calls for.

| Cycles | Wait before touching | Where to touch |
| --- | --- | --- |
| 1 to 5, 16 to 20, 31 to 35, 46 to 50 | 10 seconds | Centre, then top, right, bottom, left rim in turn |
| 6 to 10, 21 to 25, 36 to 40 | 1 minute | As above |
| 11 to 15, 26 to 30, 41 to 45 | 5 minutes | As above |

*Cycles 16 to 30: Sleep now, on the cell alone.* As above with USB unplugged.
This is how the cube would be put to bed at night.

*Cycles 31 to 50: automatic deep sleep, on the cell alone.* Under **Advanced**,
set **Dim after** to 60, **Switch the screen off after** to 60 and **Deep sleep
after** to 60, and save. With no session open, leave the cube untouched; about
a minute later it goes to sleep. Count the wait in the table from when the
glass went dark, then touch.

*And once overnight.* Put the cube to sleep with **Sleep now** on the cell, at
night. Before, note Device's volts line and the time; in the morning, touch it
awake and note the standby clock against a phone, and Device's volts again.

*Expect.* Every touch wakes the cube to the standby clock within a few
seconds. On USB, the console shows `[boot] Pomocube v…` for each wake. The cube
does not wake by itself while asleep. After the night, the volts have barely
moved, History is intact, and the clock is no more than a minute or two out
(the board has no 32 kHz crystal; 3.1).

*Record, for each cycle.* Woke on the first touch; woke on the second touch;
or did not wake. For a cycle that did not wake: the cycle number, the power
source, how long it had slept, where it was touched, how you recovered it, and
the console log if it was on USB. Also: any cycle where the glass said "Touch
wake unavailable" or the log said `[power] touch INT stuck low; refusing deep
sleep` (the cube refused to sleep, which is safe but is not a pass), any wake
with no touch, and anything the waking touch did besides waking.

*Pass.* Fifty of fifty, on the first or second touch, and the night. A single
cycle that needed RESET or the cell unplugged is a fail, however many others
passed: an owner cannot be asked to open the cube in the morning. If it fails,
untick deep sleep, pick *Balanced* again to put the Advanced figures back, and
report it: the default rests on this passing. If it passes, put them back the
same way, and leave deep sleep as you prefer.

### 5.8 Can the dimmed timer be read across a desk? (A53)

**Owner-reported result (28 December 2026).** A timer brightness of 30/255 is
"perfect for glancing" across the desk. The other cells of the grid were not
recorded, nor the light or distance. On that report Balanced's timer level
moved from 12 to 30, Longest battery's from 6 to 20, Brighter screen's from 20
to 40 and Brightest's from 30 to 50, and Settings now describes 30 as the level
read at a glance across a desk.

A finer version of 4.4 for one question: at each timer brightness, does a
running timer stay readable or dim to a glow? The dimmed timer keeps its full
face (4.5h), so the figure read here is the same minutes and seconds. The
answer decides how Settings describes each choice.

*Set up.* The cube on your desk where it normally sits, on the open-ended side,
with a timer running for a few minutes so the minutes are not all zeros. Three
places to read from: your seat at arm's length (about 60 cm), across the desk
(about 1.2 m), and a neighbouring seat or the doorway (about 2.5 m). Three
lights, on different occasions: ordinary room or office light; daylight from a
window, without sun on the glass; and an evening lamp only. If someone else can
read for you, their eyes are the better test, since you know what the timer
should say.

*Do.* Start from *Balanced* with **A running timer, once untouched** on *Dims
to the timer level below*. For each level in the grid, set **Timer
brightness** under **Advanced** (or *Stays at full brightness* for 60), save,
close the tab, and wait a minute for the timer to dim. Then from each place,
without moving closer, read the minutes aloud and check them against the
glass close up. Pick *Balanced* again at the end.

On Balanced, *Dims to a quarter* and *Dims to half* both come to 30/255, the
same as the timer level, because neither may fall below it; that is why the
grid sets the level by hand.

*Record*, as one letter for each place: **G** read at a glance; **E** read
with effort (leaning, squinting, more than a couple of seconds); **N** not
readable, or read wrong. Also note whether you could tell the timer was
running at all (the ring's arc moving) where you could not read it.

```text
Legibility (5.8)      Light: office / daylight / lamp    Reader: me / someone else
Timer brightness                    60 cm   1.2 m   2.5 m   Running visible at 2.5 m?
12 (the old Balanced)               .       .       .       .
20 (Longest battery)                .       .       .       .
30 (Balanced)                       .       .       .       .
40 (old Brighter screen)            .       .       .       .
60 (full, on Balanced)              .       .       .       .
Lowest level read at a glance from your seat: ...
Notes (glare, angle of the glass, side colour): ...
```

### 5.10 How soon the time-left estimate settles

*Do.* With the cube on battery above 60%, restart it from **Device**, leave it
on the desk with a Pomodoro running, and read the **Battery** card on the
Device page at 5, 10, 20, 30 and 60 minutes. Note the line under the figure
each time (*Measured over N minutes*, *From earlier charges* or *Measuring the
slope*). Do it once on a cube that has never run on battery since this
firmware was installed, and once on one that has run on the same screen setting
for at least an hour.

*Expect.* The fresh cube shows *Estimating* until about 10 minutes, then a
measured figure. The one that has run before shows a figure *From earlier
charges* straight away, then *Measured over …* from about 10 minutes. By 20
minutes (30 on Longest battery), both figures are within a third of what the
run actually lasted (5.1 or 5.2), and do not swing by more than that between
readings.

*If not.* Send the diagnostic report: it carries the estimate, the drain, the
source and the learned rates.

### 5.11 The learned rate survives a restart and a sleep

*Do.* After 5.10's second run, note the drain on the card (*Draining N% an
hour*). Restart the cube, and separately lay it on its glass until it sleeps
and then wake it.

*Expect.* Both times the card shows a figure at once, *From earlier charges*,
at a drain close to the one noted. The diagnostic report's *Learned drain* line
is the same after the restart as before it.

### 5.12 A flat battery closes the timed charge at its last sighting

*Do.* During R1 (5.1), let the cube run until it goes dark and leave it there
for an hour. Then plug it in and let it rejoin the network.

*Expect.* The **Battery** card reads *Last charge lasted …*, ending no more than
half an hour before the cube went dark, not at the moment it was plugged in.
The log has `[battery] power was lost; closing the open run at its last
sighting`.

### 5.13 The voltage cost of a load step (research)

Not a pass or fail, and needs a USB power meter between the cell and the board.
The result decides whether the firmware can correct its readings for load (see
HARDWARE_NOTES, *Not done: correcting the reading for load*).

*Do.* On battery, with the glass at full brightness and the radio idle, note the
current and the Device card's voltage after a minute. Let the timer dim to its
level and note both again after a minute. Repeat with Wi-Fi switched off from
the menu.

*Record.* The current and voltage at each step. The voltage difference over the
current difference is the cell's internal resistance under this load. Record it
with the cell's age and capacity. A value that holds steady across the steps is
what a load correction needs.

### 5.14 The browser warns when the glass does

*Do.* As 4.3a, with the dashboard open and a timer running. Watch the live
panel and the top of **Today** as the cube passes 20%, and again at the 3.45 V
cut-off.

*Expect.* At 19%, within a poll (five seconds), a coral battery chip appears
under the live timer, reading *Battery 19% · about N hours* (or just *Battery
19%* while estimating), and a coral note appears above the figures. Neither is
there at 20%, or while charging. At the cut-off, the note turns red and the
chip reads *closing soon*. Once the cube has closed the session, the red note
says when and links to History; it clears on charge.

### 5.15 The buddy and external power

For the buddy work (`DESIGN.md`, *The buddy*; `PRODUCT_GUIDELINES.md`, *On
external power*). Pip's drawing, motion, tap reactions and the external-power
boosts are in the firmware and can be checked now. The plug-in step and 240 MHz
wait on the numbers below: the firmware uses only the three-minute rise as the
start edge and holds the CPU at 160 MHz on power until they are measured.

*Do and record.*

- **Plug-in step.** On battery at 40-90%, log the battery voltage once a second
  for a minute before and after plugging USB in, three times at different
  charge levels. Record the size of the step and how long it takes. The 40 mV,
  10-second plug-in edge is adopted only if every step clears it with room.
- **Unplug edge.** Unplug a cube sitting full on its cable and record how long
  until it stops reporting external power.
- **Heat.** Charging from 20% with the CPU at 160 MHz and Pip on screen, record
  the case temperature over the hottest side every five minutes until full;
  repeat with 240 MHz after the charge has finished. 240 MHz is allowed only if
  the case stays comfortable to hold.
- **Frame pacing.** Microseconds per Pip frame at 80, 160 and 240 MHz, from the
  serial log, and whether a 20 ms cap is reachable.
- **Standby cost.** Average current over an hour on standby with Pip awake,
  drowsy and asleep, against the old face (M14).
- **Readability.** From your seat, can you tell where Pip is looking at each of
  the pupils' extremes, and see a breath?
- **Taps.** On the face view of each running timer and on standby: one tap
  makes Pip look, smile and hop, and never pauses the timer or leaves the view;
  three taps a second or so apart giggle; seven inside ten seconds give the
  cross face, and the next tap is a plain hello again. A double tap still goes
  home, and a single tap still arrives about a quarter of a second after the
  lift. Record any tap that was missed or read as a double.
- **Remembered view.** Leave a running timer on Pip, pause and resume it, turn
  to another side, and take a break: each opens on Pip. Leave standby on the
  clock and restart the cube: standby opens on the clock. Leave a screen on a
  Marks view: it opens on the view before it. A factory reset brings back Pip
  on standby.
- **Cameos.** Finish a Pomodoro, pick the cube up mid-timer, turn it to
  another side, start a session, end a break, let a reminder fall due and end
  a session: each shows Pip for a moment and hands back to the right screen. A
  tap during one skips it and does nothing else; a tap straight after it ends
  is ignored for a quarter of a second. Let the timer dim and finish: no cameo.
  Untick *Buddy cameos*: none at all. Note any that feel too long or arrive
  late.
- **Moved with Pip up.** On standby showing Pip, pick the cube up and move it
  about for two seconds: Pip starts once, about 0.8 s in, and not again until
  the cube has been still. Set it down and move it again within 10 s: no
  start. Wait out the 10 s and move it: Pip starts again. Knock the desk
  beside it: nothing. On a running timer showing Pip, at least 10 s after the
  last start, pick it up and hold it: Pip stays up (not the digits), starts at
  about 0.8 s, then the paused face arrives at about 1.5 s with no second
  start. Do it again within 10 s: no start at 0.8 s, and the picked-up cameo
  with the paused face at 1.5 s. Lift and turn to another side within half a second: no start,
  straight to the count. Repeat on the digits view: the picked-up cameo as
  before, and no moved one.
- **Moods.** Run a timer past twenty minutes (Pip settles), into a Pomodoro's
  last minute (wide-eyed), and on a low cell (heavy lids). Leave standby on
  Pip untouched: drowsy about half way to the dim, then asleep on the dim with
  the small clock still readable; a tap wakes it. Check the asleep dim draws a
  frame or two a second, against the dim clock's one a minute, and record the
  current difference (M14).
- **Tilt.** With Pip on the glass, stand the cube on each of the four walls
  and roll it slowly left and right: the pupils lean towards whichever side of
  the picture is low, on every wall, and stay centred within a few degrees of
  upright. Lay it on its base and tip it each way: Pip leans towards the low
  edge. Hold it laid back at about 45° in a hand: Pip does not look down. Leave
  it still on a desk for a minute: no twitching. Note anything that leans the
  wrong way, and on which wall.
- **On USB power.** On battery with Pip on the glass, plug USB in and time how
  long until the Device page says *On USB power* and Pip squints (the
  three-minute rise, or sooner at full). Then check each row: Pip's looks are
  smoother and the pupils flicker at rest; a running timer stays bright past
  60 s; the serial log shows the radio go continuous and the CPU stay at
  160 MHz; the dashboard's figures move every two seconds; and with deep sleep
  on, the cube is still on the network after the idle hour. Unplug and time
  how long until every row is back, including the timer dimming. Set *When
  plugged in* to *Same as on battery* and check none of it happens. Record the
  case temperature after an hour on the cable at 160 MHz.

### 5.16 Do the night levels still read? (1.9, E3)

*Needs the board in a dark room; not yet run.* **Dimmer at night** on at a
quarter, then at half.

*Do.* At night, with the room lights off, read the standby clock, the dimmed
running timer and the finished Pomodoro face from the desk chair and from
across the room. Then set the Brightness preset to its dimmest and repeat.

*Expect.* Every face still reads from the chair at a quarter; none of them
lights the room. The dimmest preset at a quarter holds at the floor of 3 of
255 and is still visibly lit. Record whether the floor is too dark to read,
and the level at which the dimmed timer stops reading at a glance.

### 5.9 Contributing a power measurement (A60)

Every figure from one cell on one board is a sample of one. Anyone who has
built a cube and run any of 5.1 to 5.8 can add theirs: open an issue with the
**Power or bench measurement** form
([`.github/ISSUE_TEMPLATE/power-measurement.yml`](../.github/ISSUE_TEMPLATE/power-measurement.yml)),
or paste the template below into a session. A partial result is welcome: one
runtime run, or three rows of 5.6, is still a figure nobody had before.

What makes a figure usable: the firmware version, the cell's capacity and
whether it is protected, which run it was with the settings as listed in 5.0,
the meter and how it was connected, and every time you looked in.

```text
Pomocube bench measurement
Firmware: ...                Board: Waveshare ESP32-S3-Touch-LCD-1.28 (SKU / -B if known: ...)
Cell: make/model ...         Capacity ... mAh   Protected: yes/no   Plug: MX1.25   Charges so far: about ...
Meter: none / USB-C inline (model ...) / multimeter (model ..., range ..., AVG mode: yes/no)
Method (5.6): USB, cell unplugged / cell lead, USB unplugged
Room: about ... °C           Date(s): ...
Settings as 5.0: yes / no, these differed: ...

Runtime (5.1 to 5.5)
Run   Preset            Volts at unplug   Unplugged   To the close   To dark      Looks   Notes
R1    Balanced, timer   ... V             hh:mm       ... h ... m    ... h ... m  ...     ...
R1b   (repeat)          ... V             hh:mm       ... h ... m    ... h ... m  ...     ...
R2    Longest, timer    ... V             hh:mm       ... h ... m    ... h ... m  ...     ...
R3    Wi-Fi idle        ... V             hh:mm       -              ... h ... m  ...     ...
R4    Offline idle      ... V             hh:mm       -              between ... and ... h   ...
R5    Hidden tab        ... V             hh:mm       -              ... h ... m  ...     browser ..., firmware ...
Gauge's own estimate seen during a run: ... at ... (time), actual remaining: ...

Current (5.6), average mA over 10 minutes
C1 timer, full ...     C2 at 12 ...       C3 at 20 ...    C4 timer level below ...
C5 standby off, Wi-Fi ...   C6 same, offline ...   C7 timer, offline ...
C8 visible tab ...     C9 hidden tab ... (browser ...)     C10 deep sleep ... (or: below meter's range)
Cross-check, same state both methods: USB ... mA, cell lead ... mA
900 mAh / C4 = ... h, against R1 to the close ... h

Touch wake (5.7), in the body: yes/no (open enough to reach: ...)
Cycles 1-15 (USB, Sleep now): woke ... of 15 (second touch: ...)
Cycles 16-30 (cell, Sleep now): woke ... of 15 (second touch: ...)
Cycles 31-50 (cell, automatic): woke ... of 20 (second touch: ...)
Refused to sleep: ... times   Woke with no touch: ... times
Night: volts ... -> ..., clock out by ..., History intact: yes/no
Failures (cycle, power, slept for, where touched, recovered by): ...

Legibility (5.8): paste the grid

Anything else: ...
```

When results come back, HARDWARE_NOTES "Where the current goes" takes the
measured figures in place of the estimates, with the cell and meter they came
from, and the README's battery hours follow from 5.1 and 5.3.

---

## Measurements later work depends on

| | What | Where it is read | Needed by |
|---|---|---|---|
| M1 | History scan time, with the storage percentage, on a store as full as can be made | `[history] standby figures: summary scan N ms, storage P%` (1.5) | Item 14's daily index |
| M2 | Largest block and free total with Wi-Fi up | Device, Memory card (3.9) | Item 16's TLS cost |
| M3 | Largest block just after `/help` is served, and whether `/help` arrived whole | Device, Memory card after loading `/help` (3.9) | `/help` headroom, item 16 |
| M4 | The 5 px gap between the cycle dots and "Complete" as seen | Completion face (4.2) | The eyebrow-row layout |
| M5 | Cell voltage at the battery close, and time from 3450 mV to the close | Multimeter and the `[battery] … closing the session` line (3.11) | The 3.45 V line and the 60 s hold |
| M6 | Hours from full to the close and to dark, for each runtime run | History and the laptop log (5.1 to 5.5) | README battery hours (A45), travel thresholds (B14) |
| M7 | Average current in each state, and the rows of the power table it gives | A meter (5.6) | HARDWARE_NOTES "Where the current goes", the hidden-tab cost (A03) |
| M8 | Touch wakes out of fifty, in the body, and the night | The glass and the serial log (5.7) | Whether **Sleep now** can be a real off (A47) |
| M9 | Smallest largest block with an HTTPS post open, and whether pages arrived whole beside it | Serial log of the spike build (3.9a) | Whether the webhook can offer `https://` (A04) |
| M10 | The lowest timer level read at a glance from your seat, per preset | The grid in 5.8 | How Settings describes each level (A53) |
| M11 | Average current with no tab, a hidden dashboard tab and a visible one | Multimeter or USB power meter and the `[power]` line (3.10a) | A02, and H1's runtime figures |
| M12 | Microseconds per slide frame, for the middle, top and bottom slides and the standby face | `[slide] N frames, U us each` (4.5d) | Whether the slide's gain and settle time suit the board's frame rate |
| M13 | Microseconds per swing frame, for a quarter and a half turn | `[swing] N frames, U us each` (4.5m) | Whether `SWING_QUARTER_MS` suits the board's frame rate |
| M14 | Standby current with Pip awake, drowsy and asleep; the plug-in voltage step; case temperature while charging at 160 and 240 MHz | A meter, the serial log and a thermometer (5.15) | Pip's frame budget, the plug-in edge, and whether 240 MHz is allowed on power |

---

## Results template

Copy this, fill it in, and paste it into a session. "Pass", "Fail" or "Skipped"
for each step, with a line of detail for anything not a pass.

```text
Smoke check 1.6.0
Boot / version / schema 22:       ...  (second boot quiet: yes/no)
One session recorded:             ...  (side ..., minutes ...)
Pages whole:                      ...  (any short: ...)
Appearance kept:                  ...

Checks for 1.7.0
Rest day on the glass:            ...  (rim hairline: yes/no; Today reads Rest day: yes/no)
Streak across rest days:          ...  (wording each morning: ...)
Weekly ring on Today:             ...
Weekly review and Done:           ...  (printed week card: ...)
History whole with the year:      ...  (heap before ... after ...; seconds to arrive ...)
Patterns after two weeks:         ...
Scan time, History vs Today:      ...  (storage ...%)

Checks for 2.0.0 (updates)        board(s): ...
U1 Refusals before a byte:        ...  (any refused only after the bar: ...)
U2 An update:                     ...  (upload ... s; glass held still: yes/no)
U3 Self-confirmation:             ...  (confirmed after ... s; held after restart: yes/no)
U4 Back to 2.0.0, other slot:     ...
U5 Rollback, no network:          ...  (rolled back after ... s; sleep refused: yes/no)
U6 Rollback, crash:               ...  (restarts before the old slot: ...)
U7 Unplugged before confirming:   ...
U8 Release notice:                ...  (requests from the cube: none / ...)

Pomocube hardware test results
Firmware: ... (built from: ...)   Previous firmware: ...
Date: ...   Board: Waveshare ESP32-S3-Touch-LCD-1.28   Cell: ... mAh, age ...
Serial port shown as: ...   Browsers/phones used: ...

Part 1. Data safety
1.1 Setup after the cut:          ...  (cut lines seen: yes/no; import accepted ... rejected ...)
1.2 Power-cut recovery:           ...  (tracked ... s vs ... on the glass)
1.3 No duplicate after end+cut:   ...
1.4 Exports in Excel:             ...  (interrupted export count: before ... after ...)
1.5 Scan time:                    ...
1.6 Storage line after trim:      ...

Part 2. Lock-out risks
2.1 PIN back-off:                 ...  (waits seen: ...)
2.2 Menu 30 s / 60 s:             ...
2.3 Offline on/off/restart:       ...
2.4 Setup network window:         ...  (phone auto-join held it open: yes/no)
2.5 Network change trial:         ...
2.6 New PIN / browsers:           ...
2.7 Touch wake:                   see 5.7

Part 3. Timing, power and network
3.1 Time server / offline clock:  ...  (drift after a day: ...)
3.1a Cairo/Jerusalem/Santiago:    ...  (change watched: yes/no)
3.2 Name:                         ...  (failed on: ...)
3.3 Four networks / order:        ...  (time to join network 4: ... s)
3.3a No known network here:       ...
3.3b Clock from setup network:    ...
3.3c Can't open? See Help:        ...
3.3d Setup network on its own:    ...  (listed before / after three taps: ... / ...)
3.3e Why it is offline:           ...  (reasons seen: ...)
3.3f Help code and restart:       ...  (scanned at ... cm, light / dark)
3.3g Web app code:                ...  (scanned at ... cm, light / dark)
3.3h Today, a side at a time:     ...
3.4 Webhook:                      ...
3.5 Control refusals:             ...
3.6 Extension notice:             ...
3.7 No session / cancel / break:  ...  (a cancel tap missed: yes/no)
3.7a Travel quiet:                ...  (travelling after ... s; retry after rest: yes/no; fidget: ...)
3.7b Finished screen in hand:     ...  (reading angle / twisted / flat in palm started a side: yes/no each)
3.8 Still on? / Keep:             ...
3.9 Pages complete:               ...
3.10 80 MHz / a day associated:   ...
3.10a Hidden tab current:         ...  (none ... mA, hidden ... mA, visible ... mA)
3.11 Battery close:               ...  (browned out first: yes/no)

Part 4. The glass
4.1 Calibration/colour/rotation:  ...
4.1a True black after wake:       dim ... / off ... (cell) / off ... (USB) / deep sleep ...
4.2 Cycle dots and Complete:      ...
4.3 New rows and pills:           ...
4.3a Touch targets:               ...  (mis-taps: ...)
4.3b Setup and side colours:      ...
4.3c 12-hour and month first:     ...
4.4 Readable across a desk:       ...
4.5 Swipes:                       ...  (down ... of ..., up ... of ..., moved timer: yes/no)
4.5n Knock is not a lift:         ...  (nudge/knock/tap/swipe paused: ...; lift/tip/three nudges missed: ...)
4.5m The swing:                   ...  (started from the old angle: yes/no, wrong way: yes/no)
4.6 Dashboard in place:           ...
4.7 Impressions:                  ...

Measurements
M1 scan:          ... ms at ...% storage (and ... ms at ...%)
M2 Wi-Fi up:      ... KB block, ... KB free
M3 after /help:   ... KB block, ... KB free, arrived whole: yes/no
                  (after a day: ... KB block, ... KB free)
M4 dots/Complete: looks right / too tight / too loose: ...
M5 battery:       closed at ... mV (meter ... V), ... s after 3450 mV
                  bench: 4.10 V -> ... V, 3.85 -> ..., 3.70 -> ..., 3.45 -> ...
                  gauge stuck lines: ...
M9 HTTPS spike:   (only if run) smallest ... KB with a post open, pages whole: yes/no

Part 5. Bench measurements: paste the template in 5.9

Log lines worth keeping (paste):
...
```
