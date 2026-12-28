# Pre-release persona review and action plan

A product review of Pomocube as it stands on this branch, written from the
point of view of ten people in its target market. Each persona says what they
need, walks through the product as they would use it, judges performance,
battery life and documentation against their own use, and ends with their top
five issues. Every issue carries one numbered action, and most carry related
actions, so the plan ends with **63 actions** in a single prioritised list.

The review was made from the firmware, the three web surfaces, the docs and
the README screenshots. It was **not** made with a physical board in hand:
anything that depends on one - real battery life, touch wake, how the glass
reads across a desk - is marked *needs a board* and belongs in
`docs/HARDWARE_TEST_PLAN.md` before it is claimed.

## How to read the actions

| Priority | Meaning |
| --- | --- |
| **P0** | Release blocker. Ship nothing until it is done or consciously waived. |
| **P1** | Do before release if at all possible; a visible gap or a broken promise. |
| **P2** | First update after release. |
| **P3** | Worth doing; not urgent. Some are explicit "decide and document" items. |

Effort is **S** (under a day), **M** (a few days) or **L** (a week or more, or
needs a design decision first). *Surfaces* names where the change lands; per
`CLAUDE.md`, a copy or palette change touches `Theme.h` and both web surfaces,
and anything an owner must learn also lands on `/help`.

## What is already strong

Before the issues, what every persona agreed on, so the plan does not undo it:

- **The core loop is excellent.** Turn to start, lift to pause, put it back to
  carry on. Nothing else on the market gets a timer started with less friction.
- **Honest accounting.** "Only tracked time counts", the idle guard's
  cut-back to the last sighting, and the unconfirmed mark are rare and valuable.
- **Data ownership.** Local-only, CSV that a bookkeeper can sum, JSON with
  checksums, a store that tells you before it forgets.
- **The help page draws the device** with the owner's own names and colours.
- **Rigour.** The design and product docs explain *why*, and CI guards the
  failures that are silent on hardware.

The issues below are about the edges of that product, not its centre.

---

## Persona 1 - Maya, senior software engineer, fully remote

**Who.** 34, works from a home office in two-hour deep-work blocks, three
monitors, already runs Home Assistant. Bought the cube to stop her day
dissolving into Slack. Will wire it into everything she can.

**Needs.** Start and stop without touching the cube when her hands are on the
keyboard; status in her own tools; her history in a script; no babysitting.

**Review.** The physical loop wins her over in a day, and the focus link with
the browser extension is exactly the "block Slack while the timer runs" she
wanted. The webhook and `/control` are thoughtful - constant-time token
comparison, 409 with a reason, delivered-phase tracking. Then she hits the
edges: `/control` can pause, resume and end, but cannot **start** a side, so
her keyboard shortcut can stop focus but never begin it. The webhook is
`http://` only, which rules out every hosted service she uses and the HTTPS
Home Assistant she runs. Her history is reachable only as a whole-file export
behind a PIN cookie, so the "minutes focused this week" widget on her status
bar has nothing to poll. And she pins the dashboard in a tab all day: the page
polls every 5 seconds (every second in a countdown's last minute) whether or
not the tab is visible, and every web request holds the CPU at 160 MHz for 12
seconds, so her pinned tab quietly keeps the cube at its high clock all day.

**Performance and battery.** Fine on USB, which is how she will run it. The
pinned-tab cost matters to everyone on a battery, so it is raised here.

**Docs.** The user guide's automation section is good. It does not show a
worked example (curl, Home Assistant, Apple Shortcut) for each endpoint.

**Top five issues and actions**

1. **No remote start.**
   - **A01** (P2, M) Add `start` with a side number to `POST /control`, judged by
     `remoteVerdict()` like the others: refused with 409 when a question is on
     the glass, the cube is moving, or the side is disabled. *Surfaces:*
     `Connectivity.cpp`, `CoreLogic.h` + host test, USER_GUIDE, `/help`.
2. **The dashboard polls whether or not anyone is looking.**
   - **A02** (P1, S) Pause the dashboard and `/live` polling on
     `visibilitychange` when the tab is hidden; resume with an immediate poll
     when it returns. Nothing in `Connectivity.cpp` handles visibility today.
   - **A03** (P2, S) Measure (*needs a board*) the current drawn with one
     hidden tab open versus none, and record it in HARDWARE_NOTES.
3. **Webhook is HTTP only.**
   - **A04** (P2, M) Either support `https://` with the core's certificate
     bundle (and measure the heap cost against the largest page), or document a
     ten-line local relay recipe. The guide already says "HTTPS is not offered
     yet"; say what to do instead.
4. **No read API for totals.**
   - **A05** (P2, M) A small `summary.json` behind the existing read-only focus
     token: today's work, this week's, per-side minutes, streak. No history rows,
     no storage read beyond what the dashboard already does.
5. **Integration docs stop at the reference.**
   - **A06** (P1, S) Add a "Recipes" section to USER_GUIDE: curl for each
     `/control` command, a Home Assistant REST sensor on `/focus.json`, a
     shortcut that ends the session.

---

## Persona 2 - Tom, freelance consultant billing by the hour

**Who.** 45, independent management consultant, three or four clients at a
time, invoices monthly from a spreadsheet.

**Needs.** Time per client he can defend, corrections when he forgets, an
export his accountant can use without explanation.

**Review.** The CSV is the best he has seen from a hardware timer: exact
seconds, a single column to sum, a work-only file and a per-day summary, zones
on every row. But a timesheet is something he edits. The cube can only delete
**all** history (`/history/delete` clears the store behind the word DELETE),
so a forty-minute stretch he forgot to stop before lunch is either billed or
fixed by hand in every export, forever. He cannot add a note to a session
("call with Acme re Q3"), which is half of what his invoices need. He has four
clients and four sides, until a fifth client arrives and a side has to be
renamed mid-month: the design keeps old hours under the old name, which is
right, but nothing on Sides warns him that is what happens. And "Pomodoro"
means nothing to him; he wants open timers, and the setup wizard does not ask.

**Performance and battery.** Irrelevant to him; on USB at a desk.

**Docs.** The CSV section of USER_GUIDE is excellent. Nothing explains how to
fix a wrong entry, because nothing can.

**Top five issues and actions**

1. **No way to correct a single record.**
   - **A07** (P1, L) Let the owner mark a single timer *excluded* (not deleted)
     from History's timer row. Store it as an appended tombstone record, so the
     append-only, power-safe history format is kept; every total and export
     skips excluded timers, and the JSON export carries the tombstone.
     *Surfaces:* `HistoryStore`, record version bump with reader for the old
     version, `Connectivity.cpp`, PRODUCT_GUIDELINES, USER_GUIDE.
   - **A08** (P2, M) Allow trimming a timer's end time (never extending it,
     since untracked time is not counted), as a second appended amendment.
