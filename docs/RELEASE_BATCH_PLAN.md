# Release batch plan

How the 63 actions in `RELEASE_REVIEW_PLAN.md` are grouped into batches, which
can run at the same time, and which have to wait for something upstream. Every
action and every related issue in the review is placed exactly once; the index
at the end maps each action to its batch.

## Decisions taken (28 December 2026)

The owner answered B0. These override the defaults written in the batches below.

| Decision | Answer | Effect on the batches |
| --- | --- | --- |
| D1 history amendments | **Exclude and trim**, with restore | B4 and B11 as written |
| D2 reminder log | **No** | B4 drops the *reminder* record kind; B8 drops the writer; B11 drops the export column |
| D3 overtime pill | **Keep as is**; gather feedback after release | A21 is not built in this release |
| D4 reminders outside a session | **Yes, opt-in**, during working hours | B3 adds the fields; B8 builds it |
| D5 gestures on the glass | **Web Help only**; no menu change | A54 becomes a Help and printed-card item in B15 |
| D6 isolation hint | Fixed help line, no detector (default kept) | B9 as written |
| D7 local firmware upload | **Deferred** past this release | A58 is not built; A59 ships in B1 |
| Enclosure | **Point to a source**; no files published | H2 shrinks to README and USER_GUIDE text: where to get one, the cell (A46), cost (A44) and a short mounting and calibration note in place of A57's build guide |
| Bench work | **Owner has a board and a meter** | H1: a subsession writes protocols and templates; the owner runs them |
| Release version | **1.0.0** (from 0.15.0): the public launch | Only B15 changes the version. Settings schema 19, history record 5, focus lock 0.5.0 |
| Installer publishing | **Release tags only** until 1.0.0 | `web-flasher.yml` runs on `v*` tags and by hand, not on every push to main, so batches can merge to main without reaching owners. Schema 19 can still be amended before the tag, because no public build carries it |
| Deep sleep default | **On by default if H1's touch-wake run passes** (fifty clean cycles in the enclosure) | G1 changes the first-boot default for new cubes; existing cubes keep their setting. If the run fails, it stays off and the docs say why |

Each batch that owns a decision rewrites the matching paragraph of
`PRODUCT_GUIDELINES.md` in its own pull request, so B0 no longer blocks
anything.

## Subsessions and what can run at once

**Start now, all at the same time:** B1, B2, B3, B4, B5, H1 protocols, H2 enclosure
text, and the extension half of B8 (A18).

**Wait for B2 merged:** B6.
**Wait for B3 merged:** B7, B8 firmware, B9, B10, and the first half of B14.
**Wait for B4 merged:** B11.
**Wait for B7 and B8 firmware merged (and ideally B6):** B12.
**Wait for B7 and B11 merged:** B13.
**Wait for the owner's bench results:** G1, then the second half of B14.
**Wait for everything:** B15.

## Sense check (28 December 2026)

Every action was traced to a card. Actions A21 (overtime opt-in), A58 (local
firmware upload), the reminder log and the Gestures menu entry are out of
this release by decision. Every other action has an owner. The check found
four things that would otherwise have been left half done:

| Gap | Fix |
| --- | --- |
| Nobody recorded the owner's bench results, yet B14's docs, B12's screen-choice wording (A53), the README hours (A45) and the deep-sleep default all read them | New card **G1 - Record bench results**, waiting on the owner's runs |
| B3 stores a *travel quiet* setting and B14 consults it, but no batch gave it a control | B15's audit adds it under Settings → Screen and battery if B14 did not |
| A schema-19 field could land with no control, or a control with nothing reading it, if a batch stops short | B15 audits every schema-19 field: stored, validated, consulted, on a page, on Help |
| Every merge to main republished the installer | Installer publishing moved to release tags (above) |

The screen break keeps its 10-second default; Help recommends 20 seconds for
the 20-20-20 rule. `RELEASE_REVIEW_PLAN.md` said the default would move; this
plan supersedes it, because a new default for one reminder is a behaviour
change nobody asked for.

## What the owner still has to do

1. **Merge this branch into main** before starting the cards. It carries the
   plan and the installer-publishing change.
2. **Answer H2's three questions** when it asks: where to get the cube body,
   which cell, rough prices.
3. **Answer H1's set-up questions, run the protocols and report the results.**
   Battery runtime per mode, current per row, the hidden-tab cost, fifty
   touch-wake cycles, the dimmed-timer legibility check. G1 then records them.
4. **Review and merge each pull request**, and start each waiting card when
   what it waits for is merged (the order is below).
5. **Run the screenshot script against your own cube**
   (`scripts/capture_screenshots.py`, from B1). Cloud sessions cannot reach a
   cube on your network, so B1 and B15 can only regenerate the images if you
   run it or give them a reachable cube.
