# Release notes

## 2.1.2

Fixes found in a review before the repository went public, with focus lock
0.8.2. Nothing stored changes shape: settings stay on schema 22 and history is
untouched, so an update from the Device page keeps everything.

**The cube**

- **Reminders outside sessions keep coming.** With *Remind me outside sessions
  too* on, the cube now stays out of deep sleep inside your working hours.
  Before, an hour with nobody touching it sent the cube to sleep and the
  reminders stopped until someone did.
- **Another website cannot post to the cube.** A form or script on someone
  else's page could sign in with wrong PINs, keeping you out behind the
  back-off, or move the clock of a cube with no time server. The cube now
  refuses any form sent from a page that is not its own. Phone shortcuts and
  scripts using the control link are unaffected.
- **The PIN is shown on the cube only.** Device no longer prints it, so a
  signed-in browser or its cookie does not give the PIN away. Read it from
  **Device PIN** in the cube's menu. Device and the Focus link page are no
  longer kept in the browser's cache, since they carry the cube's tokens.
- **Long exports and imports no longer risk a restart.** The watchdog is now
  fed while history streams out or comes in, as it already was for updates.
- **The motion sensor is stopped before deep sleep**, which it kept running
  before. What deep sleep draws in all still needs measuring on a board.
- **Setup:** choosing a template without script reloads the sides step rather
  than jumping to calibration.
- A layout change to the settings without a new schema number now fails to
  build, rather than sending every cube back to setup after an update.
- **Every update from 2.1.1 on keeps what you have.** A later release that
  stores settings or history in a new way converts them on its first start
  instead of starting first-time setup, and a settings backup from 2.1.1 or
  later restores into any later release. The files 2.1.1 writes are kept with
  the tests, which read them on every change.

**Focus lock 0.8.2.** Download `focus-lock.zip` (or `focus-lock-firefox.zip`)
again from the installer site and unzip it over the folder 0.8.1 is in, then
press **Update** on the browser's extensions page. Its settings are kept as
0.8.1 left them.

- **Reload the page takes you where you were going.** When the timer ends, the
  pause page's button now opens the page that was held back, with its full
  address, rather than reloading the pause page. That includes tabs a browser
  reopened after a restart.
- **The popup no longer says Starting… while the lock holds sites.** Its status
  survives the browser stopping the lock's background worker, and a cube that
  cannot be reached no longer shows OFF while sites are still held back.
- The Firefox package says it collects no data, as Firefox's add-ons site asks.
- Later versions keep what 0.8.1 stored - the link, every list and the
  options - rather than clearing it when its layout changes.

**Docs and the installer**

- The notes about moving to 1.6 are gone from the README and the installer,
  which now says an update converts what it must rather than starting setup.
- The README links a battery with the right plug.
- **The installer no longer loads its flashing code from a CDN.** It is served
  from the installer's own site, built from one exact release that is checked
  against a pinned fingerprint, so the page cannot be made to write anything
  else onto a cube, and it keeps working whatever happens to the CDN.
- `SECURITY.md` says how to report a security problem privately, and each
  release's text now comes from these notes.
- The installer's last step and Today's first-run card mention the double
  tap from Pip to the clock; the printed card says what dragging across does;
  and the menu is tapped, not turned, to reach **Device PIN**.
- Troubleshooting says what to do when a phone warns that the setup network
  has no internet.

## 2.1.1

The focus lock holds sites back in Chrome and Edge again, and the README
shows Pip and the lock. Nothing stored changes shape: settings stay on schema
22 and history, exports and the checkpoint are untouched, so updating from
2.1.0 on the Device page keeps everything. On the cube itself only the version
changes, with the lock's version in the drawing on the Focus link page.

**Focus lock 0.8.1.** Download `focus-lock.zip` (or `focus-lock-firefox.zip`)
again from the installer site and load it over 0.8.0; its settings are kept as
0.8.0 left them.

- **The lock holds sites back in Chrome and Edge again.** The rule that keeps
  your own network open was written as one pattern too large for Chrome, which
  refused it - and with it every rule the lock had - so every site stayed open
  while the badge said the lock was on. It is now three smaller rules that let
  through the same addresses. Firefox gets the same rules.
- **A refused rule is said plainly.** If the browser ever turns the rules down
  again, the popup and settings say *Not held* and the badge shows an amber
  "!", rather than claiming the lock is shut.

**The README.** Pip has a section of its own, *Meet Pip*, with a strip of
Pip's screens drawn by the firmware. The focus lock is a section of its own
too, with its padlock and pictures of its settings, the toolbar button and the
*Back to it.* page. Corrected on the way: a new cube's standby opens on Pip,
so starting a session from it takes a double tap first; the finish bell
flashes the glass rather than pulsing it; the menu table follows the ring's
order and says what About does; **Device** lists Firmware update; and the
installer picture is the current page.

**For developers.** `tests/focus_lock_browser_test.js` loads the lock in
Playwright's Chromium with a stand-in cube and opens real pages through it;
CI runs it. `scripts/capture_screenshots.py` now captures the focus lock with
no cube, from the extension loaded unpacked against a stand-in cube, and
`scripts/render_glass_screens.py` draws `pip-strip.png`. The firmware compiles
with the pinned core (2,136,416 bytes, 68% of its slot) but has not run on a board;
`HARDWARE_TEST_PLAN.md` 3.6f is the lock's check.

## 2.1.0

Handling and finishing. Nothing stored changes shape: settings stay on
schema 22 and history, exports and the checkpoint are untouched, so updating
from 2.0 on the Device page keeps everything.

**A lifted timer waits until it is set down.** Holding the cube up to read the
glass used to count as resting on its own side, so the paused face offered a
break, then Keep and End, then started the timer again while it was still in
your hand. Now resuming on its own side, *Away over*, the *Start name?* offer
and *That side is off* all wait until a face is within about 20° of level.

**A break from the Start break pill keeps its work side.** Setting the cube
back on the side you were working on no longer counts as a turn that closes
the break and counts a Pomodoro over it: that side is the break's own as well,
and resting there resumes it. When such a break ends with the cube still on
the work side, *Break over* waits for a tap, or a lift and set-down, rather
than starting work by itself. A break started from the break side is
unchanged.

**The finish bell swaps the ground.** On *Pomodoro complete* and *Break over*
each lit beat of the bell redraws the face on the opposite background at full
backlight - ink to paper for a finished Pomodoro, the other appearance for a
finished break - with the ring and every word in place. The bell lasts 5 s: a
finished Pomodoro gives ten quick flashes, two a second; a finished break two
long ones. That stays under three flashes a second, and a host test holds it
there. A tap or a pickup stops the flashing; quiet hours keep to the backlight.

**Pip notices being handled.** With Pip on the glass, keep the cube moving for
0.8 s and Pip starts - eyes wide, a little jump - at most once every 10 s.
Knocks and nudges are over too soon to count. Lifting a running timer from
Pip keeps Pip on the glass through the turn grace instead of flicking back to
the digits.

**Larger QR codes, lit at full.** About's code, Device PIN's code and the
hand-over code are 5 px a module (about 20 mm) on an all-paper glass, with the
backlight at full while they show, so an iPhone can read them from 15 to 25 cm.

**The menu.** *Close* moves to the top of the middle, above the name, and the
rows below it are evenly spaced. A tap on the name still presses the middle.

**The web app.**

- The six tab marks are one drawn set; on a 320 px phone *History* and
  *Settings* no longer break mid-word; Help's jump list is no longer drawn as
  a second dark bar.
- Rest days on Sides are seven day circles that fill in mint.
- Each side's share ring sits at the start of its daily target row, and the
  weekly target's minutes fold away while it is off.
- Today lists its sessions as History does, grouped and folded, read-only.
- The battery card on Device spans two columns on a wide screen.