2. **No notes on a session.**
   - **A09** (P3, M) An optional short note on a session, added in History,
     escaped and length-bounded, exported as its own CSV column.
3. **Renaming a side silently splits its history.**
   - **A10** (P1, S) On Sides, when a name changes, state before saving:
     "Hours so far stay under *Acme*. New time is tracked as *Bolt*."
4. **The wizard assumes Pomodoro.**
   - **A11** (P1, S) In setup step 3, ask once: "Count down in Pomodoros, or
     count up until you stop?" and apply it to all four sides (still editable
     per side). Billing users should never meet the word Pomodoro unless they
     choose it.
5. **The summary CSV is per day; invoices are per month.**
   - **A12** (P2, S) Add a date range to the summary export (this month, last
     month, custom) so the file is the invoice period and nothing else.

---

## Persona 3 - Priya, PhD researcher on a university network

**Who.** 29, writing up a thesis between a shared office, the library and
home. University Wi-Fi is eduroam; the office has a device-registration portal.

**Needs.** The cube to just work on three networks; writing time she can show
her supervisor; no admin.

**Review.** Setup is where Priya nearly gives up. The README is admirably
honest that eduroam will not work, and the guidance on device registration is
better than most products offer. But the cube stores only **two** networks,
and she has three places. On the registered office network the cube is
isolated from her laptop, so the web app is unreachable at work even though
the cube itself is online - she learns this only from a single sentence in
troubleshooting. The cube carries on without a network, which she appreciates,
but nothing on the glass tells her that the browser cannot reach it from here.
At the library, the cube is offline all day: the time stays right (it kept the
zone and the last sync), history records - fine - but the streak figure and the
day's total are there only while the clock is valid, and after a flat battery
she gets *SYNC REQUIRED* in a library with no network she can join.

**Performance and battery.** She carries it in a bag. Battery life matters,
and the README cannot tell her what to expect (see Persona 7).

**Docs.** The university section is the best-written part of the README. The
"client isolation" consequence deserves more than a clause.

**Top five issues and actions**

1. **Only two saved networks.**
   - **A13** (P2, M) Store up to four networks, tried in the order last
     successfully joined. Keep the fifteen-second-per-network budget so a full
     sweep stays bounded. *Surfaces:* `ConfigStore` (schema bump and migration),
     `Connectivity`, Device page, USER_GUIDE.
2. **Client isolation reads as a broken cube.**
   - **A14** (P1, S) On Device and in the user guide, a short "The cube is
     online but my laptop cannot reach it" entry with the remedy (phone hotspot
     as second network, or the IT device network). Add the same as a `/help`
     question.
3. **No way to set the clock without a network after a dead battery.**
   - **A15** (P2, M) Let the setup access point accept a browser's clock
     (the `/clock` path already does this on the station side) so a phone
     joined to `POMO-CUBE-XXXX` can set the time. Document it next to SYNC
     REQUIRED in troubleshooting.
4. **Supervisor-friendly reporting.**
   - **A16** (P3, M) A printable weekly summary page (`/history?print=week`)
     with the charts and tables only, styled for paper via `@media print`.
