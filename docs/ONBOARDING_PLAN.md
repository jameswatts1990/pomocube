# Teaching sessions and timers: investigation and plan

Status: agreed plan (decisions recorded below). Nothing here is implemented yet.

## The problem

Someone new to the cube has to hold one idea in their head before anything
makes sense: **a session is the container, a timer is what a side puts in
it, and the cube decides from how it is resting which timer is running.**
Everything else (the settle countdown, pick-up pauses, the resume window,
turning to switch, the break side, ending) follows from that idea.

The firmware gets all of this right. The trouble is that nothing ever shows
it to the owner as one sequence.

## What the owner meets today

| Where | What it teaches | Gap |
| --- | --- | --- |
| Setup step 1 (`setupWelcome`) | An animated cube: each wall lights up and the glass names its activity | Shows sides, not what happens when you use one |
| Setup step 3 (`setupTimerKinds`) | Two animated faces: Pomodoro counting down, timer counting up | Good, but it is the only moving explanation of timing, and it stops at one timer |
| Setup step 3 (`setupReminders`) | A reminder taking over a running timer | Good. It is the right pattern, used for a side feature |
| Setup steps 2 to 4, on the glass | "Setup continues in your browser" | The glass sits idle for several minutes while the owner configures it |
| Setup step 5 (calibration) | Browser and glass work in step | The **only** time the two surfaces work together, and it teaches geometry, not use |
| Setup step 6, "Setup saved" | PIN, setup network, addresses | The owner leaves setup without ever having run a timer |
| README step 4 | "Rest the cube on the side… worth a minute on the Help page" | Points them somewhere else |
| `/help`, gestures and screens | Each gesture and each screen, drawn on its own | No flow: twelve screens with no arrows between them |
| `/help`, "Worth knowing" | "Start a session once. Pomodoros, timers and breaks all sit inside it until you end it." | The central idea is one line of prose inside a folded FAQ |
| Glass, running timer | "Tap to pause / hold for menu", taking turns with the two swipe hints | The hints reset on every boot (`learnedGlance_`, `learnedEndSwipe_` are not saved), so after every wake a long-time owner sees them again |
| Glass, provisional | "Starting / in 3" | Nothing says that lifting the cube now cancels it |
| Glass, first standby | Clock, "No focus this week", Start session | Turn to start is on by default, but the only thing offered is a button. Day one opens on a line that reads as failure |
| Glass, end of session | Back to standby straight away | The session, the thing that adds everything up, is never shown as a total |
| Dashboard, no history | Empty tiles | No first-run state |

**In short:** each part is explained on its own, but the lifecycle never is.
The owner has to build the state machine in their head from fragments, and
the moment they are most ready to learn (the end of setup, holding the cube,
phone in hand) is spent on credentials.

## Approach

Three layers, each useful without the others:

1. **Draw the lifecycle once** and reuse it everywhere (help, setup,
   dashboard, box card).
2. **Teach on the glass in the moment**, using rows the screens already
   have, and stop once the owner has learned it, remembering that across
   restarts.
3. **Rehearse it in setup**: one guided practice session at the end of
   setup, with the browser and the glass working in step the way calibration
   already does.

Every part keeps to the existing rules. Nothing interrupts a running count
(DESIGN.md 15). The help page draws rather than describes (DESIGN.md 21).
New behaviour is a state, not a flag. Every new row goes through
`check_layout.py` in both text sizes.

## The proposals

### 1. "A session, start to finish": one figure, built once

A horizontal strip of the real screens, in order, with what moves you between
them written on each arrow:

```
 standby ──turn a side down──▶ Starting in 3 ──wait──▶ 18:42 Pomodoro
    ▲                                                     │ lift
    │                                                     ▼
 Session                              set it back ◀── Paused (Keep / End)
 summary ◀──push up, End── Saved / Pomodoro complete ──turn to base──▶ Break
```

