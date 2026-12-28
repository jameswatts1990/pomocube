# Pomo Cube user-journey review 2 (firmware 0.10.0, settings schema 14)

Scope: whether the five people from the first review would trust the cube,
reach for it without thinking, and recommend it. It follows
`USER_JOURNEY_REVIEW.md` (written against 0.8.0) and does not repeat its
findings, except to say whether a fix holds.

Method: the code at `3108c84` on main, read rather than the docs: `AppController`,
`Connectivity`, `HistoryStore`, `ConfigStore`, `BoardHardware`, `CoreLogic.h`,
the installer and the focus extension. Published sources were used for how
these people work. No board was used. Anything about feel, light, battery or
radio is a prediction from the code and is listed under "Needs a physical board".

One pure-logic bug was found and fixed with a failing-then-passing host test
(`awayWindowText`, see "Stress-test results"). Nothing else in firmware
behaviour was changed.

---

## The verdict

The first review said the cube asked too often, went quiet when it mattered and
lost trust at the edges. 0.10.0 fixes the first theme almost completely and
the third substantially: turning from standby starts work, a flat battery no
longer loses a timer, updates keep history, and browsers stay signed in. It is
now a cube that does the right thing at the moments the owner is looking at it.

What stops it being one people recommend is **the moments they are not
looking**. The new habits each have a seam where the cube is wrong and says
nothing:

1. **The question nobody hears.** "Still on?" is invisible to the browser, the
   extension and the webhook (the phase stays `running`), and ten minutes later
   it ends the session. The webhook itself goes stale after any outage and never
   corrects itself. A lamp can say "in focus" all evening.
2. **Honest time is only half honest.** The idle guard rewinds to the question,
   so the 90 untouched minutes before it are still billed. Overtime is lost
   wholesale past the 30-minute session timeout, which is exactly the
   hyperfocus case it was built for. The +5 extension is counted as a
   Pomodoro. The CSV rounds every row up or down to two places and mixes record
   types in one column.
