# Pomocube Product Guidelines

These guidelines define the MVP firmware and product behaviour for the Pomocube in the conventional Arduino IDE project at `ESP32_S3_Pomodoro`.

Do not use PlatformIO. The project must remain a conventional Arduino IDE sketch and may use multiple `.ino`, `.h`, and `.cpp` files inside the sketch folder for maintainability.

## Hardware

- Waveshare ESP32-S3-Touch-LCD-1.28
- ESP32-S3R2
- 16 MB flash and 2 MB PSRAM
- 240×240 circular GC9A01A display
- CST816S capacitive touchscreen
- QMI8658 accelerometer/gyroscope
- Arduino ESP32 core 3.3.11 or newer
- Current Arduino_GFX library
- Verify all pins, I²C addresses, registers, and wake capabilities against Waveshare's official documentation.
- The touch controller and QMI8658 share the board's I²C bus on GPIO6 SDA and GPIO7 SCL.
- Keep locally defined RGB565 colours rather than deprecated Arduino_GFX colour constants.

## Physical Design

- The circular screen occupies the front face.
- Sides 1–4 surround the screen and represent configurable work activities.
- Side 5 is opposite the screen and represents break mode.
- The numbering is fixed by one reference pose: with the glass facing you and
  the interface upright, 1 is the wall on your left, 2 the wall above the glass,
  3 the wall on your right, 4 the wall below it, 5 the base behind it, and 6 the
  glass itself. Side 6 is never an activity; resting the cube screen-down
  matches no side and pauses tracking, and a rest there that settles puts the
  cube to sleep (see *Glass down to sleep*).