- Built from the existing `helpScreens()` SVG builders at a smaller size, so
  it uses the owner's own side names, colours and thresholds (`settle`,
  `resume` are already computed in `handleHelp`).
- Steps through itself automatically like `setupTimerKinds`, and shows a still
  strip when the browser asks for reduced motion.
- One function, for example `sessionStrip(highlight)`, used in:
  - **`/help`**: at the top, above Gestures. It replaces the one-line FAQ answer.
  - **Setup**: as the map for the rehearsal (proposal 5), highlighting the
    current stage.
  - **Dashboard first run**: an empty-state card when there is no history,
    which goes away after the first record (the `focusUsed` card is the
    pattern to follow).
  - **`web/flash/card.html`**: a static four-panel version on the "Every day"
    face.

Cost: web only, no firmware state. It is the largest help-page addition, so
it should go in the split tail (`sendSplitPage`) and `body.reserve` needs
measuring again.

### 2. Teaching on the glass, stopping once learned and remembered across restarts

Small changes in rows that already exist. No new screens.

| Screen | Today | Proposed (until learned) | Retires when |
| --- | --- | --- | --- |
| First standby after setup | Streak row: "No focus this week" | "Turn a side down to start" (when turn to start is on) | First timer established |
| Provisional | "Starting / in 3" | Add "Lift to cancel" under the count | Three timers established |
| Picked up (moving pause) | Eyebrow "Paused" | "Set it back to carry on" | First resume by setting it back |
| Saved | "Turn to another side / or tap to go again" | Unchanged, plus eyebrow "Saved · session open" | First session ended |
| Running timer | Swipe hints, reset every boot | Unchanged hints | Gesture used **twice in total**, saved |

- Add one `taught` bitmask to `ConfigStore`, with a schema bump and a
  migration. An existing cube migrates to "all taught", so current owners do
  not suddenly see hints. A factory reset clears it.
- The logic that picks which row to show is pure, so it goes in
  `CoreLogic.h` (`hintFor(state, taught, …)`) with a host test.
- Write to NVS only when a bit changes. That is a handful of writes over the
  cube's lifetime.
- Larger text: each new line gets a shorter version, or is dropped like the
  current secondary rows (A52).

### 3. Session summary: make the container visible

When a session ends (menu, swipe up, or timeout), show a calm card on the
way to standby before the clock returns:

```
   SESSION ENDED
     1h 42m
  focused · 4 timers
   [ tap for clock ]
```

- A new state, `SessionSummary`, between End-session confirmation and
  ClockStandby. It holds for 15 s, or until a tap or a turn, and then
  hands over. A turn onto a side passes straight through to turn to start.
- The figures are the session's tracked work and its timer count, already
  available when the session closes. It says nothing about pauses (time that
  was not tracked is not counted).
- This is the moment that makes "session" mean something: it is the thing
  that adds up. It also completes the pair with "Ready to start?", whose rows
  and pill rectangles it should share.
- A new screen, so it must also be added to `/help`, `PRODUCT_GUIDELINES.md`
  (state list and End-Session section), `DESIGN.md` and the layout check.

### 4. The glass follows setup instead of waiting

During steps 3 and 4 the glass currently shows "Setup continues in your
browser" for minutes. Instead:

- **Step 3**: picking *Count down* or *Count up* shows that face live on the
  glass: side 1's name, the ring filling or the dot orbiting, at the same
  sped-up rate as the browser figure.
- **Step 4**: focusing a side card shows that side's colour and name on the
  glass as it is typed, so the owner sees what side 2 will look like on their
  desk.
- The mechanism is a fire-and-forget `POST /setup/preview` (kind, side,
  name, colour) that the page sends on `change` or `input`, debounced. The
  firmware keeps a small preview struct shown only in `BootSetup` and falls
  back to the current text after 30 s without a preview. Nothing is saved
  until the step's form is submitted.
- Validate and escape exactly as the real save does (owner input is hostile).
  The preview never writes NVS.

This is the cheapest way to make the cube feel like a participant rather
than a display of credentials, and it means proposal 5 does not appear out of
nowhere.