6. **Run the board-only checks** each batch adds to `HARDWARE_TEST_PLAN.md`:
   the schema-18 upgrade, Wi-Fi with real networks, the import round trip,
   touch after the layout changes, the setup wizard on a phone, and the final
   two-board pass B15 lists.
7. **Tag `v1.0.0`** on main once B15 merges. That runs `release.yml` (the
   images) and `web-flasher.yml` (the public installer).

## The shape of it

There are three kinds of dependency in this plan, and they decide the order far
more than priority does:

1. **Decisions.** Six actions change a rule `PRODUCT_GUIDELINES.md` states
   today. Nobody writes code for them until the rule is rewritten.
2. **Shared formats.** The settings schema (`POMO_CONFIG_SCHEMA_VERSION`, now
   18) and the history record format (`HISTORY_RECORD_VERSION`, now 4) can each
   move once per release without pain and many times only with a chain of
   migrations nobody will test. So **one batch owns each bump**: B3 takes the
   schema to 19 with every new field in it, B4 takes the record to version 5
   with every new record kind in it. Feature batches *use* those fields; they
   never bump either version themselves.
3. **The physical board.** Battery hours, touch wake and the enclosure cannot
   be produced by code. They run as their own tracks from day one, because they
   are the longest items and two of them are release blockers.

Everything else is about **file contention**, not logic. `Connectivity.cpp`
(7,600 lines: the stylesheet, every page, and `/help`) and `AppController.cpp`
are touched by most batches. The batches below are cut so that two batches
running together mostly touch *different regions* of those files, and the merge
rules at the end say how to keep them from colliding.

```mermaid
flowchart LR
  B0[B0 Decisions] --> B4
  B0 --> B8
  B0 --> B10
  B0 --> B13
  B3[B3 Settings schema 19] --> B7[B7 Locale and time]
  B3 --> B8[B8 Rhythm and attention]
  B3 --> B9[B9 Networks]
  B3 --> B10[B10 Glass legibility]
  B3 --> B14[B14 Carrying and power]
  B4[B4 History record v5] --> B11[B11 History editing]
  B2[B2 Design tokens] --> B6[B6 Design system applied]
  B7 --> B12[B12 Setup wizard]
  B8 --> B12
  B11 --> B13[B13 Automation and reporting]
  B7 --> B13
  B6 --> B15[B15 Accessibility, Help and release]
  B10 --> B15
  B12 --> B15
  B13 --> B15
  B9 --> B15
  B14 --> B15
  H1[H1 Bench measurements] --> B14
  H1 --> B15
  H2[H2 Enclosure] --> B15
  B1[B1 Quick wins] --> B15
  B5[B5 Dashboard polling] --> B15
```

## Waves at a glance

| Wave | Batches that run together | Waits for |
| --- | --- | --- |
| **0** | B0 decisions, H1 bench, H2 enclosure | nothing |
| **1** | B1 quick wins, B2 design tokens, B3 settings schema, B4 history record, B5 dashboard polling | B4 waits for the B0 history decision only |
| **2** | B6 design system, B7 locale, B8 rhythm, B9 networks, B10 glass, B11 history editing | B2 → B6; B3 → B7-B10; B4 → B11 |
| **3** | B12 setup wizard, B13 automation and reporting, B14 carrying and power | B7+B8 → B12; B7+B11 → B13; B3+H1 → B14 |
| **4** | B15 accessibility, Help sweep, screenshots, docs and release | everything |

H1 and H2 run alongside all of it and join at B14 and B15.

---

## Wave 0 - decide, and start the long tracks

### B0 - Product decisions

**Actions:** the decision half of A07/A08, A17, A21, A54, A58, A63, and the
reminder log (Persona 10, issue 3).

**Why first.** Each one rewrites a sentence in `PRODUCT_GUIDELINES.md` or
`DESIGN.md`. Code that runs ahead of the rule is code that may be thrown away.

| Decision | Question to settle | Unblocks |
| --- | --- | --- |
| D1 history amendments | May a timer be excluded or trimmed, by an appended amendment record that leaves the original line untouched? | B4, B11 |
| D2 reminder log | May a dismissed reminder leave a record that is in no total? | B4 (record kind), B11 |
| D3 overtime opt-in | Does *Keep +Nm* become an opt-in ("Count overtime", default off)? | B8 |
| D4 reminders outside a session | May an opt-in mode count wall time during working hours? | B3 (fields), B8 |
| D5 gestures on the glass | The ring has twelve 30° segments and all are taken. Does Gestures replace an entry (About is the candidate, folded into Wi-Fi status), or live inside Help on the web only? | B10 |
| D6 isolation hint | Fixed help line under Wi-Fi status, not a detector. Confirm. | B9 |
| D7 local firmware upload | Does browser upload of a signed `.bin` leave the "not in this MVP" list? | B13 |

