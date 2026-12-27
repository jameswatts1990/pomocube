# Pomo Cube user-journey review (firmware 0.8.0)

Scope: whether the cube does its job across a real working day, for the people
most likely to buy it. This complements `UX_REVIEW.md`, which covers touch,
gestures, layout and copy on the glass. Where that review already has a finding,
this one refers to it rather than repeating it.

Method: the product rules, the README, and the code at `74bd31c`
(`AppController::updateOrientation`, `updateFocusSession`, the `/live` and
`/focus.json` handlers, the history export, the radio power policy, the release
build and the focus extension). No physical board was used, so anything about
feel or battery life is a prediction from the code.

---

## The verdict

The engineering is unusually careful. The experience is careful to a fault. The
cube's promise is *turn it to focus*, but at the moments people reach for it
most, turning is not enough:

1. **It asks too often.** Starting the day takes two taps before turning does
   anything. Turning to another activity mid-timer needs a tap. After a break,
   turning does nothing at all. Each of these is defensible on its own, but
   together they turn a physical object into a sequence of confirmations.
2. **It goes quiet when it matters.** A finished Pomodoro waits silently on a
   glass the owner is not looking at. The wait is not tracked, and after 30
   minutes the session ends on its own. Nothing reaches the computer, the phone
   or the browser tab.
3. **It loses trust at the edges.** A firmware update wipes everything, a flat
   battery loses the running timer, and taking the cube away from home Wi-Fi
   cuts battery life to about a third and leaves the cube broadcasting its setup
   network.

Fix those three themes and most of the jank goes with them. The persona
sections below show where each one hurts and what to do about it.

---

## Ship blockers found along the way

These are not UX polish. Each one loses data or trust on day one.

### B1. Updating with the browser installer wipes settings and history

The installer tells owners to leave **Erase device** unticked when updating, so
that settings and history are kept (`web/flash/index.html:174`). That does not
work. The release image is Arduino's `merged.bin`, which core 3.3.11 builds with
`--pad-to-size {build.flash_size}`. The local `build/ESP32_S3_Pomodoro.ino.merged.bin`
is exactly 16,777,216 bytes, and the manifest flashes it at offset 0. The padding
writes `0xFF` over NVS (settings, Wi-Fi, PIN, calibration) and over the LittleFS
partition (all history). Every update is therefore a factory reset, whatever
the owner ticks.

**Fix:** publish two manifests. *Install* keeps the merged image. *Update*
flashes only the bootloader, the partition table, `boot_app0` and the app at
their own offsets (`0x0`, `0x8000`, `0xe000`, `0x10000`), which ESP Web Tools
supports through multiple `parts`. Add a release check that fails if the update
manifest's parts reach the NVS or SPIFFS offsets. Test it on a board with
history on it before the first public update.

### B2. A running timer is lost on power loss, reboot or crash

A timer is written only when it closes. Nothing is saved while it runs. A
two-hour open-ended timer that is running when the battery dies, the board
browns out, the watchdog fires or the owner chooses **Restart** leaves no
record at all. The session summary is lost too. The README models about 19
hours of runtime, and there is no low-battery warning on the glass, so the
battery running flat mid-timer is the expected way for this to happen.

**Fix:** checkpoint the open timer (session id, side, start, tracked ms) to RTC
memory every minute and to NVS every five. On boot, close any checkpointed
timer as interrupted at its last checkpoint. Separately, add a battery glyph to
standby and the running face at 20%. At about 3.45 V, close the timer
gracefully before the brown-out does it.

### B3. Decide on OTA updates before the first unit ships

The partition scheme is *Huge APP (No OTA)*. Changing the partition table later
is itself a wipe, and after B1 it would be the one update that has to wipe. If
updates from the dashboard are ever wanted (and every persona below would
benefit), choose an OTA-capable layout now, while there is no customer data to
lose. History would shrink from 896 KB, which is still months of records.

---

## Persona 1: remote knowledge worker (software, design, writing)

**Who:** works at home with two monitors, and the day is broken up by Slack and
calls. Wants deep-work blocks and honest numbers on how much focus they actually
got. Probably installs the focus extension.

**A day with the cube today**

- 09:00. The cube sits on side 4 ("Code") showing standby. Turning it does
  nothing, because no session is running. They tap **Start session**, a 28 px
  pill (see `UX_REVIEW.md` §6), then tap **Start**, then wait out the 3 s
  settle. That is three actions for "I'm starting work".
- 09:25. The Pomodoro finishes. The glass breathes in the side colour, but they
  are looking at a monitor 60 cm away, so they miss it. The waiting is not
  tracked, so the next 20 minutes of real work count for nothing.