3. **The physical gesture and the pill disagree.** Taking a break by turning the
   cube to the break side (the product's own idea) skips the long break and
   never resets the cycle. Turning to the break side and back starts a session.

None of these is large. Most are small fixes in code that already exists. Fixed
together, they would move the cube from "works when I watch it" to "I stopped
checking it", which is the point at which the people below recommend a tool.

### Do the first review's fixes hold?

| First-review item | Holds? | Note |
|---|---|---|
| B1 installer keeps data | Yes, in code | Installer parts stop short of NVS and LittleFS; the metadata test guards it. Needs a board with history on it. |
| B2 timer survives power loss | Yes | Minute checkpoint, closed as interrupted at boot. Edge: a failed NVS save after `finishSession` re-records the old timer (friction log D9). |
| B3 OTA-capable layout | Yes | Two 3 MB slots, history 2 MB. |
| Turn to start | Mostly | Two defects in the baseline (stress test 1). |
| Completion reaches the computer | Mostly | `complete` and `breakOver` reach tab and extension; the idle question and reminders do not. |
| Completion escalates | Yes | `completionFlashing`. |
| Keep the timer bright | Yes | All or nothing; no middle level (A3). |
| Overtime | Partly | Unreachable past the session timeout (stress test 2). |
| Idle guard | Partly | Still bills the idle stretch; the rule's own wording overstates it. |
| Long breaks and dots | Partly | Ignored on the break side (stress test 3). |
| Clock from the browser | Mostly | Cannot be corrected; zone not installed after a restart offline (D5, D6). |
| Two networks, offline mode, recovery window | Mostly | Offline is not applied while no network is saved; back-off is slow for commuters. |
| PIN behind a tap | Mostly | The menu never times out, so a revealed PIN stays up. |
| Browser sessions persist | Yes | Retired correctly on a new PIN (stress test 5). |
| Spreadsheet-ready CSV, `switched` | Partly | Local time and decimal hours added; see "Data trust". |
| Webhook and `/control` | Partly | Stale after outages; `/control` says 202 to ignored commands. |
| Gentler streak | Yes | "5 of last 7 days" below three. |
| Gentle-start mode, weekly recap | Not built | Not deferred either; gentle start stays in the backlog. |

---

## Personas: what they bought it for, and a day with 0.10.0

Each persona has the outcome they are paying for, what makes them abandon a
focus tool in the first month, and what makes them recommend it. The day is
condensed to the findings. Codes in brackets refer to the friction log.

A pattern across all five: people stop self-tracking because collecting the data
costs too much, because they doubt its quality, or because what it shows makes
them uncomfortable (Epstein et al., CHI 2016 [S1]). Lapsing and resuming are
normal phases rather than failure (Epstein et al., UbiComp 2015 [S2]). The
cube's job is to be cheap to feed, honest, and kind about gaps.

### 1. Remote knowledge worker

**Outcome bought:** an honest number for deep work, and a day that defends
itself against interruptions. Microsoft telemetry puts interruptions at about
one every two minutes in a working day [S3]. Feedback framed around distraction
improves productivity but raises stress, and an ambient display helps people
stay engaged [S4].

**Abandons when** the numbers stop matching their sense of the day, or the
tool needs feeding. **Recommends when** it runs itself and their status follows
it without thought.

- *Unboxing.* No installer address anywhere in the README; the Pages URL exists
  only in the workflow (U1). A first flash needs desktop Chrome or Edge.
  The setup flow is good once reached (`handleSetup*`); the PIN is entered twice
  across two origins, unannounced (U5).
- *Day one, 09:00.* Turns the cube to side 4. `updateTurnToStart` begins the
  session and the provisional timer in one move. **Delight:** this is the
  promise kept.
- *09:25.* The Pomodoro completes. The extension notifies on `complete`
  (`background.js`), the tab title says Done, the glass flashes from minute two.
  **Delight.**
- *11:00.* Open-ended "Writing" timer, no touch for 90 minutes. "Still on
  Writing?" appears on the glass (`updateIdleGuard`), but `/live` still says
  `running` (`livePhase`), so the extension says nothing. Ten minutes later the
  session ends (`closeIdleTimer`). The owner discovers at 13:00 that nothing
  since 12:40 counted (S1, S2).
- *Bad day.* The router reboots at 14:00 while a Home Assistant lamp follows
  the webhook. The session ends during the outage; `idle` is never sent
  (`setLiveTimer` advances `webhookPhase_` before `postWebhook` gives up). The
  lamp says "in focus" until the next session (W1).
- *Month three.* The store is fine for years at this rate. The dashboard
  reloads the page on every phase change, which loses scroll and focus (A9).

### 2. University student

**Outcome bought:** a term-time habit, especially through exam season, and the
long-break rhythm a "Pomodoro" cube promises. Learning analytics show work
clustering before deadlines, with steady study tracking better results [S5].
Fixed Pomodoro breaks are no better than self-chosen ones for productivity and
fatigue rises faster, so flexibility is legitimate [S6]. A broken streak lowers
repeat behaviour, less so when the break can be repaired or blamed on outside
factors [S7], and a single missed day does not materially harm habit
formation [S8].

**Abandons when** setup stalls on campus Wi-Fi, or when a holiday gap makes
the cube scold. **Recommends when** it survives the holidays kindly and looks
good on the desk.

- *Unboxing.* A gift, so the flasher is probably not the buyer (U1). Campus
  networks are eduroam (802.1X). Universities route devices that cannot use it
  to an IoT network registered by MAC address or a per-device password
  ([S9], [S10]). The cube has no help for this route, though it prints its MAC
  (N8).
- *First session.* Offline mode is a sensible fallback, but if no network was
  ever saved, offline mode is not applied while provisioning continues
  (`updateNetworkLifecycle`, Connectivity.cpp:577), the setup network keeps
  beaconing, and the menu says "Radio off" (N1).
- *A normal day.* Four Pomodoros. On the fourth the student turns the cube to
  the break side, as the product teaches. `BreakDurationSelection` offers 5, 15
  and 30 and knows nothing of the long break; `pomodorosSinceLong_` is reset only
  by the pill (AppController.cpp:1937). The dots stay full and every later
  completion reads *Long break* (H1).
- *A late night.* A Pomodoro started at 23:40 files under the day it started,
  so at 00:30 the glass says "No focus yet today" (D11).
- *Bad day.* A flat battery in offline mode: no NTP and no browser to set the
  clock, so every record until the radio is back has start 0. Those records are
  invisible to today, the streak and the charts (D7).
- *Week two.* "3 of last 7 days" reads well. **Delight.**
- *Month three.* Exam term at about 18 records a day fills the store in roughly
  15 months, so it outlasts a degree year. Fine.

### 3. Freelancer billing time

**Outcome bought:** billable hours they can put on an invoice without
re-checking. Commercial trackers keep raw and rounded hours side by side and
treat rounding as a view rather than an edit [S11], [S12]. Six-minute (0.1 h)
increments are common but set per engagement [S13]. Forgotten timers are the
standard accuracy failure, answered in the category by asking on return whether
to keep, discard or split the idle time [S14]. UK self-employed records must be
kept at least five years after the filing deadline [S15], so exports outlive
the device.

**Abandons when** one invoice is wrong because of the tool. **Recommends
when** the export goes straight to the accountant.

- *Setup.* Four sides, four clients. Renaming side 2 from "Client A" to
  "Client B" relabels eight weeks of A's hours as B in the charts
  (`focusBuckets` buckets by side, names from current config) (D10).
  The CSV keeps the old name, but `activity_id` is the side number, so a pivot
  on id merges the two (D10).
- *A normal day.* Open-ended timer on Client A; lunch at 12:00 without touching
  the cube. At 13:30 "Still on Client A?" appears. Unanswered, the timer closes
  at 13:30 with 12:00 to 13:30 billed (`closeIdleTimer` restores
  `idleGuardTrackedMs_`, the value at the question). The product rule says "the
  unattended stretch is not counted"; only the last ten minutes are left out
  (I1). A one-hour lunch never raises the question at all.
- *End of month.* The CSV:
  - `duration_hours` is rounded to two places per row
    (`String(duration / 3600.0, 2)`), so 100 Pomodoros sum to 42.00 h against
    41.67 h (D1).
  - Session rows (wall time) and their own work and break rows share the
    duration column, so a plain SUM double-counts (D2).
  - A +5 extension is written as a completed Pomodoro (`startExtension` sets
    `pomodoro = true`) (D3).
  - Kept overtime and a swipe-ended open timer both read `interrupted` (D4).
  - There is no time-zone column and no UTF-8 BOM (D8).
- *Bad day.* Forgetting to turn the cube between clients cannot be fixed (corrections
  remain deferred; see the note under the backlog).

### 4. ADHD and other neurodivergent users

**Outcome bought:** getting started, and not losing the good days. Timing
differences in ADHD are well evidenced in meta-analysis, though not a core
symptom [S16]. Hyperfocus is reported more often by adults with more ADHD
symptoms [S17]. Evidence for visual timers and body doubling is thin but
plausible and low-risk ([S18], [S19]). Adults with ADHD ask for tools that are
adaptive rather than rigid [S20]. Shame around "failure" is widely described
(rejection sensitivity is not a DSM diagnosis) [S21]; the link to streak copy is
an inference.

**Abandons when** the tool punishes them for the way their attention works,
or when novelty fades and setup friction returns. **Recommends when** it
catches the hyperfocus day rather than erasing it.

- *First session.* One turn starts work. **Delight**, and the biggest single
  improvement for this group.
- *Hyperfocus.* The Pomodoro ends at 10:25. The face breathes, then flashes from
  10:27; at 10:26 "+5 minutes" has already become "Keep +1m". The owner looks
  up at 11:05. The session ended at 10:55 on the inactivity timeout
  (`updateFocusSession`, 30 minutes by default) and the overtime was never
  written: standby shows the clock and nothing says 40 minutes were lost (O1).
  The thing built for this person stops at 30 minutes.
- *Still on?* An open-ended timer with deep focus and no touch for 90 minutes
  gets a question the computer never hears and ends the session ten minutes
  later (I2).
- *Visual timer.* The running timer dims to 12 of 255 after a minute unless
  "Keep bright" is on; the only alternative is full brightness (A3).
- *Starting small.* Gentle-start mode (begin at 10 minutes, offer +10) was not
  built.
- *Week two.* Streak copy is kind ("No focus this week" is the floor). **Delight.**

### 5. Hybrid office worker

**Outcome bought:** being visibly in focus to colleagues, and a cube that just
works in both places. A desk busy-light cut interruptions by 46% across 449
workers, with little effect on important ones [S22]. Managed browsers can
forbid developer mode and so unpacked extensions [S23], and Chrome now asks
before a page reaches a local-network address [S24]. Guest and corporate Wi-Fi
often isolate clients and filter mDNS [S25].

**Abandons when** the office makes the cube useless (no network, no
dashboard, battery flat by Thursday). **Recommends when** colleagues can see
"in focus" and it keeps time in both places without fiddling.

- *Monday, home.* Fine.
- *Tuesday, commute.* Carried for 40 minutes while on. The recovery window
  passes, back-off starts, and retries come every 15 minutes, alternating
  networks, so the office network is tried about every 30 minutes (N3). Until
  then the dashboard and webhook are dead unless the owner knows "Try now"
  sits behind the Wi-Fi status entry.
- *Office.* Two cubes on one floor share `POMO-CUBE-SETUP` and `pomocube.local`
  (`FirmwareInfo.h`) (N5). A colleague can reveal the PIN from the menu, which
  never times out (P2), and try PINs over the LAN without limit (P1).
- *Status.* The webhook is plain `http://` only, so Slack or Teams status needs a
  local relay (W3). Slack's API can set status text and do-not-disturb, but only
  with a user token [S26].
- *Bad day.* The lamp is stale after an outage (W1). The extension fails open
  with only a badge (N9).

---

## Friction log

Hurts: **B** blocks, **A** annoys, **M** mild. How often: D daily, W weekly,
M monthly, O once, R rare.

### Silent failures and the computer

| ID | Expected | What happens | Where | Hurts | Often |
|---|---|---|---|---|---|
| I2 | The browser hears "Still on?" | Phase stays `running`; no notice, no webhook; session ends ten minutes later | `livePhase`, `updateIdleGuard` | A | D |
| W1 | Lamp follows the cube | `webhookPhase_` is advanced before the post; a skipped or dropped post is never resent | `Connectivity::setLiveTimer` | A | W |
| W2 | Lamp right after a restart | `webhookPhase_` starts `idle`; a reboot mid-session posts nothing | `Connectivity.h` | A | R |
| W4 | Webhook failure visible | HTTP status goes to serial only; no last-delivery line, no test button | `webhookTask` | A | W |
| W5 | `/control` tells the truth | 202 for commands then ignored (menu open, reminder, prompt); single slot overwrites | `handleControl`, `applyRemoteCommand` | M | W |
| N1 | Offline mode turns the radio off | Not applied while provisioning; setup network keeps beaconing; menu says "Radio off" | Connectivity.cpp:577, AppController.cpp:2034 | A | D |
| N9 | Focus lock still protects | Unreachable cube unblocks with only a "!" badge | `background.js` | A | W |
| B1 | Told why a session closed | Critical battery closes to standby with no reason on the glass | `updateBatteryGuard` | M | R |

### Honest time

| ID | Expected | What happens | Where | Hurts | Often |
|---|---|---|---|---|---|
| I1 | Lunch is not billed | Rewind goes to the question, not to the last touch; 90 idle minutes stay | `closeIdleTimer` | A | W |
| I3 | Record times add up | Idle-closed record ends ten minutes after start plus duration | `finishSession` stamps `time(nullptr)` | M | W |
| O1 | Overtime kept | Session auto-ends at 30 min on the completion face; overtime never written | `updateFocusSession` | A | W |
| O2 | +5 after a minute | "+5 minutes" becomes "Keep +1m" in the same rectangle; press can land on the swap | `renderPomodoroComplete` | M | W |
| O3 | Pill and record agree | Pill floors to minutes; record files up to 59 s more | `overtimeKeepText` | M | W |
| H1 | Break side honours the long break | Selector ignores it; cycle never reset | `BreakDurationSelection`, AppController.cpp:1937 | A | D |
| T1 | Break and back does nothing | Baseline moves to the break side; return starts a session | `updateTurnToStart` | A | W |
| T2 | Tip and set back does nothing | Session starts, provisional is discarded on lift, timer starts on the original face when set down | `updateTurnToStart`, `updateOrientation` | A | R |

### Data trust

| ID | Expected | What happens | Where | Hurts | Often |
|---|---|---|---|---|---|
| D1 | Hours sum correctly | Two-place rounding per row; 25 min reads 0.42 h | `jsonLineToCsv` | A | D |
| D2 | One column to SUM | Session wall time and its own timers share it | CSV header | B for an accountant | D |
| D3 | +5 is an extension | Written as a completed Pomodoro; dashboard tallies it | `startExtension` | A | W |
| D4 | Status means something | Kept overtime and ended open timers read `interrupted`; ending from pause reads `completed` | `keepOvertime`, `endFocusSession` | M | D |
| D5 | Local time after a restart | Zone installed only by NTP or `/clock`; offline restart runs in UTC | `syncTimeNow`, `handleClock` | A | W offline |
| D6 | Fix a wrong clock | `/clock` refuses once set; without NTP the first browser wins for good | `handleClock` | A | R |
| D7 | Records before the clock count | Start 0 is never back-filled; skipped by today, streak, charts | `finishSession`, `focusSummary` | A | O, and after each flat battery offline |
| D8 | CSV opens cleanly abroad | No offset column; no BOM; names cut mid-character at 24 bytes | `jsonLineToCsv` | A | M |
| D9 | No double record | Failed checkpoint save after a finish re-records the old timer at boot | `writeCheckpoint` | M | R |
| D10 | Rename keeps history | Charts use current names by side; `activity_id` is the side | `focusBuckets`, dashboard | A | M |
| D11 | Night work counts tonight | Whole timer files under its start day | `focusSummary` | M | W students |
| D12 | Export prompt is true | Any start-0 record keeps "N added since your last export" for ever; "taken" date is the newest record's start | `recordsAfter`, `exportedThrough` | M | M |
| D13 | Aborted export is not marked | Marked regardless of stream failure | `handleCsvExport` | M | R |
| D14 | Time zones right | Mexico City given US DST; Azores given none | Connectivity.cpp:58, :62 | A | D for them |

### Network and setup

| ID | Expected | What happens | Where | Hurts | Often |
|---|---|---|---|---|---|
| U1 | Find the installer | README never gives its address | README, `web-flasher.yml` | B | O |
| U2 | Installer port name matches | Copy names native USB; README mentions a possible CH343 bridge | `web/flash/index.html` | B if wrong | O |
| U3 | Password on the glass at first boot | Only after a tap; touch failure is a dead end | `renderBoot` | B rare | O |
| U4 | "Choose Wi-Fi status" | One tap on that entry turns offline mode on | Setup-saved copy, AppController.cpp:2166 | A | O |
| U5 | One sign-in | Second sign-in on the new origin is unannounced; only `pomocube.local` offered | Setup-saved page | A | O |
| U6 | Time zone from the browser | Defaults to London; several zones missing | `timezoneField` | A | O |
| N3 | Online soon after arriving | Back-off retries every 15 min, alternating networks | `updateNetworkLifecycle` | A | D hybrid |
| N4 | Second network checked | Saved untested; a wrong new primary has no rollback | `handleSaveWifi` | A | R |
| N5 | My cube is mine | Fixed setup SSID and hostname for every cube | `FirmwareInfo.h` | A | R, certain in offices |
| N6 | Know why it is offline | Disconnect reason shown only during setup | Device page, menu | A | R |
| N7 | Setup copy true | "Setup network returns whenever Wi-Fi is unavailable"; "about every 30 seconds" | Connectivity.cpp:2238, :2749 | M | R |
| N8 | Campus Wi-Fi route | No help for IoT-network registration | `/help`, README | A | O students |

### Accessibility and shared desks

| ID | Expected | What happens | Where | Hurts | Often |
|---|---|---|---|---|---|
| A1 | Status dot readable | Colour only; mint on paper 1.11:1 | `renderClock` | A | D |
| A2 | Running name readable | Smallest face, 13 px cap height, in the side colour | `renderTimer` | A | D |
| A3 | Dim but readable | 12/255 or full; timer level capped at 50 | `applyTimerDimDefaults` | A | D |
| A4 | Any side colour is safe | No floor; dark colours vanish on ink | `handleSaveSides` | A | O |
| A5 | Get out of the menu | Long press only (700 ms within 20 px); no timeout | `CoreLogic.h` touch constants | B for tremor | D |
| A6 | Targets big enough | 28 px pills, 52 px with slop (6.9 mm) | `renderClock` and others | A | D |
| A7 | Moved timer waits for me | Auto-switches after 3 s unless Keep is hit | `offerCountdown` | A | W |
| A8 | Break vs side 1 | Both mint by default | `Theme.h` | M | D |
| A9 | Dashboard keeps my place | Full reload on each phase change | dashboard script | A | D |
| A10 | Boot errors readable | Coral text on paper, 2.20:1 | `renderBoot` | A | R |
| P1 | PIN cannot be guessed | No throttle on `/login` | `handleLogin` | A | latent |
| P2 | Revealed PIN hides again | Menu never dims or times out | `updatePower` early return | A | M |
| P3 | Revoke one browser | No list; only full regeneration (four credentials) | Device page | M | M |
| P4 | Households | One history, one streak | design | A | D households |

---

## New gaps the first review missed

**Silent failures.** The cube is now wrong without saying so in five places:
the idle question (I2), the webhook after any outage (W1, W2), offline mode
before a network is saved (N1), local time after an offline restart (D5), and a
battery close (B1). The common fix is a rule worth adding to `CLAUDE.md`:
*whenever the cube is waiting on the owner or has stopped doing something, the
phase says so*. That needs one new phase (`asking`) and a webhook that tracks
what it last *delivered*, not what it last *saw*.

**Data trust.** History matches what happened except at the edges of the new
features: the idle stretch (I1), extensions (D3), status labels (D4), and the
two-place rounding (D1). Corrections are still deferred. Note that editing the
exported JSON to correct a record breaks its CRC on import, so an owner has
no sanctioned way to fix a known-wrong record. That is new evidence for the
deferral, reported here rather than re-proposed. To an accountant the CSV is
close but not usable as it stands: mixed record types in one SUM column, no
offset, side-number ids. The category convention is exact minutes plus decimal
hours, with rounding left to the reader [S11], [S12].

**Accessibility.** The web app is in good shape (labels, focus ring, `rem`
type, chart tables). The glass is not: a colour-only status dot, the activity
name in the smallest face, an all-or-nothing brightness, a long-press-only menu
with no timeout, and 3 s auto-switching. There is no non-visual cue at all,
which makes the I2 gap worse for low-vision owners.

**Shared desks and households.** Possession is admin: the menu reveals the PIN,
the PIN has no rate limit over plain HTTP, and the menu never times out.
Turn-to-start lets a partner or cleaner start a 25-minute Pomodoro that records
for nobody (T1, T2). Two cubes collide on name and hostname (N5).

**Travel, time zones and DST.** DST arithmetic is correct throughout
(`localtime_r`, `mktime` with `tm_isdst = -1`). The gaps are elsewhere: a zone
that is not installed after an offline restart (D5), two wrong table entries
(D14), no offset in the CSV, and past days re-bucketing when the zone changes.

**The long tail.**
- *Storage.* The 2 MB store is trimmed at 85%: about 8,300 records. That is about
  10 months for a heavy Pomodoro user, 15 for a student and three to four years
  for a light user. Once trimmed, the store stays at target for good and each
  trim drops about a week silently.
- *Full-store scans.* `refreshStandbyStats` scans the whole store on the main
  loop at every return to standby. On a near-full store this could freeze the
  glass for seconds. That conflicts with "never block the main loop" and needs
  measuring.
- *NVS wear.* Wear from the checkpoint is negligible (decades).
- *Ageing battery.* An aged cell under sustained radio load can reseed the
  filter below 3,450 mV after 30 s and close a session while the resting voltage
  is still around 3.5 to 3.6 V.

**The first ten minutes.** The setup flow on the device is careful. The failures
come before it: no installer URL (U1), port copy that may not match the board
(U2), and "the password is on the glass" when it appears only after a tap (U3).
After it come the unannounced second sign-in (U5) and an instruction that
toggles offline mode (U4).

---

## Stress-test results

1. **Turn to start on a knock.** A knock on the resting face never fires: the
   side must change and hold for `stableOrientationMs`
   (`BoardHardware::pollOrientation`). Two real defects:
   - The baseline follows every stable side, including the break side and
     disabled sides, so standby on 3, turned to 5 and back to 3, starts a
     session on 3. The rule says the resting side is the baseline (T1).
   - Set down on another face, then back: the session starts on the other face,
     lifting discards the provisional but leaves the session open, and setting
     it back down calls `startProvisional` on the original face, so a timer
     runs where the cube began (T2). A Pomodoro side then records 25 minutes
     for nobody, and the idle guard does not cover Pomodoros.
   - Neither is in `CoreLogic.h`. A `turnToStartSide(baseline, side, enabled)`
     helper would make both testable.
2. **"Still on?" and overtime with pauses.** Pauses are handled: the guard only
   runs on an established open-ended work timer, and resume re-arms movement.
   The defects:
   - The rewind keeps the idle stretch (I1).
   - The record's end is stamped ten minutes after the duration ends (I3).
   - The phase stays `running` (I2).
   - The guard arrives on by default for upgraded owners. The comment in
     `applyHabitDefaults` says none of the habits "takes the glass from a running
     timer", which is untrue for this one.
   - Overtime is bounded by the session inactivity timeout, not by its 99-minute
     cap, and a Keep press does not reset that clock, so Keep at 29 minutes is
     followed by an auto-end a minute later (O1).
3. **A long break owed when the session ends.** The count resetting with the
   session is as specified. The defect is the other route: the break side never
   consults or clears the count (H1). The cycle is not checkpointed, which is
   consistent with a restart closing the session.
4. **Recovery back-off while offline mode is toggled.** Clean in both
   directions: offline clears the back-off flags and turns the radio off;
   leaving it reconnects and opens a fresh window. "Try now" is ignored while the
   radio is off, but the entry toggles offline mode instead, which is the right
   press. Defects: offline mode is not applied while provisioning (N1), and the
   alternating back-off means 30 minutes per network (N3).
5. **Persisted sessions after a PIN change.** Holds. Hashes are salted with the
   PIN and `regenerateSecurity` clears the table. Edges:
   - A session issued while the clock was unset never expires on the cube.
   - A clock stepped backwards wraps the age subtraction and expires sessions.
   - Login overwrites slots round-robin even when one is free.
   - A factory reset on an unsupported schema keeps the `pomosess` namespace, so
     the glass believes a browser is signed in.
6. **The webhook during back-off.** Every post is skipped while the radio is off,
   and because the phase is recorded before the skip, the final phase is never
   delivered once Wi-Fi returns (W1). The same happens when a post is dropped
   because one is in flight (up to 6 s).

**Host tests.** One pure-logic bug in `CoreLogic.h` was found and fixed:
`awayWindowText` wrote "1 minutes" for any window of 61 to 119 seconds. The
settings form offers whole minutes only, but `/settings/save` accepts 30 to
1800. The new assertions in `tests/core_logic_test.cpp` failed before the
one-line fix and pass after. The other defects above live in `AppController`,
`Connectivity` and `HistoryStore`. Each would become host-testable after a small
extraction:
- turn-to-start baseline (T1, T2)
- the webhook phase still owed (W1)
- session age with a backward clock, and login slot choice
- CSV hours formatting (D1)
- extension counting (D3)

Those extractions change firmware code and belong to the build pass, not this
one.

Verification after the change:
- host tests pass
- `release_metadata_test.py` passes
- `check_layout.py` passes
- `check_theme.py` passes
- `check_web_shell.py` passes
- `verify_gfxfont.py` passes

Arduino CLI is not installed on this machine, so the firmware was **not
compiled** here. Hardware upload and physical testing remain required.

---

## Ranked backlog

Impact is satisfaction impact per persona, 0 to 3: P1 remote, P2 student,
P3 freelancer, P4 ADHD, P5 hybrid. Cost: S (a day or two), M (a week), L
(more). Risk is the chance of regressing something that works. Type: **fix**
(small fix), **feature**, **direction** (direction change). Ranked by total
impact against cost and risk. Every friction-log ID now sits in exactly one
item; items 20 and 21 hold the ones the first draft left loose.

Status: **done** (built, host-tested, passing the script suite and compiled
for 0.11.0, but not yet run on a board),
**partial** (see the hand-off notes), **todo**.

| # | Item | Type | P1 | P2 | P3 | P4 | P5 | Cost | Risk | Batch | Status |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | **The computer hears every wait.** An `asking` phase for "Still on?" in `/live`, `/focus.json` and the webhook, with an extension notification and dashboard copy. The webhook tracks the last phase *delivered*, resends on reconnect and at boot, retries a failure, and Device shows the last delivery with a send-now button. Fixes I2, W1, W2, W4. | fix | 3 | 1 | 2 | 3 | 3 | S | L | A | done |
| 2 | **Honest idle time.** "Still on?" shows when the owner was last seen; End, and an unanswered question, close the timer at the last touch or movement rather than at the question. The record's end time is the last-seen time, so start plus duration agrees with it. Corrects the misleading comment in `applyHabitDefaults`. Fixes I1, I3. The unconfirmed mark on an unanswered close was built with item 4 in batch B. | feature | 2 | 0 | 3 | 2 | 1 | S | M | A | done |
| 3 | **Overtime outlives the timeout.** On the completion face the session inactivity timeout does not fire before the overtime cap; Keep resets the inactivity clock; Keep files whole minutes, so the pill and the record agree, and the remainder carries into the next count; a press in the first second after "+5 minutes" turns into Keep is ignored. Fixes O1, O2, O3. "+5" now stands beside Keep once it is offered (batch D). | feature | 1 | 1 | 2 | 3 | 1 | M | M | A | done |
| 4 | **Accountant-ready export.** Exact minutes plus four-place hours. A work-only CSV, and a per-day per-activity summary. An offset column and a BOM. Extensions not counted as Pomodoros. Statuses `kept` and `ended` instead of `interrupted` for owner choices. An `unconfirmed` mark for idle-closed timers (item 2). Charts keyed by name and side. Fixes D1 to D4, D8, D10. | feature | 2 | 1 | 3 | 1 | 1 | M | L | B | done |
| 5 | **Time and network away from home.** Install the zone at boot. Fix Mexico City and the Azores. Take the zone from the browser at setup. Back-fill an open timer's start when the clock arrives. Let a later browser correct a clock that was only ever set by a browser. Retry at once when the cube settles after being carried in back-off. Try both networks per attempt. Test the second network when it is saved and keep the old primary until a new one connects. Show the IP on Setup saved. Show the disconnect reason. Apply offline mode even while provisioning. Correct the setup copy. Fixes D5, D6, D7, D14, N1, N3, N4, N6, N7, U5, U6. | fix | 1 | 2 | 1 | 1 | 3 | M | M | C | done |
| 6 | **The break side and turn-to-start keep their promises.** The break selector offers the owed long break first and resets the cycle. The turn baseline ignores break and disabled sides. A session started by a turn whose timer never established closes without writing. Fixes H1, T1, T2. | fix | 1 | 3 | 1 | 2 | 1 | S | L | D | done |
| 7 | **First ten minutes.** Installer URL in the README and on a card in the box. Port copy checked against Waveshare. "Password after a tap". Setup-saved says a second sign-in follows and gives the IP. The Wi-Fi status entry asks before going offline. Fixes U1 to U5. The installer is at `https://jameswatts1990.github.io/pomocube/` (2026-12-28); the printable card is `web/flash/card.html`, published beside it. | fix | 2 | 2 | 1 | 2 | 1 | S | L | C | done |
| 8 | **A glass everyone can read.** A floor on side colours (as reminders already have). A shape on the status dot. A large-name option. A timer brightness level instead of on/off. Tap-to-exit and a timeout for the menu. A slower auto-switch option. Boot errors in a readable colour. The dashboard updates in place on a phase change rather than reloading. Fixes A1 to A10. The menu timeout came with batch E (item 9). A6 (targets of at least 68 px, 9 mm) and A8 (side 1 ships apricot, schema 17) came last; see the hand-off notes. | feature | 1 | 1 | 1 | 3 | 1 | M | M | D | done |
| 9 | **Shared-desk safety.** Back-off after failed PINs. The menu times out and hides a revealed credential. A list of signed-in browsers with sign-out. A PIN-only regenerate. Fixes P1 to P3 and the session edges in stress test 5. | fix | 1 | 1 | 1 | 0 | 2 | S | L | E | done |
| 10 | **Campus network route.** A `/help` section and README note on campus IoT networks, with the MAC shown on Device and in the menu. Fixes N8. New evidence; this is not WPA2-Enterprise. | fix | 0 | 3 | 0 | 0 | 1 | S | L | C | done |
| 11 | **Gentle start.** A side setting that starts at 10 minutes and offers +10 instead of a break. | feature | 0 | 1 | 0 | 3 | 0 | M | L | D | done |
| 12 | **Storage honesty.** The storage mark offers "export now" and the date of the last export. After a trim, the menu says how far back history goes. Fixes D12, D13. | fix | 1 | 1 | 2 | 1 | 1 | S | L | B | done |
| 13 | **Battery honesty.** Say why a session closed. Refuse a new session at critical. Make the sag reseed load-aware. Fixes B1 and the ageing-cell risk. | fix | 1 | 1 | 1 | 1 | 1 | S | M | D | done |
| 14 | **History off the render path.** A small daily summary index, so standby and the dashboard do not scan the whole store. Measure first. | feature | 1 | 1 | 1 | 1 | 1 | M | M | B | partial |
| 15 | **Unique cube names.** `POMO-CUBE-XXXX` for the setup network. The per-cube web address (`pomocube-xxxx.local`) was built and then reverted at the owner's request: every cube stays `pomocube.local`, so two cubes on one network still contend for it. Fixes N5 for setup only. | feature | 0 | 1 | 0 | 0 | 2 | M | M | C | partial |
| 16 | **HTTPS webhook with a shared secret**, so Slack, Teams and cloud automations work without a relay. Certificates decided, build deferred: see the batch E notes. | feature | 2 | 0 | 0 | 0 | 2 | L | M | E | todo |
| 17 | **Night-owl days.** Split a timer's minutes across midnight for today and the streak. Keep past days where they fell when the owner changes time zone, by storing the offset with each record. Fixes D11 and the re-bucketing gap. | feature | 0 | 2 | 1 | 1 | 0 | M | M | B | done |
| 18 | **A cube for a desk, not a person.** Per-person profiles on one cube for households and hot desks. Fixes P4. | direction | 0 | 1 | 0 | 0 | 2 | L | H | — | todo |
| 19 | **Presence as a product.** A "do not disturb" face meant to be read by others: full-field colour, large text, always bright while running, as a busy-light [S22]. Depends on where the glass faces on a desk, which needs a board. | direction | 1 | 0 | 0 | 0 | 3 | M | M | — | todo |
| 20 | **Automation that tells the truth.** `/control` answers 409 with a reason when the glass cannot act on a command (menu open, reminder, prompt, nothing running) instead of 202, and keeps no stale command queued. The extension says "cube unreachable, focus lock off" in its popup and notification rather than a "!" badge only. Fixes W5, N9. | fix | 2 | 1 | 1 | 1 | 2 | S | L | E | done |
| 21 | **Record once.** If the checkpoint write after a finish fails, retry it before the next loop pass, and at boot skip a recovered timer whose start and side match the newest record. Fixes D9. | fix | 1 | 1 | 1 | 1 | 1 | S | M | B | done |

### Batches, by the files they touch

Work in a batch shares files, so one session should take a whole batch; two
batches can run in parallel only where the file lists do not overlap.

- **A - the running session and what it reports** (items 1, 2, 3).
  `AppController.cpp/.h` (idle guard, completion face, `livePhase`,
  `updateFocusSession`), `Connectivity.cpp/.h` (webhook, Device page, dashboard
  script), `CoreLogic.h`, `web/focus-extension/background.js`. Built in this
  pass; see the hand-off notes.
- **B - history and export** (items 4, 12, 14, 17, 21, and item 2's
  unconfirmed mark). `HistoryStore.cpp/.h` (`jsonLineToCsv`, `focusSummary`,
  `focusBuckets`, `recordsAfter`, the record format), `Connectivity.cpp`
  (`handleCsvExport`, dashboard charts), `AppController.cpp` (`startExtension`,
  `keepOvertime`, `endFocusSession` statuses, `writeCheckpoint`). A record
  format change needs a version bump and a reader for the old lines.
- **C - network, time and setup** (items 5, 7, 10, 15).
  `Connectivity.cpp/.h` (`updateNetworkLifecycle`, `handleSaveWifi`,
  `syncTimeNow`, `handleClock`, the zone table near line 58, `timezoneField`,
  setup-saved copy), `ConfigStore.cpp`, `FirmwareInfo.h`, `README.md`,
  `web/flash/index.html`. Overlaps batch A only in `Connectivity.cpp`, in
  different functions.
- **D - the glass** (items 6, 8, 11, 13). `AppController.cpp` (turn-to-start,
  break selector, render functions, menu), `BoardHardware.cpp`, `Theme.h`,
  `CoreLogic.h`; `scripts/check_layout.py` must keep passing. Overlaps batch A
  in `AppController.cpp`, so start it after A lands.
- **E - access and automation** (items 9, 16, 20). `Connectivity.cpp`
  (`handleLogin`, sessions table, `handleControl`, webhook transport),
  `AppController.cpp` (menu timeout, `applyRemoteCommand`),
  `web/focus-extension/`.

### Hand-off notes

How to pick up: read `CLAUDE.md`, then this section, then the item's row.
Every batch ends with the `CLAUDE.md` verification suite; Arduino CLI was not
installed on the machine used for this pass, so nothing here has been
compiled. Batch A has not been compiled or run on a board either.

**Batch A, as built (on `main`).**
- *Item 1.* `AppController::livePhase()` returns `asking` while "Still on?"
  stands (opening the menu answers the question, so the menu never stands
  over it). The webhook now remembers the phase it last *delivered* (a 2xx),
  not the last it saw: `Connectivity::updateWebhook()` runs from `loop()` and
  posts `live_` whenever its phase differs from `webhookDelivered_` - at once
  on a change, every `WEBHOOK_RETRY_MS` (30 s) after a failure - using
  `webhookPostDue()` in `CoreLogic.h` (host-tested). The post task now only
  hands back an HTTP status through an atomic; the bookkeeping stays on the
  loop. At boot nothing has been delivered, so the current phase goes out once
  Wi-Fi is up. Saving a new address clears the record. Device > Automation
  shows the last attempt, how long ago and its result, with a **Send now**
  button (`POST /automation/resend`, signed-in only). The extension notifies
  on `asking`; the dashboard tab title and hint say so. Docs: README,
  PRODUCT_GUIDELINES (Automation), the extension README, `/help`.
- *Item 2.* `updateIdleGuard()` stores how long the cube had been untouched
  (`idleGuardSinceMs_`) and the wall-clock moment (`idleGuardSeenWall_`).
  The question shows *Last seen HH:MM*, or *End keeps H:MM:SS* without a
  clock (`check_layout.py` measures it as `idleGuardSeenText`). End and the
  unanswered close keep `idleGuardKeptMs()` (host-tested), discard the timer
  if that is under the provisional window, and back-date the record's end
  stamp to the last-seen moment through `finishEndBackdateSeconds_`. Yes keeps
  everything. `/help` gains a "Still on?" figure; the settings and help copy,
  PRODUCT_GUIDELINES, README and DESIGN are updated. The misleading comment in
  `applyHabitDefaults` is corrected.
- *Item 3.* `sessionIdleTimeoutMs()` keeps the completion face from timing
  the session out before `OVERTIME_MAX_MS`. `keepOvertime()` files whole
  minutes (`overtimeKeptSeconds()` now floors to a minute), carries the
  part-minute into the next count and resets `focusSessionIdleStartedAt_`.
  `overtimeSwapGuard()` ignores a Keep press in the first second after the
  pill changes job. All three host-tested.
- *Left over from batch A.* (a) The unconfirmed mark on idle-closed records
  needs a history field: do it in batch B. (b) "+5 minutes" is hidden while
  Keep is offered; it comes back for a minute after each Keep. Showing both
  needs a layout `check_layout.py` accepts. (c) A restart while "Still on?"
  stands recovers the checkpoint, which still holds the idle stretch; a
  checkpoint written at the question could carry the kept figure instead.
  (d) The firmware version was not bumped; do it in the release that ships
  this batch (`FirmwareInfo.h` and the manifest, guarded by
  `tests/release_metadata_test.py`).
- *Verification.* Host tests, `release_metadata_test.py`, `check_layout.py`,
  `check_theme.py`, `check_web_shell.py`, `check_partitions.py` and
  `verify_gfxfont.py` pass. **Not compiled** (no Arduino CLI here) and not run
  on a board. Compile first, with the FQBN and flags in
  `.github/workflows/verify.yml`.
- *Needs a board.* The webhook retry under a real outage and after a restart;
  the new "Still on?" line at 13 px; that the one-second guard does not
  swallow a deliberate Keep.

**Batch B, as built (on `main`).** Record
format version 3 (`HISTORY_RECORD_VERSION` in `CoreLogic.h`); every reader
still takes versions 1 and 2, and the CRC covers the new fields as before.
- *Item 4.* Activity lines gain `tz` (minutes east of UTC), mode `extension`
  (set by `startExtension`), statuses `ended` and `kept` (`TimerOutcome` replaces
  the `completed`/`switched` bools; `finishSession(TimerOutcome)`), and
  `"unconfirmed":true`. Owner choices: End timer, End session, the End
  confirmation, `/control` end and End on "Still on?" write `ended`; Keep writes
  `kept`; the close-and-start pill writes `switched`. Only the inactivity
  timeout, the battery, a restart and an unanswered "Still on?" write
  `interrupted`. `recordStatusName()` reads old lines: an open timer written
  `completed` reads `ended`; nothing else old can be told apart. The CSV
  (`jsonLineToCsv`) now has `utc_offset`, exact seconds plus minutes and hours to
  four places (`fixed4Text`), a separate `session_wall_seconds` so duration
  columns sum, `unconfirmed`, and no `activity_id`. A UTF-8 BOM leads every CSV
  (`Connectivity::beginCsv`). New routes `/export-work.csv` (work rows only)
  and `/export-summary.csv` (one row per local day, side and name, built by
  `DaySummaryTable` in `CoreLogic.h`, streamed with two days held). Neither
  moves the export mark. The dashboard and session cards count an extension as
  an extension, not a Pomodoro. Charts (`focusBuckets`) are keyed by side and
  name (`seriesSlot`, eight series, overflow folded into the side's first series
  and said so); an earlier name is drawn at half opacity and labelled
  "(earlier name)". Activity names are copied with `utf8Copy` so they are never
  cut inside a character (D8).
- *Item 2's leftover.* `closeIdleTimer(now, answered)`: unanswered marks the
  record unconfirmed and the session auto-ended; End pressed writes `ended` and
  a plain `ended` session. Cards say "not confirmed"; `/help` and the docs say
  why.
- *Item 21.* A failed checkpoint rewrite after a finish is retried at once and
  then every pass, at most once a second (`checkpointStale_`). At boot,
  `recoverCheckpoint()` skips the timer when the newest activity record matches
  it (`recoveredTimerAlreadyRecorded`, host-tested), and skips everything when
  the newest session record already has the checkpoint's session id (a failed
  clear after the session ended). The checkpoint moved to layout 2 (`PKC2`,
  adds the extension flag and the zone); a `PKC1` checkpoint still loads.