### 5. Setup rehearsal: "Try a session" (new step 6, before Finish)

The centrepiece. With the cube in hand and the phone still on the setup
network, the browser walks through one real session, one action at a time,
and moves on **when the cube reports that it happened**, as calibration
already does with `/orientation`:

1. **Turn a side down.** The glass shows "Starting in 3". The browser explains
   the settle and that lifting now cancels.
2. **Let it run.** The timer is established. The browser: "From here, every
   second counts."
3. **Tap the glass.** Paused. **Tap again.** Resumed.
4. **Pick it up.** Paused in the hand. **Put it back.** Carries on, with the
   resume window named.
5. **Turn it onto another side.** That side's count, *Starting in 3* (since 1.9; it was "*Name* in 3", with Keep and Start). Let
   it switch.
6. **Rest it on the base.** The break selector appears.
7. **Push up from the bottom edge.** "End this session?" **End.** The summary
   (proposal 3) appears.
8. The browser shows what history would have recorded, then: "That was
   practice. Nothing was saved. From now on, every session is."

Design decisions:

- **Real states, real thresholds.** It runs the normal state machine, so
  what the owner learns is true. The only difference is that nothing reaches
  history: `HistoryStore` appends are already meaningless before setup is
  complete, so writes are refused while `!isSetupComplete()`. That uses an
  existing condition rather than adding a new flag. The glass shows the
  eyebrow "Practice" where it would say "Pomodoro" or "Open timer", so the
  rehearsal is never mistaken for the real thing.
- **Finishing faces cannot be shown live** (a Pomodoro takes 25 minutes). A
  "Show me what finishing looks like" button puts the completion screen on the
  glass for 10 s, pulse included. This needs a `previewScreen` entry point,
  allowed only in practice and only when no timer is running.
