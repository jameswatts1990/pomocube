# Smart Pomodoro Cube MVP

Conventional Arduino IDE firmware for the Waveshare
ESP32-S3-Touch-LCD-1.28. The sketch uses the integrated round GC9A01A display,
CST816S touchscreen, QMI8658 IMU, battery ADC, Wi-Fi, NTP, Preferences/NVS, and
LittleFS. PlatformIO is not used.

## Install without a toolchain

The browser installer is published by `.github/workflows/web-flasher.yml` to
this repository's GitHub Pages site:

**`https://jameswatts1990.github.io/pomocube/`**

The source is at `https://github.com/jameswatts1990/pomocube`. The installer
goes live once the repository's Pages source is set to **GitHub Actions** and
the workflow has run on `main`; the run page shows the same address as the
`github-pages` environment URL.

Open it in desktop Chrome or Edge, connect the cube with a USB-C cable that
carries data, and press **Install Pomo Cube**. The board reaches the computer
through a CH343 USB-to-serial chip (Waveshare's wiki for the board:
"uses the CH343P chip to convert USB to UART"; its schematic wires the USB-C
data lines to that chip and nowhere else), so the port is offered as a serial
device - see [Reaching the serial console](#reaching-the-serial-console).

### A card for the box

Printed on a card in the box, because the first thing a new owner needs is an
address and nothing on the cube can give it to them before it has firmware.
`web/flash/card.html` is the same text as a self-contained A6 page, published
beside the installer at `https://jameswatts1990.github.io/pomocube/card.html`;
print it at 100% with margins set to none. Change the words here and there
together:

> **Pomo Cube - start here**
> 1. On a computer, open `https://jameswatts1990.github.io/pomocube/` in
>    Chrome or Edge, connect the cube with the USB-C cable, and press
>    **Install Pomo Cube**.
> 2. Tap **Continue** on the glass. Join the Wi-Fi network it names
>    (`POMO-CUBE-` and four characters) with the password it shows.
> 3. Open `http://192.168.4.1/` if the setup page does not appear, and enter
>    the PIN from the glass.
> 4. At the end, rejoin your own Wi-Fi and open the address the last page
>    gives you. Your browser asks for the PIN once more there.
>
> University or office Wi-Fi with a username? Register the cube's MAC address
> (shown on the glass under **Wi-Fi status**) on the IT service's device
> network instead.

## Implemented MVP

- Explicit device state machine covering boot, calibration, standby,
  start-session confirmation, provisional activity, Pomodoro/open timers,
  movement pause, tap pause, timer end, completion, break selection/timing,
  the timer glance, menu, dim standby, screen off, and deep sleep
- Stable side detection from gravity with gyroscope-assisted movement detection
- Paused screens that carry the held timer, and a **Start *side*?** offer instead
  of an automatic hand-over when the cube is turned to another face
- Configurable 3-second provisional threshold and five-minute resume window
- Side 1-4 Pomodoro or open-ended activities; side 5 break selection, with a
  fixed numbering shared by the printed inserts, the prompts, and the code
- Circular timer UI, progress ring, four display rotations, a pulsing
  completion prompt with **Start break** and **+5 minutes** (or **Keep** for
  overtime after the bell), custom break entry,
  a swipe-down clock glance over a running timer, a swipe-up end-session
  confirmation, and long-press device menu
- Append-only CRC-protected session history with boot repair, no age limit
  (the oldest records go only when the store is full), and a once-a-minute
  checkpoint of the running timer so a flat battery or a restart cannot lose it
- Local dashboard with a live strip showing what the cube is doing right now,
  the day's sessions opening onto the timers inside them, daily targets as
  filling rings, weekly and monthly focus charts, configuration, CSV/JSON
  export, and confirmed history deletion
- An illustrated help page under **?** covering every face, gesture, screen and
  reminder, drawn from the firmware's own geometry and carrying the owner's own
  side names, colours and thresholds
- WPA2 captive setup AP with automatic home-Wi-Fi failure recovery
- Six-digit PIN login, slowed after three wrong PINs, and up to four
  concurrent 30-day browser sessions, kept across restarts, listed on Device
  with a sign-out for each
- `pomocube.local` over mDNS, which is also the DHCP client hostname, so the
  router can publish a name that works where multicast does not. The setup
  network is `POMO-CUBE-XXXX`, where `XXXX` is the last four hex digits of the
  board's MAC, so two cubes being set up in one room can be told apart. The
  web address is the same on every cube: two cubes on one network will both
  try for it, so reach the second by its IP.
- Wi-Fi/NTP with POSIX time zones and daylight-saving rules, the zone installed
  at boot and preselected from the browser at setup
- Explicit firmware/schema versions and non-destructive v3-to-v13 migration
- Calibrated, filtered battery gauge over Waveshare's GPIO1 divider, mapped
  through a lithium discharge curve and reporting time remaining from the rate
  it is actually falling
- Wi-Fi modem sleep whenever the cube is simply associated, full attention while
  a phone is being provisioned
- Configurable active/timer/standby brightness, dim and sleep delays; the glass
  dims during a running timer and wakes on a touch. Experimental touch-only
  deep-sleep wake (off by default - while asleep the cube leaves the network
  entirely)
- A light or dark appearance, set on the cube or in the browser and applied to
  both, with the usual sun and moon marks on the glass and on a switch in the
  browser (light by default; the running timer is dark either way)
- Life support breaks: four opt-in reminders - stretch, hydration, screen and
  one of your own - pulsed over a running timer for ten seconds (adjustable in
  Settings) and then gone, on intervals of tracked work, touching neither the count nor the
  history

## Arduino IDE requirements

Install through Arduino IDE's Boards and Library managers:

- **esp32 by Espressif Systems**: 3.3.11 or newer stable 3.x. CI pins exactly
  `esp32:esp32@3.3.11` (`.github/workflows/verify.yml`, `release.yml`), so a
  local build on any other core produces a binary CI has not validated. The
  boot banner's `esp-idf=` field is the authoritative check on the device:
  `v5.5.5` is core 3.3.11. Do not rely on the `arduino=` field. This project
  does not build on core 2.x — `Arduino_GFX` requires `esp32-hal-periman.h`,
  which 2.x does not ship.
- **GFX Library for Arduino** by Moon On Our Nation: current release (1.6.7 or
  newer)
- **Adafruit GFX Library**: 1.12.6 or newer (font headers only)

The other headers—WiFi, WebServer, DNSServer, Preferences, LittleFS, Wire, and
ESP sleep APIs—come with the ESP32 board package.

Add Espressif's stable package URL under **File > Preferences > Additional
Boards Manager URLs** if necessary:

`https://espressif.github.io/arduino-esp32/package_esp32_index.json`

## Arduino IDE board settings

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Disabled |
| USB Mode | Hardware CDC and JTAG (the default; it has no effect on this board) |
| Upload Mode | UART0 / Hardware CDC (the default) |
| CPU Frequency | 160MHz (WiFi) |
| Flash Mode | QIO 80MHz |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) - see the note below |
| PSRAM | QSPI PSRAM (see note below) |
| Core Debug Level | None |
| Erase All Flash Before Sketch Upload | Disabled (see **Upload**) |
| Upload Speed | 921600, or 115200 if an upload fails |
| Everything else | Leave on its default |

**Keep these menus fixed between builds.** The IDE treats every combination of
menu values as a different board, upload-only ones such as Upload Speed and
Erase All Flash included, so changing any of them recompiles the ESP32 core and
every library from scratch - minutes rather than seconds. It also keeps a
separate cache for each sketch folder, so the first build from a new copy of
the sketch is a full one too.

**PSRAM is quad, not octal.** The board's chip is the `ESP32-S3R2`, whose 2 MB
of PSRAM sits in the package on a quad-SPI bus, so the entry is QSPI PSRAM. OPI
PSRAM is for the octal `R8` variants and does not match this chip.

The reference board reports `psram 0 B` while built with `PSRAM=enabled`,
meaning no PSRAM was detected. Nothing in this firmware allocates from PSRAM, so
the setting is currently inert either way, but a board that reports `0 B` is
either not the 2MB `ESP32-S3R2` variant or its PSRAM is not initialising. Check
the `[boot] flash ... psram ...` line on your own unit before assuming this
table matches it.

### Reaching the serial console

`USB CDC On Boot` decides where `Serial` output goes, and the right value
depends on how this particular board is wired:

- **Disabled** routes `Serial` to UART0 on GPIO43/44. This is the right value
  for this board: Waveshare's wiki says its Type-C port "uses the CH343P chip
  to convert USB to UART", wired to UART_TXD (GPIO43) and UART_RXD (GPIO44).
  It is what `.github/workflows/verify.yml` builds with (`CDCOnBoot=default`).
- **Enabled** routes `Serial` to the ESP32-S3's native USB peripheral, which on
  this board is not what the Type-C connector reaches, so the console goes
  quiet. Other ESP32-S3 boards wire the connector to native USB and need it.

Waveshare's schematic settles the wiring
([ESP32-S3-Touch-LCD-1.28-Sch.pdf](https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28/ESP32-S3-Touch-LCD-1.28-Sch.pdf),
"Rev3" in its title block, and the separate `_Rev3.pdf` beside it, which draws
the same circuit). The connector's D+ and D- pass through two 0 Ω links to the
CH343P's UD+ and UD- and go nowhere else; the ESP32-S3's native USB pins,
GPIO19 and GPIO20, are not connected to anything. The CH343P's DTR and RTS
drive EN and GPIO0 through a transistor pair, which is the automatic download
circuit that lets an upload start without the buttons. So **USB Mode** has
nothing to act on here: it configures a peripheral whose pins are not wired
out. The build keeps it on Hardware CDC and JTAG (`USBMode=hwcdc`), the first
entry in the ESP32 core's menu and what a fresh IDE shows, so the table stays
"leave it on its default". The setting that matters is **USB CDC On Boot**.

On Windows the bridge is listed as `USB-Enhanced-SERIAL CH343` with WCH's
driver, or `USB Serial Device` with the one built in; on a Mac as
`/dev/cu.usbmodem...` or, with WCH's driver, `/dev/cu.wchusbserial...`. *These
names come from the CH343's usual behaviour and have not been checked on this
board; Waveshare's pages say only "Select COM Port", and the schematic names
only the chip.*

