# Pomocube

A desk cube that tracks your focus time. Rest a numbered face on the desk to
start that activity; the round display shows the timer, and a small web app
served by the cube itself holds your settings, history and dashboard. Nothing
goes to the cloud.

<p align="center">
  <img src="docs/images/web-dashboard.png" alt="The cube's dashboard in a browser: what the cube is doing now, today's focus time and the week's charts" width="720">
</p>

## Features

- **Turn to focus.** Sides 1 to 4 are your activities; you name them and pick
  their colours. Side 5 (the base) is for breaks. Turning the cube switches
  activity, and picking it up pauses the timer.
- **Pomodoro or open-ended timers** for each side, with long breaks every few
  Pomodoros, a **+5 minutes** option when a Pomodoro ends, and custom breaks.
- **Only tracked time counts.** Pauses, time in your hand and idle time are
  never added to an activity.
- **A round, glanceable display** that keeps text upright on every face, with
  a progress ring, a clock you can check without stopping the timer, a
  12- or 24-hour clock, larger text if you want it, and a light or dark look.
- **A local dashboard** at `http://pomocube.local/`: what the cube is doing now,
  today's focus time and streak, daily targets, and weekly and monthly charts.
- **History you own.** Sessions are stored on the cube, survive power cuts, and
  export as CSV (one ready for a spreadsheet or timesheet) or JSON, which a new
  cube can import. Exclude or trim a timer that should not count, and add a
  note to a session.
- **Life support breaks** (optional): gentle reminders to stretch, drink water
  and rest your eyes, counted in minutes worked rather than wall-clock time,
  with quiet hours when a finish waits silently.
- **Up to four Wi-Fi networks**, for home, the office and anywhere between.
- **Extras**: a browser extension that blocks distracting sites while you
  focus, a webhook, and a control link for phone shortcuts.
- **Help built in.** The **Help** page in the web app draws every face, gesture
  and screen, using your own side names and colours.

<p align="center">
  <img src="docs/images/web-help-gestures.png" alt="The help page, drawing the cube's gestures on the round display" width="720">
</p>

## What you need

