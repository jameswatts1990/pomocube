# Pomocube

**A desk cube that tracks your focus time.** Start a session, then rest a
numbered face on the desk to work on that activity; the round display shows the timer, and a small web app
served by the cube itself holds your settings, history and dashboard. Pip, a
small buddy, keeps you company on the glass, and an optional browser focus lock
holds back distracting sites while you work. Nothing goes to the cloud.

[![Latest release](https://img.shields.io/github/v/release/jameswatts1990/pomocube?label=firmware)](https://github.com/jameswatts1990/pomocube/releases/latest)
[![Install in the browser](https://img.shields.io/badge/install-in%20the%20browser-1f2321)](https://jameswatts1990.github.io/pomocube/)
[![Licence: personal use](https://img.shields.io/badge/licence-personal%20use%20only-1f2321)](#licence)

<p align="center">
  <img src="docs/images/glass/session-strip.png" alt="Five of the cube's screens, one session from start to finish: the standby clock, a running Pomodoro, Pomodoro complete, choosing a break length, and the session summary" width="860">
</p>

<p align="center"><sub>One session on the cube's round display, start to finish. Every
picture of the glass in this README is drawn by the firmware's own render code.</sub></p>

## Contents

- [How it works](#how-it-works)
- [Who it's for](#who-its-for)
- [Features](#features)
- [What you need](#what-you-need)
- [Getting set up](#getting-set-up)
- [Using the cube](#using-the-cube)
  - [Which side is which](#which-side-is-which)
  - [A session, screen by screen](#a-session-screen-by-screen)
  - [Meet Pip](#meet-pip)
  - [Touch and gestures](#touch-and-gestures)
  - [The menu](#the-menu)
  - [The web app](#the-web-app)
- [The focus lock](#the-focus-lock)
- [Troubleshooting](#troubleshooting)
- [More documentation](#more-documentation)
- [Licence](#licence)

## How it works

| | Step | What happens |
| :-: | --- | --- |
| 1 | **Name your sides** | Sides 1 to 4 are your activities, such as *Writing*, *Email*, *Reading* and *Admin*. Side 5, the base, is for breaks. |
| 2 | **Start a session** | Tap **Start session** on the clock. If Pip is on the glass, double tap for the clock first. Nothing is timed until you start, so moving the cube around never records anything by accident. |
| 3 | **Turn to focus** | Rest a side on the desk. After a few seconds its timer starts: a Pomodoro, or an open timer that counts up. |
| 4 | **Pick it up to pause** | Lift the cube and the timer stops. Put it back on the same side within five minutes to carry on. |
| 5 | **Turn to switch** | Turn to another side and that side counts in, then takes over. Tap the count to keep the first timer. |
| 6 | **See where the time went** | Open `http://pomocube.local/` for today's figures, targets, streaks and weekly and monthly charts. |
| + | **Quiet the distractions** *(optional)* | Add the [focus lock](#the-focus-lock) to your browser, and the sites you drift to step aside whenever a work timer runs. |

Only time the cube actually tracked counts. Pauses, time in your hand and idle
time are never added to an activity.

## Who it's for

Anyone who works at a desk and wants to see where their time really goes,
without an app or an account. It suits people who juggle a few distinct kinds
of work and want each to get its share, such as a student balancing revision
against coursework, or a freelancer making sure the invoicing gets done as well
as the client work.

Setup offers five example people to start from. Choosing one fills in the four
sides: most as Pomodoros, and those marked *timer* as a timer that counts up,
for work that runs as long as it takes or is billed by the hour. Side 5 is the
break whichever you choose, and you can change any side before you save, or
later on **Sides**.

| Example | Side 1 | Side 2 | Side 3 | Side 4 |
| --- | --- | --- | --- | --- |
| **Student** | Revision | Coursework | Reading | Research *(timer)* |
| **Freelancer** | Designing *(timer)* | Writing *(timer)* | Admin | Invoicing |
| **Software developer** | Coding *(timer)* | Code review | Debugging *(timer)* | Docs |
| **Researcher** | Lab work *(timer)* | Analysis | Writing | Reading |
| **Remote worker** | Deep work | Email | Planning | Learning *(timer)* |

## Features

| | Feature | In short |
| --- | --- | --- |
| ⏱️ | **Pomodoro or open timers** | Each side is a Pomodoro or a timer that counts up. Long breaks every few Pomodoros, a **+5 minutes** option when one ends, and custom break lengths. |
| 🧊 | **Turn to focus** | Up to four named, coloured activities and a break side. Picking the cube up pauses; turning it switches. |
| 🔵 | **A glanceable round display** | Text stays upright on every face. A progress ring, a clock you can check without stopping the timer, 12- or 24-hour time, larger text if you want it, and a light or dark look. A finished Pomodoro flashes the glass between dark and light to catch your eye. |
| 👀 | **[Pip](#meet-pip)** | A small buddy who can take the timer's place. Pip looks about, blinks, celebrates a finished Pomodoro, smiles on a break, hops when you tap, and falls asleep when left alone. |
| 🔒 | **[The focus lock](#the-focus-lock)** (optional) | A browser extension for Chrome, Edge and Firefox that holds back distracting sites while a work timer runs and lets them back when it stops. Sixteen ready-made groups of sites, and a list of its own for any side. |
| 📊 | **A local dashboard** | What the cube is doing now, today's focus time and streak, daily and weekly targets with rest days, a review of each week, the year at a glance and the patterns in it, in any browser on your network. |
| 🗂️ | **History you own** | Sessions are stored on the cube and survive power cuts. Export CSV (ready for a spreadsheet or timesheet) or JSON, which a new cube can import. Exclude or trim a timer that should not count, and add notes. |
| 💎 | **Marks** | A small collection of earned marks: crystals for hours of focus and cairns for Pomodoros. |
| 🌿 | **Reminders** (optional) | Gentle reminders to stretch, drink water and rest your eyes, and one of your own, counted in minutes worked, with quiet hours. |
| 📶 | **Up to four Wi-Fi networks** | Home, the office and anywhere between. Timers and history carry on without any network at all. |
| 🔋 | **Battery or USB** | Runs from USB, or from an optional LiPo cell with an estimate of the time left. |
| ⬆️ | **Updates without a cable** | Install a new release from the web app's **Device** page. Settings and history are kept, and a release that cannot start properly is undone by itself. |
| 🧩 | **Extras** | A webhook, a control link for phone shortcuts, and guides for silencing an iPhone with a Shortcut or an NFC tag. |
| ❓ | **Help built in** | The web app's **Help** page draws every face, gesture and screen, using your own side names and colours. |

## What you need

| Item | Details |
| --- | --- |
| **Board** | [Waveshare ESP32-S3-Touch-LCD-1.28](https://link.amazon/B0fPk3vt7)\*: a round 240×240 touch display with a built-in motion sensor ([Waveshare's documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28)). Other ESP32-S3 boards install but stay dark. |
| **Enclosure** | A 3D-printed cube with faces labelled 1 to 5, from the Pomocube model on MakerWorld. The board goes in with its USB-C edge towards side 3, the wall on the right (see [Which side is which](#which-side-is-which) and [Mounting the board](docs/USER_GUIDE.md#mounting-the-board)). |
| **Cable** | A USB-C cable that carries data, not a charge-only one. |
| **Computer** | Desktop **Chrome** or **Edge**, for the one-off install only (see [No Chrome?](#no-chrome)). |
| **Wi-Fi** | A **2.4 GHz** WPA2 network with a password. Networks that ask for a username (eduroam, most office Wi-Fi) need the cube registered on their device network instead (see [Troubleshooting](#troubleshooting)). |
| **Battery** *(optional)* | A single 3.7 V LiPo cell **with a protection circuit** and a **2-pin 1.25 mm** (Micro JST 1.25 / MX1.25) plug, such as [this cell](https://link.amazon/B0hBJdNOi)\*, which has the right plug. See below. |

<details>
<summary><strong>Choosing a battery</strong></summary>

<br>

| | Battery |
| --- | --- |
| Recommended | **1000 mAh**, such as an 803040 cell (40 × 30 × 8 mm). The board charges at 1 A, so a smaller cell is charged harder than it should be. |
| Largest that fits | A 103450 (50 × 34 × 10 mm), such as this [2000 mAh cell](https://www.ebay.co.uk/itm/157912794953) on eBay UK. |
| Plug | 2-pin **1.25 mm**. A PH 2.0 plug is too big for the board's socket. |
| Protection | Required: the board has none of its own. |
| Battery life | Not yet measured on a board. The [power model](docs/HARDWARE_NOTES.md#where-the-current-goes) suggests up to about 18 hours with a timer running on a 1000 mAh cell; treat that as a ceiling rather than a promise, and expect to charge the cube every day it is in use. Once it has run down a charge, the **Battery** card on **Device** shows how long yours actually lasted. |

> [!WARNING]
> Before plugging a battery in, check that its red wire lines up with **+** on
> the board's battery socket. 1.25 mm plugs have no fixed polarity between
> sellers, and a reversed cell can damage the board.

</details>

**What it costs.** All in, a cube costs about £35 to build:

| Part | Approximate cost |
| --- | --: |
| Board | £20 |
| LiPo cell | £8 |
| Filament for the body | £5 |
| **Total** | **≈ £35** |

<sub>\* The Amazon links are affiliate links: as an Amazon Associate I earn from
qualifying purchases, at no extra cost to you.</sub>

## Getting set up

Setting up takes about ten minutes: five to install, a few more for the
wizard.

### 1. Install the firmware

<img align="right" src="docs/images/installer.png" alt="The browser installer: a new cube or an update, the first install steps and the Install Pomocube button" width="300">

Open the installer in Chrome or Edge:

**`https://jameswatts1990.github.io/pomocube/`**

1. Connect the cube with a data cable, to a USB socket on the computer itself
   rather than a hub.
2. Press **Install Pomocube** and choose the cube's serial port.
3. Follow the page: it shows each window you will see, with the button to
   press.

| Installing on… | **Erase device** | What happens |
| --- | :-: | --- |
| A new cube | ✅ ticked | The board is cleared and the cube starts at setup. |
| A cube you already use | ⬜ unticked | Settings and history are kept, and the cube restarts by itself when done. |

**After the first install, updates need no cable.** Install each later
release from the web app: download the release's file ending **-app.bin**,
then open **Device → Firmware update**, choose it and type the PIN. Settings
and history are kept, and if the new firmware cannot start properly the cube
goes back to the old one by itself. See the
[user guide](docs/USER_GUIDE.md#updating-the-cube).

#### No Chrome?

Only the install needs Chrome or Edge, because only they can reach a USB
device from a web page. Borrow a computer that has one for a few minutes, or
install one just for this and remove it afterwards. Once the cube is set up,
its web app is an ordinary page: Safari, Firefox and phone browsers use it
normally.

<br clear="right">

### 2. Connect to the cube

<table>
  <tr>
    <td align="center" width="33%"><img src="docs/images/glass/setup-welcome.png" alt="The welcome screen: Pomocube, Make focus feel tangible, and a Continue button" width="200"></td>
    <td align="center" width="33%"><img src="docs/images/glass/setup-join.png" alt="The setup screen showing the cube's own Wi-Fi network name and password" width="200"></td>
    <td valign="top">
      <ol>
        <li>Tap <strong>Continue</strong> on the display. It shows a Wi-Fi network called <code>POMO-CUBE-</code> followed by four characters, and a password.</li>
        <li>Join that network from your phone or laptop. The setup page should open by itself; if it does not, go to <code>http://192.168.4.1/</code>.</li>
        <li>Enter the six-digit PIN shown on the display.</li>
      </ol>
    </td>
  </tr>
  <tr>
    <td align="center"><sub>Welcome</sub></td>
    <td align="center"><sub>Join the cube's network</sub></td>
    <td></td>
  </tr>
</table>

### 3. Follow the setup wizard

The wizard in the browser has five steps and takes five to ten minutes. The
sign-in page that opens it says what the cube is and what the next few minutes
hold. Its page counter and this table use the same numbers:

| Step | What you do |
| :-: | --- |
| 1 | **Network and time.** Choose your Wi-Fi. The cube tests the password before moving on and tells you if it fails. The time zone, clock, date order and first day of the week are filled in from your browser and shown as one card; check it, and open it to change anything. |
| 2 | **How the cube works.** Whether your sides count down in Pomodoros or count up until you stop, whether a running timer stays readable across the room, how bright the screen is against battery, and which reminders you want. |
| 3 | **Your four sides.** Name them yourself, or start from a template such as *Student* or *Freelancer* (see [Who it's for](#who-its-for)) and change what you like. Each can still be a Pomodoro or a timer on its own. |
| 4 | **Calibration.** The page asks for each numbered face in turn. Rest it on the desk and hold it still: after a moment the cube captures that side by itself, with a ring on its display filling as it does, and the page moves on. The phone can stay on the desk. |
| 5 | **Try a session.** A couple of minutes of practice in five beats - start, pause by lifting, glance at the clock, rest on break, end. The cube's screen says what to do next and the page keeps up. Nothing is saved. **Finish setup** (or **Skip**) ends the wizard. |

The last page tells you to rejoin your normal Wi-Fi and gives the cube's
address, usually `http://pomocube.local/`. Your browser asks for the PIN once
more there. If your phone cannot open that address, scan the code on the
cube's display instead: until the dashboard has been opened from home Wi-Fi,
the cube's first standby shows it, with the PIN underneath.

<p align="center">
  <img src="docs/images/glass/calibrating.png" alt="The display during calibration, asking for side 1, the wall on your left" width="180">
  <br><sub>The display follows the calibration step by step.</sub>
</p>

### 4. Start focusing

A new cube's standby opens on Pip. Double tap for the clock, tap **Start
session**, then rest the cube on the side you want to work on. After a few
seconds the timer starts. Swipe up from the bottom of the glass when you are
done to end the session and see its summary. The **Help** page in the web app
draws a whole session, start to finish, if you skipped the practice or want a
reminder.

## Using the cube

### Which side is which

Hold the cube with the display facing you, text upright:

| Side | Where it is | What it does |
| :-: | --- | --- |
| **1** | the wall on your left | activity |
| **2** | the wall above the display | activity |
| **3** | the wall on your right | activity |
| **4** | the wall below the display | activity |
| **5** | the base, behind the display | break selector |
| — | display face down | pause, then sleep |

Put the cube screen-down to pause a running timer; with no session open, leave
it there a few seconds and it goes to sleep. Tap the glass to wake it.

### A session, screen by screen

<table>
  <tr>
    <th width="200">Screen</th>
    <th>What it means</th>
    <th>What you can do</th>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/standby.png" alt="Standby: the date, today's focus total, the time, a streak and a Start session button" width="170"></td>
    <td><strong>Standby.</strong> The clock, with today's focus time and your streak. The rim fills through the day. A new cube shows <a href="#meet-pip">Pip</a> here instead; the cube remembers which you left up.</td>
    <td>Tap <strong>Start session</strong>, then rest a side on the desk. From Pip, double tap for the clock first. A side does nothing on its own outside a session.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/provisional.png" alt="Starting: Writing, starting in a moment, tap to cancel" width="170"></td>
    <td><strong>Starting.</strong> A short countdown before the side's timer begins, so a cube that is only being moved does not start anything.</td>
    <td>Wait, or tap to cancel.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/running.png" alt="Running: Writing, 18:20, Pomodoro, with a progress ring" width="170"></td>
    <td><strong>Running.</strong> The activity, the time left (or counted, on an open timer) and a progress ring in the side's colour.</td>
    <td>Tap to pause. Swipe down for the clock, up to end. Hold for the menu.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/glance.png" alt="The clock glance over a running timer, with the timer's digits in a chip" width="170"></td>
    <td><strong>Clock glance.</strong> The time of day, with the timer still running in a chip below.</td>
    <td>Tap to go back. Nothing stops.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/paused.png" alt="Paused by a tap, with Resume and End buttons" width="170"></td>
    <td><strong>Paused.</strong> The figure and ring freeze where they stopped.</td>
    <td><strong>Resume</strong> or <strong>End</strong>.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/in-the-hand.png" alt="Paused in the hand: set it back to resume, with Keep and End buttons" width="170"></td>
    <td><strong>In your hand.</strong> Picking the cube up pauses the timer.</td>
    <td>Set it back on the same side within five minutes to carry on.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/switching.png" alt="Switching: Reading starting in 7, tap to cancel" width="170"></td>
    <td><strong>Switching.</strong> You turned a running timer to another side; that side counts in, then its timer starts and the first one is saved.</td>
    <td>Tap to cancel and keep the first timer, paused, or lift the cube to put it back.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/pomodoro-complete.png" alt="Pomodoro complete, with Start break and +5 minutes buttons" width="170"></td>
    <td><strong>Pomodoro complete.</strong> The glass flashes between dark and light for five seconds, then waits. The dots count Pomodoros towards a long break.</td>
    <td><strong>Start break</strong>, <strong>+5 minutes</strong>, or turn the cube to start something else.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/break-length.png" alt="The break selector: 5, 15, 30 or 60 minutes, or Custom" width="170"></td>
    <td><strong>Break selector.</strong> Shown on side 5, the base.</td>
    <td>Choose one of four lengths (5, 15, 30 or 60 minutes until you change them on <strong>Sides</strong>), or <strong>Custom</strong>.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/break-over.png" alt="Break over: turn to an activity or tap to rest again" width="170"></td>
    <td><strong>Break over.</strong> The glass flashes twice to call you back.</td>
    <td>Turn to an activity, or tap to rest again.</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/glass/session-ended.png" alt="Session ended: 1h 42m focused in a 2h 5m session" width="170"></td>
    <td><strong>Session ended.</strong> Focused time against the session's wall time; the difference is pauses and breaks.</td>
    <td>Tap for the clock.</td>
  </tr>
</table>

<details>
<summary><strong>More screens: larger text, marks, reminders and sleep</strong></summary>

<br>

| | | |
| :-: | :-: | :-: |
| <img src="docs/images/glass/running-larger.png" alt="A running timer in larger text: Writing above 18:20, Pomodoro, Tap to pause" width="170"> | <img src="docs/images/glass/marks.png" alt="An earned mark: Diamond, with a column of dots for browsing" width="170"> | <img src="docs/images/glass/life-support.png" alt="A reminder: Stretch break" width="170"> |
| **Larger text.** Under **Settings → Appearance**, for a timer you can read from across the room. | **Marks.** Crystals for hours of focus and cairns for Pomodoros. Drag up or down to browse older and newer ones. | **Reminders.** A reminder to stretch, drink water or rest your eyes, if you turned them on. |
| <img src="docs/images/glass/in-the-air.png" alt="In the air: place on a side, with an End session button" width="170"> | <img src="docs/images/glass/still-on.png" alt="Still on Writing? Last seen 12:59 pm, with Yes and End buttons" width="170"> | <img src="docs/images/glass/asleep.png" alt="Resting: tap to wake" width="170"> |
| **In the air.** The cube is moving and no side is down. | **Still on?** An open timer left untouched for a while. **Yes** keeps it all; **End** keeps it to when you were last seen. | **Resting.** Tap the glass to wake the cube. |

</details>

### Meet Pip

<p align="center">
  <img src="docs/images/glass/pip-strip.png" alt="Pip on five screens, on the dark glass: wide awake on standby, looking sideways beside a five-minute timer, beaming at a finished Pomodoro, smiling on a break, and asleep on a dimmed standby" width="860">
  <br><sub>Pip on standby, beside a timer, at a finished Pomodoro, on a break, and asleep.</sub>
</p>

Pip is the cube's buddy: a face that can take the place of the timer's digits,
for when a countdown feels like a deadline. Drag across the middle of the glass
or double tap, and the digits become Pip above the time put in so far. Double
tap again for the digits. The timer runs exactly as before.

- **Pip keeps you company.** Pip looks about, blinks and breathes, settles in
  after twenty minutes on one timer, perks up in a Pomodoro's last minute and
  smiles on a break.
- **Pip notices things.** A tap makes Pip look at you and hop; keep tapping
  and Pip giggles, then gets cross. Tilt the cube and Pip's eyes follow the low
  side. Pick the cube up or move it, and Pip starts.
- **Pip has moments.** With **Buddy cameos** on (the default), Pip steps in
  for a second or so: a celebration when a Pomodoro finishes, a stretch and a
  yawn when a break is over, a tired look when the battery runs low.
- **Pip naps.** On standby Pip grows drowsy and falls asleep if left alone.

A tap on Pip never pauses or presses anything. Pause from the digits, the menu
or by lifting the cube. A new cube opens standby on Pip and the timers on the
digits; after that the cube remembers which you left up.

### Touch and gestures

| Do this | To | Works on |
| --- | --- | --- |
| **Tap Start session** | open a session | standby |
| Rest a side on the desk | start that activity | in a session |
| **Tap** a running timer | pause it (**Resume** or **End**) | running timers |
| **Pick the cube up** | pause; put it back on the same side within 5 minutes to carry on | running timers |
| **Turn** to another side | switch activity after that side's count | any time in a session |
| **Swipe down** from the top | check the clock without stopping the timer | running and paused timers |
| **Swipe up** from the bottom | end the session (it asks first) | running and paused timers |
| **Drag across** the middle | step through the timer (or clock), Pip and your two kinds of marks | running timers and standby |
| **Double tap** | open Pip, or go straight back to the timer or clock | running timers and standby |
| **Tap** Pip | Pip looks at you and hops; nothing pauses | Pip |
| **Drag up or down** on a mark | browse older and newer marks | marks |
| **Long press** (about two-thirds of a second) | open the menu | anywhere |

<p align="center">
  <img src="docs/images/web-help-gestures.png" alt="The help page in the web app, drawing each gesture on the round display" width="720">
  <br><sub>The web app's Help page draws every gesture, with your own side names and colours.</sub>
</p>

### The menu

<img align="right" src="docs/images/glass/menu.png" alt="The menu: a ring of icons around the selected entry, End session, Session running" width="200">

Long press anywhere to open the menu: a ring of twelve entries around the
glass. Tap an entry to select it and read its line, tap the middle to use it,
and tap **Close** at the top of the middle, or hold again, to leave. Moving the
cube does not close it. Entries that end something or take the cube off the
network ask for a second tap.

Clockwise from the top:

| Entry | Shows | Tap the middle to |
| --- | --- | --- |
| End session | whether a session is running | end it (tap twice) |
| Sleep now | whether deep sleep is on | sleep (tap twice) |
| Screen | the brightness preset | step through the three presets |
| Appearance | light, dark or by time | step through the three |
| Reminders | how many reminders are set | turn all reminders off, or back on |
| WiFi status | the IP address, or why it is offline | try now, switch the radio off (tap twice), or back on |
| WiFi password | the setup network's password | — |
| Battery status | charge and the time left | — |
| Storage | how full the history is | — |
| Device PIN | the PIN for the web app | show a QR code your phone can scan to open the web app |
| About | the firmware version | show a QR code for the installer site's help; two quick taps restart the cube |
| Today | today's focus against your targets | step through the sides, each against its own target |

<br clear="right">

### The web app

Open `http://pomocube.local/` (or the IP address shown under **WiFi status** in
the cube's menu) on any device on the same network. It works on a phone too,
and can be added to the home screen.

| Page | What's there |
| --- | --- |
| **Today** | What's running, with Pause, Resume and End session, today's figures against your targets, today's sessions, the next marks, and **Set up focus** for the [focus lock](#the-focus-lock). On the first day of your week, last week's review. It can sit on a phone's home screen. |
| **History** | Charts by week and activity, the year at a glance, patterns, past sessions, the marks shelf, CSV and JSON export, import, exclusions, notes and delete. |
| **Sides** | Names, colours, timer lengths, break lengths, daily and weekly targets, rest days and orientation calibration. |
| **Settings** | Screen and battery, appearance (including Pip's cameos), how the cube reads the desk, focus habits and reminders. |
| **Device** | Wi-Fi and up to three more networks, battery, memory, signed-in browsers, PIN, **Firmware update**, a backup of your settings, the diagnostic report, factory reset, and the links for the focus lock and automation. |
| **Help** | The illustrated guide to every gesture and screen, and answers to common questions, with a search box. |

<table>
  <tr>
    <td width="70%"><img src="docs/images/web-dashboard.png" alt="The Today page: what the cube is doing now, today's focus time and the week's charts"></td>
    <td width="30%" valign="top"><img src="docs/images/web-dashboard-phone.png" alt="The Today page on a phone, showing the running timer"></td>
  </tr>
  <tr>
    <td align="center"><sub>Today, on a laptop</sub></td>
    <td align="center"><sub>…and on a phone</sub></td>
  </tr>
</table>

<details>
<summary><strong>More of the web app: History and the screens on Help</strong></summary>

<br>

<p align="center">
  <img src="docs/images/web-history.png" alt="The History page with a week of sessions, charted by activity" width="720">
  <br><sub>History: where the hours went, by activity, with exports.</sub>
</p>

<p align="center">
  <img src="docs/images/web-help-screens.png" alt="Twelve of the cube's screens drawn on the Help page: clock standby, a running timer, Pomodoro complete, the break selector, the device menu and more" width="720">
  <br><sub>Help draws the cube's screens from the same layout the display uses.</sub>
</p>

</details>

The full reference, covering every setting, reminder, export column and
automation option, is in the [user guide](docs/USER_GUIDE.md).

## The focus lock

<img align="right" src="web/focus-extension/mark.svg" alt="The focus lock's mark: a padlock made from the Pomocube disc" width="72">

**Quiet the distractions.** The focus lock is an optional browser extension
that follows your cube. While a work timer runs, the sites you would drift to
step aside; when the timer ends, pauses or you take a break, they come back on
their own. It is deliberately easy to switch off: friction, not a cage.

<p align="center">
  <img src="docs/images/focus-lock-settings.png" alt="The focus lock's settings in the dark look: Quiet the distractions, the focus link with Check now, the shared list in Allow only these mode with group cards showing their sites' logos, and a Now panel reading Locked, Holding sites back, 19 minutes left, Writing, side 1" width="760">
  <br><sub>The lock's settings, holding sites back while side 1 runs.</sub>
</p>

<table>
  <tr>
    <td width="36%" align="center"><img src="docs/images/focus-lock-popup.png" alt="The toolbar popup: the shut padlock, Locked, Holding sites back, 19 minutes left, with Check now, Settings and Open the cube's web app" width="280"></td>
    <td width="64%" align="center"><img src="docs/images/focus-lock-paused.png" alt="The pause page: the padlock, Back to it., youtube.com is set aside while you focus, Focusing on Writing, 19 min left, and Open the cube's web app"></td>
  </tr>
  <tr>
    <td align="center"><sub>The toolbar button</sub></td>
    <td align="center"><sub>A site that has stepped aside</sub></td>
  </tr>
</table>

| | |
| --- | --- |
| **Two ways to hold back** | **Allow only these** (the default): only the sites you choose open while you focus. **Block only these**: only the sites you choose step aside. |
| **Ready-made groups** | Sixteen lists to tick, each shown by its sites' logos - Social, News, Video, Betting, Google Workspace, Microsoft 365, Code, Research papers, AI assistants and more - plus sites of your own. |
| **A list per side** | One shared list for every side, or a list of its own for any side. The cube says which side is running and the lock follows. |
| **Always open** | The cube's web app, and everything else on your own network, so you can always end a timer. |
| **The padlock** | The toolbar button's shackle shuts while sites are held back. Its summary says what the lock is doing and how long is left. |
| **Back to it.** | A held-back site shows what you are focusing on and the minutes left, with a way to the cube's web app. |
| **Tells you** | A quiet desktop notice when a Pomodoro or a break is over, at *Still on?*, and if the cube stops answering during a session. |
| **Works in** | Desktop **Chrome** and **Edge**, and **Firefox** 128 or later from its own download. It follows the glass within about 30 seconds. |

### Setting up the lock

In the cube's web app, press **Set up focus** at the foot of **Today**. The
**Focus link** page it opens walks through this with pictures, and gives you
the link ready to paste.

1. Download [`focus-lock.zip`](https://jameswatts1990.github.io/pomocube/focus-lock.zip)
   from the installer site and unzip it.
2. Go to `chrome://extensions` (or `edge://extensions`) and turn on
   **Developer mode**.
3. Press **Load unpacked** and choose the unzipped folder. The lock's settings
   open by themselves, in a tab.
4. Paste the **focus link** from the cube's Focus link page and press **Check
   now**, then **Allow**. The lock asks the cube there and then, and says what
   it is doing.
5. Choose your sites. **Allow only these** starts with Google Workspace,
   Microsoft 365, Chat and meetings, and Search and reference ticked. Tick the
   groups you work in, or switch to **Block only these**.
6. Press **Save**, then **Allow** when the browser asks.

**In Firefox**, download
[`focus-lock-firefox.zip`](https://jameswatts1990.github.io/pomocube/focus-lock-firefox.zip)
instead and load it from `about:debugging` (**This Firefox → Load Temporary
Add-on…**, then `manifest.json`). Release Firefox keeps an add-on loaded this
way only until it restarts; the
[lock's README](web/focus-extension/README.md#in-firefox) says how to keep it.

> [!TIP]
> The same **Focus link** page has illustrated guides for silencing an iPhone
> with a Shortcut or an NFC tag. Managed work laptops often refuse extensions
> loaded this way; use it on a personal machine or ask IT to allow it. The
> [focus lock's README](web/focus-extension/README.md) covers every setting,
> the full lists, permissions and Android recipes.

## Troubleshooting

Click a problem to see the answer.

### Installing

<details>
<summary><strong>The installer doesn't see the cube</strong></summary>

It is usually the cable: try one you know carries data, and a USB socket on
the computer itself rather than a hub. Close anything else using the port (for
example Arduino IDE's Serial Monitor). If it still doesn't appear, hold
**BOOT**, tap **RESET**, release **BOOT**, and press Install again.
</details>

<details>
<summary><strong>The installer says "Your ESP32 board is not supported"</strong></summary>

The board is not an ESP32-S3, so nothing was written. Pomocube needs the
Waveshare ESP32-S3-Touch-LCD-1.28.
</details>

<details>
<summary><strong>The display stays dark after installing</strong></summary>

Tap **RESET** once. If it stays dark, open **Logs & Console** in the installer
window and press **Reset Device**: the first lines say what the firmware found
when it started. A `[board] WARNING` line means the board did not answer like
the Waveshare one. Another ESP32-S3 board installs without complaint and then
stays dark or ignores touch.
</details>

### Setting up and Wi-Fi

<details>
<summary><strong>I can't see the <code>POMO-CUBE-</code> network</strong></summary>

It is 2.4 GHz only. Make sure your phone or laptop isn't limited to 5 GHz. If
the display doesn't respond to a tap, it shows the network name and password by
itself after a few seconds.
</details>

<details>
<summary><strong>The setup page doesn't open</strong></summary>

Go to `http://192.168.4.1/` yourself. On a phone, turn off "switch to mobile
data" for that Wi-Fi network while you set up. If the phone says the network
has no internet, choose to stay connected: the cube's network never has any.
On an iPhone, if the setup window closes, choose **Use Without Internet** and
open `http://192.168.4.1/` in Safari.
</details>

<details>
<summary><strong>The cube won't join my Wi-Fi</strong></summary>

The wizard reports each failure separately:

| Message | What to do |
| --- | --- |
| *Not found* | The cube only joins 2.4 GHz. If your router uses one name for both bands, it may need a separate 2.4 GHz name. |
| *Password refused* | Check the password. WPA2-Enterprise (username and password) is not supported. |
| *Didn't finish checking the password* | Usually a wrong password, but a weak signal does the same. Try with the cube near the router first. |
| *Timed out* | Move the cube nearer the router and try again. |

**University or office Wi-Fi:** register the cube on your IT service's device
or IoT network. Look for "device registration" or "games consoles" on their
pages. The cube's MAC address is on **Device**, and under **WiFi status** on
the display. Such networks often keep devices apart, so a laptop may not reach
the cube there. Saving a phone hotspot as another network gets around that;
the line *Can't open? See Help* under **WiFi status** points to the same answer
in the web app's Help.
</details>

<details>
<summary><strong><code>pomocube.local</code> doesn't open</strong></summary>

Some networks and devices do not support `.local` names. Use the IP address
from **WiFi status** in the cube's menu instead. Two cubes on one network share
the name, so reach the second by its IP.
</details>

<details>
<summary><strong>My Wi-Fi went down, or the cube says "No known network here"</strong></summary>

After 30 seconds without any of its saved networks (up to a minute with four
saved), the cube brings back its setup network for ten minutes so you can reach
it. Join it from a phone, sign in, and add this network on **Device**; the cube
holds up to four. Otherwise leave it: it retries every fifteen minutes, or
straight away if you move the cube or tap **WiFi status** in the menu. Timers and
history carry on regardless.
</details>

<details>
<summary><strong>The cube is offline and its setup network will not show</strong></summary>

Open the menu, select **WiFi status**, and tap the middle three times, quickly.
The setup network comes up on its own and the cube stops trying its saved
networks, so your phone can find it; the clock reads *Setup network on*. Then
fix the network on **Device** as above.

If **WiFi status** says *Password or signal*, the network never finished
checking the password. Usually the password is wrong, but a weak signal does
the same, so try the cube next to the router first. *Password refused* means
the network said no outright.
</details>

<details>
<summary><strong>Help without a browser, or restarting the cube</strong></summary>

In the menu, one tap on **About** shows a code that opens the installer site's
help on your phone. Two quick taps restart the cube, saving any running timer
first.
</details>

<details>
<summary><strong>I don't know the PIN or setup password</strong></summary>

Both are in the cube's menu: long press, then tap **Device PIN** or
**WiFi password** on the ring. The value shows as soon as the entry is selected. A new PIN can be made on the
**Device** page.
</details>

### Time and orientation

<details>
<summary><strong>The clock reads SYNC REQUIRED</strong></summary>

The cube has not set its clock yet. It gets the time from the internet once on
Wi-Fi, or from any browser that opens its pages. Check the time zone under
**Settings → Appearance**.

**No known network nearby?** After a flat battery somewhere the cube has no
saved network, give it your phone's clock. If its setup network is not showing,
open **WiFi status** in its menu and tap once when it reads *Tap to try now*.
Join `POMO-CUBE-XXXX` from the phone with the password under **WiFi password**,
and open `http://192.168.4.1/`. The sign-in page is enough; no PIN is needed
for the clock. A clock set by a time server is never changed this way.
</details>

<details>
<summary><strong>A side starts the wrong activity, or the text is upside down</strong></summary>

Calibrate again from **Sides → Orientation calibration**. If one side's result
is highlighted, the wrong face was on the desk for that step: capture it again.
</details>

<details>
<summary><strong>Knocks on the desk start or pause timers</strong></summary>

Under **Settings → How the cube reads the desk**, choose **Ignores knocks**.
</details>

### Battery, storage and the web app

<details>
<summary><strong>The battery runs down quickly</strong></summary>

Most of the power goes on Wi-Fi. Choose **Longest battery** under **Settings →
Screen and battery**, or switch the radio off from the cube's menu (two taps on
**WiFi status**) when you don't need the web app. A new cube goes into deep sleep
after an hour idle with no session open, which should save the most (how much
is still to be measured); tap the glass to wake it. If a tap ever fails to wake it, press RESET on the board, so keep
RESET reachable. See [hardware notes](docs/HARDWARE_NOTES.md).
</details>

<details>
<summary><strong>A page in the web app comes back blank</strong></summary>

Reload it. If it keeps happening, check the memory figure on **Device** and
restart the cube from its menu.
</details>

<details>
<summary><strong>History storage is nearly full</strong></summary>

The cube warns you at 80%, then deletes the oldest sessions to make room, so
export a copy from **History** first. At typical use it holds more than a year.
</details>

### The focus lock

<details>
<summary><strong>The lock says the cube is unreachable, or refused the link</strong></summary>

*Cube unreachable* means the browser could not reach the cube: check it is on
and on the same network as this computer. A cube with no session open may
simply be asleep. If `pomocube.local` does not open in this browser, paste the
numeric-address version of the link from the cube's **Focus link** page
instead. *The cube refused this link* means the link is out of date: copy it
again from the same page.
</details>

<details>
<summary><strong>Sites still open while a work timer runs</strong></summary>

Open the lock from the toolbar and press **Check now**: the padlock's shackle
is shut while sites are held back, and the lock follows the glass within about
30 seconds. If the browser's permission was declined at **Save**, press
**Save** again and choose **Allow**; in Firefox, grant it under the add-on's
**Permissions** in `about:addons`. Sites also stay open on a break unless you
chose to hold the shared list through breaks.
</details>

<details>
<summary><strong>The lock is gone from Firefox</strong></summary>

Release Firefox keeps an add-on loaded from `about:debugging` only until it
restarts. Load it again the same way, or see the
[lock's README](web/focus-extension/README.md#in-firefox) for keeping it.
</details>

### Updates

<details>
<summary><strong>Device refuses the update file</strong></summary>

Choose the file ending **-app.bin**. The one ending **-full.bin** is for the
browser installer. Device says why it refused: end an open session first,
plug the cube in if its battery is below 30%, or wait a few minutes if the
last update is still confirming itself.
</details>

<details>
<summary><strong>The cube went back to the old version after an update</strong></summary>

The new firmware did not start properly, or reached no network within five
minutes, so the cube put the old one back by itself; nothing of yours is lost.
Download the file again and retry, and don't unplug the cube in the first
minute. If it goes back twice, send the diagnostic report (below).
</details>

<details>
<summary><strong>The cube does not come back after an update</strong></summary>

Give it two minutes. If the web app still does not answer, press RESET: a
reset before the new firmware has kept itself starts the old one. If neither
works, reinstall from the browser installer with **Erase device** unticked.
</details>

### Getting help and starting over

<details>
<summary><strong>Reporting a problem</strong></summary>

On the cube's **Device** page, open **Diagnostic report** and press **Copy
report**, then paste it into a
[bug report](https://github.com/jameswatts1990/pomocube/issues/new?template=bug-report.yml).
It leaves out network names, addresses, the MAC address, the PIN, passwords and
activity names. If the cube never got that far, attach the file from
**Download Logs** in the installer's **Logs & Console** instead.
</details>

<details>
<summary><strong>Starting over, or passing the cube on</strong></summary>

On the **Device** page, open **Factory reset** at the bottom. It erases
everything on the cube - history, settings, Wi-Fi networks, the PIN and every
sign-in - keeps the firmware, and restarts into first-time setup. It asks twice
and cannot be undone, so export your history first. If you cannot reach the web
app, reinstall with **Erase device** ticked, which does the same and reinstalls
the firmware.
</details>

## More documentation

| Document | For |
| --- | --- |
| [User guide](docs/USER_GUIDE.md) | Everything the cube does, in detail: every setting, reminder, export column and automation option |
| [Release notes](RELEASE_NOTES.md) | What changed in each version |
| [Focus lock](web/focus-extension/README.md) | The browser extension's settings and permissions |
| [Building from source](docs/DEVELOPMENT.md) | Arduino IDE setup, board settings, tests and releases |
| [Hardware notes](docs/HARDWARE_NOTES.md) | Power, battery gauge and deep-sleep limits |

## Licence

Pomocube is **free for personal and other non-commercial use**. It is not
open source: you may not sell cubes, kits, boards with the firmware on them, or
the firmware itself.

| You want to… | Allowed? |
| --- | --- |
| Build a cube for yourself, or as a gift | ✅ Yes |
| Print the enclosure, change the firmware, share your changes for free | ✅ Yes, non-commercially, with credit |
| Use it at school, at a charity or in research | ✅ Yes |
| Sell cubes, kits, prints of the enclosure or the firmware | ❌ Not without a commercial licence |

**Buying or selling a cube.** Cubes can be bought from me, James Watts
(Trinkify3D). To sell them yourself, you need an active
[Trinkify3D commercial tier licence](https://makerworld.com/en/@Jameswatts1990).

| Part | Licence |
| --- | --- |
| Firmware, web pages, browser extension, scripts and tests | [PolyForm Noncommercial 1.0.0](LICENSE) |
| README, documentation, images and the enclosure model | [CC BY-NC 4.0](LICENSE-DESIGN) |
| Display font (Nunito) | SIL Open Font License 1.1 |

Versions before 1.4.0 were released under the MIT licence; copies obtained
then keep those terms.