- 09:55. They have still not looked at it. Thirty minutes of the completion
  prompt has counted as inactivity, so the session ends on its own. When they
  next glance over, the cube shows standby and wants **Start session** again.
- 11:00. A call starts. They turn the cube to side 2 ("Meetings"). The timer
  pauses and asks *Start Meetings?*, which needs a tap. On a call they forget,
  so the meeting is not tracked and the Code timer is left paused.
- The extension notices state changes up to 30 s late, and it has no way to tell
  them anything.

**What is janky:** two steps before the cube responds to turning, completion
that only exists on the glass, and session ends that happen out of sight.

**Suggestions**

- *Narrow.* **Turning from standby offers the side directly.** Placed on an
  activity side from standby, the cube shows *Start Code?* with a single
  **Start**. Even better, add a setting, *Start a session when I turn the cube*,
  that starts the session and the provisional timer together. Starting a session
  writes nothing until a timer closes, so it does not need the double
  confirmation that ending one does.
- *Narrow.* **Make completion reach the computer.** Add `phase` to `/live` and
  `/focus.json` (`running`, `complete`, `breakOver`, `paused`, `idle`). The
  extension raises a desktop notification on `complete` and `breakOver`, and
  shows minutes left in the toolbar badge. The dashboard tab title counts down
  (`12:03 · Code`) and switches to `Done · Code`. None of this breaks the no-sound
  rule on the cube itself.
- *Narrow.* Drop the dashboard poll to 5 s while a timer is within a minute of
  its end, so the notification lands on time.
- *Broad.* **Webhooks on state change.** A configurable local URL that the cube
  POSTs to when a timer starts, pauses, completes or the session ends. This one
  feature covers Home Assistant, Slack or Teams status (through an automation
  tool), smart lights and a desk "do not disturb" light, without the firmware
  having to know about any of them.
- *Broad.* A write-scoped token so a keyboard shortcut or the extension can
  pause, resume and end a session from the computer. Today the browser can watch
  the cube but cannot steer it.

---

## Persona 2: university student

**Who:** revises in halls or the library and follows classic Pomodoro (25/5, a
long break every fourth). Lives on their phone, is motivated by streaks, and is
on a budget, so this was probably a gift.

**A term with the cube today**

- **Setup stalls.** Campus Wi-Fi is eduroam (WPA2-Enterprise) or a captive
  portal. The cube joins only WPA2-Personal on 2.4 GHz. The fallback is a phone
  hotspot, so the cube is only online when the hotspot is on.
- **Offline is a lesser product.** Without NTP, the clock shows *SYNC
  REQUIRED*, *focused today* and the streak are hidden, and history gets
  timestamp `0`. The motivating parts, streak and daily total, are the parts
  that go missing.
- **No long break.** After four Pomodoros the cube offers the same short break
  as after the first. There is also no count of how many Pomodoros are done in
  the current cycle.
- **The phone is the real distraction.** The focus lock covers desktop Chrome
  only. Its README points to "Shortcuts/Tasker recipes in the project docs",
  which do not exist.
- `pomocube.local` often does not resolve on Android, which is the phone most
  students carry.

**Suggestions**

- *Narrow.* **Let any browser set the clock.** When the cube's time is not set,
  every page load sends `Date.now()` and the time-zone offset with the request,
  and the cube accepts it once. Opening the dashboard from a phone on the setup
  network is then enough to bring back the streak and the daily total. This is
  cheap and fixes most of the offline gap.
- *Narrow.* **Long breaks.** Add a setting for a long break every N Pomodoros
  (default 4, 15 to 30 min), offered as the primary pill on the Nth completion.
  Show cycle dots (●●●○) under the activity name on the running face and the
  completion screen.
- *Narrow.* Write the iOS Shortcuts and Android Tasker recipes that the
  extension README promises (turn on a Focus mode while `focus` is true), or
  remove the claim.
- *Broad.* **WPA2-Enterprise (PEAP/MSCHAPv2).** The ESP32 supports it through
  `esp_eap_client`. It is the network type that most campuses and offices use
  (see persona 5).
- *Broad.* A gentler streak. Show *5 of the last 7 days* instead of a count that
  resets to nothing. A Monday-morning recap on standby (last week's total, best
  day) would make the dashboard's best content visible without opening a
  browser.

---

## Persona 3: freelancer or consultant tracking billable time

**Who:** gives each side to a client or project. Needs numbers accurate enough
to invoice from, and exports to a spreadsheet or to Toggl or Harvest. Usually
has more than four clients.

**A month with the cube today**

- **An open-ended timer counts time nobody worked.** The cube sits untouched on
  side 1 over lunch, so an hour of "Client A" is recorded. Nothing in the
  product can catch it ("active timers never auto-end"). For billable time, that
  is the worst possible error.