**Focus lock 0.8.0**

- The settings page, a new toolbar popup and the *Back to it.* page take the
  web app's look, dark by default with a light/dark switch, and settings open
  in a tab with a drawn Help section.
- A padlock mark made from the Pomocube disc; its shackle shuts while sites
  are held back.
- **Check now** tests a pasted link before you save it, and the page shows
  *Unsaved changes* until you do.
- The cube's own pages are never blocked: `.local`, `.lan`, `.home.arpa` and
  `.internal` names, private addresses including the setup network's
  192.168.4.1, and the focus link's own origin. The pause page links to the
  web app.
- The lists are reviewed - 447 sites in 16 groups, with short-link domains, a
  new *Betting and gambling* group and more - and group cards show the sites'
  logos, bundled rather than fetched.

**Elsewhere.** The buzzer and its startup tone test, which never sounded on the
bench, are removed.

**For developers.** New pure rules with host tests: `liftedRest()`,
`onOwnFace()` and `breakOverHolds()` in `CoreTimer.h` with the bell's timings;
`movedCameoDue()` in `CorePip.h`; `codeBacklight()` in `CorePower.h`. The
menu's rows are named in `Theme.h` (`T_MENU_*`). None of this has run on a
board yet; `HARDWARE_TEST_PLAN.md` 3.7a, 4.2a, 4.3a and the QR and Pip steps
are the checks.

## 2.0.0

Updates without a cable. Nothing stored changes shape: settings stay on
schema 22, so installing 2.0 over 1.9 from the browser installer keeps your
settings, history and signed-in browsers. That install is the last one that
needs a cable.

**Update from the Device page.** Download a later release's file ending
**-app.bin**, open **Device → Firmware update**, choose it, type the PIN and
press **Install update**. A bar shows the file going across while the glass
holds still; the cube checks the whole image, restarts into it, and the page
reloads to say *Updated from ... to ...*. Settings, history, Wi-Fi, sign-ins
and calibration are kept. The cube refuses, and says why, while a session is
open, on battery below 30%, when it is short of memory, or while the last
update is still confirming itself. The installer's **-full.bin** is refused
by name before anything is sent.

**An update that cannot start is undone.** A new firmware keeps itself only
once it has started, read its settings and reached a network - your Wi-Fi or
the cube's setup network. A crash, a hang or a restart before then, or no
network within five minutes, and the cube goes back to the firmware it had,
with a notice on Device. Don't unplug it in the first minute after an update.
A future release that stores settings in a new format keeps itself at once
instead, because the firmware before it could not read them; its notes will
say so.

**Not signed.** The cube checks that a file is a whole, undamaged firmware for
its chip; it does not check who built it. Install only files from the release
page. The PIN is asked again for every update for that reason.

**Release notice.** Under Firmware update, **Release notice** has the Device
page ask GitHub, from your browser, which release is newest and say when a
newer one is out, with a link. The cube never asks. It is on for a new cube;
a cube already set up keeps it off until you switch it on.

**For developers.** `CoreUpdate.h` holds the image check, the refusals, the
update record, the confirm-or-roll-back decision and release versions, with
host tests in `tests/core_logic/update_test.cpp`. The bootloader's own app
rollback does the going back: core 3.3.11's prebuilt bootloader has it on,
and `UpdateGuard.cpp` overrides `verifyRollbackLater()` so the Arduino core no
longer confirms a new image before `setup()`. None of the update path has run
on a board yet; `HARDWARE_TEST_PLAN.md` U1 to U8 are the steps.

## 1.9.0

The glass. Nothing stored changes shape: settings stay on schema 22 and every
new control uses a field 1.6 already holds, so flashing 1.9 over 1.8 keeps
your settings, history and signed-in browsers.

**One countdown when a running timer is turned.** Pick the cube up, turn it
to another side and set it down: the next thing on the glass is that side's
circle count, then its timer. The paused face with *Writing in 3*, **Keep**
and **Start** no longer appears in between. While the cube is in your hand
for the turn the running face stays as it is, frozen - time in the hand is
still never counted - and only if you hold it longer than a second and a half
does it change to the paused face. During the count:

- a **tap** cancels it and keeps the first timer, paused, in place of **Keep**;
- **lifting** the cube again brings the first timer back paused in your hand,
  so a cube moved out of the way is still protected;
- only when the count runs out is the first timer saved, as switched, ending
  where you picked it up.

A tap-paused timer turned to another side still asks *Start name?*; the base
still opens the break selector at once (the first timer is saved when you
choose a length); a switched-off side still says it is off. The *switch*
setting under Pausing and walking away keeps its four choices: the usual few
seconds, 10 or 30 set the length of the count, and *Only when I press Start*
asks instead.

**Pip notices the day.** With Buddy cameos on, Pip looks up at the ring and
nods when a side's daily target is met - once a day for each side - and hops
when a timer you have just saved earns a mark (on Pomodoro complete it
celebrates, as before). **Pip notices the day**, under Appearance, turns just
these two off. Both are drawn on Help.

**Appearance by the time of day.** Appearance is now *Light*, *Dark* or
*Follow the time*, light from one hour and dark from another (07:00 and 19:00
to start). The change arrives on the glass under the same brief dip as any
change between paper and ink, and the web app follows the cube. Until the
cube knows the time, Follow the time is dark. The menu's Appearance entry
steps through all three, reading *By time* for the third.

**Dimmer at night.** Off to start, under Screen and battery: between two times
(22:00 to 07:00 to start) every brightness the cube uses is scaled to a
quarter, half or three quarters, and a finished Pomodoro flashes more softly.
The cube has no light sensor, so it follows the clock; without the time it
does nothing. No level is scaled below 3 of 255.

The pure decisions - the turn's grace, landing and held timer, the appearance
across midnight and with no clock, the night window and scale, the day
cameos - are in the core logic with host tests. All the host tests and script
checks pass and the sketch compiles with the pinned core; the image is
2,090,238 bytes, up from 2,082,222 for 1.8.0 built
the same way (7.8 KB larger). None of it has been run on a board: 4.6i to 4.6l and 5.16
in `docs/HARDWARE_TEST_PLAN.md` are the steps for it.

## 1.8.0

The web app and the focus lock. Nothing the cube stores changes: settings stay
on schema 22 and history on record version 5, so updating from 1.6 or 1.7 keeps both.

**On the cube's web app**

- **Pause, Resume and End session on Today.** The live timer has the cube's
  own controls as buttons, by the same rules as a phone shortcut's
  `POST /control` and with the same refusals - the menu open, a question on
  the glass, the cube moving - but signed in by the browser rather than the
  control token. The page shows the cube's answer under the buttons and never
  assumes it worked; without script the press returns to Today with the
  answer at the top. Starting a timer stays with the cube.
- **On a phone's home screen.** The app has a manifest and the mark as its
  icon, served from flash on routes versioned by the firmware like the
  stylesheet, so it opens standalone at Today. There is no offline mode: every
  page needs the cube.
- **Settings backup and restore**, on Device under *Keeping your settings*.
  One JSON file of every side, colour, target, break preset, rest day and
  reminder and every other setting you choose, with the schema it was written
  under - never the PIN, the setup password, Wi-Fi networks or passwords, the
  tokens or the calibration. A restore checks every field on the cube within
  the forms' ranges and changes nothing unless all pass; a file from another
  schema is refused, not converted. The download is streamed and the upload
  bounded at 8 KB.
- **Search on Help.** A jump list of sections as plain links, and with script
  a box that narrows the cards and answers as you type.
- `/focus.json` adds `side` and `colour`, so a consumer can tell which side is
  running and draw it in the glass's colour. The other fields are unchanged.

**Focus lock 0.7.0**

