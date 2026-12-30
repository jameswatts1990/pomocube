# Roadmap to 2.0

Features, polish and updates for the next major version, written on
30 December 2026 against 1.4.0. It changes no firmware.
`PRODUCT_GUIDELINES.md` stays the authority on behaviour: an item that changes
a rule written there names the decision it needs (D1 to D9, at the end), and
the decision goes into the guidelines before any code.

## What 2.0 is about

1.x made the cube good at **recording** focus time honestly. 2.0 makes it good
at the two ends either side of that:

- **Before** the work: deciding what the day or the session is for, and
  stopping in time for the next thing.
- **After** the work: seeing patterns, reviewing the week, and getting the
  hours out in a form someone else will pay for.

Around those, a round of glass and web polish, a focus lock that knows which
side is up, and firmware updates without a cable.

### Ground rules every item keeps

- No cloud, no account, nothing sent off the network unasked.
- The menu ring stays at twelve entries (`DESIGN.md` 14a). New controls go in
  an existing entry, a screen that already exists, or the web app.
- Time that was not tracked is not counted.
- The board has no speaker and no motor. Anything that must reach an owner who
  is not looking goes through the focus link, a webhook or the browser.
- Every new gesture, screen or reminder is drawn on `/help`.
- Each format moves once per release: one batch owns the settings schema bump,
  one owns the history record bump.

Sizes are S (a day or two), M (about a week), L (more). *Schema* and *Record*
mark items that need a new settings field or history record field.

---

## 1. Plan the day

The cube knows each side's daily target, but not what today is for or when it
has to stop.

**1.1 Session goal** (M, Schema, Record). **Ready to start?** gains a choice
of goal under the question: *Open*, or a number of Pomodoros (*2*, *4*, *6*),
or a length (*1 h*, *2 h*), stepped with the same − and + as the break picker.
The running face's ring is untouched; the session summary says *3 of 4
Pomodoros* or *1h 40m of 2h*, and History's session card carries the goal.
Owners who just want to start press **Start** as now.

**1.2 Hard stop** (M, Schema). *I need to stop at 14:00.* Set from the web
app's Today page, from the control API (so a calendar automation in Home
Assistant or Shortcuts can set it), or on the glass from **Ready to start?**.
Five minutes before, the running face's hint row says *Stop at 14:00*; a
Pomodoro that would not finish before the stop offers its remaining minutes
rather than the full length; at the stop the finish screen arrives as for a
Pomodoro. The cube fetches no calendar itself.

**1.3 Targets by weekday, and rest days** (M, Schema, D1). Each side's target
can differ on weekdays and at the weekend, or by day. A day with no target on
any side is a **rest day**: it does not break a streak and is not counted in
*5 of last 7 days*. The standby rim, **Today** in the menu and the dashboard
all read the day's own targets.

**1.4 Weekly targets** (S, Schema). An optional weekly figure per side, for
work that does not happen every day (*Invoicing: 2 h a week*). Shown on the
dashboard's week tile and on History's week; the glass keeps its daily rim.

**1.5 Today's plan on the web** (M). The Today page, before a session starts,
shows the day's targets as a short list of what is left (*Writing: 2
Pomodoros to go*), and can start the session with a goal from 1.1.

## 2. Understand the time

History answers *how much*. 2.0 adds *when*, *how well* and *compared to what*.

**2.1 The year at a glance** (M). A calendar of the last twelve months on
History, one cell per day shaded by work against that day's targets, in the
day ring's colours. A tap on a day opens that day's sessions. The history
window already reaches 400 days, so it needs no new storage.

**2.2 Patterns** (M). A card on History, from records the cube already keeps:
the hours of the day the owner focuses most, the average unbroken run per
side, Pomodoros stopped early by side, and each side this week against its
four-week average. Plain sentences first (*You do most of your Writing before
11:00*), the figures behind them in a table.

