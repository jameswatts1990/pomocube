# Roadmap to 2.0

A plan for the next major version, written on 30 December 2026 against
1.4.0. It changes no firmware. `PRODUCT_GUIDELINES.md` stays the authority on
behaviour: every item below that changes a rule written there names the
decision it needs, and that decision goes into the guidelines before any code.

## Why a 2.0, and why not yet

1.0.0 to 1.4.0 landed in a week: history editing, locale, marks, lessons on
the glass, a setup that runs a practice session, reminder art, Pip and the
focus lock's allow lists. Every one of those release notes ends the same way:
*it has not been run on a board*. Battery life is still an estimate from the
power model. The history index has waited since 0.11 for a timing nobody has
taken. The HTTPS webhook has waited as long for a heap figure.

So 2.0 is not a feature release. It earns the major number for three things
an owner would notice, and that cannot be done inside 1.x without pain:

1. **Proven on the board.** Every claim in the README is measured, not
   modelled, and every screen added since 1.0 has been run on glass.
2. **Updates without a cable.** The two 3 MB OTA slots have been in the
   partition table since before 1.0 for exactly this, and nothing uses them.
3. **Formats settled for the long run.** The partition table, the settings
   migration chain and the history store each move once, together, through
   the browser installer, and are then left alone.

Everything else in this plan is in service of those three, or is a deferred
item that finally has what it was waiting for.

## Where 1.4 leaves things

| Area | State | Source |
| --- | --- | --- |
| Board verification | Most of `HARDWARE_TEST_PLAN.md` unrun; touch wake, dimmed-timer legibility and the USB-C edge owner-confirmed | 1.0.0 to 1.4.0 release notes |
| Battery life | README gives about 18 hours as a model estimate | `README.md`, `HARDWARE_NOTES.md` |
| Measurements M1 to M13 | None recorded | `HARDWARE_TEST_PLAN.md` |
| Firmware update | Browser installer over USB only (A58 deferred) | `RELEASE_BATCH_PLAN.md` D7 |
| Flash | About 7.9 MB of the 16 MB unallocated after `coredump` | `partitions.csv` |
| History | 2 MB LittleFS, record version 5, every view scans the store | `HistoryStore.cpp` |
| Settings | Schema 21, a migration chain back to schema 4 | `ConfigStore.cpp` |
| Code size | `Connectivity.cpp` 12,800 lines, `CoreLogic.h` 10,400, `AppController.cpp` 8,100 | the sketch |
| Image | About 62% of the app slot at 1.3.0, more with Pip; CI fails at 85% | `check_partitions.py` |
| Deferred by decision | A21 overtime opt-in, reminder log, A54 Gestures menu entry, A58 local upload | `RELEASE_BATCH_PLAN.md` |
| Deferred for a measurement | Daily history index (M1), HTTPS webhook (M9) | 0.11.0 release notes |
| Unchanged since 0.11 | Touch target sizes; break side against side 1 colour difference | 0.11.0 release notes |

## The milestones

```mermaid
flowchart LR
  M1[1.5 Proven on the board] --> M3
  M2[1.6 Room to work] --> M3
  M1 --> D[Decisions D1-D6]
  D --> M3[2.0 beta: formats and OTA]
  M3 --> M4[2.0: deferred features]
  M4 --> R[2.0.0 tagged]
```

1.5 and 1.6 can run side by side: one is almost all bench work, the other
almost all refactoring with no change in behaviour.

### 1.5 - Proven on the board

The gate for everything else. No new behaviour; fixes only for what the bench
finds.

- **Run the outstanding steps** of `HARDWARE_TEST_PLAN.md`, Parts 1 to 5,
  on the owner's board, in the order the plan gives. Data safety (Part 1) and
  lock-out risks (Part 2) first, because a failure there can cost an owner
  their history or their way in.
- **Take the measurements**, M1 to M13, and write each figure into the
  section that asked for it, with the date, firmware and board.