- **Mistakes are permanent.** Forgetting to turn the cube when switching clients
  cannot be fixed. History can only be exported, imported or deleted, and there
  is no way to relabel, trim or remove a single timer.
- **Four is not enough.** A fifth client means renaming a side. The records keep
  the old name, but the charts group by side, so *Client A* and *Client E* merge
  into one "side 1" history.
- **The export is not ready to use.** The CSV gives `start_timestamp` and
  `end_timestamp` as Unix seconds and the duration in seconds. A spreadsheet
  opens it as `1798012345`. Every switch made through the offer is recorded as
  *interrupted*, which reads like a failure on a timesheet.

**Suggestions**

- *Narrow.* **Idle guard for open-ended timers.** After a configurable period
  (default 90 min) with no touch and no movement, show *Still on Client A?* in
  the paused-offer layout. A touch keeps the time. If there is no answer within
  10 minutes, the timer closes at the moment the question appeared, not when it
  was finally noticed. This applies "time that was not tracked is not counted"
  to the one case the IMU cannot detect.
- *Narrow.* **Spreadsheet-ready CSV.** Add local ISO 8601 start and end columns
  and a `duration_hours` decimal column, keeping the epoch columns for
  machines. Add a summary export: a date range totalled per activity per day.
- *Narrow.* Record a change of activity made through the offer as `switched`
  rather than `interrupted`.
- *Broad.* **Corrections as appended records.** A correction record on a
  timer's id can relabel the activity, trim the end, or void it. History stays
  append-only and CRC-protected, and the views apply corrections on read.
- *Broad.* **More than four projects.** Let a side hold a short list of
  projects. Tapping the activity name on the provisional screen steps through
  them, and the dashboard can set the current one. Key the charts by activity
  id and name rather than by side number.

---

## Persona 4: ADHD and other neurodivergent users

**Who:** a large and well-documented market for visual, tactile timers. Time
blindness makes an external, always-visible sense of time valuable. Starting is
the hardest part of a task, hyperfocus is common and hard to break, and
unpredictable behaviour costs far more than it does for most people.

**What happens today**

- **Starting is expensive.** Tap **Start session**, tap **Start**, wait 3 s,
  then keep the cube still for another 7 s or the timer is silently discarded
  (`UX_REVIEW.md` §10). The steps sit exactly where the person has the least
  capacity to spare.
- **Hyperfocus erases the record.** The completion glow is subtle and does not
  escalate. Someone who keeps working past the end loses that time from their
  totals, which usually covers their best hours. Then the session ends on its
  own, so the dashboard undercounts the days that went well.
- **The visual timer goes dark.** After 60 s the running timer dims to about
  5%. For this group, seeing the ring at a glance is the whole point of a
  visual timer, and in daylight 5% can be unreadable.
- **The rules change from screen to screen.** Turning the cube works after
  *Saved* but not after *Break over*, and swipes work on some screens but not
  others (`UX_REVIEW.md` §3, §7). This group feels that inconsistency most.
- **Reminders are easy to miss.** Life-support reminders are all off by
  default, and each one is a 2.5 s pulse.

**Suggestions**

- *Narrow.* **Overtime, not lost time.** At completion, count up in the ring
  colour (`+3:12`). When the owner answers, ask whether to keep it: **Keep 12
  min** or **Discard**. This replaces the rule that waiting is untracked with an
  explicit choice. It is a behaviour change, so it needs updating in
  `PRODUCT_GUIDELINES.md` first.
- *Narrow.* **Completion escalates, visually.** Breathe for the first two
  minutes, then flash at full brightness once a minute, plus the browser
  notification from persona 1. Visual only, as the product rules require.
- *Narrow.* **"Keep the timer bright"** as a choice in Screen and battery, for
  owners who want the ring readable across the room. Pair it with a one-minute
  warning cue (the eyebrow or ring changes colour) so transitions do not come as
  a surprise.
- *Narrow.* Starting with one turn, as in persona 1, matters more for this
  group than for any other.
- *Broad.* **Gentle-start mode.** A side, or a setting, that starts at 5 or 10
  minutes and offers **+10** at the end rather than **Start break**. Starting
  small is the established technique for getting past task paralysis, and the
  +5 extension mechanism is already most of it.
- *Broad.* **Hyperfocus nudge on open-ended timers.** After N minutes (the
  default could match the idle guard), a reminder in the life-support style:
  *90 min on Writing*. It is the same mechanism with a different purpose.

---

## Persona 5: hybrid office worker

**Who:** splits the week between home and the office, often hot-desks, spends
a lot of time in meetings, and has a managed corporate laptop.

**A week with the cube today**