If Serial Monitor at 115200 baud shows nothing, this setting is the first thing
to change. Confirm the console works before drawing any conclusion from a
board that appears silent — a dead console and a dead board look identical.

**The partition table comes from the sketch, not the menu.** `ESP32_S3_Pomodoro/partitions.csv`
takes precedence over the IDE's Partition Scheme setting; Huge APP is still the
entry to pick because it sets the 3 MB app size limit the table uses. The table
keeps NVS where it always was (0x9000), so settings survive, and adds a second
3 MB app slot so over-the-air updates remain possible later without another
change of layout - changing a partition table is itself a wipe of whatever it
moves, so it had to be settled before the first unit shipped. The SPIFFS-labelled
data partition, used by LittleFS, is 2 MB at 0x610000. That holds well over a
year of typical use before the oldest sessions start being deleted - see
**History and storage** below for the arithmetic and what the cube shows.

**"Sketch too big" at 1310720 bytes means the menu is on Default.** If a
compile ends with `text section exceeds available space in board` and gives the
maximum as 1310720 bytes, the firmware has not outgrown the cube. The core
flashes the sketch's own table but checks the image against the limit of
whichever scheme the menu shows, and Default allows only 1.2 MB. Set
**Partition Scheme** to Huge APP and **Flash Size** to 16MB, then compile again.
The maximum should read 3145728 bytes, with the firmware at roughly half of it.
The IDE can reset these menus when the board or the core is changed, so check
them first whenever a build that used to pass is refused.

**Moving to this layout erases history once.** A cube on firmware 0.9.0 or
earlier keeps its settings, Wi-Fi, PIN and calibration, but its history lived at
the old partition's address and is not carried across. Export it as JSON from
**History** first and import it afterwards.

The browser installer writes the bootloader, the partition table, `boot_app0`
and the app at their own offsets. It used to write one merged image padded to the
whole 16 MB, which overwrote settings and history on every update whether or not
**Erase device** was ticked. It does not expose an unauthenticated over-the-air
update endpoint on the device.

## Upload

1. Open
   `ESP32_S3_Pomodoro/ESP32_S3_Pomodoro.ino` in Arduino IDE.
2. Select **ESP32S3 Dev Module** and the board's COM port.
3. Apply the settings above and click **Upload**.
4. Open Serial Monitor at 115200 baud for concise hardware/state diagnostics.

If automatic upload fails, hold **BOOT**, tap **RESET**, release **BOOT**, and
upload again. For the first Pomo Cube installation—and after changing partition
schemes—use **Tools > Erase All Flash Before Sketch Upload > Enabled** once.
This is deliberately a first-install action because it erases settings and
history. Set it back to Disabled for ordinary firmware upgrades: left on, it
wipes settings, Wi-Fi, PIN, calibration and history on every upload.

## First use and local configuration

### What the two configuration pages hold

**Settings** is how the cube behaves. Three of its groups are offered as named
choices rather than as numbers, because they are the values that only make
sense set together:

| Choice | What it sets | Options |
| --- | --- | --- |
| Screen and battery | the three brightness levels and both dim delays | Longest battery · **Balanced** · Brighter screen · Brightest |
| How the cube reads the desk | the landing grace period and the hold that qualifies a side | Quick to notice · **Balanced** · Ignores knocks |
| Reminder rhythm | the stretch, water and screen intervals | Occasional · **Regular** · Frequent |

The bold entry is the shipped configuration, so a cube that has never been
configured reads as a name rather than as *Custom*. Every underlying number is
still there under **Advanced** with its own range and explanation; move one and
the choice above reads *Custom*, and the disclosure arrives open so the reason
is visible. Picking a named choice again replaces what you set. Nothing extra is
stored for any of this — a choice is read off the fields you already had, which
is why upgrading needs no migration for it.

**Screen and battery** decides when the glass dims and when it switches off.
On **Balanced**, with nothing running, the clock dims after 2 minutes and the
screen switches off after 10. A running timer dims after a minute and never
switches off. A paused timer dims on its own face and switches off with the
clock. A finished Pomodoro stays bright for 5 minutes and lit for at least
half an hour. A touch, picking the cube up or turning it to another side brings
the screen back, and the touch that wakes it does nothing else. With the
screen off the cube is still awake and on the network; only the backlight and
the panel are resting. Set **Switch the screen off after** to 0 under
**Advanced** to keep the clock lit at the dim level instead.

Upgrading from earlier firmware: a cube still on one of the four named choices
moves to the new version of that choice, which dims an idle clock in minutes
rather than a quarter of an hour. Figures you typed yourself are kept, and the
screen switches off after four times your dim delay.

Two things are deliberately outside the choices. **Deep sleep** is its own
switch, because it is the only setting that takes the cube off the network.
**Time zone** and **Dark appearance** sit together under Appearance, since both
answer how the glass reads in the room it is standing in.

**Device** is what the cube *is*: network, sensors, power, time and memory, and
with them the Wi-Fi credentials, the read-only focus link, PIN regeneration and
signing this browser out. Naming the sides, their colours, targets and break
presets, and orientation calibration are all on **Sides**.

The cube's own **Screen** menu entry cycles the same four screen-and-battery
choices and prints the same name, so the two surfaces never disagree about what
your cube is set to.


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
3. Open the browser wizard and enter the six-digit PIN. It runs as six steps:
   a welcome, the network and time zone, the four work sides, the screen and
   reminder choices, orientation calibration, and the finish. Choose normal
   Wi-Fi from the detected networks (or use the hidden-network fallback), check
   the time zone - preselected from the browser's own zone, by name or failing
   that by its January and July offsets, and said so under the field - and
   rename sides 1-4. The step after the sides asks the
   two named choices - screen and battery, and how often to be reminded to
   move - each of which sets several numbers together; both live under
   **Settings** afterwards, and the reminders themselves stay switched off until
   they are turned on there.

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
   2, 3 and the base. Rest the numeral it names on the desk, wait for the live
   line to report the cube is steady, and capture. Refusals - a repeated
   orientation, a wall offered for side 5, the base offered for sides 1-4, or a
   cube still moving - come back to the same step with the reason above it.
   **Start again** clears the captures and returns to the first prompt. Use
   **Back** to revisit an earlier stage, or **Skip and use the
   standard layout** - offered above the captures, in the warning colour - when the
   enclosure matches the reference mounting and manual calibration is
   unavailable. Skipping leaves the sides on an assumed map, so it is worth
   coming back to the orientation panel in settings.
   While that panel is open the cube's own screen follows it: it names the
   same numeral, warns when the wrong kind of face is down, and turns green
   once the cube is still enough to read. Captures are still committed only in
   the browser.
5. Finish setup in the browser. The cube leaves its waiting screen
   automatically; there is no separate calibration or Finish action on the
   device.
6. After setup, the captive AP stops and the cube uses station-only mode. The
   *Setup saved* page names the cube's `http://pomocube.local/` address,
   the IP the router gave it when the password was tried (usually the one it
   gets again), and the PIN, and warns that the browser will ask for the PIN
   once more: the new address is a different site to it. Rejoin normal Wi-Fi
   and open either address, or read the IP from device-menu **Wi-Fi status**
   without pressing it - two presses there turn offline mode on.

   If normal Wi-Fi cannot connect for 30 seconds, the setup network returns
   as a recovery path. It stays up for ten minutes, renewed while a phone is
   joined to it; after that the radio is switched off and the station is tried
   for 45 seconds every fifteen minutes, so a cube left on through a router
   outage or a holiday is not listening continuously or advertising an unused
   setup network. A cube that is moved and then set down while it waits tries
   at once (no more than once a minute), so a cube carried to the office joins
   there within a minute rather than a quarter of an hour. The menu's Wi-Fi
   entry then reads *Retrying every 15m*, and a tap on it tries at once and
   raises the setup network for another ten minutes.
7. Open **?** in the web app's navigation. That page draws the cube's six faces,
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
whenever it is offline, under **Wi-Fi status** on the glass as twelve hex digits
with the colons left out so the line fits the circle. It is read from efuse, so
it is right during first-time setup, before the cube has joined anything.
Register it, then give the cube that network's name and password. The **?**
page has the same advice, with this cube's MAC in it.

Two cautions. The device network must be 2.4 GHz. And many of them isolate
devices from each other, so a laptop on the main network may not reach the
cube's pages. The cube still keeps time and records sessions there; a phone
hotspot saved as the second network brings the pages back when they are
needed.

### Time and time zones

The saved zone is installed at boot, so a cube restarted with no network keeps
local time once it has a clock, rather than running on UTC until NTP answers.
Without NTP any browser that opens a page offers its clock. A later browser
corrects a clock that only browsers have set if it differs by two minutes or
more; once a time server has answered, browsers are no longer asked. A timer,
session or overtime count started before the clock was known has its start
worked out from the uptime counter when the clock arrives, and one read off a
clock that is later corrected moves with the correction, so neither drops out
of today, the streak or the charts. Records already written are not changed.

The zone list covers UTC-11 to UTC+13, including half- and quarter-hour zones.
Mexico City keeps standard time all year (it ended daylight saving in 2022),
and the Azores keep EU summer time an hour behind Lisbon. Cairo, Jerusalem and
Santiago are listed: their rules change the clock at hours past 24, or at 24
itself, which newlib's `tzset()` does not document but its source accepts
(the host tests model it, and the hardware test plan checks it on a board).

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

This is the single definition used by the firmware, the on-device prompts, the
web pages, and this document. It lives in `CoreLogic.h` as `sideDescription()`,
`defaultSideAxis()` and `restingFaceText()`; nothing else defines the numbering.

## Orientation calibration

`sideAxis[N - 1]` holds the IMU axis pointing **up, away from the desk**, while
side N is the face resting on it - the negated outward normal of side N, because
a still accelerometer reads +1 g along whichever axis points at the ceiling. The
supplied map is only a starting assumption: enclosure and board mounting decide
which axis belongs to each printed insert. The QMI8658 accelerometer determines
the face direction; the gyroscope rejects captures while the cube is moving.

The numbering itself constrains what a capture may measure, and calibration
enforces it:

- Sides 1-4 are walls, so they can only measure a horizontal axis (X or Y).
  Presenting the base or the glass instead is refused.
