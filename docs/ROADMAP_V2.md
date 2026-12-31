# Roadmap to 2.0

The plan for the next major version, written on 30 December 2026 against
1.4.0 and revised the same day with the owner's choices. It changes no
firmware. `PRODUCT_GUIDELINES.md` stays the authority on behaviour: each item
that changes a rule written there rewrites that rule in the same pull request.

## Decisions taken (30 December 2026)

| Decision | Answer |
| --- | --- |
| Who the cube is for, for now | One owner, as a prototype. No other cube needs to survive an update. |
| Backwards compatibility | **Stop.** One clean cut removes every path that exists only to carry older firmware's data forward. After it, nothing is migrated unless the owner says so. |
| Clashes with older versions | Every change that would break data, settings, an export or the focus lock written by an earlier build is listed, here or in its pull request, as a **go / no-go** for the owner before it is built. |
| Settings | One new schema, **22**, holds every field the features below need. It is the only schema 2.0 reads. |
| Features | The list in *What 2.0 contains*. Everything else from the earlier draft is out. |
| 1.6: settings are reset (31 December 2026) | **Go.** Flashing 1.6 starts first-time setup. |
| 1.6: history (31 December 2026) | **Wipe it.** 1.6 formats the history store once on first start; a JSON export of version 5 records imports back. |
| 1.6: signed-in browsers (31 December 2026) | **Go.** Every browser is signed out once. |
| 1.6: going back to 1.4 (31 December 2026) | **Understood.** Going back is first-time setup on the older firmware. |
| 1.7: the best streak already kept (31 December 2026) | **Go.** The best streak in the marks ledger stays as it was counted, without rest days; a longer run under the new rule replaces it. |
| 1.8: focus lock lists (31 December 2026) | **Start from defaults.** Focus lock 0.7.0 clears what 0.6.0 stored and opens its settings, with the link and the lists to set again. |
| 2.0: rollback across a schema change (31 December 2026, Q3) | **Refuse it.** A new image that moves the settings schema keeps itself at once, before it reads its settings, and Device says so; the way back from such a release is the browser installer. |
| 2.0: signed images (31 December 2026, Q4) | **No signing.** The cube checks the image header and ESP-IDF's checksum and SHA-256, and rolls back an image that does not confirm itself; the docs say plainly that images are not signed. |
| 2.0: the release notice on a new cube (31 December 2026, Q5) | **On.** A new cube's Device page asks GitHub from the browser; a cube already set up keeps what it holds (off), and the owner switches it on there. |

## What backwards compatibility exists today

1.4.0 carries a good deal of code whose only job is to read what earlier
firmware left behind. All of it goes in the clean cut:

| Where | What it carries forward |
| --- | --- |
| `ConfigStore.cpp` | A migration step for every settings schema from 4 to 21, reading each older layout (`DeviceConfigV6` to `DeviceConfigV20`, about 70 references) and filling in the fields each release added |
| `ConfigStore.cpp` | Rules that treat an upgraded cube differently from a new one: deep sleep, the dark appearance, reminder intervals and calibration are kept as they were rather than taking today's defaults |
| `CoreLogic.h` | The four power presets of 1.0 and earlier (`POWER_PRESETS_V15`, `POWER_PRESETS_V18`, `POWER_BRIGHTER_SCREEN_1_0`, `legacyPowerPresetValues()`), the old default side colours, and the factory rotation map that assumed USB-C on side 4 |
| `HistoryStore.cpp`, `CoreLogic.h` | Readers for history records version 1 to 4: activity lines with no `record` field, *open* mode from before version 3, the compact *legacy session* card on History |
| `HistoryStore.cpp`, `AppTypes.h` | The version 1 timer checkpoint (`PKC1`, `TimerCheckpointV1`) |
| `CoreLogic.h`, `Connectivity.cpp` | The export mark from before record version 3 (`legacyThrough`) |
| `Connectivity.cpp`, `Connectivity.h` | The signed-in browsers table, layout 1 (`SessionTableV1`) |
| `AppController.cpp`, `ConfigStore.cpp` | Lessons on the glass marked learned for cubes set up before 1.2, and both screens kept on the digits for cubes from before Pip |
| `web/focus-extension` | A lock set up before 0.6.0 keeps blocking its old list until switched |
| `docs/` | Upgrade notes in `USER_GUIDE.md`, the schema steps in `DEVELOPMENT.md`, and the upgrade steps in `HARDWARE_TEST_PLAN.md` (1.1, 1.1a, 1.1b and others) |

The history import reads exports from every earlier version as well; after
the cut it reads exports from 2.0's format only.

## What 2.0 contains