- *Item 12.* The export mark is now a place in the store
  (`ExportMark`: the active file's sealing number and byte offset, plus when it
  was taken), so a start-0 record is covered by the next export (D12) and the
  delete form quotes the date the export was taken. A pre-v3 mark still works
  the old way until replaced. JSON and full-CSV exports stop reading when the
  browser goes and only mark if the client is still connected at the end
  (D13). Storage warnings carry **Export now** and the last export date; after
  a trim the menu reads "84% full, from 3 Mar" (`oldestStart()`; measured
  narrower than the row's widest form in every face).
- *Item 17.* `focusSummary` shares each timer's seconds across the local days
  they fall on (`forEachLocalDayShare`, start-anchored), using the record's own
  `tz` where it has one; `dashboardHtml` and `secondsForSidesSince` take the
  part after local midnight (`secondsAtOrAfter`), so the glass and the browser
  agree. `focusBuckets` files by the record's own local day.
- *Item 14, partial.* Not built: it says measure first, and that needs a board.
  `refreshStandbyStats()` now logs how long the summary scan took
  (`[history] standby figures: summary scan N ms`). Fill a store near its trim
  target (an import of a large export is the quick way), return to standby, and
  read the figure; build the daily index only if it is more than a frame or two.
- *Not done.* Back-filling a start-0 record's date (D7) is batch C's. The
  summary can repeat a day when a record for it arrives more than a day out of
  order (it says so in the README). A record's end-local time uses the start's
  offset, so a timer across a DST change shows its end an hour out in the CSV.
  *(Both fixed in batch I, below.)*
  Record zones are only as right as the zone installed when written, which batch
  C's D5 fix (zone at boot) makes true offline.
- *Verification.* Host tests (new: four-place hours, modes and statuses and the
  old-line reader, offsets, UTF-8 copies, midnight shares, the export mark, the
  recovery match, the day summary, chart series, the menu wording) failed to
  compile before the code and pass after. `release_metadata_test.py`,
  `check_layout.py`, `check_theme.py`, `check_web_shell.py`,
  `check_partitions.py` and `verify_gfxfont.py` pass. `HistoryStore.cpp` was
  also compiled and run on the host against throwaway Arduino and LittleFS
  stubs (records, all three CSVs, the mark, recovery, both checkpoint layouts).
  `AppController.cpp` and `Connectivity.cpp` were **not compiled**: there is no
  Arduino CLI on this machine.
- *Needs a board.* Compile first. Then: an export in Excel (BOM, offsets);
  the summary on a long history; the menu "from" date after a real trim; the
  scan timing above; a pulled cable during an export leaves the delete form's
  count unchanged; the checkpoint retry under a failing NVS write is hard to
  provoke and is covered by the boot check.

**Batch C, as built (on `main`).**
Not compiled (no Arduino CLI on this machine) and not run on a board.
- *Item 5.* The zone table moved to `CoreLogic.h` (`TIMEZONE_CHOICES`, now
  with browser zone names) and is host-tested through `posixZoneOffsets()`:
  the Mexico City and Azores assertions failed against the old table and pass
  now. Mexico City is `CST6`, the Azores `<-01>1<+00>,M3.5.0/0,M10.5.0/1`, and
  fourteen zones were added (half- and quarter-hour ones, Bogotá, Caracas,
  Lagos, Pago Pago, Tonga, Adelaide, Darwin). Almaty moved to UTC+5 (Kazakhstan,
  2024). Cairo and Jerusalem are left out: tzdata's rules need hours past 24,
  which newlib is not documented to parse. *(Added in batch I, with Santiago,
  from newlib's source; see below.)* `Connectivity::installTimezone()`
  runs at boot and whenever the zone is saved (D5). Setup step 2 preselects the
  browser's zone by IANA name, then by January/July offsets, while the factory
  zone (`FACTORY_TIMEZONE`) is still saved (U6). `/clock` decides through
  `browserClockVerdict()` (host-tested): a browser may correct a browser-set
  clock by two minutes or more, never an NTP one; an SNTP sync callback records
  the source, and a clock carried in the RTC over a soft restart counts as
  browser-set (D6). Every page offers the browser clock until NTP answers.
  `AppController::updateClockWatch()` back-fills open starts (timer, session,
  overtime, the idle guard's last-seen) from millis when the clock arrives and
  shifts them when it steps, through `clockStepSeconds()`/`backfilledStart()`
  (host-tested) (D7). Each attempt tries both networks,
  `stationCandidate()` (N3); back-off retries at once when the cube is set down
  after moving, at most once a minute, `settledRetryDue()`, fed by
  `Connectivity::noteMotion()`. Network changes on Device are tried before they
  replace anything (`beginChangeTrial()`, a page that polls
  `/setup/network-check`), with the old network rejoined on failure and the
  reason shown above the form (N4). Device and the menu show why the cube is
  offline, `disconnectCause()` (N6). Offline mode applies whenever setup is
  complete (N1). Setup copy and the second-network copy are corrected (N7).
  Setup saved names the `.local` name, the trial's IP and the PIN, and warns of
  the second sign-in (U5).
- *Item 7.* README gains the installer section and a card for the box, but the
  installer address is a placeholder: this checkout has no GitHub remote, so
  the Pages URL cannot be known here. Fill it in (U1, still open). The installer
  and README now say the port is a CH343 serial port, per Waveshare's wiki
  ("uses the CH343P chip to convert USB to UART", GPIO43/44). The OS device
  names given for it are the CH343's usual ones and are not on Waveshare's
  pages (U2). The glass shows the setup password without a press if touch is
  not ready after eight seconds, and the copy says "tap Continue" (U3). Wi-Fi
  status takes two presses to turn offline mode on (U4). U5 is under item 5.
- *Item 10.* `/help` has a "Wi-Fi and time" section with a campus card carrying
  this cube's MAC; README has "University and office networks". The MAC is its
  own card on Device and sits under the reason on the glass's Wi-Fi status,
  without colons (the colon form is too wide for the row).
- *Item 15.* `POMO-CUBE-XXXX` from the last two MAC bytes
  (`cubeNameSuffix()`, host-tested) names the setup network. Batch C also
  made the web address `pomocube-xxxx.local` with `pomocube.local` as an
  alias; **the owner preferred one name to remember, so that part was
  reverted before 0.11.0 shipped** (branch `keep-pomocube-local`). Every cube
  is `pomocube.local` for mDNS and DHCP again, `cubeHostname()` and the alias
  are gone, and every page still reads the name through
  `Connectivity::hostname()`. Two cubes on one network still contend for the
  name (N5); the second is reached by its IP, which Device shows.
- *Left over.* (a) The installer URL (U1). (b) The focus extension's options
  page and README still show `pomocube.local`; they work through the alias, but
  should change in batch E before the alias goes. (c) The firmware version was
  not bumped; the alias's "one release" starts with whichever release ships
  this. (d) `PRODUCT_GUIDELINES.md` and `DESIGN.md` were edited in place in the
  main checkout (local-only files).
- *Needs a board.* That `sntp_set_time_sync_notification_cb()` still fires
  after Arduino's `configTzTime()` (if it does not, browsers keep offering the
  clock - harmless); the alias resolving; a change trial on a live connection,
  including the page surviving the cube stepping away; the settled retry; the
  help page's heap with the new section.
- *Verification.* Host tests, `release_metadata_test.py`, `check_layout.py`,
  `check_theme.py`, `check_web_shell.py`, `check_partitions.py` and
  `verify_gfxfont.py` pass.

**Batch D, as built (branch `claude/clever-roentgen-aca6e5`, from `main` at
`4efd807`).** Not compiled (no Arduino CLI on this machine) and not run on a
board. Settings schema 15.
- *Item 6.* `turnToStartStep()` and `turnStartedSessionAbandoned()` in
  `CoreLogic.h` (host-tested, failing first) carry the turn rule.
  `updateTurnToStart()` keeps the baseline on the break side and disabled sides
  (T1). A session a turn opened records `sessionFromTurn_` and the pre-turn
  baseline; `sessionEstablishedAny_` is set wherever a timer establishes
  (provisional to active, `startBreak`, `startExtension`). Lifting the cube
  while the turn's provisional stands calls `closeEmptyTurnSession()`: no
  focus-session record, the checkpoint cleared, standby with the old baseline
  restored (T2). The break selector reads `breakChoices()` (host-tested): an
  owed long break first, in the primary style, under a *Long break* eyebrow
  ("Long break due" did not fit at y 52). `startBreak()` resets the cycle for
  any break at least as long as the long one (`breakSettlesCycle()`), so the
  completion pill, the presets and the custom stepper agree (H1).
- *Item 13.* `updateBatteryGuard()` closes only after the reading has held
  critical for `BATTERY_CRITICAL_HOLD_MS` (60 s), then sets
  `batteryClosedNotice_`: standby says *Session closed: battery* in the
  streak's row until charging is detected (B1). `sessionStartAllowed()`
  refuses a start at critical: standby swaps **Start session** for *Charge to
  start*, the start confirmation and turn-to-start both refuse. The stuck-run
  reseed in `BoardHardware::updateBattery()` seeds from the highest refused
  sample of the run (`batteryReseedMillivolts()`), not the one that broke it.
  *Unverified against Waveshare:* the wiki gives GPIO1, the 200k/100k divider,
  an MX1.25 connector "for 3.7V Lithium battery" and the ETA6096 charger, but
  no capacity, cut-off, charge current, termination voltage, charge-status
  line or ADC attenuation. The 3.45 V line and the 60 s hold rest on generic
  cell behaviour and need a board (README, "The battery gauge").
- *Item 8.* Side colours have a floor: `readableAccentRgb565()` (host-tested
  over the colour range; Theme.h asserts the four defaults are untouched),
  applied in `ConfigStore::validate()` (A4). The status dot is
  `drawStatusMark()`: filled in the text colour online, an open ring with a
  stroke in danger text offline (A1). Large names (`largeNames`) set the
  running name in the body face at 50, fitted to 130 px (A2). The timer level
  (`timerLevel`: dim, quarter, half, full; `timerDimTarget()`, host-tested)
  replaces the keep-bright box, which migration 15 carries over as full (A3).
  The menu has a **Close** pill at (88, 176); `hitAt()` lets an exact hit on a
  rectangle inside the ring's middle beat the middle's press (A5). The switch
  offer waits `switchWaitSeconds` (threshold, 10 s, 30 s or never;
  `offerWaitMs()`, `offerCountdownSeconds()`, `offerSwitchDue()`, host-tested)
  (A7). Boot errors use `theme().dangerText` (A10). The dashboard swaps
  `#dash-top`, `#dash-strip` and `#dash-figures` in place from a fetch of the
  page instead of reloading; a failed fetch reloads (A9). The menu timeout is
  left to batch E. A6 and A8 were unchanged here (see "Item 8, finished" below).
- *Item 11.* `gentleStartMask` (bit per side, on Sides inside the Pomodoro
  fields). The first Pomodoro of a session on that side runs
  `GENTLE_START_MINUTES` (10) and does not count to the cycle; the completion
  face leads with **+10 minutes** (`startExtension(now, 10)`, an extension
  record) and moves the break to the lower row, with no Keep, until the run
  reaches the side's length (`gentleStartMinutes()`, `gentleOffersMore()`,
  host-tested). Spent only once the timer establishes.
- *Item 3's leftover.* The completion face moved up six rows; once Keep is
  offered the lower row holds **+5** (44 px) and **Keep +Nm** (114 px) side by
  side. `check_layout.py` now measures the Keep label as "Keep +99m" (it had
  been falling back to the six-digit stand-in) and the selector's choices.
- *Schema 15.* `timerLevel`, `switchWaitSeconds`, `largeNames`,
  `gentleStartMask` appended after `controlToken`. A schema-14 blob (700 bytes,
  `DeviceConfigV14`, asserted) is the new layout's prefix and is read straight
  in. Sizes were checked on the host with a stub `Arduino.h` (704 bytes now).
- */help.* New figures: the standby mark's two shapes, *Closed by the battery*,
  *Large names* (when set), *Gentle start*, *Long break due*, the completion
  face's new rows, the menu's Close pill; the hand-over sentence quotes the
  switch wait; the power and battery facts quote the new rules.
- *Coordination with batch E.* Batch D took schema 15; E should take 16 on
  top, or renumber at merge. D edits `handleTouch()`'s `DeviceMenu` case (the
  Close pill) and `hitAt()`, but not `updatePower()`'s menu early return or
  any timeout. D's `updatePower()` change is the timer-level line only.