- Side 5 is the base, so it can only measure the glass normal (Z). Presenting a
  wall is refused. Either Z direction is accepted, because only the board
  mounting decides that sign.
- No two sides may share an orientation.

Calibration is handled exclusively through the web interface during first-time
setup and can be adjusted there later. It normalises the measured gravity
vector before choosing its dominant axis, so sensor gain variance cannot leave
setup waiting for an exact 1 g reading. It also reads the raw stable axis
independently of the current side map, so even a physical orientation missing
from the factory defaults can be captured:

1. Open the web **Sides** page, or setup step 5 on a new cube.
2. Under **Orientation calibration**, press **Capture the sides again** if a
   complete map is already stored. The panel then asks for one numeral at a
   time, in the order given by `calibrationOrder()` in `CoreLogic.h`: 4, 1, 2,
   3, 5.
3. Rest the numeral it names on the desk and wait for the live line - polled
   from `/orientation` - to report the cube steady. It also says when the wrong
   kind of face is down, checking wall against base only, because which numeral
   sits where is what the capture is about to measure.
4. Press **Capture side N**. The prompt advances to the next numeral; the
   remaining prompt is derived from the stored mask by `nextCalibrationSide()`,
   so a reload or a **Start again** resumes at the right face rather than
   restarting silently.

### The screen follows the browser

Calibration is the one flow where the owner is looking at the cube rather than
at the page, so the device mirrors the panel instead of leaving the glass on the
clock:

- The panel publishes the side it is asking for when it renders, and again on
  every `/orientation` poll. `Connectivity::calibrationPrompt()` hands that to
  `AppController`, which shows `CALIBRATING / SIDE N` plus the same steadiness
  the page reports. Both read `BoardHardware::currentAxisStable()`, so they
  cannot disagree about when the cube is readable.
- The poll is the heartbeat. Close the tab and the prompt lapses after four
  seconds, returning the screen to the clock or to onboarding. Nothing has to
  be dismissed on the device.
- The screen judges the kind of face only - wall against base, by
  `sideAxisPlausible()` - because which numeral sits where is precisely what
  the capture is about to measure.
- A capture is confirmed on the glass as `SAVED` or `NOT SAVED` for a moment
  before the next numeral appears. The browser button remains the only way to
  commit a side; the screen never captures anything.
- Screen rotation during calibration follows the axis the IMU is measuring via
  `rotationForAxis()`, not the stored side map, so the prompt stays upright on
  every wall even before that wall has been taught.
- Only the boot/setup, clock-standby and dim-standby screens hand over. A
  running or paused timer keeps the glass; calibrating from **Configuration**
  mid-session still works in the browser, the device just does not follow.
  While the screen is mirroring, the dim and deep-sleep timers are held off.

### Checking the map against the printed inserts

The web page names the position each side measured using the same words as the
table above, so the map can be read back by eye. Rest the cube on face 1 and the
calibration result should answer `left`; the summary appears once all five are
captured and flags any side whose measured position is not the one its numeral
implies.

Two directions are certain because they follow from the panel's native rotation:
resting on side 4 is rotation 0 and resting on side 2 is a half turn from it.
Whether +Y up is the left wall or the right wall depends on the IMU's handedness
relative to the glass, which cannot be derived from source. So:

- **Sides 2 and 4 agree, 1 and 3 both disagree**: this board reads Y the other
  way round. Swap the two Y entries in `defaultSideAxis()` and `restingFaceText()`
  in `CoreLogic.h` together. Captures themselves stay correct either way, because
  they store the axis that was measured, not the one that was expected.
- **A single side disagrees**: the wrong numeral was on the desk. Recapture it.

Captures always record the measured axis, so an amber row is a labelling
disagreement to investigate, never a corrupted map.

The firmware derives screen rotation from the measured axis via
`screenRotationForAxis()` in `CoreLogic.h`, which wraps `rotationForAxis()` and
is also what the factory defaults and every stored `sideRotation` entry use —
`ConfigStore::validate()` re-derives them, so the stored map cannot drift from
the axis it belongs to. `AppController::setPanelRotation()` is the single place
that reaches the panel, and it requests the repaint that puts the turn on the
glass in the same step; `followGravityRotation()` calls it for standby, for
calibration and for the two paused screens, while `applySideRotation()` does so
for the timer hand-overs. Because the paused screens read the axis rather than a
matched side, they follow a cube that is being handled and one resting on a face
that has never been calibrated. If every label is turned by the same amount because the board is mounted
in a different in-plane orientation, step that map round by one; a future UI can
expose an additional rotation offset. Changing the map needs a config schema
bump so already-calibrated cubes re-derive their stored rotations on update.

## Operation

- Clock standby shows the date, the time large in the centre, a Wi-Fi status
  dot and a **Start session** button below it. Above and below the clock sit the
  day's two figures - *2h 15m focused today* and *3 day streak*. Pressing the
  button asks **Ready to start?** under a *Focus session* eyebrow; confirm with
  **Start** or dismiss with **Cancel**. A tap anywhere else on standby does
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
  session wall time that carries pauses inside it sits underneath, labelled. A
  day counts once it holds a minute of work. A run of three days or more reads as
  a streak (*3 day streak*), and it holds until a whole day passes without any,
  so it still reads that first thing in the morning. Below three days, or after
  a gap, the row reports the week instead - *5 of last 7 days* - so one missed
  day does not turn a good fortnight into "no streak". Neither figure is drawn before the clock has been set - they
  appear once NTP answers.
- Clock standby and both paused screens follow the resting face like the timers
  do, so the cube can be left on — or held on — any of its four walls and still
  read upright. Resting on the base or
  the glass leaves the panel horizontal, where gravity gives no "up" to follow,
  so it keeps the turn it already had.
- Keep the cube stable for the provisional threshold. Moving earlier discards
  the provisional session; after it is established, all time from initial
  placement is retained.
- **How touch works.** A tap acts when your finger lifts, on every screen, so a
  hold or a swipe never presses anything on its way. A drag that a screen gives
  no meaning does nothing - it is never taken for a tap. A long press is about
  0.7 s. Buttons answer a little outside their edges, and change colour the
  moment your finger lands so you can see the press was felt. A press in the
  first quarter second of a new screen is ignored, so a double tap on **Start**
  cannot pause the timer it just started.
- Tap a running timer to pause it. The paused screen offers **Resume** and
  **End**. Ending appends the actual tracked duration to history and
  shows a saved confirmation without silently starting another timer on the
  same face; turn to another activity, or tap to go again on the same one. A
  tap-paused timer stays on screen and never sleeps. Provisional timers ignore
  the tap, because they are still settling.
- Everything below is drawn, with your own sides on it, under **?** in the web
  app. Read it there if you would rather see the gestures than read about them.
- Swipe down from the top of the glass while a timer runs to see the clock
  without stopping it. The standby face appears — time, date, connection dot and
  the day's two figures — with a small chip in the activity colour showing the
  same digits the timer was showing. The timer keeps running and keeps counting
  the time; tap anywhere to go back to it. The swipe is offered from running
  work, open-ended and break timers and from a tap-paused timer: not from a
  provisional timer, which is still settling, and not from a timer paused by
  being picked up. Until you have used each swipe once, a running timer takes
  turns showing *Pull down for clock* and *Push up to end* in place of *Tap to
  pause*.
- Swipe up from the bottom of the glass while a timer runs to end the whole
  focus session. The swipe asks rather than ends: it raises *End this session?*
  with **Cancel** and **End**, and states the tracked time that ending would
  write to history, so you can see what you are about to save. The timer carries
  on running behind the question, so declining costs nothing and no worked second
  is lost to thinking about it. Confirming is the same ending as **End session**
  in the device menu — the running timer is closed and recorded, then the cube
  returns to standby. Only the two buttons answer; a press on empty space does
  nothing. The gesture is offered from the same screens as the clock glance.
- Drag across the middle, or double tap, on a running timer or on standby to
  turn to the face view and back. On those screens a single tap waits a quarter
  of a second after you lift, in case a second one follows. No gesture is a wake
  gesture: the first press after the cube wakes is consumed as the wake.
- Picking up the cube pauses tracking, and the paused screen keeps the timer in
  front of you: the activity name, the figure frozen where it stopped, and the
  ring at the point it reached. Return it to the same side within five minutes
  and it carries on.
- **Turning the cube to a different side switches to it after the provisional
  threshold.** The screen counts it down — *Writing in 3* — with **Keep** and
  **Start**. **Start** switches at once; **Keep** holds the old timer paused
  instead; picking the cube up again cancels the count. The old timer is closed
  as switched and written to history either way.
- A **tap-paused** timer is never switched by itself, because you stopped it on
  purpose. Turned to another side it asks — *Start Writing?* — with **Start** and
  **End**, and waits as long as you like.
- Resting on the base asks *Start a break?* and **Start** opens the break
  selector. Resting on a side you have switched off offers no button and says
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
- Side 5 opens the break selector after its own provisional threshold. The four
  presets show their minutes; **Custom** opens − and +, which step five minutes
  (one below five) and repeat when held, moving fifteen at a time after a few
  steps. **Back** returns to the presets.
- Every finished screen is answered by turning the cube: after a saved timer,
  after a completed Pomodoro, and after a break, turning to an activity starts
  it. A tap does the same thing again - another timer on that side, or another
  break.
- A completed Pomodoro never rolls into the break by itself. The screen fills
  the ring in the activity colour, pulses the backlight to catch your eye, and
  waits —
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
- The standby face carries the time, date, a connection mark (a filled dot on
  the network, an open ring with a stroke through it off it, so the shape and
  not only the colour says which), the **Start
  session** button and the day's two figures. It no longer prints the device
  PIN: that is on the onboarding page and under device-menu **Device PIN**, and
  the browser's sign-in page says where to find it. Revealed over a running
  timer by the swipe, the same face swaps the button — which would be a false
  offer while a timer runs — for the timer's chip, and changes nothing else.
- An open-ended timer's ring orbits a short arc once a minute instead of
  filling. A filling ring means progress towards a target, and the old one swept
  a full circle every hour - at 59 minutes it was indistinguishable from the
  solid ring that means "finished".