### A. The code, split (1.5)

**A1. Split `Connectivity.cpp`** (12,800 lines) into one file per page or
route family: the shell and stylesheet, setup, Today, History, Sides,
Settings, Device, Help, and the JSON and control routes. Still one Arduino IDE
sketch folder; `check_web_shell.py` follows the files.

**A2. Split `CoreLogic.h`** (10,400 lines) into topic headers - time and
locale, history records and summaries, power and battery, layout and text
fit, marks, Pip, QR - behind a `CoreLogic.h` that includes them all, so the
sketch and the host tests include what they do today.
`tests/core_logic_test.cpp` splits along the same lines.

**No change in behaviour.** Every check in `CLAUDE.md`'s Verification passes
unchanged, the compiled image is the same size give or take the linker's
ordering, and nothing an owner sees moves. The split lands before the cut so
that the cut's deletions are easy to review file by file.

*Clashes: none.*

### B. The clean cut (1.6)

**B1. Settings schema 22.** One new layout with every field 2.0 needs (listed
below), and today's first-boot defaults for all of them. `ConfigStore` reads
schema 22 and nothing else. Any other version, older or newer, is treated as
a new cube: first-time setup with defaults.

**B2. Every migration removed.** The steps for schemas 4 to 21, the older
layout structs, the legacy power presets and colours, the old rotation map,
and the *upgraded cube keeps its setting* rules. A new cube's defaults are the
only defaults.

**B3. One history format.** History stays on record version 5, which already
has what every chosen feature needs. The readers for versions 1 to 4, the
legacy session card, the `PKC1` checkpoint and the pre-version-3 export mark
are removed. Import accepts version 5 exports only.

**B4. One browsers table.** `SessionTableV1` is removed.

**B5. Docs follow.** Upgrade notes come out of `USER_GUIDE.md`, the schema
history out of `DEVELOPMENT.md` is replaced by a short note that 2.0 starts
at 22, and the upgrade steps in `HARDWARE_TEST_PLAN.md` are retired.

**The fields schema 22 adds**, so no later release in this plan needs a bump:

| Field | For |
| --- | --- |
| Rest days: one bit per weekday | C1 |
| Weekly target per side, minutes, and an on switch per side | C2 |
| Appearance mode: light, dark, or follow the time; the light-from and dark-from times | E2 |
| Night brightness: on, start, end, and the scale applied | E3 |
| A bit in `buddyFlags` for day cameos (target met, new mark) | E1 |
| Update notice on or off | G2 |

The *Dark appearance* switch becomes the appearance mode; it is not kept
alongside it.

**Clashes - go / no-go for the owner before 1.6 is built:**

- **Settings are reset.** Flashing 1.6 onto your 1.4 cube starts first-time
  setup: side names, colours, targets, Wi-Fi networks, reminders, PIN and
  calibration are all set again. *Go / no-go.*
- **History.** Your store may hold records older than version 5, from before
  1.0. Two ways:
  - *Keep it*: version 5 records are read as now; any older line is skipped
    and counted in the serial log. Older days disappear from totals and the
    streak.
  - *Wipe it*: 1.6 formats the history on first start, as factory reset does.
  A JSON export taken on 1.4 imports into 1.6 only if every record in it is
  version 5. *Choose one, then go / no-go.*
- **Signed-in browsers** are all signed out once. *Go / no-go.*
- **Going back** to 1.4 after 1.6 is first-time setup on 1.4 too, because 1.4
  does not know schema 22. *For information.*

### C. Time and targets (1.7)

**C1. Rest days.** On Sides, under the targets: tick the days of the week
that are rest days. A rest day with no work does not break a streak and is
left out of *5 of last 7 days*; work done on one still counts, and counts
towards the streak. The standby rim and **Today** in the menu show no target
on a rest day. `PRODUCT_GUIDELINES.md`'s streak rule is rewritten in the same
pull request, with a host test for a streak across a weekend.

*Clash:* the best streak already kept in the marks ledger was counted under
the old rule. It is kept as it is, not recounted. *Go / no-go.*

**C2. Weekly targets.** An optional weekly figure per side, for work that
does not happen every day (*Invoicing: 2 h a week*), set on Sides beside the
daily one. Shown on the dashboard's week tile and in History's week table as a
ring per side. The glass keeps its daily rim; a side with only a weekly
target is not on it.

**C3. The year at a glance.** On History, the last twelve months as a
calendar: one cell per day, shaded by work against that day's targets in the
day ring's colours, rest days marked. A tap on a day lists its sessions. The
history window already reaches 400 days, so nothing new is stored. Its table
form is on the same page, as for every chart.