| | |
| --- | --- |
| Board | [Waveshare ESP32-S3-Touch-LCD-1.28](https://link.amazon/B0dndIC5O)\*: round 240×240 touch display with a built-in motion sensor ([Waveshare's documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28)) |
| Enclosure | A 3D-printed cube with faces labelled 1 to 5, from the Pomocube model on MakerWorld. The board goes in with its USB-C edge towards side 3, the wall on the right (see [Which side is which](#which-side-is-which) and [Mounting the board](docs/USER_GUIDE.md#mounting-the-board)) |
| Battery (optional) | A single 3.7 V LiPo cell **with a protection circuit** (the board has none) and a **2-pin 1.25 mm** (Micro JST 1.25 / MX1.25) plug. A PH 2.0 plug is too big for the board's socket. **1000 mAh is the one to get**, such as an 803040 cell (40 × 30 × 8 mm): the board charges at 1 A, so a smaller cell is charged harder than it should be. The largest that fits is a 103450 (50 × 34 × 10 mm), such as this [2000 mAh cell](https://www.ebay.co.uk/itm/157912794953) on eBay UK. The cube runs from USB without one. Battery life depends on the cell: roughly 18 hours with a timer running on a 1000 mAh cell (an estimate from the [power model](docs/HARDWARE_NOTES.md#where-the-current-goes), not yet measured) |
| Cable | A USB-C cable that carries data, not a charge-only one |
| Computer | Desktop **Chrome** or **Edge**, for the one-off install. Safari, Firefox and iOS browsers cannot install it, but use the web app normally afterwards (see [No Chrome?](#no-chrome)) |
| Wi-Fi | A **2.4 GHz** WPA2 network with a password. Networks that ask for a username (eduroam, most office Wi-Fi) need the cube registered on their device network instead (see [Troubleshooting](#troubleshooting)) |

Before plugging a battery in, check that its red wire lines up with **+**
on the board's battery socket. 1.25 mm plugs have no fixed polarity between
sellers, and a reversed cell can damage the board.

All in, a cube costs about £35 to build: around £20 for the board, £8 for
a cell and £5 of filament for the body.

\* The Amazon link is an affiliate link: as an Amazon Associate I earn from
qualifying purchases, at no extra cost to you.

## Getting set up

### 1. Install the firmware

Open the installer in Chrome or Edge:

**`https://jameswatts1990.github.io/pomocube/`**

Connect the cube, press **Install Pomocube** and choose its serial port. The
page shows each window you will see, with the button to press. On a first
install, tick **Erase device**. To update a cube that is already set up, leave
it unticked: your settings and history are kept, and the cube restarts by
itself when it is done.

<p align="center">
  <img src="docs/images/installer.png" alt="The browser installer: a new cube or an update, the first two install steps and the Install Pomocube button" width="560">
</p>

#### No Chrome?

Only the install needs Chrome or Edge, because only they can reach a USB
device from a web page. Borrow a computer that has one for a few minutes, or
install one just for this and remove it afterwards. Once the cube is set up,
its web app is an ordinary page: Safari, Firefox and phone browsers use it
normally.

### 2. Connect to the cube

1. Tap **Continue** on the display. It shows a Wi-Fi network called
   `POMO-CUBE-` followed by four characters, and a password.
2. Join that network from your phone or laptop. The setup page should open by
   itself; if it does not, go to `http://192.168.4.1/`.
3. Enter the six-digit PIN shown on the display.

### 3. Follow the setup wizard

<p align="center">
  <img src="docs/images/web-setup.png" alt="The first step of the setup wizard" width="560">
</p>

The wizard takes a few minutes:

1. **Network and time zone.** Choose your Wi-Fi. The cube tests the password
   before moving on and tells you if it fails. The time zone, 12- or 24-hour
   clock, date order and first day of the week are filled in from your
   browser; check them.
2. **How the cube keeps time.** Whether your sides count down in Pomodoros or
   count up until you stop, whether a running timer stays readable across the
   room, how bright the screen is against battery, and which reminders you
   want.
3. **Your four sides.** Name them, for example *Writing*, *Email*, *Reading*
   and *Admin*. Each can still be a Pomodoro or a timer on its own.
4. **Calibration.** The page asks for each numbered face in turn. Rest it on
   the desk, wait until the page says the cube is steady, and press
   **Capture**. The display follows along.
5. **Try a session.** A minute of practice with the cube in your hand: the
   page says what to do next and moves on when the cube sees you do it.
   Nothing is saved, and you can skip it.
6. **Finish.** Rejoin your normal Wi-Fi and open the address on the last page,
   usually `http://pomocube.local/`. Your browser asks for the PIN once more.

### 4. Start focusing

Rest the cube on the side you want to work on. After a few seconds the timer
starts. The **Help** page in the web app draws a whole session, start to
finish, if you skipped the practice or want a reminder.

## Using the cube

### Which side is which

Hold the cube with the display facing you, text upright:

| Side | Where it is | What it does |
| --- | --- | --- |
| 1 | the wall on your left | activity |
| 2 | the wall above the display | activity |
| 3 | the wall on your right | activity |
| 4 | the wall below the display | activity |
| 5 | the base, behind the display | break selector |

Put the cube screen-down to pause; leave it there a few seconds with no
session open and it goes to sleep. Tap the glass to wake it.

### What the display shows

<p align="center">
  <img src="docs/images/web-help-screens.png" alt="Twelve of the cube's screens: clock standby, a running timer, Pomodoro complete, the break selector, the device menu and more" width="720">
</p>

These are drawn by the cube's own help page, from the same layout the
display uses.

### Touch and gestures

| Do this | To |
| --- | --- |
| Rest a side on the desk | start that activity |
| Tap a running timer | pause it (**Resume** or **End**) |
| Pick the cube up | pause; put it back on the same side within 5 minutes to carry on |
| Turn to another side | switch activity after a short countdown |
| Swipe down from the top | check the clock without stopping the timer |
| Swipe up from the bottom | end the session (it asks first) |
| Drag across the middle | step through the timer, the face and your marks |
| Double tap | open the face, or go straight back to the timer |
| Drag up or down on a mark | browse older and newer marks |
| Long press | open the menu: brightness, appearance, Wi-Fi, PIN, battery and more |

When a Pomodoro ends, the screen pulses and waits. Choose **Start break** or
**+5 minutes**, or simply turn the cube to start something else.

### The web app

Open `http://pomocube.local/` (or the IP address shown under **WiFi status** in
the cube's menu) on any device on the same network.

- **Today**: what's running, today's figures, targets and charts.
- **History**: past sessions, CSV and JSON export, import and delete.
- **Sides**: names, colours, timer lengths, targets and calibration.
- **Settings**: screen and battery, how the cube reads the desk, focus habits
  and reminders.
- **Device**: Wi-Fi and up to three more networks, battery, memory, signed-in browsers,
  PIN, and the links for the focus extension and automation.
- **Help**: the illustrated guide and answers to common questions.

It works on a phone too, and can be added to the home screen.

<p align="center">
  <img src="docs/images/web-dashboard-phone.png" alt="The dashboard on a phone, showing the running timer" width="260">
</p>

<p align="center">
  <img src="docs/images/web-history.png" alt="The history page with a week of sessions" width="720">
</p>

The full reference, covering every setting, reminder, export column and
automation option, is in the [user guide](docs/USER_GUIDE.md).

### The focus lock (optional)

The focus lock blocks distracting sites in your browser while a work timer
is running, and lets them back when the timer ends, pauses or you take a
break. It works in desktop **Chrome** and **Edge**.

1. Download [`focus-lock.zip`](https://jameswatts1990.github.io/pomocube/focus-lock.zip)
   from the installer site and unzip it.
2. Go to `chrome://extensions` (or `edge://extensions`) and turn on
   **Developer mode**.
3. Press **Load unpacked** and choose the unzipped folder.
4. The lock's settings open by themselves. In the web app, press **Set up
   focus** at the foot of the Today page, copy the **focus link**, paste it
   into the lock, check the list of sites and press **Save**, then **Allow**.

The same **Set up focus** page has illustrated guides for silencing an
iPhone with a Shortcut or an NFC tag. Managed work laptops often refuse
extensions loaded this way; use it on a personal machine or ask IT to allow
it. The [focus lock's README](web/focus-extension/README.md) covers the
settings, permissions and Android recipes.

## Troubleshooting

**The installer doesn't see the cube.** It is usually the cable: try one you
know carries data, and a USB socket on the computer itself rather than a hub.
Close anything else using the port (for example Arduino IDE's Serial Monitor).
If it still doesn't appear, hold **BOOT**, tap **RESET**, release **BOOT**, and
press Install again.

**The installer says "Your ESP32 board is not supported".** The board is not
an ESP32-S3, so nothing was written. Pomocube needs the Waveshare
ESP32-S3-Touch-LCD-1.28.

**The display stays dark after installing.** Tap **RESET** once. If it stays
dark, open **Logs & Console** in the installer window and press **Reset
Device**: the first lines say what the firmware found when it started. A
`[board] WARNING` line means the board did not answer like the Waveshare one.
Another ESP32-S3 board installs without complaint and then stays dark or
ignores touch.

**I can't see the `POMO-CUBE-` network.** It is 2.4 GHz only. Make sure your
phone or laptop isn't limited to 5 GHz. If the display doesn't respond to a
tap, it shows the network name and password by itself after a few seconds.

**The setup page doesn't open.** Go to `http://192.168.4.1/` yourself. On a
phone, turn off "switch to mobile data" for that Wi-Fi network while you set up.

**The cube won't join my Wi-Fi.** The wizard reports "not found", "password
refused" or "timed out" separately.
- *Not found*: the cube only joins 2.4 GHz. If your router uses one name for
  both bands, it may need a separate 2.4 GHz name.
- *Password refused*: check the password. WPA2-Enterprise (username and
  password) is not supported.
- *Didn't finish checking the password*: usually a wrong password, but a weak
  signal does the same. Try with the cube near the router.
- *University or office Wi-Fi*: register the cube on your IT service's device
  or IoT network. Look for "device registration" or "games consoles" on their
  pages. The cube's MAC address is on **Device**, and under **WiFi status** on
  the display. Such networks often keep devices apart, so a laptop may not reach
  the cube there. Saving a phone hotspot as another network gets around that;
  the line *Can't open? See Help* under **WiFi status** points to the same
  answer in the web app's Help.

**`pomocube.local` doesn't open.** Some networks and devices do not
support `.local` names. Use the IP address from **WiFi status** in the cube's
menu instead. Two cubes on one network share the name, so reach the second by
its IP.

**My Wi-Fi went down.** After 30 seconds without any of its saved networks (up
to a minute with four saved), the cube brings back its setup network for ten
minutes so you can reach it. After that it
retries every fifteen minutes, or straight away if you move the cube or tap
**Wi-Fi** in the menu. Timers and history carry on regardless.

**I don't know the PIN or setup password.** Both are in the cube's menu: long
press, then **Device PIN** or **WiFi password**, and tap the middle to reveal
it. A new PIN can be made on the **Device** page.

**The clock reads SYNC REQUIRED.** The cube has not set its clock yet. It gets
the time from the internet once on Wi-Fi, or from any browser that opens its
pages. Check the time zone under **Settings → Appearance**.

**SYNC REQUIRED, and no known network nearby.** After a flat battery somewhere
the cube has no saved network, give it your phone's clock. If its setup
network is not showing, open **WiFi status** in its menu and tap once when it
reads *Tap to try now*. Join `POMO-CUBE-XXXX` from the phone
with the password under **WiFi password**, and open `http://192.168.4.1/`. The
sign-in page is enough; no PIN is needed for the clock. A clock set by a time
server is never changed this way.

**The cube says "No known network here".** None of its saved networks answered,
so its setup network is up for ten minutes. Join it from a phone as above, sign
in, and add this network on **Device**; the cube holds up to four. Otherwise
leave it: timers and history carry on, and it looks again every fifteen minutes
and whenever it is moved.

**The cube is offline and its setup network will not show.** Open the menu,
select **WiFi status**, and tap the middle three times, quickly. The setup
network comes up on its own and the cube stops trying its saved networks, so
your phone can find it; the clock reads *Setup network on*. Then fix the
network on **Device** as above.

**WiFi status says "Password or signal".** The network never finished checking
the password. Usually the password is wrong, but a weak signal does the same,
so try the cube next to the router first. *Password refused* means the network
said no outright.

**Help without a browser, or a restart.** In the menu, one tap on **About**
shows a code that opens the installer site's help on your phone. Two quick taps
restart the cube, saving any running timer first.

**A side starts the wrong activity, or the text is upside down.** Calibrate
again from **Sides → Orientation calibration**. If one side's result is
highlighted, the wrong face was on the desk for that step: capture it again.

**Knocks on the desk start or pause timers.** Under **Settings → How the cube
reads the desk**, choose **Ignores knocks**.

**The battery runs down quickly.** Most of the power goes on Wi-Fi. Choose
**Longest battery** under **Settings → Screen and battery**, or switch the
radio off from the cube's menu (two taps on **Wi-Fi**) when you don't need the
web app. A new cube goes into deep sleep after an hour idle with no session
open, which saves the most; tap the glass to wake it. If a tap ever fails to
wake it, press RESET on the board, so keep RESET reachable. See
[hardware notes](docs/HARDWARE_NOTES.md).

**A page in the web app comes back blank.** Reload it. If it keeps happening,
check the memory figure on **Device** and restart the cube from its menu.

**History storage is nearly full.** The cube warns you at 80%, then deletes
the oldest sessions to make room, so export a copy from **History** first. At
typical use it holds more than a year.

**Reporting a problem.** On the cube's **Device** page, open **Diagnostic
report** and press **Copy report**, then paste it into a
[bug report](https://github.com/jameswatts1990/pomocube/issues/new?template=bug-report.yml).
It leaves out network names, addresses, the MAC address, the PIN, passwords and
activity names. If the cube never got that far, attach the file from **Download
Logs** in the installer's **Logs & Console** instead.

**Starting over, or passing the cube on.** On the **Device** page, open
**Factory reset** at the bottom. It erases everything on the cube - history,
settings, Wi-Fi networks, the PIN and every sign-in - keeps the firmware, and
restarts into first-time setup. It asks twice and cannot be undone, so export
your history first. If you cannot reach the web app, reinstall with **Erase
device** ticked, which does the same and reinstalls the firmware.

## More documentation

- [User guide](docs/USER_GUIDE.md): everything the cube does, in detail
- [Release notes](RELEASE_NOTES.md): what changed in each version
- [Building from source](docs/DEVELOPMENT.md): Arduino IDE setup, board
  settings, tests and releases
- [Hardware notes](docs/HARDWARE_NOTES.md): power, battery gauge and
  deep-sleep limits

## Licence

MIT, see [LICENSE](LICENSE). The display font, Nunito, is under the SIL Open
Font License 1.1.