- Long-press the display for **End session**, brightness, **Appearance**,
  **Life support**, network/battery status, sleep, the **Wi-Fi password** and
  **Device PIN** on separate entries, About, and Restart. The two credentials
  read *Hidden* until the middle is tapped, so turning the ring past them does
  not put a password on the glass; leaving the entry hides them again, and so
  do thirty seconds without a touch. The menu itself closes after a minute
  without a touch, back to whatever it opened over, so a cube left with its
  menu up on a shared desk does not keep it there. Restart closes a
  running session properly before it restarts. **Appearance** sits beside brightness
  because it answers the same question - how the glass should look in the room
  it is in - and a press toggles it, taking effect on that repaint. Its line
  prints a sun and **Light** or a moon and **Dark**, the marks this setting
  carries everywhere; when a message stands in that row instead, it stands
  there alone. The entries sit around the rim as twelve segments, one icon
  each, running clockwise from the top; tap one and it fills, and its name and
  current value appear in the middle. Press the middle to act on it. Only the
  entries that do something need a press - the rest are readouts, and selecting
  one is all it takes to read it. Each entry's touch area reaches further in
  than its segment is drawn, in line with it, so a tap that falls short of the
  ring still selects the entry you were aiming at rather than pressing whichever
  one was already chosen. Regenerating the PIN and syncing the
  clock are not on the cube: both are in the web app, on the Security and Device
  pages, which is also where you will find reminder intervals and side names. Ending a focus session records its full wall
  time, including time spent paused or waiting, and returns to the clock.
  Long-press again, or tap **Close** at the foot of the middle, to close the
  menu.
- **End session** and **Restart** each take two presses: the first arms the
  entry and its readout line reads "Press again to confirm", the second acts,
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
  by default. Configure this from 5 minutes to 24 hours in the web app. Active
  work and break timers never expire through this rule.

### Habits around a timer

All of these are under Focus rhythm on Settings, and `/help` names each one's
current setting.

- **Turn to start** (on by default). From the standby clock, turning the cube
  onto an enabled activity side starts a session with no press. The side the
  cube was resting on when standby began is the baseline and does not count.
  The break side and switched-off sides start nothing and do not move the
  baseline, so turning to the break side and back starts nothing either. A side
  turned past is discarded by the usual provisional window, and if the cube is
  picked up before the timer a turn started has settled, the session that turn
  opened closes with no record and setting the cube back down starts nothing.
  Turning starts nothing while the battery is at its cut-off.
- **Long breaks** (every 4 Pomodoros, 15 minutes, by default). Dots on the
  finished-Pomodoro face count the cycle; on the last one the primary button
  reads *Long break*. Only Pomodoros started from a side count - a +5 extension
  or a gentle start does not. The count belongs to the session. Turned to the
  break side while a long break is owed, the selector puts the long break first,
  in the primary style, under the eyebrow *Long break*; any break at least that
  long, from any screen, starts the count again.
- **Gentle start** (per side, off by default, on Sides under the Pomodoro
  fields). The first Pomodoro of a session on that side runs 10 minutes, and the
  finished face leads with **+10 minutes** and puts the break in the lower row,
  until the run reaches the side's own length. The 10-minute timer is a
  Pomodoro record that does not count towards the long-break cycle; each +10 is
  an extension.
- **Switch after** (the usual few seconds by default). How long a paused timer
  set down on another side counts down before it switches there: the
  provisional threshold, 10 seconds, 30 seconds, or only when **Start** is
  pressed.
- **Idle guard** (90 minutes by default). An open-ended timer that has seen no
  touch and no movement for this long asks *Still on* its activity and shows
  when you were last seen. *Yes* carries on. *End*, or ten minutes without an
  answer, saves the timer as it stood when you were last seen and closes the
  session. Browsers, the extension and the webhook hear the phase `asking`.
  A timer closed with nobody there to answer is marked **not confirmed** in
  history and `unconfirmed` = `yes` in the CSV: the minutes up to the last
  sighting are kept, but nobody said they were work. A restart while the
  question is on the glass also keeps only the time up to when you were last
  seen.
- **Step away?** (off by default). One notice per open-ended timer that has run
  this long without a pause, worn as the stretch reminder. It is independent of
  the reminders' master switch.
- **A running timer, once untouched** (under Screen and battery) dims to the
  timer level, to a quarter or half of the active brightness, or stays at full
  brightness. Schema 15 carried the old *Keep the timer bright* box over as
  *Stays at full brightness*.
- **Large activity names** (off by default) sets the running timer's name in
  the larger face, in its own case.
- A finished Pomodoro or break flashes the backlight to full three times, swings
  slowly between dim and your brightness for two minutes, then flashes three
  times once a minute until it is answered.

### Offline mode, a second network, and automation