**C4. Patterns.** A card on History built from the records the cube already
keeps: the hours of the day you focus most, the average unbroken run on each
side, Pomodoros stopped early by side, and each side this week against its
four-week average. Plain sentences first (*You do most of your Writing before
11:00*), the figures under them in a table. Nothing is shown until there are
two weeks of history.

**C5. Weekly review.** On the first day of the week (by the week start under
Appearance), Today opens with last week in one card: work by side against
daily and weekly targets, the best day, the streak, marks earned, and a link
to Sides to change the targets. **Done** hides it until next week; which week
was last seen is kept per browser, not on the cube. The printed week gains
the same summary at its head.

*Clashes: none beyond C1's.*

### D. The web app and the focus lock (1.8)

**D1. Pause, Resume and End session on Today.** The live timer gains the
three buttons, under the same rules and refusals as `POST /control`, signed in
by the browser's own session rather than the control token. Each asks the
cube and shows the answer; the dashboard never assumes it worked.

**D2. Add to home screen.** A web app manifest and icons, served from flash
on a versioned, cached route like the stylesheet, so the dashboard installs on
a phone with its own icon and no browser bar. No offline mode: every page
needs the cube.

**D3. Settings backup and restore.** On Device, one JSON file of every
setting, side, colour, target, rest day and reminder, with the schema version
in it. Never the PIN, the setup password, Wi-Fi passwords or the tokens.
Restore validates every field on the device, as the forms do, and refuses a
file from another schema version.

**D4. A search box on Help.** A filter at the top of `/help` that narrows the
cards and answers as you type, with a jump list of sections. Works without
script too: the jump list is plain links.

**D5. Lists per side in the focus lock.** Each side can have its own allow or
block list, or use the shared one; a break allows everything unless told
otherwise. `/focus.json` gains the side in use and its colour (it did not carry
them before 1.8). Focus lock 0.7.0.

*Clash:* the extension's stored lists change shape. The cleanest cut is to
start 0.7.0 from its defaults and set the lists again; the alternative is to
copy the 0.6.0 list into *shared*. *Go / no-go, and which.* **Decided 31
December 2026: start from defaults.**

**D6. Firefox.** A Firefox build of the extension from the same source, with
the differences between the two browsers in one file, packaged by the release
script beside the Chrome one.

**D7. The badge in a break.** The toolbar badge shows a break's minutes left
in the break colour, where today it shows nothing.

*Clashes: D5 only.*

### E. Pip and the glass (1.9)

**E0. One countdown when a running timer is turned.** Today a turn shows
three screens in a row: the paused screen on the lift, the same screen
counting the switch down (*Writing in 3*, with **Keep** and **Start**), and
then the new side's circle countdown. Only the circle countdown is wanted.
Landing on another enabled side goes straight to it; a short turn in the hand
leaves the running face frozen rather than changing to the paused screen; a
tap or a lift during the count returns to the previous timer, held paused,
which replaces **Keep**. The previous timer is closed as switched only when
the new one is kept. A tap-paused timer still asks *Start name?*, and the
break side still opens its selector at once. The switching rule in
`PRODUCT_GUIDELINES.md`, the user guide and the switch on `/help` are
rewritten with it.

*Built in 1.9 (31 December 2026), with the owner's answers:* the grace in the
hand is 1.5 s (`TURN_GRACE_MS`); the switch wait keeps all four choices - the
usual few seconds, 10 and 30 set the length of the turn's count, and *Only
when I press Start* asks instead of counting; a lift during the count brings
the previous timer back paused by the lift, so setting it on its own side
resumes it; the break side holds the previous timer aside until a length is
pressed. The decisions are `turnGraceHoldsFace()`, `turnLanding()` and
`heldTimerFate()` in `CoreTimer.h`, host-tested. Follow the time with no clock
is dark (the owner's answer for E2).

**E1. Pip notices the day.** A cameo when a side's target is met (once a day
per side) and when a mark is earned, each at most a second and a half, under
the existing *Buddy cameos* switch and a new *day cameos* bit. Drawn on
`/help` with the other cameos.

**E2. Appearance by the time of day.** Appearance becomes *Light*, *Dark* or
*Follow the time*, with the hour each starts. The change arrives under the
ground dip the cube already uses for a swap of paper and ink. The web app's
appearance follows the cube's.

**E3. Dimmer at night.** The board has no light sensor, so a schedule:
between two times every brightness level is scaled down, and a finish flashes
more softly. Off by default. The lowest levels need a board to confirm they
still read.

*Clashes: none (the fields arrive in B1).*

### F. 2.0 - Updates without a cable