**2.3 Weekly review** (M). On the first day of the week, Today opens with last
week in one card: work by side against targets, the best day, the streak, the
marks earned, and a link to adjust targets on Sides. Dismissed with one tap
and not shown again that week. The printed week (`?print=week`) gains the same
summary at its head.

**2.4 Rate the Pomodoro** (S, Record, D2). An optional one-tap rating on
**Pomodoro complete**: three small marks for *scattered*, *okay*, *flowing*,
on the row the buttons already use, or ignored entirely. Off by default under
Settings → Timers. Patterns (2.2) then reports which sides and hours flow.

**2.5 Compare two periods** (S). History's charts gain *against the previous
period*: this week against last, this month against last, drawn as a fainter
bar beside each.

## 3. Hours someone will pay for

For the freelancer persona in `RELEASE_REVIEW_PLAN.md`, who bills by the hour
and today copies the CSV into a spreadsheet.

**3.1 Rates and clients** (M, Schema). On Sides, an optional client name and
hourly rate per side. The summary CSV gains `client`, `rate` and `amount`
columns; History's week and month tables gain an amount column when any side
has a rate. Currency is a symbol the owner types, never converted.

**3.2 Rounding for billing** (S, Schema). Round each timer, or each day per
side, up or to the nearest 6, 15 or 30 minutes, applied to the billing columns
only. Tracked time and every figure on the glass stay exact.

**3.3 An invoice-ready export** (S). A range picker on History (*this month*,
*last month*, or two dates) that produces one CSV per client: date, side,
note, hours, amount. Session notes, which already exist, become the line
descriptions.

## 4. The glass and Pip

**4.1 Pip notices the day** (M). Pip already has moods for the timer, the
battery and the night. Add moods for the day's work: pleased when a side's
target is met (a cameo, once a day per side), proud on a new mark, and a
stretch when a life-support reminder is answered. Each is a cameo of at most
a second and a half, under the existing *Buddy cameos* switch.

**4.2 A sign for the room** (M, D3). For shared offices: a fifth view on a
running timer, large and plain, that says *Focusing* and *Free at 14:25* (the
Pomodoro's end, or the hard stop from 1.2), readable from across the room. It
follows the four-view drag and the remembered view. Help draws it.

**4.3 Appearance by the clock** (S, Schema). *Dark appearance* becomes
*Light*, *Dark* or *Follow the time*: light from a morning hour, dark from an
evening hour, both set under Appearance. The ground dip already covers the
change.

**4.4 Night brightness** (S, Schema). The board has no light sensor, so a
schedule: between two times, every brightness level is scaled down, and a
finished Pomodoro's flash is softer. Off by default.

**4.5 Break suggestions** (S). The break timer's hint row suggests something
to do with the break, drawn from the life-support reminders the owner has
switched on (*Stand and stretch*, *Fetch water*, *Look out of the window*),
so the reminders and the breaks work together.

**4.6 The end of the day** (S). The first time the cube returns to standby
after the owner's working hours end (the hours already set for reminders
outside sessions), standby shows the day's summary for fifteen seconds, as
*Session ended* does for a session.

## 5. The web app

**5.1 Control the cube from Today** (M). The live timer on Today gains
**Pause**, **Resume** and **End session** buttons, using the same rules and
refusals as `POST /control` and the signed-in browser rather than the control
token. Remote start keeps its condition: only the side the cube rests on.

**5.2 Add to home screen** (S). A web app manifest and icons, served from
flash and cached, so the dashboard installs on a phone as an app with its own
icon and no browser bar. Still local, still no CDN; nothing works offline that
needs the cube.

**5.3 Settings backup and restore** (M). Today an export carries history but
not settings. One JSON file of every setting, side, colour, target and
reminder (never the PIN, the passwords or the Wi-Fi keys), importable into a
new cube or after a factory reset. Validated on the device field by field, as
the forms are.