- **Battery hours measured** per screen choice, on battery and with Pip, and
  the README's estimate replaced with them. The learned-drain figures the cube
  already keeps are the cross-check.
- **Count the touch-wake cycles.** The plan asks for fifty clean wakes in the
  enclosure; the current pass is owner-reported and uncounted.
- **A second board.** Every pass so far is one board and one enclosure. A
  second unit, ideally from another batch, is run through Parts 1, 2 and 4.
- **A results ledger.** A short table at the top of `HARDWARE_TEST_PLAN.md`:
  step, result, date, firmware. Release notes cite it rather than repeating
  *not yet run on a board*.

*Done when* every step that 1.0.0 to 1.4.0 named as unrun has a result, the
README carries measured hours, and any failure is either fixed in a 1.5.x or
documented as a limitation in `HARDWARE_NOTES.md`.

### 1.6 - Room to work

No change an owner can see. It makes the 2.0 work reviewable.

- **Split `Connectivity.cpp`** into one file per page or route family -
  shell and stylesheet, setup, Today and dashboard, Sides, Settings, History,
  Device, Help, the JSON and control routes - still one sketch folder, still
  opened by the Arduino IDE as it is. `check_web_shell.py` follows the files.
- **Split `CoreLogic.h`** into topic headers (time, history records, power,
  layout, marks, Pip) behind one `CoreLogic.h` that includes them, so the host
  tests and the sketch include exactly what they do today.
- **Split `tests/core_logic_test.cpp`** along the same lines.
- **Record the image size per release** in `DEVELOPMENT.md`, so the room left
  before the 85% budget is known before 2.0 spends it on an updater.

*Done when* every check in `CLAUDE.md`'s Verification passes unchanged, the
image is byte-for-byte the same size give or take the linker's ordering, and
the board behaves as 1.5 did.

### 2.0 beta - Formats and OTA

The one release that goes out through the browser installer only, because a
partition table cannot travel over the air.

- **The final partition table.** Use the unallocated 7.9 MB. A proposal to
  decide (D2): keep both app slots at 3 MB, grow history from 2 MB to about
  6 MB, keep the rest in reserve. Settings in NVS do not move. History is
  exported before the flash and imported after; the installer says so and
  refuses to go on until the owner confirms they have the export.
- **The daily history index.** A small appended file of per-day totals per
  side, rebuilt from the records whenever it disagrees with them, so Today,
  the charts and `summary.json` stop reading the whole store. It is what
  makes a larger history usable rather than slow, and it is what M1 was
  measuring for. Its rebuild and its agreement with the records get host
  tests.
- **Upload firmware from the Device page** (A58). The owner chooses a
  release `.bin` in the browser; the cube writes it to the idle slot, checks
  it, marks it to boot and restarts. The new image confirms itself only after
  it has started, read its settings and reached the network; otherwise the
  bootloader rolls back to the old slot on the next restart. Refused while a
  session is open or below a battery floor. PIN required. Design to decide
  (D3): whether images are signed and checked against a key in the firmware.
- **The settings chain trimmed** (D4). 2.0 reads schema 21 and newer. A cube
  older than 1.4.0 is updated to 1.4.0 first; the installer says so. The
  steps for schemas 4 to 20 leave `ConfigStore.cpp`, and with them the oldest
  layout structs.
- **Settings schema 22** carries every field 2.0 needs, in one bump, as B3
  did for 1.0. Feature work in the next milestone uses those fields and never
  bumps the schema itself.

*Done when* an owner on 1.4.x can export, flash 2.0 beta with the installer,
import, and find every setting, side, target, mark and session where it was;
then update to a second build from the Device page, and roll back from a
deliberately broken one. All of it run on two boards.

### 2.0 - Deferred features, finally unblocked

Each of these has waited for something 1.5 or the beta provides. Each is
small enough to land as its own pull request, in any order.