**F1. Update from the Device page.** The partition table has had two 3 MB
update slots since before 1.0, unused. The owner chooses a release `.bin`;
the browser sends it to the cube, which writes it to the idle slot, checks it
and restarts into it. The new firmware confirms itself only once it has
started, read its settings and reached the network; otherwise the cube rolls
back to the previous slot on its own. Refused while a session is open or
below a battery floor. PIN required.

**F2. An optional notice when a new release exists.** The Device page asks
GitHub's release list from the browser, never from the cube, and only when
the setting is on. It says which version is out and links to it.

**Where 2.0 starts (checked against main at 1.9.0, 31 December 2026).** Nothing
of F1 or F2 is built, and both are still wanted. What is already in place:

- `partitions.csv` is unchanged: two 3 MB update slots, `otadata`, the
  history store and the core dump, as when this plan was written.
- Every release already publishes the app-only image
  (`PomoCube-esp32s3-<tag>-app.bin`, from `release.yml`) beside the full one.
  That is the file F1 takes; the full image is for the installer only, and the
  updater refuses it.
- Schema 22 already holds `updateNotice` (off by default, carried by settings
  backup), with no control yet. F2 adds the control; no schema bump.
- The image is 2,090,238 bytes at 1.9.0: 66% of the 3 MB slot, about 580 KB
  short of the 85% budget `check_partitions.py` enforces. Room for an updater.
- `PRODUCT_GUIDELINES.md` still says *Do not implement browser-based firmware
  updates in this MVP*. F1 rewrites that rule in the same pull request.
- Since 1.6 a cube reads schema 22 only, so Q3 matters from the first schema
  change after 2.0, not before.

**Clashes - go / no-go before 2.0 is built:**

- **Rollback across a schema change.** If a later release moves the schema
  and fails to confirm, rolling back would start the old firmware on newer
  settings, which it reads as a new cube. Proposed: the updater refuses a
  rollback across a schema change and stays on the new firmware, saying so;
  or it accepts it and the owner sets up again. **Chosen (31 December 2026):
  refuse.** A new image whose schema differs from the one it left keeps
  itself at once and says so on Device.
- **The cached web app (D2)** must not outlive the firmware that served it.
  Already handled: since 1.8 the manifest and icons are requested with the
  firmware version and the stylesheet with its hash. *For information.*
- The first install of 2.0 is through the browser installer as now; every
  update after it can come from the Device page. *For information.*

## Releases

| Release | Contents | Formats | Go / no-go needed |
| --- | --- | --- | --- |
| **1.5** | A1, A2: the split | none | none |
| **1.6** | B1 to B5: the clean cut and schema 22 | schema 22; history v5 only | settings reset; history keep or wipe; browsers signed out |
| **1.7** | C1 to C5: rest days, weekly targets, the year, patterns, weekly review | none | best streak kept as it is |
| **1.8** | D1 to D7: Today's buttons, home screen, backup, Help search, focus lock 0.7.0, Firefox, badge | none (extension lists change) | focus lock lists |
| **1.9** | E0 to E3: one countdown on a turn, Pip and the glass | none | none |
| **2.0** | F1, F2: the updater and the notice | none | rollback across a schema |

1.7, 1.8 and 1.9 touch mostly different files once the split has landed, and
can be built side by side after 1.6.

## Open questions

| # | Question | Default if not answered |
| --- | --- | --- |
| Q1 | History at the cut: keep version 5 records, or wipe | Keep |
| Q2 | Focus lock 0.7.0: start from defaults, or copy the old list into *shared* | Copy into *shared* |
| Q3 | The updater and a rollback across a schema change | Answered: refuse the rollback, stay on the new firmware |
| Q4 | Signed firmware images for the updater | Answered: checksum and rollback only, said plainly |
| Q5 | The release notice: on or off for a new cube | Answered: on |

## Out of 2.0

From the earlier draft and not chosen: session goals, the hard stop,
Pomodoro ratings, comparing periods, billing and invoices, the sign for the
room, break suggestions, the end-of-day summary, Home Assistant over MQTT,
the HTTPS webhook, the daily history index, a larger history partition, the
accessibility pass, and the polish list. Any of them can come back as its own
item later.

## Needs a physical board

The split (1.5) needs one quick pass: boot, a session, the web pages. Then:
first-time setup after the cut; a streak across rest days on the standby
face; Pip's day cameos; the appearance change at its hour; the night levels'
legibility; and the updater's write, restart, confirm and rollback, run with a
deliberately broken image. Each gets its steps in `HARDWARE_TEST_PLAN.md` in
the release that adds it, and none is claimed until it has been run.