- **A list per side.** Each side uses the shared list or one of its own, and
  the lock follows the side the cube reports.
- **Breaks** open every site, unless *During a break* is set to the shared
  list.
- **The break badge** counts a break's minutes down in the break colour.
- **Firefox.** `focus-lock-firefox.zip` is built from the same source beside
  the Chrome and Edge zip; the browsers' differences are in `browser.js` and
  the packaging script. Release Firefox keeps an unsigned add-on only until it
  restarts; the lock's README says how to keep it.
- **It starts from its defaults.** After updating from 0.6.0 the lock opens
  its settings with no link: paste it and choose the lists again.

The image is 2,082,222 bytes, up from 2,041,054 for 1.7.0 built the same way
(40.2 KB larger, 17.6 KB of it the three home-screen icons). All the host
tests and script checks pass, the focus lock passes its scripted run, and the
sketch compiles with the pinned core. None of it has been run on a board, a
phone or Firefox: the smoke check for 1.8.0 and 3.6c to 3.6e in
`docs/HARDWARE_TEST_PLAN.md` are the steps for it.

## 1.7.0

Time and targets. Nothing is reset: 1.7 reads the same settings schema (22)
and the same history record version (5) as 1.6, so settings, history, the
marks and the signed-in browsers all carry over. Going back to 1.6 keeps them
too; 1.6 simply ignores the new choices.

- **Rest days.** On Sides, under the targets, tick the weekdays you rest. A
  rest day with no work neither breaks nor extends a streak, and is left out
  of *N of last 7 days*. Work on a rest day still counts towards the totals
  and the streak. On a rest day the standby rim draws no target and Today in
  the menu reads *Rest day*.
- **Weekly targets.** Each side can have a weekly figure in minutes, with its
  own switch. The dashboard's week tile draws a ring per side and History's
  week table gains a *Weekly targets* column. The glass keeps its daily rim.
- **The year at a glance.** History shows the last twelve months, one cell per
  day, shaded by work against that day's targets in the day ring's colours,
  with rest days marked. A tap, or the date field, lists that day's sessions;
  the same figures sit beneath as a table.
- **Patterns.** A History card, hidden until two weeks of history exist: the
  hours you focus most, the average unbroken run per side, Pomodoros stopped
  early by side, and each side this week against its four-week average.
  Sentences first, figures beneath.
- **The weekly review.** On the first day of your week, Today opens with last
  week in one card: work by side against its targets, the best day, the
  streak, the marks earned and a link to Sides. *Done* hides it until next
  week, in that browser only. The printed week carries the same card.
- `/summary.json` gains `countedDaysLast7`, `restDay`, and per side
  `weeklyTargetMinutes` and `weeklyTargetOn`.

**The best streak is kept as it was counted.** The best streak already in the
marks ledger was reached under the old rule, where every day counted. It is
not recounted with rest days; only streaks from now on follow the new rule.

**New reads of the history store.** The year and the patterns come from one
extra pass over the store, so History now reads it four times per load (five
with a day picked), and the printed week three times. Today reads it no more
often than before: the review reuses the summary the page already makes. How
long these take on a full store is a board check.

The image is 2,041,054 bytes, 31,144 more than 1.6.0 built the same way, with
global RAM unchanged. All the host tests and script checks pass and the sketch
compiles with the pinned core. It has not been run on a board: *Checks for
1.7.0* in `docs/HARDWARE_TEST_PLAN.md` are the steps for it.

## 1.6.0

**Flashing 1.6 onto a cube you already use starts it again.** Before you
flash, export your history as JSON (History, *Move your history to a new
cube*). Then, on the first start:

- **Your settings are reset.** The cube goes back to first-time setup: side
  names, colours and targets, Wi-Fi networks, reminders, the screen and power
  figures, the PIN and setup password, calibration and the glass's lessons are
  all set again. Battery learning is kept; it describes the cell, not a choice.
- **Your history is cleared.** The store is formatted once, with the marks and
  any timer that was open. The JSON export imports back once the cube is set
  up: every record from firmware 1.0 or later is accepted.
- **Every browser is signed out**, by the new PIN setup issues.
- **Going back** to 1.5 or earlier afterwards is first-time setup on that
  firmware too, since it does not know the new settings format.

This is the clean cut 2.0 starts from. Settings schema 22 is now the only one
the cube reads, and any other stored record - older, newer or damaged - is
treated as a new cube. History record version 5 is the only one read or
imported.

Schema 22 also holds the fields the rest of 2.0 needs, so no later release has
to change the layout. None of them has a control yet, and each is range-checked
on the device:

- rest days, one per weekday;
- a weekly target per side, with its own switch;
- the appearance as light, dark or *follow the time*, with the times light and
  dark begin - it replaces the dark switch, and *follow the time* is drawn
  dark until it is wired up;
- night brightness: a switch, its start and end, and how far it dims;
- a switch for Pip's cameos by time of day;
- the update notice.