- **Offline mode.** The Wi-Fi entry in the device menu is an action: two taps
  switch the radio off (the first arms it, as Restart does, because this is the
  entry people open to read the cube's address), and one tap brings it back.
  Timers and history are unaffected; the web app is unreachable while the
  radio is off, which is why the switch is on the cube. It applies whenever
  setup is finished, including on a cube set up without Wi-Fi, whose setup
  network used to keep beaconing under a menu that said *Radio off*.
- **Why it is offline.** Offline, the Wi-Fi entry reads *Network not found*,
  *Password refused* or *Network lost*, with the MAC address (without colons,
  to fit the glass) on the line beneath; Device says the same at more length.
- **Second network.** The Wi-Fi form on Device takes an optional second SSID.
  Every attempt tries the first network for up to fifteen seconds - less if it
  answers "not found" or "wrong password" - and then the second, so neither
  waits for its turn on alternate attempts.
- **Changing a network is tried first.** A new first or second network saved
  on Device is joined before it is saved. While it is tried the old one stays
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
  last attempt with a Send now button. HTTPS is not offered yet. When it is,
  certificates will come from the Mozilla root bundle compiled into each
  firmware release (kept current by updating the firmware), never from
  skipping verification; see item 16 in `USER_JOURNEY_REVIEW_2.md` for why it
  waits for a board.
- **`POST /control`** with `action=pause|resume|end` and the control token (as
  `token=` or an `X-Pomo-Token` header) drives the timer from a phone shortcut
  or script. It answers **202** only for a command the glass will carry out,
  and the cube acts on its next loop pass. Otherwise it answers **409** with
  `{"refused":…,"reason":…,"message":…}`: `menu-open` (someone is at the
  cube), `asking` ("Still on?" or "End this session?" is on the glass and is
  the owner's to answer), `starting`, `nothing-running`, `already-paused`,
  `not-paused`, `moving`, `no-session` or `busy`. The clock glance and a
  reminder do not refuse a command: they are put away, as picking the cube up
  would. A refused command is never kept for later, and one that the glass
  stops being able to carry out in the instant before it is applied is
  dropped. The control token is separate from the read-only focus token, is
  shown on Device, and is replaced by **Regenerate PIN and setup password**
  but not by **New PIN only**.

## Life support breaks

Four reminders for the things a focused hour costs. They are notices rather than
timers: the cube pulses one of them over the running timer — a colour, an icon
and a name — for ten seconds by default, then hands the glass straight back. A
touch clears it early. **Show each reminder for** in Settings sets the length,
3 to 60 seconds; the cube rounds it to whole 2.4-second pulses so it ends on
the timer's own ground. Long names step down to two rows before anything is
shortened.

| Reminder | Default interval | On the glass |
| --- | --- | --- |
| Stretch break | every 30 minutes | a figure reaching up, on orange |
| Hydration break | every 60 minutes | a water drop, on blue |
| Screen break | every 20 minutes | an eye, on jade |
| Manual break | none — you set it | a bell, in your colour, under your name |

**They are all off until you switch them on.** That is true of a new cube and of
one upgrading to this firmware: a reminder takes the glass from whatever is on
it, so it is yours to ask for. First-time setup shows the three with the
intervals above, each behind its own switch; Settings has them too. The
intervals follow common workplace advice - move every half hour, the 20-20-20
rule for eyes, a drink each hour - rather than any fixed standard.

- **Settings → Life support breaks** in the browser has the master switch, a
  **reminder rhythm** setting the stretch, water and screen intervals together
  — *Occasional*, *Regular*, *Frequent* — the four reminders' own switches, and
  the manual one's interval. Each reminder's exact interval is under
  **Advanced** on its card; the manual one's name and colour are there too.
- **Life support** in the device menu (long-press the glass) toggles the master
  switch alone, and its line reads `Off`, `On, none set`, or `On, 3 reminders`.
  That is there so "not for the next hour" does not need a browser.

### What they cost, and what they don't

- **Nothing.** The timer keeps running behind the notice and keeps accruing
  tracked time. No timer is paused, none is ended, and nothing is written to
  history — a reminder appears in no total, on the glass or in the dashboard.
- **Every interval counts tracked work, never the clock on the wall.** A paused
  timer, a break, a cube in your hand and time spent at a completion prompt move
  none of the four. Twenty minutes of screen break means twenty minutes of work.
- Reminders run inside a focus session only, and their clocks start and end with
  it.

### When a reminder is due but the glass is busy

It waits. A notice is only ever raised over a running work timer, a running
open-ended timer or a running break — never over a completed Pomodoro, a
hand-over prompt, the break selector, the menu or the clock glance, because each
of those is either waiting for you or was opened on purpose. As soon as a timer's
own face is back, the notice arrives.

- A reminder that came due several times while it waited arrives **once**. A long
  spell at a prompt costs that notice its punctuality, never the rhythm of the
  ones after it.
- Two reminders that fall due together are shown one after the other with a beat
  of the timer between them. At the default intervals this is routine: all three
  fall due together every hour of tracked work.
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

## Visual design system

The cube, the local dashboard, and the browser installer are one product and are
drawn from one set of tokens. `ESP32_S3_Pomodoro/Theme.h` holds the RGB565
conversion of the CSS custom properties the two web surfaces declare, so a
change of palette is made once.

| Token | CSS | RGB565 | Role |
| --- | --- | --- | --- |
| paper | `#f3f1eb` | `0xF79D` | ground of the calm screens |
| surface | `#fbfaf6` | `0xFFDE` | raised card, hairline button |
| ink | `#141916` | `0x10C2` | text on paper, ground of the focused screens |
| muted | `#525952` | `0x52CA` | secondary text on paper |
| muted on ink | `#aeb6af` | `0xADB5` | secondary text on ink |
| hairline | `#dedfd8` | `0xDEFB` | 1 px borders |
| track / track on ink | `#e4e5df` / `#2b322d` | `0xE73B` / `0x2985` | unfilled progress ring |
| ink surface | `#212821` | `0x2144` | raised card on ink, dark appearance only |
| danger ink on ink | `#ff9e8c` | `0xFCF1` | a refusal set as text on a dark ground |
| apricot / lilac / coral / lime | `#ffce94` `#d8d0ff` `#ff826d` `#dfff72` | `0xFE72` `0xDE9F` `0xFC0D` `0xDFEE` | side 1 to 4 defaults |
| mint | `#c9efe1` | `0xCF7C` | breaks, the recovery register |

Three rules make the system work on both surfaces:

- **Grounds follow the website's structure.** The site is a paper page carrying
  one ink "hero card" for the number that matters most. On the cube, the running
  timer and the completion screen are that hero card and sit on ink; standby,
  onboarding, the menu, break selection, and calibration are the page and sit on
  paper.
- **The accents are fills, never text on paper.** Apricot, lilac, coral, lime
  and mint are within a few percent of the paper ground's luminance, so as text on
  `#f3f1eb` they are close to invisible on the panel. On paper an accent may
  fill a pill, a chip, or the ring while text stays ink or muted; on ink the same
  accents may also carry text, because there they are the light value.
- **Dark moves the calm ground only.** The setting takes the paper screens to
  `ink` - the value the timer already used - and leaves the focused screens
  exactly as they were. So the ink hero card, the browser's live panel and the
  veil that dims the page behind a running timer do not follow the setting:
  they are dark by structure rather than by preference, and a light hero card
  is not this product. Everything the cube draws asks whether the ground under
  it is ink rather than which state drew it, which is why the pills, the ring
  track and the borders need no cases of their own.

The sun and moon the setting is presented with are drawn on both surfaces
rather than loaded: an icon font is a CDN request this device does not make, and
an emoji renders as a different picture on every platform - including, on some,
a colour one that ignores the ink it is meant to be drawn in. On the glass they
are `drawSunMark()` and `drawMoonMark()` against the geometry in `Theme.h`; in
the browser they are inline SVG taking `currentColor`, so both inherit the ink
around them and neither needs a second copy for the dark palette.
`scripts/check_layout.py` measures the device pair together with the word beside
it, because a mark is twice the height of the 9 pt face and reaches above and
below the row the letters occupy.

`python scripts/check_theme.py` holds the last of those. A CSS custom property
with no dark value is dropped by the browser silently, leaving the element on
whatever it inherited, so the script requires every token to have a value on
both grounds or an explicit reason not to, measures the dark text pairs against
4.5:1, and checks that the hex the browser is handed quantises to the RGB565
constant the panel is given.

The four side accents are also the firmware's default activity colours, and the
dashboard tints each activity card and target row from the colour actually
stored on the device, so side 3 is the same colour on the glass and in the
browser. Configuration schema 8 moves cubes still holding the old saturated
defaults onto this palette, leaving any colour the owner chose alone.

### Type

The round-screen UI is set in Nunito, the closest open equivalent to the
`ui-rounded` / SF Pro Rounded stack the web surfaces request. The headers in
`ESP32_S3_Pomodoro/FontNunito*.h` are generated, not hand-written:

```
python scripts/fontconvert.py "Nunito[wght].ttf" 24 --weight 700 \
    --first 48 --last 58 --name NunitoBold24pt7b \
    --out ESP32_S3_Pomodoro/FontNunitoBold24pt.h
```

| Header | Size | Range | Used for |
| --- | --- | --- | --- |
| `FontNunitoBold24pt.h` | 24 pt bold | `0x30`-`0x3A` | the clock and timers |
| `FontNunitoBold18pt.h` | 18 pt bold | `0x20`-`0x7E` | state titles |
| `FontNunitoBold12pt.h` | 12 pt bold | `0x20`-`0x7E` | headings, primary actions |
| `FontNunitoBold9pt.h` | 9 pt bold | `0x20`-`0x7E` | eyebrows, pill labels |
| `FontNunito9pt.h` | 9 pt | `0x20`-`0x7E` | metadata and status |

The 24 pt face carries digits and the colon only, which is the whole of what the
clock and the countdown ever draw; that keeps it at about 1 KB instead of 15 KB
and is why the five faces together cost roughly 12 KB of flash. `heroDigits()`
falls back to the title face if it is ever handed anything else, rather than
printing a line with holes in it.

Nunito is licensed under the SIL Open Font License 1.1. The upstream file is
`ofl/nunito/Nunito[wght].ttf` from `github.com/google/fonts`
(sha256 `bb55a5ca5c2042335b3991af27c4d0705d0ef41cac6164ac737fd8f2a1e85207`); the
generated headers carry the licence note, and only the headers are committed.
The rest of the project is under the MIT licence; `LICENSE` lists both.

`scripts/fontconvert.py` is a Python port of `fontconvert.c` from the Adafruit
GFX Library, kept here because that tool ships as C source needing libfreetype
and a host compiler. `scripts/verify_gfxfont.py` renders a generated header back
as ASCII art using the same traversal `Adafruit_GFX::drawChar` performs, which
is the only way to confirm the bit packing without flashing a board.

### Touch and rotation

The UI is drawn into an unrotated back buffer and the turn lives in the panel's
MADCTL, so the frame is rotated on its way to the glass while the touch
controller reports glass coordinates. Hit testing therefore needs the *inverse*
of the rotation, and `CoreLogic.h` carries both directions with a host test
asserting they compose to the identity for every rotation.

That test exists because the mapping applied the forward rotation to touches
instead of its inverse. Rotations 0 and 2 are each their own inverse, so sides 2
and 4 behaved perfectly; on sides 1 and 3 every tap landed 180 degrees from
where it was made, which read as buttons that did the wrong thing rather than as
a rotation bug.

The setup access point's password is ten characters of lower case and digits,
drawn from an alphabet without `l`, `o`, `m` or `w`: the first two are easy to
misread off a small round screen, and a run of the last two is wide enough that
the password no longer fits the single line the setup screen gives it.

### The circular safe area

Only the inscribed circle of the 240x240 panel is visible. Content laid out
against the square is silently dropped at the top and bottom of the screen, with
no error and no warning - the line simply looks trimmed. `safeHalfWidth()` and
`safeWidthForRows()` in `CoreLogic.h` return the chord available at a given row
and are covered by the host tests; `drawPill()` clamps to them, `centredEyebrow()`
trims itself to them, and `warnIfClipped()` reports any line that still exceeds
them over Serial.

`python scripts/check_layout.py` reads the layout back out of
`AppController.cpp`, measures every string against the real generated font
metrics, and fails if anything does not fit. Run it after moving anything on
screen.

Touch targets come from the same geometry: `drawPill()` records the rectangle it
drew and `handleTouch()` tests against those rectangles, so a tap can only
activate a control where the current frame actually shows it. There are no
coordinate thresholds left to drift out of step with a layout change.

## Storage and security notes

Settings and credentials are stored in ESP32 Preferences/NVS. Passwords are
never printed to Serial or echoed into the web form. Standard Arduino IDE builds
do not enable NVS encryption by default, so credentials are not protected
against an attacker with physical flash access. Encrypted NVS would require a
custom partition/security provisioning flow beyond this MVP.

The dashboard polls `/live` every twenty seconds for what the cube is doing now,
and refreshes its figures only when a timer starts or stops — the one moment
they change. It no longer reloads to do it: it fetches the page and swaps the
live panel and the figures in place, so the scroll position, an open session
card and the keyboard focus survive a pause or a finished Pomodoro. A failed
fetch falls back to a reload. That endpoint reads no storage and is the single
authenticated route that does **not** defer deep sleep, so a dashboard left open
in a tab cannot silently override the sleep setting the way every other page
does.

The local site uses PIN authentication, HttpOnly session cookies, and escaped
activity names. Sessions are held in a four-slot ring, so a phone and a
laptop can be signed in at once and the fifth login evicts the oldest; the
cookie carries `Max-Age=2592000` (30 days) and `SameSite=Lax` so a bookmarked
dashboard survives a browser restart. The ring is kept in NVS (its own
`pomosess` namespace, outside the settings schema), so a restart, a flat
battery or a firmware update no longer signs every browser out. Only a SHA-256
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
what changed — **Device PIN** and **Wi-Fi password** in the cube's own menu —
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

### History and storage

**Nothing expires by date, and recording never stops.** There is no age limit.
Once the store is full, the cube deletes your oldest sessions to make room for
new ones — so the history is a rolling window whose length depends on how much
you use it, not on a number of days.

A completed timer costs about 215 bytes and a focus-session summary about 145,
CRC and line ending included. The store is kept below 85% of the 2 MB
partition, which works out roughly as:

| Daily use | Per day | Window before the oldest go |
| --- | --- | --- |
| 4 timers, 4 breaks, 1 session | ~1.8 KB | ~2.5 years |
| 8 timers, 8 breaks, 2 sessions | ~3.7 KB | ~15 months |
| 14 timers, 13 breaks, 3 sessions | ~6.2 KB | ~9 months |

Treat those as approximate: the partition also carries the active file's
headroom and LittleFS's own overhead.

**How the deletion works.** History is written as a sequence of 48 KB segment
files rather than one long file. The active file is sealed and renumbered when
it reaches that size, and when the store is over its budget the oldest sealed
segment is unlinked whole. That is deliberate: a store that has just run out of
room has nowhere to rewrite itself into, so deleting individual records is not
available at the one moment it would be needed. Unlinking a file needs no free
space, is atomic, and survives a power cut. The cost is granularity — roughly
6% of the history goes at a time rather than one record.

**What you see.** At **80% used**, before anything has been deleted, the
dashboard and history page warn that the oldest sessions will start going and
that an export is the only copy that survives it. Once deletion has begun they
say so in the present tense and keep saying it. On the cube, a small caution
triangle appears below the start line on the standby face; **Storage** in the
device menu reads `84% full` before anything has gone, and once the oldest
sessions have been deleted it says how far back history now reaches, for
example `84% full, from 3 Mar`. Every storage warning in the browser carries an
**Export now** button and the date of your last export. The browser's Device
page reports the same figure at all times under **History storage**.

Export from **History → Take your data with you** (CSV or JSON) for a copy that
neither expires nor outgrows the cube. **Delete history** clears the cube
entirely, including every sealed segment, and resets the warning.

### The CSV, for a spreadsheet or an accountant

Three CSV files, all UTF-8 with a byte-order mark so Excel opens accented names
correctly:

- **Export CSV** (`/export.csv`) - every record. One row per timer, break and
  session.
- **Work only** (`/export-work.csv`) - the timer rows of kind `work` and
  nothing else, so `SUM(duration_hours)` is the hours worked.
- **Daily summary** (`/export-summary.csv`) - one row per local day, side and
  activity name: `date, activity_name, side, work_seconds, work_minutes,
  work_hours, timers, pomodoros_completed, extensions, unconfirmed_timers`. A
  timer that runs across midnight gives each day its own minutes. A record that
  arrives days late (a timer recovered after a restart, or a clock set back)
  still joins its day's row: the cube reads the history twice, or three times
  when a late day turns up, rather than holding it all in memory. In the rare
  case of more than 16 late days in one export, or more late rows than it can
  hold, a day can repeat; the figures still add up.

The full and work-only files share one header:

`record_type, session_id, activity_name, side, start_timestamp, end_timestamp,
utc_offset, start_local, end_local, duration_seconds, duration_minutes,
duration_hours, session_wall_seconds, kind, mode, status, unconfirmed,
end_utc_offset`

- **Durations.** `duration_seconds` is exact; minutes and hours are each
  rounded once, to four places, from the seconds. Round them however your
  invoice needs - the file does not.
- **One column to sum.** `duration_*` hold tracked time only. A session row
  leaves them empty and puts its wall time, pauses and idle included, in
  `session_wall_seconds`, so summing a column never counts a minute twice.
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
  *Still on*). Older records are read the same way; an open timer you ended,
  which older firmware wrote as `completed`, reads `ended`.
- **unconfirmed** is `yes` for a timer the idle guard closed with nobody there.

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
form quotes the date the export was taken; an export from older firmware is
still honoured, but its date is not known.

**This does not extend how far back the cube can show you.** The store is still
2 MB. What the cycle buys is control over *which* window lives on the device;
reading further back than that means reading the export files, not the cube.

## Versions and configuration migration

The firmware version is defined once in `ESP32_S3_Pomodoro/FirmwareInfo.h` and
is displayed in Serial diagnostics, the device About menu, the authenticated
status page, mDNS metadata, and release artifacts. Configuration has a separate
schema number.

Schema 4 safely migrates an existing schema-3 payload without losing activity
settings, Wi-Fi credentials, PIN/password, setup completion, or calibration.
Schema 5 re-derives `sideRotation` from the already-calibrated `sideAxis`, so
the corrected rotation map reaches cubes that were set up on older firmware
without asking their owners to calibrate again. Schema 6 settles the side
numbering against the printed inserts: schemas up to 5 numbered the two
horizontal walls the other way round, so it swaps the stored entries for sides 2
and 4, along with their captured flags, and re-derives the rotations. That is a
relabel rather than a remeasure - the faces did not move, only their names did,
so each face stays bound to the orientation it was actually captured at and
nobody has to calibrate again. A stored axis the numbering cannot produce, such
as a wall claiming the glass normal, falls back to the factory entry for that
one side. Schema 7 adds the focus-session inactivity timeout and imports older
schema-6 settings with the 30-minute default. Schema 8 moves the four activity
colours onto the website palette, and schema 9 lowers the default provisional
threshold from five seconds to three. Both of those touch only values still
sitting on the old default: a colour or a threshold the owner chose in the web
form is theirs and is left alone, because silently overwriting a deliberate
choice is the same class of bug these migrations exist to fix. Schema 10 adds
the light/dark appearance and starts every existing cube on light, for the same
reason read the other way: a stored configuration says nothing at all about a
setting that did not exist when it was written, and guessing dark would repaint
every screen for an owner who never asked for it. The flag is one byte and
lands in padding the struct already carried to its alignment, so a schema-9
payload is still exactly `sizeof(DeviceConfig)` and is read back by the ordinary
path; a `static_assert` in `ConfigStore.cpp` keeps that true, because the day a
later field breaks it is the day every stored configuration reads as corrupt.

Schema 11 is that day, and it is why the assertion was there. It adds the
life-support reminders, which take the payload from 384 bytes to 420, so a
stored 384-byte configuration no longer matches `sizeof(DeviceConfig)` and would
have been read as neither known size - corrupt - and factory-reset. It is
therefore read by an explicit `DeviceConfigV10` struct, in the manner of the
schema-6 reader, and the stored version field says which of schemas 7 to 10 the
bytes actually are. Every reminder arrives switched off, with its interval
pre-filled: a reminder takes the glass from whatever is on it, and a migration
may not turn on a screen its owner never asked for. Unknown or structurally
incompatible schemas intentionally return to factory defaults and first-time
setup rather than interpreting unsafe bytes.

Schema 18 appends how long a life-support reminder stands on the glass,
`lifeSupportShowSeconds`. Schemas 16 and 17 share one layout (17 only moved a
side colour), read straight in through a frozen `DeviceConfigV16`; the
migration sets every cube to the new 10-second default, since the old
2.4-second notice was too short to catch. `validate()` holds it to 3-60.

Schema 15 appends the glass settings (the running timer's level, the switch
wait, large names and the gentle-start sides). A schema-14 payload is the new
layout's prefix and is read straight in through a frozen `DeviceConfigV14`;
the migration carries *Keep the timer bright* over as the full level and
leaves everything else as the cube behaved before. Side colours now have a
floor: `ConfigStore::validate()` lightens a colour towards paper until ink
text clears 4.5:1 on it, so a dark pick reads on the running timer. The four
shipped colours already clear it.

Schema 14 appends the habit settings (turn to start, long breaks, idle guard,
step away, keep bright, offline mode), a second Wi-Fi network, the webhook
address and the `/control` token. A schema-13 payload is read through a frozen
`DeviceConfigV13`; the migration fills each new field with its documented
default and generates the control token, and touches nothing that was already
stored. Turn to start and the idle guard arrive on, because both make a
session do what it already looked like it should; nothing visible changes until
the cube is turned or left alone.

History records are versioned separately from the settings schema. Version 3
(this release) adds the record's zone (`tz`, minutes east of UTC), the
`extension` mode, the `ended` and `kept` statuses and the `unconfirmed` mark.
Every reader still takes versions 1 and 2, and the CRC covers the new fields
like any other, so an export from this firmware imports cleanly and one from
older firmware still does too. The open-session checkpoint moved to a second
layout for the same reason (it carries the extension flag and the zone); a
first-layout checkpoint left by older firmware is still recovered at boot.

When changing the release version, also update `web/flash/manifest.json` and
`web/flash/index.html`. `python tests/release_metadata_test.py` rejects version
drift.

## Tests and automated releases

Design-layer checks, all pure Python and run in CI alongside the firmware build:

- `python scripts/check_layout.py` measures every string the round display draws
  against the real generated font metrics and the chord available at its row.
- `python scripts/check_theme.py` requires both appearances to be complete -
  every CSS token valued on both grounds or explicitly exempt - measures the
  dark text pairs against 4.5:1, rejects any rule that hardcodes its text
  colour on a ground that moves, and checks the device and browser values for a
  shared token still describe one colour.
- `python scripts/check_partitions.py` checks that `partitions.csv` is well
  formed and that its app slots equal the Huge APP limit builds are checked
  against. After a build, `--bin build/ESP32_S3_Pomodoro.ino.bin` also fails if
  the image passes 85% of its slot, and `--boards <boards.txt>` reads the limit
  from the installed core rather than the script's copy.
- `python scripts/verify_gfxfont.py <header> ""` confirms a generated font
  header's glyph sizes add up to its bitmap array; pass characters instead of
  `""` to render them as ASCII art.

Hardware-independent timer, orientation, calibration, migration, and
`millis()` rollover logic lives in `ESP32_S3_Pomodoro/CoreLogic.h`. Compile-time
assertions run with every Arduino build. On a computer with `g++` or `clang++`,
run:

```powershell
.\tests\run-tests.ps1
python .\tests\release_metadata_test.py
```

The GitHub Actions workflows under `.github/workflows` run these tests, compile
the Arduino sketch with pinned ESP32/library releases, publish the static
browser flasher from `web/flash` with the four parts it writes, and attach two
images to `v*` tags: `-full.bin`, the merged image for a first installation with
esptool at 0x0 (it replaces everything), and `-app.bin`, for an update at
0x10000 that keeps settings and history. `release_metadata_test.py` fails if any
installer part could reach a data partition. GitHub Pages must be configured to use **GitHub
Actions** before the installer is published.

`web-flasher.yml` publishes on a push to `main` or to `master`, so a repository
created locally and one created on GitHub both publish without being renamed
first. It runs `release_metadata_test.py` before the build rather than after:
the installer page states a firmware version and asks for the image by name, and
a page that has drifted from either would deploy successfully and then fail in
the owner's browser. The installer is deliberately one self-contained file — the
workflow copies `index.html` and `manifest.json` and nothing else, and the test
fails if that copy step and the page disagree.

Web Serial needs a secure context, so the installer works from the Pages URL and
from `http://localhost`, but not from a `file://` copy — the page says so rather
than presenting a button that cannot work. `new_install_improv_wait_time` is `0`
in the manifest because the firmware speaks no Improv Serial: Wi-Fi is chosen on
the cube's own access point, and without that field ESP Web Tools spends ten
seconds after a successful install waiting for a handshake that never comes,
which reads as a failure.

For a local release build, use the Arduino CLI bundled with Arduino IDE:

```powershell
.\scripts\build-release.ps1 -ArduinoCli "C:\path\to\arduino-cli.exe"
```

It drops the four installer parts into `web/flash/firmware/` for a local test of
the installer page. The `.ino` sketch and Arduino IDE remain the
source workflow; PlatformIO is not introduced.

## Power, and what the gauge can honestly say

### Where the current goes

The model assumes a 1000 mAh cell. *Waveshare names no capacity: the board
takes any single 3.7 V lithium cell on its MX1.25 connector, so the runtime
figures below scale with whichever cell is fitted.* Modelled with a timer
running, a station associated and the backlight at the shipped 60/255:

| | before | now | figure from |
| --- | --- | --- | --- |
| SoC, Wi-Fi | ~100 mA | ~39 mA | Espressif: RX listening, then modem sleep without DFS |
| Backlight | ~8 mA | ~2 mA once dimmed | estimated - needs a meter |
| Panel and SPI | ~3 mA | ~3 mA | estimated |
| IMU, 6DOF at 125 Hz | ~0.8 mA | ~0.8 mA | QMI8658 datasheet |
| Touch controller | ~1 mA | ~1 mA | estimated |
| Rails, charger quiescent, divider | ~2.5 mA | ~2.5 mA | estimated |
| **Total** | **~115 mA** | **~48 mA** | |
| **Runtime** at 90% usable | **~7.8 h** | **~19 h** | |

Dropping the CPU from 240 to 160 MHz is expected to take another 10-15 mA off,
for something in the region of 25 hours - but that figure is the least certain
in the table and is the one most worth putting a meter on.

**The cube now idles at 80 MHz.** Once the radio is dozing, most of what the SoC
still draws is the CPU clock with both cores waiting for an interrupt, and
Espressif's modem-sleep figures for the S3 fall again from 160 to 80 MHz.
Nothing the cube does unattended - one repaint a second, an IMU read every
40 ms, a battery sample - needs more, so it runs at 80 MHz and goes back to
160 MHz while a finger is on the glass and for 8 seconds after, for 12 seconds
after any web request (longer than the dashboard's five-second poll, so an open
tab holds it), and whenever the radio is listening continuously: the setup
access point, a scan, or an association. The main loop also yields 10 ms
between passes instead of 2 ms unless a finger is down or the backlight is
fading, which cuts the passes from about four hundred a second to under a
hundred. How much the two save together has not been measured; it belongs on
the meter alongside everything else in the table.

Three things worth knowing about this table. **The radio is nearly all of it**:
every other measure in this firmware together is worth less than putting the
Wi-Fi into modem sleep. **The rows marked estimated are estimates** - they come
from part sizes and typical figures, not from this board, and the runtime
numbers inherit that uncertainty. And **the largest win is not here at all**:
deep sleep is 6.9 uA against the 13 uA the battery divider itself draws, which
is months of idle standby rather than a day of it. It stays off by default only
because the touch-wake test below has never been run on a physical unit.
Until then **screen off** is the default dark: the backlight at zero and the
GC9A01 sent SLPIN, which removes the backlight row from the table and some of
the panel row, with the radio and CPU unchanged. How much of the panel row it
saves has not been measured.

### What is not available

**Dynamic frequency scaling and automatic light sleep are not reachable from
this project**, and it is worth writing down so nobody spends an evening
rediscovering it. `esp_pm_configure()` returns `ESP_ERR_NOT_SUPPORTED` unless
`CONFIG_PM_ENABLE` is set in `sdkconfig`, and the stock arduino-esp32 core ships
with it off; turning it on means rebuilding the core with the ESP-IDF Library
Builder, which is exactly the toolchain this project exists without. What the
cube does instead is move between two fixed clocks itself with
`setCpuFrequencyMhz()`, chosen by `intendedCpuMhz()` in `CoreLogic.h`.

80 MHz is the floor, not 40, for two reasons. Wi-Fi will not run below 80 MHz.
And at 80 MHz and above the APB bus stays at 80 MHz, so the backlight's LEDC
PWM, the panel's SPI clock and I2C keep exactly the timing they were set up
with. If anything ever takes the CPU lower, the backlight is the thing to check
first: LEDC derives its clock from APB by default, so the PWM frequency would
move with it unless the timer is bound to `LEDC_USE_XTAL_CLK`.

### The battery gauge

Waveshare bring the cell out on a 200k/100k divider to GPIO1 and document the
conversion as `3.3 / 4096 * 3 * raw`. The divider is right; the rest of that
formula is the problem, and the firmware no longer uses it.

- **The reference is not 3.3 V.** The S3's ADC reference is nominally 1100 mV
  but is documented as varying from 1000 to 1200 mV between chips, so the linear
  form can be some nine per cent out - 0.36 V on a 4.0 V cell, against a useful
  span under a volt. `analogReadMilliVolts()` applies the factory eFuse
  calibration and removes it.
- **Volts are not charge.** A lithium cell spends about half its capacity
  between 3.70 and 3.90 V. The old straight line from 3.30 to 4.20 V read 44% at
  3.70 V of a cell holding nearer 15%, so it promised the better part of an hour
  that was not there. The reading now goes through a discharge curve.
- **The reading was being taken at the worst possible moment.** It was sampled
  on demand - twelve reads in a tight loop, at the instant the radio was
  transmitting the page that would display it. Transmit peaks pull the cell down
  through its internal resistance. It is now sampled once a second in the
  background, taken as a median of nine, and fed to a filter with a time
  constant near a minute; a sample more than 120 mV below the filtered value is
  discarded as sag rather than averaged in.
- **A filter that keeps rejecting for that reason can get stuck.** The rule
  above compares each sample only to the filter's own current value, so a
  filter that starts out wrong - one noisy read seeding it, at the extreme -
  has nothing that ever disagrees with it enough to move it: every honest
  sample after that looks like sag and is refused forever, and the gauge
  reports a frozen, wrong figure indefinitely. A real transmit sag lasts tens
  of milliseconds; a rejection that has stood for 30 seconds is refused
  anyway, and the filter is reseeded outright from the next sample rather than
  nudged towards it - a stuck filter's history is not worth stepping towards a
  sixty-fourth at a time. A recovery like this logs `[battery] gauge stuck ...`
  once, since it means the figure has been wrong for a while and nothing else
  would ever say so.
- **The figure never climbs while discharging.** Charge does not come back on
  its own, and a gauge that ticks up is one nobody believes afterwards.
- **...but only once the filter has settled.** The first sample used to come
  from loop(), with the radio associating and the panel just lit, which is the
  heaviest load the cube ever draws. The clamp then defended that low reading
  against every honest sample above it, and the figure sat a few points short
  until the cell had actually discharged down to meet it. In the flat middle of
  the curve, a few points is most of an hour. The gauge is now seeded in
  `BoardHardware::begin()`, before the radio comes up, and the clamp holds off
  for the first 192 seconds after any seed (three of the filter's time
  constants).

**Time remaining is measured, not modelled** - and measured as a median across
several short intervals, not as one slope from the oldest reading in hand to
the newest. A single end-to-end slope is exactly one unusual span from being
wrong: whatever the cube happened to be doing across that one stretch is what
the answer claims for every hour afterwards, and the span is at its shortest
and most easily distorted in the twenty minutes right after a boot - which
sitting on the Settings page watching the figure, at full brightness, is a
good way to produce. The cube instead keeps roughly an hour of five-minute
anchors and takes the median of the interval-to-interval rates between them,
the same reasoning already applied one level down to the raw ADC reads: one
busy five minutes among a dozen calm ones no longer gets to speak for the
hour. It says *estimating* for the first twenty minutes rather than guessing,
and the estimate re-tunes itself: nothing had to be re-derived when modem
sleep and the timer dim changed the load out from under it.

**Charging is inferred, and can be wrong for a minute or so.** The board
exposes no charge-status line, so the firmware reads it from the voltage alone.
A charge starts with a rise of 20 mV held for three minutes, or, on a cube that
boots already sitting on a charger, a cell above 4.15 V. A charge ends when the
cell falls 30 mV below the highest it reached on that charge, because a charging
cell never falls: constant current pushes it up and constant voltage holds it
flat.

That second edge used to be missing. The rise was measured from the lowest
point *before* the charge, which the cell never revisits, so after unplugging
the cube went on saying *charging* until the cell had discharged back down to
where it started. That could be most of a day. All that time there was no
time-remaining estimate, and the low-battery warning and the automatic close
at 3.45 V, which both stand down for a charging cell, could not fire. The card
says the reading is inferred, for exactly this reason.

**The automatic close waits for a reading that holds.** At 3.45 V or below,
not charging, the cube ends the session only once the reading has stayed there
for a minute, and the standby clock then says *Session closed: battery* until
the cube goes on charge. While the reading is at or below that line, **Start
session** reads *Charge to start* and turning the cube starts nothing. The
stuck-filter reseed above is load-aware: it seeds from the highest sample
refused during the stuck run rather than from the one that broke it, because
under sustained radio load the breaking sample is itself loaded, and an aged
cell could read critical that way while resting near 3.5 V.

What Waveshare's documentation does and does not settle. The wiki names
GPIO1, the 200k/100k divider and the MX1.25 connector "for 3.7V Lithium
battery". The schematic
([ESP32-S3-Touch-LCD-1.28-Sch.pdf](https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28/ESP32-S3-Touch-LCD-1.28-Sch.pdf))
adds:

- **The charger is an ETA6098**, not the ETA6096 the wiki's text names, with
  its current-set resistor at 160 kΩ, which the schematic's own table gives as
  **1 A**. A cell under 1000 mAh is then charged faster than 1C;
  choose the cell with that in mind.
- **No charge-status line.** The charger's STAT pin is not connected, so the
  firmware's *charging* is inferred from the voltage, as described above.
- **No protection on the board.** The cell connects straight to the charger,
  the divider and the power path; there is no protection IC. Whatever stops a
  deep discharge is in the cell's own pack, or nothing is. This is why the
  3.45 V close matters: buy cells with a protection circuit.
- **No power switch.** The only keys are BOOT and RESET. To remove power,
  unplug USB and the cell.
- **USB powers the cube while it is plugged in.** USB reaches the system rail
  through a Schottky diode, and a P-channel MOSFET joins the cell to that rail
  only when USB is absent.

Still not in Waveshare's documentation: the cell capacity, the charger's
termination voltage (the ETA6098 datasheet has not been read for this
project), and anything about ADC attenuation or calibration. The 3.45 V
critical line, the discharge curve, the 11 dB attenuation and the inferred
charging all rest on generic single-cell lithium behaviour and the ESP32-S3's
own documentation, not on the board's.

One consequence to be aware of: a cube left on its charger after the charger
has finished reports a slowly falling figure until the charger tops the cell
up again. Going by the schematic the cube itself runs from USB meanwhile, so
what falls is the idle cell's resting voltage, not a load on it; *charging*
comes back when the top-up starts. *How large the fall is, and how often the
charger restarts, needs a board.*

## Deep-sleep limitation

Waveshare connects CST816S INT to GPIO5, and GPIO5 is an RTC-capable ESP32-S3
pin. The firmware leaves CST816S automatic standby enabled and configures GPIO5
as an EXT0 active-low wake source. It deliberately does not issue the CST816S
deep-sleep command, because that controller mode requires reset to wake.

Touch interrupt pulse behavior during ESP32 deep sleep still needs validation
on the physical board and enclosure. Therefore automatic deep sleep defaults to
**disabled**. When enabled, firmware refuses to sleep if INT is already low or
the ESP sleep API rejects the wake source; it stays at screen off instead.
Keep access to the physical RESET button until touch wake has been tested.

## The on-device site and memory

The cube has no PSRAM, so every byte a page needs comes out of internal SRAM,
and 57,600 B of that is already the display's back buffer. The stylesheet is
therefore served from `/style.css` rather than inlined in each page, and the
response is marked `immutable` with the firmware version in the URL: a browser
fetches it once per firmware and never asks again.

Two consequences worth knowing:

- **While editing the stylesheet, bump `POMO_FIRMWARE_VERSION` or hard-reload.**
  The URL is what expires the cache, so a sheet that changes without the version
  changing will be read from the browser's copy. This only affects development;
  a released build always carries a new version.
- **The Device page reports memory as a largest-block figure, not just a total.**
  That is the number that matters. Pages fail when no single free block is large
  enough for them, which can happen with a hundred kilobytes still free overall,
  and a total on its own will happily read healthy while a page comes back
  blank. If the largest block drops towards the size of the biggest page, that
  is the warning.

Before this, the sheet was rebuilt into every response. The two largest pages —
Settings and Help — needed a contiguous allocation of roughly 45 KB, did not
always get it, and failed silently: Arduino's `String operator+` empties the
whole accumulated temporary when a reallocation fails rather than truncating it,
so those pages arrived carrying nothing but their footer timestamp. Nothing was
logged, on the device or in the browser.

## Hardware-dependent checks still required

- Verify the calibration summary reads `1 left`, `2 above`, `3 right`,
  `4 below`, `5 base` against the printed inserts, and resolve any amber row as
  described under [Checking the map against the printed
  inserts](#checking-the-map-against-the-printed-inserts).
- Confirm the mirrored calibration screen on the glass: the numeral matches the
  browser prompt, the status line turns green exactly when the page says the
  cube is steady, and no line is clipped by the round bezel.
- Confirm the text rotation on all four walls after assembly.
- Open the menu over a running timer, pick the cube up and set it down: the
  menu should stay, the timer should read paused behind it, and closing the
  menu on the same side should resume it.
- Raise each life-support reminder and confirm it stands about ten seconds and
  that *Screen break* and *Hydration break* draw on two rows, uncut, clear of
  the icon.
- Confirm LCD colour order and touch coordinates on the installed Arduino_GFX
  release.
- Confirm QMI8658 movement thresholds with the finished enclosure's mass.
- **Put a meter across the cell.** Every row marked *estimated* in the power
  table above, and the runtime figures that follow from them, are modelled from
  part sizes rather than measured on this board.
- **Check the gauge against a bench supply** at 4.10, 3.85, 3.70 and 3.45 V. The
  calibrated read and the discharge curve should agree with the curve's own
  table at each; a consistent offset would point at the divider's tolerance
  rather than at the ADC.
- **Run one full discharge.** Confirm the time-remaining figure converges rather
  than wandering, and that the non-increasing clamp never sticks the percentage
  above where the voltage says it is. Watch the serial log for `[battery] gauge
  stuck ...` - it should be rare to absent on a healthy cell and connector, and
  frequent or repeating is itself a finding, not just a caught bug: it means the
  raw reading is genuinely unstable, which points at the connector or the cell
  rather than at the firmware.
- **Plug in at several states of charge** and confirm the inferred charging
  reading appears, and clears within a minute or two of unplugging; the serial
  log says `[battery] charge ended at ... mV` when it does. Do the same with
  the cube left on the charger past full, and see how often the charger tops
  it up.
- **Turn to start.** From standby, turn the cube to each wall and confirm one
  session starts per deliberate turn, and that a knock on the desk does not
  start one. If it does, raise *Hold still this long* under the desk settings.
  Turn to the break side and back and confirm nothing starts; tip onto another
  side and lift straight back, and confirm the log says
  `[session] turn-started timer discarded` and setting it down starts nothing.
- **Battery close.** Run a session down to the cut-off (or on a bench supply,
  under 3.45 V) and confirm it closes after a minute, not at once, that standby
  says *Session closed: battery* and *Charge to start*, and that both clear on
  charge. Watch the log under a long Wi-Fi outage for a `gauge stuck` reseed
  and check the figure it reseeds to against a multimeter.
- **Second network and offline mode.** Switch the primary access point off and
  confirm the cube joins the second within thirty seconds; toggle offline mode
  from the menu (two taps) and confirm the radio drops and comes back.
- **Network changes from Device.** Save a wrong password for a new network and
  confirm the cube returns to the old one and Device names the refusal; save a
  right one and confirm it stays. Confirm the "Trying" page survives the cube
  stepping away.
- **Settled retry.** In back-off, pick the cube up, carry it, set it down, and
  confirm `[network] set down after moving: retrying now` in the log.
- **The name.** Confirm `pomocube.local` resolves and that the setup network
  shows as `POMO-CUBE-XXXX`.
- **Clock and zone offline.** Restart the cube with no network and confirm the
  standby clock shows local time once a browser has set it, and that a second
  browser with a clock five minutes out corrects it.
- **Webhook.** Point it at a listener and confirm one POST per phase change,
  and that an unreachable address costs the glass nothing. Stop the listener,
  change phase, start it again, and confirm the current phase arrives within
  30 seconds; restart the cube mid-session and confirm the phase is posted once
  Wi-Fi is up. Leave an open timer for the idle guard and confirm `asking`.
- **Leave the cube associated for a day** with modem sleep on. Some access
  points are aggressive about timing out a sleeping station; the reconnect path
  should recover it, but this is the change most likely to behave differently on
  a particular router.
- **Confirm 80 MHz costs nothing visible.** Leave the cube untouched until the
  serial log says `[power] cpu 160 -> 80 MHz`. Then check that the timer still
  ticks once a second and the backlight PWM does not flicker, and that the
  first tap after a long idle feels no slower. Load Settings and Help on a phone
  and on a desktop browser too: those two pages are the largest, historically
  the two that failed, and the first request after an idle is served at 80 MHz.
- **Look at the timer dim in the room the cube lives in.** 12/255 is a judgement
  about what is readable across a desk, not a measurement; raise it under
  Settings if it is not.
- **Check screen off on the board.** Leave the cube idle for ten minutes and
  confirm the backlight fades out and the panel sleeps without a flash. Then
  confirm that a tap, a lift and a turn each bring the clock back the right way
  up within about a quarter of a second; that the waking tap does not also press
  **Start session**; that a turn from the dark clock onto an activity starts it;
  and that knocking the desk does *not* wake it. Measure the current at screen
  off against dim standby, since the panel's saving is an estimate.
- Test GPIO5 touch wake repeatedly before enabling automatic deep sleep. This is
  now the single most valuable test on the list: it is the difference between a
  day of idle standby and a month of it.
- Read the Device page's memory card on a cube that has been running for a day.
  The largest free block is the figure that predicts a page failing to render,
  and heap fragmentation is not something a host test can reproduce.
- Load Settings and Help on the physical cube, on both a phone and a desktop
  browser, and confirm each arrives complete. They are the two largest pages and
  were the two that failed.
- Exercise both rim swipes on the board — the downward clock glance and the
  upward end-session pull. They are recognised in software from the repeat
  contact reports the CST816S sends while a finger is down, rather than from the
  controller's own slide-gesture byte: those gestures need `MotionMask` (0xEC)
  written, its reset default is undocumented in everything reachable outside
  Waveshare's own datasheet, and the firmware writes no touch configuration
  register at all. Four things need a physical cube to confirm — that repeat
  reports arrive often enough to see 60 px of travel inside 400 ms; that the real
  loop-pass duration is short enough that report coalescing does not carry the
  first point the driver sees past its 60-row start band, at either rim; that a
  400 ms pull never collides with the controller's undocumented long-press
  threshold; and, first of all, whether a firm swipe on a cube this small trips
  the gyroscope's movement test and parks the timer in moving/paused. The last
  of those would be a product problem rather than a detection one.
- Test the two bands separately rather than assuming the upward pull behaves like
  the downward one. They share their thresholds and their host tests, but not
  their ergonomics: the bottom rim is the edge a thumb approaches over, so the
  first contact report may land higher up the glass than the finger actually
  touched down, and an upward push against a cube resting on the desk is the more
  likely of the two to nudge it. Confirm in particular that a pull which starts
  at the very bottom row is still recognised. A pull mistaken for the other one
  is not costly — either way the owner gets a face they can leave with one touch,
  and the confirmation is exactly why — but it is still the thing to watch for,
  because a gesture that lands on the wrong answer half the time will stop being
  used at all.
- Look at a life-support notice on the panel. Two things about it have been
  measured rather than seen: the contrast of the paper icon and name on every
  step of every possible pulse is under host test, and the four marks were drawn
  and judged in a browser mock of the panel's own primitives at 240 px, which is
  how the stretch mark ended up a figure rather than the flexed arm it started
  as. What a mock cannot answer is whether a 2.4-second pulse reads as a flash
  across a real desk at the panel's real brightness, whether the 300 ms step is
  visible as a step, and whether the notice arriving unbidden is a welcome
  interruption or an irritating one. The last of those is the only question that
  matters, and only a week of use answers it.
- Upload and physically exercise the workflows. The sketch has been compiled
  successfully with the installed Arduino CLI, ESP32 3.3.11, and Arduino_GFX
  1.6.7, but it has not been uploaded to the board from this workspace.

Hardware pins and the battery formula follow the
[official Waveshare board documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28).