- *Needs a board.* Compile first. Then: the 60 s critical hold on a real
  discharge and the reseed figure after a long outage; a knock-and-lift with
  turn-to-start; the Close pill against the middle's press; the status mark
  and large names at arm's length; the dashboard swap after a pause and after
  a completion (scroll position kept).
- *Verification.* Host tests (new assertions failed to compile first, then
  pass), `release_metadata_test.py`, `check_layout.py`, `check_theme.py`,
  `check_web_shell.py`, `check_partitions.py`, `verify_gfxfont.py` pass.
  `PRODUCT_GUIDELINES.md` and `DESIGN.md` were edited in place in the main
  checkout (local-only).

**Batch E, as built (branch `claude/nostalgic-hodgkin-f372ef`, from `main`
at 4efd807).** Not compiled (no Arduino CLI on this machine) and not run on a
board.
- *Item 20.* `remoteVerdict()` in `CoreLogic.h` (host-tested) judges a verb
  against a `RemoteGlass`: the menu open, a question on the glass ("Still on?",
  "End this session?"), and what the timer underneath is doing (none,
  starting, running, paused, moving, finished). The glance and a reminder are
  looked through, as before for pause; a dimmed paused timer counts as that
  timer and is woken. `AppController::applyRemoteCommand()` publishes the
  glass to `Connectivity::setRemoteGlass()` at the end of every pass,
  `handleControl()` answers 409 `{"refused","reason","message"}` from it
  (or `busy` when a command is already waiting in the slot), and
  `applyRemoteCommand()` judges again before acting and drops a command that
  no longer holds - so nothing stays queued. Changes on purpose: End is now
  refused while the menu is open or a question stands (it used to act), and a
  pause of a timer not yet established reads `starting` rather than a silent
  no-op. The extension records whether a session was open when the cube was
  last heard from (`storage.session`) and, on the first failed poll after that,
  raises a "Cube unreachable" notice saying whether the lock is off
  (fail-open) or holding; the popup says the same in words, the badge reads
  OFF and the toolbar title carries the sentence. An unreachable cube with no
  session open is not announced: it has usually gone to sleep. Gated by the
  existing notify setting, whose label now says so. Extension 0.3.0.