- **HTTPS webhook with a shared secret.** Waiting on M9, the heap figure for
  a TLS handshake beside the larger pages. If the figure leaves room, the
  relay in `USER_GUIDE.md` becomes optional; if not, the relay stays and the
  guide says why, with the measured number.
- **Touch targets and the break colour.** Unchanged since 0.11 for want of a
  board to try them on. With 1.5's board time, revisit both against
  `DESIGN.md` and the low-vision persona in `RELEASE_REVIEW_PLAN.md`.
- **Overtime opt-in** (A21, D5). Kept out of 1.0 to gather feedback. Decide
  from what owners have reported, then build or close it.
- **Update notice.** With an updater on the Device page, the cube can say a
  newer release exists - but only if the browser fetches the release list,
  never the cube, so nothing leaves the network unasked. Off by default.
- **Community power data** (A60). The diagnostic report already gathers the
  learned drain; an optional, anonymous line in it lets owners share battery
  figures in an issue, so the README's hours rest on more than one cube.
- **Help and the printed card** for every item above that an owner meets,
  drawn from the firmware's own constants, as `CLAUDE.md` requires.

*Done when* every item is built or closed with its reason written in
`PRODUCT_GUIDELINES.md`, and the release passes the two-board pass in
`HARDWARE_TEST_PLAN.md`.

## Decisions to take before the work they block

| # | Decision | Blocks | Default if nobody decides |
| --- | --- | --- | --- |
| D1 | Is a second board available for 1.5, and from where? | 1.5 second-board pass | One board, stated as such in the ledger |
| D2 | Final partition sizes: history size, reserve | 2.0 beta | Both app slots 3 MB, history about 6 MB, rest in reserve |
| D3 | Signed firmware images for the Device-page updater | 2.0 beta updater | Checksum and rollback only, no signature; documented as such |
| D4 | Oldest settings schema 2.0 accepts | 2.0 beta | Schema 21 (1.4.0); older cubes go through 1.4.0 |
| D5 | Overtime opt-in (A21) | 2.0 item | Closed, *Keep* stays as it is |
| D6 | Update notice in the browser | 2.0 item | Not built |

The reminder log and a Gestures entry on the glass stay out: the first was
declined in 1.0, and the second would break the twelve-entry ring
(`DESIGN.md` 14a).

## Not in 2.0

- **No cloud, no account, nothing sent off the network unasked.** The update
  notice, if built, is the browser asking GitHub, not the cube.
- **No new menu entry.** The ring stays at twelve.
- **No PlatformIO.** The split files in 1.6 stay one Arduino IDE sketch.
- **No sound.** The board has no speaker; the focus link remains the second
  channel.
- **No new hardware.** 2.0 runs on the Waveshare ESP32-S3-Touch-LCD-1.28 it
  runs on today. A different board would be a project of its own.

## How the release is run

What 1.x taught: a release built and checked in a cloud session still needs
an owner and a board before it is true. For 2.0:

- **A release that changes the glass, touch, power, storage or the network is
  not tagged until its new `HARDWARE_TEST_PLAN.md` steps have a result** in
  the ledger. *Not yet run on a board* in release notes becomes the exception,
  for steps that need something the owner does not have.
- **One batch owns each format bump** - the partition table and schema 22 in
  the beta, nothing after - exactly as `RELEASE_BATCH_PLAN.md` kept B3 and B4.
- **Each milestone follows `CLAUDE.md`'s Verification**, compiles with the
  pinned core in CI, and updates the documents its changes touch: behaviour in
  `PRODUCT_GUIDELINES.md`, look in `DESIGN.md`, the owner's view in
  `USER_GUIDE.md` and `/help`, the build in `DEVELOPMENT.md`.

## Needs a physical board

Almost all of 1.5, and in 2.0: the partition change and the
export-flash-import round trip, OTA update and rollback, the history index's
speed on a full store, the TLS heap figure, and touch targets. None of it is
claimed until it has been run.
