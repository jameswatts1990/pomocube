# Pomocube user guide

The full reference for living with the cube. The [README](../README.md) covers
getting started; the **Help** page in the cube's own web app draws every face,
gesture and screen with your own side names and colours on it.

## Contents

| Section | What it covers |
| --- | --- |
| [Setting up](#setting-up) | first-time setup step by step, office and university networks, time zones |
| [The web app's pages](#the-web-apps-pages) | Today, History, Sides, Device, Settings and Help, and every setting group |
| [Side numbering](#side-numbering) | which face is which, and laying the cube on its glass to sleep |
| [Mounting the board](#mounting-the-board) | which way the board sits in the body |
| [Orientation calibration](#orientation-calibration) | teaching the cube its numerals |
| [Operation](#operation) | sessions, timers, gestures, the menu, habits, offline mode, automation, carrying, the battery |
| [Reminders](#reminders) | the four reminders and when they arrive |
| [Your history](#your-history) | recent sessions, the year at a glance, patterns, storage, corrections, CSV and JSON exports, the printed week and the weekly review |
| [Updating the cube](#updating-the-cube) | installing a new release from Device, what is kept, and when it goes back by itself |
| [Factory reset](#factory-reset) | erasing the cube to start again |
| [Reporting a problem](#reporting-a-problem) | the diagnostic report, and what to do with the wrong board |
| [Privacy and security](#privacy-and-security) | what is stored, sign-in, PINs and tokens |

## Setting up

### The setup steps in detail

<img src="images/glass/setup-welcome.png" alt="The glass on first boot: the Pomocube mark, Make focus feel tangible, and Continue" width="180">

On first boot the device stays in onboarding until setup is explicitly
completed in the local web app. The three on-device pages introduce the cube,
show the setup network credentials, and direct the owner to the local URL and
six-digit PIN. The credentials page hands over to the PIN page when the browser
reaches the sign-in prompt, not when a phone joins the network, so the two
surfaces are always asking for the same thing. Wi-Fi selection, activity naming, orientation calibration, and
final confirmation are handled only in the browser, avoiding two competing
setup flows. The clock standby screen is not available before setup is
complete.

Touch initialization follows Waveshare's CST816S high-low-high reset sequence
and interrupt-driven event format. **CONTINUE** is shown as soon as the
controller responds; failures show **TOUCH STARTING** and retry every two
seconds. Serial Monitor prints `[touch] ready ...` after a successful start.

1. Tap **Continue** on the glass, then join the visible 2.4 GHz network it
   names - `POMO-CUBE-` and four hex digits from the board's MAC - using the
   password shown on the display. If touch does not come up within eight
   seconds the glass moves to the password by itself, so a touch fault cannot
   hide the one credential nothing else shows. The password stays on the glass
   while you do this. Once a
   device is on the network the heading above it changes from **JOIN WI-FI** to
   **JOINED** and the page adds the setup address; the cube moves to its PIN
   page only when a browser has actually reached the sign-in prompt, so a
   mistyped passphrase or a captive window that never opened still leaves the
   password where it can be read. During first-time setup the firmware begins in dedicated AP
   mode on channel 1 with 20 MHz 802.11 b/g/n compatibility and the validated
   11 dBm transmit ceiling. On the network step it temporarily adds station
   mode for a non-blocking scan while keeping the setup AP available. It reads
   the radio configuration back and will retry
   rather than accepting an accidentally hidden AP. Invalid saved AP security
   credentials are regenerated at boot.
2. Open `http://192.168.4.1/` if the captive page does not appear.
3. Open the browser wizard and enter the six-digit PIN. The sign-in page
   welcomes you and says how long setup takes. The wizard runs as five steps,
   numbered *Step 1 of 5* to *Step 5 of 5*: the network and the time; how the
   cube works; the four work sides; orientation calibration; and a practice
   session, which is the last step. Choose normal
   Wi-Fi from the detected networks (or use the hidden-network fallback), and
   check the time zone - preselected from the browser's own zone, by name or
   failing that by its January and July offsets.
   The clock (12- or 24-hour), the date order and the week start are
   preselected from the browser's language in the same way. All four sit in
   one **Time and date** card that names each in words - *Time zone*,
   *Clock* with an example time, *Dates* with an example date, *Weeks start
   on* - and says whether they were filled in from the browser. Tap
   **Change any of these** to open the fields.

   While you answer the habits and name the sides, the glass shows your
   choice running: side 1 counting down or up as you pick, then each side in
   its own colour as you type its name. It runs fast, a Pomodoro filling in
   ten seconds, and says *Preview*: nothing is timed or saved until you press
   **Save and continue**. The preview stays while you are on that step; tap the
   glass to see the PIN again. Switch on a reminder and the glass shows it
   once, the colour pulsing up and back with its icon and name, as it will
   over your timer.

   Once the browser is signed in, the glass names the step it is on - *Step 2
   of 5*, *How it works* - with the PIN underneath. While the network step
   tries your Wi-Fi password the glass says *Trying your Wi-Fi* and names the
   network, then *Wi-Fi joined* when it has.

   The **How the cube works** step asks three questions and then the reminders:
   - **Count down in Pomodoros, or count up until you stop?** Your answer is
     set on all four sides; *Some of each* leaves the choice to each side's
     own switch on the next step. Either way, the **Pomodoro** switch on a
     side's card changes that side alone, then or later on **Sides**.
   - **Keep the timer readable across the room?** *Yes* keeps a running timer
     at full brightness; *No* lets it dim once untouched. Afterwards this is
     **A running timer, once untouched** under **Settings**, which also has
     half and a quarter.
   - **Screen and battery**, as the same three named choices **Settings**
     offers, each described by how the timer and the idle clock look before
     what it costs in battery.
   - **Reminders**, each with its own switch and interval. They arrive as set
     here, and live under **Settings** afterwards.

   Then name sides 1-4. Each card already shows the timing you chose.
   **Start from a template** above the cards fills all four from one of five
   people - Student, Freelancer, Software developer, Researcher or Remote
   worker - and sets each side as a Pomodoro or a timer that counts up, leaving
   the minutes as they were. Client work, experiments and debugging count up;
   revision, admin and email are boxed into Pomodoros. Side 5 stays the break.
   The names are only a start: change any before you save.

   Saving the network step **tries the credentials** rather than taking them on
   trust: the cube adds station mode, attempts the join, and holds a checking
   screen until it has a verdict. A network that never answers, a password the
   network refuses, and a join that does not complete inside twenty seconds are
   reported separately, above the field, and the step is offered again. Only a
   successful join moves the wizard on. The cube then drops the station again and
   finishes setup on its own access point; the permanent switch still happens at
   the end.

   The cube joins **2.4 GHz networks only**. A router publishing one name across
   both bands may need a separate 2.4 GHz name; the "network not found" message
   says so.

   *Hardware-dependent, and untested on a board at the time of writing:* an
   ESP32 soft-AP cannot hold its own channel independently of a connected
   station, so raising station mode may move the setup network onto the router's
   channel and drop the phone watching the checking screen. The verdict is
   stored rather than only streamed, so rejoining the setup network and
   reopening the page shows the answer. This needs confirming on hardware.
4. The browser calibration step is guided: it asks for one numeral at a time,
   starting with side 4 face down so the screen faces the owner, then sides 1,
   2, 3 and the base. Rest the numeral it names on the desk and hold it still:
   after a second and a half steady on a face that side could be, the cube
   captures it by itself and the page moves on to the next. A wall offered for
   side 5, the base offered for sides 1-4, or a face another side has already
   taken is never captured; the live line says which, and so does the glass.
   **Capture side N now**, a small link under the live line, captures at once
   instead, and a refusal from it comes back to the same step with the reason
   above it.
   **Start again** clears the captures and returns to the first prompt. Use
   **Back** to revisit an earlier stage, or **Skip and use the
   standard layout** - a small line above the captures, after *Can't do this
   now?* - when the
   board is in the reference mounting (see [Mounting the board](#mounting-the-board))
   and manual calibration is
   unavailable. Skipping leaves the sides on an assumed map, so it is worth
   coming back to the orientation panel in settings.
   While that panel is open the cube's own screen follows it: it names the
   same numeral, warns when the wrong kind of face is down, and fills a thin
   rim round its edge while it holds, then says *Saved*. The page keeps the
   panel alive by asking about once every half second; with it closed, or left
   on another step, the glass goes back to setup.
5. **Try a session.** With the cube in your hand, one real session in five
   beats: **Start** (press **Start session**, turn side 1 down and let it
   settle), **Pause by lifting** (pick it up, set it back), **Glance** (pull
   down from the top edge for the clock, then push up or tap to go back),
   **Break** (rest it on break, side 5) and **End** (push up from the bottom
   edge, then **End**). The cube's own screen says what to do next - *Press
   Start session*, *Turn side 1 down*, *Lift the cube*, *Pull down for clock*,
   *Rest on break*, *Push up to end* - and the running face counts the beats,
   *Practice 2 of 5*, where it would say *Pomodoro* or *Open timer*. The page
   keeps a list of the five beats and marks the one you are on, moving on only
   when the cube has seen it, so you can put the phone down. The session ends
   on its summary card. **Nothing is saved.** A practice seen through counts
   the pull down and the push up as learned, so the running face does not go
   on teaching them. A Pomodoro takes its whole length to finish, so once the
   practice is over **See a Pomodoro finish** puts that screen on the glass for
   ten seconds whenever it is showing the clock. **Finish setup**
   ends the wizard, and **Skip, I'll learn as I go** does the same at any
   point; Back leaves the practice without finishing. If the page stops
   asking for a minute (the phone locked, or dropped off the setup network) the
   practice is dropped and the glass goes back to the PIN page; reopening the
   step starts it again.
   Finishing happens in the browser; there is no separate calibration or
   Finish action on the device, and the cube leaves its waiting screen by
   itself.
6. After setup, the captive AP stops and the cube uses station-only mode. The
   *Setup saved* page gives the cube's `http://pomocube.local/` address on a
   card of its own, with a note to bookmark it once signed in,
   the IP the router gave it when the password was tried (usually the one it
   gets again), and the PIN, and warns that the browser will ask for the PIN
   once more: the new address is a different site to it. Rejoin normal Wi-Fi
   and open either address, or read the IP from device-menu **WiFi status**
   without pressing it - two presses there turn offline mode on.

   If none of the saved networks connects for 30 seconds (or a stage of
   fifteen seconds each, with three or four saved), the setup network returns
   as a recovery path. It stays up for ten minutes, renewed while a phone is
   joined to it; after that the radio is switched off and the station is tried
   for 45 seconds every fifteen minutes (a little longer with three or four
   networks saved), so a cube left on through a router
   outage or a holiday is not listening continuously or advertising an unused
   setup network. A cube that is moved and then set down while it waits tries
   at once (no more than once a minute), so a cube carried to the office joins
   there within a minute rather than a quarter of an hour. The menu's Wi-Fi
   entry then reads *Retrying every 15m*, and a tap on it tries at once and
   raises the setup network for another ten minutes.

   When every saved network answered "not found" - the cube is somewhere none
   of them reaches - the standby face says **No known network here** in the
   row under the clock while the setup network is up, and **WiFi status** in
   the menu reads *No known network* above the setup network's name. To add
   the network where it is now, join that setup network from a phone with the
   password under **WiFi password**, open `http://192.168.4.1/`, sign in, and
   save it on **Device**. Opening the page also gives the cube the phone's
   clock if it has none.

   If your phone cannot see the setup network, tap **WiFi status** three
   times, quickly: the setup network comes up on its own, with the saved
   networks paused so it stays on one channel (see *The setup network on its
   own* below).
8. Open **Help** in the web app's navigation. That page draws the cube's six faces,
   every gesture, and every screen it can put in front of you, using your own
   side names and colours. It is the only place the swipes and the face view are
   taught - the running faces do not advertise them - so it is worth a minute
   before the first session.

The captive portal recognizes the standard Android, iOS/macOS, and Windows
connectivity probes. PIN entry is returned as a normal non-cacheable HTML page
rather than an HTTP authentication error. When credentials are saved, the cube
delivers a confirmation page before changing radio mode, avoiding a dropped
redirect. If a phone still refuses to show the portal, open
`http://192.168.4.1/` explicitly and temporarily disable automatic mobile-data
fallback for that Wi-Fi connection.

The default UK time-zone string is
`GMT0BST,M3.5.0/1,M10.5.0`. Change it for other regions. Until NTP has produced
a valid time, the device displays **SYNC REQUIRED** and stores timestamp `0`
rather than inventing a wall-clock time. The ESP32 RTC retains synchronised time
through deep sleep, but not through complete battery/power loss. The board
has no 32.768 kHz crystal (the schematic fits only the 40 MHz one, and routes
the chip's `XTAL_32K` pins out to the GPIO header as GPIO15 and GPIO16). Awake,
the clock is counted from the 40 MHz crystal; through deep sleep ESP-IDF keeps
it on the chip's internal RC oscillator, which drifts more than a 32 kHz
crystal would. How far it drifts in a day without a time server needs a board.

### University and office networks

Networks that sign people in with a username and password - eduroam, and most
university and company Wi-Fi - use WPA2-Enterprise, which the cube does not
support. Most such organisations run a separate network for devices that
cannot sign in (games consoles, smart speakers, printers), reached by
registering the device's MAC address on a self-service page. Look on the IT
service's pages for "device registration", "IoT" or "games consoles".

The cube's MAC is on **Device** as *Wi-Fi MAC address* (`AA:BB:CC:DD:EE:FF`) and,
whenever it is offline, under **WiFi status** on the glass as twelve hex digits
with the colons left out so the line fits the circle. It is read from efuse, so
it is right during first-time setup, before the cube has joined anything.
Register it, then give the cube that network's name and password. The **Help**
page has the same advice, with this cube's MAC in it.

Two cautions. The device network must be 2.4 GHz. And many of them isolate
devices from each other, so a laptop on the main network may not reach the
cube's pages: see the next section.

### The cube is online but my laptop can't reach it

The cube has joined the network and shows an address under **WiFi status**,
with *Can't open? See Help* beneath it, but the page will not open from a
laptop on the same Wi-Fi. That line is always there under the address: the cube
cannot tell from the inside whether anything can reach it, so it points to the
answer rather than guessing. This is usually
client isolation rather than a fault: many office and university networks let
every device reach the internet and none reach each other, which keeps one
person's laptop out of another's. The cube carries on keeping time and
recording sessions; only the web app is out of reach.

There are two ways round it:

- **A phone hotspot.** Save the hotspot as one of the networks on **Device**,
  in place of the office network if that one is saved, and join the laptop to
  the same hotspot when you want the web app. The cube tries every saved
  network in turn, so at home it still joins your own Wi-Fi.
- **The IT device network.** Ask IT for the network they keep for printers and
  other devices (the same one described in the previous section). Devices on
  it can usually reach each other, but not always: if the laptop still cannot
  open the page, ask whether that network isolates clients too.

The **Help** page in the web app has the same answer, and the **Device** page
points to it next to the cube's address.

### Time and time zones

The saved zone is installed at boot, so a cube restarted with no network keeps
local time once it has a clock, rather than running on UTC until NTP answers.
Without NTP any browser that opens a page offers its clock - on the cube's own
setup network as well, where the sign-in page is enough, so a phone can set a
cube that lost its clock with a flat battery away from any known network. A later browser
corrects a clock that only browsers have set if it differs by two minutes or
more; once a time server has answered, browsers are no longer asked. A timer,
session or overtime count started before the clock was known has its start
worked out from the uptime counter when the clock arrives, and one read off a
clock that is later corrected moves with the correction, so neither drops out
of today, the streak or the charts. Records already written are not changed.

**Clock**, **Dates** and **Weeks start on**, beside the time zone in
**Settings → Appearance**, decide how times and dates are written: a 24-hour
(*13:05*) or 12-hour (*1:05 pm*) clock, the day or the month first (*28 Dec*
or *Dec 28*), and a week from Monday or Sunday. The glass, every page, the
pictures on the Help page and the CSV's local times all follow them. On the
glass a 12-hour clock keeps its large digits and puts *am* or *pm* in small
type beside them. Week start sets where the weekly chart's weeks begin, the
dashboard's **This week** figure and the daily summary's `week_start` column.
The standby row's *of last 7 days* counts back from today, so it is the same
whichever day your week starts on.

The zone list covers UTC-11 to UTC+13, including half- and quarter-hour zones.
Mexico City keeps standard time all year (it ended daylight saving in 2022),
and the Azores keep EU summer time an hour behind Lisbon. Cairo, Jerusalem and
Santiago are listed: their rules change the clock at hours past 24, or at 24
itself, which newlib's `tzset()` does not document but its source accepts
(the host tests model it, and the hardware test plan checks it on a board).

## The web app's pages

Open `http://pomocube.local/` (or the address under **WiFi status** on the
cube's menu) and sign in with the six-digit PIN. The bar along the top has six
pages:

| Page | What it is for |
| --- | --- |
| **Today** | the live timer with **Pause**, **Resume** and **End session**, *Focused today* against your targets, the daily rhythm, today's sessions, the next marks, **View history** and **Set up focus**; on the first day of your week, last week's review |
| **History** | charts by week and activity, the year at a glance, patterns, recent sessions grouped by day, corrections and notes, the marks shelf, exports, import and **Delete history** |
| **Sides** | each side's name, colour, Pomodoro or open timing, break presets, gentle start, daily and weekly targets, rest days, and orientation calibration |
| **Device** | what the cube *is*: network, sensors, battery, time and memory, Wi-Fi, automation, security, restart, the diagnostic report and factory reset |
| **Settings** | how the cube behaves, in five folded groups (below) |
| **Help** | every face, gesture and screen drawn with your own sides, and the answers to common questions, with a search box |

**The timer from Today.** While a timer runs, the live card on **Today** has
**Pause** and **End session**; while it is paused, **Resume** takes Pause's
place. They do what the cube's own controls do, by the same rules as a phone
shortcut's `POST /control`, and need only this browser to be signed in. The
page never assumes the cube did it: it shows the cube's answer under the
buttons - *The cube has paused the timer.*, or why it could not, such as
*The cube's menu is open. Close it on the cube, then try again.* - and the
timer moves when the cube says it has. A refused command is not kept for
later. Starting a timer stays with the cube: you set a side down.

**On a phone's home screen.** The web app can sit on a phone's home screen
with the cube's own icon and open without the browser's bars. On an iPhone, in
Safari, select **Share**, then **Add to Home Screen**. On Android, in Chrome,
open the menu and select **Add to Home screen** (or **Install app**). It is the
same web app: it needs the cube on the network, as the browser does, and
signs in the same way. Some Android browsers add only a bookmark-style
shortcut for a site served over plain `http`, as the cube's is; it opens the
same pages.

**Searching Help.** The top of **Help** has a list of its sections, as plain
links that work everywhere. In a browser with scripts on, a search box sits
above them: type a word or two and the page narrows to the cards and answers
that mention all of them, opening the answers that match. **Esc** or an empty
box brings the whole page back.

### Settings

**Settings** is how the cube behaves. It is five folded groups, each saying
how it is set before you open it, and one **Save settings** button under them
keeps the lot:

| Group | What is in it |
| --- | --- |
| Appearance | light, dark or follow the time, larger text on the glass, Pip's cameos, the time zone, clock, date order and week start |
| Screen and battery | brightness and dimming, how a running timer dims, deep sleep, staying dark while carried |
| Timers | long breaks, the nudge after a long unbroken timer, and how a finish asks for an answer |
| Pausing and walking away | how long a paused timer can be picked back up, switching sides while paused, the idle guard, the inactive-session time and how the cube reads the desk |
| Reminders | the reminders, how often they arrive, and when they may come outside sessions |

Three things inside them are offered as named choices rather than as numbers,
because they are the values that only make sense set together:

| Choice | What it sets | Options |
| --- | --- | --- |
| Brightness and dimming | the three brightness levels, both dim delays, the off delay and the deep-sleep delay | Longest battery · **Balanced** · Brightest |
| How the cube reads the desk | the landing grace period and the hold that qualifies a side | Quick to notice · **Balanced** · Ignores knocks |
| How often the first three arrive | the stretch, water and screen intervals | Occasional · **Regular** · Frequent |

What each named choice sets:

| Brightness and dimming | Longest battery | **Balanced** | Brightest |
| --- | --- | --- | --- |
| Active brightness (of 255) | 30 | 60 | 200 |
| Idle clock level, once dimmed (of 255) | 1 | 3 | 10 |
| Idle clock dims after | 1 minute | 2 minutes | 15 minutes |
| Idle clock switches off after | 5 minutes | 10 minutes | 1 hour |
| A running timer dims after | 20 seconds | 1 minute | 5 minutes |
| Timer level, once dimmed (of 255) | 20 | 30 | 50 |
| Deep sleep after | 15 minutes | 1 hour | 4 hours |

| How the cube reads the desk | Quick to notice | **Balanced** | Ignores knocks |
| --- | --- | --- | --- |
| Wait before a new side starts timing | 2 seconds | 3 seconds | 8 seconds |
| Hold still before a side counts as chosen | 0.4 seconds | 0.8 seconds | 2 seconds |

| How often the first three arrive | Occasional | **Regular** | Frequent |
| --- | --- | --- | --- |
| Stretch break | every 60 minutes | every 30 minutes | every 20 minutes |
| Hydration break | every 90 minutes | every 30 minutes | every 30 minutes |
| Screen break | every 30 minutes | every 20 minutes | every 15 minutes |

The bold entry is the shipped configuration, so a cube that has never been
configured reads as a name rather than as *Custom*. Every underlying number is
still there under **Advanced** with its own range and explanation; move one and
the choice above reads *Custom*, and the disclosure arrives open so the reason
is visible. Picking a named choice again replaces what you set. Nothing extra is
stored for any of this — a choice is read off the fields you already had.

**Screen and battery** decides when the glass dims and when it switches off.
On **Balanced**, with nothing running, the clock dims after 2 minutes and the
screen switches off after 10. A running timer dims after a minute, to 30 of
255 - a level that still reads at a glance across a desk - and never switches
off. Dimmed, it keeps the full timer face, seconds and all, so you can read it
at any moment. A touch on the dimmed timer only brightens it; it does not
pause it. A paused timer dims on its own face and switches off with the clock. A
finished Pomodoro stays bright for 5 minutes and lit for at least half an
hour. A touch, picking the cube up or turning it to another side brings
the screen back, and the touch that wakes it does nothing else. With the
screen off the cube is still awake and on the network; only the backlight and
the panel are resting. Set **Switch the screen off after** to 0 under
**Advanced** to keep the clock lit at the dim level instead.

**Dimmer at night** (off on a new cube) scales every brightness the cube uses
to a quarter, half or three quarters between **Night from** and **Night
until** (22:00 to 07:00 on a new cube): the timer, the clock, a dimmed glass,
and a finished Pomodoro's flashes, which rise to a softer peak. The cube has
no light sensor, so this follows the clock, and without the time it does
nothing. The lowest levels never scale below 3 of 255.

Three things are deliberately outside the choices. **Deep sleep when idle**
is its own switch, because it is the only setting that takes the cube off the
network. It is on for a new cube: after **Deep sleep after** (an hour on
Balanced) with no session open, the cube sleeps, drawing almost nothing, and a
tap on the glass restarts it to the standby clock. It never sleeps while a
timer runs. If a tap ever fails to wake it, press RESET on the board.
**When plugged in** (*Livelier* by default) is what the cube does on USB
power, where the battery is paying for nothing: Pip moves more smoothly and
looks about with tiny resting eye movements, a running timer stays at its
active brightness, the radio stays awake so the cube answers at once, the
dashboard updates every two seconds rather than five, and the cube never deep
sleeps. The screen still goes off after its delay, so a dark room stays dark.
*Same as on battery* turns all of that off. The cube cannot see the cable, only
the charge, so it notices power a few minutes after it arrives and its leaving
within a minute or two; the Device page says *On USB power* while it believes
it is plugged in.
**Stay dark while carried** (on) holds the glass dark in a bag; see
[Carrying the cube](#carrying-the-cube).
A new cube starts in the dark appearance. **Appearance** is *Light*, *Dark* or
*Follow the time*: light from the **Light from** time (07:00 on a new cube)
and dark from the **Dark from** time (19:00), changing on the glass with the
same brief dip as any change between paper and ink, and on these pages the
next time one loads. Until the cube knows the time, Follow the time is dark.
The menu's **Appearance** entry steps through the three; under Follow the time
it reads *By time*. **Pip notices the day**, beside **Buddy cameos**, lets Pip
look up when a side's daily target is met (once a day for each side) and hop
when a timer earns a mark; it needs Buddy cameos on.
**Time zone**, **Appearance**, **Larger text on the glass**, the clock
format, the date order and the day a week starts sit together under
Appearance, since all of them answer how the glass reads in the room it is
standing in.

### Device and Sides

**Device** is what the cube *is*: network, sensors, power, time and memory,
with **Sync time now** beside the clock. Under them come a link to the focus
link's setup, then the folded groups:

| Fold | What is in it |
| --- | --- |
| **Wi-Fi** | the saved networks (up to four), the cube's name on a router and its MAC address |
| **Automation** | the webhook and the control token |
| **Security** | a new PIN, or a new PIN and setup password |
| **Signed-in browsers** | each browser signed in, with **Sign out** |
| **Restart** | **Restart cube**, which closes and saves a running timer first |
| **Firmware update** | installing a release's `-app.bin`, what the last update did, and the release notice - see [Updating the cube](#updating-the-cube) |
| **Back up or restore your settings** | under *Keeping your settings*; see below |
| **Diagnostic report** | under *Reporting a problem*; see [Reporting a problem](#reporting-a-problem) |
| **Factory reset** | under *Starting over*; see [Factory reset](#factory-reset) |

Each opens by itself when it is showing the result of what you just did.

**Keeping your settings.** **Download settings** saves one file,
`pomocube-settings-<date>.json`, holding every side's name, colour, timing,
targets and break presets, the rest days, the reminders, the screen and power
figures, the appearance, the clock and time zone, quiet hours and the webhook,
with the settings schema it was written under. It never holds the PIN, the
setup password, Wi-Fi networks or their passwords, the focus link or control
tokens, or the orientation calibration, which belongs to the board. **Restore
settings** reads such a file back: every value is checked on the cube as the
forms check it, and if any one fails nothing changes and Device names the
field. A backup from 2.1.1 or any later firmware up to the cube's own
restores; one from newer firmware is refused rather than guessed at, and so is
a file over 8 KB. Restoring replaces the settings
listed above and keeps the rest, so you stay signed in and on the same
network. Keep the file somewhere private: it carries your side names and the
webhook address.
Naming the sides, their colours, targets and break
presets, and orientation calibration are all on **Sides**. **Set up focus**,
at the foot of **Today**, opens the focus link's setup guides for a computer, an
iPhone or anything else that can read it.

**Daily targets** sit at the foot of each side's card on **Sides**. The ring at
the top of the page is the day those targets add up to, one slot per side in
its colour, and it changes as you edit, before you save. On each card, the
buttons either side of the minutes box step the target: on a Pomodoro side
they are round **−** and **+** and step by one Pomodoro - that side's work
length; on a side with Pomodoro off they read **−15** and **+15**. The box
still takes any number you type. The small ring at the start of the row is
that side's share of the day's total target; point at it to have that said. Untick **On** to leave a
side out of the day altogether: its minutes are kept, but the dashboard, the
rim on the glass and the **Today** menu entry stop counting it. **Save sides**
saves the targets with everything else on the page.

**Weekly targets** sit under each side's daily target, for work that does not
happen every day - *Invoicing, 2 h a week*. Tick **On** and the minutes box
appears; give the minutes (30 to 10080). A weekly target is shown as a small ring per side on Today's
**This week** figure and in History's weekly table. It is not on the glass:
the rim stays the day's, so a side with only a weekly target is not on it.
Switching one off keeps its minutes for next time.

**Rest days** are the row of weekdays under the day's target ring. Tap the
days you do not plan to work, and each fills in mint; tap one again to make it
a working day. On a rest day no target applies to any side: the
rim on the glass is the plain line, **Today** in the menu says *Rest day*, and
the dashboard says so in place of the day's rings. If you do nothing on a rest
day your streak carries on past it, and it is left out of the *5 of last 7
days* count. Anything you do on a rest day still counts, towards your totals
and towards your streak. The best streak the cube had already kept before
rest days arrived (1.7) stays as it was counted; a longer run replaces it.

The cube's own **Screen** menu entry cycles the same three brightness choices,
and its line names the one in force.

## Side numbering

Every side number is fixed by one reference pose: **hold the cube so the glass
faces you and the interface reads upright.** From there the numbering is:

| Side | Where it is in the reference pose | Role |
| --- | --- | --- |
| 1 | the wall on your left | activity |
| 2 | the wall above the glass | activity |
| 3 | the wall on your right | activity |
| 4 | the wall below the glass, which the cube rests on in this pose | activity |
| 5 | the base, directly behind the glass | break selector |
| 6 | the glass itself | never an activity |

```
                     side 2  - the wall above the glass
                   _______________
                  |               |
   side 1         |               |         side 3
   the wall       |    glass 6    |         the wall
   on your left   |               |         on your right
                  |_______________|
                     side 4  - the wall below the glass

              side 5 - the base, behind the glass
```

"Side N" always means the face carrying the printed numeral N, and a side is
selected by resting that face on the desk. Resting on sides 1-4 leaves the
screen upright and facing you; resting on side 5 leaves it horizontal and facing
the ceiling, which is break mode. Side 6, the glass, is deliberately not a side:
placing the cube screen-down matches nothing and pauses tracking.

### Glass down to sleep

Lay the cube on its glass and leave it there for about three seconds after it
settles, and it goes to sleep - the same sleep as **Sleep now** on the menu.
Turn it back over and tap the glass to wake it.

- **With a session open** it does not sleep: the timer pauses, as it always
  has on the glass, and the screen goes dark. Pick the cube up to carry on. If
  the session closes by itself while the cube is still face down (after
  **End an inactive session after** in Settings), the cube then goes to sleep.
- **With Deep sleep when idle off** in Settings, the screen goes dark instead
  and the cube stays on the network, its web app still reachable.
- **If it will not sleep** - a glass resting on metal, say, can look like a
  finger to the touch screen - the screen stays dark and the cube stays awake.
  It does not keep trying until you pick it up and put it down again.
- It does nothing during setup or calibration, or while a reminder is on the
  glass; it acts once they have finished.

## Mounting the board

The board sits behind the glass with its **USB-C edge towards side 3**, the
wall on your right when the glass faces you and the text is upright, so the
opposite edge faces side 1. That is the reference mounting the standard layout
assumes, confirmed on a built cube.

Calibration exists because of this step. The motion sensor is soldered to the
board, so the cube can only tell which way the board is lying, not which
numeral is printed on the face underneath it. Turn the board a quarter turn in
the body and every wall moves along by one, so each side would start its neighbour's
activity. Any mounting works once calibrated, because a capture stores what the
sensor actually measured; only **Skip and use the standard layout** depends on
the reference mounting. Calibrating is still the surer choice: it takes a
minute and checks your own build rather than assuming it. The screen turns itself
upright from gravity whatever the mounting, so upright text does not prove the
sides are right.

Fix the board so it cannot shift. If it moves in the body, or you rebuild the
cube, calibrate again from **Sides**.

## Orientation calibration

The cube learns which printed numeral is which face by being shown each one in
turn. Setup does this once; redo it from **Sides** if a side ever starts the
wrong activity.

1. Open the web **Sides** page, or setup step 4 on a new cube.
2. Under **Orientation calibration**, press **Recalibrate** if a
   complete map is already stored. The panel then asks for one numeral at a
   time, in the order 4, 1, 2, 3, 5.
3. Rest the numeral it names on the desk and hold it still. The live line says
   when the wrong kind of face is down, checking wall against base only,
   because which numeral sits where is what the capture is about to measure,
   and when the face is one another side has already taken.
4. After a second and a half steady, the cube captures the side by itself and
   the panel moves to the next numeral; **Capture side N now** does it at
   once. A reload resumes at the right face rather than starting again.

While the panel is open the glass names the same numeral, says when the cube
is still enough to read, and fills a thin rim round its edge as it holds:

<img src="images/glass/calibrating.png" alt="The glass during calibration: Calibration, Side 1, the wall on your left, Hold it still, Captures by itself" width="180">

## Operation

<img src="images/glass/standby.png" alt="Standby: the Wi-Fi mark, the date, 2h 15m focused today, the time, 4 day streak and Start session" width="180">
<img src="images/glass/running.png" alt="A running Pomodoro: the activity name, the time left, Tap to pause and hold for menu, with the ring filling and the swipe grabbers top and bottom" width="180">
<img src="images/glass/paused.png" alt="A tap-paused timer with Resume and End" width="180">

- Clock standby shows the date, the time large in the centre, a Wi-Fi mark
  above the date and a **Start session** button below it. Above and below the clock sit the
  day's two figures - *2h 15m focused today* and *3 day streak*. Pressing the
  button asks **Ready to start?**; confirm with
  **Start** or dismiss with **Cancel**. After **Start** the glass asks you to
  **Pick a side**: set the cube down on the side you want and leave it there
  for a second and a half, and that side begins - so the tilt of the cube as
  you press no longer starts a break by mistake. **Cancel** on that screen
  takes Start back and saves nothing.
- On the break selector - the four presets or your own length - a swipe up
  from the bottom edge asks **End this session?**, so a session left on its
  base can be ended from the glass without turning the cube. A tap anywhere else on standby does
  nothing: the face used to answer a tap anywhere, which meant every long press
  on it raised the start question on its way to the menu. A focus session can
  contain as many work timers, Pomodoros, and breaks as needed.
- The standby figures count tracked work only: breaks and the idle time inside a
  session are excluded, and a timer that runs across midnight gives each day the
  minutes that fell on it - a Pomodoro from 23:40 counts twenty minutes to
  yesterday and five to today, so working late shows up tonight. Each record
  keeps the zone it was written in, so changing zone leaves past days where they
  fell. The dashboard uses the same rule. The dashboard's *Focused today* hero
  is the same figure by the same rule, so the glass and the browser agree; the
  session wall time that carries pauses inside it sits underneath, labelled. The
  ring beside it fills towards the sum of the daily targets of the sides that are
  switched on, and reads 100% once the day's targets add up. The glass carries
  the same targets round its rim on standby: each counted side owns the
  quarter of the rim beside its own wall - the wall above the glass at the
  top, whichever way the cube stands - and the quarter fills clockwise in that
  side's colour as you work towards its target. A side that passes its target
  fills its quarter and stops - extra time on one side never spills into the
  next. With no target switched on, or on a rest day, the rim is the plain
  hairline. A day counts once it holds a minute of work. A run of three days or
  more reads as a streak (*3 day streak*), and it holds until a working day
  passes without any, so it still reads that first thing in the morning. A rest
  day with nothing done does not break it and is not counted in it. Below three
  days, or after a gap, the row reports the week instead - *5 of last 7 days*,
  with rest days you did not work left out, so *5 of last 5 days* on a Monday
  after a weekend off - so one missed day does not turn a good fortnight into
  "no streak". Neither figure is drawn before the clock has been set - they
  appear once NTP answers.
- Clock standby and both paused screens follow the resting face like the timers
  do, so the cube can be left on — or held on — any of its four walls and still
  read upright. Resting on the base or
  the glass leaves the panel horizontal, where gravity gives no "up" to follow,
  so it keeps the turn it already had.
- When the cube rolls onto another wall, the picture swings round with it and
  settles upright in about a quarter of a second, rather than jumping. Taps
  answer the new way up straight away.
- Timers start only inside a session: press **Start session** on the standby
  clock first. Setting the cube on a side with no session open starts nothing.
- Keep the cube stable for the provisional threshold. Moving earlier discards
  the provisional session; after it is established, all time from initial
  placement is retained.

  <img src="images/glass/provisional.png" alt="The settle count: the activity name, Starting in, and Tap to cancel" width="180">
- **Changed your mind?** While the glass counts *Starting in 3*, tap anywhere
  to cancel - it says *Tap to cancel* under the count. Nothing is saved. For
  three seconds afterwards nothing starts; then another side starts as usual,
  and the side you cancelled on starts again once you lift the cube and set it
  back down.
- **How touch works.** A tap acts when your finger lifts, on every screen, so a
  hold or a swipe never presses anything on its way. A drag that a screen gives
  no meaning does nothing - it is never taken for a tap. A long press is about
  0.7 s. Buttons answer a little outside their edges, and change colour the
  moment your finger lands so you can see the press was felt. A press in the
  first quarter second of a new screen is ignored, so a double tap on **Start**
  cannot pause the timer it just started.
- Tap a running timer to pause it. The paused screen offers **Resume** and
  **End**, and only **Resume** starts it again: a tap elsewhere on the glass,
  or a knock on the desk, leaves it paused. Turning the cube to another side
  asks before starting that one. Ending appends the actual tracked duration to history and
  shows a saved confirmation without silently starting another timer on the
  same face; turn to another activity, or tap to go again on the same one. A
  tap-paused timer stays on screen and never sleeps. Provisional timers ignore
  the tap, because they are still settling.
- **A session, start to finish.** A session runs from **Start** to **End**.
  Inside it, whichever numbered side is on the desk runs its own timer, and
  each timer is saved to history as it finishes; ending the session saves
  the one still running. **Help** opens with the whole sequence drawn as a
  strip of the screens you will meet, and the dashboard shows the same strip
  until your first timer is saved.
- **Show on the cube.** On **Help**, *Pomodoro complete*, the *Break
  selector* and *Session ended* each have a button that puts that screen on
  the glass for ten seconds, so you can see the real thing without waiting
  for it. It works only while the cube is showing its clock with no session
  open; otherwise the page says why. Tap the glass to bring the clock back
  sooner. Nothing is started or saved.
- Everything below is drawn, with your own sides on it, under **Help** in the web
  app. Read it there if you would rather see the gestures than read about them.
- Swipe down from the top of the glass while a timer runs to see the clock
  without stopping it. The standby face appears — time, date, Wi-Fi mark and
  the day's two figures — with a small chip in the activity colour showing the
  same digits the timer was showing. The timer keeps running and keeps counting
  the time; tap anywhere, or push up from the short bar at the bottom, to go
  back to it. The swipe is offered from running
  work, open-ended and break timers and from a tap-paused timer: not from a
  provisional timer, which is still settling, and not from a timer paused by
  being picked up. The short bars at the top and bottom of a timer mark where
  the two pulls start. Until you have used each swipe twice, a running timer
  takes turns showing *Pull down for clock* and *Push up to end* in place of
  *Tap to pause*, four seconds each, and a moment after it appears it bounces
  twice each way - a short dip showing a sliver of the clock above, then a
  short lift showing a sliver of the end question below - at most once every
  two minutes. Any touch stops the bounce where it is.

  <img src="images/glass/glance.png" alt="The clock glance: the standby face with the running timer's figure in a chip where Start session would be" width="180">
- **Lines for a new owner.** While you are new to the cube a few screens say
  one thing more: *Set it back to resume* when you pick a timer up, and
  *Session still open* on the Saved and Break over screens. Each goes for good
  once you have done what it says twice, and a restart does not bring it back.
- Swipe up from the bottom of the glass while a timer runs to end the whole
  focus session. The swipe asks rather than ends: it raises *End this session?*
  with **Continue** and **End**, and states the tracked time that ending would
  write to history, so you can see what you are about to save. The timer carries
  on running behind the question, so declining costs nothing and no worked second
  is lost to thinking about it. Confirming is the same ending as **End session**
  in the device menu — the running timer is closed and recorded, then the cube
  shows what the session added up to and returns to standby. Only the two
  buttons answer; a press on empty space does nothing. Pulling down from the
  short bar at the top is the same as **Cancel**. The gesture is offered
  from the same screens as the clock glance.
- **When a session ends** - from the menu, the swipe up or a shortcut - the
  glass shows *Session ended* with the time you focused and how long the
  session was open (*1h 42m focused, in a 2h 5m session*).

  <img src="images/glass/session-ended.png" alt="Session ended: 1h 42m focused, in a 2h 5m session, and Tap for the clock" width="180">
 The difference is
  pauses, moves and waiting, which never count. The clock comes back after 15
  seconds, or straight away if you tap. Turning the cube to a side starts a new
  session from here just as it would from the clock. A session the cube closes
  by itself - after the inactivity timeout or on a flat battery - goes straight
  to the clock.
- Every swipe follows your finger. Drag slowly and the clock, the end question
  or the next view moves with you; let go before it is halfway and it slides
  back, so a slow drag is a way to peek without changing anything. A quick flick
  goes all the way.
- Drag across the middle on a running timer or on standby to step through four
  views: the timer or the clock, the face, your hour marks and your Pomodoro
  marks. Drag left for the next view and right for the one before; past the last
  you come back round. Four dots at the foot of the glass show which view is up.
  Double tap to open the face, or from any later view to go straight back to the
  timer. The face follows your appearance: on ink in dark, and on paper in
  light, drawn in ink with the activity's colour round its eyes. Sliding between
  the timer and the face in dark, the ring and the activity's name stay still
  while the face slides in inside the ring; otherwise the whole screen slides.
  The marks views are on ink in both appearances. On those screens a single tap
  waits a quarter of a second after you lift, in case a second one follows.

  <img src="images/glass/face.png" alt="The face view on paper: Pip, the activity name and the time put in" width="180">
  <img src="images/glass/marks.png" alt="An hour-marks view on ink: the Diamond crystal and the day it was earned" width="180">
- The cube remembers whether you left the timers on the digits or on Pip, and
  standby on the clock or on Pip, and opens each on that next time - after a
  pause, a break or a restart too. A new cube starts standby on Pip and the
  timers on the digits; if you have had your cube since before this, both stay
  on the digits until you choose otherwise. The marks views are not
  remembered: leave a screen on one and it opens on the view before it. To
  reach standby's Start button from Pip, double tap.
- On a marks view, drag up or down from the middle to browse: up for older
  marks, down for newer ones, and once more down from your latest for the next
  mark, dimmed, with how far there is to go. That drag does not slide; the mark
  changes in place. A drag from the very top or bottom of the glass still opens
  the clock or ends the session. No gesture is a wake
  gesture: the first press after the cube wakes is consumed as the wake.
- Picking up the cube pauses tracking, and the paused screen keeps the timer in
  front of you: the activity name, the figure frozen where it stopped, and the
  ring at the point it reached. Return it to the same side within five minutes
  (**Pick a paused timer back up within** under Settings → Pausing and walking
  away: 1, 2, 5, 10 or 30 minutes) and it carries on once it is sitting on the
  desk; held still in your hand to read, it stays paused. A break you start
  from *Pomodoro complete* belongs to the side you were working on as well as
  the break side, so picking the cube up to press *Start break* and setting it
  back down where it was carries the break on. When that break is over, the
  cube waits on that side until you tap or pick it up and set it down again. A single nudge, a knock
  on the desk or a firm tap or swipe on the glass is not a pick-up and leaves
  the timer running on whichever view you are on; a lift that lasts a moment,
  a few quick nudges in a row, or tipping the cube off its side all pause it.
- **Turning a running timer to a different side is one movement.** While the
  cube is in your hand for a turn, the running face stays as it is, frozen -
  time in the hand is never counted. Held longer than a second and a half, it
  changes to the paused screen. Set down on another side, the glass goes
  straight to that side's count - *Reading*, *Starting*, *in 3*, *Tap to
  cancel* - and then to its timer. Only then is the first timer closed as
  switched and written to history, ending where you picked it up.
  - **Tap the count** to cancel it: the first timer comes back, paused by the
    tap, and asks *Start Reading?* while the cube rests on the new side.
  - **Pick the cube up again** before the count ends and the first timer comes
    back paused in your hand: set it back on its side to carry on.
  - The count is the **When a running timer is turned to another side,
    switch** setting under Settings → Pausing and walking away: the usual few
    seconds, 10 or 30. With *Only when I press Start* there is no count; the
    paused screen asks *Start Reading?* instead.
- A **tap-paused** timer is never switched by itself, because you stopped it on
  purpose. Turned to another side it asks — *Start Writing?* — with **Start** and
  **End**, and waits as long as you like.
- Turning a running timer onto the base opens the break selector at once; the
  first timer is closed as switched when you choose a length, and set back on
  its own side it carries on. A tap-paused timer on the base asks *Start a
  break?* and **Start** opens the break selector. Resting on a side you have switched off offers no button and says
  the side is off, leaving the held timer untouched.
- After five minutes away, returning to the timer's **own** side asks instead of
  resuming: tap **New timer**. Placed on a face, it closes the old timer and
  starts that face's activity; tapped while the cube is still in your hand, it
  closes the old timer and waits for you to put the cube down, since time in the
  air is never counted. A different side is always asked about by name, however
  long you were away.
- The tap-paused question and the away prompt run no clock of their own, but the
  focus session's inactivity
  timeout still does. A question left standing past that timeout — 30 minutes by
  default — ends the session and writes the held timer as interrupted, the same
  as any other stretch without a running timer.
- <img src="images/glass/break-length.png" alt="The break selector: four presets in minutes, 5, 15, 30 and 60, and Custom" width="180">

  Side 5 opens the break selector as soon as the cube rests on it - no
  countdown runs until you choose a length. The four
  presets show their minutes; **Custom** opens − and +, which step five minutes
  (one below five) and repeat when held, moving fifteen at a time after a few
  steps. **Back** returns to the presets.
- Every finished screen is answered by turning the cube: after a saved timer,
  after a completed Pomodoro, and after a break, turning to an activity starts
  it. A tap does the same thing again - another timer on that side, or another
  break.
- A completed Pomodoro never rolls into the break by itself. The screen fills
  the ring in the activity colour, flashes between dark and light twice a
  second for five seconds to catch your eye (a finished break flashes twice,
  slowly, so you can tell which it is from across the room), and at first shows only **Complete** and the
  activity's name, big enough to read from your chair, with *Tap or lift for
  choices* beneath. Pick the cube up or tap
  it (either does the same) and the choices appear; that first tap never
  starts anything. It then waits —
  for as long as you leave it — offering **Start break** and **+5 minutes**.
  **+5 minutes** runs five more minutes on the same activity instead of taking
  the break and comes back to the same prompt, as often as you like. Time spent
  looking at the prompt is not tracked against anything unless you ask: after a
  minute **Keep +Nm** joins **+5** in the lower row, counting up from the bell, and a
  press files those whole minutes as their own work record - started at the
  bell, not counted as a Pomodoro or towards the long-break cycle. The count
  then starts again from the press; history and the export give it the status
  `kept`. Taking the break or turning to another side
  leaves the overtime unrecorded, and it is capped at 99 minutes; the session
  does not time out under it before then. Work never restarts
  automatically after a break.
- The finished timer is written to history the moment it reaches its target,
  before the prompt appears, so nothing is lost if the cube is reset while it is
  waiting. That does mean an extension is a separate five-minute record on the
  same activity rather than an enlargement of the one before it: a 25-minute
  Pomodoro extended twice is 35 tracked minutes across three timers, not one of
  35 - and only the first is a Pomodoro. An extension is written with the mode
  `extension`, so the dashboard and the exports never tally it as another
  finished Pomodoro.

  <img src="images/glass/pomodoro-complete.png" alt="Pomodoro complete with its choices up: the long-break dots, Complete, Start break and +5 minutes" width="180">
- The standby face carries the time, date, a Wi-Fi mark (the usual Wi-Fi fan
  on the network, with more of its arcs lit the stronger the signal; off it,
  the arcs go grey and a small red cross takes the place of the dot, so the
  shape and not only the colour says which), the **Start
  session** button and the day's two figures. It no longer prints the device
  PIN: that is on the onboarding page and under device-menu **Device PIN**, and
  the browser's sign-in page says where to find it. Below 20% battery a small
  battery mark appears beside the Wi-Fi mark at the top, in the same red,
  and stays until the cube is charging; device-menu **Battery status** then leads with
  the time left, such as *About 3 hours / 64%*, or with the percentage while
  there is no estimate yet (*64% / Estimating*, *64% / Charging*). Revealed over a running
  timer by the swipe, the same face swaps the button — which would be a false
  offer while a timer runs — for the timer's chip, and changes nothing else.
- An open-ended timer's ring orbits a short arc once a minute instead of
  filling. A filling ring means progress towards a target, and the old one swept
  a full circle every hour - at 59 minutes it was indistinguishable from the
  solid ring that means "finished".
- Long-press the display for the menu. It opens on **Sleep now**, or on
  **Screen** while a session is running. Tap an entry on the rim to select it.
  Moving the cube does not close the menu, but any movement - a turn on the
  desk as much as a lift - pauses a running timer behind it, as it would
  without the menu, and setting the cube back down resumes it. Turning the
  cube does not step through the entries. Keep holding after the menu opens and,
  after a moment, the ring
  empties and fills again from the top over three seconds; let
  go once it is full and the cube sleeps. A running session is ended and saved
  first, and the glass says so in red while the ring fills. Let go sooner, or
  slide your finger off, and the menu stays as it was. This only works with
  sleep turned on in Settings. The two credentials
  show as soon as you select them. The menu closes after a minute
  without a touch, back to whatever it opened over, so a cube left with its
  menu up on a shared desk does not keep it there. **Today** reads the day
  against your targets - *3h 10m of 5h 30m* and *2 of 3 targets met* - from
  the counted sides only. Tap the middle to step through your sides one at a
  time: each shows its name, its time today against its own target (*1h 20m
  of 2h*, *Target not met yet*), or its time alone with *No daily target*. On
  a rest day the day and each side give their time with *Rest day*.
  The tap after the last side brings back the day, and selecting Today again
  always opens on the day. **Device PIN** shows the PIN and *Tap for QR code*; tap
  the middle for a QR code your phone can scan to open the web app, with the PIN under it, so you
  need not type the address. Your phone must be on the same network as the
  cube. Offline, the tap reads *Not on a network*. Tap anywhere to put the
  code away. **About** shows the firmware version. Tap it once
  for a code your phone can scan, which opens the help on the installer site -
  useful when the cube's own web app cannot be reached; tap anywhere to put it
  away. Tap it twice, quickly, to restart the cube: a running session is closed
  properly first, and the glass reads *Restarting*. **Restart** on the
  **Device** page does the same, and so does the board's RESET key where your
  case leaves it reachable. **Appearance** sits beside brightness
  because it answers the same question - how the glass should look in the room
  it is in - and a press toggles it, taking effect on that repaint. Its line
  prints a sun and **Light** or a moon and **Dark**, the marks this setting
  carries everywhere; when a message stands in that row instead, it stands
  there alone. The entries sit around the rim as twelve segments, one icon
  each, running clockwise from the top; tap one and it fills, and its name and
  current value appear in the middle. Press the middle to act on it. Only the
  entries that do something need a press - the rest are readouts, and selecting
  one is all it takes to read it. Each one that takes a press says what it does
  in a muted line under its value. Each entry's touch area reaches further in
  than its segment is drawn, in line with it, so a tap that falls short of the
  ring still selects the entry you were aiming at rather than pressing whichever
  one was already chosen. Regenerating the PIN and syncing the
  clock are not on the cube: both are on the web app's **Device** page (under
  **Security**, and **Sync time now**). Reminder intervals are on **Settings**
  and side names on **Sides**. Ending a focus session records its full wall
  time, including time spent paused or waiting, and returns to the clock.
  Long-press again, or tap **Close** at the top of the middle, to close the
  menu.

  <img src="images/glass/menu.png" alt="The menu: twelve icons round the rim, End session selected at the top, Close above the entry's name and Tap twice to end below it" width="180">

  The twelve entries, clockwise from the top:

  | Entry | What it shows | What a press in the middle does |
  | --- | --- | --- |
  | **End session** | *Session running* or *No session* | two presses end and save it |
  | **Sleep now** | *Ready*, or *Disabled in settings* | two presses send the cube to sleep |
  | **Screen** | the brightness choice in force and its level, such as *Balanced 60/255* | cycles Longest battery, Balanced and Brightest |
  | **Appearance** | a sun and *Light*, or a moon and *Dark* | switches between them |
  | **Reminders** | `Off`, `On, none set` or `On, 3 reminders` | switches the reminders' master switch |
  | **WiFi status** | the address; offline, why, with the MAC; *Radio off* in offline mode | two presses turn offline mode on; one turns it back off |
  | **WiFi password** | the setup network's password | - |
  | **Battery status** | time left and charge, such as *About 3 hours / 64%* | - |
  | **Storage** | how full the history store is and the space left, such as *Under 1% full* over *888 KB free*; measured each time the menu opens | - |
  | **Device PIN** | the six-digit PIN | shows a code for the web app's address, with the PIN under it |
  | **About** | the firmware version | - |
  | **Today** | the day against your targets, such as *3h 10m of 5h 30m* | steps through the sides, each against its own target, then back to the day |

- **Sleep now** and **End session** each take two presses, and say so - *Tap
  twice to sleep*, *Tap twice to end*. The first press arms
  the entry and the line under it reads *Tap again to sleep* or *Tap again to
  end*, the second acts,
  and the entry's own segment turns the pale red of the danger register while it
  is armed. Selecting another entry, or leaving the menu,
  disarms it. While a focus session is running the menu opens on **Screen**
  rather than **End session**, so the entry that closes your session is never
  under the first press in the middle of the glass.
- Holding the glass to open the menu no longer leaves the screen changed behind
  it. The touch controller reports a tap on first contact and the hold a moment
  later, so a hold also fires the screen's tap action; closing the menu returns
  you to the screen as it was before that tap, not to the paused timer the hold
  incidentally produced.
- If no timer is active, a focus session ends automatically after 30 minutes
  by default. **End an inactive session after**, under Settings → Pausing and
  walking away, offers 15 minutes, 30 minutes, 1 hour, 2 hours or 8 hours. Active
  work and break timers never expire through this rule.

### Habits around a timer

These are under **Timers** and **Pausing and walking away** on Settings (gentle
start is on **Sides**), and `/help` names each one's current setting. In the
table they are named as the page labels them:

| Setting | Where | Choices | Default |
| --- | --- | --- | --- |
| **Offer a long break** | Timers | Never, or every 2 to 6 Pomodoros | every 4 Pomodoros |
| **Long break length (minutes)** | Timers | 5 to 60 | 15 |
| **Suggest stepping away after one unbroken timer of** | Timers | Never, 1 hour, 90 minutes, 2 hours, 3 hours | Never |
| **Flash every minute from the start** | Timers | on or off | off |
| **Quiet hours**, with **Quiet from** and **Quiet until** | Timers | any two times of day | off; 22:00 to 07:00 when on |
| **Pick a paused timer back up within** | Pausing and walking away | 1, 2, 5, 10 or 30 minutes | 5 minutes |
| **When a paused timer is set down on another side, switch** | Pausing and walking away | After the usual few seconds, After 10 seconds, After 30 seconds, Only when I press Start | After the usual few seconds |
| **Ask whether an open timer is still in use after** | Pausing and walking away | Never, 30 minutes, 45 minutes, 1 hour, 90 minutes, 2 hours, 4 hours | 90 minutes |
| **End an inactive session after** | Pausing and walking away | 15 minutes, 30 minutes, 1 hour, 2 hours, 8 hours | 30 minutes |
| **Gentle start** | each side's card on Sides | on or off | off |

A value that is not in a list - one set through **Advanced**, say - is shown as
its own choice and kept, rather than rounded to the nearest one on offer.

- **Long breaks.** Dots on the
  finished-Pomodoro face count the cycle; on the last one the primary button
  reads *Long break*. Only Pomodoros started from a side count - a +5 extension
  or a gentle start does not. The count belongs to the session. Turned to the
  break side while a long break is owed, the selector puts the long break first,
  in the primary style, under the eyebrow *Long break*; any break at least that
  long, from any screen, starts the count again.
- **Gentle start** (under the Pomodoro fields on a side's card). The first
  Pomodoro of a session on that side runs 10 minutes, and the
  finished face leads with **+10 minutes** and puts the break in the lower row,
  until the run reaches the side's own length. The 10-minute timer is a
  Pomodoro record that does not count towards the long-break cycle; each +10 is
  an extension.
- **Switching sides.** How long a running timer turned to another side
  counts in before it switches there: the usual few seconds (the same wait as
  a new side, set by **How the cube reads the desk**), 10 seconds, 30 seconds,
  or only when **Start** is pressed. The glass shows the new side's count, and
  a tap on it keeps the first timer, paused.
- **The idle guard** (*Ask whether an open timer is still in use after*). It is
  there so a timer left running when you
  walk away does not count the time you were gone. An open-ended timer that has
  seen no touch and no movement for this long asks *Still on* its activity and shows
  when you were last seen. *Yes* carries on. *End*, or ten minutes without an
  answer, saves the timer as it stood when you were last seen and closes the
  session. Browsers, the extension and the webhook hear the phase `asking`.
  A timer closed with nobody there to answer is marked **not confirmed** in
  history and `unconfirmed` = `yes` in the CSV: the minutes up to the last
  sighting are kept, but nobody said they were work. A restart while the
  question is on the glass also keeps only the time up to when you were last
  seen.
- **Stepping away** (*Suggest stepping away after one unbroken timer of*). One
  notice per open-ended timer that has run
  this long without a pause, worn as the stretch reminder. It is independent of
  the reminders' master switch.
- **A running timer, once untouched** (under Screen and battery) dims to the
  timer level, to a quarter or half of the active brightness, or stays at full
  brightness.
- **Buddy cameos** (on by default, under Appearance) lets Pip step in front of
  the screen for a moment when something happens: a celebration when a
  Pomodoro finishes, a start when you pick the cube up or turn it - or move it
  for most of a second while Pip is showing - a nod when a
  session starts, a stretch and a yawn when a break is over, a glance at a
  reminder as it arrives, a tired look when the battery runs low, a proud
  one on the session summary, and a contented squint when USB power arrives.
  None lasts more than a second and a half, the
  timer keeps running behind it, and a tap only skips it - it never pauses or
  presses anything. Cameos never light a dim or dark screen, and are skipped
  while the cube is being carried.
- **Larger text on the glass** (under Appearance, off by default) sets notes and button labels
  on the cube in the larger face, and puts the running timer's name above the
  time in its own case rather than in small capitals. It replaces *Large
  activity names*; if that was on, Larger text starts on. Nothing is made
  smaller to fit: where a screen has no room for a second line at the larger
  size it leaves that line out - *hold for menu* on a running timer, the day's
  figure above the standby clock - and a few lines use a shorter wording, such
  as *Turn to a side* or *Pull for clock*. Two buttons keep the smaller label
  because the circle has no room for a wider pair: **Resume** beside **End** on
  a paused timer, and **Keep +Nm** beside **+5** on a finished Pomodoro. In the
  device menu the hint under an entry is left out, and a double-tap entry says
  *Tap again* in place of its value once it is waiting for the second tap.
  `/help` draws the larger face.
- **How a finish calls you.** A finished Pomodoro flashes its background
  from dark to light and back, twice a second for five seconds, with the ring
  and words staying put; a finished break flashes
  twice, slowly, over the same five seconds, so you can tell which it is from
  across the room. The glass then swings slowly between dim and your
  brightness for two minutes, then rings the same bell - the quick flashes, or
  the two slow ones - once a minute until it is answered. Touching or lifting
  the cube stops the flashing for that bell.
- **Flash every minute from the start**
  drops the second calm minute: the once-a-minute bell starts at one minute
  instead of two. For when you look away and stay away.
- **Quiet hours.** Inside these hours
  an unanswered finish rings its opening bell on the backlight alone, without
  the light flashes, and then stays at the
  dim level, with no breathing and no once-a-minute bell, so a cube in a
  shared bedroom or flat does not pulse all night. The finish still waits for
  you, and the session can still close on its inactive-session time. Quiet
  hours need the cube's clock: without it they do nothing and the finish flashes
  as usual. Setting the start and end to the same time switches them off.

### If starting is the hard part

For some people the work is not the difficult bit; beginning it is. None of
what follows is a treatment for anything. These are the settings that take the
most friction out of the first minute, and they work as well for a slow Monday
as for anyone who finds starting hard every day.

- **One press, then a turn.** **Start session** and then putting the cube down
  on a side is the whole action: no menu, no decision about how long.
- **An open-ended timer.** A side with Pomodoro switched off counts up from
  zero and never asks you to commit to a length. Five minutes still counts as
  five minutes.
- **Gentle start.** On a Pomodoro side, the first timer of a session runs ten
  minutes instead of the full length, and the finished face offers
  **+10 minutes** before a break until you reach it. Switch it on per side,
  under the Pomodoro fields on **Sides**.
- **Setup asks the two that matter most.** Its habits step asks *Count down
  in Pomodoros, or count up until you stop?* - answer *count up* and no side
  asks for a length - and *Keep the timer readable across the room?* - answer
  *yes* and the timer never fades while it runs. Both can be changed later, as
  below.
- **A timer you can read without reaching for it.** Under **Settings → Screen
  and battery**, *A running timer, once untouched* can be set to *Stays at full
  brightness*, and **Larger text on the glass** under Appearance sets
  the name above the time in the larger face. A glance from across the desk is then enough to remember
  what you sat down to do.
- **The face view.** If a countdown feels like a deadline, drag across the
  middle of the glass or double tap: the digits become Pip, a small character
  who keeps you company - looking about, blinking, breathing, and smiling on a
  break - above the time put in so far. Pip's mood follows what you are
  doing: it settles in after twenty minutes on one timer, perks up in a
  Pomodoro's last minute, looks tired when the battery is low, and on standby
  grows drowsy and falls asleep if left alone. If standby dims while Pip is
  showing, Pip sleeps above a small clock instead of the dim clock. Tap Pip and it looks at you, smiles
  and hops; tap again within a few seconds and it smiles wider, then giggles.
  Tap it more than six times in ten seconds and it pulls a cross face for a
  moment. Tilt the cube and Pip's eyes lean towards the low side, as a marble
  would roll; lying flat on its base, it leans whichever way you tip it. A tap here never pauses the timer: pause from the timer view, the
  menu or by lifting the cube. The timer runs exactly as before; double tap to get
  the digits back.
- **Marks.** Every milestone of tracked work earns a crystal, and every run of
  completed Pomodoros adds a stone to a cairn - the ladders are on the help page
  under *What are marks?*. Drag past the face to see them. When you earn one,
  the screen your timer finishes on says **New mark**, and its dot at the foot
  of the glass lights until you look. In the web app, **Today** shows the next mark on
  each ladder in a ring that fills as you get closer, and **History** has the
  whole shelf. It starts closed, showing your latest mark on each ladder; open
  it to see every mark you have earned, with the day you earned it, the next
  one dimmed with what is left, and the rest fainter still, so you can see the
  whole climb. Excluding a timer from History takes its time out of your marks
  too, so a mark it alone carried goes back on the shelf as the next one.
- **Quieter notifications.** The **focus link** (**Set up focus** at the foot
  of **Today**) lets a computer hold back distracting sites for as long as a
  work timer runs - by default every site but the groups and sites you allow,
  or only the ones you block - and an iPhone turn on a Focus, which silences notifications, until
  the Pomodoro ends. The browser lock follows the cube by itself; iOS needs the
  shortcut run as you start, which an NFC tag beside the cube turns into one
  tap.

### Offline mode, more networks, and automation

- **Offline mode.** The Wi-Fi entry in the device menu is an action: two taps
  switch the radio off (the first arms it, as End session does, because this is the
  entry people open to read the cube's address), and one tap brings it back.
  Timers and history are unaffected; the web app is unreachable while the
  radio is off, which is why the switch is on the cube. It applies whenever
  setup is finished, including on a cube set up without Wi-Fi, whose setup
  network used to keep beaconing under a menu that said *Radio off*.
- **The setup network on its own.** Three quick taps on **WiFi status** put
  up the setup network by itself, from any state - offline mode, on a network
  (which it leaves), or while the cube is retrying. The cube stops trying its
  saved networks meanwhile, because each attempt takes its one radio off the
  setup network's channel, and a phone looking for the setup network may never
  see it. The entry reads *Setup network only* above the network's name and
  the clock reads *Setup network on*. It lasts ten minutes, longer while a phone
  is joined, and ends when a network you save from its pages connects. One tap
  on WiFi status ends it and tries the saved networks again.
- **Why it is offline.** Offline, the Wi-Fi entry reads *Network not found*,
  *Password refused*, *Password or signal* or *Network lost*, with the MAC
  address (without colons, to fit the glass) on the line beneath; Device says
  the same at more length. *Password refused* means the network said no.
  *Password or signal* means it never finished checking the password: usually
  the password is wrong, but a weak signal ends the same way, so try the cube
  nearer the router before typing it again.
- **Phones on the setup network come first.** While a phone or laptop is
  joined to the setup network, the cube stops trying its saved networks, so the
  setup network stays on its channel, and starts again when it leaves.
- **Up to four networks.** The Wi-Fi form on Device takes network 1 and up to
  three more. Every attempt tries each saved network in turn for up to fifteen
  seconds - less if it answers "not found" or "wrong password" - so none waits
  for its turn on alternate attempts, and four cost a minute at most. The one
  the cube joined last goes first, and Device marks it *joined now*; tick
  **Always try network 1 first** to keep the order by number instead. Clearing
  a network's name removes it.
- **Changing a network is tried first.** A new or changed network saved on
  Device is joined before it is saved, and several changed at once are tried
  one after another. While it is tried the old one stays
  saved; if the new one will not connect the cube goes back to the old one and
  Device says why. A page that loses the cube while it tries keeps polling and
  picks up the answer when it returns.
- **Webhook.** An optional `http://` address on Device receives a JSON POST on
  each change of phase (`idle`, `starting`, `running`, `paused`, `asking`,
  `complete`, `breakOver`, `waiting`), with the activity name, seconds and
  target. The request runs on its own FreeRTOS task with three-second timeouts,
  so a dead endpoint never holds up the loop. The cube keeps posting the
  current phase until one post is answered 2xx - every 30 seconds while it
  fails, and again once Wi-Fi returns or after a restart - and Device shows the
  last attempt with a Send now button. The address must be `http://`: a
  secure connection needs about 40 KB of the cube's memory at once, more than
  can be spared beside the larger pages, so for an `https://` service use the
  relay below.
- **Sending to an `https://` address.** Run this relay on any computer that
  stays on, on the same network as the cube - a Raspberry Pi, a NAS, the
  machine running Home Assistant. It takes the cube's post and passes it on
  over HTTPS, with the certificate checked as usual. It needs only Python 3:

  ```python
  #!/usr/bin/env python3
  # pomo-relay.py: pass the cube's http:// webhook on to an https:// address.
  import sys, urllib.error, urllib.request
  from http.server import BaseHTTPRequestHandler, HTTPServer

  TARGET = sys.argv[1]

  class Relay(BaseHTTPRequestHandler):
      def do_POST(self):
          body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
          request = urllib.request.Request(
              TARGET, data=body, headers={"Content-Type": "application/json"})
          try:
              with urllib.request.urlopen(request, timeout=2.5) as answer:
                  status = answer.status
          except urllib.error.HTTPError as refused:
              status = refused.code
          except Exception:
              status = 502
          self.send_response(status)
          self.end_headers()

  HTTPServer(("", 8787), Relay).serve_forever()
  ```

  Start it with `python3 pomo-relay.py https://your.service/hook`, and put
  `http://` followed by that computer's address and `:8787/` in the webhook
  field on Device - for example `http://192.168.1.20:8787/`. The relay gives
  the cube the service's own answer, so the cube's last-attempt line on
  Device, and its retry every 30 seconds until a post is delivered, describe
  the real service. The relay waits 2.5 seconds for the service, inside the
  cube's own three. To keep it running after a restart, start it from cron
  (`@reboot`) or a systemd unit.
- **The focus lock, per side.** The browser focus lock (set up from **Set up
  focus** on Today; Chrome, Edge or Firefox) holds back one shared list of
  sites while a work timer runs. Any side can have a list of its own instead -
  a writing side that allows only your documents, a coding side that allows
  the code sites - and the lock follows the side the cube reports. On a break
  every site opens unless **During a break** is set to the shared list, and
  the toolbar badge counts the break's minutes down in the break colour. Lock
  0.7.0 starts from its defaults: after updating from 0.6.0, paste the link and
  choose the lists again. Lock 0.8.0 keeps them (so do 0.8.1, which makes
  Chrome and Edge hold sites back again, and 0.8.2), and wears the web app's
  look: its settings open in a tab, dark unless you choose light, with **Check now**
  beside the link to test it before you save, the groups shown by their sites'
  logos, and a Help section. The toolbar button is a padlock made of the
  Pomocube mark, shut while sites are held back. The cube's web app and
  everything else on your own network always stay open. The lock's README has
  the detail.
- **Desktop notices from the focus lock.** The cube makes no sound, so the
  browser focus lock is its second channel. When the cube's phase changes to *Pomodoro complete* or *Break
  over*, the lock raises one silent desktop notice - "Pomodoro complete:
  *activity*" or "Break over" - and one for *Still on?*, which has a
  ten-minute deadline. It is raised once per change, not on every check, and
  never for the state the browser first finds the cube in. Turn it off with
  **Tell me when a Pomodoro or a break is over** under More options in the
  lock's settings; it is on by default.
- **`POST /control`** with `action=start&side=N`, `action=pause`, `resume` or
  `end` and the control token (as `token=` or an `X-Pomo-Token` header) drives
  the timer from a phone shortcut or script. It answers **202** only for a
  command the glass will carry out, and the cube acts on its next loop pass.
  Otherwise it answers **409** with `{"refused":…,"reason":…,"message":…}`:
  `menu-open` (someone is at the cube), `asking` ("Still on?" or "End this
  session?" is on the glass and is the owner's to answer), `starting`,
  `nothing-running`, `already-paused`, `not-paused`, `moving`, `no-session` or
  `busy`.
- **Starting from afar.** `start` takes a side from 1 to 4 and starts it the
  way setting the cube down on it would, without the three-second wait. It
  starts only the side the cube is resting on, so a shortcut names the side it
  means and the cube refuses a mismatch rather than show one activity on a cube
  sitting on another. Its refusals add `other-face` (the answer's `resting`
  field says which side the cube is on), `timer-running` (a timer is running or
  paused: end it first - a start never switches), `side-disabled`,
  `battery-low` (the cut-off at which Start session is refused too)
  and `not-ready` (setup or calibration is on the glass); `moving` covers a
  cube in the hand or in a bag. It works from the clock and from the finished
  screens, opening a session if none is open. The break side is chosen on the
  glass.
- **Totals for a status bar: `summary.json`.** `GET /summary.json?token=…`
  with the read-only focus token (the one in the focus link) answers with
  today's and this week's focused time, each side's share of both and its
  targets, and your streak:
  `{"valid":true,"todaySeconds":5400,"todayMinutes":90,"weekSeconds":18000,
  "weekMinutes":300,"weekStart":"monday","streakDays":4,"focusDaysLast7":5,
  "sides":[{"side":1,"name":"Writing","enabled":true,"todaySeconds":3600,
  "weekSeconds":12000,"dailyTargetMinutes":120,"dailyTargetOn":true},…],
  "lifetimeWorkSeconds":412200,"completedPomodoros":231,"bestStreakDays":12,
  "marks":{"partial":false,"hours":{"earned":[{"name":"Halite","at":1767000000},…],
  "next":"Spinel","secondsToNext":487800},"pomodoros":{…,"next":"Cairn of six",
  "pomodorosToNext":19}}}`. `dailyTargetOn` is false for a side whose target is
  switched off on Sides. From 1.7 each side also carries `weeklyTargetMinutes`
  and `weeklyTargetOn`, and the top level `restDay` (today is a rest day) and
  `countedDaysLast7` (of the last seven days, those that count: all but rest
  days with nothing done). The figures are tracked
  work only, as on the glass: breaks, pauses and movement are not in them, an
  excluded timer is not counted and a trimmed one counts to its new end. A
  timer across midnight gives each day its own minutes, and the week starts on
  the day set in Settings. Without a clock there is no today, so `valid` is
  `false` and the day figures are 0. The lifetime totals and marks are there
  either way: each mark's `at` is when it was earned, or 0 if the record that
  earned it had no clock, and `partial` is true on a cube that had trimmed old
  history before it began keeping lifetime totals. It carries no history rows, notes or times of
  day; those stay behind the PIN. The clock glance and a
  reminder do not refuse a command: they are put away, as picking the cube up
  would. A refused command is never kept for later, and one that the glass
  stops being able to carry out in the instant before it is applied is
  dropped. The control token is separate from the read-only focus token, is
  shown on Device, and is replaced by **Regenerate PIN and setup password**
  but not by **New PIN only**.

### Recipes

Worked examples for each thing the cube answers. In each one, put in your own
values:

- **The address.** `pomocube.local` works on most computers. A phone, Home
  Assistant or a router that does not resolve `.local` names needs the numeric
  address shown on **Device** (for example `192.168.1.50`). Give the cube a
  fixed address in your router if you rely on it.
- **The control token**, under **Automation** on Device. It can start and stop
  timers, so keep it as you would the PIN.
- **The focus token**, the part after `token=` in the link on **Set up focus**.
  It can only read.

**Each control command, with curl.**

```bash
curl -X POST -H "X-Pomo-Token: CONTROL_TOKEN" -d action=start -d side=1 http://pomocube.local/control
```

```bash
curl -X POST -H "X-Pomo-Token: CONTROL_TOKEN" -d action=pause http://pomocube.local/control
```

```bash
curl -X POST -H "X-Pomo-Token: CONTROL_TOKEN" -d action=resume http://pomocube.local/control
```

```bash
curl -X POST -H "X-Pomo-Token: CONTROL_TOKEN" -d action=end http://pomocube.local/control
```

A command the cube will carry out answers `202` with
`{"accepted":"start","side":1,"message":"Done."}` (or
`{"accepted":"pause","message":"Done."}` and so on), and the glass acts within
a moment. One
it will not carry out answers `409` and says why, for example
`{"refused":"start","reason":"other-face","message":"The cube is resting on
another side. Turn it, or start that side.","resting":3}`. A wrong token
answers `401`. Nothing refused is kept for later, so a script that gets a 409
should tell you rather than retry in a loop.

**Reading the cube, with curl.**

```bash
curl "http://pomocube.local/focus.json?token=FOCUS_TOKEN"
```

```bash
curl "http://pomocube.local/summary.json?token=FOCUS_TOKEN"
```

`focus.json` is what is happening now - the phase, the activity, whether a
work timer is running - and costs the cube almost nothing to answer.
`summary.json` is the day's and the week's totals. Each answer reads the whole
history, as the standby face does, so ask for it every few minutes, not every
few seconds.

**Home Assistant: sensors.** In `configuration.yaml`, with the cube's numeric
address:

```yaml
rest:
  - resource: "http://192.168.1.50/summary.json?token=FOCUS_TOKEN"
    scan_interval: 300
    sensor:
      - name: "Focused today"
        value_template: "{{ value_json.todayMinutes }}"
        unit_of_measurement: "min"
      - name: "Focused this week"
        value_template: "{{ value_json.weekMinutes }}"
        unit_of_measurement: "min"
      - name: "Focus streak"
        value_template: "{{ value_json.streakDays }}"
        unit_of_measurement: "days"
  - resource: "http://192.168.1.50/focus.json?token=FOCUS_TOKEN"
    scan_interval: 30
    sensor:
      - name: "Pomocube phase"
        value_template: "{{ value_json.phase }}"
      - name: "Pomocube activity"
        value_template: "{{ value_json.activity }}"
```

For a sensor per side, read `value_json.sides[0].todaySeconds` (side 1) to
`value_json.sides[3]` (side 4).

**Home Assistant: buttons.** A `rest_command` per command, with the token in
`secrets.yaml` as `pomocube_control: "your control token"`:

```yaml
rest_command:
  pomocube_start_side_1:
    url: "http://192.168.1.50/control"
    method: POST
    headers:
      X-Pomo-Token: !secret pomocube_control
    content_type: "application/x-www-form-urlencoded"
    payload: "action=start&side=1"
  pomocube_end:
    url: "http://192.168.1.50/control"
    method: POST
    headers:
      X-Pomo-Token: !secret pomocube_control
    content_type: "application/x-www-form-urlencoded"
    payload: "action=end"
```

Call `rest_command.pomocube_end` from a dashboard button, an automation or a
voice assistant; `pause` and `resume` follow the same pattern.

**Home Assistant: react to every change.** Rather than polling `focus.json`,
let the cube tell Home Assistant. Put
`http://192.168.1.20:8123/api/webhook/pomocube-phase` (Home Assistant's own
address) in the webhook field on Device, and:

```yaml
automation:
  - alias: "Desk lamp follows the cube"
    triggers:
      - trigger: webhook
        webhook_id: pomocube-phase
        allowed_methods: [POST]
        local_only: true
    actions:
      - action: light.turn_on
        target:
          entity_id: light.desk
        data:
          color_name: "{{ 'red' if trigger.json.phase == 'running' else 'green' }}"
```

If your Home Assistant answers only on `https://`, run the relay above and put
the relay's address in the webhook field instead.

**A phone shortcut that ends the session.** On an iPhone, in Shortcuts, make a
new shortcut with these actions:

1. **Get Contents of URL**, with the URL `http://192.168.1.50/control`. Open
   **Show More** and set **Method** to **POST**. Add a header named
   `X-Pomo-Token` whose value is the control token. Set **Request Body** to
   **Form**, with one field: `action`, value `end`.
2. **Get Dictionary Value**: get the value for `message` in the contents of
   the URL.
3. **Show Notification** with the dictionary value.

The notification is the cube's own sentence: "Done." when it worked, or the
reason when it did not, such as "No session is open."
For a start shortcut, use two form fields, `action` = `start` and `side` = the
side's number. Add the shortcut to the Home Screen, or say its name to Siri. On
Android, an app that sends HTTP requests from a home-screen shortcut (HTTP
Shortcuts, Tasker) takes the same method, header and form fields.

### Carrying the cube

The cube has no travel mode to remember: it notices it is being carried.

- **In a bag.** After a minute of movement with no session open, the cube
  counts as carried. A lit clock goes dark, and from then on movement does not
  light it, a face it lands on starts nothing, and it stops looking for its
  network. Short pauses on the way, a bus stop or a bench, do not count as
  arriving. Once it has rested for a minute it is back to normal. The face it
  is resting on then is where you left it, so turn it to start, as you would
  from the clock. A touch wakes the glass at any point.
- **Moving it across the office.** A minute is longer than a walk to another
  desk, so the cube behaves as it always has: set down, it looks for its
  network at once, and lifting or turning it wakes the glass.
- **With a session open.** Carrying does not apply. A running timer pauses when
  the cube is picked up, as usual. End the session before you pack the cube,
  or it stays open until its inactivity timeout closes it.
- **What a commute costs.** Not yet measured on a board. Nearly all the
  cube's power goes on Wi-Fi, which carries on in a bag. So for a day on the
  move, switch the radio off from the cube's menu (two taps on **Wi-Fi
  status**) and switch it back on at your desk. Timers and history carry on
  either way.
- **Switching it off.** The board has no power switch. Laying the cube on its
  glass, or **Sleep now** on the cube's menu (with no session open, and **Deep
  sleep when idle** ticked), is the nearest thing: the cube leaves the network and draws almost nothing
  until a tap on the glass wakes it. RESET on the board is the fallback if a
  tap ever does not, and unplugging the cell is the only true off.
- **If you would rather it lit up.** Untick **Stay dark while carried** in
  Settings. Then every lift lights the glass and every set-down can start a
  turn or a network retry, as on a desk.

### The battery

**How long is left.** The cube works out its time left by watching the charge
fall, a minute at a time. It only compares readings taken under the same load:
a lit glass and a busy radio pull the cell lower than a dimmed timer, and
picking the cube up should not look like the battery emptying. A first
measured figure comes about ten minutes after a restart, a wake from sleep or
unplugging. On a slow drain, such as Longest battery, it can take up to half
an hour to settle.

Before then, the cube uses what it has learned. For each screen setting
(Longest battery, Balanced, Brightest and custom) it remembers how fast it
drained last time, and keeps that through restarts and sleep. A cube that has
run on battery before therefore has a figure as soon as it starts, and the
measured one takes over as it builds up.

The **Battery** card on the **Device** page says which of the two it is
quoting: *Measured over 34 minutes*, or *From earlier charges*. It also gives
the drain rate, the voltage, and how long your last charge lasted, such as
*Last charge lasted 17 h 40 m, 98% to 12%, on Balanced*. A charge is timed
when the cube comes off charge at 90% or more with its clock set. It ends when
charging starts again, or at the cut-off. If the cell runs out completely, the
charge ends at the last check, which is never more than half an hour before
the cube switched off.

**When it is low.** The glass and the browser warn at the same points:

- **Below 20%**, not charging: a small battery beside the Wi-Fi mark on the
  standby face, and *Battery low* under a running timer. In the browser, a
  coral chip under the live timer (*Battery 14% · about 2 hours*), a note at
  the top of **Today** with a link to the battery card, and a coral ring on
  the card.
- **At the cut-off** (3.45 V): the browser's note turns red. With a session
  open, the cube saves it and ends it within a minute. With none, it will not
  start one until it is charging.
- **After the battery closed a session**: the standby face says *Session
  closed: battery*, and **Today** says when, with a link to History. Both
  clear once the cube is charging or a new session starts.

`/live` carries the same state for scripts: `battery` (`fine`, `low` or
`critical`), `batteryPercent`, `batteryMinutes` (0 while estimating),
`batteryCharging`, `batteryClosed` and `batteryText`, the chip's own sentence.
`poll` is how long, in milliseconds, the dashboard waits between asks while a
timer runs: 2000 on USB power with *When plugged in* at *Livelier*, otherwise
5000.

## Reminders

<img src="images/glass/life-support.png" alt="A stretch break notice: a lit figure reaching up, and the words Stretch break" width="180">

Four reminders for the things a focused hour costs. They are notices rather than
timers: the cube pulses one of them over the running timer — a colour, an icon
and a name — for ten seconds by default, then hands the glass straight back. A
touch clears it early. **Show each reminder for** in Settings sets the length,
3 to 60 seconds; the cube rounds it to whole 2.4-second pulses so it ends on
the timer's own ground. The screen break has its own length, **Show for** on
its card, also 10 seconds to begin with: set it to 20 to match the 20-20-20 rule
below. Long names step down to two rows before anything is
shortened.

| Reminder | Default interval | On the glass |
| --- | --- | --- |
| Stretch break | every 30 minutes | a figure reaching up, on orange |
| Hydration break | every 30 minutes | a water drop, on blue |
| Screen break | every 20 minutes | an eye, on jade |
| Manual break | none — you set it | a bell, in your colour, under your name |

**They are all off until you switch them on.** A reminder takes the glass from
whatever is on it, so it is yours to ask for. First-time setup shows the three with the
intervals above, each behind its own switch; Settings has them too. The
intervals follow common workplace advice - move every half hour, the 20-20-20
rule for eyes, a drink every half hour - rather than any fixed standard.

They are **staggered** so two never arrive together: after a session starts,
the drink waits five minutes longer than its interval the first time and the
screen break two and a half, so at the *Regular* rhythm the stretch comes at
30 minutes of work, the screen break at 22½ and the drink at 35, and they stay
at least two and a half minutes apart from then on. Your manual reminder is not
moved.

When the screen break comes up, look at something about six metres away for
twenty seconds: across the room, or out of a window. That is the 20-20-20 rule
(every twenty minutes, twenty feet, twenty seconds) in metric. The notice may
leave the glass before the twenty seconds are up; keep looking anyway.

- **Settings → Reminders** in the browser has the master switch
  (**Enable reminders**), **How often the first three arrive**,
  setting the stretch, water and screen intervals together
  — *Occasional*, *Regular*, *Frequent*, with the figures in the table under
  [Settings](#settings) — the four reminders' own switches, and
  the manual one's interval. *Regular* is 30, 30 and 20 minutes. Each reminder's exact interval is under
  **Advanced** on its card, as **Every (minutes of tracked work)**, up to 240
  minutes; the manual one's name and colour are there too. **Show each reminder
  for** and **Remind me outside sessions too** are under **More options**.
- **Reminders** in the device menu (long-press the glass) toggles the master
  switch alone, and its line reads `Off`, `On, none set`, or `On, 3 reminders`.
  That is there so "not for the next hour" does not need a browser.

### What they cost, and what they don't

- **Nothing.** The timer keeps running behind the notice and keeps accruing
  tracked time. No timer is paused, none is ended, and nothing is written to
  history — a reminder appears in no total, on the glass or in the dashboard.
- **Every interval counts tracked work, never the clock on the wall.** A paused
  timer, a break, a cube in your hand and time spent at a completion prompt move
  none of the four. Twenty minutes of screen break means twenty minutes of work.
- Reminders run inside a focus session, and their clocks start and end with it -
  unless you turn on the option below.

### Outside sessions too

**Remind me outside sessions too** (off by default), with **Working hours**
(09:00 to 17:30 to begin with), is for the meetings, email and reading you never
start a session for. When it is on, the same reminders come on the standby
clock between those times, with no session open, even when the glass has dimmed
or gone dark: the notice lights it for its display time and then gives it back.

This is the one place the cube counts the clock on the wall rather than tracked
work, because with no timer running there is no tracked work to count. It still
writes nothing and touches no total. Outside your working hours the reminders'
clocks rest at zero, so the first one each day comes a full interval after the
hours begin. It needs the cube's clock, and it runs every day of the week.
Starting a session starts the reminders' count again from
zero. Inside your working hours it also keeps the cube out of deep sleep, so
the reminders are still coming after an hour with nobody touching it; that
costs battery, and outside the hours deep sleep works as before.

### When a reminder is due but the glass is busy

It waits. In a session, a notice is only ever raised over a running work timer, a running
open-ended timer or a running break (outside one, over the standby clock) — never over a completed Pomodoro, a
hand-over prompt, the break selector, the menu or the clock glance, because each
of those is either waiting for you or was opened on purpose. As soon as a timer's
own face is back, the notice arrives.

- A reminder that came due several times while it waited arrives **once**. A long
  spell at a prompt costs that notice its punctuality, never the rhythm of the
  ones after it.
- Two reminders that do fall due together - intervals you typed yourself, or the
  manual one - are shown one after the other with a beat of the timer between
  them.
- Touching the glass retires a notice early. That touch is deliberately **not** a
  pause, even though a tap on the timer's own face is one.
- The cube neither dims nor sleeps while a notice is up, exactly as it does not
  while a timer's own face is up.

### The manual reminder

The fourth is yours: a name of up to 16 characters, an interval, and a colour.
It ships with no interval at all, because only you know what it is for — and an
interval of `0` leaves it quiet however it is ticked, which the settings page
says on save rather than letting a switched-on reminder never arrive.

The icon and the name on a notice are drawn in paper over the colour, so a pale
choice is darkened until they can be read on it. The swatch in the browser shows
the colour the cube will actually pulse in, not the one that was picked — the
same bargain the side colours make with the panel's 16-bit colour.

## Your history

### Recent sessions

**History** lists your twenty most recent sessions, newest first, grouped by
day. Each day's heading carries the same ring as the rim of the standby face:
each side with a daily target owns a share of the circle and fills it in its
own colour, and beside it the day's work against those targets, for example
*39 min of 2 h · 1 of 3 targets met so far*. Past days are measured against
your targets as they are set now, because the history records the work and
not what a target was on the day. With no target switched on, the heading
gives the day's work alone. A rest day's heading has no ring and says *rest
day*.

### The year at a glance

Under the charts, **The year at a glance** shows the last twelve months as a
square a day, a column a week, starting on the day your week starts. A square is
shaded by that day's work against the day's targets as they are set now, in the
colour of the side that did the most: darker as more of the targets were met,
the full colour when every one was. A day with work but no target - a rest day,
or a day with no target switched on - is shaded half way. Rest days are ringed,
and today is outlined. Tap a square to list that day's sessions under the card,
ready to correct; **Show a day** does the same for any date without a pointer.
**Show the numbers** gives every day's minutes, a month a row.

### Patterns

**Patterns** reads the last four weeks and says what it sees in plain sentences:
the hour you focus most, the hour by which half of each side's work is done,
how long a stretch on each side lasts on average, how many Pomodoros you stopped
early, and each side this week so far against the same days of an average week.
The figures are in a table under the sentences. It appears once the cube holds
two weeks of history.

Under the heading is the day at a glance: its **Work**, **Sessions**,
**Pomodoros**, **Open timers**, **Breaks**, and the time **Paused or idle**
between timers. **By activity** below it gives each side's work that day,
against its target where it has one.

**Show sessions** opens the day. Each session is numbered through the day and
headed by when it ran, with its work in large type and the session's whole
length under it. The strip below is the session from start to end - each
timer where it ran in its side's colour, breaks in mint, and paused or idle
time as the hatched gaps between them; timers that follow on within a minute
meet without a gap. A session closed for you, by the idle guard or after a
power cut, says *Ended automatically*. A session with under a minute of work
keeps its place, slimmer.

Under the strip, **Timers** lists each timer on its own row: when it ran, its
activity, what kind of timer it was, and how long it counted, with **Edit**
and **Remove** beside it. A pause of a minute or more between two timers has a
quieter row of its own, saying it was not counted. The note field closes the
session.

### History and storage

**Nothing expires by date, and recording never stops.** There is no age limit.
Once the store is full, the cube deletes your oldest sessions to make room for
new ones — so the history is a rolling window whose length depends on how much
you use it, not on a number of days.

A completed timer costs about 220 bytes and a focus-session summary about 140,
CRC and line ending included. The store is kept below 85% of the 2 MB
partition, and after the file system's own overhead that leaves room for about
1.7 MB of history. That works out roughly as:

| Daily use | Per day | Window before the oldest go |
| --- | --- | --- |
| 4 timers, 4 breaks, 1 session | ~1.9 KB | ~2.4 years |
| 8 timers, 8 breaks, 2 sessions | ~3.8 KB | ~14 months |
| 14 timers, 13 breaks, 3 sessions | ~6.4 KB | ~8½ months |

Treat those as approximate: long activity names and session notes make a day
cost a little more, and the file being written takes some room of its own.

**How the deletion works.** History is written as a sequence of segment
files of just under 47 KB rather than one long file. The active file is sealed and renumbered when
it reaches that size, and when the store is over its budget the oldest sealed
segment is unlinked whole. That is deliberate: a store that has just run out of
room has nowhere to rewrite itself into, so deleting individual records is not
available at the one moment it would be needed. Unlinking a file needs no free
space, is atomic, and survives a power cut. The cost is granularity — roughly
3% of the history goes at a time rather than one record.

The segment size is not a round number because it is sized to the flash. The
file system stores files in 4 KB blocks, and a segment is sealed just short of
filling twelve of them, so no segment spills a few hundred bytes into a
thirteenth block it would then occupy whole. Cubes on firmware up to 1.1.0 sealed at
48 KB exactly, which always spilled; their older segments keep the extra block
until they are deleted in turn, so the longer window arrives as old history
rolls off.

**What you see.** At **80% used**, before anything has been deleted, the
dashboard and history page warn that the oldest sessions will start going and
that an export is the only copy that survives it. Once deletion has begun they
say so in the present tense and keep saying it. On the cube, a small caution
triangle appears below the start line on the standby face; **Storage** in the
device menu reads how full the store is with the space left under it - `84%
full` over `143 KB free` - and once the oldest sessions have been deleted the
second line says how far back history now reaches, for example `Kept from 3
Mar`. If the cube has stopped saving new sessions, it reads `Not saving
sessions`. With **Larger text** on there is no second line, so the menu writes
the state beside the figure instead (`84% full, oldest deleted`). A store under
one percent full reads `Under 1% full`. Every storage warning in the browser carries an
**Export now** button and the date of your last export. The browser's Device
page reports the same figure at all times under **History storage**.

Export from **History → Your data → Export your history** (CSV or JSON) for a copy that
neither expires nor outgrows the cube. **Delete history** clears the cube
entirely, including every sealed segment, and resets the warning.

### Correcting a timer, and session notes

A timer you forgot to stop is corrected on **History**, not on the cube.
Choose **Show sessions** under the day; each timer row carries its own
controls:

- **Edit** opens the timer's **Start** and **End**, each starting at the time
  the cube recorded. Change either or both - to when you really began, or
  really stopped - and choose **Save**; **Cancel** closes it unchanged. The
  times are read on the clock the timer was recorded under, and a time earlier
  in the day than the timer's start means the next morning, for a timer left
  running overnight. A timer can only be shortened, from either end: never
  started earlier or ended later than the cube recorded, and never with its
  start after its end, because time that was not tracked is not counted. The
  row then says *edited*, and **Restore recorded times** under **Edit** puts
  both ends back. The minutes cut off are taken out whole, so an edited timer
  never keeps more than it tracked.
- **Remove** leaves the timer out of every total, chart, standby figure and
  CSV. It stays on the page, struck through and marked *removed*, with
  **Undo** beside it, so a mis-tap costs nothing. The session counts it as
  removed and leaves its minutes out of its work and breaks.

Each session also has an **Add note** field, up to 140 characters on one
line. The note shows under the session's summary line, and in the `notes`
column of the CSV exports. Saving an empty field removes the note.

Every correction says what it did at the top of the page, and the day it was
made on comes back with its sessions shown. None of them changes what was recorded: each is a
small line kept beside the record it corrects, so each can be undone, and the
JSON export and an import carry them with the history. If the page has gone
stale - the history changed in another tab, say - the cube refuses the
correction rather than apply it to the wrong record, and says so. Corrections
are made on the history page only; the dashboard's list of today's sessions
leaves a removed timer out without showing it.

### The CSV, for a spreadsheet or an accountant

Three CSV files, all UTF-8 with a byte-order mark so Excel opens accented names
correctly. All three are under **History → Your data → Export your history**:

| Button | Address | One row per |
| --- | --- | --- |
| **Export CSV** | `/export.csv` | timer, break and session - every record |
| **Work only** | `/export-work.csv` | timer of kind `work`, so `SUM(duration_hours)` is the hours worked |
| **Daily summary** | `/export-summary.csv` | local day, side and activity name |

- **The daily summary's columns** are `date, activity_name, side, work_seconds, work_minutes,
  work_hours, timers, pomodoros_completed, extensions, unconfirmed_timers,
  week_start, notes`. `date` and `week_start` are written `2026-12-28` whatever your
  date order, so a pivot table groups on them reliably; `week_start` is the
  first day of the row's week, Monday or Sunday as you chose, so a weekly total
  is one pivot on it. `notes` holds the notes of the sessions that gave the row
  its minutes, separated by ` | `. A
  timer that runs across midnight gives each day its own minutes. A record that
  arrives days late (a timer recovered after a restart, or a clock set back)
  still joins its day's row: the cube reads the history twice, or three times
  when a late day turns up, rather than holding it all in memory. In the rare
  case of more than 16 late days in one export, or more late rows than it can
  hold, a day can repeat; the figures still add up.
- **For one invoice period.** Under the Daily summary button, choose **This
  month**, **Last month** or **These dates** (From and To, both days
  included; leave either empty to run from the first record or up to today)
  instead of **All history**. The file holds only those days, and is named
  after them, for example `pomocube-daily-summary-2026-11.csv`. A timer that
  runs past midnight on the last day of a month gives each month its own
  minutes. Its Pomodoro and timer counts stay with the day it started. The
  address carries the period (`/export-summary.csv?range=last-month`), so a
  bookmark fetches each new month's file the same way. Excluded timers are
  left out and trimmed ones count to their new end, as in every export.

The full and work-only files share one header:

| Column | What it holds |
| --- | --- |
| `record_type` | `activity` for a timer or break, `session` for a session |
| `session_id` | the session the row belongs to |
| `activity_name`, `side` | the activity as it was named when recorded, and its side |
| `start_timestamp`, `end_timestamp` | Unix seconds, unaffected by any setting |
| `utc_offset` | the zone the row's local times are written in |
| `start_local`, `end_local` | local times in your clock format and date order |
| `duration_seconds`, `duration_minutes`, `duration_hours` | tracked time only; empty on a session row |
| `session_wall_seconds` | a session's wall time, pauses and idle included; empty on a timer row |
| `kind` | `work` or `break` |
| `mode` | `pomodoro`, `extension` or `open` |
| `status` | `completed`, `switched`, `ended`, `kept` or `interrupted` |
| `unconfirmed` | `yes` for a timer the idle guard closed with nobody there |
| `end_utc_offset` | the zone `end_local` is written in |
| `amended` | `trimmed` for a timer whose end was corrected |
| `notes` | the session's note |

In more detail:

- **Durations.** `duration_seconds` is exact; minutes and hours are each
  rounded once, to four places, from the seconds. Round them however your
  invoice needs - the file does not.
- **One column to sum.** `duration_*` hold tracked time only. A session row
  leaves them empty and puts its wall time, pauses and idle included, in
  `session_wall_seconds`, so summing a column never counts a minute twice.
- **Local times.** `start_local` and `end_local` follow your clock format and
  date order: `28/12/2026 13:05:09`, or `12/28/2026 1:05:09 pm`. A spreadsheet
  set to the same order reads them as dates. For a script, use
  `start_timestamp` and `end_timestamp` (Unix seconds) with the offsets, which
  never change with a setting. Before this firmware both columns were written
  `2026-12-28 13:05:09` whatever the settings.
- **Time zone.** `utc_offset` is the zone the row's local times are written
  in. Records written by this firmware onwards carry their own zone, so
  they stay on the day they fell on if you change zone or travel; older records
  are shown in the zone set now. `end_utc_offset` is the zone `end_local` is
  written in. It differs from `utc_offset` only for a timer across a clock
  change, such as 00:30 to 02:30 on the night the clocks go back. Older records
  have no end zone of their own; theirs is worked out from the zone set now
  when that zone agrees with the record's start.
- **Key on name and side.** There is no `activity_id` any more: it was the side
  number, so a pivot on it merged a renamed side's old client into the new
  one. The history charts follow the same rule - a renamed side keeps its old
  hours under its old name, drawn lighter in the same colour.
- **mode** is `pomodoro`, `extension` (a +5) or `open`.
- **status** is `completed` (a countdown reached its target), `switched` (you
  turned to another activity), `ended` (you ended the timer or the session),
  `kept` (overtime filed with **Keep**) or `interrupted` (the cube closed it:
  the session timed out, the battery ran low, a restart, or nobody answered
  *Still on*).
- **unconfirmed** is `yes` for a timer the idle guard closed with nobody there.
- **Corrections are applied.** The history is never edited in place: a
  correction is kept beside the record it corrects. A timer that has been
  excluded has no row in any CSV. One whose end has been trimmed has its
  corrected end and duration, and `amended` reads `trimmed`. `notes` is the note
  on the session the row belongs to, on the session's row and on each of its
  timers. The JSON export keeps the original records and the corrections side by
  side, so nothing is lost by making one.

### The week on paper

**This week, ready to print**, under the charts on History, opens a page made
for a supervisor or a timesheet. The page has the week's seven days, one column
per activity, with each day's total, the week's totals and the completed
Pomodoros, then the eight-week chart with its numbers. **Last week** on that
page shows the one before. Print it from the **Print** button or the browser.
The bar, the buttons and the footer stay off the paper. The table prints on
white, and the chart keeps its dark card, so pale colours like lime still show
as bars. The figures are tracked work, the same
as the daily summary's: excluded timers are left out, trimmed ones count to
their new end, a timer across midnight gives each day its own minutes, and the
week starts on the day set in Settings. The address is
`/history?print=week` (add `&week=last` for last week), so it can be
bookmarked. From 1.7 the page opens with the week in one card: the work and
the days it fell on, the best day, your streak, the marks earned that week, and
each side against its daily and weekly targets.

### The weekly review

On the first day of your week, **Today** opens with last week in one card: the
week's work, your best day, your streak, the marks you earned, and each side
against its daily target (met on so many days) and its weekly one. **Change
your targets** goes to Sides. **Done** puts the card away until next week; it is
remembered in that browser, not on the cube, so another browser still shows it.
A week with no work has no card.

### Moving your history to a new cube

**History → Move your history to a new cube** takes a **JSON** export back.
Upload the file and the cube writes it into fresh segments, so a restored
history is the same shape on disk as one the cube recorded itself and every view
reads it without knowing the difference.

Two constraints, both deliberate:

- **JSON only.** Every exported record carries the CRC it was stored with, so
  each one is verified on the way in and any record altered en route is refused
  and counted rather than guessed at. The CSV has no checksum, so it cannot be
  imported — it is for spreadsheets, not for round trips.
- **The cube must be empty.** An import has to land as the oldest history on the
  device, because segments are read in numeric order and trimmed lowest-first.
  Merging older records underneath existing ones would mean renumbering every
  segment above them, with a half-renumbered store as the failure mode. The
  history page says so and points at **Delete history** when the cube is not
  empty.

The outcome names what actually landed: how many records were imported, how many
failed their checksum, and whether the store filled part way through. An import
that fills the cube keeps what arrived — the oldest part of the history, intact
— rather than rolling back.

Corrections travel with the history: an excluded or trimmed timer and a
session's note arrive on the new cube exactly as they were. Each correction
names the record it changes, so one whose record is not in the file - usually
because the old cube had already deleted that record to make room - is left out
and counted in the outcome, rather than applied to something else. Records
made before firmware 1.0 are refused, and counted with those that failed their
checksum; everything 1.0 and later recorded imports.

### Export, delete, carry on

Deleting history is a normal part of using the cube, not only a way out of
trouble: export, erase, keep recording. To make that safe, the cube records how
far its last export reached and the **Delete history** section says what is not
yet in a file — either that everything here was in your last export and when it
was taken, or how many records have been added since. A cube that has never been
exported says so plainly.

The watermark is a marker file that goes when the history goes, so a fresh store
is never described by an old export. It records that the cube *served* an
export, which is not quite the same as your having the file — a download
abandoned in the browser cannot be seen from the cube. Typing `DELETE` is still
the real gate; the watermark only lets the form say something true instead of
something generic. A full CSV export moves it too: it cannot be imported, but
it is still a copy you hold. The work-only file and the daily summary do not,
because neither is a copy of the whole history.

The watermark is a place in the store rather than a date, so a record written
before the clock was set is covered by the next export like any other. It is
only moved once the whole file has been handed to the browser: a download cut
off part way through leaves the count of unexported records where it was. The
form quotes the date the export was taken.

**This does not extend how far back the cube can show you.** The store is still
2 MB. What the cycle buys is control over *which* window lives on the device;
reading further back than that means reading the export files, not the cube.

## Updating the cube

After the first install the cube updates itself from the web app; a cable
and the browser installer are needed only for that first install, or if the
cube cannot be reached at all.

1. On the [release page](https://github.com/jameswatts1990/pomocube/releases),
   open the newest release and download the file ending **-app.bin** - for
   example `PomoCube-esp32s3-v2.0.1-app.bin`. The file ending **-full.bin** is
   for the browser installer; the cube refuses it and says so.
2. Open **Device** in the web app and, under *Firmware*, open **Firmware
   update**.
3. Choose the file, type the cube's PIN and press **Install update**.

A bar shows the file going across. The glass holds still while it arrives -
about half a minute on a good connection. The cube then checks the whole
image, sets it to start, and restarts into it; the page waits and reloads
Device by itself, which says *Updated from ... to ...* once the new firmware
has kept itself.

It will not start while a session is open (end it first), on battery below
30% (plug it in), while the cube is short of memory (restart it first), or
while the last update is still confirming itself (wait a few minutes).

**What an update keeps.** Everything: settings, history, Wi-Fi networks, the
PIN, sign-ins, calibration, the focus link and the control token. Only the
firmware changes. From 2.1.1 on, a release that stores settings or history in
a new format converts what the cube holds on its first start, and a settings
backup from 2.1.1 or later still restores into it. Going back to an older
release is not supported: download your settings (Device, *Keeping your
settings*) and export your history before you update if you might want to.

**If it goes back by itself.** A new firmware keeps itself only once it has
started, read its settings and reached a network - your Wi-Fi, or the cube's
own setup network. If it restarts or stops answering before then, or reaches
no network within five minutes, the cube starts the firmware it had before,
and Device says *The last update did not confirm itself*. Nothing of yours is
lost. Download the file again and retry. If it goes back a second time, copy
the diagnostic report (below) into a bug report. Do not unplug the cube or
press RESET in the first minute after an update: to the cube that is a
failed start, and it goes back.

A release that stores settings in a new format is the exception: it keeps
itself at once, because the firmware before it could not read the new
settings. If such a release misbehaves, the way back is the browser installer.

**Is the file checked?** The cube checks that the file is a complete,
undamaged firmware for this chip before it will start it. It does not check
who made it: firmware files are not signed. Install only files from the
release page. Your PIN is asked for again because anyone with it could
install any firmware.

**Knowing a release is out.** Under Firmware update, **Release notice**
(on for a new cube) has the Device page ask GitHub, from your browser, which
release is newest, and say when it is newer than the cube's, with a link. The
cube itself never asks. Switch it off and nothing is asked.

## Factory reset

To start the cube again from nothing - to pass it on, or to clear it after a
long trial - open **Device** in the web app and, at the bottom under *Starting
over*, open **Factory reset**.

It erases everything on the cube, and it cannot be undone:

- every session in the history, with its notes, edits and marks
- your activities, sides, targets, reminders and every other setting
- the Wi-Fi networks the cube knows, its PIN, its setup password, the focus
  link and the control token, so the focus lock and any phone shortcut stop
  working until you set them up again
- side calibration, and the hints the cube has stopped showing you
- every signed-in browser, including the one you are using
- the diagnostic report's start history, crash records and kept log

Only the firmware stays, at the version the cube is running now.

It asks twice. First tick the box and type `RESET` in capitals, then press
**Continue to the last check**. The next page says what this cube in particular
would lose - whether its history has ever been exported, and how many records
have been added since the last export - and offers **Erase everything and
restart** or **Keep everything**. That page lasts five minutes and works only in
the browser that opened it; after that, start again from **Device**. Neither
step will go ahead while a session is open on the cube, so end it first.

When you confirm, the cube erases itself and restarts within a few seconds into
first-time setup, as it was out of the box, with a new PIN and setup password on
its glass. It leaves your Wi-Fi, so the web app stops answering: join the setup
network shown on the glass to set it up again. Export your history first if you
want to keep it; the export can be imported into the fresh cube. Download your
settings too (Device, *Keeping your settings*): once the fresh cube is set up,
**Restore settings** puts the sides, targets, reminders and the rest back in one
step.

If you cannot reach the web app at all, reinstalling from the installer with
**Erase device** ticked does the same, and reinstalls the firmware too.

## Reporting a problem

The cube keeps a record that a developer can use to work out what went wrong.
To send it, open **Device** in the web app, open **Diagnostic report** at the
bottom and press **Copy report**. Paste it into a
[bug report](https://github.com/jameswatts1990/pomocube/issues/new?template=bug-report.yml)
with what you were doing. If copying is refused, the report appears in a box
already selected: press Ctrl+C, or Command-C on a Mac. **Download it as a file**
saves the same text.

The report holds:

- the firmware version and build, and the chip, flash and memory the cube has
- a check of the board: whether the touch controller and the motion sensor
  answered, as they do on the Waveshare ESP32-S3-Touch-LCD-1.28
- free memory now and the lowest it has been since the cube started
- history storage, the cube's state, whether setup is finished and the clock set
- whether Wi-Fi is joined and how strong the signal is, or why it is not
- the battery reading, the time-left estimate and where it came from, the
  drain this cube has learned for each screen setting, and its last timed
  charge
- the last ten starts and why each happened: switched on, restarted, or crashed
- the crash dump the chip saved, if it crashed
- the end of the cube's log since it started, from the run before, and the log
  it kept from before its last crash

It leaves out network names, IP addresses, the MAC address, the PIN, passwords
and your activity names, so it is safe to post in public. The log is kept in
memory that survives a crash or a restart but not losing power, so send the
report before unplugging a cube that has just misbehaved.

If the cube ever freezes, with the picture stuck and taps doing nothing, it
restarts itself within a minute. Leave it plugged in until it does, then send
the report: the crash it records shows where the cube was stuck. After a restart
like this, the **Device** page says so at the top, with a link to the report. If
you pressed **RESET** on a frozen cube rather than waiting, still send the
report: the cube records what it was doing when it stopped, either way.

**Clear crash records**, under the report, wipes the start history, the crash
dump and the kept log, so that the next report starts clean once a problem is
fixed. It does not touch settings or history.

If the cube never got far enough to show its web app, the installer's console
is the record instead. In **Logs & Console**, press **Reset Device**, wait ten
seconds and press **Download Logs**, then attach the file. That is the raw
console, so it can include your Wi-Fi network's name and the cube's MAC
address; delete those lines first if you would rather not post them.

### The wrong board

Pomocube is written for one board, the Waveshare ESP32-S3-Touch-LCD-1.28 with
touch. The installer reads the chip before it writes anything and refuses any
that is not an ESP32-S3, saying *Your ESP32 board is not supported* (or
whichever chip it found). Another ESP32-S3 board passes that check and installs,
then stays dark or ignores touch, because its screen and sensors are on other
pins. When the cube starts it asks the touch controller and the motion sensor to
answer. If neither does, it prints a `[board] WARNING` line in the installer's
console, repeated every fifteen seconds, and if the glass lights it says
**Unknown board**. The diagnostic report carries the same check.

## Privacy and security

Settings and credentials are stored in ESP32 Preferences/NVS. Passwords are
never printed to Serial or echoed into the web form. Standard Arduino IDE builds
do not enable NVS encryption by default, so credentials are not protected
against an attacker with physical flash access. Encrypted NVS would require a
custom partition/security provisioning flow beyond this MVP.

The dashboard polls `/live` for what the cube is doing now — every five seconds
while a timer runs (every second in a countdown's last minute), every twenty
otherwise — and refreshes its figures from history only when a timer starts or
stops, the one moment the recorded sessions change. In between, the timer and
session still open are counted on top of them in the browser, once a second:
*Focused today* and its ring, work and recovery, *This week*, *Past 30 days*
and the running side's target ring all move while you work, rather than
jumping when the timer ends. A timer still inside its first few seconds on a
new side is left out until the cube keeps it, and the Pomodoro tally changes
only when one completes or stops. It no longer reloads to refresh: it fetches the page and swaps the
live panel and the figures in place, so the scroll position, an open session
card and the keyboard focus survive a pause or a finished Pomodoro. A failed
fetch falls back to a reload. That endpoint reads no storage and is the single
authenticated route that does **not** defer deep sleep, so a dashboard left open
in a tab cannot silently override the sleep setting the way every other page
does.

While the tab is hidden — another tab in front of it, or the window minimised —
the dashboard stops asking altogether, so a tab left pinned all day does not
keep the cube awake at its faster clock. When you come back to it, the timer
face dims and says "Catching up with the cube." until the cube answers, which
is usually at once.

The local site uses PIN authentication, HttpOnly session cookies, and escaped
activity names. Sessions are held in a four-slot ring, so a phone and a
laptop can be signed in at once and the fifth login evicts the oldest; the
cookie carries `Max-Age=2592000` (30 days) and `SameSite=Lax` so a bookmarked
dashboard survives a browser restart. The ring is kept in NVS (its own
`pomosess` namespace, outside the settings schema), so a restart, a flat
battery or a firmware update does not sign every browser out. (Moving to 1.6
from an earlier version does, once: its new PIN retires every stored sign-in.) Only a SHA-256
of each token is stored, salted with the device PIN, so the flash holds nothing
a browser could present. A session is refused on the device once it is older
than 30 days. One signed in before the clock was set is dated when the clock
arrives, and one dated "later" than a clock that has since stepped backwards is
re-dated to the present rather than expired or kept for ever. A new sign-in
takes a free slot before it replaces anyone, and replaces the oldest when all
four are taken. The table also records which PIN it was written under, so a
factory reset or a repaired PIN leaves no stale table telling the glass a
browser is signed in. A new PIN retires every stored session, and regenerating
clears all four slots immediately.

Three wrong PINs in a row are free; after that the cube waits before it checks
another - two seconds, then four, doubling to five minutes - and while it waits
it does not check the PIN at all, right or wrong, and the sign-in page says how
long is left. A right PIN clears the count, and so does a day without a wrong
one. The count is kept in memory, so a restart clears it, but a restart needs
the cube in hand, and the PIN is in its menu anyway.

The PIN itself is shown only on the cube, under **Device PIN**: the Device
page does not print it, so a signed-in browser left open, or its cookie, does
not give the PIN away with it. And the cube refuses any form that another
website's page sends it. A sign-in, a clock correction or a setting has to
come from the cube's own pages, or from a program that names no website at
all, such as a phone shortcut using the control link.

**Signed-in browsers** on the Device page lists each one by browser and system
("Chrome on Windows", taken from what the browser says it is), when it signed
in, and when it was last seen since the cube restarted, with **Sign out** for
any browser but the one you are using. Regeneration happens in the browser
only, on the Device page, in two sizes. **New PIN only**, confirmed by typing
**NEW PIN**, replaces the PIN and signs out every browser but keeps the setup
password, the focus link and the control token, so the focus lock and phone
shortcuts carry on. **Regenerate PIN and setup password**, confirmed by typing
**REGENERATE** in full, replaces all four credentials. Neither is two presses
on a screen anyone holding the cube can open. Both pages then say where to read
what changed — **Device PIN** and **WiFi password** in the cube's own menu —
since the page that issues them is also the page that signs you out. **Sign
out this browser** on the Device page clears just the browser you are using.
HTTP on the local network is not transport-encrypted; do not reuse an
important password as the device PIN or setup password.

Each timer is appended when it closes, and its parent focus-session summary is
appended when the session ends. Every line is flushed immediately and carries a
CRC. No complete-history rewrite happens on timer ticks, and none happens at
boot either: startup repair reads the active segment only — a line can only be
torn by power failing during an append, and appends only ever reach the active
file, so a sealed segment was complete when it was sealed. That keeps boot cost
flat however much history has accumulated. The check is read-only unless a
damaged line is actually found, because a rewrite needs as much free space again
to hold its copy, which a store at its limit does not have.