- *Item 9.* `pinBackoffMs()`/`pinWaitRemainingMs()`/`pinFailuresAfterQuiet()`
  (host-tested): three free tries, then 2 s doubling to 5 min, forgotten after
  a day; during a wait no PIN is checked, and the form and `Retry-After` say
  how long. The PIN is compared in constant time (`pinEquals()`). Menu:
  `menuTimeoutAction()` hides a revealed credential after 30 s untouched and
  closes the menu after 60 s, back to `menuReturnState_`
  (`AppController::updateMenuTimeout()`, called from `updatePower()` just
  before its early return). Sessions: table layout 2 in `pomosess` adds a
  `browserLabel()` per slot and a tag of the PIN (SHA-256 of `pomosess:` and
  the PIN, first 8 bytes); a table under another PIN is dropped at load, so a
  factory reset no longer leaves a "signed-in" browser. A layout-1 table is
  carried over only if setup is complete. `sessionAge()`/`sessionRedated()`
  (host-tested): undated sessions and sessions ahead of a stepped-back clock
  are accepted and re-dated by `Connectivity::dateSessions()` once a second;
  no wrap. `chooseSessionSlot()` (host-tested): free slot first, then oldest.
  Device page: **Signed-in browsers** (label, signed in, last seen since the
  restart, held in RAM) with `POST /sessions/revoke` per other browser, and
  **New PIN only** (`POST /security/new-pin`, typed NEW PIN,
  `ConfigStore::regeneratePin()`), which keeps the setup password and both
  tokens. `User-Agent` is now a collected header. No settings schema change.