- **Skippable at every point**, with "Skip, I'll learn as I go" above the
  first step (calibration's skip is the pattern). The wizard becomes seven
  steps. That breaks the "each step asks one thing" budget less than it seems,
  because this step asks for nothing.
- **Progress is reported by the device** in a small `GET /setup/rehearsal`
  (stage, done), polled every 1.5 s like the Wi-Fi trial. If the phone drops
  off the setup network the stage is kept on the device, so a reload carries
  on from where it was.
- Prerequisites: proposal 1 (the map), proposal 3 (the summary for step 7),
  and allowing session states to run in `BootSetup` once calibration is
  complete. That last one is the main firmware risk. Today the state machine
  assumes a finished setup before any timer runs, and the menu is unreachable.

### 6. Optional: "Show on the cube" from `/help`

Once proposal 5 has added `previewScreen`, each screen card on `/help` can
carry a small **Show on the cube** button that puts that screen on the glass
for 10 s. It works only from standby and never over a session, so the count
is never interrupted. It ties the web explanation to the object at no extra
cost. It is optional because it adds an endpoint that writes to the glass
after setup, which needs the same security (authenticated, refused unless the
cube is idle, decided by a pure `previewVerdict()` like `remoteVerdict()`).

## Suggested order

Each milestone compiles, passes `verify_all`, and can ship on its own.

| # | Milestone | Surfaces | Risk |
| --- | --- | --- | --- |
| M1 | Session strip on `/help`, FAQ rewritten around it, dashboard empty state, box card | Web | Low (heap: measure the help page) |
| M2 | Glass hints that retire and are saved (`taught` bitmask, migration, `hintFor()` + test) | Firmware copy, ConfigStore | Low |
| M3 | Session summary state | Firmware, help, docs | Medium (new state; check every path into standby) |
| M4 | Glass previews during setup steps 3 and 4 | Firmware + setup page | Low to medium |
| M5 | Setup rehearsal step | Firmware + setup page | Highest (session states before setup completes; AP drop-outs) |
| M6 | Show on the cube from `/help` (optional) | Firmware + help | Medium (security of a write-to-glass endpoint) |

M1 and M2 alone fix most of the "abstract" feeling for the least work. M3
makes the session real on the glass. M4 and M5 make setup itself the tutorial.

## Documentation to update with each milestone

- `PRODUCT_GUIDELINES.md`: new states (SessionSummary, rehearsal), the
  seven-step wizard, hint retirement, "Help" section.
- `DESIGN.md`: the strip as a figure under §21, the summary face, the
  "Practice" eyebrow.
- `USER_GUIDE.md`: "Setting up" (the rehearsal) and "Operation" (summary).
- `README.md`: step 4 becomes "Setup ends with a one-minute practice
  session" instead of pointing to Help.
- `HARDWARE_TEST_PLAN.md`: the rehearsal end to end, the summary hand-over
  on every end route, hints retiring across a deep-sleep wake.
- `/help`: the strip and the summary screen (the rule that a screen is not
  finished until help draws it).

## Decisions

1. **The rehearsal is offered, not required.** A visible skip sits above
   its first step.
2. **Practice is not recorded.** Nothing reaches history before setup is
   complete, and the last step says so: "That was practice. Nothing was
   saved."
3. **The session summary goes away by itself after 15 s,** or sooner on a
   tap or a turn.
4. **A hint retires after two uses,** and the cube remembers that across
   restarts (the `taught` bitmask).

## Needs a physical board

Whether "Lift to cancel" and the other new Meta rows read at desk distance.
How the summary hand-over feels after a swipe-up. Whether the setup preview
stays responsive while the soft-AP serves the page. Whether moving the cube
through the rehearsal on a desk with the phone in the other hand is actually
comfortable. None of this can be claimed from a host test.

## Progress and review

Each milestone is reviewed once it lands, and anything it changes in an
earlier milestone or in this plan is recorded here.

### M1: the session strip (done)

- `sessionStrip(current)` in `Connectivity.cpp` draws eight frames from
  `helpScreens()`'s rows and rectangles, in side 1's name and colour. The
  captions use the owner's settings: the settle time, the resume window, the
  switch wait (or "asks" when switching is set to never), turn to start, and
  whether side 1 counts down (Pomodoro complete) or up (Saved).
- `/help` opens with it, sent as a third piece through a new three-part
  `sendSplitPage()`, so the existing body and tail allocations do not grow.
  The FAQ answer "How do sessions and timers fit together?" now points to it.
- The dashboard shows a *Your first session* card while
  `history_->isEmpty()` and no session is open. This uses the history itself,
  so there is no new flag to store.
- The box card's back gets one line, "**Start**, rest sides in turn, **swipe
  up** to end." It fits A6 with no space to spare (measured in Chromium), so
  anything added later has to replace something.

Review:
- **Changed from the plan:** the strip does not step through by itself. A
  list read at your own pace teaches order better than an animation, and it
  needs no reduced-motion fallback. Setup's practice highlights the current
  stage instead (`current`).
- **Correction to the investigation:** there are not two provisional
  thresholds. A timer is established when the settle threshold passes (3 s by
  default), and that is the only time a lift discards it. The table above is
  corrected. M2's "Lift to cancel" hint is still right.
- **Effect on M3:** the session summary will add a ninth frame after "Push up
  to end". `SESSION_STRIP_STAGES` is the one place to change.
- **Effect on M5:** the practice reuses `sessionStrip(stage)`, so its stages
  are the strip's. Stage 5 (the finish) cannot happen live, and the plan
  already covers it with a preview button.

### M2: lessons on the glass (done)

- `Lesson`, `noteLessonUse()`, `lessonLearned()` and `initialLessons()` in
  `CoreLogic.h`, with host tests: two bits a lesson, saturating at two.
- `ConfigStore` keeps the word as its own NVS key, `taught`, beside
  `setupDone` and `focusUsed`, and writes it only when a count moves.
- Six lessons: *Turn a side down to start* (standby), *Lift to cancel* (the
  settle), *Set it back to resume* (a lifted timer), *Session still open*
  (Saved and Break over), and the two swipe hints, which now survive a
  restart instead of returning every boot.
- `/help` lists each line under *Worth knowing* and says whether it is still
  showing on this cube.

Review:
- **Changed from the plan:** no settings-schema bump. Lessons are a fact
  about the cube's history, not a setting, so they follow `focusUsed`'s
  pattern: a separate key, set on first boot to "all learned" if setup was
  already done and to "none" if it was not. It is written straight away, so
  a new cube finishing setup is never mistaken for an old one at its next
  boot.
- **Changed from the plan:** the Saved eyebrow could not hold "Saved ·
  session open" inside the ring at row 52. Instead, the second row takes turns
  every four seconds, the pattern the swipe hints already use. Break over got
  the same line. Under larger text that row is given up, as it already was.
- **Changed from the plan:** every lesson retires after two uses (your
  decision), replacing the plan's mix of one, two and three.
- **Effect on M1:** none needed. The strip draws a practised owner's glass,
  without the lessons, which is right for a picture of what the screens are.
  The wording on the glass and in the strip agree ("Lift … nothing is kept"
  and "Lift to cancel"; "Set it back … carries on" and "Set it back to
  resume").
- **Effect on M3:** the session summary is where a session visibly closes, so
  `Lesson::SessionOpen` is still counted in `endFocusSession()`, which every
  route into the summary passes through.
- **Effect on M5:** practice uses count as real uses. Each practice step is
  one genuine use, so after practice a line shows once more for real and then
  goes. The exception is *Turn a side down to start*, which practice will
  usually retire (the first stage and the switch both establish timers). That
  is intended, because practice has just taught exactly that.

### M3: the session summary (done)

- `DeviceState::SessionSummary`, entered from `endFocusSession()` when the
  owner ended the session (`sessionSummaryShown(automatic)`), and left after
  `SESSION_SUMMARY_MS` (15 s), on a tap, or when a turn starts a session.
- `HistoryStore::workSecondsForSession(id)` reads the figure from the store
  after the closing timer is written, so a session restored from a checkpoint
  is added up whole, and amendments apply.
- The face: *Session ended*, the focused figure, *focused*, *in a 2h 5m
  session*, *Tap for the clock*; calm ground, no ring. `spanText()` and
  `sessionSpanText()` are host-tested, and the layout check knows their
  widest forms.
- `/help` draws it as a screen card. The strip gains it as its ninth frame,
  "Added up".

Review:
- **Changed from the plan:** the plan listed the timeout among the routes in.
  A session the cube closes itself now goes straight to the clock, because
  nobody is there to read the card and the battery route already has its own
  line on standby. Manual ends (menu, swipe up, sleep hold, `/control` end)
  show the card.
- **Changed from the plan:** "4 timers" is not on the card. Counting records
  would count each kept-overtime chunk and each +5 extension as a timer,
  which over-reports. The card instead shows the wall time beside the focused
  figure: the two numbers the product keeps apart, and the most useful thing
  a new owner can learn there.
- **Effect on M1 (applied):** `SESSION_STRIP_STAGES` is now 9, and the strip
  wraps three across from 720 px so nine frames make three full rows. The
  wording in `DESIGN.md` §21 and the stylesheet comment follow.
- **Effect on M2:** none needed. `Lesson::SessionOpen` is still counted in
  `endFocusSession()`, which every route passes through, including the
  automatic ones. That is right, because the lesson is that sessions stay open
  until closed.
- **Effect on M5:** the practice session's last stage ends on this card, and
  the browser can read the same two figures for its closing line.
  `workSecondsForSession()` will find no records in practice, because nothing
  is written before setup completes. Practice therefore keeps its own
  in-memory figure for the card, and M5 has to provide it.

### M4: the glass follows setup (done)

- `POST /setup/preview` (authenticated, refused once setup is finished)
  takes a side, a timing answer or a Pomodoro switch, work minutes and a
  name. Values are bounded as the real save bounds them, the name goes
  through `utf8Copy()`, and nothing is stored.
- `SetupPreview` lives in `Connectivity` for `SETUP_PREVIEW_MS` (30 s).
  `renderSetupPreview()` draws `renderTimer()`'s face from it, sped up by
  `setupPreviewFill()` and `SETUP_PREVIEW_SPEED` (host-tested against the
  orbit period), with *Preview* under the kind.
- Step 3's radios and step 4's fields post it (debounced 250 ms on step 4).
  The scripts were exercised in Chromium against a mock form.

Review:
- **Changed from the plan:** colour is not previewed from the page, because
  setup has no colour field (colours are set on Sides). The side's stored
  colour is used.
- **Changed from the plan:** the animation restarts only when the side or its
  kind changes, not on every keystroke (`startedAt`). Typing a name does not
  reset the ring.
- **Effect on M1–M3:** none. The preview is setup-only, so `/help` (shown
  after setup) has nothing new to draw. The face it previews is the running
  timer that the strip's frame 3 and the help card already show.
- **Effect on M5:** the practice step needs the glass to run real states
  before setup is complete. The preview shows the cheap version works: the
  glass can follow the browser while in `BootSetup` and draw a timer face
  there. M5 must make sure a preview cannot be left showing during practice.
  Practice is step 6, after calibration has taken the glass, so in practice
  the preview has already lapsed. To be safe, the practice start will clear
  it.

### M5: the setup practice (done)

- Setup is seven steps. Step 6, *Try a session.*, draws the strip with the
  reached frame marked and one instruction above it, in the owner's own
  settle time, resume window, switch behaviour and side 1's name. Each
  instruction is in the page as escaped HTML from the start, and the script
  only chooses which one shows.
- The page polls `POST /setup/practice` every 1.5 s. The poll keeps practice
  alive (`PRACTICE_KEEPALIVE_MS`, a minute), and the answer is the frame the
  cube has seen the owner reach (`practiceStageAfter()`, host-tested).
  Leaving the step in any direction, or finishing setup, ends it at once.
- `AppController` has one latch, `practice_`, set only when the glass leaves
  `BootSetup` for practice and cleared only in `abandonPractice()`. It changes
  three things: history, the focus-session record and the checkpoint are not
  written; turn to start works before setup is finished; and the eyebrow reads
  *Practice*. The frames are read in `enterState()`, where every screen is
  entered, plus the two moments that are not state changes (a timer
  establishing, a set-back resume). The summary card shows
  `practiceWorkSeconds_`, summed in RAM where the records would have been
  written.
- `DeviceState::ScreenPreview` with `PreviewScreen::Finish`: Pomodoro complete
  in side 1's colour for `SCREEN_PREVIEW_MS`, drawn by the real
  `renderCompletion()`. It is shown only over the clock with no session open,
  its pills answer nothing, and a tap, a turn or the timeout give the clock
  back. It is treated as standby everywhere the summary is.

Review:
- **Changed from the plan:** the plan had the practice's state "outside" the
  state machine, gated on `!isSetupComplete()`. Gating writes on setup alone
  had a gap: finishing setup with a practice timer open would have let that
  timer be written as real. Writes are gated on the practice latch instead,
  and finishing setup abandons the practice first. So the plan's "no new
  flag" became one latch, documented in `AppController.h` as a mode over the
  state machine rather than a state in it.
- **Changed from the plan:** the plan's endpoint was `GET /setup/rehearsal`.
  It is a POST, because the poll changes what the glass shows, and it is
  called practice everywhere, to match the page.
- **Changed from the plan:** the plan's lapse was "keep the stage on the
  device so a reload carries on". The stage is kept for the minute the poll
  allows, which covers a reload or a dropped phone. After that the practice is
  dropped and the glass goes back to the PIN page, which is safer than holding
  the glass for the rest of setup.
- **Changed from the plan:** the finish preview cannot stand over a running
  timer without becoming a sixth overlay face, with all the
  `effectiveState()` paths that brings. At frame 6 the owner therefore ends the
  timer by hand (tap, then **End**), which reaches the real *Saved* screen.
  The Pomodoro finish stays available as a preview over the clock, at any
  time. The preview does not move the marker, so pressing it early cannot skip
  half the practice.
- **Changed from the plan:** the plan's step 8, "what history would have
  recorded", is the session summary card itself, with the closing line on the
  page. Drawing a fake history list would mean drawing records that do not
  exist, which is exactly what this step promises not to do.
- **Effect on M1:** none to the strip. Its `current` parameter, added for this
  milestone, is used as planned, and a `static_assert` now ties
  `SESSION_STRIP_STAGES` to `PRACTICE_DONE`, so a tenth frame cannot be added
  to one without the other.
- **Effect on M2:** none. Lessons are counted in practice as decided. The
  standby hint *Turn a side down to start* now also shows in practice, which is
  the first place a new owner meets it.
- **Effect on M3:** the summary needed its figure from RAM in practice
  (applied in `endFocusSession()`). `practiceWorkSeconds_` is reset with each
  new session, so a second practice session is added up on its own.
- **Effect on M4:** the setup preview is cleared when practice starts, as the
  M4 review asked. The two cannot both be live anyway, because steps 3 and 4
  end practice.
- **Effect on M6:** `ScreenPreview` and `PreviewScreen` are the entry point M6
  needs. M6 adds screens to the enum and a second, authenticated route that
  reaches `showPreview()` after setup. `showPreview()` already refuses
  anything but an idle clock, which is the rule M6's `previewVerdict()` has to
  state and test.

### M6: Show on the cube from Help (done)

- `previewVerdict()` in `CoreLogic.h`, host-tested, beside `remoteVerdict()`.
  A preview is accepted only over the idle clock: setup finished (or
  practising), no menu, no session or timer open, and the glass on the clock,
  dimmed or dark over it, the summary or another preview. Each refusal has one
  sentence for the page.
- `POST /show` (signed in; the session cookie is `SameSite=Lax`, so another
  site cannot post it) takes one word from a fixed list and answers from the
  glass as `AppController` last described it (`setPreviewGlass()`), with 202
  or 409 and the sentence. `AppController::updatePreviewRequest()` judges it
  again before showing, as `/control` does, so a glass that moved on in
  between drops the request.
- *Pomodoro complete*, the *Break selector* and *Session ended* on `/help`
  carry the button. Each preview is drawn by the real render function, fed side
  1's colour and the figures the help card uses.

Review:
- **Changed from the plan:** the plan offered the button on "each screen
  card". Only screens that stand without a timer behind them are offered,
  because a preview never stands in front of one (M5's decision). The running
  timer, the lift, the switch, the glance and the questions all need a live
  session, and faking one would mean a pretend timer in the real state, which
  is the risk the verdict exists to rule out. *Saved* was considered and
  dropped: it has no card of its own on Help.
- **Changed from the plan:** the button sits inside the card's caption. The
  cards are a three-row subgrid, and a fourth child broke the row (caught in
  Chromium).
- **Effect on M5 (applied):** the preview request moved out of
  `updatePractice()` into `updatePreviewRequest()`, and practice's finish now
  passes through the same verdict. The rule is written once: practice asks
  with `ready` true because `practice_` is set, and Help asks with `ready`
  true because setup is done.
- **Effect on M1–M4:** none. The strip and the dashboard card do not carry the
  button. A strip frame is read for order, not inspected, and the dashboard
  card is shown exactly when the owner is about to use the real thing.

## Overall

All six milestones are in. Everything compiles, and `verify_all` passes after
each one. None of it has run on a board yet: the hardware test plan's 4.6a to
4.6e cover the lessons, the summary on every route, the setup preview, the
practice and Show on the cube. The plan's "Needs a physical board" list still
stands, with one addition: whether a phone that locks during practice comes
back inside the minute often enough for the keep-alive to feel right.