5. **The glass never says the web app is unreachable from here.**
   - **A17** (P3, S) *Decide first.* The cube cannot detect client isolation
     reliably, so it should not guess. The honest version is a fixed line under
     the Wi-Fi status menu entry - "Can't open the web app? Some networks keep
     devices apart: see Help" - rather than a detector. Record the decision in
     PRODUCT_GUIDELINES.

---

## Persona 4 - Sam, adult with ADHD

**Who.** 31, works in marketing, diagnosed two years ago. Time blindness,
starts are hard, and any tool with friction is abandoned within a fortnight.

**Needs.** Something that makes starting easier, makes time visible, notices
when they have drifted, and never shames them.

**Review.** Sam is close to the ideal owner. Turn to start, gentle start and
the streak's kindness ("5 of last 7 days", never "streak lost") are exactly
right; the face with blinking eyes is a body double on the desk. What fails Sam
is that the cube is **silent by design** - no sound, no vibration - and the only
alert is the backlight. A finished Pomodoro waits, pulsing, while Sam is deep
in hyperfocus and looking at a monitor; two minutes of quiet then a pulse a
minute is easy to miss for an hour. The idle guard only covers open timers and
fires after 90 minutes by default, which is a long time to have drifted. Sam
also wants *time remaining* to be legible at a glance from across the room,
and the running timer dims to about 5% after a minute. Finally, a Pomodoro
complete screen with **Start break**, **+5** and **Keep +1m** is three choices
at the moment of least executive function.

**Performance and battery.** Fine on USB.

**Docs.** Gentle start is in the guide and on Help; nothing frames the product
for people who struggle to start, which would sell it to exactly this group.

**Top five issues and actions**

1. **An unseen finish stays unseen.**
   - **A18** (P1, M) Send the completion and break-over phases to the focus
     link consumers (browser extension, Shortcut) as a desktop notification
     option, so the screen Sam *is* looking at says it. The phase is already in
     `/focus.json`; this is extension and docs work. *Surfaces:*
     `web/focus-extension`, `/focus` guides, USER_GUIDE.
   - **A19** (P2, S) Offer a "more insistent finish" choice: the once-a-minute
     pulse from the first minute instead of after two quiet minutes.
2. **The running timer dims too far to be a visible clock.**
   - **A20** (P1, S) Make "Running timer level" a first-class choice in setup
     step 3 ("Keep the timer readable across the room"), not only in Settings.
     The option exists; the people who need it will not find it.
3. **Three choices at completion.**
   - **A21** (P3, M) Test with users whether *Keep +Nm* should appear only when
     the owner turns it on ("Count overtime"). Default off would leave two
     pills. *Decide first*; it changes the documented completion face.
4. **The idle guard is long and open-timers only.**
   - **A22** (P2, S) Offer 30 and 45 minutes in the idle-guard presets and say
     on Settings what the guard is for, in one sentence.
5. **No framing for neurodivergent owners.**
   - **A23** (P3, S) A short "If starting is the hard part" section in
     USER_GUIDE: turn to start, gentle start, a readable timer, the face view,
     notifications through the focus link. No medical claims.

---

## Persona 5 - Elena, principal product designer and design-systems lead (UI critic)

**Who.** 41, has run design systems for two consumer-hardware companies.
Reviews interfaces professionally and measures them. Bought the cube because
the README screenshots looked considered, and holds it to that.

**Needs.** A system she can trust: a spacing scale, a type scale, consistent
rhythm, legible small text, accessible contrast and target sizes, and
documentation that matches what ships.

**Review.** The intent is first rate - DESIGN.md is better reasoned than most
commercial systems she has worked on, and §2c (the card's bottom is its own
padding) and §7 (targets from what was drawn) are exactly right. The execution
has drifted into **values rather than a system**. She extracted the on-device
stylesheet (`STYLESHEET` in `Connectivity.cpp`) and counted:

| Token family | Distinct values in use | What a system would have |
| --- | --- | --- |
| margin / padding / gap | **26** (1-34 px: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 18, 20, 22, 24, 26, 28, 30, 34 ...) | 7-8 steps on a 4 px base: 4, 8, 12, 16, 24, 32, 48 |
| font-size | **25** (.66rem to 2.55rem, with .66, .67, .68, .7, .72, .75, .78, .8, .82, .84, .85, .86 all present) | 7-8 steps: 12, 13, 15, 17, 20, 24, 32, 48 |
| border-radius | 8 (5, 9, 12, 14, 16, 20, 99, 999) plus `--radius` 24 | 4: small 8, field 14, card 24, pill 999 |

Only one spacing token (`--stack`, 16 px) exists; everything else is a literal.
The consequences are visible in the screenshots:

- **Card padding is not one value.** Cards are 20 px; folds 18/22 px with 20 px
  body; target cards 18 px; the hero and live panel 26 px; FAQ groups 6/22/8 px;
  login forms 18 px; rhythm cards 20/14 px. Side by side, the text in adjacent
  boxes does not start on the same vertical line.