**How to progress.** One short pull request per decision: the edited paragraph
in `PRODUCT_GUIDELINES.md` (or `DESIGN.md` for D5) with its reason, written in
the house register. Each is reviewed by the product owner, not by code review.
D1, D2 and D4 should land within the first days because B3 and B4 depend on
them; D3, D5, D6 and D7 can land any time before wave 2 starts.

**Default if undecided.** D1 yes; D2 yes; D3 *test it* (keep Keep, gather
feedback); D4 yes, opt-in; D5 replace About; D6 yes; D7 defer to after release,
shipping only A59. The plan below assumes these defaults and says where a
different answer changes a batch.

### H1 - Bench measurements (needs a board)

**Actions:** A45, A47 (validation half), A03, and the measured half of A53
(does a dimmed timer read across a desk?).

**How to progress.**
1. Add the protocols to `docs/HARDWARE_TEST_PLAN.md` first: cell, meter,
   settings, duration, what to record. A60's results template belongs here, so
   it lands in this step.
2. Two boards, one 1000 mAh protected cell each. Runs: Balanced with a timer;
   Longest battery with a timer; screen-off idle on Wi-Fi; Offline idle; one
   hidden dashboard tab open (A03).
3. Touch wake from deep sleep: the existing test in the plan, fifty cycles, in
   the enclosure.
4. Record results in `HARDWARE_NOTES.md`, replacing "estimated" where a figure
   is now measured.

**Feeds:** B14 (travel behaviour thresholds), B15 (README hours, the honest
"off" text for A47). Start immediately; it runs in elapsed time, not effort.

### H2 - Enclosure and parts

**Actions:** A41, A57, A46, A44.

**How to progress.** A41 is design work outside the firmware: printable files
(STL and 3MF), numbered inserts, a BOM. Commit them under `hardware/enclosure/`.
Then `docs/BUILD.md` (A57): printing, mounting orientation, which board edge is
side 2, cell placement, strain relief, and how mounting changes calibration.
A46 (recommended cell) needs the enclosure's cell cavity and H1's runtime; A44
(build cost) needs the BOM. If the enclosure will not be published, A41 becomes
"the README names where to get one" and the batch is a day long.

**Feeds:** B15 (README "What you need").

---

## Wave 1 - foundations and independent work

All five batches in this wave can run at the same time. B2 touches only the
stylesheet; B3 only `ConfigStore`, `AppTypes.h` and validation in
`CoreLogic.h`; B4 only `HistoryStore` and the record section of `CoreLogic.h`;
B5 only the dashboard's inline script; B1 is spread thin and small.

### B1 - Quick wins and documentation

**Actions:** A35 (stopgap and capture script), A10, A14, A59, A61, A42, A23,
A60 (template only, the rest is in H1), and the 20-20-20 wording in Persona
10's issue 4.

| Action | Change |
| --- | --- |
| A35 | Add `scripts/capture_screenshots.py`: runs Playwright against a cube on the network, or against pages rendered by the host harness if one exists, and writes `docs/images/`. Regenerate now so the README stops showing *Pomo*, *YOUR FOCUS* and the old History icon. It runs again in B15. |
| A10 | Sides page: when a name field differs from its stored value, a line under it says old hours stay under the old name. A few lines of inline script and copy in `handleSides`. |
| A14 | One Help question, one Device-page sentence, one USER_GUIDE paragraph: "The cube is online but my laptop can't reach it". |
| A59 | Device page: firmware version linking to the installer's release list. The browser follows the link; the cube calls nothing. |
| A61 | `scripts/verify_all.sh` and `.ps1`, running the seven checks in `CLAUDE.md`'s Verification section. |
| A42 | Installer and README: "No Chrome?" - the one-off install needs Chrome or Edge; afterwards Safari and Firefox use the web app normally. |
| A23 | USER_GUIDE section "If starting is the hard part". Written now, extended in B12 once the setup choices exist. |
| 20-20-20 | Help and USER_GUIDE copy for the screen break. The 20 s display default for that reminder is a setting, so it moves in B3. |

**How to progress.** Several small pull requests, any order, each one passing
`verify_all`. None waits on anything. This is the batch to hand a new
contributor.

### B2 - Design tokens (stylesheet foundation)

**Actions:** A24, A27, A33.

**Changes.**
- `:root` gains `--space-1` to `--space-7` (4, 8, 12, 16, 24, 32, 48) and
  `--text-xs` to `--text-4xl` (13, 14, 15, 17, 20, 24, 32, 48 px as rem).
  `--stack` becomes an alias of `--space-4`, so nothing that uses it moves.