- **The office network.** The cube stores one Wi-Fi network. At the office it
  fails to join, and after 30 s it raises `POMO-CUBE-SETUP` and keeps it up. The
  radio power policy allows modem sleep only while connected as a station with
  no access point (`Connectivity::applyRadioPowerPolicy`). So all day in the
  office the radio stays at full attention, about 115 mA against about 48 mA,
  or roughly 8 hours of battery instead of 19. Colleagues can also see a setup
  network broadcasting from the owner's desk.
- **Corporate laptops.** Most block extensions loaded with **Load unpacked**,
  and many block `.local` names or plain-HTTP requests to LAN devices. Neither
  the dashboard nor the focus lock is likely to work at work.
- **Hot-desking.** The menu shows the device PIN to anyone who picks the cube
  up.
- **Sign-ins do not survive.** Browser sessions are held in RAM, so every
  reboot, update or flat battery signs out every browser and the PIN is needed
  again.

**Suggestions**

- *Narrow.* **Remember two or three networks** and try each in turn.
- *Narrow.* **"Offline mode"** in the device menu turns the radio off entirely.
  Timers, history and the clock carry on, and the dashboard catches up when it
  is switched back. This is also the single biggest battery saving available
  without deep sleep.
- *Narrow.* **Raise the recovery access point once, for 10 minutes, or on
  demand from the menu**, not indefinitely. Then turn the radio off and retry
  the stored networks every 15 minutes.
- *Narrow.* Put the PIN readout behind a long press on its menu entry, or hide
  it once a browser has signed in.
- *Broad.* **Persist browser sessions in NVS** (hashed tokens, four slots), so a
  reboot does not sign everyone out.
- *Broad.* **Publish the focus lock** to the Chrome Web Store and Edge Add-ons,
  so IT departments can allow-list it. Add the webhook from persona 1 so that
  presence in Teams or Slack can follow the cube.

---

## Cross-cutting: the changes that remove most of the jank

In rough order of value against effort:

1. **B1, B2, B3** above, before shipping.
2. **One rule for turning the cube:** a new side held for the provisional
   threshold does the obvious thing on every screen, standby included. Taps
   confirm only things that cannot be undone. This builds on `UX_REVIEW.md` §7
   (including its settle ring that switches on its own for a running timer) and
   extends it to standby and session start.
3. **Completion that reaches the owner:** a `phase` field, extension and tab
   notifications, and visual escalation on the glass.
4. **Honest time at both ends:** overtime that the owner chooses to keep, and
   an idle guard on open-ended timers.
5. **Life away from home Wi-Fi:** setting the clock from the browser, more than
   one stored network, offline mode, and a recovery access point that stops.
6. **Long breaks and cycle dots.** This is the most visible gap for anyone who
   bought a "Pomodoro" cube.
7. **History people can use:** ISO timestamps in the CSV, corrections, and
   charts keyed by activity rather than side.

Each of these changes behaviour, so each one needs a `PRODUCT_GUIDELINES.md`
entry first and a `/help` figure after, as `CLAUDE.md` requires.

---

## Other findings outside the brief

- **The docs contradict each other.** Owners will read the README, so these are
  worth fixing before launch:
  - The README's *Implemented MVP* list still says "90-day pruning". The History
    section and the product rules say nothing expires by age.
  - The README's menu bullet lists "time sync" and "security regeneration". Both
    were removed from the cube.
  - The README says *CLOSE + START*. The glass says *Close and start*.
  - The README says PIN regeneration is on both the "Security page" and the
    "Device page".
  - The extension README says **Config → Focus link**. It is on the Device page.
  - `PRODUCT_GUIDELINES.md` (End-session swipe) says gestures are "taught in the
    README". `CLAUDE.md` and the Help section say `/help`.
- **`String operator+` chains, which `CLAUDE.md` forbids:**
  `Connectivity::focusJson()` (`Connectivity.cpp:5162`) and
  `HistoryStore::jsonLineToCsv()` (`HistoryStore.cpp:1074`). Both are small,
  but the CSV one runs once per record in a large export.
- **No favicon or web app manifest.** `/favicon.ico` returns 204. Added to a
  phone's home screen, the dashboard gets a blank icon. A small inline SVG and a
  manifest would let it open like an app.
- **`tests/core_logic_test.obj` is committed.** It is a build artefact and
  belongs in `.gitignore`.
- **The installer needs desktop Chrome or Edge and a data cable.** That is fine
  for the first install. Once B3 is decided, consider an authenticated, PIN-gated
  firmware upload page on the dashboard, so updating does not depend on owning
  the right browser.
- **Hardware checks this review depends on:** how visible the completion glow
  is from a monitor's distance, the 5% timer dim in daylight, and battery
  runtime with the recovery access point up. All three are predictions from the
  code and need a board and a meter to confirm.