**5.4 Help you can search** (S). A filter box at the top of `/help` that
narrows the cards and answers as you type, and a jump list of sections.

**5.5 Faster pages on a full store** (M, measured first). Today, History and
`summary.json` each read the whole history. `HARDWARE_TEST_PLAN.md` 1.5
measures how long that takes on a near-full store; if it is more than a frame
or two, a small daily index of per-side totals takes the reading instead, with
a host test that it always agrees with the records.

## 6. The focus lock

**6.1 Rules per side** (M). The allow or block list can differ by side:
*Writing* allows the docs and the library, *Email* allows mail and blocks the
rest, a break allows everything. The cube already reports which side is in
use; the extension chooses the list from it. Version 0.7.0.

**6.2 Firefox** (M). The extension is Manifest V3 for Chrome and Edge. A
Firefox build from the same source, with the differences kept in one file.

**6.3 A quieter badge during a break** (S). The toolbar badge shows the
break's minutes left in the break colour, so the browser says *break* without
the owner looking at the cube.

## 7. Connections

**7.1 Home Assistant discovery** (M, D4). An optional MQTT connection that
announces the cube to Home Assistant with its sensors (activity, phase, time
left, today's work) and buttons (pause, resume, end), so no YAML is needed.
The REST recipes in `USER_GUIDE.md` stay for everything else.

**7.2 HTTPS webhook with a shared secret** (M, measured first). Waiting since
0.11 on the heap figure for a TLS handshake beside the larger pages
(`HARDWARE_TEST_PLAN.md` 3.9a). If the figure allows it, the relay script
becomes optional; if not, the guide gives the number and keeps the relay.

**7.3 A hard stop from a calendar** (S). Not a calendar fetch on the cube: a
`stop_at` action on `POST /control`, and a recipe for Shortcuts and Home
Assistant that sets it from the next event. Goes with 1.2.

## 8. Accessibility

**8.1 High-contrast glass** (M, Schema). A third appearance with pure black
and white, thicker rings and no tints, checked by `glass_render_test.py` and
`check_theme.py` like the other two.

**8.2 Colour-blind-safe side palettes** (S). Two alternative sets of side
colours on Sides, chosen so neighbouring sides differ in lightness as well as
hue. The break colour against side 1, unchanged since 0.11, is fixed in the
same pass. Every surface changes in step: `Theme.h` and both web surfaces.

**8.3 Larger touch targets** (S, needs a board). The pills on the glass grow
to the size the low-vision persona needed, with `check_layout.py` and the
glass render test guarding the fit.

**8.4 Screen reader pass** (S). Each web page read through with a screen
reader; live regions on the timer that announce changes of phase, not every
second.

## 9. Updates and the cube itself

**9.1 Update from the Device page** (L, D5). The partition table has had two
3 MB update slots since before 1.0, and nothing uses them. The owner chooses a
release `.bin` in the browser; the cube writes it to the idle slot, checks
it, and restarts into it. The new firmware confirms itself only once it has
started, read its settings and reached the network; otherwise the cube rolls
back by itself. Refused while a session is open or on a low battery. PIN
required.

**9.2 An update notice** (S, D6). The Device page can say a newer release
exists. The browser asks GitHub, never the cube, and only when the owner has
switched it on.

**9.3 Battery hours, measured** (S, needs a board). The README's 18 hours is
an estimate. Measured hours per screen choice replace it, and the diagnostic
report gains an optional line of learned drain so owners can share figures.

**9.4 Code that the next contributor can hold** (M). `Connectivity.cpp` is
12,800 lines and `CoreLogic.h` 10,400. Split by page and by topic, still one
Arduino IDE sketch, with no change in behaviour, before the features above
add to them.

---

## Polish

Smaller things, any of which can ride with a release:

- Today's empty state, before the first timer of the day, leads with the
  day's plan (1.5) rather than zeros.
- The session summary on the glass names the side the most time went to.
- Sides previews each side's colour on a drawn cube face, not only a swatch.
- The installer remembers the last cube it flashed and offers *Update* first.
- `/help`'s figures gain alt text built from the same constants they draw.
- The CSV gains an ISO week column for spreadsheets that group by week.
- The marks shelf shows each mark's date earned on hover and in its table.
- Reminder icons gain a short fade in rather than appearing in one frame.
- The printable box card carries the web app's QR code, as **Device PIN** does.

## Considered, and not in 2.0

- **Adding time by hand** (D7). Useful when away from the desk, but it is
  time the cube did not track. Default: not built; History's notes and trims
  stay the way to correct the record.
- **Other languages** on the glass and the web. The glass fonts are generated
  headers, and every copy fit is checked against them; a second language is a
  project of its own and would cost flash. Default: later than 2.0.
- **A Gestures menu entry**, a reminder log, and an opt-in overtime pill (A21)
  were declined for 1.0 and stay declined unless owners ask (D8).
- **A second cube on the same history.** Two cubes, one account, is the cloud
  by another name.

## Releases

Formats move once: the settings schema in 1.7, the history record in 1.8.

| Release | Contents | Formats |
| --- | --- | --- |
| **1.5** | 9.4 code split; 9.3 battery hours; 5.4 Help search; 5.2 home screen; 6.3 badge; polish | none |
| **1.6** | 5.1 control from Today; 5.3 settings backup; 2.1 the year; 2.5 compare; 6.1 per-side rules (focus lock 0.7.0) | none |
| **1.7** | Settings schema 22 with every field below; 1.3 weekday targets and rest days; 1.4 weekly targets; 4.3 appearance by the clock; 4.4 night brightness; 8.1 high contrast; 8.2 palettes | schema 22 |
| **1.8** | History record version 6; 1.1 session goal; 2.4 rate the Pomodoro; 1.2 and 7.3 hard stop; 1.5 the day's plan | record 6 |
| **1.9** | 2.2 patterns; 2.3 weekly review; 3.1 to 3.3 billing; 4.1 Pip; 4.5 break suggestions; 4.6 end of the day | none |
| **2.0** | 9.1 update from the Device page; 9.2 update notice; 4.2 the sign; 7.1 Home Assistant; 7.2 HTTPS if measured; 5.5 the index if measured; 6.2 Firefox; 8.3 and 8.4 | none |

2.0 takes the major number for the updater: after it, an owner never needs a
USB cable or Chrome again to stay current.

## Decisions to take before the work they block

| # | Decision | Blocks | Default if nobody decides |
| --- | --- | --- | --- |
| D1 | Rest days do not break a streak (changes the streak rule) | 1.3 | Yes, for days with every target at zero |
| D2 | A rating on Pomodoro complete (adds a choice to the finish screen) | 2.4 | Built, off by default |
| D3 | A fifth view on the running timer | 4.2 | Built, off by default, under Appearance |
| D4 | An MQTT client on the cube (a new library and a connection kept open) | 7.1 | Built, off by default |
| D5 | Signed firmware images for the updater | 9.1 | Checksum and rollback, no signature, said plainly |
| D6 | The browser asking GitHub for releases | 9.2 | Built, off by default |
| D7 | Adding time by hand | not planned | Not built |
| D8 | Reopen the 1.0 declines (Gestures entry, reminder log, overtime pill) | not planned | Stay declined |
| D9 | The order of the releases above | all | As written |

## Needs a physical board

Every glass change, and in particular: the session goal and hard stop on
**Ready to start?** and the finish screen, the sign's legibility across a
room, night brightness at its lowest levels, larger touch targets, Pip's new
cameos, battery hours, the full-store reading time behind 5.5, the TLS heap
behind 7.2, and the updater's write, restart and rollback on two boards. Each
gets its steps in `HARDWARE_TEST_PLAN.md` in the release that adds it, and
none is claimed until it has been run.