- Radii collapse to `--radius-sm` 8, `--radius-field` 14, `--radius` 24 and
  `--radius-pill` 999.
- **Only declarations, plus the contrast fixes.** Replacing every literal is
  B6. Landing tokens first lets B6 and any other batch reference them while B6
  is in flight.
- A33: a contrast table added to `scripts/check_theme.py` covering every text
  role on paper, surface and ink in both themes, failing under 4.5:1 for body
  text and 3:1 for large text. Fix the failures it finds (the hero subtext first)
  in `Connectivity.cpp`, `web/flash/index.html` and, where a glass colour moves,
  `Theme.h`, per `CLAUDE.md`'s three-surfaces rule.
- `DESIGN.md`: a new principle, "One scale for space and type", giving the
  steps and the reasoning.

**How to progress.** One pull request. `check_theme.py` must pass in both
themes. Visual change should be close to nil apart from the contrast fixes;
compare screenshots from B1's capture script before and after.

### B3 - Settings schema 19

**Actions:** the storage half of A13, A19, A22, A39, A40, A43, A49, A52, A62,
A63, and the screen-break display default from Persona 10.

**Why one batch.** `ConfigStore` migrates one version at a time. Seven batches
each adding a field would be seven migrations and seven chances to strand a
cube between them. One batch adds every field with a safe default that leaves
behaviour exactly as it is today.

| Field | Default (behaviour unchanged) | Range | For |
| --- | --- | --- | --- |
| networks 3 and 4 (SSID, password) | empty | as networks 1-2 | A13 |
| network join order | by slot | last-success first | A13 |
| clock format | 24-hour | 24 / 12 | A39 |
| date order | day-month | day-month / month-day | A39 |
| week start | Monday | Monday / Sunday | A40 |
| quiet hours on, start, end | off, 22:00, 07:00 | 00:00-23:59 | A43 |
| insistent finish | off | on / off | A19 |
| idle guard minimum | 15 | allow 15, 30, 45 presets | A22 (presets only; check the range) |
| larger text on the glass | off | on / off | A52 |
| travel quiet | on | on / off | A49 |
| reminders outside a session, working hours | off, 09:00-17:30 | | A63 (D4) |
| screen-break display time | 10 s | 3-60 s, own field | Persona 10 |
| hydration pre-fill | 30 min for new cubes | as today | A62 |

**Changes.** `AppTypes.h` config struct; `ConfigStore.cpp` reads, writes,
validation and the 18 → 19 migration; `FirmwareInfo.h` schema 19;
`CoreLogic.h` validators with host tests in `tests/core_logic_test.cpp`
(range-checking, migration of a schema-18 blob, first-boot defaults); a
`DEVELOPMENT.md` migration note. **No UI and no behaviour.** The web forms and
the code that reads the fields arrive in the batches that own them.

**How to progress.** One pull request, reviewed for the migration above all.
Test by flashing a schema-18 cube with history and settings and upgrading
(*needs a board* for the flash; the migration itself is host-tested). If D4 is
answered no, drop the A63 fields; if a later batch finds it needs a field this
batch missed, it is added **here** by a follow-up to B3 before that batch
merges - never as schema 20 within the release.

### B4 - History record version 5

**Depends on:** D1 and D2.

**Actions:** the format half of A07, A08, A09, and the reminder log.

**Changes.**
- New record kinds, appended like every other line, carrying the checksum the
  store already uses:
  - *exclude* - names a timer record by its position in the store; every total
    and export skips that timer from then on.
  - *trim* - names a timer and a new, earlier end; never later (untracked time
    is not counted).
  - *note* - a session note, length-bounded (for example 140 characters),
    escaped on output.
  - *reminder* - type and time of a dismissed life-support notice; in no total.
- Readers apply amendments when they fold the history into totals: the
  dashboard, history charts, CSV, work CSV, summary CSV, and the standby
  figures. Version 4 lines read exactly as before.
- JSON export carries amendments as their own lines with checksums, so an import
  reproduces them; import refuses an amendment whose target is not in the file.
- Segment deletion: an amendment whose target has been deleted is dropped when
  its own segment goes.
- `HISTORY_RECORD_VERSION` 5 in `CoreLogic.h`; host tests for each kind, for a
  mixed v4/v5 store, for an amendment surviving a power cut mid-write, and for
  import round-trips.

**How to progress.** One pull request with no UI. It is the riskiest change in
the plan, because it touches the folding logic every figure comes from, so it
gets the most host tests and lands early to have the longest soak.

### B5 - Dashboard polling

**Actions:** A02.