- **Vertical rhythm around the live panel is inverted.** On the desktop
  dashboard the gap from the nav to the live panel is roughly 120 px (main's
  62 px top padding plus the panel's own margin), while the gap from the panel
  to the page title is 20 px. The largest gap on the page sits above the most
  important element, and the title is crowded against it. Proximity says the
  title belongs to the panel; it does not.
- **Small text is too small.** Table headers are .68rem (10.2 px), session split
  labels .67rem (10 px), status pills .7rem, eyebrows .72rem, all bold uppercase
  with wide tracking. 10 px is below every mainstream floor (Apple HIG 11 pt
  minimum, Material 11-12 sp for labels); uppercase at that size loses its word
  shapes.
- **Low-contrast secondary text on ink.** The *174 min across 2 ended
  sessions, including pauses* line under the 155 hero is barely legible in the
  dashboard screenshot. It needs checking against WCAG 1.4.3 (4.5:1) with the
  real colour.
- **A decorative ring in a product where a ring means progress.** The hero's
  `hero-orb` is a lime-to-mint ring that measures nothing, next to a figure, on
  the page where every other ring is a target filling. DESIGN.md's own rule -
  one mark, one meaning - argues against it.
- **Long centred body copy.** Help's screen cards centre paragraphs of up to
  eleven lines ("Pomodoro complete"). Centred text beyond two lines is hard to
  read; the ragged left edge makes every line a search.
- **Unequal card heights in a grid.** The Help screen grid lets short cards
  leave large empty tails (Screen off vs. A running timer), so the eye reads
  the gaps as missing content.
- **Bottom nav overlaps content on phones**, and the six-item bar sits over the
  last card's text in the phone screenshot. With six labelled tabs at 390 px
  each target is about 60 px wide - acceptable - but the content needs bottom
  padding equal to bar height plus safe-area inset.
- **The README screenshots are out of date.** They show the wordmark as
  *Pomo* (the code says *Pomocube*), the *YOUR FOCUS* eyebrow that §2d says was
  removed, and an arrow for History that §2e says became a bar chart. An expert
  sees the mismatch in the first minute and stops trusting the docs.
- **On the glass**, the running face's *Tap to pause / hold for menu* sits in
  two 9 pt rows close to the ring, and *Admin in 3* on the handed-over face
  sits tight under the digits with less space above it than below. These pass
  `check_layout.py` (they fit), but fitting is not breathing.

**Performance.** Pages are snappy; the streamed shell and cached sheet are
well done. She notes `transform:translateY(-1px)` on hover for every button,
which nudges layout-adjacent content on hover in some grids.

**Top five issues and actions**

1. **No spacing scale.**
   - **A24** (P1, M) Define `--space-1` to `--space-7` (4, 8, 12, 16, 24, 32,
     48) in `:root`, replace every margin, padding and gap literal with a
     token, and snap each to the nearest step. Mirror the steps in `Theme.h` as
     device constants where the glass uses padding (pill insets, row gaps).
     Record the scale in DESIGN.md as a new principle.
   - **A25** (P1, S) Extend `scripts/check_theme.py` (or a new
     `check_tokens.py`) to fail any `px` literal in margin/padding/gap outside
     the scale, so the drift cannot return.
   - **A26** (P1, S) One card padding: 24 px on desktop, 20 px under 720 px, for
     every boxed surface (article, section, form, fold, hero, live panel, FAQ
     group, login). Fold summaries align their text to the same inset.
2. **No type scale, and small text below legible floors.**
   - **A27** (P1, M) Collapse 25 font sizes to a scale of eight
     (`--text-xs` .8125rem/13 px through `--text-4xl`), with 12 px as the hard
     floor for anything uppercase-tracked and 13 px for body metadata.
   - **A28** (P1, S) Raise `th`, `.session-split b`, `.status-pill`, `.eyebrow`
     and nav labels to the 12-13 px floor; reduce their tracking from .14em to
     .08em so the larger size does not widen the line.
3. **Vertical rhythm around the hero.**
   - **A29** (P1, S) On the dashboard, reduce main's top padding when the live
     panel leads (it is the page's subject) and give `.page-intro` a top margin
     of `--space-6` (32 px) below the panel. Rule: the gap above a heading is
     at least twice the gap below it.
   - **A30** (P2, S) Pull the setup progress bar's 34 px bottom margin and the
     back link's 24 px onto the scale; check the six wizard steps align.
4. **Marks and copy that contradict the system.**
   - **A31** (P1, S) Remove the decorative `hero-orb`, or make it the day's
     target ring (sum of today's work against the sum of the daily targets),
     so a ring on this page always means progress.
   - **A32** (P1, S) Left-align Help card body text; keep figures and titles
     centred. Cap captions at three lines and move longer explanations to the
     FAQ entry they belong to.
   - **A33** (P1, S) Audit every text colour on ink and paper with a contrast
     checker (both themes) and add the ratios to `check_theme.py`; fix the hero
     subtext and any muted-on-ink pair under 4.5:1.
   - **A34** (P2, S) Make Help's screen-card grid `align-items:start` with a
     subgrid or fixed figure row, so captions start at the same line and empty
     tails disappear.
5. **Phone layout and stale screenshots.**
   - **A35** (P0, S) Regenerate every image in `docs/images/` from the current
     firmware (wordmark, removed eyebrow, History icon) and add the capture
     script to `scripts/` so screenshots are rebuilt with each release.
   - **A36** (P1, S) Give `footer` and the last section a bottom padding of nav
     height + `env(safe-area-inset-bottom)` + `--space-4` on phones; check the
     nav never covers interactive content.
   - **A37** (P2, S) Drop the hover `translateY(-1px)` on buttons inside dense
     rows (actions, tables, folds); keep it on standalone primary buttons only.
   - **A38** (P2, S) On the glass, give *Tap to pause / hold for menu* and the
     handed-over count one more row of space from the ring and digits, measured
     in `check_layout.py` as a minimum gap, not only as "fits".

---

## Persona 6 - Jordan, US undergraduate preparing for finals

**Who.** 20, studies in a shared dorm room and the campus library. Budget
conscious; heard about the cube on a study-tok video. American English, 12-hour
clock, weeks start on Sunday.

**Needs.** Cheap, easy, quick to set up, works in the library, readable at a
glance, and looks good on camera.

**Review.** Jordan's first hour is the hardest any persona has. They need a
specific Waveshare board, a cube enclosure that the README describes only as
"a cube with faces labelled 1 to 5", desktop Chrome or Edge (they own a
MacBook and use Safari), a data-capable USB-C cable and a 2.4 GHz network the
campus does not offer. Once running, the clock reads **21:07** - there is no
12-hour option anywhere in the firmware or the web app - and dates read
*WED 3 SEP* in UK order. The dorm roommate wakes at the 3 a.m. pulse of a
finished Pomodoro that nobody answered (the glass lifts to full brightness once
a minute until answered). Sessions are the "Pomodoro" Jordan wants, so that part
lands.

**Performance and battery.** Jordan wants to carry it to the library. See
Persona 7: the number is not known.

**Docs.** The README explains *what* to buy, not *how* to get a cube body.
Nothing tells a non-maker where the enclosure comes from.

**Top five issues and actions**

1. **No 12-hour clock or US date order.**
   - **A39** (P1, M) Add a clock format setting (24-hour / 12-hour) and a date
     order (day-month / month-day), defaulting from the browser's locale during
     setup. Applies to the glass, the web app and the CSV's local-time columns
     (keep ISO in JSON). The 24 pt digit face needs no letters: draw the
     a.m./p.m. marker in the 9 pt face. *Surfaces:* `CoreLogic.h` + test,
     `AppController`, `Connectivity`, `ConfigStore` migration,
     `check_layout.py`, DESIGN, USER_GUIDE.
   - **A40** (P2, S) Week start (Monday / Sunday) for the week charts and
     "this week" figures.
2. **The enclosure is undefined.**
   - **A41** (P0, M) Publish the enclosure: printable files (STL/3MF) and the
     numbered inserts in the repository, a bill of materials, and an assembly
     page with photos. If the enclosure is not to be open, the README must name
     where to obtain one. Today an owner cannot complete the "What you need"
     table.
3. **Install requires desktop Chrome or Edge.**
   - **A42** (P2, S) In the installer and README, a short "No Chrome?" path:
     install a portable Chromium, or ask a friend's machine - it is one-off.
     State clearly that Safari can use the web app afterwards (it can), so
     Mac owners do not assume the whole product is closed to them.
4. **Night-time pulses in a shared room.**
   - **A43** (P1, S) A quiet-hours setting (for example 22:00-07:00) during
     which an unanswered finish dims rather than pulses, and the session
     inactivity timeout may close it. Requires a valid clock; without one,
     behave as today. Add to Help.
5. **Price and parts.**
   - **A44** (P2, S) A one-paragraph "What it costs to build" in the README
     with typical prices for the board, cell and print, so a student knows
     before buying anything.

---

## Persona 7 - Kwame, hybrid worker who carries the cube

**Who.** 38, programme manager, three days in the office, two at home. Hot
desks at work. The cube goes in his backpack.

**Needs.** A full working day on battery, a cube that knows which network it
is on, no reconfiguration on arrival, and a battery figure he can believe.

**Review.** Kwame's verdict rests on one number the product cannot yet give:
**battery life has never been measured on a board**. HARDWARE_NOTES models
about 19 hours with a 1000 mAh cell, maybe 25 at the lower clock, but every
row past the SoC is "estimated" and the README says plainly that battery life
"has not yet been measured on a board". That honesty is right; it is not a
release-ready answer. Deep sleep (months of standby) is off by default because
touch wake has never been tested, so between days the cube either drains or
needs to be unplugged at the cell - there is **no power switch** on the board.
In his backpack, the cube is moving: it detects pick-up and turns, which is
correct, but he cannot tell from the docs whether a cube in a bag wakes the
screen, retries Wi-Fi every time it is moved (the network sweep runs "at once,
no more than once a minute" on move-and-settle), and drains itself on the
commute. Arriving at the office, the cube does not know the office network
unless it is one of the two saved.

**Performance and battery.** Unknown, which is the problem.

**Docs.** HARDWARE_NOTES is excellent engineering writing and the wrong place
for an owner to learn how long the cube lasts.

**Top five issues and actions**

1. **Battery life is unmeasured.**
   - **A45** (P0, M) Run HARDWARE_TEST_PLAN's power section on at least two
     boards with a 1000 mAh protected cell: runtime with a timer running at
     Balanced, Longest battery and screen-off idle; on Wi-Fi and offline.
     Publish the measured hours in the README's "What you need" table and
     replace "has not yet been measured". *Needs a board.*
   - **A46** (P1, S) Recommend a specific cell (capacity, protection circuit,
     connector, dimensions that fit the enclosure) in the README, with the 1 A
     charge current noted - HARDWARE_NOTES already warns that a cell under
     1000 mAh is charged faster than 1C.
2. **No way to turn it off.**
   - **A47** (P1, M) Validate touch wake from deep sleep on hardware
     (HARDWARE_TEST_PLAN) and, if it passes, enable **Sleep now** as a real
     "off for the night" that the owner can rely on, with the RESET fallback
     documented. If it fails, say in the README that the cube has no switch and
     that unplugging the cell is the only off. *Needs a board.*
3. **Unclear behaviour in a bag.**
   - **A48** (P1, S) Add "Carrying the cube" to USER_GUIDE: what wakes the
     glass in a bag, whether the Wi-Fi retry fires on every settle, how much a
     commute costs, and the recommended travel mode (Offline from the menu).
   - **A49** (P2, M) A "travel" behaviour: while the cube is moving
     continuously for more than a minute with no session open, keep the screen
     off and suppress the move-triggered network retry until it has rested for
     a minute.
4. **Battery visibility on the glass.**
   - **A50** (P2, S) A small battery mark on standby once charge is below 20%
     (not before - standby deliberately shows only what you want from across
     the desk), and a time-remaining figure on the Battery menu entry. The menu
     already shows status; make the estimate the lead.
5. **Network roaming.**
   - Covered by **A13** (four networks). Related:
   - **A51** (P2, S) On arrival at an unknown network area, the setup access
     point currently comes up after 30 seconds and stays ten minutes; say on the
     glass "Not at a known network - join POMO-CUBE-XXXX to add this one"
     rather than only showing the setup screen.

---

## Persona 8 - Margaret, retired author with low vision and a mild tremor

**Who.** 68, writing a memoir. Uses large text on her phone and reading
glasses at the desk. A slight hand tremor.

**Needs.** Large, high-contrast text; forgiving touch; no fiddly settings;
gestures she can remember.

**Review.** The cube suits her better than an app: no menus to hunt for, and
turning a block is easy with a tremor. The touch model is excellent for her -
68 px minimum targets, taps act on lift, the 250 ms guard against double
presses, wedges that select rather than act. Where it fails her is **reading**:
the glass uses 9 pt for pill labels and metadata (*Last seen 12:04*, *Tap to
change*), and the dim levels that save battery make the running timer hard to
read for her at 5%. The **Large names** setting covers the activity name only.
The swipe gestures (down for the clock, up to end) are taught only for a few
seconds on the glass and in full only on the web Help page; she will forget
them. On the web app, small uppercase labels (Persona 5) are the first thing
she cannot read, and the page does not respond fully to her browser's text
size when values are in px (radii and paddings are fine in px; type should be
rem throughout, which it mostly is).

**Performance and battery.** On USB at her desk.

**Docs.** The user guide is long and dense for her. She wants a one-page
printed quick-start card.

**Top five issues and actions**

1. **Small text on the glass.**
   - **A52** (P1, M) A "Larger text" appearance option on the device: pill
     labels and metadata move from 9 pt to 12 pt where `check_layout.py`
     proves they fit, and the layouts that cannot hold it drop their secondary
     row rather than shrink. Extend Large names into this single option.
2. **Dimmed timer too faint.**
   - Covered by **A20**. Related:
   - **A53** (P2, S) In Screen and battery, describe each named choice by what
     it looks like ("timer stays readable" / "timer dims to a glow") rather
     than only by battery effect.
3. **Gestures are forgettable.**
   - **A54** (P2, S) The menu gains a "Gestures" entry showing the four
     gestures as drawn figures, so the cube can re-teach itself without a
     browser. (A menu entry must earn its segment; this one is reached for
     with the cube in hand, which is the test DESIGN §14a sets.) Add to Help.
4. **No printable quick start.**
   - **A55** (P1, S) Extend `web/flash/card.html` (the printable box card) into
     a two-sided quick-start: sides, the four gestures, the PIN location and
     the web address, at 14 pt minimum.
5. **Web app at large browser text sizes.**
   - **A56** (P2, S) Test every page at 200% text zoom (WCAG 1.4.4) and at
     320 px width (1.4.10 reflow); fix clipping in the live face and the
     rhythm dials, which size from `vw`/`--face` rather than from text.

---

## Persona 9 - Leo, maker who builds and flashes his own

**Who.** 27, electronics hobbyist, owns a 3D printer, contributes to open
hardware projects. Will build three cubes for friends.

**Needs.** Complete build files, a clean toolchain, clear calibration, a way
to update friends' cubes without visiting them.

**Review.** Leo loves the repository: no PlatformIO, a single sketch, CI that
checks layouts and fonts, a release script, host tests. He is blocked at the
same place as Jordan - **there are no enclosure files** - and the calibration
step assumes a cube already built to an unknown geometry (DEVELOPMENT.md says
"enclosure and board mounting decide" the side map). Updating his friends'
cubes requires each of them to have Chrome and a USB cable, because browser
firmware updates are excluded from the MVP. He would also like a "which
version am I on, and is there a newer one?" answer on the Device page without
the cube calling home.

**Performance and battery.** He will meter it himself, and would contribute
the figures - if the test plan told him exactly what to measure and where to
send results.

**Docs.** DEVELOPMENT is thorough. There is no hardware build guide.

**Top five issues and actions**

1. **No enclosure or build guide.** Covered by **A41**. Related:
   - **A57** (P1, M) `docs/BUILD.md`: printing settings, insert labelling,
     board mounting orientation (which edge is "up" for side 2), cell placement
     and strain relief, and how mounting affects calibration.
2. **No local firmware update path.**
   - **A58** (P2, L) Revisit the MVP exclusion: an authenticated, local-only
     upload of a signed `.bin` from the Device page, using the existing OTA
     partition layout (`check_partitions.py` already guards the app slots).
     Settings and history survive as with the installer. *Decide first*; record
     the decision in PRODUCT_GUIDELINES either way.
3. **No version awareness.**
   - **A59** (P2, S) Device page shows the firmware version with a plain link to
     the installer's release list (the browser fetches it, not the cube), so
     "is there an update?" is answered without the device calling out.
4. **Community power data has nowhere to go.**
   - **A60** (P3, S) A short "Contributing a power measurement" section in
     HARDWARE_TEST_PLAN with a results template (cell, settings, hours, meter),
     and an issue template to collect them.
5. **Build-from-source onboarding.**
   - **A61** (P3, S) A `scripts/verify_all` (sh and ps1) that runs the seven
     checks in `CLAUDE.md`'s Verification section in one go, so a contributor
     runs one command, not seven.

---

## Persona 10 - Aisha, office worker managing RSI and eye strain

**Who.** 36, data analyst, has wrist RSI and screen-related headaches. Her
occupational-health adviser told her to take micro-breaks.

**Needs.** Reminders she will actually notice and obey, that do not cost her
focus time, and a record that she took breaks.

**Review.** Life support breaks are a thoughtful feature and the rule that
intervals count tracked work, not wall time, is right. The reminders ship
off, as they should. Her issues: the hydration default of every **10 minutes**
is aggressive enough that she switched it off on day one (at defaults, the
spec notes, hydration and screen breaks coincide every twenty minutes);
reminders run only inside a focus session, so in the long stretches of
meetings and email she does not start a session for, nothing reminds her at
all; a reminder is a notice that she dismisses with a touch, and nothing
records whether she actually stood up, so she cannot show her adviser she took
breaks; and the 20-20-20 rule her adviser recommends (look 20 ft away for 20
seconds) is not what the screen break explains.

**Performance and battery.** On USB.

**Docs.** USER_GUIDE covers reminders well; Help draws them.

**Top five issues and actions**

1. **Default intervals invite switching off.**
   - **A62** (P1, S) Change the pre-filled hydration interval from 10 to 30
     minutes (existing owners keep theirs; only the pre-fill moves, and every
     reminder still ships off). Stagger the defaults so no two coincide at the
     common multiples. Record the reason in PRODUCT_GUIDELINES.
2. **No reminders outside a session.**
   - **A63** (P2, M) An optional "Remind me outside sessions too" that counts
     wall-clock time on the standby clock during set working hours. This
     deliberately breaks the tracked-work rule for one opt-in mode, so it needs
     a product decision and its own paragraph in PRODUCT_GUIDELINES.
3. **No record that a break was taken.**
   - Related to **A07**'s amendment record. Recommendation (P3): log dismissed
     reminders as their own lightweight record type, never in any work or break
     total, exportable as a count per day. *Decide first*: today a reminder is
     explicitly "not written to history".
4. **Screen break does not teach 20-20-20.**
   - Folded into **A23**'s docs pass: the screen-break notice keeps its icon;
     Help and the guide say "look at something about six metres away for twenty
     seconds". The default display time stays 10 s; Help recommends 20 s for
     the screen break (see `RELEASE_BATCH_PLAN.md`, Sense check).
5. **Reminders and a dimmed glass.**
   - Covered by the existing rule (reminders take the glass at full
     brightness). No action - noted because she checked and it was right.

---

## Consolidated plan

The order of work, which batches run together and what each waits for, is in
[`RELEASE_BATCH_PLAN.md`](RELEASE_BATCH_PLAN.md).

### Release blockers (P0)

| # | Action | Effort | Persona |
| --- | --- | --- | --- |
| A35 | Regenerate stale README screenshots; script the capture | S | 5 |
| A41 | Publish the enclosure files, BOM and where to get one | M | 6, 9 |
| A45 | Measure battery life on real boards and publish hours | M | 7 |

### Before release (P1)

| # | Action | Effort | Persona |
| --- | --- | --- | --- |
| A02 | Stop polling when the tab is hidden | S | 1 |
| A06 | Automation recipes in USER_GUIDE | S | 1 |
| A07 | Exclude a single timer (appended tombstone) | L | 2 |
| A10 | Warn that a rename splits history | S | 2 |
| A11 | Ask Pomodoro or open-ended in setup | S | 2 |
| A14 | Explain client isolation on Device and Help | S | 3 |
| A18 | Completion notifications via the focus link | M | 4 |
| A20 | Readable running timer as a setup choice | S | 4, 8 |
| A24 | Spacing scale tokens | M | 5 |
| A25 | CI check against off-scale spacing | S | 5 |
| A26 | One card padding | S | 5 |
| A27 | Type scale | M | 5 |
| A28 | Raise small text to 12-13 px floors | S | 5, 8 |
| A29 | Fix vertical rhythm around the live panel | S | 5 |
| A31 | Remove or give meaning to the hero orb | S | 5 |
| A32 | Left-align long Help captions | S | 5 |
| A33 | Contrast audit in CI, fix hero subtext | S | 5, 8 |
| A36 | Phone bottom-nav clearance with safe area | S | 5 |
| A39 | 12-hour clock and date order | M | 6 |
| A43 | Quiet hours for unanswered finishes | S | 6 |
| A46 | Recommend a specific cell | S | 7 |
| A47 | Validate touch wake; document "off" honestly | M | 7 |
| A48 | "Carrying the cube" guide section | S | 7 |
| A52 | Larger text option on the glass | M | 8 |
| A55 | Printable quick-start card | S | 8 |
| A57 | Hardware build guide | M | 9 |
| A62 | Saner reminder pre-fills | S | 10 |

### First update (P2)

A01 remote start, A03 hidden-tab power measurement, A04 HTTPS webhook or
relay, A05 summary JSON, A08 trim a timer's end, A12 summary date range, A13
four networks, A15 set clock from the setup network, A19 insistent finish,
A22 shorter idle-guard presets, A30 setup rhythm, A34 Help grid alignment, A37
hover motion in dense rows, A38 glass breathing room, A40 week start, A42
"No Chrome?" path, A44 build cost, A49 travel behaviour, A50 low-battery mark,
A51 unknown-network message, A53 describe screen choices visually, A54
Gestures menu entry, A56 200% zoom and reflow, A58 local firmware upload
(decide), A59 version link, A63 reminders outside sessions (decide).

### Later (P3)

A09 session notes, A16 printable weekly report, A17 isolation hint (decide),
A21 overtime opt-in (decide), A23 "if starting is the hard part" guide, A60
community power data, A61 one-command verification, and the reminder log
(decide).

### Items that need a product decision before work starts

These change a rule PRODUCT_GUIDELINES states today, so the decision and its
reason go into that file first:

- A07/A08 - the history becomes amendable (append-only is kept; immutability
  of a record's effect is not).
- A21 - the completion face loses *Keep* by default.
- A58 - browser firmware updates leave the "not in this MVP" list.
- A63 and the reminder log - reminders count wall time, or leave a record, in
  an opt-in mode.

### Cross-persona themes

1. **Unknowns presented as unknowns are honest but not shippable.** Battery
   life, touch wake and the enclosure are the three things every buyer asks
   first, and all three are open. (A41, A45, A47)
2. **The design system needs to become a system.** The principles are sound;
   26 spacing values and 25 type sizes mean the next contributor cannot follow
   them. Tokens plus a CI check make DESIGN.md enforceable. (A24-A38)
3. **Locale is assumed.** 24-hour clock, UK date order, Monday weeks. Fine for
   the author; a barrier for the largest single market. (A39, A40)
4. **Silence is a principle with a cost.** No sound is right for a shared
   desk; it needs a second channel (the focus link) for owners who do not look
   at the glass. (A18, A19, A43)
5. **History is precise but not correctable.** The CSV deserves an editor's
   escape hatch, built on the append-only format. (A07, A08, A09)

## Verification for this plan

This document changes no firmware. When actions land, each follows
`CLAUDE.md`'s Verification section, and any that need a physical board
(A03, A45, A47, parts of A49 and A52) are added to
`docs/HARDWARE_TEST_PLAN.md` before they are claimed.