- *Batch C's leftover.* The extension's options page and README use the
  cube's own `pomocube-xxxx.local` and explain the alias's one release; the
  README documents the 409 answers.
- *Item 16, deferred with the certificate question decided.* Certificates:
  the Mozilla root bundle ESP-IDF compiles into the firmware
  (`esp_crt_bundle_attach`, CONFIG_MBEDTLS_CERTIFICATE_BUNDLE), kept current by
  firmware updates; never `setInsecure()`, and no owner-supplied pins (an owner
  cannot be asked to rotate a leaf certificate). The shared secret: an
  HMAC-SHA256 of the body in an `X-Pomo-Signature` header with a timestamp,
  for the plain-`http://` webhook too. Why not built now: (a) whether Arduino
  core 3.3.11's prebuilt libraries carry the bundle, and which
  `NetworkClientSecure` call attaches it, has to be settled by compiling, which
  this machine cannot; (b) a TLS handshake wants roughly 40-50 KB of heap on
  the webhook task while pages stream, which needs measuring on a board first;
  (c) Slack's incoming webhooks need a `text` field and Teams' workflows their
  own shape, so "works with Slack" also means a payload-format choice, which is
  a product decision; (d) the secret needs a settings field, and batch D took
  schema 15 - take 16 when building this. Order: compile and measure (a, b),
  then the signature on `http://`, then HTTPS.
- *Functions touched in `AppController.cpp`* (for the merge with batch D):
  `applyRemoteCommand()` rewritten, `remoteGlass()` and `updateMenuTimeout()`
  added beside it and beside `updatePower()`, and one call added in
  `updatePower()` just above the "Everything below is about leaving the
  current screen" comment. Nothing else. `AppController.h` gains the two
  declarations after `applyRemoteCommand`. `ConfigStore.cpp/.h` gain
  `regeneratePin()` only.
- *Connectivity.cpp, for the merge with batch D:* `KEPT_HEADERS`, `loop()`
  (the dating tick after the radio policy), the session functions near
  `loadSessions()`, `authenticated()`, `requireLogin()`, `handleLogin()`,
  `handleControl()`, `handleLogout()`, `regenerateSecurity()`, new handlers
  after `handleRegenerateSecurity()`, `configureRoutes()`, the stylesheet
  (`.browsers` after `.cube-list`), `handleStatus()` (control-token and
  focus-link copy, the security and browsers sections at the end), and three
  `/help` strings (the menu screen caption, "The menu" article, the focus-link
  articles). Batch D edited `helpScreens` and `handleHelp` facts too.
- *Needs a board.* Compile first; the new code is ordinary Arduino and
  mbedTLS calls already used elsewhere in the file. Then: a 409 from each
  refusal (menu, "Still on?", moving, dimmed pause then resume); the menu's
  30 s and 60 s; the back-off with a wrong PIN four times; the browsers list on
  a phone and a laptop, revoking one; NEW PIN keeping the focus lock working;
  upgrading a cube with a layout-1 table keeps its browsers; the help page's
  heap with the longer copy; the extension's notice by unplugging the cube
  mid-session.
- *Verification.* The new host tests failed to compile before the code and
  pass after; `release_metadata_test.py`, `check_layout.py`, `check_theme.py`,
  `check_web_shell.py`, `check_partitions.py` and `verify_gfxfont.py` pass;
  `node --check` passes on the extension's scripts. `PRODUCT_GUIDELINES.md`
  was edited in place in the main checkout (local-only file).

**Merged.** Batches A to E are on `main`. B and C met only in
`CoreLogic.h`, `tests/core_logic_test.cpp` and this file, where each added
its own block at the same place; both blocks were kept. E met D in the same
three files and in `AppController.cpp` (D's `closeEmptyTurnSession()` and E's
`remoteGlass()` were added at the same place; both kept) and in the `/help`
menu caption, which now says both that Close or a hold leaves and that a
minute untouched closes the menu. E's menu timeout sits beside D's Close
pill, and item 8's row now credits it to E. The host tests and the script
suite pass on each merge. None of it has been compiled.

**Compiled, release 0.11.0.** `main` compiled with Arduino CLI 1.6.1, ESP32
core 3.3.11, GFX Library for Arduino 1.6.7 and Adafruit GFX 1.12.6, with the
FQBN and flags in `.github/workflows/verify.yml`, plus `--warnings all`.
- *No compile errors.* The three suspects all compile and link as written:
  batch C's `mdns_delegate_hostname_add()` alias, batch C's
  `sntp_set_time_sync_notification_cb()`, and batch E's mbedTLS SHA-256 and
  session-table code. Whether the alias resolves and the SNTP callback fires
  after `configTzTime()` is still a board question.
- *Four warnings fixed, in sketch code.* `powerSettingsOf()` casts
  `timerDimAfterSeconds` to the preset's `uint16_t` (validated to 15-900, so
  nothing changes). `TIMER_DIGITS_SIZE` went from 12 to 16 for
  `-Wformat-truncation`: output is identical below 1000 hours, and past that the
  digits are now shown in full instead of cut off. That is the only behaviour
  change, and it is out of reach in practice. The probe-request counter is
  incremented as `x = x + 1` (C++20 deprecates `++` on a volatile), and an
  unused `CENTRE` in `focusDonutChart()` is gone.
- *One warning left, not ours.* GFX Library for Arduino 1.6.7's
  `Arduino_GFX::flush(bool)` hides `Print::flush()` (`-Woverloaded-virtual`).
  It is inside the library and harmless to the sketch.
- *Size.* The app image is 1,618,192 bytes, 51% of the 3,145,728 byte
  `huge_app` slot (`check_partitions.py` budget 85%). Global variables take
  56,876 bytes (17%) of 327,680, leaving 270,804 for locals.
- *Version.* `FirmwareInfo.h`, the installer manifest and page say 0.11.0, the
  release. Release notes are in `RELEASE_NOTES.md`. (The per-cube web address
  and its alias were reverted after this compile; recompile before flashing.)
- *USB mode, flagged, not changed.* The workflow builds with `USBMode=hwcdc`.
  Waveshare's wiki says the USB-C port goes through the CH343P bridge to UART0
  (GPIO43/44) "for firmware flashing and log printing", and does not say the
  native USB pins (GPIO19/20) reach the connector. With `CDCOnBoot=default`,
  `Serial` is UART0, which is the bridge, so the flag looks harmless: it only
  configures a native USB peripheral that is not wired out. The wiki gives no
  Tools values for this board in text (its settings are in an image), and the
  schematic could not be read as text, so the flag was left as it is. Check
  the schematic before changing it. *Settled by batch J below: GPIO19/20 are
  not connected, and the flag stays.*

**Item 8, finished (A6 and A8).** On top of main 3a25866. Compiled with
Arduino CLI 1.6.1 and the FQBN in `verify.yml`: no errors, 1,618,450 B (51% of
the huge_app slot), globals 56,876 B. The only warnings are the ones batch F's
branch already fixes (AppTypes.h narrowing, volatile `++`); none come from this
change. Not run on a board.
- *A6, touch targets.* Rather than redraw any pill (the circle has no rows to
  spare, and every `/help` figure is built from the same rectangles), each
  target grows: at least `HIT_SLOP_PX` beyond what is drawn, and on a short
  axis as far as it takes to reach `MIN_TARGET_PX`, 68 px or 9 mm at 7.5 px/mm
  (`targetSlop()`, `inTarget()` in `CoreLogic.h`, host-tested, failed first).
  The review's sources cite no target-size guidance, so the figure is the
  ~9 mm that Microsoft's and Material's touch guidance give; Apple's 44 pt is
  about 7 mm, which is what the old 52 px reached. Every 28 px pill (standby's
  *Start session*, the stepper's and onboarding's *Back*, *Next*, the menu's
  *Close*) is now 68 px tall to touch, the 30 and 32 px prompt pills likewise.
  Overlapping targets go to the nearer drawn rectangle, as before.
  `hitAt()` moved its rectangle search into `nearestTarget()`.
- *The menu's Close.* The ring's middle gives way to it (a press meant for
  Close that the middle took would act; the reverse only leaves). It now also
  reaches into the wedges' undershoot below it, short of the drawn band: the
  touched ring used to take its lower half, which left Close 16 rows deep. It
  reaches only 12 px upwards, because the hint row above says what tapping the
  middle does. About 50 x 88 px in all.
- *A side effect to watch.* On the paused timer a tap on empty space resumes,
  and **End** (immediate) is now 6 px taller each way to touch. The menu's hint
  row is untouched; standby's empty space does nothing either way.