**Changes.** The dashboard and Today scripts in `Connectivity.cpp` (the
`setTimeout(poll, ...)` at the foot of the live script): stop scheduling when
`document.visibilityState` is `hidden`, poll at once on `visibilitychange` back
to visible, and keep the 1 s last-minute cadence only while visible. The live
face's local one-second count keeps running when visible and is reconciled on
the first poll back, as the spec's "never derives a figure the cube did not
send" requires; while hidden, the face is marked stale on return until the
poll answers.

**How to progress.** One small pull request. `check_web_shell.py` must still
pass. H1's A03 run measures the gain; do it after this lands.

---

## Wave 2 - features on the foundations

Six batches. B6 needs only B2; B7-B10 need B3; B11 needs B4. They can all run
at once, with the region rules in *Working in parallel* below.

### B6 - Design system applied

**Depends on:** B2.

**Actions:** A25, A26, A28, A29, A30, A31, A32, A34, A36, A37.

**Changes,** all in the `STYLESHEET` literal, `pageHead()` and the
installer's CSS, plus two markup touches:

| Action | Change |
| --- | --- |
| A26 | Every boxed surface uses `--card-pad` (24 px, 20 px under 720 px): article, section, form, `details.fold` summary and body, hero, live panel, FAQ group, login form, rhythm card. |
| A28 | `th`, `.session-split b`, `.status-pill`, `.eyebrow`, `.choice legend`, nav labels to the 12-13 px floor; tracking from .14em to .08em. |
| A29 | Dashboard: smaller `main` top padding when the live panel leads; `.page-intro` gets `--space-6` above it. Rule: the gap above a heading is at least twice the gap below. |
| A30 | Setup progress and back link onto the scale; check all six steps align. |
| A31 | The `hero-orb` becomes the day's target ring (today's work against the sum of today's targets), drawn with the same conic mark as the rhythm dials, or goes. Markup in `HistoryStore::dashboardHtml`. |
| A32 | Help screen cards: body text left-aligned, captions capped at three lines, the longer explanations moved to their FAQ entries. Markup in `handleHelp`. |
| A34 | Help screen grid: captions start on one line (fixed figure row), no empty tails. |
| A36 | Phone: footer and last section clear the nav plus `env(safe-area-inset-bottom)`. |
| A37 | No hover lift on buttons inside `.actions`, tables and folds. |
| A25 | `scripts/check_tokens.py`, run in `verify.yml`: fails any margin, padding, gap or font-size literal outside the scale. Lands **last** in this batch, once the sheet is clean. |

**How to progress.** One branch, a sequence of small commits in the order of the
table, each with before/after screenshots from B1's script at 390, 768 and
1440 px in both themes. Keep `check_web_shell.py` passing (the sheet stays
streamed and cached; its hash changes, which is expected). This batch owns the
stylesheet: other batches that need a style rule add it as a token-only rule
and tell this branch.

### B7 - Locale and time

**Depends on:** B3.

**Actions:** A39, A40.

**Changes.**
- `CoreLogic.h`: one formatter for clock time and one for dates, taking the
  two settings; host tests for midnight, noon, 12:xx a.m., and month-day.
- Glass (`AppController.cpp`): the 24 pt face is digits and colon only, so
  12-hour time draws the digits in it and *am/pm* in the 9 pt face beside them.
  Every place that draws a time: standby, the glance, *Last seen*, the battery
  close, the menu. Extend `scripts/check_layout.py` with the widest 12-hour
  strings ("12:59" plus "pm") and month-day dates.