Removed with it: every settings migration (schemas 4 to 21) and each frozen
older layout; the power presets of 1.0 and earlier and the old default side
colours; the old rotation map; the rules that treated an upgraded cube
differently from a new one (deep sleep, appearance, reminder intervals,
calibration, the lessons, Pip's remembered view); the history readers for
record versions 1 to 4, the legacy session card on History, the first timer
checkpoint format, the pre-version-3 export mark and the first sign-in table.
A new cube's hydration reminder is pre-filled at 30 minutes, as before.

The image is 2,009,910 bytes, down from 2,014,650 for 1.5.0 built the same way
(4.7 KB smaller). All the host tests and script checks pass and the sketch
compiles with the pinned core. It has not been run on a board: 1.1 and the
smoke check in `docs/HARDWARE_TEST_PLAN.md` are the steps for it.

## 1.5.0

The source is split into smaller files, one per web page and one per topic of
the core logic, so the larger changes planned for 2.0 can be reviewed file by
file. The split itself changes nothing an owner sees or stores: same pages, same
glass, same settings schema (21), same history record version (5). It passes the
host tests and the script checks, and compiles with the pinned core to an image
2.7 KB (0.13%) larger than the same code unsplit, from constants each page file now holds its
own copy of. It has not been run on a board: the smoke check at the top of
`docs/HARDWARE_TEST_PLAN.md` is the step for it.

Also in 1.5.0, the changes made since 1.4.0:

- **A nudge no longer pauses the timer.** It pauses when the cube is lifted:
  motion lasting a third of a second, three jolts within two seconds, or the
  cube at rest off the side it was timing. A firm tap or swipe on the glass,
  or a knock on the desk, leaves it running.
- **A dimmed timer keeps its full face.** Seconds, ring and all; only the
  backlight changes. The first touch on a dimmed timer still only brightens it.
- **History lists each day as an overview first.** Work against target,
  sessions, Pomodoros, breaks, paused time and work by activity, then **Show
  sessions** for the sessions and their timers. A timer's **Edit** now takes a
  start as well as an end, so it can be shortened from either side; **Remove**
  is the existing exclusion, still undoable.
- **Fixed: the cube froze on standby.** 1.4.0's swing, which turns the picture
  upright when the cube rolls onto a new wall, sends the picture a row at a
  time. A row with an odd number of pixels meets a bug in GFX Library for
  Arduino 1.6.7, which writes the odd pixel past the SPI controller's data
  buffer and into its control registers. That could stop the controller's clock
  and leave the cube waiting for the screen for ever. Every row is now an even
  width, held by a compile-time check. Found from a watchdog crash dump.
- **A frozen cube restarts itself.** The firmware loop now runs under the task
  watchdog. If it goes a minute without coming round, the cube restarts and
  records the crash, and the diagnostic report's crash dump names the code that
  held it (`docs/HARDWARE_TEST_PLAN.md` 4.6h). That is how the freeze above was
  found. Any hang still unknown now ends in a restart and a report rather than
  a stuck glass.
- **The cube says where it stopped.** Each part of the firmware loop records
  itself, with the screen and view, in memory a restart keeps. The next start
  logs where the run before ended, and so does the diagnostic report's list of
  restarts, even when the owner pressed RESET rather than waiting. Passes slower
  than half a second are logged with the part that took longest. So are each
  change of view, where each swipe landed, and the display palette being
  coarsened.
- **The Device page reports a crash restart** and links to the diagnostic
  report.
- **A knock no longer ends a pause.** A timer paused by a tap now resumes only
  from its **Resume** button. A tap anywhere on empty glass used to resume it,
  and a knock on the desk was enough to register as one.
- **Pulls go back the way they came.** The clock glance carries a bar at its
  foot and *End this session?* one at its top: push the clock back up, or pull
  the question back down, and the timer slides back in. Pulling the question
  down is the same as **Cancel**.
- ***End this session?* has room to breathe.** The *Focus session* eyebrow has
  gone from it and from *Ready to start?*, and the question has moved up, so the
  line saying what will be saved no longer meets it.

## 1.4.0

Pip, a small character in place of the face view; a livelier cube on USB
power; a picture that swings upright when the cube rolls; a way back in when
the network stops answering; and the focus lock's allow lists. It passes the
host tests and the script checks, and compiles with the pinned core. It has
not been run on a board: `docs/HARDWARE_TEST_PLAN.md` 3.3d to 3.3h, 3.6b, 4.5m
and 5.10 to 5.15 are the steps for it.

Settings move to schema 21: one field, `buddyFlags`, appended and set to zero,
so an upgraded cube has Pip as designed with cameos on and *When plugged in* at
*Livelier*. History stays on record version 5.

### Pip

- **The face view is Pip**, a small character rather than a machine showing a
  face: soft-edged eyes with shaded pupils, a breath that never stops, a gaze
  that keeps coming back to you, and blinks at a person's rate - about every
  6 to 14 seconds on a timer, 3 to 8 at rest, one in five a double.
- **Tap Pip** and it looks at you, smiles and hops; keep tapping and it
  giggles, and more than six taps in ten seconds earn a cross face. A tap on
  Pip no longer pauses the timer.
- **Moods**: deep focus after twenty minutes, wide-eyed in a Pomodoro's last
  minute, heavy-lidded on a low battery, drowsy on a quiet standby, and asleep
  at night or when standby dims on Pip - above a small clock rather than the
  dim clock.
- **Cameos**: Pip steps in front of the screen for at most a second and a half
  when a Pomodoro finishes, the cube is picked up or turned, a session starts,
  a break ends, a reminder arrives, the battery runs low, a session ends, or
  USB power arrives. *Buddy cameos* on Appearance turns them off.
- **Tilt the cube** and Pip's eyes lean towards the low side.
- **The cube remembers the view** each screen was left on - the timers' and
  standby's apart - and opens on it. A new cube starts standby on Pip.

### On USB power

- **When plugged in** on Screen and power, *Livelier* by default: Pip draws up
  to fifty frames a second and its pupils flicker at rest, the CPU holds
  160 MHz, the radio stays awake, the dashboard updates every two seconds, a
  running timer stays bright, and the cube never deep sleeps. The screen still
  goes off. *Same as on battery* turns it all off. The Device page says *On USB
  power* while the cube believes it is plugged in.

### Elsewhere

- **The picture swings upright when the cube rolls** onto a new wall, rather
  than snapping round in one frame: it starts where the old wall left it and
  eases upright over about a quarter of a second, half a turn a little longer.
  Nothing swings while the glass is dark.
- **Setup's sides step can start from an example**: Student, Freelancer,
  Software developer, Researcher or Remote worker. Choosing one fills in the
  four side names and which of them are Pomodoros and which count up; minutes,
  colours and targets are left as they were, and nothing is saved until the
  sides form is.
- **Focus lock 0.6.0: allow lists and site groups.** The lock now allows
  only the sites you choose while you focus, with a switch to block a list
  instead. Ready-made groups - Social, News, Video and streaming, Shopping,
  Games, Sport, Messaging, Google Workspace, Microsoft 365, Chat and meetings,
  Notes and projects, Code, Search and reference, Research papers and AI
  assistants - can be ticked in either mode, alongside sites of your own. A
  lock already set up keeps blocking its list until you switch. Allow mode asks
  the browser for access to every site, because any site may need to step aside.
- **Two menu entries take a tap.** **Device PIN** shows the PIN and *Tap for QR
  code*: tap the middle for a QR code your phone can scan to open the web app, with the PIN under it, so
  there is no address to type. On **Today**, each tap steps to the next side:
  its name and its time against its own target. The tap after the last side
  brings back the day. Not yet run on a board: `docs/HARDWARE_TEST_PLAN.md`
  3.3g and 3.3h are the steps for it.
- **A new licence: free for personal use, not for sale.** The software is
  now under the PolyForm Noncommercial License 1.0.0, and the documentation
  and enclosure design under CC BY-NC 4.0, in place of MIT. Building, changing
  and sharing a cube for non-commercial use is unchanged. Selling cubes, kits
  or the firmware needs an active
  [Trinkify3D commercial tier licence](https://makerworld.com/en/@Jameswatts1990).
  Copies obtained under MIT keep those terms.
- **Storage in the device menu reads properly.** It used to say *Not
  measured yet* on any cube whose store was under one percent full - most of
  them - because it took 0% for a missing reading. It now reads *Under 1%
  full*, with a second line giving the space left (*888 KB free*), how far back
  history reaches once the oldest sessions have gone (*Kept from 3 Mar*), or
  that the cube has stopped saving. The figure is measured each time the menu
  opens.
- **The menu nudge is gone** (pull request #57). Turning the cube on the
  desk no longer steps the menu: it was not reliable on the board and
  confused people reaching for the ring. Tap the rim to choose an entry, as
  before. With it goes the exemption that let a turn on the desk pass as
  stillness, so any movement with the menu open pauses the timer behind it,
  as it did before 1.3.0.
- **Battery time left that settles** (pull request #56). The estimate is now
  measured on the fractional charge, a minute at a time, comparing only
  readings taken under the same backlight load, so a slow drain such as
  Longest battery gets a figure instead of *Estimating*. A first measured
  figure comes about ten minutes after a restart, wake or unplugging. Until
  then the cube uses the drain it has learned for the screen setting in use,
  kept through restarts and sleep.
- **The battery card on Device** says whether it is quoting a measured or a
  learned figure, gives the drain rate and the voltage, and how long the last
  charge lasted from 90% or more.
- **The browser warns when the battery is low**, at the same points as the
  glass: below 20%, a coral chip under the live timer and a note at the top of
  **Today**; at the cut-off, the note turns red; after the battery has closed
  a session, a red note says when and that it was saved. `/live` carries the
  same level for scripts.

### A way back in when the network stops answering

Not yet run on a board: `docs/HARDWARE_TEST_PLAN.md` 3.3d to 3.3f are the
steps for it.

- **Three taps on WiFi status raise the setup network on its own**, with the
  saved networks paused so the one radio stays on its channel and a phone can
  find it. It works from offline mode and from a cube on a network. The clock
  reads *Setup network on*; one tap on WiFi status ends it.
- **A phone on the setup network comes first.** During an ordinary recovery
  window, the cube stops trying its saved networks while a phone or laptop is
  joined to the setup network, and starts again when it leaves.
- **Honest reasons.** A handshake that never finished now reads *Password or
  signal* rather than *Password refused*: a wrong password usually causes it,
  but so does a weak signal. *Password refused* is kept for a network that said
  no. The setup check and the Device page say the same.
- **About** shows a code for the installer site's help with one tap, and
  restarts the cube with two. The installer page has a new section, *Help with
  a cube that is already set up*, which the code opens.

## 1.3.0

Lit reminder icons drawn the way the marks are, five lessons from the Watch, a
standby that follows the cube's walls, sessions grouped by day, and a factory
reset. It passes the host tests and the script checks, and compiles with the
pinned core. It has not been run on a board: `docs/HARDWARE_TEST_PLAN.md`
1.5a, 4.5h to 4.5l, 4.6f and 4.6g are the steps for it.

Settings stay on schema 20 and history on record version 5, so the upgrade
moves nothing. A new cube starts in the dark appearance; a cube that is
upgraded keeps the appearance it had.

### On the glass

- **Lit reminder icons** (pull request #54). The four life-support icons are
  drawn as small lit scenes under the marks' one light, shaded in their
  reminder's colour with the lit side near white, and the pulse shows round
  each figure and through the eye. The manual bell's shadows follow whatever
  colour the owner picks. The stretch figure is redrawn, with tapered limbs
  and the head clear of the arms.
- **The dimmed timer is a simpler face** (pull request #52). Whole minutes, a
  thin ring for countdowns, no hints or view dots, and one repaint a minute. A
  touch on it only wakes it, so it never pauses by accident.
- **The cube turns the menu.** With the menu open, turning the cube on the desk
  steps one entry per 10°, and the turn no longer pauses the timer behind it.
- **Edges that pull are marked.** A small grabber sits in the top and bottom
  swipe bands, and until both rim pulls are learned the face bounces a little
  towards each in turn.
- **Each finish has its own light.** Work done flashes three pulses as before;
  a finished break swells once, in the same length of time.
- **Short look, then long look.** Pomodoro complete opens with *Complete*, the
  activity's name and *Tap or lift for choices*, with no buttons. Lifting the
  cube or tapping it brings them up, and that first tap chooses nothing.
- **The day rim follows the walls** (pull request #49). Each counted side owns
  the quarter of the rim beside its own wall and fills it against its own
  target, on whichever wall the cube stands.
- **A Wi-Fi mark replaces the status dot** on the standby clock and face: arcs
  lit for signal when online, a grey fan with a red cross when not. Standby's
  view dots move up for clear glass above the rim, and the storage mark is a
  little smaller to make room.
- **Dark is the default** on a new cube.

### In the web app

- **Recent sessions are grouped by day** (pull request #51). Each day is one
  card under the day's ring, slot for slot the standby rim, with its work
  against its targets. Each session leads with its work rather than wall time,
  with a strip of its timers in their sides' colours, breaks in mint and idle
  hatched. Only sessions that ended automatically are flagged. The dashboard's
  Today's sessions uses the same rows.
- **The marks case starts closed** (pull request #50), showing the latest mark
  on each ladder, and opens into both ladders in full. Links from Today and
  Help arrive with it open.
- **Factory reset** (pull request #53). A fold at the foot of the Device page
  erases everything but the firmware - settings, PINs, Wi-Fi, history, marks,
  the kept log and the crash dump - and restarts into first-time setup. It
  asks for a ticked acknowledgement and *RESET* typed, then a last check that
  states the cube's export state, and it is refused while a session is open.
- **The reminder icons on the web** are the glass's own art, in the setup
  wizard, the Settings reminder fold and `/help`.
- **Sides:** a side with Pomodoro off steps its daily target by 15 minutes with
  plain −15 and +15 buttons.

### Under the hood

- `Connectivity`'s *A running timer* and life-support `/help` cards are built
  with `+=` in place of `operator+` chains.
- `verify_markart.py` now checks `LifeArt.h` as well as the marks.
- The image grows to about 62% of the app slot, 11 KB of it the reminder art.

## 1.2.0

Marks to earn and keep, daily targets on the glass, a setup that teaches a
session by running one, and a diagnostic report an owner can send back. It
passes the host tests and the script checks, and compiles with the pinned
core. It has not been run on a board: `docs/HARDWARE_TEST_PLAN.md` 1.1b, 1.5,
3.7, 3.13, 3.14, 4.1a, 4.5e to 4.5g and 4.6a to 4.6e are the steps for it.

Settings move from schema 19 to 20 for the per-side target switch; the
migration leaves every target on and moves nothing else. History stays on
record version 5. A cube on 1.2.0 cannot go back to 1.1.0 without first-time
setup, because 1.1.0 does not know schema 20.

### On the glass

- **Marks** (pull request #45). Hours of tracked work earn crystals, from
  Halite at 10 hours to Gold at 2,500; completed Pomodoros build a cairn, from
  three stones at 10 to nine at 2,500. Two Marks views follow the face, a
  sideways drag steps through all four views, and an upright drag browses the
  marks. The next one is drawn dimmed with the distance to go, and Pomodoro
  complete and Saved say *New mark* when a record crosses one. Excluding a
  timer can take back a mark it alone carried. `/help` draws them.
- **Daily targets on the glass** (pull request #44). Each side with a target
  gets its own slot round the standby rim, in its colour, filling as the day's
  work comes in. **Today** in the menu shows the day's work against the total
  target and how many targets are met. It takes Restart's place, which moves
  to the browser.
- **No timers outside a session** (pull request #42). Turn-to-start is gone:
  setting the cube on a side from the clock starts nothing, and **Start
  session** is the only way in. Resting on the base opens the break picker at
  once, with no count before a length is chosen. The Starting count says *Tap
  to cancel*, and a tap discards it with nothing written.
- **Lessons and a summary** (pull request #41). Six hint lines, such as *Lift
  to cancel*, each retire after two uses; cubes already set up start with
  them learned. Ending a session shows its tracked work against wall time for
  15 seconds.
- **The menu**: End session sits at twelve and Sleep now one clockwise of it.
- **Sleep now takes two presses.** The menu opens on it when nothing is
  running, so a stray press after the long press put the cube to sleep. Like
  **End session** and **Restart**, the first press arms it (*Tap twice to
  sleep*, then *Tap again to sleep*), and a press that would be refused says
  why at once. Hold to sleep is unchanged.
- **The light face** follows the appearance: on paper, in ink, with the
  activity's colour as a rim.
- **The boot fade now actually plays.** The 1.4 s fade-in from 1.1.0 timed
  itself from a moment later in the loop pass than the clock it was compared
  against, so it counted as finished on its first pass. The glass came up at
  full brightness on every start and every wake from deep sleep. The ground
  dip had the same fault, so it never showed either. Both now time from the
  flush (`elapsedSince()` in `CoreLogic.h`, with a host test).
- **Waking from screen off: the panel no longer sleeps.** On 1.1.0 the
  blacks still came up red when a fully dark cube was tapped back to its face,
  even with the frame sent again after the panel woke. A dim has never shown
  it, and a dim leaves the panel running, so screen off is now a dim taken to
  zero: the backlight goes out and the panel stays awake. It may cost a little
  standby current, which has not been measured. Not yet run on a board:
  `docs/HARDWARE_TEST_PLAN.md` 4.1a is the check.

### In the web app

- **Setup teaches a session.** Steps 3 and 4 preview the chosen side on the
  glass, sped up, and a new step 6 of 7 runs one practice session with nothing
  recorded. It can be skipped. `/help` opens with a session drawn frame by
  frame in the owner's own timings, and three of its cards can put the real
  screen on the glass for ten seconds.
- **Sides** sets the daily targets with − and + buttons a Pomodoro at a time,
  a day-target ring that updates as you type, each side's share of the day,
  and an **On** switch that takes a side out of the day without losing its
  minutes.
- **History** has the marks shelf: both ladders in full, earned marks with
  their dates. **Today** shows the next mark on each ladder.
- **Device** gains **Restart cube**, which saves a running timer first, and
  **Sync time now** moves into the Time card. The focus link is a tip card,
  as on Today.
- **Setup step 5 and Sides: the calibration buttons are spaced again.**
  **Recalibrate** and **Continue** were touching on the last setup step. On
  Sides, the Capture button and *Start again* each sat in a box inside the
  calibration card.

### Installing and reporting problems

- **The installer walks through every window** (pull request #38), with a
  drawn figure of each, separate paths for a new cube and an update, what an
  update keeps, and the dialog's own error messages in troubleshooting.
- **A diagnostic report** (pull request #46). Device → **Diagnostic report**
  copies a plain-text report to paste into a GitHub issue: firmware, board,
  memory, storage, recent starts and their reasons, the last crash and a log
  kept across restarts. It leaves out network names, addresses, the PIN,
  passwords and activity names. A new bug-report template asks for it.
- **A board check.** At start the cube looks for this board's touch and
  motion chips; if neither answers, the start screen says **Unknown board**.
- Releases now carry the firmware's `.elf`, so a crash backtrace can be
  decoded.

### Under the hood

- **The history store keeps about a tenth more.** Segments were sealed once
  they passed 48 KB, so every one ran a few hundred bytes into a thirteenth
  4 KB flash block and occupied it whole. They are now sealed just short of
  twelve blocks (`HISTORY_SEGMENT_BYTES` in `CoreLogic.h`, with a host test),
  which lifts the history the 2 MB partition holds from about 1.55 MB to about
  1.7 MB. Segments written by earlier firmware keep their extra block until
  they are deleted in turn. Exports from either size import as before.

## 1.1.0

Glass down to sleep, swipes that follow the finger, a boot and wake that come
up out of the dark, and a pass over **Larger text** that leaves nothing cut,
clipped or crowded on the glass. It passes the host tests and the script
checks, and compiles with the pinned core. It has not been run on a board:
`docs/HARDWARE_TEST_PLAN.md` 2.7b, 4.1a, 4.3c2, 4.5b, 4.5c and 4.5d are the
steps for it.

Settings stay on schema 19 and history on record version 5, so the upgrade
moves nothing.

### On the glass

- **Glass down to sleep.** With no session open, resting the cube on its glass
  for three seconds puts it to sleep by the same path as **Sleep now**. With a
  session open it never sleeps: the glass only goes dark over the paused timer,
  and lifting the cube wakes it. `/help` draws it.
- **Swipes slide rather than cut.** Past the slop the picture follows the
  finger: the face in from the side, the clock down from the top, the end
  question up from the bottom. A flick still needs half a fingertip, a slow
  drag a whole one, and a drag short of that settles back - a free peek. Over
  a timer only the inside of the ring moves. The menu deals its ring in
  clockwise from twelve over 180 ms.
- **A change of ground dips the light.** A frame that swaps a paper screen for
  an ink one, or back, arrives under a short dip of the backlight rather than
  a hard cut.
- **The boot page fades in.** The brand mark is drawn with the backlight off
  and rises over 1.4 s; a set-up cube holds the page for 2.4 s rather than
  1.8 s so the mark is seen lit. The backlight now steps in 12 bits, so the
  dark end of the fade has no visible steps.
- **Waking from deep sleep no longer lights a black screen first.** A tap on
  a sleeping cube restarts it, and the glass used to come up straight after
  the panel was reset, over plain black, for as long as the rest of the start
  took. It now stays dark until the boot page has been drawn, then fades it
  up out of the dark. This follows a report of the blacks showing red for a
  few seconds on waking a dark cube; it has not yet been run on a board, and
  `docs/HARDWARE_TEST_PLAN.md` 4.1a is the check. The serial log now times
  each wake (`[panel] ... init done`, `first face sent`, `backlight may
  rise`) so a tint that survives can be traced to the wake that showed it.
- **The away line gives figures.** *Away over five minutes* is now *Away over
  5 min*. The written-out wording ran past the row at some windows even at the
  standard size (*seven minutes* needed 201 px of 190).
- **Larger text** no longer runs anything off the glass or cuts a value short:
  - the away line reads *Away 5 min*, and calibration names a side briefly -
    *above the glass* for *the wall above the glass*;
  - the menu's value row keeps the smaller face for a value that would not go
    whole at 12 pt, so an address such as 192.168.100.200, the MAC address and
    the battery estimate are never cut to *..*;
  - rows that met at 12 pt are moved apart: standby's battery and network
    notices and *Charge to start*, the questions on **Ready to start?** and
    **End this session?**, the setup address, the network under *None known*,
    and *Ends session* on hold to sleep;
  - the running and ten-second faces set the activity name in the body face,
    fitted to its row.
- At the standard size *will be saved* on **End this session?** moves two rows
  down, clear of the question.

### In the web app

- Buttons ease their hover lift and sink while pressed, a live panel that
  loses the cube fades rather than snapping grey, a status sentence after
  saving drops in, and a corrected history card is tinted once. All of it is
  off under reduced motion.

### For developers

- `tests/glass_render_test.py` compiles the unchanged `AppController.cpp` on
  the host against stand-ins for the board, draws every screen in both text
  sizes, and fails on a `[ui]` clipping warning, ink past the glass, two lines
  touching, text on a pill it does not label, or a value cut with *..*. CI and
  `scripts/verify_all` run it.
- `scripts/check_layout.py` samples the lines built at runtime (the away line
  at every window, each side's wording) and fails a menu value the row would
  cut.

## 1.0.1

A polish release: the menu ring merged after 1.0.0, a fix for the finished
screens, and simpler Settings and Device pages. It passes the host tests and
the script checks, and compiles with the pinned core. It has not been run on a
board: the finished-screen fix rests on a threshold that only a board can
confirm, and `docs/HARDWARE_TEST_PLAN.md` 3.7b is the step for it.

Settings stay on schema 19 and history on record version 5, so the upgrade
moves nothing. One thing reads differently: Screen and battery now has three
choices, and a cube left on 1.0.0's **Brighter screen** keeps its figures and
reads *Custom* until one of the three is picked.

### On the glass

- **Picking the cube up to answer a finished screen no longer starts another
  side.** Held up to be read, the cube looked as if it rested on whichever face
  pointed at the floor - glass-up, the break side - so Pomodoro complete gave
  way to another side's countdown in the hand. On Saved, Pomodoro complete,
  the break selector and Break over, a turn now counts only once the cube is
  set down square on the new face; until then the screen stays and its
  buttons answer it.
- **The menu ring** (pull request #31): Sleep now sits at twelve o'clock, the
  two WiFi entries sit together, and the rows clear the Close pill. The menu
  opens on Sleep now, or on Screen while a session is running.
- **Hold to sleep**: keep holding after the menu opens and the ring fills
  from twelve over three seconds; let go once it is full to end any session
  and sleep, or let go early to keep the menu. `/help` draws it. A finger
  held that long on the touch controller is still to be confirmed on a board
  (`docs/HARDWARE_TEST_PLAN.md` 2.7a).
- **Screen** in the menu cycles three brightness choices, as Settings does.

### In the web app

- **Settings** is five folded groups - Appearance first, then Screen and
  battery, Timers, Pausing and walking away, and Life support breaks - each
  saying how it is set before it is opened. Larger text moved to Appearance,
  the notes under each control are shorter, and the rarely changed reminder
  options sit under **More options**.
- **Screen and battery** offers three choices - Longest battery, Balanced and
  Brightest - the same three setup offers.
- **Device**: Wi-Fi, Automation, Security and Signed-in browsers are folds
  like History's **Your data**, and the one you have just used opens again
  with its result. The focus link sits above them. The cube's name on the network, its MAC
  address and its setup network moved into the Wi-Fi fold, and networks 2 to
  4 fold away until one is saved.
- The webhook's JSON example and the control address stand in their own
  blocks and wrap on a phone, rather than running off the card.
- **Help** explains an unanswered finish in one answer instead of a section
  with a minute-by-minute figure, and its Settings links open the right group.
- **Today**'s button reads **View history**; with every side switched off it
  points to Sides rather than Settings.
- **Sides** names the base **Side 5 (Breaks)**.

## 1.0.0

The first full release, from a review of the cube by ten kinds of owner. It
passes the host tests and the script checks, and CI compiles it. On a board,
the owner has confirmed that touch wakes the cube from deep sleep, that the
dimmed timer reads at a glance, and that the standard mounting puts the USB-C
edge on side 3. The rest of `docs/HARDWARE_TEST_PLAN.md` - the upgrade from
0.15.0 first among it, and true black on waking from dim - has not yet been
run on a board. Battery runtime has not been measured: the hours given are
estimates and say so.

Settings move to schema 19. An upgraded cube keeps every setting and takes
the defaults for the new ones; deep sleep stays as it was, and is on only for
a new cube. History records move to version 5. Existing records are read as
they are, and the corrections below are appended rather than written over.

### Why the version moved

1.0.0 rather than 0.16.0: every action the review planned has landed or been
decided against, the settings and history formats are the ones this release
means to keep, and the installer now publishes only on a release tag.

### On the glass

- A **12-hour clock**, day-first or month-first dates, and the week starting
  on the day you choose. Set in the setup wizard or on Settings.
- **Larger text** on the running faces, with the rows moved so nothing
  crowds the rim.
- A small battery mark on standby below 20%, beside the connection mark.
- **Quiet hours**: an unanswered finish waits silently until they end.
  **Insistent finish** flashes an unanswered finish every minute from the
  first, and reminders can run **outside sessions** too, inside working hours.
- **Stay dark while carried**: after a minute of movement with no session
  open, the glass stays dark, a face it lands on starts nothing and it stops
  looking for its network, until it has rested for a minute.
- The dimmed timer drops to 30 of 255, the level confirmed on a board for a
  glance across a desk.
- Waking the screen re-sends the frame, so black is black rather than a red
  purple.
- The standard side map now assumes the USB-C edge on side 3, as a built cube
  has it. A cube that was calibrated keeps its calibration.

### Networks and set-up

- **Four saved networks**, tried with the last one joined first. Where none
  of them is in range, the standby face says **No known network here** while
  the setup network is up, so the network where it is now can be added.
- The setup network takes the browser's clock, so a cube with no internet
  still knows the time.
- The wizard asks about the cube's habits as its own step: count down in
  Pomodoros or count up, keep a running timer readable across the room, and
  the reminders. The clock format, date order and week start are preselected
  from the browser's language.

### History

- **Exclude** a timer that should not count, **restore** it, **trim** its
  end, and add a **note** to a session. Each is honoured in every total and
  export, and survives an export and import.
- The daily summary export takes this month, last month or two dates.
- `/history?print=week` is the week on paper.
- A rename warns that the old name's history stays under the old name.

### In the web app

- One scale for spacing, type and radii, held there by a CI check, and a
  contrast table for both appearances.
- The dashboard leads with the live panel, its hero ring is today against
  your targets, and its figures count the timer that is running. It stops
  asking the cube for updates while its tab is hidden.
- Pages reflow at 320 px and follow the browser's own text size: the live
  face and the rhythm dials are sized in `rem`, and the figure tiles stack
  on the narrowest screens.
- Help draws every gesture, screen and side, explains client isolation, and
  has new sections on carrying the cube and on starting when starting is the
  hard part.

### Automation

- `POST /control` can start a side from afar. The cube refuses, and says
  why, when the menu is open, a question is on the glass, a timer is already
  running or the side named is not the one on the desk.
- `summary.json` gives today, this week, each side and the streak.
- The user guide has recipes for every control command and read. A webhook
  over HTTPS was measured and deferred; a local relay is documented instead.

### In the box

- `card.html` is now a two-sided quick start, nothing below 14 pt: set-up on
  the front; the sides, the gestures and where the PIN is on the back.
- The README names where to get a body, a cell with a protection circuit,
  and what a build costs; the user guide says how to mount the board.
- The installer and README give a path for a computer without Chrome.

### Focus lock 0.5.0

- One silent notice when a Pomodoro completes and when a break is over.

## 0.15.0

Easier focus set-up. It passes the host tests and the script checks; it has
not been run on a board or on an iPhone. Settings and history are unchanged.

It also carries the second polish round merged after 0.14.0: the Pomocube
name, the folded History data cards and the **Set up focus** button on Today.

### In the web app

- **Focus link** now has a step-by-step guide, with a picture, for each way of
  using it: the browser add-on, an iPhone Shortcut and an NFC tag.
- On iOS 27 or later, **Copy prompt** gives a ready-made description, with
  your link already in it, to paste into a new shortcut.
- The guides and pictures are served from flash, so the larger page costs the
  cube no more memory than the old one.

### Focus lock 0.4.0

- Download it as `focus-lock.zip` from the installer site rather than copying
  a folder out of the project.
- Its settings open as soon as it is installed, as two numbered steps, with a
  starter list of six sites to edit. Rarely changed options are under
  **More options**.

## 0.14.0

This release adds the web polish, the menu that stays put and longer
reminders (pull request #2). It passes the host tests and the script checks;
it has not been run on a board, and the checks it needs are listed under
"Hardware-dependent checks still required" in `README.md`.

Settings move to schema 18, which adds how long a reminder stands on the
glass. Existing cubes keep every setting and take the new 10-second default.
History records are unchanged.

### Why the version moved

The cube's stylesheet is served from `/style.css?v=` and the version, and
browsers keep it for a year. 0.14.0 is what makes them fetch the new sheet:
without the bump, a browser that had opened the app before would show the new
pages with the old styling.

### On the cube

- Moving the cube no longer closes the menu. A running timer pauses behind
  it, and closing the menu lands on the paused timer.
- **Show each reminder for**, in Settings: 10 seconds by default, 3 to 60.
  Reminders used to last 2.4 seconds.
- Reminder names go onto two rows before they are shortened, so *Screen break*
  and *Hydration break* are no longer cut to *Screen..* and *Hydration..*.

### In the web app

- One navigation bar on every width, with a flat gear on Settings.
- A **Focus link** page at `/focus` to copy and test the link, with setup
  steps. Today points to it until the link has been used.
- Help's facts are a grouped list of questions rather than cards.
- Wider pages on large screens, tighter spacing on phones, and a consistent
  gap under every box so buttons never touch it.
- Shorter copy on Settings and Help; the footer is the name and version only.

## 0.13.0

This release adds batches I and J to 0.12.0: clock changes shown in the
exports, one summary row per day, three more time zones, and what Waveshare's
schematic says about the board. It compiles with ESP32 core 3.3.11 and passes
the host tests and the script checks, but it has not yet been run on a board.
[`docs/HARDWARE_TEST_PLAN.md`](docs/HARDWARE_TEST_PLAN.md) is the checklist.

Settings stay on schema 17. History records move to format 4; older records
are still read, and nothing is rewritten.

### Before you flash

- The web address is still `http://pomocube.local/` on every cube.
- A file of history exported from 0.13.0 can be imported by 0.12.0, which
  ignores the new end-of-session offset.
- If you read the CSVs with a script, note the new last column below.

### Clock changes in the exports

A session that runs across a change of the clocks now records the offset it
ended in. The full and work CSVs gain an `end_utc_offset` column, added last
so no existing column moves, and `end_local` is given in that offset. An
ordinary session's record is unchanged in size.

### One row per day in the summary

`/export-summary.csv` used to repeat a day when its sessions were far apart in
the store, such as a timer recovered after a power cut. Each local day, side
and name now has one row. The export holds a few kilobytes while it runs; if
the cube cannot spare them, it says so instead of sending a partial file.

### Cairo, Jerusalem and Santiago

The time zone list gains Cairo, Jerusalem and Santiago, whose clocks change
at midnight or later. They were checked against the C library's source, not
yet on a cube: [`docs/HARDWARE_TEST_PLAN.md`](docs/HARDWARE_TEST_PLAN.md) 3.1a.

### What the board has and has not

The hardware notes now give what the schematic settles: USB-C reaches the chip only
through the CH343P serial bridge, so the USB Mode setting has no effect; there
is no 32 kHz crystal, no power switch, and no buzzer or motor fitted; the
charger (ETA6098) charges at 1 A, has no status line to the chip, and there is
no protection circuit on the board, so the cell's own protection is the only
one. With USB plugged in the cube runs from USB, not the cell.

## 0.12.0

This release puts everything since 0.10.0 on `main` together: the five batches
of 0.11.0, the screen going dark when nobody is there, the setup explainer, and
the last two parts of item 8. It compiles
with ESP32 core 3.3.11 and passes the host tests and the script checks, but it
has not yet been run on a board. [`docs/HARDWARE_TEST_PLAN.md`](docs/HARDWARE_TEST_PLAN.md) is the checklist.

Settings move to schema 17: 16 gives the glass an off, 17 moves side 1's
colour. Both are carried over on first boot from 0.10.0 or 0.11.0.

### Before you flash

- The web address is still `http://pomocube.local/` on every cube, so
  bookmarks and the focus extension need no change. (0.11.0's notes described
  a name per cube; that was reverted before either release reached a board.)
  The setup network now carries four characters of the board's MAC,
  `POMO-CUBE-XXXX`, in place of `POMO-CUBE-SETUP`.

### The glass dims, then goes dark

With no timer running, the clock now dims within minutes and the screen
switches off after a while longer, as the power choice says. A running timer
never goes dark. A touch, a lift or a turn brings the screen back, and the
touch that wakes it does nothing else. Owners on a named power choice move to
its new figures; figures you typed are kept.

### Targets a finger can find

Every button on the glass now answers at least 9 mm (68 px) each way, up from
about 7 mm. The buttons are drawn the same size; the area around them that
counts as a press is larger, and a press between two still goes to the nearer.
The menu's **Close** no longer loses its lower half to the ring around it.

### Side 1 is not a break

Side 1 used to ship in mint, the colour of every break, so on a new cube the
two looked the same. It now ships apricot. A cube whose side 1 is still mint
moves to apricot on the update; a colour you chose is left alone, and a break
is always mint.

### Setup explains its choices

First-time setup opens with an animated welcome, lists every UTC offset
(part-hour zones included) and preselects yours from the browser, shows what a
Pomodoro side and a timer side do before you choose, and puts the three
reminders on switches with their intervals beside them. The reminder icons
(stretch, water, screen break) are redrawn on the cube and on the web.

## 0.11.0

This release gathers the five batches of work from the second user-journey
review. It compiles cleanly with ESP32 core 3.3.11
and has passed the host tests and the script checks, but it has not yet been
run on a board. Read "Before you flash" below first.

Settings move to schema 15 and history records to format 3. Both are carried
over on first boot, and older records are still read. The focus extension moves
to 0.3.0.

### Before you flash

- The web address is still `http://pomocube.local/`, so bookmarks and the
  focus extension need no change. The setup network now carries four
  characters of the board's MAC, `POMO-CUBE-XXXX`, in place of
  `POMO-CUBE-SETUP`.
- Signed-in browsers carry over only if setup was complete before the update.
  A factory reset now signs every browser out, as it always should have.
- Every item below still needs checking on a real cube. The review's
  "Needs a board" lists say what to try for each batch.

### The computer hears every wait

When the cube asks "Still on?", it now tells the computer: the live feed, the
focus feed and the webhook all report an `asking` phase, the extension shows a
notification, and the dashboard says so in its tab title. The webhook remembers
the last phase it actually delivered, sends it again after a failure or a
restart, and Device shows the last attempt with a **Send now** button.

### Honest idle time and overtime

"Still on?" shows when you were last seen. If you press End, or leave the
question unanswered, the timer closes at your last touch or movement rather than
at the moment it asked, and the record's end time agrees. An unanswered close is
marked as not confirmed. On the completion face, overtime is no longer cut short
by the session timeout. Keep files whole minutes, so the pill and the record
match, and a press in the first second after "+5 minutes" turns into Keep is
ignored. Both "+5" and Keep now stand side by side once Keep is offered.

### Export an accountant can use

The CSV gives exact seconds, minutes, and hours to four places, the UTC offset
of each record, and a byte-order mark so spreadsheets read accented names
correctly. Two new exports sit beside the full one: a work-only CSV and a
summary of each day by activity. Extensions are no longer counted as Pomodoros.
Records say `ended` or `kept` when you made the choice and `interrupted` only
when something else did. Charts are keyed by side and name, so renaming a side
no longer merges its history.

Timers that cross midnight are split between the two days for today's figure and
the streak, and past days stay where they fell when you change time zone. If a
record could not be saved after a finish, the cube retries, and it no longer
records a recovered timer twice. The storage warning offers **Export now** and
gives the date of the last export, and after old history is trimmed the menu
says how far back it goes.

### Time and networks away from home

The time zone is installed at boot, so offline clocks and records are right.
Mexico City and the Azores are corrected and fourteen zones added. Setup
suggests your browser's zone. A clock that only a browser has set can be
corrected by a later browser, while a network clock cannot be overridden. A
timer started before the clock was known gets its start time filled in once it
is.

Each connection attempt tries both saved networks, and a cube carried in
back-off tries again as soon as it is set down. A new network on Device is
tried before it replaces the old one, which is kept if the new one fails. Device
and the menu say why the cube is offline. The setup-saved page gives the cube's
name, address and PIN, and warns that you will sign in a second time.

The README gains a section on installing from the browser and a card for the
box. The installer is at `https://jameswatts1990.github.io/pomocube/`. There
is a new help section on university and office networks, with the cube's MAC
address on Device and in the menu.

### The glass

The break side offers a long break first when one is owed and resets the cycle.
Turn-to-start ignores the break side and disabled sides, and a session opened
by a turn that never established a timer closes without leaving a record.

Side colours have a floor so they stay readable. The status dot has a shape as
well as a colour. Large activity names are an option. The timer's brightness is
a level rather than on or off. The menu has a **Close** pill and closes itself
after a minute untouched. The switch offer can wait longer or not at all. Boot
errors use a readable colour. The dashboard updates in place when the phase
changes instead of reloading.

A new gentle start setting runs the first Pomodoro on a side for ten minutes
and offers **+10 minutes** in place of a break. When the battery closes a
session the cube now says so, and it will not start a new session at critical
charge.

### Shared desks and automation

After three wrong PINs, each further try waits longer, up to five minutes, and
the wait is shown. A revealed password on the menu hides after 30 seconds. Device
lists the signed-in browsers and can sign each one out, and **New PIN only**
changes the PIN without touching the setup password or the focus link.

`/control` now answers `409` with a reason when the glass cannot act on a
command, for example while the menu is open or a question is on the glass,
instead of accepting it and doing nothing. No stale command is kept waiting. The
focus extension says plainly when the cube cannot be reached and whether the
focus lock is off.

### Not in this release

The daily history index waits until the summary scan has been timed on a board.
HTTPS webhooks with a shared secret wait on a heap measurement. Touch target
sizes and the colour difference between the break side and side 1 are
unchanged.