- *A8, side 1.* Side 1 ships apricot, `T_APRICOT` 0xFE72, `#ffce94`: exactly
  encodable, 12:1 under ink, ΔE76 40 or more from lime, lilac, coral and the
  break's mint. Settings schema **17** (renumbered from 16 at the 0.12.0 merge, which
  the screen-off change on `main` had taken) changes no layout; its step moves side 1
  only while it is still mint (`sideColourForSchema17()`, `Theme.h`,
  host-tested; failed first). Mint on any other side, or any other colour on
  side 1, stays. Theme.h asserts no default is the break colour.
  `scripts/check_theme.py` now also holds every side accent's CSS value to its
  Theme.h constant (it checked only two dark tokens before), so a default
  changed on one surface and not the other fails. The site declares
  `--apricot` and `.activity-card` falls back to it for side 1. The installer
  declares only lime and lilac, the two it draws, and draws no side, so it is
  unchanged. The donut's hatch stays: an owner may still choose mint.
- *Help.* The Touch article gives the 9 mm, and a new *Colours* article says a
  break is always mint and no side ships in it. The help figures draw pills,
  not targets, and read side colours from the live settings, so they still
  match the glass.
- *Docs.* `DESIGN.md` §1, §3, §4, §4a and §7, `PRODUCT_GUIDELINES.md` (touch,
  accents) and the README's palette table, edited in place (the first two are
  local files in the main checkout).
- *Item 7.* The installer URL was filled in on 2026-12-28, when the project
  went to `https://github.com/jameswatts1990/pomocube`; Pages publishes it at
  `https://jameswatts1990.github.io/pomocube/`.
- *Needs a board.* Upgrade a cube on schema 15 with side 1 still mint and one
  with side 1 changed; press each grown target at its edges, the menu's Close
  from below, and a paused timer's empty space near End.

**Batch I, as built (branch `claude/silly-cohen-e657e0`, from `main` at
0.12.0).** The known limits batches B and C recorded. Not compiled, at the
owner's request (batch K compiles this round), and not run on a board.
- *Clock changes in the CSV.* History record format 4
  (`HISTORY_RECORD_VERSION`): a line gains `"tzEnd"`, the offset its end fell
  in, written only when it differs from the start's `"tz"`, so an ordinary
  line is unchanged in size. The writer works it out through
  `endOffsetMinutes()` (`CoreLogic.h`), which trusts the zone installed now
  only when it gives the start the offset the record holds: a recovered timer
  carries its own zone, and a different installed zone says nothing about its
  clock changes. Sessions get the same field. Readers take versions 1 to 3 as
  before; `recordEndOffset()` decides the end's zone for any version (a v4
  line without `tzEnd` ended in its start's zone; a v3 zoned line is derived
  as above; a line with no zone is shown in the installed zone, as before).
  The full and work CSVs gain `end_utc_offset`, appended last so no existing
  column moves, and `end_local` is written in it. 0.12.0 firmware reading a v4
  line ignores `tzEnd`; there is no version gate on import, as before.
- *Repeated days in the summary.* `buildDaySummary()` (`CoreLogic.h`) replays
  the store: pass 1 is a dry run of the old streaming table that notes every
  day that would be written out and then get another row (`DaySummaryTable::add`
  now says so, and tracks `flushedBefore`, which covers the full-table flush
  too); pass 2, only when there are late days, totals those days alone into a
  held table; pass 3 streams the rest, skipping late days and slotting their
  held rows in by date. Two passes in the common case, three otherwise. Pass 3
  flushes on the same newest day and holds a subset of pass 1's rows, so it
  never writes a day out sooner than pass 1 did (the argument is in the
  comment). At most 16 late days and 24 held rows; past that, a day repeats
  as before with its seconds all counted. The tables (about 2.4 KB) are
  allocated on the heap for the export; if that fails, `/export-summary.csv`
  answers 503 with a plain sentence before any of the file is sent
  (`Connectivity::handleSummaryCsvExport`).
- *Cairo and Jerusalem.* Settled from source, not documentation: Espressif's
  newlib fork (`espressif/newlib-esp32`, branches `esp-4.3.0` and `esp-4.6.0`,
  read for this batch) parses the rule time with `sscanf "/%hu..."`, no range
  check, and `__tzcalc_limits` adds the seconds to the day. Upstream newlib's
  sourceware git could not be read (it refused automated fetches), and which
  fork branch the toolchain in core 3.3.11 was built from is not stated in
  Espressif's crosstool-NG release notes. So the zones are in the table,
  Cairo (`EET-2EEST,M4.5.5/0,M10.5.4/24`), Jerusalem
  (`IST-2IDT,M3.4.4/26,M10.5.0`) and Santiago (`<-04>4<-03>,M9.1.6/24,M4.1.6/24`,
  left out for the same reason), and `HARDWARE_TEST_PLAN.md` 3.1a checks them
  on the cube. `posixZoneOffsetAt()` models newlib's evaluation (unsigned
  hours added to the day, start in standard time, end in daylight time,
  southern summer when the start comes later) and refuses a signed hour,
  which newlib's `%hu` would wrap. The tests hold all three, and London, to
  their 2026 changes to the minute, and every table entry to its label in
  January and July. Note for later: Espressif's release notes for the
  esp-14.4.0 toolchain say `tzset` now accepts a signed rule time, so a
  future core may read these strings differently; 3.1a would catch it.
- *Verification.* The new host tests (end offsets, late days in the summary,
  the zone model and the three zones) failed to compile before the code and
  pass after. `release_metadata_test.py`, `check_layout.py`, `check_theme.py`,
  `check_web_shell.py`, `check_partitions.py` and `verify_gfxfont.py` pass.
  `HistoryStore.cpp/.h` and `Connectivity.cpp` were not compiled. Watch for
  these in batch K: the generic lambda `replay` in
  `HistoryStore::daySummaryCsv` (C++14 or later), and `<new>` for
  `std::nothrow`.
- *Needs a board.* 3.1a; 1.4's summary on a store with a recovered timer and
  the new `end_utc_offset` column; a timer run across a real clock change (or
  with the zone switched mid-timer, which `endOffsetMinutes` deliberately
  ignores) is hard to stage and is covered by the host tests.
- *For batch K.* `RELEASE_NOTES.md` should say history records move to
  format 4 and the CSVs gain `end_utc_offset`; `HARDWARE_TEST_PLAN.md`'s title
  and results template need the new version.

**Next, in order.**
1. **The board test.** Flash 0.13.0 (`main`, compiled clean; see "Release
   0.13.0" below) to a board and work through `HARDWARE_TEST_PLAN.md`, which
   gathers batches A to J's "needs a board" lists, the "Needs a physical
   board" section and the README's hardware checks into one ordered
   checklist with a results template. First the SNTP callback and the heap
   with the longer help page; batch I adds 3.1a and the new column in 1.4.
2. ~~Settle the USB mode flag against the schematic.~~ Done in batch J: the
   flag has no effect on this board and stays `hwcdc`.
3. Left over: the daily index (item 14, after the scan has been timed on a
   board); item 16, whose compile question is now answerable on this
   machine and whose heap measurement needs a board (see the batch E notes).

**Release 0.12.0.** `main` carries batches A to G, item 8's last parts and the
setup explainer (`claude/setup-timer-explainer`), merged with its time zones
moved into batch C's tested table in `CoreLogic.h`, and `main`'s screen-off
change (schema 16), with item 8's side colour step moved to 17. Settings schema
17, `RELEASE_NOTES.md` and `HARDWARE_TEST_PLAN.md` moved to 0.12.0. **The web
address is `pomocube.local` on every cube**: the per-cube address batch C
added (`pomocube-xxxx.local`) was reverted at the owner's request before
0.12.0 was cut, so there is no alias to drop. Only the setup network keeps the
MAC suffix (`POMO-CUBE-XXXX`).

**Batch J, board facts from the schematic.** On top of main 83b16e8. Docs
only: no firmware change, not compiled (batch K compiles). Sources: Waveshare's
wiki (<https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28>) and its two
schematics,
<https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28/ESP32-S3-Touch-LCD-1.28-Sch.pdf>
and `.../ESP32-S3-Touch-LCD-1.28_Rev3.pdf`. Both title blocks say Rev3 and
they draw the same circuit (only the antenna matching differs). The first
carries Altium's netlist as text, which is what settles each connection
below rather than a reading of the drawing.
- *USB mode, settled.* The USB-C D+ and D- go through R10/R11 (0 Ω) to the
  CH343P's UD+/UD- and nowhere else; GPIO19 and GPIO20 (U4 pins 25 and 26)
  are on no net. The CH343P's TXD/RXD reach U0RXD/U0TXD (GPIO44/43), and its
  DTR/RTS drive EN and GPIO0 through an EMH4T2R pair (the automatic
  download). So `USBMode` configures a peripheral that is not wired out and
  has no effect. It stays `hwcdc`, the first entry of the core 3.3.11 menu
  (`esp32s3.menu.USBMode.hwcdc`), so a fresh IDE matches the build. README's
  table gains USB Mode and Upload Mode rows (both "the default"); the
  "Reaching the serial console" section and a comment in `verify.yml` cite
  the schematic. `release.yml` and `web-flasher.yml` use the same FQBN,
  unchanged. `CDCOnBoot` must stay Disabled, as before.
- *32 kHz crystal: none.* Only X1, 40 MHz. `XTAL_32K_P/N` (pins 21/22) are
  GPIO15/16, brought out to the 12-pin GPIO header. Time kept through deep
  sleep runs on the internal RC; drift still needs a board (README, "Time").
- *Power switch: none.* Only BOOT (GPIO0) and RESET keys.
- *Buzzer or motor: none fitted.* Q3/Q4 and P4/P5 are marked NC; their gates
  would sit on GPIO5 (TP_INT) and GPIO4 (IMU_INT1).
- *Battery.* The charger is an **ETA6098** on both schematics; the wiki's
  text says ETA6096. ISET is 160 kΩ, which the schematic's own table maps to
  **1 A**. STAT is on no net: no charge-status line. There is **no
  protection IC** on the board: the cell goes straight to the charger, the
  200k/100k divider (R13/R14, confirmed) and the power path, so any
  over-discharge cut-off is the cell's own. Power path: USB through D1 to
  VSYS; Q2 (AO3401) joins the cell to VSYS only without USB. That
  contradicted the README's line that a cube on a finished charger "runs from
  the cell"; corrected to say it runs from USB and only the idle cell's
  resting voltage falls (needs a board). The "1000 mAh cell" in the power
  model is now marked as an assumption: no capacity is documented.
- *Still unverified.* Cell capacity, the charger's termination voltage (the
  ETA6098 datasheet was not read), ADC attenuation, the OS port names (the
  schematic names only the chip; the installer copy now says "usually" and
  leads with the unplug test), and which SKU a unit is (Waveshare also sells
  an `-B` variant, SKU 26959; no schematic is labelled for it).
- *Installer address (U1).* Settled after batch J (2026-12-28): the
  project is at `https://github.com/jameswatts1990/pomocube` and the installer
  at `https://jameswatts1990.github.io/pomocube/`, in the README and its card.
  CI (`verify.yml`) and `web-flasher.yml` run once `main` is pushed and Pages
  is set to GitHub Actions.
- *Docs.* README (install, board settings, serial console, time, power, the
  battery gauge), `HARDWARE_TEST_PLAN.md` ("What is and is not verified",
  3.1, 3.11), `web/flash/index.html` (port copy), `verify.yml` (comment).
- *For batch K.* Batch I also edits `HARDWARE_TEST_PLAN.md` near 3.1 and the
  README's time section; expect small conflicts there and keep both.