- Web: dashboard, history, Device, live strip, and the Help figures (which draw
  the owner's own configuration, so they follow the setting).
- CSV local-time columns follow the setting; ISO stays in JSON and in the
  machine columns.
- Week charts, "this week", the streak's "of last 7 days" boundaries and the
  summary CSV's weeks honour week start (A40).
- Settings page: the two controls under Appearance and time zone.
- `DESIGN.md` §8 note on why am/pm is in the 9 pt face; USER_GUIDE.

**How to progress.** Core formatter and tests first, then the glass, then the
web. B12 makes setup preselect both from the browser's locale; that is a
two-line follow-up there, not here.

### B8 - Rhythm, finishes and reminders

**Depends on:** B3; D3 and D4 for two of its rows.

**Actions:** A18, A19, A21, A22, A43, A62, A63, the screen-break display time,
and the reminder-log *writer* (its record format is B4's; if B4 has not landed,
this row waits for it).

**Changes.**
- `CoreLogic.h`: the finish-pulse schedule takes *insistent finish* (A19) and
  *quiet hours* (A43) as inputs; one pure function decides "pulse, dim or rest"
  for a given minute, host-tested across midnight and with the clock unset
  (quiet hours do nothing without a valid clock).
- A21 (if D3 is opt-in): the completion face draws two pills unless *Count
  overtime* is on; layout and `check_layout.py` updated; the Help figure too.
- A22: idle-guard presets gain 30 and 45 minutes; a sentence on Settings saying
  what the guard is for.
- A62: the reminder pre-fill uses B3's new default; stagger so the defaults do
  not coincide.
- A63 (if D4 is yes): reminders count wall time on the standby clock within
  working hours, when that option is on. It reuses the existing life-support
  reminder state, raised from standby; only the trigger is new, so the state
  machine gains no state.
- Screen-break display time: its own field from B3 in the notice timing.
- Reminder log: write a *reminder* record on dismissal or expiry.
- A18: browser extension (`web/focus-extension/background.js`) raises a desktop
  notification on `complete` and `breakOver`, which `/focus.json` already
  reports, behind an option in `options.html`; the `/focus` guide mentions it.
  **No firmware change**, so this row can start in wave 1 if a contributor is
  free.
- Help: quiet hours, insistent finish, the reminder outside a session, and the
  completion face if it changed. PRODUCT_GUIDELINES and USER_GUIDE.

**How to progress.** Two streams that can be separate pull requests: the
extension (A18) on its own, and the firmware rows together, since they all
touch the finish and reminder logic in `AppController.cpp`.

### B9 - Networks

**Depends on:** B3; D6.

**Actions:** A13, A15, A17, A51.

**Changes.**
- A13: `Connectivity` tries up to four saved networks, last-successful first,
  keeping the bounded budget (fifteen seconds each, less on a refusal); the
  backoff and window timings stay in `CoreLogic.h` under test. Device page
  lists four, each joined before it is saved, as today's rule requires.
- A15: the setup access point's pages offer the browser's clock as `/clock`
  does on the station side, with the same rule that a clock a time server set is
  never moved by a browser. Troubleshooting entry next to SYNC REQUIRED.
- A51: when the setup network comes up because no known network answered, the
  glass says so in a line ("No known network here") above the setup details.
  `check_layout.py` measures it.
- A17 (D6): the fixed help line under the Wi-Fi status menu entry.
- Help: the setup network appearing away from home; USER_GUIDE and README
  troubleshooting.

**How to progress.** A13 first (it changes the join loop everything else
assumes), then A15 and A51 in parallel. *Needs a board* for the join loop with
real networks; add the cases to HARDWARE_TEST_PLAN.

### B10 - Glass legibility

**Depends on:** B3; D5.

**Actions:** A38, A50, A52, A54.

**Changes.**
- A52: a *Larger text* option. Pill labels and metadata move from the 9 pt to
  the 12 pt face where they fit; layouts that cannot hold it drop their
  secondary row rather than shrink. **Large names** folds into it (B3's
  migration maps the old flag on). `check_layout.py` runs every screen in both
  sizes.
- A38: `check_layout.py` gains a minimum-gap rule (text to ring, text to
  digits), and the running face's hint rows and the handed-over count move to
  meet it.
- A50: a battery mark on standby below 20%, drawn like the Wi-Fi mark, and the
  Battery menu entry leads with time remaining when the estimate exists.
- A54 (D5 default): **Gestures** replaces About; About's firmware version moves
  under Wi-Fi status. The entry draws the four gestures as small figures, from
  the same constants Help uses (`SWIPE_BAND_ROWS`, the face geometry). Update
  DESIGN §14a.
- Help draws all of it, in the owner's appearance; README gesture table.

**How to progress.** A38's gap rule first, because A52 has to pass it in both
sizes. Then A52, A50 and A54 can be separate commits. Hit tests come from what
was drawn, so a moved pill keeps its targets with no extra work, but run the
touch tests in HARDWARE_TEST_PLAN after.

### B11 - History editing

**Depends on:** B4.

**Actions:** the UI half of A07, A08, A09, and the reminder-log export.

**Changes.**
- History's timer rows (`timer-row`) gain an **Exclude** action and, for a
  timer that ended, **Trim end**; each posts to a new authenticated route that
  appends the amendment and redirects back with a notice that says what it did
  (DESIGN §16). An excluded timer stays visible, struck through, with **Restore**
  (another appended amendment), so nothing is lost by a mis-tap.
- Session cards gain an **Add note** field; notes appear in the CSV as their own
  column.
- The summary CSV gains a column with the count of reminders taken per day.
- Help: a FAQ entry "I forgot to stop the timer"; USER_GUIDE history section.
- `check_web_shell.py` covers the new routes (streamed, built with `+=`).

**How to progress.** One pull request. Run the import round-trip on a real cube
before merging (*needs a board*).

---

## Wave 3 - things that sit on several foundations

### B12 - Setup wizard and onboarding

**Depends on:** B7 (locale), B8 (rhythm settings). B6 should have landed so
the wizard is restyled once, not twice.

**Actions:** A11, A20, A53, the locale preselect from B7, and the A23
extension.

**Changes.**
- Step 3 asks, in this order: "Count down in Pomodoros, or count up until you
  stop?" (A11, applied to all four sides); "Keep the timer readable across the
  room?" (A20, the running-timer level); the screen and battery choice, each
  described by what it looks like as well as by its battery effect (A53,
  informed by H1's legibility check).
- Step 2 preselects 12/24-hour, date order and week start from the browser's
  locale, as it already does for the zone.
- PRODUCT_GUIDELINES says setup is six steps and each step asks one thing; step
  3 now asks three related things about the cube's habits. Keep it one step,
  and record why in the guidelines.
- A23's guide section points to these choices.

**How to progress.** One pull request; test the wizard end to end on a phone
joined to the setup network (*needs a board*).

### B13 - Automation and reporting

**Depends on:** B11 (exports must honour amendments), B7 (formats, week
start); D7.

**Actions:** A01, A04, A05, A06, A12, A16, A58 (if D7 is yes), A59 already in
B1.

**Changes.**
- A01: `POST /control` accepts `start` with a side, judged by `remoteVerdict()`
  (409 with a reason when a question is on the glass, the cube is moving, the
  side is disabled or the battery is at cut-off); host tests for each verdict.
- A05: `summary.json` behind the read-only focus token - today's work, this
  week's, per side, streak - computed by the same fold the dashboard uses.
- A04: decide by measurement. Build HTTPS posting with the core's certificate
  bundle on a branch, measure the largest free block while Settings is served;
  if it costs the margin `check_web_shell.py` exists to protect, ship the
  documented local relay instead.
- A12: date range on the summary export (this month, last month, custom).
- A16: `/history?print=week` with `@media print` styles: charts and tables
  only.
- A06: USER_GUIDE "Recipes" written **after** A01 and A05 exist: curl for each
  command, a Home Assistant sensor, a phone shortcut.
- A58 (D7 yes): authenticated local upload of a signed image to the OTA slot
  (`check_partitions.py` already guards the slots), with signature check before
  the switch and the old slot kept on failure. Otherwise A59 alone ships.
- Help: what the focus link and the control link can do now.

**How to progress.** A01, A05 and A12/A16 are independent pull requests. A04
is a spike first. A06 last. A58 is the largest item in the plan and should not
hold up the rest of the batch.

### B14 - Carrying and power behaviour

**Depends on:** B3 (travel field), H1 (measured costs).

**Actions:** A48, A49, A47 (the documentation half).

**Changes.**
- A49: `CoreLogic.h` gains a pure rule: continuous movement for more than a
  minute with no session open keeps the screen off and suppresses the
  move-triggered Wi-Fi retry until the cube has rested for a minute. It is a
  condition on the existing screen-off and retry rules, not a new state, so it
  stays inside the state machine the guidelines define. Host tests for a
  commute, a desk move and a knock.
- A47: if H1's touch-wake run passed, **Sleep now** becomes the documented
  "off for the night", with RESET named as the fallback; if it failed, the
  README says the cube has no switch and unplugging the cell is the only off.
- A48: USER_GUIDE "Carrying the cube", with H1's measured commute cost and the
  advice to use Offline when travelling.

**How to progress.** A49 can be written and host-tested as soon as B3 lands;
its thresholds are tuned and the docs written once H1 has numbers.

---

## Wave 4 - B15, accessibility, Help and release

**Depends on:** every batch above, H1 and H2.

**Actions:** A56, A35 (final), A55, and the README and Help sweeps that
finish A41, A44, A45, A46.

**Changes.**
- A56: every page at 200% text zoom and at 320 px width, both themes. Fix
  clipping in the live face and rhythm dials (they size from `vw` and
  `--face`, not text); add a Playwright check to CI if the capture script can
  run against rendered pages without a board.
- Help sweep: walk `handleHelp` against every gesture, screen, setting and menu
  entry that changed in B7-B14. `CLAUDE.md` says a change is not finished until
  Help draws it; each batch should already have done its part, so this is a
  check, not the work.
- A55: `web/flash/card.html` becomes a two-sided quick start, 14 pt minimum:
  sides, gestures (as B10 left them), where the PIN is, the web address.
- README: H1's measured hours replace "has not yet been measured"; H2's
  enclosure, cell (A46) and cost (A44); the 12-hour clock, four networks, quiet
  hours, larger text and history editing in the features list, kept short.
- A35 final: regenerate every image with the capture script.
- Version **1.0.0**: `POMO_FIRMWARE_VERSION` in `FirmwareInfo.h`,
  `web/flash/manifest.json` and `web/flash/index.html` together, checked by
  `tests/release_metadata_test.py`. The focus lock extension goes to 0.5.0 in
  its own `manifest.json`. No other batch changes either version; anyone
  flashing main between B6 and B15 hard-reloads to see the new stylesheet.
- `RELEASE_NOTES.md` gets a `## 1.0.0` entry in the existing style: what is
  new on the cube and in the web app, that settings move to schema 19 and
  history records to version 5 with existing cubes keeping everything, and
  which hardware checks were run on a board.
- Full verification as `CLAUDE.md` lists it, an Arduino CLI compile with the
  exact FQBN and flags from `verify.yml`, and the bench test plan on two
  boards.

**How to progress.** Sequential and short, by one person; nothing else merges
while it runs.

---

## Working in parallel

**Who owns which file region during waves 1-2.**

| Region | Owner | Others |
| --- | --- | --- |
| `STYLESHEET` and `pageHead()` | B2, then B6 | add token-based rules only, and tell B6 |
| `ConfigStore`, config struct, schema | B3 | read fields; request new ones as a B3 follow-up |
| `HistoryStore` folding and record format | B4, then B11 | read only |
| `handleHelp` | every feature batch, one figure each | append in its own block; never reorder others' |
| completion and reminder flow in `AppController.cpp` | B8 | B10 touches the drawing only |
| time drawing in `AppController.cpp` | B7 | B10 rebases onto B7 if both are open |
| Wi-Fi join loop | B9 | none |

**Merge rules.**
- Merge foundations (B2, B3, B4) as soon as they are green; every downstream
  branch rebases onto them the same day.
- Merge to the integration branch daily; a branch more than three days behind
  rebases before review.
- Every pull request runs `scripts/verify_all` (B1) and the compile. If the
  compiler is not available to a contributor, they say so in the pull request,
  as `CLAUDE.md` requires.
- Anything marked *needs a board* gets its case added to
  `HARDWARE_TEST_PLAN.md` in the same pull request, even if it is run later.

**Critical path.** B0 (D1, D4) → B3 → B7 and B8 → B12 → B15. The hardware
tracks H1 and especially H2 are the other long poles; if the enclosure is not
ready when B12 is, release waits on H2, not on code.

**Suggested staffing for three contributors.** One owns B3 → B7 → B12; one owns
B4 → B11 → B13; one owns B2 → B6 → B10. B1, B5, B8's extension half and B9 are
picked up between them. Hardware is a fourth person with a bench, or the owner.

## Index: action to batch

| Action | Batch | | Action | Batch | | Action | Batch |
| --- | --- | --- | --- | --- | --- | --- | --- |
| A01 | B13 | | A22 | B3, B8 | | A43 | B3, B8 |
| A02 | B5 | | A23 | B1, B12 | | A44 | H2, B15 |
| A03 | H1 | | A24 | B2 | | A45 | H1, B15 |
| A04 | B13 | | A25 | B6 | | A46 | H2, B15 |
| A05 | B13 | | A26 | B6 | | A47 | H1, B14 |
| A06 | B13 | | A27 | B2 | | A48 | B14 |
| A07 | B0, B4, B11 | | A28 | B6 | | A49 | B3, B14 |
| A08 | B0, B4, B11 | | A29 | B6 | | A50 | B10 |
| A09 | B4, B11 | | A30 | B6 | | A51 | B9 |
| A10 | B1 | | A31 | B6 | | A52 | B3, B10 |
| A11 | B12 | | A32 | B6 | | A53 | H1, B12 |
| A12 | B13 | | A33 | B2 | | A54 | B0, B10 |
| A13 | B3, B9 | | A34 | B6 | | A55 | B15 |
| A14 | B1 | | A35 | B1, B15 | | A56 | B15 |
| A15 | B9 | | A36 | B6 | | A57 | H2 |
| A16 | B13 | | A37 | B6 | | A58 | B0, B13 |
| A17 | B0, B9 | | A38 | B10 | | A59 | B1 |
| A18 | B8 | | A39 | B3, B7 | | A60 | H1, B1 |
| A19 | B3, B8 | | A40 | B3, B7 | | A61 | B1 |
| A20 | B12 | | A41 | H2 | | A62 | B3, B8 |
| A21 | B0, B8 | | A42 | B1 | | A63 | B0, B3, B8 |

Related issues without their own number: the reminder log (B0, B4, B8, B11),
the 20-20-20 copy (B1) and its display time (B3, B8), and Persona 10's issue 5
(no action; checked and correct).