- The enclosure has replaceable 3D-printed inserts labelled 1–5.
- The board is mounted with its USB-C edge towards side 3. The standard layout
  (setup's skip) assumes that mounting; calibration does not, because it stores
  what the sensor measured.
- Inserts carry the numbering above, and a side is selected by resting its
  numbered face on the desk. Which activity each side runs is configured
  manually; which face each numeral denotes is not.
- Detect orientation primarily from the accelerometer's gravity vector, using the gyroscope to help identify movement.
- Rotate the interface by 0°, 90°, 180°, or 270° so text remains upright.
- The turn follows the measured gravity axis, not the calibrated side map, so
  the screen still reads upright on a face that has never been calibrated and
  on a cube held in the hand. Only the four walls define an up; resting on the
  base or the glass leaves the panel horizontal, where it keeps the turn it had.
- A turn swings rather than cuts. Rolled onto another wall, the picture starts
  at the angle the cube left it at and eases upright over 280 ms (a half turn
  over 420 ms), so it is seen turning with the cube. The swing only carries the
  picture: touch answers the new turn from its first frame, and a turn made
  with the glass dark, or on a unit without the back buffer, takes the new
  quarter at once as it always did.
- The paused screens follow the cube while it is being handled. Screens reached
  with the cube at rest take their turn from the hand-over that opened them.
- Include an orientation calibration/setup mechanism if required.

## Touch

One model on every screen, so the same finger movement never means two
different things.

- **A tap acts when the finger lifts**, and only if the finger neither moved
  more than a third of a fingertip nor stayed down long enough to be a hold.
  Nothing acts on contact. A hold therefore never presses what it lands on, and
  there is no tap to take back when a long press or a swipe follows.
- **A swipe is never a tap.** A drag that a screen gives no meaning does
  nothing there. It used to decay into a tap, so a pull down on a paused timer
  resumed it.
- **A long press is 700 ms of stillness**, measured by the firmware rather than
  left to the touch controller's unconfigured default.
- **A double tap** is two taps within 260 ms and a fingertip of each other. It
  is armed only where it means something - the four views, below - because it
  holds a single tap back by that window.
- **A press is acknowledged on contact.** The pill under the finger is redrawn
  in its opposite register at once: the cube has no sound or vibration, so this
  is its only answer before the lift.
- **Touch targets are larger than they are drawn**: at least 12 px beyond every
  pill, and at least 68 px (9 mm) on each axis, so a 28 px pill answers 68 px
  tall (A6). A press between two goes to the nearer. The menu's Close reaches
  only 12 px downwards, towards the entry's name, which presses the middle.
- **A press in the first 250 ms of a new screen is not answered.** It was meant
  for the screen before - most often the second half of a nervous double tap on
  the control that brought this one.
- The touch controller is sampled on both sides of the web server's turn as well
  as once a pass, and a swipe whose last reading was only half way along when
  the finger lifted is still recognised.
- **A swipe follows the finger and the lift decides.** Past the slop on an armed
  band, the picture moves with the finger (two pixels for each of its own): the
  face in from the side, the clock down from the top, the end question up from
  the bottom. A flick - lifted within 400 ms of its first movement - keeps the
  half-a-fingertip rule above; a slower drag must cross a whole fingertip, which
  is where the two views share the glass, and short of that it settles back. A
  partial drag is a peek and changes nothing. The screen changes once, when the
  slide lands; anything else that changes the screen first - a finish, a
  reminder, the cube lifted - ends the slide where it stands. A unit without a
  back buffer keeps the old mid-drag rule and cuts.

## Device State Machine

Implement explicit states rather than scattered Boolean flags:

- Boot/setup
- Clock standby
- Start-day confirmation
- Choosing a side (after Start, until the cube is set down on one)
- Provisional activity
- Active Pomodoro
- Active open-ended timer
- Moving/paused
- Manually paused
- Timer ended confirmation
- Pomodoro complete
- Break-duration selection
- Active break
- Break complete
- Timer glance
- End-session confirmation
- Session summary
- Screen preview (a screen shown on request, during setup's practice)
- Life-support reminder
- Idle-guard prompt
- Device menu
- Sleep hold (the menu's opening hold, carried on into the sleep timer)
- Dim standby
- Screen off
- Deep sleep

## Focus Sessions

- In standby, display the time, the date, a Wi-Fi status mark (the Wi-Fi fan
  online, its arcs lit for the signal strength; offline, the arcs greyed and
  a small red cross in place of the dot), the day's tracked
  work, the current streak, and a Start Session button. Battery and network
  detail belong in the device menu and the web app, not on the standby face;
  the one exception is a battery mark beside the Wi-Fi mark while the cell is
  below 20% and not charging. Under larger text the standby face shows the
  day's work in a shorter wording below the clock and leaves out the streak.
- The standby face's rim is the day's target. Each counted side - enabled,
  with its target switched on - owns the quarter of the rim beside its own
  wall: the wall above the glass as the screen is drawn takes the quarter
  centred on twelve, and the others follow it round, so the colour sits next
  to the face that earns it whichever wall the cube stands on (1.2.1; before,
  the stretches were in proportion to the targets, in side order from
  twelve). Each quarter fills clockwise from its start in that side's colour
  with the side's tracked work today against its own target, and stops at its
  end: work past one side's target is not lent to the next, so a closed
  quarter means that side's target was met. A side not counted leaves its
  quarter as bare track. The rim waits for a set clock, as the two figures do, and
  with no side counted it is the plain hairline. It is a 4 px band between
  114 and 118 px from the centre, outside the text area, so nothing else on the
  face moves for it.
- The device menu's Battery entry leads with the estimated time left once
  there is one, then the percentage; without an estimate it leads with the
  percentage and says *Estimating* or *Charging*.
- The browser warns at the same points as the glass. Below 20% and not
  charging: a coral chip under the live timer giving the percentage and time
  left, and a note at the top of the dashboard with the remedy. At the 3.45 V
  cut-off the note turns red. After the battery has closed a session, a red
  note says when and that it was saved, until the cube is charging or a new
  session starts. `/live` carries the same level for scripts.
- The time left is a slope measured on the fractional charge, a minute at a
  time over an hour, comparing only readings taken under the same backlight
  load. Until it has ten minutes of its own, it uses the drain the cube has
  learned for the screen preset in use, kept through restarts and sleep. The
  Device page's battery card says which it is quoting, and gives the length
  of the last timed charge (off charge at 90% or more, until the next charge
  or the cut-off).
- The standby figures count work only, never breaks and never session wall time.
  A timer that runs across midnight gives each local day the minutes that fell
  on it (taken as running from its start), so work after midnight counts
  towards the new day and its streak.
- Every record keeps the zone it was written in. A day is the day on the wall
  clock the record was written under, so changing zone, or travelling, leaves
  past days where they fell. Records from before the zone was kept are read in
  the zone set now.
- A day counts once it holds a minute of tracked work. A streak is the run of
  such days back from today, and it holds until a working day passes without
  any - so it counts from yesterday before the first timer of the day rather
  than reading zero every morning.
- Rest days (1.7). The owner may mark any weekdays as rest days on the Sides
  page. A rest day with no work is neither kept nor missed: it does not break a
  streak and it is not counted in one, so Thursday, Friday and Monday with the
  weekend at rest is a three-day streak. Work done on a rest day still counts,
  towards the totals and towards the streak, because the minutes were real.
  The best streak the cube had already kept before 1.7 was counted without
  rest days and is kept as it was, not recounted (the owner's go, 31 December
  2026); a longer run under the new rule replaces it, as any longer run does.
- The streak is named only from three days ("3 day streak"). Below that, or
  after a gap, the row reports the week instead ("5 of last 7 days"), and with
  nothing in the last seven days it reads "No focus this week". A rest day with
  no work is left out of that count, so a week with the weekend at rest reads
  "5 of last 5 days" on Monday rather than scolding the owner for a weekend
  they planned. A streak is all or nothing, and one missed Saturday must not
  turn a good fortnight into a line that reads as failure.
- Both figures are hidden until the clock has been set. A cube that does not
  know the date cannot say what was done today.
- Start Session is a button, not the whole face: a tap on it shows “Ready to
  start a session?” with Start and Cancel, and a tap anywhere else on standby
  does nothing. The face answered a tap anywhere until the long press that opens
  the device menu made that an ambiguity - a hold fires the screen's tap action
  first, so every reach for the menu raised the start question - and the button
  is what lets both gestures live on the calm face.
- Start creates a parent focus session and asks for a side: the glass reads
  *Session open*, **Pick a side**, *Set it down to begin*, with **Cancel**. It
  no longer starts the side under the press. Start is pressed with the cube in
  the hand or tipped back towards the owner, and glass-up at reading angle
  reads as resting on the base, so the old hand-over opened the break selector
  for nearly every session. A side is taken once the cube has sat set down on
  it - square, within about 20 degrees, not merely the leading axis - for
  `SIDE_PICK_SETTLE_MS` (1.5 seconds), timed afresh whenever the side changes
  (`sidePickStep()` in CoreLogic.h). That side then starts as any turn would:
  the provisional count for an activity, the selector for the base, the
  *This side is off* face for a disabled side. **Cancel** closes the session
  unwritten - nothing was timed, so there is no record to keep - and returns
  to the clock. Left unanswered, the session times out like any other idle one.
- A focus session can contain any number of work timers, Pomodoros, and breaks.
- Ending an individual timer records it without ending the parent focus session.
- A focus session ends only through the on-device End session action, the
  end-session swipe described below, or after an inactive timeout. Both manual
  routes ask before they act. The default timeout is 30 minutes and the web app
  can configure it from 5 minutes to 24 hours.
- The inactive timeout advances only while paused, completed, waiting, or
  otherwise without a running timer. Active work and break timers never auto-end.
- Session wall time includes pauses and idle time; work and break totals include
  tracked timer time only.
- Ending returns to clock standby and requires Start Session before more timers run.
- If the cube is on side 5, show the break-duration selector.

## Orientation and Provisional-Session Rules

- Default provisional threshold: 3 seconds, globally configurable.
- A stable activity begins timing provisionally immediately.
- If moved before 10 seconds, discard the timer.
- If it lasts at least 10 seconds, retain its full duration, including the first 10 seconds.
- Time spent moving must never count toward an activity.
- The provisional count says *Tap to cancel* under its seconds, and a tap
  anywhere on the glass cancels it. Nothing has been written, so the timer is
  simply discarded and the glass reads *Cancelled*, *Not started*. For three
  seconds after (`PROVISIONAL_CANCEL_HOLD_MS`) no timer starts on any side;
  after that another side starts as usual, and the cancelled side only once
  the cube has been lifted, so a cube left where it was does not count in
  again (`cancelHoldsStart()` in CoreLogic.h).
- When an established timer is picked up, pause it as soon as the movement
  reads as a lift rather than a knock (`liftStep()` in CoreLogic.h): motion
  that lasts 0.3 seconds, three separate jolts within two seconds, or the cube
  at rest off the side it was timing - turned, tipped or face down. A single
  nudge, or the jolt of a finger tapping or swiping the glass, does not pause
  the timer, play the picked-up cameo or move the glass off the view it is on;
  a touch forgets the jolts counted so far and the next 0.4 seconds count
  none. A lift with a thumb on the glass still lasts, or still turns the cube.
- A tap pressed within 250 ms of the view changing is not a tap on the new
  view, so the hurried third tap of a double tap home from Pip cannot pause
  the timer it lands on.
- Returning to the same side within the configurable resume window — five
  minutes by default — resumes the same timer. Returning means set down: the
  face within about 20 degrees of level (`liftedRest()` in CoreLogic.h). A
  cube held still in the hand to read its paused face is not set down,
  whichever face points at the floor, so it stays paused - it is neither
  resumed nor offered another side until it is on the desk again. Any screen that reports that
  window names the configured value rather than the default.
- **A turn reads as one movement** (1.9). Picking up a running timer pauses
  it at the lift, but for the first 1.5 seconds in the hand
  (`TURN_GRACE_MS`) the glass keeps the running face, frozen, rather than
  changing to the paused one: a turn from one side to the next is over
  inside that, so the paused face and its pills never flash up between the
  two timers. Held longer, the paused face appears, with Pip's picked-up
  cameo. The figure is frozen either way; time in the hand is never counted.
- Set down on a different enabled side, after it was picked up, the cube goes
  straight to that side's count - the circle, the side's name, *Starting*,
  *in 3*, *Tap to cancel* - and then its timer. The count runs for the
  switch wait chosen in Settings (the provisional threshold, 10 or 30
  seconds). Nothing else is shown between the two timers: the switch count on
  the paused face ("*name* in 3", with **Keep** and **Start**) is gone.
- While that count runs, the timer turned away from is held aside, untouched
  and unwritten (`heldTimerFate()` in CoreLogic.h):
  - the count running out closes it as switched, its record ending at the
    lift that paused it, and the new timer establishes;
  - a tap on the count cancels it and brings the previous timer back held,
    as a tap-pause holds it - this replaces **Keep**. Resting on the new side,
    its paused face then asks "Start *name*?" as any held timer does;
  - lifting the cube again before the count ends brings the previous timer
    back paused by the lift, which is what still protects a cube moved out
    of the way: set back on its own side, it resumes;
  - ending the session closes it as the session closes any timer.
  A restart during the count recovers the previous timer, not the count.
- With **Only when I press Start** chosen as the switch wait, a turn does not
  count: the paused face asks "Start *name*?" with **Start** and **End**, as
  for a timer paused by a tap.
- Turned to side 5, the break selector opens at once and the previous timer
  is held aside the same way until a length is pressed, which closes it as
  switched; set back on the timer's own side, it resumes.
- A timer paused by a tap is resumed only by its **Resume** button. A tap on
  empty space used to resume it too, and a knock on the desk is enough for the
  touch controller to report one, so a deliberate pause ended by itself.
- A timer paused by a tap is never switched by itself: the owner stopped it on
  purpose. Turned to another side, its screen asks — "Start *name*?" — with
  **Start** and **End**, and only a press answers it.
- The question is asked about a face the device can actually start. The break
  side asks "Start a break?" and its press opens break selection. A disabled
  side offers no button and says the side is off instead: a control drawn on a
  weaker test than the one that acts on it is indistinguishable from a fault.
- On a tap-paused timer the offer stands until it is answered, by pressing
  Start, by turning the device back to the timer's own side, or by ending the
  timer. Nothing on it is time-limited.
- If the device remains moving or unoriented past the resume window and then
  comes to rest on the timer's own side, prompt the user to end the old timer
  and begin a new one. This is the away prompt, and it is only ever raised about
  that one face; a different face is asked about by name, above, however long the
  device was away.
- That prompt stands until it is answered, including while the device is held,
  and is answerable in either pose. Answered at rest, it closes the old timer
  and begins a new one on the face the device is resting on. Answered in the
  hand, it closes the old timer and waits for a face, since held time may not
  count towards either.
- Both paused screens carry the timer they are holding: the activity name, the
  frozen figure, and the ring at the point it stopped. A paused timer that
  showed neither what it was for nor how far it had got was a screen the owner
  could not act on.
- Ending the focus session closes any active or paused timer as ended when the
  owner ended it, and as interrupted when the cube did (the inactivity timeout,
  a low battery, an unanswered idle guard).
- Side 5 opens break selection at once, with no provisional count. A count
  there read as a break timer running before any length had been chosen, and
  the selector times and writes nothing until a length is pressed.
- Resting on a disabled side tracks nothing, and the glass says so. A screen
  that shows the cube in the air while it is flat on the desk, with no reason
  given, reads as a fault.

## Activity Modes

Each of sides 1–4 supports:

- Activity name
- RGB565 colour
- Enabled/disabled
- Pomodoro enabled/disabled
- Work duration
- Break duration
- Daily target, in minutes (1 to 1440), and whether it is switched on. A side
  whose target is off keeps its minutes for when it is switched back on, and
  is left out of the day: the standby rim, the menu's Today entry, the Sides
  page's day ring and the dashboard's rings all skip it.
- Weekly target, in minutes (30 to 10080), and whether it is switched on; off
  on a new cube, and kept while off like the daily one (1.7). It is for work
  that does not happen every day. It is shown as a ring per side on the
  dashboard's week tile and in History's weekly table, and nowhere on the
  glass: the rim is the day's, and a side with only a weekly target is not on
  it.

The rest days are one setting for the whole cube, beside the targets on Sides:
on a rest day no daily target applies to any side. The standby rim is the bare
hairline, Today in the menu reads the day's work and *Rest day*, the
dashboard's day ring and target cards give way to a line saying so, and
History's heading for that day carries no ring.
- Side number

Pomodoro activities count down. Open-ended activities count upward until the cube
moves, and their progress ring orbits a short arc rather than filling: there is
no target to fill towards, and a filling ring reads as one nearing completion.

## Pomodoro Completion

- A finished work timer never advances to the break on its own. It holds the
  glass and waits to be answered, for as long as that takes.
- Fill the circular progress ring solid in the activity colour on a still ink
  ground, and catch the eye with a bell: for five seconds at the finish the
  glass flashes twice a second, each flash swapping the face's ground for the
  opposite one - the ink face drawn on paper, a paper face on ink, ring and
  words kept - at full backlight; then a slow swing
  between dim and the owner's brightness for two minutes; then the bell again
  once a minute until answered. Break over keeps the same rhythm but rings two
  long flashes where work rings ten quick ones, so the two finishes are told
  apart before either is read (`DESIGN.md` 11a). A touch or a pickup during a
  bell stops that bell's flood. See the Visual Design System.
- Pomodoro complete opens on a short look - "Complete", the activity's name,
  and how to see the choices - and puts the pills up once the owner comes to
  the cube. Picking it up and tapping it do exactly the same thing: either
  shows the choices, and the tap that does it starts nothing. Coming back to a
  finished screen left on the way out shows the choices at once (`DESIGN.md`
  11b).
- When long breaks are on, show the cycle as a row of dots in place of the
  "Pomodoro" eyebrow, filled for the Pomodoros done.
- Show “Pomodoro complete.”
- Offer Start break and +5 minutes.
- If the Pomodoro just written crossed a mark, say so in one line beneath the
  buttons. See Marks.
- Start break uses that activity's configured break duration.
- A break started from that pill belongs to the side the Pomodoro ran on as
  well as to the break side (`onOwnFace()` in CoreLogic.h). The pill is
  pressed with the cube on, or in the hand above, that side, so resting there
  is the break carrying on: picked up and set back down on it, the break
  resumes rather than reading as a turn to that activity. Any other side is a
  turn as usual. When the break ends with the cube still on that side, Break
  over waits (`breakOverHolds()`): work starts with a tap, or once the cube
  has been lifted and set down again, never by itself.
- +5 minutes runs five more minutes on the same activity instead of taking the
  break, and returns to this prompt when they are up. It may be taken any
  number of times.
- The finished timer is written to history the moment it reaches its target,
  before the prompt appears. Nothing that is already complete is held unwritten
  while the prompt waits, so a reset or a power loss during it cannot destroy
  finished work.
- An extension is therefore its own record on the same activity, not an
  enlargement of the one just written. It is a countdown but not a Pomodoro:
  its mode is `extension`, and no tally counts it as a Pomodoro.
- Waiting at the prompt is not tracked time. It accrues to neither the activity
  nor the break, and it advances the inactive-session timeout as any other
  waiting state does.
- After a break, wait; never begin work automatically. Turning the cube to an
  activity starts it, exactly as from the Saved and Pomodoro complete screens,
  and a tap on the break side offers another break. Every finished screen is
  answered the same way: turn to start.
- **A turn on a finished screen means set down.** Saved, Pomodoro complete,
  the break selector and Break over are the screens an owner lifts the cube to
  read or press, and a cube held still in the hand reads as resting on
  whichever face points at the floor - glass-up, the break side. On these four
  a turn counts only when the cube is also square on the new face: within
  about 20 degrees of level (`setDownSquare()` in CoreLogic.h), which a desk
  gives and a hand at reading angle does not. Until then the screen stays on
  the glass and its buttons still answer it. Every other turn rule is
  unchanged.
- Turning to another activity abandons the pending break and starts that
  activity; the finished timer is already recorded. The break is abandoned only
  once that activity's timer is established: a cube laid flat in an open palm
  still looks set down, so lifting the cube from the prompt and setting
  it back on the side that finished returns to the prompt, with its overtime
  and long-break count as they were, rather than starting that activity again.
  A finished break lifted and set back on the break side likewise returns to
  its own finished screen.
- **Long breaks.** Every Nth Pomodoro (default 4, configurable 2 to 8, or off)
  owes a long break (default 15 minutes, 5 to 60). On that completion the break
  pill reads *Long break* and starts it; the count then resets. Dots above the
  pill count the cycle. Extensions, open-ended timers and overtime do not count
  towards it, and the count belongs to the focus session, so it restarts when
  the session does.
- **Overtime.** A minute after the bell, the +5 minutes pill becomes
  *Keep +Nm*, counting up from the bell. A press files the whole minutes the
  pill shows as their own work record - started at the bell, not a Pomodoro,
  not completed, not part of the long-break cycle - and the count starts again
  from the press, carrying the part-minute the pill did not show. A press in
  the first second after the pill changes job is ignored, because it was aimed
  at +5 minutes. Nothing is filed without the press: nobody may be at the desk
  at all, and time that was not tracked is not counted. Starting the break or
  turning to another side leaves it behind. Overtime is capped at 99 minutes,
  and while the completion face offers it the session inactivity timeout is
  never shorter than that cap, so the session does not close under unsaved
  overtime; a Keep press also restarts the inactivity count.
- **A finish nobody saw.** The completion and break-over screens stay quiet for
  two minutes. After that, once a minute, the backlight lifts to full for two
  seconds until someone answers. Pressing Keep counts as an answer and restarts
  the two quiet minutes.
- **Pulse, dim or rest.** Two settings bend that curve, and one pure function,
  `finishCue()` in CoreLogic.h, decides for every minute of waiting whether the
  finish rings, rests in its calm breath, or holds dim. *Insistent finish*
  (off; *Flash every minute from the start* on Settings) rings from the first minute rather than after two calm ones, for an
  owner who looks away and stays away. *Quiet hours* (off; 22:00 to 07:00)
  replace the breath and the once-a-minute bell with the timer's dim level for
  as long as the window lasts, because a cube that pulses all night in a shared
  room is a cube that gets unplugged. The opening bell still comes, on the
  backlight alone and without the flood: it is the finish itself, and whoever
  set a timer late at night is usually there to see it end. The finish still waits, and the inactive-session timeout may
  close it as from any prompt. A window needs a clock: without a valid one,
  quiet hours do nothing and the finish behaves as it always has, never the
  other way round. A window whose start and end are the same minute is empty.

## Habits Around a Timer

Each is a setting on the Settings page, under **Timers** or **Pausing and
walking away**, with the defaults given here.

- **A session must be open.** Turning or setting the cube down on a side from
  the standby clock starts nothing. Start session is the only way into a
  session, so no timer runs outside one the owner chose to begin. (An earlier
  *Turn to start* setting opened one by itself; it is retired, and its stored
  field is kept, always off, only for the layout.)
- **Idle guard** (90 minutes; off or 15 to 480, offered as 30 and 45 minutes,
  an hour, 90 minutes, 2 hours and 4 hours). It is there so a timer left running
  when the owner walks away does not count the time they were gone, and
  Settings says so in one sentence beside it. An established open-ended work
  timer with neither a touch nor a movement for that long raises the idle-guard
  prompt: *Still on* the activity, with *Last seen HH:MM* (or, without a
  clock, *End keeps* and the figure End would save), and **Yes** or **End**.
  Yes returns to the timer and keeps the whole stretch. End - or ten minutes
  without an answer - ends the session with the timer cut back to the last
  touch or movement, and the record's end time stamped at that moment, so
  neither the unattended stretch nor the wait for an answer is counted. A
  timer that keeps less than the provisional window is discarded. A timer
  closed because nobody answered is marked unconfirmed: the minutes up to the
  last sighting are kept, but nobody said they were work. End pressed is the
  owner's own close, and is not marked. While the
  prompt stands, `/live`, `/focus.json` and the webhook report the phase
  `asking`. Pomodoros and breaks have their own ends and are never asked.
  The checkpoint is rewritten the moment the prompt appears, holding the timer
  and the session as they stood at the last sighting, so a restart while the
  prompt stands recovers no more than End would have saved. The recovered
  record reads `interrupted`, like any other recovered timer, and is not marked
  unconfirmed: the checkpoint layout has no room for the mark.
- **Step away** (off; 30 to 480 minutes). One reminder per open-ended timer,
  raised as a life-support notice with the stretch icon and *Step away?*, once
  that timer has run unbroken for the interval.
- **Running timer level** (dims to the timer level). Under Screen and battery:
  dims to the timer level, to a quarter or half of the active brightness (never
  below the timer level), or stays at full brightness.
- **Switch after** (the provisional threshold). How long the switch offer on a
  paused timer counts down: the threshold, 10 s, 30 s, or never - then the offer
  stands as Start and End until pressed.
- **Larger text** (off). Metadata and pill labels on the glass in the 12 pt
  face, and the running timer's name in the body face, own case. A layout that
  cannot hold the larger face gives up its secondary row rather than shrinking
  anything; a pill label its pill cannot hold at 12 pt keeps the 9 pt face.
  `check_layout.py` checks every screen in both sizes (DESIGN.md 8).
- **Gentle start** (per side, off). The first Pomodoro of a session on that
  side runs 10 minutes and does not count towards the long-break cycle; its
  finished face leads with **+10 minutes** (an extension) and moves the break
  to the quieter row, with no Keep, until the run reaches the side's length.

## Break Side

As soon as side 5 is stable, show circular touch controls for:

- 5 minutes
- 15 minutes
- 30 minutes
- 60 minutes
- Custom

The selected duration starts a countdown. A custom duration should be practical
to enter on the small circular touchscreen: − and + step five minutes (one
below five), holding either repeats and moves fifteen at a time after six steps,
the range is 1 to 240 minutes to match the web form, and **Back** returns to the
presets. The presets carry their numbers alone under a *Minutes* eyebrow.

With a long break owed, the long break is the first choice, in the primary
style, under a *Long break* eyebrow, and the presets follow without repeating
it (`breakChoices()`). Any break at least as long as the long break settles the
cycle, from the selector, its custom stepper or the completion pill (H1).

## Reminders

Called *life support* in the code (`LifeSupport`, `LIFE_SUPPORT_*`); the
owner sees *Reminders* everywhere: the menu entry, the Settings fold and Help.


Four reminders that ask for the things a focused hour costs: water, a stretch, a
look away from the glass, and one the owner defines. They are notices, not
timers. Each one takes the glass for a single pulse of colour and hands it
straight back.

- **Stretch break**, every 30 minutes by default. A figure with its arms up, on
  orange.
- **Hydration break**, every 30 minutes by default. A water drop, on blue.
  Every ten minutes, as it once shipped, was often enough that owners switched it
  off on the first day; a drink each half hour is the advice and costs one notice
  where the old figure cost three.
- **Screen break**, every 20 minutes by default. A monitor, on jade.
- **Manual break**, with no default interval. The owner's own name, colour and
  cadence, on a bell — it is whatever they decided to be reminded of, so the
  product has nothing to guess.

Each can be switched on or off independently, and one master switch governs all
four. Every reminder ships **off**: a reminder takes the glass from whatever is
on it, and a screen an owner never asked for is not one the cube may turn on. The intervals
are pre-filled so that asking for one costs a single checkbox.

- The reminders run inside a focus session, and their clocks are reset by its
  start and by its end.
- **Outside a session, if asked** (off; working hours 09:00 to 17:30). The
  meetings, email and reading an owner never starts a session for are exactly
  the hours a stretch and a drink go missing, and a product that reminds only
  while a timer runs is silent through all of them. So an owner may opt in to
  reminders on the standby clock, and only there: with no session open, inside
  their working hours, on the lit, dimmed or dark clock - a reminder that waited
  for someone to touch the glass would never arrive. For the same reason it
  holds deep sleep off inside those hours, at the battery's cost. With no timer there is no
  tracked work to count, so this one mode counts **wall time**, and it is the
  only place the product does. It is a deliberate exception to the rule below,
  bounded three ways: the owner asks for it, it never touches a session or a
  total, and it stops at the edge of the hours they gave. Outside those hours,
  or without a valid clock, the clocks rest at zero, so the first reminder of
  the day comes a full interval after the hours open. It is the same reminder
  state, order, wait and notice as inside a session; only the trigger is new, so
  the state machine gains no state. The notice lights a dim or dark clock for
  its display time and hands back the clock, which then dims and darkens on its
  own delays. A turn made under it starts a session as from the clock, and the
  session resets the clocks. Every day of the week: the cube has no notion of
  working days.
- **Inside a session, an interval counts tracked work and nothing else.** A paused timer, a break,
  a cube in the hand, and time spent at a prompt move none of them. A twenty
  minute screen break means twenty minutes of work, not twenty minutes at the
  desk.
- In a session, a notice is raised over a running work timer, a running
  open-ended timer or a running break, and over nothing else; outside one, over
  the standby clock alone. Every other face is either waiting to be answered or
  was reached on purpose, so a reminder that falls due while one of those is up
  **waits** for a running timer (or the clock) to come back rather than covering
  it.
- A reminder that came due several times while it waited arrives once. What a
  long wait costs is that notice's punctuality, never the rhythm of the ones
  after it.
- **The named rhythms never coincide.** Round intervals share their
  multiples - at 30, 30 and 20 minutes the three would fall due together every
  hour - so after every reset each clock starts a fixed lag behind the stretch:
  the drink five minutes, the screen break two and a half (`LIFE_SUPPORT_STAGGER_MS`).
  A clock restarts when its reminder comes due, so the lag is a phase that holds
  all session. It keeps every pair of every named rhythm at least two and a half
  minutes apart over eight hours of work, which a host test checks; the cost is
  one drink at 35 minutes rather than 30. The manual reminder is not moved.
- Two reminders that do fall due together - intervals the owner typed, or the
  manual one - are shown one after the other with a beat of the timer between
  them.
- **The timer keeps running behind the notice and keeps accruing tracked time.**
  Nothing is paused, nothing is ended, and nothing is written to history — a
  reminder is not tracked time and does not appear in any total, on the glass or
  in the browser.
- The name is never cut while a larger layout can hold it: one title row,
  then two title rows broken at a space with the icon lifted, then one body
  row, then two body rows, and only then an ellipsis. Every built-in name fits
  a title layout, and `scripts/check_layout.py` measures them.
- The notice stands for the owner's display time - **Show each reminder for**,
  3 to 60 seconds, 10 by default - rounded to whole 2.4 s pulses so
  it ends on the ink frame it opened on. The screen break has its own display
  time (3 to 60 seconds, 10 by default), so twenty seconds of looking
  away can be twenty seconds without holding a drink on the glass as long; Help
  says that 20 suits the 20-20-20 rule. A touch anywhere retires it early. That touch does not pause the timer: the running screen teaches that a
  tap is a pause, and a notice that arrived unbidden under the owner's finger may
  not turn their press into one.
- The cube neither dims nor sleeps while a notice is up. A reminder exists to be
  looked at, so it takes the glass at full brightness however long the timer
  underneath it has been dimmed, and hands back whatever the timer was on.
- The master switch is on the cube, under **Reminders** in its menu, so a
  session can be left alone without opening a browser. Which reminders run, how
  often, and what the manual one is called and coloured are set in the web app,
  the way side names and colours are.

## Circular Interface

Design specifically for the round 240×240 display:

- Outer circular progress ring
- Activity name near the top
- Large timer in the centre
- Minimal touch controls inside the safe circular area
- Menu control or long-press gesture
- Avoid rectangular layouts extending into unusable corners
- Use visual notifications only; no sound or vibration
- Reduce unnecessary full-screen redraws and flicker

## Visual Design System

The cube, the local dashboard, and the browser installer must read as one
product. This section exists because they drifted: the web surfaces were built
on a warm paper palette with a rounded typeface, while the round display was
built on saturated RGB565 primaries over black with a flat grotesk, and nothing
recorded that they were meant to agree.

- Define the palette once. `ESP32_S3_Pomodoro/Theme.h` holds the RGB565
  conversion of the CSS custom properties the web surfaces declare; neither
  surface introduces a colour the other does not have.
- One mark, everywhere. The logo is an ink disc carrying a lime ring whose
  top segment is open, haloed by translucent lime: the installer hero mark,
  the login mark, and the dashboard topbar mark are the same shape at
  different sizes. No second mark, including the earlier four-accent pie.
- Ground assignment follows the website's structure rather than inverting it.
  The site is a paper page carrying one ink hero card; on the cube the running
  timer and completion screens are that hero card, and every calm or
  informational screen is the page.
- The accents (apricot, lilac, coral, lime for sides 1 to 4, and mint for
  breaks; no side ships the break's mint, A8) are fills. They may fill a pill, a
  chip, or the progress ring, and they may carry text only on an ink ground.
  Accent text on paper is unreadable on this panel.
- One colour per side, everywhere. A side's configured colour drives the ring on
  the glass, its card accent in the configuration form, and its row on the
  dashboard.
- Set the device UI in the same rounded face the web surfaces request. Generate
  GFXfont headers with `scripts/fontconvert.py` and verify them with
  `scripts/verify_gfxfont.py`; do not hand-edit a generated header.
- Copy is sentence case and calm, matching the web surfaces. Reserve uppercase
  for the small tracked eyebrow label. One product tagline: "Make focus feel
  tangible."
- Numbers that change in place are centred on their advance width, not on their
  ink bounding box, and take their baseline from a fixed reference glyph. This is
  the device equivalent of the site's `font-variant-numeric: tabular-nums`;
  without it the clock and countdown visibly shift as digits change.
- Every drawn element stays inside the circular safe area, and touch targets are
  derived from the rectangles actually drawn rather than from separate coordinate
  thresholds. Run `python scripts/check_layout.py` after moving anything.
- Animation must not interpolate colour continuously. `Arduino_Canvas_Indexed`
  assigns each distinct RGB565 value a slot in a 256-entry palette that is never
  reset, so a smooth fade degrades colour fidelity across the whole device once
  it overflows. Quantise to a small fixed number of steps.
- The boot page is the one exception that is smooth, because it moves the
  backlight and not the paint: the page is drawn with the backlight off and
  rises to the active level over 1.4 s along `bootRevealDuty()`. A set-up cube
  holds that page for 2.4 s from boot before the clock, so the reveal finishes
  and the mark stands for a second. A screen turned off mid-reveal fades out
  from wherever the rise had got to.
- A frame that changes register - a paper screen to an ink one, or back - is
  flushed under the ground dip: the backlight drops to about 72% lightness and
  rises back over 180 ms (`groundDipDuty()`). It only lowers the light, is
  skipped below brightness 64 and while any fade or reveal is running, and
  never applies between two screens on the same ground.

## Timer Glance

A downward swipe that begins near the top of the glass reveals the clock without
touching the timer behind it. It is offered from a running work timer, a running
open-ended timer, a running break and a tap-paused timer, and from nowhere else:
a provisional timer is still settling, and a timer paused by being picked up is
in the hand, where a pull is as likely to be a grip. Offering it on the paused
face as well is what lets the swipes mean the same thing wherever a timer is
held at rest.

- The face is the standby face — the time, the date, the Wi-Fi mark and the
  day's two figures, in the rows standby draws them in — carrying one addition in
  the row the **Start session** button occupies: a small chip in the activity
  colour showing the same digits the timer face was showing.
- The timer keeps running and keeps accruing tracked time throughout. Reaching
  the glance and leaving it are changes of face, not of the count, and neither
  pauses, ends, nor re-times anything.
- A tap anywhere returns to the timer, and so does an upward swipe from the
  bottom band - the pull that brought the clock down, undone - which a grabber
  at the foot of the face marks. A tap here never starts a session, because one
  is already running, and the face does not offer to start one.
- The day's two figures are gathered on the way in, as they are for standby, so
  the glance reports the work already recorded today rather than the reading the
  cube last took before the session began.
- The cube neither dims nor sleeps while the glance is up. It was asked for by a
  deliberate pull on the glass, so it arrives at full brightness even over a
  timer that had long since faded, and hands back what the timer was on.
- A completed Pomodoro, a completed break, a hand-over prompt, or picking the
  cube up takes the glass from the glance exactly as it would from the timer.
  Nothing that has to be answered is left waiting behind this face.
- The chip carries the activity colour and the digits, and nothing else. The
  activity name is already the colour on this face, in the browser, and on the
  dashboard row; the progress ring belongs to the timer's own screen.
- Every tap is delivered on the lift (see Touch), so a pull that begins in a band
  never has a tap to hold back or undo.

## The Face View

> **Status: in firmware, except where noted.** Pip, its gaze, blink rates,
> breath, moods, tap reactions, the remembered view, cameos, the
> plugged-in cameo and noticing a tilt are all in the firmware.

A running timer has four views, and so does clock standby: the timer or the
clock, the face, the hour marks and the Pomodoro marks (see Marks). A sideways
drag anywhere across the middle of the glass steps between them. The face view
is where the buddy, **Pip**, lives: a character, not a machine showing a face.

They are offered from four screens: the three running timers, and standby. The
two rim gestures stay on the timers alone — standby has no session to end, and
the downward pull exists to reveal the standby face over a running timer, so
offering it here would reveal standby over standby. That is why the bands are
armed separately, and why `setSwipeArmed()` takes them as separate arguments.

- **The views sit in a line and wrap.** A drag leftwards steps forward, as a
  page turns; rightwards steps back. Past the last view the next drag comes
  home, so no drag is ever refused and an owner who only ever swipes one way
  still reaches every view.
- **Four dots at the foot of the glass** say which view is showing, on every
  view of these four screens: the current one filled, the rest in the ring's
  track colour. On a timer they sit inside the ring, below the face's elapsed
  line; standby's sit nearer the rim, below its storage mark. A ladder holding a
  mark the owner has not yet seen lights its dot (see Marks).
- **A double tap** opens the face from the timer, and from any other view goes
  straight back to the timer or the clock — the way home, rather than a count of
  steps. It is the more dependable gesture: a drag across a 32 mm glass has
  little room to be recognised in. On these four screens a single tap therefore
  waits 260 ms after the lift in case a second follows.
- **A single tap on the face view is for Pip.** Pip looks at the owner, squints
  happily, blushes and gives a small hop. Taps within four seconds of each other
  build up — a bigger smile, then a giggle on the third — and more than six in
  ten seconds earn a mock-cross squint for a second before Pip settles. A tap
  never pauses a timer from this view and never leaves it: pause is on the timer
  view, the menu, and the lift; home is the double tap. A tap on a sleeping Pip
  wakes it.
- **The view is remembered.** The view the owner leaves a screen on is the one
  it opens on next time — kept separately for the running timers and for
  standby, and stored by `ConfigStore` so a restart keeps it. It is one
  versioned byte under its own key beside the lessons, not part of the settings
  blob: it changes at a swipe rather than at a settings save, and a save from the
  web page must not put back a stale view. A byte of any other shape reads as
  the defaults. A new cube opens standby on Pip and timers on the digits; a cube
  set up on firmware from before the view was remembered keeps the clock its
  owner is used to on both. Only the timer or clock and Pip are remembered: the
  Marks views are for browsing, and leaving one remembers the view before it.
  A factory reset forgets it with everything else.
- The face view keeps what the timer view keeps and in the same places: the ring
  around the edge, still filling, and the activity name on the row the timer
  view already puts it on — so the drag holds the name still and changes only
  what sits between them.
- It shows **the time put in**, where the timer view shows the time left. That
  is the trade the view makes, and it is the one case where an open-ended timer
  is better served here: it has no target to count down to, so elapsed is the
  only figure it has.
- Between the two sits Pip. **It follows the appearance**: lit in the
  activity's colour on ink in dark; in light, ink on paper with the activity's
  colour as a rim, because an accent may be a fill on paper but never a glow.
- **Every step slides with the finger**, as every swipe does: the view leaving
  and the view arriving drawn side by side at the finger's offset, settling on
  whichever side of halfway it is let go. Which view arrives is chosen by the
  direction, and chosen again if the finger turns back across its start. A
  flick or a double tap slides from nothing. In light the timer and its face
  are on different grounds, so the drag moves the whole screen; in dark,
  between the timer and the face, it holds the ring and the name still and
  moves only what is inside the ring. A Marks view draws no name and fills the
  band the name would be held in, so a slide to or from one moves the whole
  screen in both appearances.
- **An upright drag on a Marks view does not slide.** It browses the ladder in
  place (see Marks), so the picture follows only a drag whose larger travel is
  sideways (`swipeFollowed()`).

### Pip's life

- **Pip is never still for long.** While a timer runs, Pip is never visibly
  still for more than 4 seconds; on standby, 6. Something always moves — the
  pupils, a breath, a blink — and a move that is too small to see from across a
  desk does not count towards that.
- **Pip blinks as a person does, and never on a beat.** People blink about
  seventeen times a minute at rest, more in conversation and four or five times
  a minute while reading. So while a timer runs Pip blinks like someone
  reading, about every 6 to 14 seconds; on a break, on standby and while waiting
  on a paused timer, like someone at rest, about every 3 to 8 seconds; and it
  blinks as a tap reaction ends, as people do in conversation. Drowsy blinks
  are long and slow; asleep, none. No two blinks fall closer than 2.5 seconds,
  each falls at a hashed point within its interval so there is no rhythm to
  catch, and one in five is a double blink. The old rule — no closer than 25
  seconds — was written to stop a machine looking agitated; Pip is not a
  machine, and a character that blinks twice a minute looks like it is staring.
- **Pip looks around.** The pupils do the looking, inside eyes that move only a
  little, and Pip keeps coming back to looking at the owner. On standby nothing
  is being timed, so Pip looks further and comes back less often.
- **Pip has moods**, chosen from what the cube already knows rather than from
  new flags (`faceMoodFor()` in `CoreLogic.h`, under host test):
  - On a timer: **working**; **deep focus** after twenty minutes on one timer;
    **the final minute** of a Pomodoro, wide-eyed and glancing about; **on a
    break**; and **low battery** under the low line, heavy-lidded, which
    outranks all but the break.
  - On standby: **standby**, round-eyed and curious; **low battery**;
    **drowsy** half way to the moment standby dims - never later than ten
    minutes untouched nor sooner than thirty seconds, and ten minutes on a
    glass that never dims, so it is seen at full brightness; and **asleep**,
    eyes shut and breathing only, at night once Pip has been left a minute
    (the quiet hours where they are set, otherwise ten at night to seven) and
    whenever standby dims on Pip.
  - The reactions - noticed you, celebrating, surprised - are the tap
    reactions and the cameos. **Plugged in** is the cameo external power
    brings, and Pip's livelier rest while it lasts (see *On external power*).
  - **Waiting** on a paused timer is not drawn: the paused screen offers no
    views, so there is no Pip on it to wait. It returns if the paused screen
    ever gains them.
  - A change of mood is blended over 300 ms, never cut.
- **Pip notices the cube being tilted.** The pupils lean towards the low side,
  smoothed, from the IMU's gravity vector — mapped and tested on all four sides,
  as every rotation is. Standing on a wall only a roll leans, since the floor
  of the picture is always the low edge; lying flat on the base it leans every
  way. A desk a few degrees out of level leans nothing, and asleep nothing
  leans.
- **The view belongs to the screen; Pip does not.** Any departure — a pause, a
  completion, the menu, the end of the session, standby dimming — still hands
  the glass back to the screen owed it, and a face or a mark must never be left
  standing over a completed Pomodoro's pills. Pip may step in front of those
  screens for a moment, under the rules of *Cameos*.

### Cameos

Pip appears outside its own view for a moment when something happens to the
cube, then hands the glass to the screen that was owed it.

| Moment | Pip | At most |
| --- | --- | --- |
| Pomodoro complete | Celebrating, then the pills | 1.5 s |
| Picked up and held past the turn's grace | Surprised, then the paused screen | 0.6 s |
| Moved for 0.8 s while Pip is on the glass | Surprised, then Pip again | 0.6 s |
| Start pressed on "Start *name*?" | Surprised, then that side's count | 0.5 s |
| Session started | A nod; the timer is already running | 0.7 s |
| Break complete | A stretch and a yawn | 1.2 s |
| Reminder due | A glance at the card as it arrives | 0.9 s |
| External power arrives | A contented squint | 1.2 s |
| Battery falls under the low line (20%) | Tired, beside the warning | 1.5 s |
| Session summary | Proud | 1.5 s |
| New mark earned on Pomodoro complete | Celebrating (the Pomodoro complete cameo) | 1.5 s |
| A side's daily target met (once a day per side) | A look up at the ring, a nod | 1.3 s |
| A mark earned anywhere else | Eyes wide, three quick hops | 1.5 s |

- **Each is read off the change of state that brings its screen**, in
  `AppController::noteTransitionCameo()`: a completion, the movement pause
  holding a timer (once the turn's grace is over, from `loop()`), a count
  started by a press of **Start** on a paused timer, any timer straight after
  the start question (a nod), the break's end, a reminder, the summary. A
  turn's own count plays no cameo: it is the one screen a turn shows. The low battery is the one moment that is not a
  screen: it plays the first time a running timer's *Battery low* line would
  show, and not again until the cell charges or is back above the line, so a
  reading wavering at the line cannot replay it. The external-power cameo waits
  for the external-power work.

- **Moved while Pip is on the glass** is read off the motion rather than a
  screen: one unbroken run of movement that began with Pip up - on a running
  timer, on standby, or dimmed asleep and woken by the handling - and still
  has Pip up 0.8 s in (`MOVED_CAMEO_GRACE_MS`) plays it, once a run, and not
  again within 10 s of the last one starting (`MOVED_CAMEO_COOLDOWN_MS`), so a
  cube wavering in the hand does not start Pip at every waver. A knock or a
  nudge is over before then. A lift from Pip inside the cooldown gets the
  picked-up cameo when the grace ends instead. A running timer lifted from Pip keeps Pip, not
  the frozen digits, through the turn's grace, so this is that lift's cameo:
  it ends inside the grace, and the paused screen then arrives without the
  picked-up cameo. A turn that lands while it plays ends it, since the turn's
  count is the one screen a turn shows.

- **No cameo lasts longer than 1.5 seconds**, and the screen behind it is
  already live: a timer keeps running, a completion's delays are measured from
  the moment the completion appeared, not from the end of the cameo.
- **A tap during a cameo only skips it.** The whole finger is spent on the
  skip and never pauses a timer, answers a pill or starts anything. The
  first-250 ms rule applies to the screen behind from the moment the cameo
  ends, whether it ran out or was skipped.
- **A cameo plays only on a lit glass.** It never wakes a dim or dark one, never
  raises the brightness by itself, and is skipped while the cube is travelling.
  The glass has to have been lit before the change too: a completion that
  lights a dimmed timer is news enough without Pip in front of it. A cameo
  that finds the glass dimming or travel starting under it ends there.
- A cameo is a timed phase drawn in front of the screen, not a state: it
  changes nothing underneath.
- **Pip notices the day** (1.9). Two cameos are about the day rather than
  the screen, in `AppController::updateDayCameos()`:
  - *Target met* plays on the pass a side's work today crosses its daily
    target - the last scan of the store, what has been written since, and the
    timer running on it - and only for a side whose target counts. Once a day
    per side; the bits clear at local midnight. A cube started on a day
    already done does not play it: the first reading of a day is where the
    day stands, not a crossing. It needs the clock.
  - *A mark earned* plays once a record that crossed a mark is on flash,
    except on Pomodoro complete (Celebrating plays for it) and the session
    summary (Proud does).
  Both wait for a cameo already playing to end, and both follow every rule
  above: lit glass only, a tap skips, at most 1.5 seconds.
- **Buddy cameos** in Settings turns them all off. It is on by default.
  **Pip notices the day**, beneath it, turns off only the two day cameos
  (`BUDDY_NO_DAY_CAMEOS`); it is on by default too.

### On standby

Standby is the emptiest screen the cube draws and the one that spends the
longest in front of the owner, so it is the screen Pip is most for — and the one
a new cube opens on.

- It keeps **the date** on the row standby already puts it on, and **the Wi-Fi
  dot** where standby already puts it — a status the calm face owes, and four
  pixels is not a trade worth making. It trades away the day's two figures and
  steps the clock down from the hero face to a small one below the mouth. Those
  are a swipe back.
- **It is on the standby ground**: paper in light, ink in dark, as the timer's
  face is.
- **Pip is uncoloured here** — the ground's own text value, not an accent:
  paper on ink, and ink with a grey rim on paper. The cube wears an activity's
  colour only while it is keeping that activity's time.
- **Pip looks around more**, and over a long idle grows drowsy and falls asleep,
  which also lets the glass draw fewer frames. **When standby dims on Pip, the
  dim screen is Pip asleep** above the small clock and the date, rather than the
  dim clock: the time is still there to read, and a sleeping Pip moves only with
  its breath, a frame or two a second. The dim clock stays for an owner who left
  standby on the clock. A tap, a turn or a pick-up wakes it, and the face opens
  on its eyes opening.
- **A single tap is for Pip and a double tap hands the clock back**, as on the
  timers. The Start Session button is on the clock view, one double tap away.
  The Marks views keep a single tap as the way home, because they have nothing
  of their own for a tap to do.

Taps fire on the lift everywhere (see Touch), so a drag that begins on the Start
Session button presses nothing.

## End-Session Swipe

An upward swipe that begins near the bottom of the glass raises the end-session
question. It is offered from exactly the screens the glance is offered from — a
running work timer, a running open-ended timer, a running break and a
tap-paused timer — and from the break selector, presets or custom
(`endSwipeFromBreaks()`). On the paused face it used to fall
through to a tap, and a tap on empty space there meant resume: the gesture that
asked to end the session resumed the timer instead. The break selector had no
way to end the session at all: no timer runs on it, so neither this swipe nor
the movement pause's End session was offered, and the only way off it was a
turn off the base. Only the swipe up is armed there - the glance stays a
timer's - and no grabber is drawn, because the Custom pill reaches the row the
bar would take; `/help` teaches it. Cancel, or the pull down, returns to the
selector as it was, custom stepper included. With no timer under it the
question carries no *will be saved* line.

- The two bands are mirror images, each a quarter of the picture deep, and both
  gestures share one set of thresholds: the travel, the sideways drift, and the
  time the pull must complete in. A finger that starts at a rim and slides
  further out over it is never the gesture.
- **The swipe asks; it does not end.** It raises a confirmation reading *End this
  session?* with **Continue** and **End**. A closed session is written to flash
  and cannot be taken back, and no single movement of one finger may do that. The
  gesture's precision is not the safeguard — it only makes reaching the question
  cheap, where the menu costs a long press, a tap on the rim and a press.
- The confirmation is the start confirmation's face: the same layout and the same
  two pill rectangles, so the two bookends of a session are recognised as a pair.
  The answering pill takes the danger fill, the register reserved for a button
  whose consequence has to be read before it is pressed.
- It states what ending would cost, in the row the start confirmation leaves
  empty: the tracked time that would be written to history. That figure is the
  timer's tracked time, never the figure on the timer face — a Pomodoro's face
  counts down, and quoting it would promise to save the minutes remaining rather
  than the minutes worked.
- The timer keeps running behind the question and keeps accruing tracked time,
  exactly as it does behind the clock glance. Declining costs nothing, and the
  seconds spent deciding are worked seconds like any others.
- Only the two pills answer it. A press on empty space does nothing, where a
  press anywhere on the clock glance hands the glass back: the glance has one
  possible outcome and this face has two, one of which writes history. A
  downward swipe from the top band is the one other way back - the pull up,
  undone - and does exactly what **Cancel** does; a grabber at the top of the
  face marks it.
- The question stands until it is answered, like every other prompt on the
  device. A completed Pomodoro, a completed break, a hand-over prompt, or picking
  the cube up takes the glass from it exactly as it would from the timer, and a
  long press abandons it for the menu — which carries **End session** itself.
- Confirming performs the same action the menu's **End session** entry performs,
  not a second way of ending a session: the running timer is closed and written
  to history first, then the session summary (below) and the standby face
  after it, the brightness goes back to its active setting, and a further
  timer needs Start Session again.

## Session Summary

A session the owner ends - from the menu, the swipe up, the sleep hold, or a
`/control` end - closes on a card before the clock: *Session ended*, the
tracked work it held in the title face, *focused*, and *in a 2h 5m session*,
the wall time it stood open. It is the one screen that shows a session as the
thing that adds its timers up, and the one place tracked work and wall time
are read side by side.

- It holds for 15 seconds (`SESSION_SUMMARY_MS`), or until a tap anywhere,
  and then the clock returns. A tap never starts a session from here: it was
  meant to dismiss.
- It is standby in all but its face. No session is open, so setting the cube
  on a side starts nothing, and a remote start is accepted.
- The figure is read from the history - the session's work records, sides 1
  to 4, amendments applied - after the closing timer has been written, so a
  session restored from its checkpoint after a restart is added up whole.
  Breaks are not in it.
- A session the cube closed itself (the inactivity timeout, the battery, an
  unanswered idle guard) goes straight to the clock: nobody is there to read
  a card, and the battery already has its own line on standby.
- Calm ground, no ring: it reports rather than times, and a ring means a
  target or a timer. Under larger text the wall-time line reads *in 2h 5m*
  and the tap line is given up.
- The running faces teach both rim gestures until they have been used. Their
  rows carry **Tap to pause** and **hold for menu**; until the owner has pulled
  down and pushed up twice each, the first row takes turns, four seconds
  apiece, with **Pull down for clock** and **Push up to end**. A third line would
  crowd a face whose subject is the figure in the middle, so the hint borrows a
  row rather than adding one, and stops once it has done its job. It is one of
  the lessons below, so it is not taught again after a restart.

## Lessons on the Glass

A few screens carry a line for a new owner that a practised one does not need.
Each borrows a row the screen already has, says the one thing that screen
leaves unsaid, and retires for good once its lesson has been used twice. (The
settle count's *Tap to cancel* is not one of these: it is always shown. The
*Turn a side down to start* line went with turn to start.)

| Screen | Line | Used when |
| --- | --- | --- |
| A timer lifted | *Set it back to resume*, in place of *Paused* | a lifted timer resumes by being set back |
| Saved, Break over | *Session still open*, taking turns with the second row | a session is ended |
| A running timer | *Pull down for clock*, *Push up to end* | that swipe is used |

While either rim lesson is unlearned, a running timer's bright face also
**bounces once each way** a moment after it arrives - down to show a sliver of
the clock, up to show a sliver of the end question, twice - at most every two
minutes, and never under a finger (`DESIGN.md` 21c). The bounce never commits
and never changes the count. Every face whose rims are armed carries a short
**grabber** bar in each band for good.

- The counts are kept in NVS beside `setupDone`, as `taught`: two bits a
  lesson, saturating at two (`Lesson` in `CoreLogic.h`, host-tested), written
  only when a count moves - at most twelve writes in the cube's life.
- Every cube starts with none learned: a new one, one still in setup, and one
  whose stored settings could not be read and so began first-time setup.
- Under larger text the settle's line and the finished screens' second row are
  the rows given up, as their neighbours already are; the other lines take a
  shorter wording.
- The help page names every line under *Worth knowing*, so an owner who wonders
  where one went can find it.

## Setup Practice

Setup's sixth step runs one real session on the cube and records nothing. It
runs in five beats, each one thing done with the cube: **Start** (Start
session, side 1 down, the settle), **Pause by lifting** (lift and set back),
**Glance** (pull the clock down), **Break** (rest on break, side 5) and
**End** (push up, then End). The glass says what to do next; the page is the
map. Reading and doing are on one surface, the cube, and the phone can be put
down.

- **Offered, not required.** *Skip, I'll learn as I go* sits above the beats
  and finishes setup, as **Finish setup** below them does; Back leaves the
  practice without finishing. All three end it at once.
- **Real states, real thresholds.** The glass leaves the PIN page for the
  clock and runs the ordinary state machine: the settle, the movement pause and
  resume window, the glance, the break selector, the swipe up and the session
  summary, as they will run afterwards. A practice session opens from **Start
  session**, as every session does. The eyebrow under the figure reads
  *Practice N of 5* where it would say *Pomodoro*, *Open timer* or *Break*.
- **The glass gives the instruction.** `practiceCue()` in `CoreTimer.h`,
  host-tested, chooses the line for the beat and the screen: *Press Start
  session* in the clock's streak row, *Turn side 1 down* under *Pick a
  side*, then on the running face *Lift the cube*, *Pull down for clock*,
  *Rest on break* and *Push up to end*, in the row the gesture hints borrow,
  where it replaces the hints and *Tap to pause*. A lifted timer says *Set it
  back to resume* throughout, learned or not. The glance carries *Push up to
  go back*. Larger text has shorter forms (`practiceCueShort()`).
- **Nothing is recorded.** History, the focus-session record and the timer
  checkpoint are not written while the glass is in practice. The end question
  reads *Practice: nothing saved* where it would name the time to be saved.
  The summary card shows the practice's own figure, kept in RAM. A restart
  drops the practice and setup resumes at its PIN page. The page's last line
  says so: *That was practice. Nothing was saved.*
- **The cube moves the page on.** The page polls `POST /setup/practice` twice
  a second, so the map keeps up with the hand; the answer is the beat the cube
  has seen the owner reach (`practiceStageAfter()`, host-tested: forward only,
  and a later beat carries it past anything skipped). Beats are completed by
  the timer establishing, a set-back on the same side, the glance, the break
  selector and the summary.
- **The poll keeps it alive.** A minute without one (`PRACTICE_KEEPALIVE_MS`)
  ends the practice: long enough for a phone that locked its screen while both
  hands were on the cube, short enough that a closed tab does not hold the
  glass. Finishing setup ends it whatever the page did. It starts only from the
  PIN page once calibration is complete, never over the calibration mirror,
  and clears any setup preview still showing.
- **The finish it cannot reach.** A Pomodoro takes its whole length, so once
  the practice is over the page offers *See a Pomodoro finish*, which puts
  Pomodoro complete on the glass for ten seconds (`SCREEN_PREVIEW_MS`). The
  preview is a state of its own (`ScreenPreview`), shown only over the clock
  with no session open; its pills answer nothing, and a tap, a turn or the ten
  seconds give the clock back.
- Lessons count in practice as anywhere else (see *Lessons on the Glass*), so
  most retire after one more real use. A practice seen through counts both rim
  gestures, the glance and the push up to end, as learned: the owner has just
  done each with the glass naming it, and the running face's turns teaching
  them would only repeat that. An owner who skipped keeps the turns.

## On-Device Menu

A long press opens a menu containing:

- End session
- Sleep now
- Screen
- Appearance
- Reminders
- WiFi status
- WiFi password
- Battery status
- Storage
- Device PIN
- About
- Today

These twelve are fixed. New features extend an existing entry or go to the web
app; none adds an entry to the ring (`docs/DESIGN.md` 14a).

End session sits at twelve o'clock and Sleep now one clockwise of it. The hold
that opens the menu can still carry on into sleep (see *Hold to sleep* below);
its timer fills the whole ring from twelve, so it needs no particular entry
there. The two network entries are neighbours, and are written
**WiFi** without a hyphen on the glass only: it is what lets **WiFi password**
fit the name row inside the ring. With nothing running the menu opens on
**Sleep now**; with a session running it opens on **Screen**, so the first stray
press in the middle never arms anything that stops the timer.

Three things are deliberately not on this list, and the reasoning is the same
reasoning that keeps side names and reminder intervals in the browser: the glass
is for what has to be reachable with the cube in your hand, and everything else
is better set where there is room to explain it.

**Regenerating the PIN and setup password** is the browser's, behind the word
REGENERATE typed in full. On the cube it was two presses on a screen anyone
holding it can open, and what those presses did was replace two credentials and
sign every browser out. Nothing is locked out by the move: **Device PIN** is
still on the glass, so the PIN needed to sign in and do it is reachable.

**Factory reset** is the browser's alone, at the foot of the Device page under
*Starting over*. It erases every namespace in NVS - settings, the PIN and setup
password, the focus link and control token, sessions, the checkpoint, the boot
history and the Wi-Fi driver's own records - formats LittleFS, which holds the
history, its marks and watermark and the kept crash log, erases the core dump
and drops the RTC log rings. The firmware's partitions are not touched, so the
cube restarts on the version it was running, into first-time setup with a new
PIN and setup password. Every namespace found, not a list of the known ones:
a list is what goes stale, and the next feature to keep something in NVS would
survive the reset unnoticed.

It is confirmed twice, because unlike deleting history there is no export of the
rest to fall back on. The fold's form needs a ticked acknowledgement and RESET
typed in capitals, both checked on the device. That leads to a *Last check*
page which says what this cube in particular would lose - never exported, or
how many records since the last export - and carries a token that only the
browser which asked can spend, once, within five minutes; any refusal spends
it. Both steps refuse while a session is open, rather than end it: the reset
should never be the thing that closes someone's work. The erase runs from the
loop 750 ms after the last page is sent, as a restart does, with the server
and the radio stopped first so nothing writes into NVS after it is erased.

**Restart** is the browser's, on the Device page: its segment became
**Today**. A restart was always safe - the running timer is closed and written
first - and rare; a readout of the day is something an owner opens daily. The
browser's Restart closes the timer the same way, and the board's RESET key still
restarts a cube that cannot be reached.

**Today** opens on the day. Its value is today's work on the counted sides against
the sum of their targets (*3h 10m of 5h 30m*), and the line under it says how
many are met (*2 of 3 targets met*, or *Target met* / *Target not met yet* with
one side counted). With no side counted it gives the day's work alone and *No
daily targets*; on a rest day, the day's work and *Rest day*; without a set
clock, *Clock not set*. The figures are gathered
when the menu opens, as standby's are, and the met line is left out under
larger text and when the value has taken both rows.

A press in the middle steps through the enabled work sides, one at a time
(`nextTodayPage()`), and the press after the last brings back the day. A side's
page puts the side's name in the name row - the filled segment still says which
entry this is - its work today against its own target in the value row (*1h
20m of 2h*), and *Target met* or *Target not met yet* under it. A side whose
target is switched off is still visited, with its time alone (*1h 20m today*)
and *No daily target* (*Rest day* on one): its work is still the day's. The hint reads *Tap for
each side* on the day, *Tap for next side* on a side, and *Tap for the day* on
the last. It is the one press in the menu that changes nothing: it pages a
readout, so it takes a single tap and is not counted. Selecting another entry,
or opening the menu again, puts Today back on the day, so the entry always
opens on the question its name asks. It answers the question the day's line
raises - *2 of 3 targets met*, but which? - without a trip to the browser. Its icon is the standby rim
in miniature - a thin ring with its first quarter thickened - and does not move
with the day.

**Sync time now** is the browser's, on the Device page. It only ever worked with
Wi-Fi up, which is exactly when the browser is reachable — so on the cube it was
a control that could not help when it was needed and was redundant when it
could.

The twelve entries are segments of the outer band, in the order above,
running clockwise from twelve. Each carries an icon; the selected one is filled,
swapping the ground and its ink. Tapping a segment selects it, and its name and
current value appear in the middle of the glass — so a value is read by
selecting, not by pressing. Pressing the middle acts on the selection. Only
entries that perform an action take a press; a readout is not something to
press.

The band replaced two chevrons that stepped one entry at a time. Every entry is
now one tap away rather than up to six, the count is visible instead of implied,
and the ring occupies the annulus a running timer's progress ring does, so the
cube keeps one boundary between its rim and its card. A tap on the segment
already selected does nothing: the middle is the press, and a rim that acted as
well would put the two irreversible entries one stray touch from arming.

Each entry's touch area is not only the segment it is drawn as. It is a wedge
in line with that segment, reaching a whole band's depth further in, so the ring
that is touched is twice as deep as the ring that is painted; the middle begins
where those wedges stop. A finger aiming at an entry and falling short therefore
selects that entry, rather than landing on the middle and pressing whatever was
already chosen.

That asymmetry is deliberate. Selecting the wrong entry costs one more tap and
changes nothing; acting on the wrong one may have stepped the brightness,
flipped the appearance, or armed something. So the two ways of missing are not
treated alike: a near miss inwards selects, a near miss past the middle moves
the selection, and neither can change a setting the owner did not choose.
Reaching the middle from a segment takes a deliberate move inwards of about
3 mm, and the middle it reaches is still 144 px across on a 240 px screen.

This replaced a dead ring between the band and the middle, which protected
against the same error by throwing the tap away — the wedges absorb it and do
the right thing with it instead. Nothing on the glass marks where a wedge ends
and the middle begins, and nothing needs to: both answers are harmless.

**Screen** cycles the three named screen-and-battery choices — *Longest
battery*, *Balanced*, *Brightest* — and its line prints the
name the browser uses for the same group, with the active level beside it. It
sets all three brightness levels, both dim delays and the off delay, because those are the
values that only make sense set together, and stepping one of them alone by an
amount no named choice uses would leave the browser reading *Custom* after every
press. Deep sleep is not in the cycle: that one takes the cube off the network,
so it stays an opt-in made deliberately. An unmatched configuration starts the
cycle at its first entry.

**Appearance** sits beside **Screen** because it answers the same question:
how the glass should look in the room it is standing in. Its line prints the
appearance the cube is currently in — a sun and **Light**, or a moon and
**Dark** — not the one a press would move it to, since every other entry here
prints a state and one printing its opposite would read as a label. Under
Follow the time the word is **By time**, beside the mark of the appearance the
hour has put it in. A press moves Light to Dark, Dark to Follow the time and
Follow the time to Light, and the repaint that press already asks for arrives
in the new appearance. The mark is the value and not the control: when a message stands in
that row instead, it stands there alone.

Ending a session is irreversible from this screen, so it arms on the first
press and acts on the second, as the offline switch does; the line
under the label says so while it is armed, its own segment takes the danger fill
while it stands, and selecting another entry or leaving the menu disarms. While
a session is running the menu opens with the selection one entry past **End
session**, because the press target sits in the middle of the glass, exactly
where the running-timer screen has been teaching the owner that a tap is safe.

**Sleep now** arms the same way, for a different reason: it is not
irreversible, but asleep the cube is dark and off the network until someone
taps the glass, and with nothing running the menu opens on it, so the press
that follows the long press would otherwise put the cube to sleep. Its hint
reads *Tap twice to sleep*, then *Tap again to sleep*. A first press that could
only be refused - sleep off in Settings, a session open - says why at once
rather than arming. Hold to sleep is unchanged: the hold and its three-second
ring are already the confirmation.

Opening the menu never changes the screen it was opened from, and closing it
never presses anything inside it. Both follow from taps being delivered on the
lift (see Touch): a hold produces only its long press. Before that change,
holding the words *Hold to exit* - which sit inside the middle's press zone -
pressed the selected entry first: it stepped the brightness, flipped the
appearance, or, with End session armed, ended the session.

Moving the cube does not close the menu. Every other face over a running timer
collapses when the cube is lifted, because the lift is an answer to the timer;
the menu is not about the timer, and an owner reading the address or stepping
the brightness with the cube in hand lost it to the first movement. The timer
still pauses - movement never counts - but behind the menu
(`motionKeepsMenu()`), and closing the menu lands on the paused face, where
setting the cube down resumes it. The one exception is a turn-started session
that never established, which the lift closes outright.

The middle also holds a **Close** pill at its top, above the entry's name
(y 45), which leaves the menu the way the hold does; it is the way out for
anyone who cannot hold 700 ms within 20 px (A5). A drawn control inside the middle keeps its own rectangle, with no
slop. The menu timeout is batch E's.

An entry that acts says so in a muted line under its value - *Tap to change*,
*Tap twice to sleep*, *Tap twice to end*, *Tap again to end* once armed - and a
readout carries no such line. Nothing on the glass said the middle was a button.

Two entries count their taps before acting: **WiFi status** and **About**. A
press there is held until 400 ms pass with no further tap
(`MENU_TAP_RUN_MS`), and the whole run is answered at once
(`menuTapAction()`), so a third tap is never preceded by what the first two
would have done alone. Everywhere else a press acts on its lift.

**WiFi status** is an action as well as the place the owner reads the cube's
address. Turning offline mode on takes two presses, the first arming it
(*Tap twice: offline*, then *Tap again: offline*), because setup sends owners
here to read the address and one press must not switch the radio off. Turning
it back on is one press. The value reads *Radio off*, the address, or - offline
- why (*Network not found*, *Password refused*, *Network lost*, *Not connected*)
with the MAC address, without separators, on the second row. While the cube is
backing off from a lost network it reads *Retrying every 15m* over the MAC, and
the press becomes *Tap to try now* instead, which retries at once and raises
the setup network for a fresh ten-minute window.

Three quick taps on **WiFi status** raise the setup network on its own, from
any state the radio is in - offline mode, a recovery window, back-off, or
joined to a network, which it leaves. The station stops trying the saved
networks, so the one radio stays on the setup network's channel; an attempt in
an ordinary recovery window takes it away every half minute to scan and to the
router's channel, and a phone looking for the setup network may never catch
it. The entry reads *Setup network only* (*Setup only* under larger text) above
the network's name, the standby face reads *Setup network on* (*Setup network*)
in the streak's row, and the press becomes *Tap to try now*, which ends it and
tries the saved networks with the setup network beside them as usual. It lasts
the recovery window, renewed while a phone is joined; ends when a network saved
from its pages is joined; and refuses (*Busy, try again*) while a network typed
in the browser is being tried. It is the way back in for an owner whose saved
network has stopped answering, so it depends on nothing that network does.

Offline, the reason separates a refusal from a handshake that never finished.
*Password refused* is AUTH_FAIL: the network said no. *Password or signal* is
a handshake timeout, which a wrong WPA2 passphrase usually produces and a weak
signal produces too - so an owner whose password is right is not sent to
retype it. The Device page and the setup check say the same, at more length
(`disconnectCause()`).

**About** shows the firmware version. One tap shows a code for the installer
site's help (`POMO_HELP_URL`), drawn over the whole menu until the next tap: it
is the help an owner can still reach when the cube cannot be reached. Two quick
taps restart the cube, closing a running timer properly first, as the
browser's restart does; the glass reads *Restarting* for 750 ms before it goes.
The hint offers the code and not the restart, which Help and the installer
site's help describe.

Under the address, a fixed muted line reads *Can't open? See Help*, pointing to
Help's answer for networks that keep their devices apart (client isolation).
It is a fixed line and not a detector, by the owner's decision (D6): the cube
cannot tell from the inside whether a laptop can reach it, and a guess on the
glass would be wrong in both directions. It shows only while the entry shows an
address, which is one row and leaves the row beneath free.

**WiFi password** and **Device PIN** show their values as soon as the ring
reaches them; there is no tap to reveal them. The menu closes after a minute
without a touch, back to the screen it opened over (`menuTimeoutAction()`), so
a cube walked away from does not keep a credential on the glass.

**Device PIN** also takes a press: one tap shows a code for the web app's
address (`webAppUrl()`, `http://` and the station address), drawn over the
whole menu the way About's is, with *PIN* and the PIN under it, until the next
tap. The entry shows the PIN as its value and *Tap for QR code* as its hint. The address and the PIN are the two
things the sign-in page needs, so they share an entry; the code carries the
address and never the PIN, because an address in a phone's history is harmless
and a PIN in it is not. The hint stands whatever the radio is doing, so the
owner learns the press is there; in offline mode, or with the setup network
alone, a press puts *Not on a network* in the hint's place, under the PIN
rather than over it (in the value row under larger text, which gives the hint
row up), since a code for an address
the phone cannot reach would open nothing. The code is a single tap, not a counted run, because
it is not a second meaning of a press that already does something. WiFi
status was the other candidate, and was passed over for that reason: a press
there already arms offline mode or retries.

### Hold to sleep

The long press that opens the menu can carry on into sleep. Kept still past
0.8 s more (`SLEEP_HOLD_GRACE_MS`, 1.5 s from first touch), the menu becomes the
**sleep hold** state: every segment drops its icon and returns to the track, and
the ring fills clockwise from the segment at twelve over three seconds
(`SLEEP_HOLD_SWEEP_MS`), with *Sleep now*, the seconds left and *Let go to
cancel* in the middle.

- **Let go before the ring is full**, slide the finger past the touch slop, or
  turn the cube so the panel rotates under it, and the glass goes back to the
  menu exactly as it was. Nothing has changed. A hold that has once stopped
  counting never starts again; a new hold in the menu closes it as usual.
- **Let go once it is full** and the cube sleeps. It sleeps on the lift, not when
  the ring fills, because a finger on the glass holds the touch INT line low and
  `enterDeepSleep()` refuses to arm the wake source while it is. The cube waits
  `SLEEP_HOLD_SETTLE_MS` after the lift, without blocking, then takes the same
  path as **Sleep now**, with the same refusals.
- **A running session is ended first.** This is a third way to end a session,
  beside **End session** and the swipe up, and it performs the same action: the
  timer is closed and written to history as ended by the owner. The face says
  *Ends the session* in the danger colour for the whole sweep, so the cost is on
  the glass for as long as it can still be declined; the 1.5 s hold and the
  three-second timer together are the confirmation **End session** asks two taps
  for. Letting go early leaves the session running, untouched.
- **Sleep turned off in Settings** stops it before the timer is shown: past the
  grace the selection moves to **Sleep now** and its line reads *Sleep disabled
  in settings*. A countdown that ended in a refusal would be a promise broken.
- If the wake source will not arm at the last moment the menu comes back on
  **Sleep now** with *Touch wake unavailable*, over the standby face if a
  session was just closed.

### Glass down to sleep

Resting the cube on its glass is the one pose in which nobody can be reading
the screen, and the most natural way to tell a cube it is done with: turn it
over. Once the rest has settled (the owner's orientation settle) and held for
3 s more (`GLASS_DOWN_SLEEP_MS`), the cube acts on it through `glassDownStep()`
in `CoreLogic.h`, under host test:

- **No session open:** the cube sleeps, by the same path and with the same
  refusals as **Sleep now**. An open menu is closed first. With **Deep sleep
  when idle** off, the glass goes dark (screen off) instead and the cube stays
  on the network; if the wake source will not arm - a glass lying on something
  conductive can hold the touch line low - it stays at screen off rather than
  sleep, the documented fallback.
- **A session open:** the cube never sleeps with a session open, so the rest
  only darkens the glass. The timer is already paused, because side 6 matches
  no side, and it is held behind the dark glass; lifting the cube wakes it as
  it wakes any screen off. If the held session closes on its inactivity
  timeout while the cube still lies on its glass, the same rest goes on to
  sleep.
- **Each step is taken once per rest.** A refused sleep is not asked again
  until the cube has left the glass, and a glass woken by a touch or a remote
  command is not darkened again under the owner.
- **Waited out, not refused:** setup, calibration, the sleep hold, a reminder
  and the idle-guard question. The rest acts once they have gone.
- The glass is read as the calibrated base's opposite (`restsOnGlass()`), so
  it follows whichever Z sign calibration measured for side 5.

## Power Behaviour

- Never sleep while a timer is active. Sleep is the measure that ends the
  session's visibility altogether, and a cube that goes dark mid-Pomodoro has
  stopped doing the one thing it was set going to do. The one route from a
  running timer to sleep is the owner's own hold to sleep, which ends the
  session first (see *Hold to sleep*); the cube never sleeps with a timer still
  open. Laying the cube on its glass with a session open darkens the glass and
  no more (see *Glass down to sleep*).
- **Dim** while a timer is active, though (on battery; on external power a
  running timer stays bright, see *On external power*). After 60 seconds untouched, fall to
  the timer level: 30/255 on Balanced, about 12%, which the owner's bench read
  at a glance across a desk (`HARDWARE_TEST_PLAN.md` 5.8). It is set by
  legibility, not by what draws least. A 25-minute Pomodoro is 24 minutes of a
  screen nobody is looking at, and on a 1000 mAh cell the backlight held at
  reading brightness for all of it is runtime spent on nothing.
- At or below 3.45 V, not charging, for a full minute, the cube ends the open
  session (as `interrupted`) and the standby clock says *Session closed:
  battery* until it goes on charge. At that reading **Start session** is
  replaced by *Charge to start* and turning the cube starts nothing. The gauge's
  stuck-run reseed takes the highest sample refused during the run, so a run
  under sustained radio load does not reseed at a loaded value (item 13).
- Any touch restores full brightness immediately, and so does anything the cube
  raises to be seen: a reminder, a completion, the glance, the end-session
  question, the menu. A screen that interrupted the owner may never arrive
  already dimmed.
- **A code on the glass is at full backlight** - About's, Device PIN's and the
  hand-over on the first standby - above the owner's active level and the
  night scale, because a phone's camera needs the contrast an eye does not
  (`codeBacklight()`). Only while the screen is in its full phase: once it
  dims, the code is not being scanned and the screen's own levels stand.
- **A dimmed running timer keeps its full face** (`DESIGN.md` 10a): only the
  backlight changes, so the timer can be read continually. The dim is a phase
  of the running timer, not a state, and leaving the Timing context in any way
  - a pause, a finish, the menu - ends it. A touch on it **only wakes it**, as
  on dim standby: the whole finger is spent on the wake, so a tap never pauses
  a timer the owner could barely read.
- Hold each screen lit for as long as what it is for deserves, not for one
  shared delay. With the Balanced defaults:

  | Screen | Full | Dim | Off |
  | --- | --- | --- | --- |
  | Clock standby, no timer | 2 minutes | the standby level (~1%) | after 10 minutes |
  | Running timer | 60 seconds | the timer level (~12%) | never |
  | Paused timer, by tap or lift | 2 minutes | the timer level, on its own face | after 10 minutes |
  | Unanswered finish, timer ended, break selector | 5 minutes | the timer level | after 30 minutes |
  | Glance or end question over a paused timer | until off | — | after 10 minutes |
  | Reminder, idle-guard prompt, menu, setup, calibration | always | — | — |

  The idle clock is the one that matters most: it used to hold full brightness
  for fifteen minutes and then sit at the standby level for as long as the
  battery lasted, because deep sleep — the only dark there was — was opt-in.
- **Screen off** is the backlight at zero, with the panel left running (its
  own sleep turned the blacks red on waking; `docs/HARDWARE_NOTES.md`) and
  the cube awake: on the network, its web app reachable, and listening. It
  stands in front of the screen that went dark, and a wake brings that screen
  back. It is the short off, before deep sleep's long one: it never leaves the
  loop, so the web app stays reachable and a wake costs no restart.
- Wake from dim standby or screen off on a touch, on the cube being picked up
  (movement that lasts a quarter of a second, so a knock on the desk does not
  count), on a settled turn to another side, on a remote command, or when the
  browser opens calibration. The touch that wakes the glass does nothing else.
  A turn from a dark standby clock onto an activity starts it, exactly as from
  the lit clock.
- **Travel quiet.** A cube carried in a bag is handled for the length of a
  journey, and every rule that reads movement as a hand would read the bag as
  one over and over. So once the cube has moved for more than a minute with no
  session open - pauses under fifteen seconds do not break the minute, which is
  the difference between a walk and fidgeting at one desk - it is travelling:
  a lit idle clock goes dark at once, movement and a settled side do not wake
  it, and the move-and-set-down network retry waits.
  Only a minute of rest ends it, so a stop on the way is still the journey.
  Afterwards the side it rests on does not wake the glass. A touch is still a person and wakes it
  throughout. It is a condition on those rules (`travelStep()` in
  `CoreLogic.h`, under host test), not a state, and is on by default - it only
  darkens a screen nobody is reading - with **Stay dark while carried** in
  Settings to switch it off. Opening a session ends it; with a session open the
  session's own movement rules apply.
- A paused timer and a finish dim where they stand rather than falling to dim
  standby, which draws the clock: the face owed an answer stays the face on the
  glass. Handling a paused cube keeps it lit.
- A dark glass stays dark through what happens behind it with nobody there: a
  held session closing on its inactivity timeout becomes what the wake brings
  back, not a reason to light up. The one exception is a reminder outside a
  session, which the owner asked for, inside hours they chose, precisely to
  reach them when they are not looking: it lights the glass for its display time
  and gives it back.
- An unanswered finish keeps its once-a-minute bell, but between rings it rests
  at the dim level once it has waited five minutes. In quiet hours it holds the
  dim level from the end of its opening pulses, with no bell. Its floors are the
  product's: the owner's delays can lengthen them, never shorten them.
- Measure every delay from the moment a screen the owner has to answer appears —
  a completed Pomodoro, a finished break, the break selector, the hand-over
  prompt — not from the last touch. A 25-minute timer otherwise reaches its
  completion screen already past the threshold and dims it away unseen.
- Make active brightness, timer brightness, standby brightness, time before the
  timer dims, time before dimming, time before the screen switches off and time
  before deep sleep configurable — but do not ask for all seven as numbers.
  They are spent together, and an owner given seven ranges has been given a
  puzzle rather than a setting. Offer them as three named choices, and keep
  every number reachable one disclosure below (DESIGN.md 14b). Zero switches
  the screen-off delay off.
- No dim may be brighter than the level it dims from. Someone who has set the
  cube to 10 has already said what their room needs, and a standby of 50 would
  raise the backlight at the moment it was supposed to settle — the ranges
  permit that pair, so the clamp has to refuse it.
- Keep the radio asleep between beacons whenever the cube is simply associated
  and serving its own site. Continuous receive costs more than everything else
  in the cube together, and it buys only a fraction of a second of latency on
  pages nobody is waiting on. Provisioning is the exception: a phone being set
  up feels every pause, so the setup access point stays at full attention.
- Offer a light or dark appearance, or one that follows the time of day,
  settable both on the cube and in the browser, applying to the cube's
  screens and the web app alike. Dark is the default.
- **Follow the time** (1.9) is light from one hour and dark from another, the
  owner's two times under Appearance (07:00 and 19:00 on a new cube); either
  stretch may cross midnight, and the same time twice is dark all day. With no
  clock it is dark, the appearance the cube waits in until the time is known
  (`appearanceDarkAt()` in CoreLogic.h). The palette follows the hour on every
  pass, so the swap goes out under the ground dip like any change of paper and
  ink, and the web app follows the cube: each page arrives in the appearance
  the glass is in at that moment.
- **Dimmer at night** (1.9, off on a new cube). The board has no light sensor
  (`docs/HARDWARE_NOTES.md`), so it is a schedule: between two times (22:00
  and 07:00 on a new cube) every backlight level the cube sets is scaled to a
  quarter, half or three quarters - the timer's, standby's, a dim glass's and
  a finish's flashes alike, so a finish rises to a softer peak and keeps its
  rhythm. A level never scales below 3 of 255 (`NIGHT_LEVEL_FLOOR`) or above
  itself, and a dark backlight stays dark. Without a clock nothing is scaled:
  a cube that has lost its time keeps its daytime levels rather than guessing
  at the dark (`nightScaledLevel()` in CoreLogic.h).
- Present it with the sun and moon the rest of the world already uses for this
  setting, on both surfaces, and always beside the word rather than instead of
  it. The convention is worth borrowing; it is not worth losing a plain
  statement of what the cube is currently doing to borrow it.
- The setting moves the calm screens only. A running, paused or just-completed
  timer is already dark and is identical in both appearances, as are the four
  side colours, the break presets and any button in the warning register — an
  owner must not have to re-learn the screen they look at most, or re-learn
  which colour their side is, to change the ground the rest sits on.
- **Deep sleep is on by default for a new cube**, after the Balanced hour
  idle with no session open. Touch wake through CST816S INT on GPIO5, with the
  touch controller left powered, has passed on the owner's board
  (`HARDWARE_TEST_PLAN.md` 5.7, owner-reported, 28 December 2026).
- Allow automatic deep sleep to be disabled.
- Never deep sleep on external power (see *On external power*).
- Wake from deep sleep only through a touchscreen event.
- Keep the fallback documented. If INT is already low or the wake source is
  refused, stay at screen off rather than sleep; and the owner guide names
  RESET as the way back from a cube a tap does not wake.
- Read and display battery voltage using the board's battery ADC circuit and official conversion formula. Lead with the charge estimate wherever it is shown, and quote the same estimate on the glass and in the browser.
- Never measure a discharge slope on the displayed whole percentage: it cannot see a drain slower than its own step. Learned battery state is kept apart from the settings, under its own version, and validated on load.
- Report charging only while the cell is actually being charged: detect both the start of a charge and its end, so unplugging is noticed within a minute or two and the low-battery warning and automatic close are never held off by a charge that has finished.
- Never let the displayed percentage rise while discharging, except while the gauge is still settling after boot, so a first reading taken under load is not defended.
- Run the CPU at its lower clock whenever nobody is touching the cube or using the web app, and at its full clock while they are — on battery. On external power see below.

### On external power

> **Status: in firmware, except where noted.** `powerProfileFor()` and every
> row below are in, but for three that wait on the bench: the 40 mV plug-in
> step (so the three-minute rise is still the only start edge), 240 MHz (so the
> CPU is held at 160 MHz on power and never higher), and housekeeping, where
> nothing in the firmware is deferred for power today and so nothing is
> brought forward. The row stands for any job that comes to wait for it.

While the cube runs from USB the battery is not paying for anything, so the
cube spends more: Pip moves more smoothly and the whole cube answers faster.

- **What counts as external power.** The board has no charge-status line and
  no VBUS sense, and its native USB pins are not wired (`docs/HARDWARE_NOTES.md`),
  so external power is inferred, as charging already is: the cube is on external
  power while it is charging, or while a finished charge is held at 4.1 V or
  above on the cable. A step rise of 40 mV or more held for 10 seconds also
  counts as power arriving, once the bench has confirmed that a charger puts
  such a step in the reading (`HARDWARE_TEST_PLAN.md`); until then the existing
  three-minute rise is the only start edge.
- **Every boost ends the moment external power ends.** The unplug edge is the
  existing 30 mV fall, so a wrong inference costs at most the minutes before
  that edge, never a day. The decision is one pure function
  (`powerProfileFor()` in `CoreLogic.h`), under host test, so that no path can
  keep a boost on battery.
- **What changes**, with **When plugged in** set to **Livelier**, the default:

  | | On battery | On external power |
  | --- | --- | --- |
  | Pip's frames while moving | at most one every 33 ms | at most one every 20 ms |
  | Pip at rest | breath, blinks and gaze steps | the same, plus tiny resting eye movements |
  | CPU | 80 MHz idle, 160 MHz when touched or serving | 160 MHz held; 240 MHz once a charge has finished, only after the bench's temperature check |
  | Main loop pause | 10 ms | 2 ms |
  | Wi-Fi | dozes between beacons | listens continuously |
  | Dashboard live poll | every 5 s | every 2 s |
  | Running timer | dims to the timer level after 60 s | stays at its active brightness |
  | Deep sleep | after the idle hour, if on, or face down | never: the cube stays on the network, and face down only darkens the glass; the menu's *Sleep* still sleeps |
  | Screen off | after the screen's delay | unchanged, so a dark room stays dark; Pip sleeps behind it |
  | Housekeeping | waits | history tidy, time resync and log flush run now |

- **Heat is the limit, not current.** The cube is a closed box and the charger
  delivers up to 1 A into the cell while charging. The CPU stays at 160 MHz
  while a charge is in progress, and 240 MHz is allowed only once the charge has
  finished and a bench measurement has shown the case stays comfortable.
- **Same as on battery** turns every row above off.
- The Device page says *On USB power* while external power is inferred, and the
  inference's limits are stated beside it, as the charging card already does.
- Pip plays the *Plugged in* cameo when external power arrives, if the glass is
  lit.

## Timekeeping

- Test the credentials the owner enters during setup, before walking them any
  further, and name the failure: a network that never answered, a password the
  network refused, or no verdict in time. Setup may not assert a connection it
  has not attempted. The cube joins only 2.4 GHz networks, and the step that
  fails says so.
- Return to the setup access point once the trial has a verdict, so the rest of
  first-time setup runs exactly as it did before.
- Synchronise time through Wi-Fi/NTP.
- Support a configurable time zone, including daylight-saving behaviour.
  Install it at boot, so a cube restarted offline keeps local time. First-time
  setup preselects the browser's own zone. The table lives in `CoreLogic.h`
  under host test, which holds each entry to the rules its label claims.
- Write times and dates the owner's way. A 24-hour or 12-hour clock and a
  day-month or month-day date order are settings, defaulting to 24-hour and
  day-month, and every surface follows them: the glass, every page, the Help
  figures and the CSV's two local-time columns. The JSON export, the CSV's
  timestamps and offsets, the daily summary's dates and the `/live.json`
  clock keep one fixed form, because scripts read them. One formatter for a
  time and one for a date, in `CoreLogic.h`, serve every surface.
- A week starts on Monday or Sunday, a setting defaulting to Monday. It sets
  the weekly chart's buckets, the dashboard's "This week" and the daily
  summary's `week_start` column. The streak row's "of last 7 days" is a window
  ending today rather than a calendar week, so it has no start to move.
- Without NTP, any browser that opens a page offers its clock. A later browser
  may correct a clock only browsers have set, when it differs by two minutes or
  more; a clock a time server has answered for is never moved by a browser.
  This holds on the setup network as on the owner's own: the sign-in page
  carries the offer and `/clock` asks for no session, so a phone joined to
  `POMO-CUBE-XXXX` after a flat battery sets the clock without the PIN.
  `scripts/check_web_shell.py` holds both in CI.
- Anything still open when the clock arrives - a timer, the session, an
  overtime count, the idle guard's "last seen" - has its start worked out from
  the uptime counter; one read off a clock that is then stepped moves with the
  step. Records already written are not changed.
- Retain the last synchronised time while offline and across deep-sleep wake-ups where the hardware permits.
- If time is invalid after complete battery loss, show that synchronisation is required rather than writing incorrect timestamps.

## Local Configuration Website

The ESP32 should host a responsive, entirely local webpage with no CDN dependencies.

- First setup creates a Wi-Fi access point and captive configuration page.
- First-time setup runs as five steps, numbered *Step 1 of 5* to *Step 5 of
  5*, and the README's table uses the same numbers: the network, time zone and
  how the clock is written; how the cube works; the four work sides;
  orientation calibration; and a practice session. There is no welcome step:
  the sign-in page a cube not yet set up serves is the welcome - the animated
  cube, *Let's set up your cube*, how long it takes - and its button reads
  *Begin setup*, so the first step after it asks something. Each step asks one
  thing; the practice asks for nothing and can be skipped. The practice is the
  last step: its **Finish setup** and its skip both finish setup, so there is
  no separate finishing page to read before *Setup saved*. That page gives the
  cube's `.local` address on a card of its own, the IP fallback, the PIN, and
  the recovery note about the setup network coming back, and says the glass
  shows a code for the dashboard too.
- The hand-over: once setup is complete and the cube is on home Wi-Fi, the
  clock standby shows the web app's code - the menu's Device PIN face, the
  address by number with the PIN under it - until the dashboard has been
  opened over home Wi-Fi. A request on the setup network does not count. That
  first opening is stored (`dashSeen`, beside `focusUsed`, cleared with a new
  cube); a tap on the code puts it away until the next restart. Only the clock
  itself wears it: the views, the glance and the dim face keep their own.
- Step 1's time zone, clock, date order and week start sit in one *Time and
  date* card, closed by default, that names each setting in words with an
  example (*Clock: 24-hour (13:05)*), so an owner can check them without
  decoding a terse summary. A custom time zone opens it.
- Step 1 preselects the time zone, the 12- or 24-hour clock, the date order and
  the week start from the browser, and the card says so. It suggests
  only while they are still the factory's, so an owner who comes back to the
  step keeps what they chose.
- Step 2, *How the cube works*, asks in this order: *Count down in Pomodoros, or count up
  until you stop?* (applied to all four sides, each still switchable on its
  own); *Keep the timer readable across the room?* (the running-timer level:
  yes is full brightness, no lets it dim); *Screen and battery*, each choice
  described by what the glass looks like before what it costs; and the
  reminders. The first is unanswered on the factory sides, which mix the two
  kinds, so it is asked rather than defaulted; a third answer, *Some of each*,
  leaves the sides to their own switches. It comes before the sides so the side
  cards already show the answer, and an owner who bills by the hour meets the
  word Pomodoro only if they choose it.
- Step 2 stays one step although it asks four things. They are one question -
  how the cube should behave while you work - each answered with a glance at a
  row that is right for most people, and none depends on the sides. Split up,
  setup would be eight steps, on a phone that can drop off the setup network
  between any two of them and has to rejoin to carry on. The sides keep a step
  of their own because they are the owner's activities rather than the cube's
  habits.
- Step 3 offers *Start from a template*: five personas (`SIDE_PERSONAS` in
  `CoreLogic.h`), each four sides that mix the two kinds: a Pomodoro where
  the work is best boxed in, a count-up timer where it runs as long as it
  takes or is billed by the hour (so the freelancer's client work counts up,
  in keeping with the step 2 note above). Choosing one fills the names and
  sets each side's Pomodoro switch; minutes, colours and targets are left
  alone, and side 5 is the break for every persona. With script the cards fill
  in place; without it the button reloads step 3 with `persona=N` and the cards
  are drawn from it. Nothing is saved until the sides form is, and which persona
  was chosen is not stored.
- Keep first-time orientation calibration exclusively in the web setup flow;
  the round display shows connection details and otherwise follows the
  browser rather than running a setup of its own.
- While steps 2 and 3 are being answered, the glass previews the choice: step
  2's timing question runs side 1 counting down or up as a row is picked, and
  step 3 runs whichever side's card is being edited, in that side's colour and
  with the name as typed. The page posts `/setup/preview` (fire and forget,
  bounded and escaped like the real save, refused once setup is finished);
  nothing is stored. The preview runs at the browser figure's speed (a
  countdown fills in ten seconds, a count-up gains a minute every four),
  reads *Preview* under the kind, and stays while the browser is on the step
  that sent it. Leaving the step, a tap on the glass, or five minutes without
  a change (`SETUP_PREVIEW_MS`, the ceiling for a page left open with nobody
  at it) gives the glass back to the PIN page. It used to go back after 30
  seconds, which read as the cube forgetting the choice while the owner was
  still making it.
- Switching a reminder on in step 2 pulses that reminder once on the glass
  (`/setup/preview` with `reminder=0..2`, a quarter second after the last
  switch, never for switching one off): the notice's own face, one
  `LIFE_PULSE_MS` up and back, then whatever was on the glass before. Nothing
  is stored and the reminder schedule does not move.
- Once a browser is signed in, the PIN page names the browser's step - *Step
  N of 5*, the step's name and a line under it (`setupStepTitle()` and
  `setupStepLine()` in `CoreLayout.h`) - above the PIN, which keeps its rows.
  While the network step tries the password the step reads *Trying your
  Wi-Fi* over the network's name, and *Wi-Fi joined* once it has passed, so
  the cube is visibly doing what the phone is waiting on.
- Step 5 is a practice session (see *Setup Practice* below), offered with a
  visible skip above it, and finishes setup.
- The on-device setup pages follow the browser, not the radio. The network page
  keeps the setup network name and password on the glass until a browser has
  been shown the PIN prompt, and hands over to the PIN page at that moment. A
  station associating is acknowledged on the network page itself, alongside the
  password and with the setup address, rather than by advancing off it.
- Allow connection to the user's normal Wi-Fi and up to three more networks
  (a hotspot, another office, somewhere worked now and then). Every attempt
  tries each saved network in turn for up to fifteen seconds - less once it has
  refused or is not found - so four networks cost a minute at most. The network
  joined last is tried first, so a cube carried between two places spends its
  first stage on the one it most likely sits beside; Device offers "Always try
  network 1 first" instead. The order and the stage timings live in
  `CoreLogic.h` under host test.
- When the setup network comes up because every saved network answered "not
  found" - the cube has been carried somewhere none of them reaches - the glass
  says *No known network here* in the standby face's streak row, and the menu's
  Wi-Fi status entry says *No known network* above the setup network's name. A
  refusal or a silence does not count: the network may be there with a new
  password. Both lines go when a network is joined or the window closes.
- While a phone or laptop is joined to the setup network during a recovery
  window, the station stops trying the saved networks and starts again the
  pass it leaves (`homeRetryAllowed()`). Someone on the setup network is almost
  always repairing the cube, and every attempt pulls the radio, and with it
  the setup network, off its channel under them. A network that fails its try
  from the setup network's pages leaves the station held, so the phone can try
  another; one that passes ends the hold.
- A network changed on the Device page is joined before it is saved. The old
  one stays saved, and is rejoined, unless the new one connects; Device says
  why it did not. Several changed in one save are tried one after another.
- Each cube has its own setup network, `POMO-CUBE-XXXX`, from the last two
  bytes of the station MAC. Every cube answers at `pomocube.local` (mDNS and
  DHCP), by the owner's choice, so two cubes on one network contend for it;
  the IP shown on Setup saved and Device reaches either.
- Setup saved names the cube's address, the IP it was given when its password
  was tried, and the PIN, and warns that the browser will ask for it again.
- Device shows the MAC address, and offline, why the cube is not connected.
- Keep the dashboard accessible on the normal network.
- Retain fallback setup access-point mode, bounded. When the home network is
  lost the setup network comes up for ten minutes, renewed while a phone is
  joined to it. Once the window passes with nobody joined, the radio goes off
  and the station is tried for 45 seconds every fifteen minutes - and at once,
  no more than once a minute, when the cube is moved and then set down, so a
  cube carried to another desk looks for its network there. A cube that has
  been travelling (Power Behaviour, travel quiet) is not set down until it has
  rested a minute, so a commute does not cycle the radio at every stop. The menu's Wi-Fi
  entry can start a fresh window at any time. The window and back-off
  timings live in `CoreLogic.h` under host test.
- Offline mode, switched from the device menu: the radio is off and the web app
  unreachable until it is switched back. It applies whenever setup is
  finished, including on a cube with no saved network; first-time setup itself
  cannot be interrupted, since the menu is not reachable until it is done.
- Generate a unique device PIN during first setup.
- Display the PIN on the device.
- Require the PIN to access configuration and history.
- Use authenticated browser sessions: up to four, the fifth evicting the
  oldest, with a 30-day cookie. They persist across restarts in their own NVS
  namespace, outside the settings schema, stored only as SHA-256 hashes of the
  token salted with the device PIN - so the flash holds nothing a browser could
  present, and a new PIN retires every stored session. A session is refused on
  the device after 30 days; one issued before the clock was set, or dated
  ahead of a clock stepped backwards, is re-dated from the clock rather than
  kept for ever or expired. A sign-in takes a free slot before replacing the
  oldest. The table carries a tag of the PIN it was written under, so a table
  left by a factory reset claims no browser.
- Slow PIN guessing: three wrong PINs are free, then each waits twice as long
  as the last, from two seconds to five minutes, during which no PIN is checked
  at all. A right PIN, or a day without a wrong one, clears the count.
- List the signed-in browsers on the Device page (browser and system, when
  signed in, when last seen since a restart), with a sign-out for each other
  browser.
- Use a generated WPA2 password for setup AP mode.
- Allow PIN and setup credentials to be regenerated from the dashboard only,
  behind the word REGENERATE typed in full, and the PIN alone behind NEW PIN,
  which keeps the setup password and both tokens. The page states that every
  browser will be signed out, and the page that signs the owner out says where
  the new PIN can be read.
- **Automation**, on the Device page. An optional `http://` webhook receives a
  JSON POST (phase, activity, seconds, target) on each change of timer phase,
  sent from a background task with short timeouts so a dead address never
  stalls the loop. The cube remembers the last phase that was *delivered* (a
  2xx answer) and posts the current phase until it is: at once when it
  changes, every 30 seconds while it fails, after Wi-Fi returns and after a
  restart. The Device page shows the last attempt and its result, with a Send
  now button. The address stays `http://`: a TLS connection needs two
  contiguous blocks of about 16.7 KB of internal heap while pages may be
  streaming, and until a board measurement shows that fits, an `https://`
  service is reached through the local relay in the user guide (A04; the
  figures are in DEVELOPMENT.md). `POST /control` accepts start, pause, resume and end from a
  script or phone shortcut holding the control token - a credential separate
  from the read-only focus link, compared in constant time, and replaced when
  security is regenerated (not by a new PIN alone). It answers 202 only for a
  command the glass will carry out and 409 with a reason otherwise - the menu
  open, a question on the glass, nothing running or already paused, the cube
  moving - judged by `remoteVerdict()` and judged again before acting, so no
  command is kept for later.
- **Pause, Resume and End session on Today.** The live timer carries the same
  three commands as buttons, posted to `/live/control`. They are the
  `POST /control` commands with the same verdicts and the same refusals,
  through the same code (`answerRemoteCommand()`), but authorised by the
  signed-in browser's session instead of the control token: the session
  cookie is `SameSite=Lax` and `HttpOnly`, which is what stops another site's
  form posting one with the owner's session. Every POST is also refused
  whole, before any handler, when it carries an `Origin` other than the
  address it was sent to, `null` included (`postOriginAllowed()`): that is
  what covers `/login`, `/clock` and `/logout`, which take no session, so
  another site's page can neither walk the PIN back-off to keep the owner
  out nor move a clock no time server has set. A POST with no `Origin` is a
  program, not a page, and goes through to its route's own checks.
- **The PIN is shown on the glass only.** Device's Security fold says where
  to read it (**Device PIN** on the menu) rather than printing it: a session
  or its cookie would otherwise hand over the PIN, and with it a fresh
  sign-in after the owner signed that browser out, and the PIN the updater
  asks for again would prove nothing. Device and the Focus link page, which
  carry the control and focus tokens, are sent `Cache-Control: no-store`. Start is not offered: a side starts when it is set down.
  The page never assumes success. With script it shows the cube's sentence
  under the buttons and polls for the timer to move; without, the post
  answers with a redirect to Today that carries the cube's answer.
- **`/focus.json` names the side** (`side`, 1 to 5, or 0 with no timer) and its
  colour (`colour`, or the break colour on a break), so the browser lock can
  hold each side to its own list and draw a break in the glass's colour.
- **Remote start.** `start` names an activity side, 1 to 4, and is a start,
  never a switch. It is refused while a timer runs or is held, on a disabled
  side, at the battery cut-off that refuses a turn, while the cube is moving,
  carried or unsettled, and on any side but the one the cube is resting on: a
  face resting down is what an activity is, and a timer for one side on a cube
  sitting on another would name one activity while the desk shows another. It
  is accepted from standby and from the finished screens, which it leaves as a
  turn would, and opens a session if none is open. The timer is established at
  once, with no provisional wait: the cube has not moved and the command is
  the decision, as with five more minutes. The break side is not offered,
  because a break is chosen from presets on the glass.
- **`summary.json`**, behind the read-only focus token: today's tracked work,
  this week's from the owner's week start, each side's share of both and its
  daily and weekly targets, the streak, the days with focus in the last seven
  and how many of the seven count (`countedDaysLast7`, every day but a rest day
  with no work), and whether today is a rest day. It comes out of the one
  pass the standby glass reads, amendments applied, and says no more than the
  dashboard's tiles: no rows, notes or times of day.
- Offer a way to sign out of a browser session.
- **Settings backup and restore**, on Device under *Keeping your settings*.
  The download is one JSON file of every setting an owner chooses - each
  side, colour, target and break preset, rest days, reminders, the screen
  and power figures, appearance, clock, quiet hours, the webhook - headed by
  the settings schema it was written under. It never carries the PIN, the
  setup password, Wi-Fi networks or passwords, the focus or control token,
  or the orientation calibration (the board's, not the owner's). It is
  streamed, never assembled. A restore is uploaded, bounded at 8 KB
  (`SETTINGS_BACKUP_MAX_BYTES`), and read field by field by the same visitor
  that wrote it (`CoreBackup.h`, host-tested): every field must be present
  and pass the range the forms enforce, or nothing changes and Device names
  the first field that failed. A file from 2.1.1 or any later firmware up to
  the cube's own is read; one from newer firmware is refused. What is not in
  the file is kept, so
  a restore leaves the owner signed in and on the same network.
- **The web app on a home screen.** Every page names a web app manifest and
  an Apple touch icon, served from flash on routes versioned by the firmware
  version and cached as immutable, like the stylesheet. It opens standalone at
  Today. There is no offline mode and no service worker: the cube is the
  server, and a page shown without it would be showing an old timer.
- Store Wi-Fi credentials and settings safely using ESP32 Preferences/NVS.
- **Firmware updates from the browser** (2.0), on Device under *Firmware*.
  The owner chooses a release's app-only image (`PomoCube-esp32s3-<tag>-app.bin`)
  and types the PIN again. The upload needs a signed-in browser, a one-time
  token the Device page issued to that browser (as the factory reset's last
  step does), and the PIN, all three checked before the first byte is
  written; a wrong PIN counts towards the sign-in back-off. It is refused
  while a session is open, on battery below 30% (`UPDATE_MIN_BATTERY_PERCENT`),
  with less than 32 KB in the largest free block, and while the last update
  is still confirming itself. The first 36 bytes are checked before the idle
  slot is touched (`checkUpdateImage()`): an ESP32 image, for the ESP32-S3,
  carrying an app description - which is what refuses the installer's
  `-full.bin`, by name. The cube streams the file into the idle slot with the
  ESP32 `Update` library; setting it to boot reads the whole image back and
  verifies its checksum and appended SHA-256. Only then does the cube record
  the update and restart. The browser shows progress and the cube's answer,
  waits through the restart and reloads Device, which says what happened.
- **A new image proves itself or is undone.** The bootloader holds a new image
  pending; it keeps itself only once it has started, read its settings and
  reached a network - the home network or its own setup network, either of
  which can carry the next update. Before then a reset of any kind returns
  the cube to the previous image, and with no network after five minutes
  (`UPDATE_CONFIRM_DEADLINE_MS`) it rolls itself back. A cube whose owner
  switched the radio off keeps the image at the bound instead. Deep sleep and
  another update are refused while it is confirming. An image that moves
  the settings schema keeps itself at once, before reading its settings, and
  says so: going back would start the older firmware on settings it reads as
  a new cube. Images are not signed; the docs say so plainly.
- **The release notice** (2.0), on Device under *Firmware*, on for a new cube.
  When on, the Device page's script asks GitHub's latest release for
  `jameswatts1990/pomocube` from the browser, caches the answer for six
  hours, and says whether it is newer than the cube's version, with a link.
  The cube never makes the request; with the notice off the page has nothing
  that makes it.

## Web Configuration

Provide pages for:

- Dashboard. Until the history holds its first record, and while no session
  is open, it carries a *Your first session* card with the session strip from
  Help: the tiles have nothing of the owner's to show yet, and zeros on a cube
  nobody has used read as a fault.
- History
- Sides — side 1–4 activity configuration, side 5 break configuration, and
  orientation calibration, laid out as a grid of the cube's own faces rather
  than as a column. These are the settings an owner returns to; they do not
  share a Save button with the ones set once at setup.
- Settings — how the cube behaves, as five folded groups in the order owners
  come looking: Appearance (with the time zone and clock), Screen and battery,
  Timers, Pausing and walking away, and Reminders. Each fold's
  summary says how the group is set, so a page of closed folds still answers
  the question, and one Save keeps them all. The three things an owner cannot
  reason about one value at a time — brightness and dimming, how the cube
  reads the desk, and the reminder rhythm — are offered as named choices with
  the exact numbers one disclosure below, and nothing about that choice is
  stored (DESIGN.md 14b).
- Device — what the cube *is* rather than how it behaves: network, sensors,
  power, time and memory, and below them the way to the focus link and four
  folds - Wi-Fi, Automation, Security and Signed-in browsers - each opening by
  itself when it carries the outcome of what the owner just did or a link
  names it. Restart and the diagnostic report follow, and **Factory reset**
  comes last, under its own heading, so it is never the next thing below a
  routine control. These were once the
  bottom half of the Settings form, which put credentials touched once beneath
  the settings an owner returns to, and made Settings the largest page the
  device served — the page whose body the heap had already failed to find room
  for once.
- Focus link (`/focus`) — the read-only link to copy, a **Test it** button that
  fetches it from the cube, and illustrated guides: the browser add-on (a
  download from the installer site), an iPhone Shortcut (a prompt for iOS 27's
  Shortcuts, already holding the owner's link, or seven actions built by hand),
  an NFC tag that runs the Shortcut with one tap, and anything else that reads
  JSON. The guides and figures are fixed and stream from flash; only the link
  card is built per request. It sat halfway down Device and
  owners did not find it, so Today carries a card pointing here until something
  has read the link once (`focusUsed`, written once beside `setupDone`), and
  Device and Help link to it.
- Help — what the cube does and how to work it, under a **?** in the top-level
  navigation. Its facts are a grouped list of questions with the answer one tap
  down, not a grid of cards. It opens with a jump list of its sections as plain
  links, and with script a search box that narrows the page as the owner types:
  every word must match, a heading stays while anything under it does, and a
  matching answer is opened.
- The footer carries the product name and firmware version only.
- Export, import, and data deletion

## Help

The running faces teach the two swipes for a few seconds at a time until each
has been used once, and say nothing of the other views; the long press is the one
instruction they carry for good. The help page is where all of them are taught
in full, and it is the one page
on the site whose subject is the device rather than the data.

- It shows rather than tells. The cube's six faces, each gesture, and each
  screen are drawn, and the prose beside each figure is a sentence.
- The figures carry the owner's own configuration — their side names, their side
  colours, their break presets, their reminder names and colours, the
  appearance the glass is currently in, and the thresholds they have set. A
  page that drew the shipped defaults would be describing somebody else's cube.
- It covers every face of the cube: sides 1–4, the break side, and the glass —
  which is not a side, and says so, and is how the cube is put to sleep. Its
  card names both outcomes, with a session open and without, and quotes the
  wait the cube actually keeps.
- Every gesture names the screens it is offered from. Three of them exist only
  over a running timer, and a page that taught one without that condition would
  send the owner to press a screen that cannot answer.
- It opens with **a session, start to finish**: the screens a session meets,
  in order - standby, the settle, the running timer, the lift, the switch,
  the finish, the break side and the end - each with the one thing the owner
  does to reach the next. A session holding its timers is the idea every
  other part of the page hangs on, and twelve screens with no way between
  them left the owner to assemble it alone. The strip is one figure,
  `sessionStrip()`, also shown on the dashboard until the first record and,
  in a line, on the card in the box.
- Pomodoro complete, the break selector and Session ended carry **Show on the
  cube**, which puts the real screen on the glass for ten seconds
  (`SCREEN_PREVIEW_MS`) in side 1's colour and name. It is a write to the glass
  from the network, so it is signed in like every other write, names a screen
  from a fixed list (`POST /show`), and is judged by `previewVerdict()`
  (host-tested): only over the idle clock - never over a timer, an open
  session, a question or the menu. A refusal comes back as one sentence beside
  the button. On the glass it is `ScreenPreview`: its pills answer nothing, and
  a tap, a turn or the ten seconds give the clock back. The screens that need a
  running timer behind them are not offered, because a preview never stands
  in front of one.
- What is neither a gesture nor a screen is stated once and briefly: that
  only tracked time counts, that a Pomodoro counts down where an open-ended
  timer counts up, that nothing dims or sleeps while a timer runs, and what the
  marks are - the two ladders, read from the firmware's own tables.
- A new gesture, screen, side, or reminder is not complete until this page draws
  it.

A side's work and break minutes are read only by the Pomodoro countdown. With
the countdown switched off they are not shown, because a field nothing consults
is worse than no field; the stored values survive and return unchanged when it
is switched back on.

## Marks

Marks are milestones the owner earns and keeps, drawn as pictures on the glass
and in the web app. There are two ladders, and nothing else earns a mark:

| Ladder | Marks | Earned at |
| --- | --- | --- |
| Hours of tracked work - crystals of the cubic system | Halite, Fluorite, Galena, Pyrite, Spinel, Garnet, Diamond, Gold | 10, 25, 50, 100, 250, 500, 1,000 and 2,500 hours |
| Completed Pomodoros - a cairn that gains a stone at each step | Cairn of three to Cairn of nine | 10, 50, 100, 250, 500, 1,000 and 2,500 Pomodoros |

- **Hours count tracked work only**, by the rule the standby figures use:
  breaks, pauses, waiting at a prompt and overtime nobody filed never count;
  overtime counts once Keep files it.
- **A Pomodoro is a completed work countdown in Pomodoro mode**, as the
  dashboard tallies it. A Pomodoro stopped early, an extension, an open-ended
  timer and a break are not Pomodoros.
- **A mark is a reading of the record, not a trophy kept apart from it.** The
  totals come out of the same amended pass as every other figure, so a timer
  the owner excludes is in none of them and can take back a mark it alone
  carried. Time that was not tracked is not counted, even after it has been
  marked.
- **Each mark is dated** by the record that crossed its line. A mark crossed by
  a record written before the clock was set is earned with no date, and says
  so rather than inventing one.
- **Trimmed history is carried forward.** When the store deletes its oldest
  segment to make room, what that segment contributed to the totals, and the
  date of any mark it crossed, is written to a small ledger first (`/marks`,
  beside the export mark), so a full store does not forget a mark. A cube that
  had already trimmed before the ledger existed counts from its oldest record,
  and says so (`partial`). Deleting history deletes the ledger with it: the
  marks start again, as the streak and the totals do.
- **Streaks are encouraged and stay forgiving.** The standby row is unchanged.
  The best streak the cube has seen is kept - the longest run in the 400-day
  streak window under the rest-day rule, or the longest the cube has
  remembered, whichever is longer - and written only when a run beats it.
  Streaks earn no mark.
- `summary.json` carries the lifetime totals, the best streak, and each
  ladder's earned marks with their dates and the distance to the next.

### On the glass

Each ladder has a view of its own on every screen that offers the face: the
three running timers and standby, third and fourth in the line of views (see
The Face View).

- **One mark at a time, opening on the latest.** Below the art, its name, and
  the day it was earned - or "Date unknown" for a mark crossed before the clock
  was set. A ladder with nothing earned opens on its first mark.
- **An upright drag browses**, starting between the two rim bands: up for older
  marks, down for newer ones. One more drag down from the latest shows the next
  mark to earn as a dim silhouette, its name muted, with the distance to go -
  whole hours rounded up, minutes in the last hour, or Pomodoros. A drag past
  either end does nothing. Drags that start in the top or bottom band keep their
  rim meaning on a timer, so the glance and the end-session question are as far
  away as ever. The upright axis is armed only on the Marks views; everywhere
  else an upright drag across the middle does nothing, as it always has.
- **A track beside the art** has one dot per entry, newest at the top as the
  ladder climbs: the entry showing filled, the marks earned muted, the next mark
  a ring. One entry draws no track.
- **The ring keeps filling** around the Marks views on a timer, as it does
  around the face; standby has none. The views are ink in both appearances, like
  the face, because the art is lit on dark.
- **A new mark lights its ladder's dot**, in apricot, on every view of the
  four screens, until that ladder's view is opened. The count seen is kept in
  NVS, so a restart does not light it again; a mark taken back and earned again
  lights it again. A cube that holds marks when it first learns of them lights
  both dots once. Beyond that dot, one line: nothing on the glass
  congratulates.
- **The finished screen notes a mark.** When the record written as a timer
  finishes crosses a mark, Pomodoro complete and Saved carry one line, "New
  mark", or "New marks" when it crossed two. It does not name the mark: no row
  there is wide enough, and the Marks views show which. Larger text keeps the
  singular on Pomodoro complete. A Keep filed from Pomodoro complete is tracked
  work, so it can add the line too. The count is added as the record is
  written, by the rule the scan uses (`tallyMarkRecord()` in CoreLogic.h), and
  only once the marks have been read from the store since boot, so a cube that
  has not yet scanned never announces marks earned long ago. A record the store
  failed to write earns nothing. Other endings - switching, an idle guard's
  close - write their records without a finished screen and are shown only by
  the dot.
- **The marks are rebuilt after every record written**, on the next way into a
  screen that can show them, so a mark earned mid-session reaches the glass at
  the next timer rather than at the next standby.
- **No instruction line.** The track says there is more above or below, the
  dots say there are other views, and `/help` says how to reach both.

### On the web

- **History carries the shelf**: both ladders in full, after the charts, on an
  ink card. An earned mark is drawn in colour with its threshold and the day it
  was crossed ("Date unknown" where the record had no clock). The next mark is
  the same drawing dimmed, with what is left - "136 hours to go", "13 Pomodoros
  to go", the noun the glass has no room for. The marks after it are shown too,
  dimmed further, with their names and thresholds: the glass stops at the next
  mark because it shows one at a time, and the shelf is where the whole climb is
  seen. Each ladder's heading carries its total. A partial total says so
  beneath the shelf.
- **The shelf starts closed.** It is a fold: closed, it shows the card's
  introduction and, beside it, the latest mark on each ladder with the day it
  was crossed - or, where none is earned yet, the first mark dimmed with what
  is left. Opening it shows both ladders in full. Links to the shelf from
  Today and Help carry `?marks=open`, so they arrive with it open.
- **The web groups thousands** - "1,000 hours", "2,500 Pomodoros", "1,364
  hours to go" - in the shelf, on Today and in the help page's answer. The glass
  writes "1500" bare, because its rows cannot spare the width.
- **Today carries the next mark on each ladder**, in the ring the day's targets
  use, filling across the step being climbed rather than the whole ladder
  (`markProgressPermille()`), so it is never a sliver on the way to 2,500 hours.
  A complete ladder shows its last mark in colour, full. A link leads to the
  shelf, opened.
- **Both read the summary pass the glass reads**, with amendments applied, on
  each load - one more pass over the store for each page, which is fetched when
  a timer starts or stops and never on a schedule.
- **The art is one sprite**, the SVGs `scripts/markart.py` writes, gzipped into
  flash and served as stored from `/marks.svg`, versioned by its own hash and
  cached for good. Each mark is an `<img>` of one named view of it, so a page
  downloads the art once however many marks it shows. Unauthenticated, like the
  stylesheet: it is fixed art and carries nothing of the owner's.
- The help page's *What are marks?* points to both.

## Diagnostics

An owner who hits a fault has to be able to send what the cube knows without a
serial cable or a developer at their elbow.

- The firmware keeps its own log. Every line it writes to the serial console is
  also kept in memory that survives a crash, a watchdog, a restart and deep
  sleep, for the current run and the one before. After a crash or a brownout
  the earlier log is also copied to flash, so the next restart cannot overwrite
  it. The last ten starts are recorded with why each happened, and the chip's
  own crash dump is read back.
- A cube that stops never stays stopped. If the firmware's loop goes a minute
  without coming round, the task watchdog restarts the cube. The run before is
  kept as a crash, and the crash dump names the code that held it. A hang
  otherwise leaves the last frame on the glass, touch unanswered and nothing in
  the log, which is how 1.4.0's standby freeze reached owners.
- The firmware records which part of its loop is running, with the screen and
  the view, in memory that survives a restart. The next start says where the run
  before ended, whether the watchdog restarted it or the owner pressed RESET.
  Passes slower than half a second are logged with the part that took longest.
- After a crash restart, the Device page says so and points to the diagnostic
  report, because the owner is the only way it reaches anyone. The glass says
  nothing: it comes back to the screen it would have shown.
- The Device page offers a **Diagnostic report**: plain text, copied with one
  press or downloaded, for pasting into a bug report. It covers the firmware
  and build, the board check, memory, storage, state, Wi-Fi, the battery,
  recent starts, the crash dump and the kept logs.
- The report is safe to post in public. It names no network, IP address, MAC
  address, PIN, password or activity, and the kept log has those taken out at
  the source.
- **Clear crash records** removes the start history, the crash dump and the
  kept log, and nothing else.
- The firmware checks the board it is running on by asking the touch controller
  and the motion sensor to answer, since the panel cannot be asked. Neither
  answering means another board: the boot log says so in words, the console
  repeats it, and the boot screen says **Unknown board** if the glass lights.
  One part missing is reported as that part, not as the wrong board.
- The browser installer refuses any chip but an ESP32-S3 before it writes, and
  its troubleshooting names that refusal and the wrong-board warning.
- Nothing is sent anywhere by the cube. The owner copies the report and decides
  where it goes.

## History and Storage

Use LittleFS or another appropriate ESP32-native persistent store.

**Every format from 2.1.1 on is read.** 2.1.1 is the first public release,
and an owner who updates from it to any later release keeps everything.
Settings are read from schema 22 - the layout 2.1.1 stores - and from every
later schema, an older record carried forward field by field. History is read
as record version 5, and a later version is added beside it rather than in its
place. A settings backup from 2.1.1 on restores, and the focus lock keeps what
0.8.1 stored. The files 2.1.1 itself wrote are kept in the repository and
read by the tests on every push (`tests/compat/v2.1.1/`). A cube holding
settings it cannot read - from before 1.6, from newer firmware, damaged or
absent - is a new cube and starts first-time setup with the first-boot
defaults, which also issues a new PIN and so signs every browser out. Going
back to older firmware is not supported.

**Nothing is dropped on age, and recording never stops.** A session is kept
until the owner deletes it or the store needs its room for a newer one. The
earlier 90-day limit lost the oldest records silently and without a date, which
is the worse failure: an owner cannot notice what they were never told had gone.

Once the store reaches its limit the oldest records are deleted to make room for
new ones. The cube keeps recording; what it forgets is the far end of the
history, oldest first.

- Delete in segments, not records. The store is written as a sequence of files
  and the oldest whole file is unlinked; a store at its limit has no space to
  rewrite itself into, so dropping individual records is not available at the
  one moment it would be needed.
- Always keep at least one sealed segment beyond the file being written.
- Report how full the store is on the device page and in the device menu,
  whether or not it is a problem yet.
- Report free memory on the device page as the largest single free block, with
  the total beside it. A page that cannot be allocated does not fail loudly - it
  arrives with its body missing - and the block size is the figure that predicts
  it, while a total can read healthy on a fragmented heap that has already
  stopped being able to serve the largest page.
- At 80% used, warn on the dashboard and the history page: nothing has been lost
  yet, but say what will happen when it fills, and that an export is the only
  copy that survives it.
- Once the store has begun deleting, say so in the present tense and keep saying
  it. This is not a threshold that passes; it is the state the cube now stays
  in.
- Show it on the device as a symbol rather than a sentence - the state is
  permanent once reached, and a line of text that never leaves is a nag. The
  device menu turns the symbol back into words: how full, measured each time
  the menu opens, with the space left beneath it ("84% full", "143 KB free").
  Once the store has trimmed, the second line says how far back history now
  reaches ("Kept from 3 Mar"), and once it has stopped saving, says that. A
  store under one percent full reads "Under 1% full", never 0% and never as
  unmeasured. Under larger text, which gives the second line up, the state
  moves onto the value line ("84% full, oldest deleted").
- Every storage warning in the browser offers the remedy and the fact that
  decides how urgent it is: an Export now button, and when the last export was
  taken (or that there has never been one).
- A record the store refused is reported to the owner, not only to the serial
  monitor, and the count is kept until the history is deleted. Deleting the
  oldest is meant to prevent this, so a refused write is a fault rather than the
  expected end of a full store.
- A store whose size cannot be read is reported as a fault, never as a store
  with room to spare.

Each record should contain:

- Stable activity ID
- Activity name or enough information to resolve it
- Side number
- Start timestamp
- End timestamp
- Actual tracked duration
- Work or break
- Pomodoro, extension or open-ended
- How it closed: completed (a countdown met its target), switched, ended or
  kept (the owner's choices), or interrupted (the cube's decision). An owner's
  choice is never written as an interruption.
- Whether it is unconfirmed (closed by the idle guard with nobody there)
- The zone it was written in

The record format carries a version. A change to it bumps the version, and
every reader keeps reading the older versions: a field a line lacks means what
that version meant.

**History is append-only and amendable.** No record is ever rewritten, by the
cube or for the owner. A timer that was left running, or that should not count,
is corrected by appending an amendment that names it, and the record itself
stays exactly as it was written:

- *Exclude* takes a timer out of every tracked total, chart, standby figure
  and export from then on. A session's wall time is not amended: it is what the
  clock showed, pauses included, and the excluded minutes read there as paused
  or idle - the same rule that lets wall time hold time that was never tracked.
- *Trim* moves a timer's end earlier, never later: a later end would count time
  the cube never tracked. The tracked minutes after the new end are taken off
  whole. A record holds its total and its two ends, not where its pauses fell,
  and this is the reading that can never count a paused minute as work; for the
  timer left running by mistake, which is what trim is for, it is exact.
- *Restore* returns a timer to exactly what was recorded, undoing an exclusion
  and a trim alike.
- *Note* puts a short note on a session: one line, at most 140 characters. The
  newest note replaces any earlier one, and an empty note removes it. A note is
  owner text, so it is escaped wherever it is shown or exported.

Amending rather than editing, because an edit is the one write this store
cannot afford. Rewriting a line means rewriting its file, which needs as much
free space again at exactly the moment the store is fullest, and a rewrite cut
short by a power cut can lose the very line it was correcting. An edit would
also leave nothing to undo it from. An amendment is a line like any other -
checksummed, skipped if torn, carried by the export and checked again on import
- so every correction can be undone, and the history keeps what the cube
recorded beside what the owner later decided about it.

An amendment names its target by its place in the store and carries the
target's checksum. Places never move: segments are numbered upwards and never
reused, repair pads a damaged line rather than closing the gap, and an import
puts every line back at the offset it had. When the store deletes a segment to
make room, an amendment whose target was in it names nothing from then on, and
goes when its own segment goes; it is never applied to whatever sits at that
place instead.

Every figure is read through the amendments: the dashboard, the history charts
and their tables, the session list, the standby total and streak, and all three
CSV files, where an excluded timer has no row, a trimmed one says so, and a
session's note goes in a column of its own. The JSON export carries amendments
as their own lines with their checksums, and an import reproduces them byte for
byte; it refuses an amendment whose target is not in the file, and says how
many it refused. Version 5 is the only record version read: a line of any
other version counts for nothing, and an import refuses it and counts it
refused.

Amendments are made on the history page and nowhere else. Each timer row there
carries **Remove** (an exclusion) and, for a timer with a recorded start and
end, **Edit**, which takes a new start and a new end as times of day, read on
the clock the timer was written under and on the first day after its start
that has that time. A time left at the minute the cube recorded leaves that end
as it was. Edit can only shorten a timer: the new start no earlier and the new
end no later than recorded, the start no later than the end, and at least one
of them moved. A trim line carries `until`, the end it keeps, and `from`, the
start it keeps, only when the start moved, so a trim of the end alone is the
line earlier firmware wrote; firmware from before `from` ignores a trim whose
end did not move, and reads that timer as recorded. Each trim states the whole
range it keeps, so the newest replaces the one before. A removed timer stays
in the list, struck through, with **Undo**; an edited one offers **Restore
recorded times**. Each session carries **Add note**. Every form posts to its
own signed-in route, which checks the place and the checksum the page was
showing before it appends anything, and answers on the history page with what
it did and the session's day open. A place that no longer holds
that line is refused, never applied to the line that is there now. The
dashboard's list of today's sessions shows the amended figures but offers no
amendments, and leaves a removed timer out.

Protect records from corruption during resets or power loss. Avoid rewriting the
complete history file for every timer tick, and do not rewrite it on every boot
either: with no age limit the file is the largest write the device makes, and a
rewrite needs as much free space again to hold its copy. Check the store for
damage without writing, and rewrite only a file that is actually damaged. A
rewrite keeps every good line at the offset it had, filling a damaged line's
place with blank space, and a rewrite that runs out of room leaves the original
in place — it never replaces the file with a partial copy.

### Dashboard Views

- Today
- This week, from the first midnight of the week by the owner's week start
- Last 30 days

The history page also offers the week on paper (`/history?print=week`, and
`&week=last` for the one before): a table of the week's seven days by side and
name, with day and week totals and the completed Pomodoros, then the eight-week
chart with its numbers shown rather than folded. It has charts and tables
only, no forms, session cards or exports, and is drawn in the light palette
whatever the appearance, because paper is light. The table is built from the
daily summary's rows, so it is the same amended history as the summary CSV and
starts on the owner's week start. Printing any page hides the bar, the footer
and the buttons. A card holding only a table prints as paper; a chart stays an
ink card, because an accent bar needs a dark ground (DESIGN.md 4b).

Today lists the day's sessions, not the most recent sessions whenever they
happened — the page is "today" from its heading down. Each session is the unit
the owner recognises, and opens onto the individual timers that made it up:
each named as an open timer, a Pomodoro, a Pomodoro stopped early, or a break,
because a duration alone cannot tell one from another. The most recent session
of the day is open; the rest are closed. A disclosure that needs no script is
preferred, so the list works before any JavaScript runs.

History's own list is the twenty most recent sessions, grouped by the local
day each began on, under a heading that carries that day's ring: the work of
every timer that fell on the day, shared across midnight as everywhere else,
against the daily targets as they are set now - the reading the standby rim
makes, since the record holds no past targets. A closed session leads with its
work, not its wall time, because time that was not tracked is not counted: the
session's length and its paused or idle minutes are said under the work as
context. An automatic ending is named on the card; an ordinary one is not, as
it is not news. The dashboard's Today uses the same rows without the day
heading, being one day already.

History reports the same record as charts: tracked work per activity per
calendar week or month, and the split of tracked time across the activities and
breaks. An activity is a side under a name: a renamed side keeps its old hours
under its old name, in the side's colour drawn lighter, and is never relabelled
with the new one. In the split, every break counts as a break — including the one a Pomodoro offers when
it finishes. Windows are laid out from the clock rather than from what the file
contains, so a week with no work is a visible gap rather than a week that
silently disappears and slides the others along. Every figure a chart draws is
also available as a table on the same page.

From 1.7 History also carries:

- **The year at a glance.** The last 53 weeks, a cell a day in columns from the
  owner's week start, each shaded in four steps by its work against that day's
  targets as they are set now - none on a rest day - in the colour of the side
  that did the most, with rest days ringed. A day with work is a link that lists
  its sessions under the card (`/history?day=YYYY-MM-DD`), and a date field does
  the same without a pointer; the cells are kept out of the tab order and away
  from a screen reader, which reads the table of minutes beneath, a month a
  row. Nothing new is stored: the history window already reaches 400 days.
- **Patterns.** Read over the last four weeks: the hour of the day with the
  most work, and for each side the hour by which half its work is done, the
  average unbroken stretch (one work timer), the Pomodoros stopped early, and
  this week so far against the same days of the week averaged over the four
  weeks before. Within a tenth either way is "about level". Plain sentences
  first, the figures in a table beneath. Hidden until the history reaches back
  two weeks.

The weekly targets (C2) appear in the weekly chart's table as a ring per side
for each week, against the target as set now.

### Dashboard Metrics

- Total tracked time. The headline figure for today is tracked work, matching
  the cube's own standby face; session wall time carries pauses inside it and is
  reported separately and labelled as such.
- Time by activity. Disabled sides are omitted rather than shown against a
  target they can never move.
- Daily target progress counts the sides whose target is switched on; a side
  whose target is off is left out, as a disabled side is.
- On a rest day there are no daily targets: no day ring, and a line in place of
  the target cards saying so.
- Weekly target progress, on the "This week" tile: a ring per side whose
  weekly target is on, stepped by the running timer like the day's rings.
- The weekly review (1.7). On the first day of the owner's week, Today opens
  with last week in one card: the week's work and the days it fell on, the best
  day, the streak, the marks earned, and each side against its daily target
  (met on so many of the week's targeted days) and its weekly one, with a link
  to Sides to change them. **Done** hides it until the next week; which week was
  last seen is kept in that browser (`localStorage`), never on the cube. A week
  with no work has no card. The printed week (`/history?print=week`) opens
  with the same card for the week it prints.
- Daily target progress is a filling ring, the same mark the glass uses for
  progress towards a target — not a bar, which is an idiom this product uses
  nowhere else.
- Work versus breaks
- Completed Pomodoros and Pomodoros stopped early. Work timers only — a break is
  a countdown too, and counting it here would report a Pomodoro and the break
  after it as two Pomodoros. An extension is not a Pomodoro, so a Pomodoro
  extended twice reads as one Pomodoro and two extensions.
- Daily target progress
- Session timeline
- What the cube is doing at this moment. History only changes when a timer
  closes, so a dashboard with no live element is indistinguishable from one
  whose cube has stopped recording. The live element must not read storage, and
  must not defer deep sleep — an open tab may not outrank the sleep setting.

  While a timer has digits on it, this is the page's subject rather than a note
  above it: the dashboard leads with the cube's own timer face — the same ring,
  the same activity colour, the same countdown — and dims the day's history
  behind it. The face is the subject and is sized to say so; the day's figures
  below it count the timer and session still open alongside the closed ones,
  so focused minutes, work and recovery, the week and month tiles and the
  target rings move with the clock rather than jumping when the
  timer ends. A timer still inside its provisional window adds nothing until
  it is kept, and the Pomodoro tally changes only when one completes or stops.

  Three rules hold it to that claim:

  - It is shown only when a timer actually has digits. An idle cube, or a
    session whose timer has not started, gets the one-line summary instead.
  - It counts in the browser between polls, once a second, so it reads as a
    clock. It is reconciled against the cube on every poll, and never derives a
    figure the cube did not send.
  - If the cube stops answering, the count stops with it and the face says so.
    A clock still running on a lost connection is a worse failure than no clock.
  - A hidden tab does not poll. Every request holds the cube at its high clock
    for a while after, so a tab pinned out of sight must not cost the battery
    all day. Hiding the tab stops the polls and the count and returns the tab's
    title to the page's own; showing it polls at once, and the face is marked
    stale until that poll answers, so it never shows a figure older than it
    looks.

  Dimming the rest of the page is presentational and always reversible, but it
  is reversed by intent rather than by accident. Hovering must not lift it — a
  pointer rests on the page nearly all the time, so a state that hover clears is
  a state that is mostly not there, and crossing the window with the mouse
  flickers the whole page. Scrolling lifts it, progressively, as the face leaves
  the top of the window; keyboard focus lifts it; a contrast or
  reduced-transparency preference means it is never drawn. Nothing is ever
  trapped behind it: a control under the dim is still clickable.

Every metric on a view is bounded by that view's window. A lifetime total
sitting in a row of windowed tiles is read as the window it sits in.

Provide both CSV and JSON export. The CSV is for the person who will put it
on an invoice:

- Local times written the owner's way (`28/12/2026 13:05:09` or
  `12/28/2026 1:05:09 pm`), with the Unix timestamps and offsets beside them
  unchanged for anything that parses the file.
- Exact seconds, with minutes and hours to four places, each rounded once from
  the seconds. Rounding for billing is the reader's choice, not the export's.
- One column to sum: duration columns hold tracked time only, and a session's
  wall time has a column of its own.
- The zone of each row's local times, and a UTF-8 byte-order mark so a
  spreadsheet reads names correctly.
- Name and side as the key; no identifier that a renamed side would share.
- A work-only file, and a per-day, per-activity summary. Neither is a copy of
  the whole history, so neither moves the export mark.
- The summary can be limited to an invoice period: all history, this month,
  last month, or two dates (both included, either open). Days are tested one by
  one, so a timer across a month's last midnight gives each month its own
  minutes. Its counts stay with the day it started. A month asked for without a
  clock, or dates that do not make a range, go back to the form with the
  reason. Nothing is quietly exported in their place.

Provide import, so a history can be moved to a replacement cube.

- Import the JSON export, not the CSV. Every exported record carries its stored
  checksum, so each one is verified on the way in and a record altered en route
  is refused and counted. A format with no checksum cannot be verified and so
  cannot be imported.
- Require an empty store. An import has to land as the oldest history on the
  device; merging underneath existing records is a renumbering with a
  half-finished state as its failure mode. Say so before the attempt rather
  than after, and name the way out.
- Report what landed: the count imported, the count refused, and whether the
  store filled part way through. An import cut short keeps what arrived.

Deleting history is a supported workflow - export, erase, carry on recording -
so the deletion has to know what it is about to cost.

- Record how far the last export reached, as a place in the store rather than
  a date - a record written before the clock was set must be coverable by an
  export like any other - and forget it when the history it describes is
  deleted. Record it only once the whole file has reached the browser.
- The delete form states one of three things: that there is nothing stored, that
  everything stored was in the last export and when that was taken, or how many
  records have arrived since. A cube that has never been exported says so.
- Do not present this as proof the owner holds the file. It records that the
  cube served an export; the typed confirmation remains the gate.

Every destructive or persisting action reports what it did: a save that did not
reach storage, a confirmation that did not match, an erase that failed, and a
time sync that had no network are each named on the page the owner is standing
on. A form that silently accepts a value it will change states the accepted
range before it is submitted.

A store the device cannot read is reported as a fault, never as an empty store.
A clock that has never synchronised is reported as unset, never as a day with
no work in it.

## Implementation Requirements

- Preserve the existing working display and touch code where appropriate.
- Refactor into clear modules for display/UI, touch, orientation, timers/state machine, configuration, storage, Wi-Fi/web server, time synchronisation, and power management.
- Avoid blocking delays in normal operation.
- Use rollover-safe `millis()` calculations.
- Include input debouncing and stable-orientation filtering.
- Keep heap usage appropriate for the ESP32-S3.
- Escape all user-provided activity names before rendering them in HTML.
- Validate configuration values before saving.
- Provide sensible defaults on first boot.
- Add serial diagnostics that are useful but do not flood the serial monitor.
  Write them through `Log`, so they are kept for the diagnostic report, and keep
  identifying values out of the kept copy.
- Do not silently invent unsupported hardware behaviour.

## Development Order

Implement and verify in this order:

1. Display, touch, QMI8658 detection, stable side classification, and screen rotation
2. Device state machine and timers
3. Provisional sessions and moving/pause behaviour
4. Break flows and on-device menu
5. Persistent settings and session history
6. Wi-Fi provisioning, NTP, PIN authentication, and local configuration page
7. Dashboard and exports
8. Dimming, battery reporting, deep sleep, and touch wake

Before making changes, inspect the current sketch and Waveshare documentation. Then implement the firmware. If the complete feature set is too large to validate safely in one pass, create a compile-ready staged foundation, clearly identify which milestone is complete, and continue through the remaining milestones rather than replacing working code with unverified placeholders.

## Verification

- Compile using Arduino CLI if it is available.
- Otherwise perform a thorough static consistency check and state explicitly that hardware compilation/upload remains required.
- Provide the exact Arduino IDE board settings and required library names/versions.
- Update the README (owner setup, first use, troubleshooting), `docs/USER_GUIDE.md` (everyday use) and `docs/DEVELOPMENT.md` (build, board settings, upload).
- Report any hardware-dependent assumptions or features that need physical testing.