**Release 0.13.0 (batch K).** `main` carries 0.12.0, batch I
(`claude/silly-cohen-e657e0`) and batch J (`claude/reverent-mendel-f43402`),
both merged without conflicts, then `main`'s licence, installer address and
tracked guides. Version 0.13.0 rather than 0.12.1 because history records
move to format 4; settings stay on schema 17. `RELEASE_NOTES.md`, the
installer page and manifest, and `HARDWARE_TEST_PLAN.md` (title, 1.1, the
results template) moved to 0.13.0.
- *Compiled.* Arduino CLI 1.6.1, core 3.3.11, the FQBN and flags in
  `verify.yml`, plus `--warnings all`, with the sketch and libraries rebuilt
  from scratch. No errors. One warning, in batch I's code:
  `utcOffsetText()` could not be proved to fit its 12-byte buffer
  (`-Wformat-truncation`). Fixed by clamping the magnitude to 99:59, which
  also stops `INT32_MIN` overflowing on negation; host tests added for both.
  The generic lambda and `<new>` that batch I flagged compiled as written.
  After the fix the clean rebuild shows no sketch warnings; the one left is
  the GFX library's own (`Arduino_GFX::flush(bool)` hides `Print::flush()`),
  as at 0.11.0.
- *Size.* Sketch 1,639,254 B, 52% of the 3,145,728 B `huge_app` slot
  (0.11.0: 1,618,192 B); `check_partitions.py --bin` passes at 85% budget.
  Globals 56,908 B, 17% of 327,680 B (0.11.0: 56,876 B).
- *Verification.* The host tests, `release_metadata_test.py`,
  `check_layout.py`, `check_theme.py`, `check_web_shell.py`,
  `check_partitions.py`, `verify_gfxfont.py` on every font header, and
  `node --check` on the extension's three scripts all pass. Nothing has run
  on a board.

**Leftovers closed after 0.13.0 compiled.** No version bump: they are small
and ship inside the `v0.13.0` tag, which was pushed after them.
- *Batch A's leftover (c).* A restart while "Still on?" stands no longer
  recovers the idle stretch. `writeCheckpoint()` reads the question: while it
  stands, the timer is saved as `idleGuardKeptMs()` would keep it, and the
  session's elapsed time and `savedAt` end at the last sighting
  (`idleGuardSeenWall_`, already back-filled by `updateClockWatch()`), so the
  recovered record's start plus duration agrees with its end.
  `updateIdleGuard()` writes the checkpoint the moment the question is
  raised rather than at the next minute. The recovered record reads
  `interrupted` and carries no unconfirmed mark: the `PKC2` layout has no field
  for it, and adding one means a `PKC3` with its own migration for a mark on
  a restart that has to land inside a ten-minute window. Left as is; the
  docs say so. Not compiled here (the cloud session has no Arduino CLI);
  `verify.yml` compiles it on push.
- *Item 7.* `web/flash/card.html`: the README's card as a self-contained A6
  page, published by `web-flasher.yml` beside the installer.
  `release_metadata_test.py` checks that the workflow publishes it and that
  it carries the README's installer address. Rendered to one A6 page in
  Chromium; not yet printed on paper.
- *Stale guideline.* `PRODUCT_GUIDELINES.md` still described the reverted
  `pomocube-xxxx` addresses; it now says every cube answers at
  `pomocube.local`.
- *Still open, by design or for a board.* Item 14 waits for the scan-time
  measurement; item 15 stays at the setup network by the owner's choice.

**Still deferred, with notes.**
- *Corrections to past history.* Not re-proposed. Items 2 and 4 reduce the need,
  but the JSON CRC blocks even hand edits.
- *WPA2-Enterprise.* Not re-proposed; item 10 is the cheaper route the evidence
  points to.
- *More than one project per side.* Not re-proposed; item 4's name-keyed charts
  remove the worst symptom.
- *Extension store publishing.* Still needs the owner's account. Note that
  managed laptops may block it either way [S23].

### Top five across all five niches

1. **The computer hears every wait** (item 1). It is cheap, it touches every
   persona, and it closes the largest class of silent failure.
2. **Honest idle time** (item 2). It turns the idle guard from a lunch-billing
   machine into the keep, discard or split choice the category has trained
   people to expect [S14].
3. **Overtime outlives the timeout** (item 3). This is the feature built for
   hyperfocus, finished.
4. **Accountant-ready export** (item 4). It is what makes the cube billable,
   and it removes three wrong numbers from the dashboard.
5. **Time and network away from home** (item 5). The hybrid worker's whole week,
   the student's offline term and every traveller's clock.

Do-anyway small fixes alongside them: items 6, 7, 9 and 10, each a day or two
with low risk.

### The single change per niche

- **Remote knowledge worker:** item 1. Status and notifications that never lie
  about what the cube is doing.
- **University student:** item 6. The break side honours the long break, so the
  Pomodoro rhythm works through the physical gesture.
- **Freelancer:** item 2. No unattended stretch reaches an invoice without the
  owner saying so.
- **ADHD and neurodivergent users:** item 3. The good day is kept, however long
  it ran past the bell.
- **Hybrid office worker:** item 5. Online within a minute of arriving, without
  touching the menu.

Each of these changes behaviour, so each needs a `PRODUCT_GUIDELINES.md` entry
first and a `/help` figure after, as `CLAUDE.md` requires.

---

## Needs a physical board

Nothing below was verified on hardware or against Waveshare's documentation in
this pass. Each is a prediction from the code and must be flagged, not claimed.

- **Installer and update.** The update parts preserve NVS and LittleFS on a
  board with real history. The port name the computer shows for the CH343
  (U2; the schematic settles that it is the CH343, not native USB).
- **First boot.** Whether the touch controller ever fails to start (U3).
  Captive-portal behaviour on Android, iOS and Windows through the six-step
  wizard.
- **Orientation.** Whether turn-to-start fires on desk knocks or cube tips at the
  default stability time and the 80 °/s gyro threshold (T1, T2).
- **Light.** Readability of 12/255 across a desk and in daylight. Whether the
  backlight PWM is perceptually linear. Visibility of the completion flash from
  a monitor's distance. On-panel contrast of the status dot and pastel sides
  under office glare (A1, A3, A8).
- **Touch.** Accuracy near the rim. Whether the 68 px effective targets (the
  menu's Close: about 50 px tall) and the 20 px long-press slop work for tremor,
  and whether a grown target ever takes a press meant for its neighbour or, on
  a paused timer, for the empty space that resumes (A5, A6).
- **Clock.** Whether RTC time survives a software restart, watchdog or OTA
  (decides how often D5 bites). How far the clock drifts without NTP (the
  board has no 32 kHz crystal: batch J).
- **Battery.** Sag under sustained Wi-Fi load on new and aged cells. Whether the
  30 s reseed can reach 3,450 mV. The brown-out point, and where a protected
  cell cuts off (the board itself has no protection IC: batch J). The ADC
  divider's real ratio (the schematic gives 200k/100k). Current draw of the continuous-listen setup network (N1's
  battery claim).
- **Radio.** Whether AP plus station in recovery drops a phone when the station
  changes channel. Whether a saved phone auto-joins the setup network during an
  outage and holds the window open indefinitely. mDNS resolution on Android,
  Windows, ChromeOS and in the extension's service worker. What ESP-IDF mDNS
  does on a hostname clash (N5). Chrome's local-network prompt for the
  extension and dashboard [S24].
- **Storage.** Scan time of `focusSummary` and the dashboard on a near-full store
  (item 14). Whether a power cut mid-append leaves only a torn final line that
  `repair()` catches.
- **Sound and vibration.** Whether the board has a buzzer or vibration motor. Not
  checked against Waveshare's documentation, so no non-visual cue is proposed.
- **Presence.** Which way the glass faces when the cube rests on each side, and
  whether colleagues could read it (item 19).

---

## Sources

Where only a search snippet or abstract was available, the entry says so.

- [S1] Epstein et al., "Beyond abandonment to next steps", CHI 2016. https://escholarship.org/content/qt0655n3p4/qt0655n3p4.pdf
- [S2] Epstein et al., "A lived informatics model of personal informatics", UbiComp 2015. https://my.eng.utah.edu/~cs5540/au16/readings/PersonalInformatics-Epstein2015.pdf
- [S3] Microsoft Work Trend Index, "Breaking down the infinite workday", 2025. https://microsoft.com/en-us/worklab/work-trend-index/breaking-down-infinite-workday
- [S4] Kim et al., "TimeAware", CHI 2016. https://terpconnect.umd.edu/~choe/download/CHI-2016-Kim-TimeAware.pdf
- [S5] Learning-analytics studies of procrastination and steady study (abstracts only). https://link.springer.com/article/10.1186/s40561-023-00243-z and https://par.nsf.gov/servlets/purl/10216069
- [S6] Pomodoro, Flowtime and self-chosen breaks in 94 students, Behavioral Sciences 2025. https://www.mdpi.com/2076-328X/15/7/861
- [S7] Silverman and Barasch on broken streaks, Journal of Consumer Research 2023 (via INSEAD Knowledge). https://knowledge.insead.edu/marketing/consumer-streaks-are-motivating-key-keeping-them-alive
- [S8] Lally et al. on habit formation (UCL news). https://www.ucl.ac.uk/news/2009/aug/how-long-does-it-take-form-habit
- [S9] University of Cambridge, UniOfCam-IoT. https://help.uis.cam.ac.uk/service/wifi/connect-to-unicam-iot-wifi
- [S10] University of Bath, UoB-IoT. https://www.bath.ac.uk/guides/connecting-to-uob-iot-if-you-cannot-connect-to-eduroam/
- [S11] Clockify, time rounding. https://clockify.me/help/track-time-and-expenses/time-rounding
- [S12] Harvest, detailed time export (snippet only). https://support.getharvest.com/hc/en-us/articles/360048687171
- [S13] Billing increments (snippets only). https://natlawreview.com/article/what-are-attorney-billing-increments
- [S14] Idle detection in time trackers (snippet only). https://toggl.com/blog/automate-time-tracking-toggl
- [S15] GOV.UK, how long to keep self-employed records (snippet only). https://www.gov.uk/self-employed-records/how-long-to-keep-your-records
- [S16] Marx et al., timing in ADHD, meta-analysis, JAACAP 2021. https://eprints.soton.ac.uk/456003/
- [S17] Hyperfocus and ADHD symptoms in adults. https://pubmed.ncbi.nlm.nih.gov/30267329/
- [S18] Time-skill training with time-assistive devices, randomised trial in children. https://link.springer.com/article/10.1007/s00787-017-1052-5
- [S19] Body doubling in virtual reality, preprint 2025. https://arxiv.org/abs/2509.12153
- [S20] Interview study of adults with ADHD and their tools, preprint. https://arxiv.org/abs/2603.17258
- [S21] Understood.org on rejection sensitivity. https://www.understood.org/en/articles/adhd-and-coping-with-rejection
- [S22] Züger et al., "FlowLight", CHI 2017. https://boyangcs.github.io/CHI17FlowLight.pdf
- [S23] Chromium policy for extension developer mode. https://chromium.googlesource.com/chromium/src/+/main/chrome/browser/policy/extension_developer_mode_policy_handler.cc
- [S24] Chrome, local network access. https://developer.chrome.com/blog/local-network-access
- [S25] Meraki, wireless client isolation. https://documentation.meraki.com/MR/Operate_and_Maintain/How_Tos/Firewall_and_Traffic_Shaping/Wireless_Client_Isolation
- [S26] Slack API, `users.profile.set`. https://docs.slack.dev/reference/methods/users.profile.set/
