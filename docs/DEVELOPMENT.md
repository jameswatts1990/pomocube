# Building and maintaining the firmware

Everything a developer needs that an owner does not: building from source,
board settings, tests, releases, schema migrations and the design system. The
product rules are in [PRODUCT_GUIDELINES.md](PRODUCT_GUIDELINES.md), the look
and copy in [DESIGN.md](DESIGN.md), power and battery research in
[HARDWARE_NOTES.md](HARDWARE_NOTES.md), and the bench checklist in
[HARDWARE_TEST_PLAN.md](HARDWARE_TEST_PLAN.md).

## Feature inventory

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
  dims during a running timer and wakes on a touch. Touch-only deep-sleep
  wake (on for a new cube, kept as stored on an upgrade - while asleep the
  cube leaves the network entirely)
- A light or dark appearance, set on the cube or in the browser and applied to
  both, with the usual sun and moon marks on the glass and on a switch in the
  browser (dark on a new cube, kept as stored on an upgrade; the running
  timer is dark either way)
- Life support breaks: four opt-in reminders - stretch, hydration, screen and
  one of your own - pulsed over a running timer for ten seconds (adjustable in
  Settings) and then gone, on intervals of tracked work, touching neither the
  count nor the history

## The installer and the card for the box

The browser installer is published by `.github/workflows/web-flasher.yml` to
this repository's GitHub Pages site:

**`https://jameswatts1990.github.io/pomocube/`**

The source is at `https://github.com/jameswatts1990/pomocube`. The installer
goes live once the repository's Pages source is set to **GitHub Actions** and
the workflow has run for a `v*` tag (or by hand); the run page shows the same address as the
`github-pages` environment URL.

Open it in desktop Chrome or Edge, connect the cube with a USB-C cable that
carries data, and press **Install Pomocube**. The board reaches the computer
through a CH343 USB-to-serial chip (Waveshare's wiki for the board:
"uses the CH343P chip to convert USB to UART"; its schematic wires the USB-C
data lines to that chip and nowhere else), so the port is offered as a serial
device - see [Reaching the serial console](#reaching-the-serial-console).

Printed on a card in the box, because the first thing a new owner needs is an
address and nothing on the cube can give it to them before it has firmware.
`web/flash/card.html` is the same text as a self-contained page of two A6
faces, published beside the installer at
`https://jameswatts1990.github.io/pomocube/card.html`; print it at 100% with
margins set to none, double-sided on the long edge. Nothing on it is below
14 pt. Change the words here, in the README and in the card together, and the
back's gestures with `/help`:

> **Start here** (front)
> 1. In Chrome or Edge on a computer, open
>    `jameswatts1990.github.io/pomocube`. Plug in the cube by USB-C and press
>    **Install Pomocube**.
> 2. Tap **Continue** on the glass. Join the `POMO-CUBE-` Wi-Fi it names, with
>    the password it shows.
> 3. Enter the PIN from the glass. No page? Open `192.168.4.1`
> 4. Rejoin your own Wi-Fi and open `pomocube.local`
>
> Office Wi-Fi with a username? See **WiFi status** on the cube's menu for
> its MAC address.
>
> **Every day** (back)
>
> **Start**, rest sides in turn, **swipe up** to end.
>
> Rest a side on the desk: **1 to 4** your activities; **5, base** a break;
> **Lift it** pauses the timer; **Glass down** pauses, then sleeps.
>
> Touch the glass: **Tap** start, pause, resume; **Hold** the menu;
> **Swipe down** the clock; **Swipe up** end the session; **Swipe across**
> the face.
>
> PIN: hold, then **Device PIN**. More at `pomocube.local/help`

## Source layout

Everything is one Arduino IDE sketch folder, `ESP32_S3_Pomodoro/`, with no
subfolders: the IDE compiles every `.cpp` beside the `.ino`, so a file is part
of the build by being there. Two parts are split across several files so that
each reviews on its own. Neither split changes what the cube does (1.5.0).

**`Connectivity`** is one class, declared in `Connectivity.h`, with one file per
page or route family:

| File | Holds |
| --- | --- |
| `Connectivity.cpp` | Wi-Fi, time, browser sessions and sign-in, the route table |
| `ConnectivityShell.cpp` | navigation, the stylesheet, the page head and foot, `sendPage()`, the icon and manifest, the marks sprite and shelf, escaping and field helpers |
| `ConnectivityToday.cpp` | Today (`/`) and the live panel |
| `ConnectivitySetup.cpp` | `/setup`, the Wi-Fi scan and trial, setup's previews and practice |
| `ConnectivityHistory.cpp` | `/history`, the printed week, exports, import, history editing |
| `ConnectivitySides.cpp` | `/sides` and guided calibration |
| `ConnectivitySettings.cpp` | `/config` and its saves, the Wi-Fi card's save |
| `ConnectivityDevice.cpp` | `/status`, the diagnostic report, restart, factory reset, security |
| `ConnectivityHelp.cpp` | `/help` and the figures setup borrows from it |
| `ConnectivityRoutes.cpp` | `/live`, `/focus.json`, `/summary.json`, `/clock`, `/control`, the webhook, `/focus` |

A helper that is not a member stays file-local where only one file uses it.
The few that more than one file uses - the setup network's sentinel values,
the project's URLs, the two drawn navigation icons, and the folded-card and
field builders - are `inline` in `ConnectivityPages.h`, so each is still one
definition. `scripts/check_web_shell.py` reads every `Connectivity*.cpp` as
one source; `check_theme.py` and `check_tokens.py` read the stylesheet from
`ConnectivityShell.cpp`.

**`CoreLogic.h`** includes one header per topic, in an order where each comes
after the ones it uses, and each topic header includes those itself, so any
of them compiles alone:

| Header | Topic |
| --- | --- |
| `CoreSides.h` | side numbering, calibration, axes |
| `CoreColour.h` | blending, luminance, backlight duty, the ground dip, hex interchange |
| `CoreTimer.h` | elapsed time, progress, finished screens, breaks, offers, overtime, idle guard, lessons, the summary, setup's preview and practice |
| `CoreReminders.h` | life-support reminders, their pulse and icon colours |
| `CoreSettings.h` | the schema 19 fields, the named groups (presets) |
| `CoreTime.h` | clock and date wording, time zones, local days, the browser's clock |
| `CoreNetwork.h` | network attempts and recovery, the setup network's name, signal bars, `/focus.json`, `/control`, the PIN, sessions, the webhook |
| `CoreLayout.h` | the safe area, the menu ring, rotation, swipes, the slide and swing, touch targets, the four views |
| `CoreBattery.h` | sampling, filtering, charge, the figure and the time remaining |
| `CorePip.h` | Pip |
| `CorePower.h` | screen phases, CPU clock, external power, the three ways to sleep |
| `CoreDiagnostics.h` | reset causes, the board verdict, the log ring |
| `CoreHistory.h` | daily statistics, the day ring, strips, streaks, storage, record version 5, export and import, summaries |
| `CoreMarks.h` | the ladders, the ledger, browsing them |
| `CoreQr.h` | the help page's QR code |

The compile-time checks that span topics stay in `CoreLogic.h` after the
includes. The sketch, the host tests and the glass render test all include
`CoreLogic.h`; the scripts that read constants out of it (`check_layout.py`,
`lifeart.py`, `verify_markart.py`) read every `Core*.h`.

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
data partition, used by LittleFS, is 2 MB at 0x610000. That holds about
1.7 MB of history - well over a year of typical use - before the oldest
sessions start being deleted. History segments are sealed at
`HISTORY_SEGMENT_BYTES` (`CoreLogic.h`), worked out from LittleFS's CTZ block
layout so that a sealed segment, the line that crossed the threshold included,
fits twelve 4 KB blocks exactly; a host test and static assertions hold that
against the longest line the store can write. See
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
   The same lines are kept on the cube for its diagnostic report; see
   **Diagnostics and bug reports**.

If automatic upload fails, hold **BOOT**, tap **RESET**, release **BOOT**, and
upload again. For the first Pomocube installation—and after changing partition
schemes—use **Tools > Erase All Flash Before Sketch Upload > Enabled** once.
This is deliberately a first-install action because it erases settings and
history. Set it back to Disabled for ordinary firmware upgrades: left on, it
wipes settings, Wi-Fi, PIN, calibration and history on every upload.

## Factory reset

`POST /factory-reset/check` (the Device page's fold: `understand=yes` and
`confirm=RESET`) renders the *Last check* page with a 16-hex-digit token from
`esp_random()`, kept in `Connectivity` with the issuing session slot and the
time. `POST /factory-reset` spends it - match, same slot, under
`RESET_TOKEN_MS` (five minutes) - whatever the outcome; both steps also refuse
while `remoteGlass_.sessionActive`. On success it sets a flag that
`AppController::loop()` reads through `Connectivity::factoryResetDue()` 750 ms
later, as a restart does, then calls `performFactoryReset()` and
`ESP.restart()`.

`performFactoryReset()` stops the server and mDNS and turns the radio off
first, so neither a request nor the Wi-Fi driver writes into NVS after the
erase. Then `ConfigStore::eraseEverything()` walks the `nvs` partition with
`nvs_entry_find()`, gathers every namespace and `nvs_erase_all()`s each - all of
them, the driver's and PHY's included, not a list of the firmware's own -
`HistoryStore::formatStorage()` formats LittleFS, and
`DiagnosticLog::forgetEverything()` erases the core dump and clears the RTC
ring's magic so the next `Log.begin()` starts empty. The app and otadata
partitions are not touched. On the next boot `ConfigStore::begin()` finds no
config, reads it as schema 0, fails to migrate and runs `factoryDefaults()`,
which generates a fresh PIN and setup password - the same path as a board
erased by the installer. The glass render test compiles `ConfigStore.cpp` on the host, so
`tests/glass_render/stub/nvs.h` stands in for the NVS API.

## Diagnostics and bug reports

The cube keeps enough of its own history for an owner to send a useful bug
report without a serial cable. The pieces are in `DiagnosticLog.h/.cpp`, the
report route in `ConnectivityDevice.cpp`, and the board check in `BoardHardware.cpp`.

**Log through `Log`, never `Serial`.** `Log` is a `Print` that writes to the
UART as `Serial` did and also into a ring in RTC memory. A line written with
`Serial` reaches the console and is missing from every report. `Log.begin()`
replaces `Serial.begin()` in `setup()`. The one deliberate exception is
`BoardHardware::repeatBoardWarning()`, which repeats the board warning to the
console only, so it does not fill the ring.

**Nothing identifying goes into the ring.** The report is pasted into public
issues. A network name, the setup network (its suffix is per board), the MAC
address or a webhook body is written with `Log.hide(value, placeholder)`: the
console gets the value and the ring gets the placeholder. Activity names, IP
addresses, the PIN and passwords stay out of log lines altogether.

**Where it is kept.**

| What | Where | Survives |
| --- | --- | --- |
| This run's log and the run before, 2.5 KB each, every line stamped with seconds awake | RTC slow memory, `.rtc_noinit` | Crash, watchdog, software restart, RESET button, deep sleep. Not power loss. |
| Seconds awake and the lowest heap of the run | Same RTC block | As above |
| The last ten starts, with their reset reason, and counts of starts, crashes and power faults | NVS namespace `pomodiag`, outside the settings schema like `pomosess` | Everything except **Erase device** |
| The log from before the last crash or brownout | LittleFS `/diag-crash.txt` | Until the next one, or **Clear crash records** |
| The crash dump | The `coredump` partition, written by ESP-IDF on a panic | Until the next crash, or **Clear crash records** |

**A library bug the swing works around.** GFX Library for Arduino 1.6.7's
`Arduino_ESP32SPI::writeIndexedPixels()` puts the odd last pixel of a piece in
data word `len - 1` rather than `len / 2`. For a piece of 19 or 21 pixels that
writes past the sixteen data words into the S3's `SPI_SLAVE` and
`SPI_CLK_GATE` registers, and the next transfer can then never finish. 1.4.0's
swing sent rows of any width and froze that way. `swingRowSpan()` now keeps
every row even, and a `static_assert` holds all 240. Any new caller of
`drawIndexedBitmap()` on the panel must send an even number of pixels in every
call, until the library is fixed or replaced.

**The loop watchdog.** The end of `setup()` sets the task watchdog to
`LOOP_WATCHDOG_MS` (60 s, `CoreLogic.h`) and adds the loop task to it with
`enableLoopWDT()`. The core feeds it once per `loop()`. Core 0's idle task, which
the core already watches at 5 s, stays watched at the new length. A pass that
blocks for a minute panics with *Task watchdog got triggered*, so the dump's
task is `loopTask` and its backtrace is the code that held the loop. Without
the watchdog a hang is silent: the glass keeps its frame, touch is ignored and
the log stops. A minute is twice the longest legitimate stall, a network write
to a browser that has stopped reading, which the client abandons after about
30 s. Nothing in the loop may block that long. A new step that could, such as a
long flash format, has to call `feedLoopWDT()` as it goes.

**Where the loop was.** Each part of a pass names itself as it starts
(`Log.step()`, with `LoopStep` in `CoreLogic.h`): touch, network, the state
machine, drawing, the flush, the swing, power, storage writes, and the pause
between passes. A part that runs inside another uses `LoopStepScope`, which
hands the loop back when it returns. With the step go the screen and view
(`Log.where()`), the time the step began and the time the last whole pass ended.
All of it is in the RTC block, so the next start can read it whether a watchdog
or the owner's RESET ended the run. That start logs `[diag] the run before ended
<step>, on <screen>, <view>`. The report gives the same line under *Restarts*, and
each boot record keeps it packed into two bytes (`loopWherePack()`). A step
that began long before the last whole pass ended means the run was stuck in that
step. Adding a part to the loop means naming it: a new `LoopStep` is appended,
never renumbered, and the four bits allow sixteen.

**Slow passes.** A pass of `LOOP_SLOW_PASS_MS` (500 ms) or more logs `[loop] slow
pass N ms, longest <step> M ms, on <screen>, <view>`. That is at most one line
every ten seconds, with a count of those held back, so a cube that has turned
slow cannot flush the kept log. The pause between passes is not counted.

**The display palette.** The back buffer is `Arduino_Canvas_Indexed`, whose
256-entry palette is never emptied. When it fills, the library coarsens every
colour to 12-bit and then 7-bit, rewriting the whole buffer each time. The flush
logs `[display] palette full: colours coarsened to ...` when that happens, and the
report's *Board* section gives the palette's size and depth.

**Views.** `[view] <view> on <screen>` is logged whenever the view changes. A
`[slide]` line says where the slide went, or that it went back.

A wake from deep sleep is not a new start: the ring and the awake count carry
on, and no start is recorded, so picking the cube up does not push crashes out
of the ten-start window. The RTC block has a magic number and a layout version
(`RTC_LAYOUT`). Bump the layout whenever `RtcState` changes shape, or the first
boot after an update reads the old bytes as the new layout. The ring's indexes
are checked before anything reads it (`logRingValid()`), because after a
brownout they come back from memory nobody initialised.

The ESP32 core 3.3.11 is built with `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH` and the
ELF format, which is why the partition table carries a `coredump` partition.
The report reads the dump's summary (`esp_core_dump_get_summary()`): the panic
reason, the task, the program counter and up to sixteen backtrace addresses.

**The report** is `/diagnostics.txt`, which needs a signed-in browser. It is
sent in pieces through `ChunkedText`, never assembled. **Copy report** on the
Device page fetches it and copies it with `execCommand('copy')`, because the
Clipboard API is withheld from plain `http` pages. If that is refused, the text
is left selected for the owner to copy. `/diagnostics/clear` (a POST) clears
the start history, the kept crash log and the dump.

**Decoding a backtrace.** The report gives the build as the first hex digits of
the SHA-256 of the firmware's ELF file. Each release attaches the ELF as
`PomoCube-esp32s3-vX.Y.Z.elf`, and the installer site serves the one it flashes
at `firmware/PomoCube-esp32s3.elf`. Check that it is the same build:

```bash
sha256sum PomoCube-esp32s3.elf | cut -c1-16
```

Then turn the addresses into functions and lines with the toolchain Arduino
installed (`~/.arduino15/packages/esp32/tools/esp-x32/*/bin/` on Linux):

```bash
xtensa-esp32s3-elf-addr2line -pfiaC -e PomoCube-esp32s3.elf 0x42001234 0x42005678
```

A local build keeps its ELF in the build folder (`ESP32_S3_Pomodoro.ino.elf`), and
`scripts/build-release.ps1` copies it beside the installer parts. A dump from a
build you no longer have cannot be decoded, which the report says when the
crashed build is not the running one.

**The board check.** The firmware cannot ask the GC9A01 panel anything, so it
judges the board by the two I2C parts: the CST816S touch controller at 0x15 and
the QMI8658 at 0x6B or 0x6A. `boardVerdict()` in `CoreLogic.h` turns those into
supported, no touch, no motion sensor, or unrecognised (neither answered). Boot
logs a `[board]` line, the console repeats a warning every fifteen seconds while
the check fails, the boot screen says **Unknown board** when neither part
answered, and the report carries the verdict and the touch controller's ID
bytes. Touch counts as present once it has ever answered, so a controller that
needs a retry at boot is not taken for the wrong board.

## Orientation calibration internals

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

The standard layout is built from two facts about the board, neither of which
depends on the enclosure:

- Waveshare's silkscreen beside the QMI8658 (on the back of the board, in the
  interface photo on the wiki) prints **+X towards the USB-C edge**, **+Y
  towards the battery connector** and **Z out of the back**.
- `rotationForAxis()` turns the text upright on all four walls of a built
  cube, which puts the panel's native bottom at +X and its native left at +Y.
  That agrees with the silkscreen, and a right-handed sensor then has +Z
  pointing at the base, so resting on the base reads **-Z** up.

The enclosure decides the rest: the reference mounting puts the USB-C edge on
side 3 (`POMO_USB_EDGE_SIDE`), so +X points at side 3 and +Y at side 4, giving
`1: +X, 2: +Y, 3: -X, 4: -Y, 5: -Z` as the axis pointing up. Resting on side 3
is the panel's native rotation; side 4 is a quarter turn from it.
`tests/core_logic/sides_test.cpp` rebuilds that map and each wall's screen turn from
the geometry alone and checks both against `defaultSideAxis()` and
`rotationForAxis()`.

The map shipped before this was `1: +Y, 2: +X, 3: -Y, 4: -X, 5: +Z`. It assumed
the USB-C edge on side 4 and also had Y the wrong way round, which no board can
produce: on a real cube it swapped sides 1 and 2 and sides 3 and 4, and took
screen-down for the base. A stored map equal to it can therefore only come from
**Skip and use the standard layout**, and `ConfigStore::begin()` replaces it
with the corrected one (`isRetiredDefaultSideMap()`). Calibrated cubes are not
touched, because a capture stores what the sensor measured.

Reading the summary:

- **Every wall is out by the same quarter or half turn**: the board is not in
  the reference mounting. Captures are still correct; only the standard layout
  would be wrong for that build.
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
both grounds or an explicit reason not to, prints a contrast table for every
text role on paper, the surfaces, the accent fills and each ink panel in both
appearances - failing under 4.5:1 for body text and 3:1 for large - and checks that the hex the browser is handed quantises to the RGB565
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
The rest of the software is under the PolyForm Noncommercial License 1.0.0,
and the documentation and design under CC BY-NC 4.0 (`LICENSE-DESIGN`);
`LICENSE` sets out which covers what.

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
screen. It also holds two minimum gaps (DESIGN.md 6): 12 px between text and
the progress ring, and 12 px between anything and the digits drawn in the same
render function.

It checks every screen twice, at the standard size and under **Larger text**
(DESIGN.md 8). A layout that differs between the two says so where it is drawn,
so the script can read both without following branches:

- `sized(standard, larger)` - a row, a rectangle or a literal wording;
- `centredSecondary(...)` - a row drawn only at the standard size;
- `centredLarger(...)` - a row drawn only under larger text.

A branch on `largerText()` around ordinary calls is invisible to the script and
will be checked in both sizes, which usually fails one of them; use the forms
above. Pill labels follow `pillFont()`, which keeps the 9 pt face where the pill
cannot hold the 12 pt label with a third of its height clear each side. The
script applies the same rule and prints each label it kept, so a pill that stops
growing shows up in CI output rather than only on the glass. The menu's value
row works the same way through `wrapsWhole()`, and the script lists each value
it keeps at 9 pt.

The script reads one call at a time, so it cannot see two lines that each fit
but meet, or a value built at runtime. `python tests/glass_render_test.py`
covers that. It copies the sketch's controller files and the stand-ins in
`tests/glass_render/stub/` (the board, the network, the history store and a
pixel-exact Arduino_GFX that records which line drew each pixel) into a scratch
folder, compiles the unchanged `AppController.cpp` with the host compiler, puts
the controller into every state - each away window from 30 s to 30 min, each
calibration side, each menu entry, the widest addresses - and draws each in both
text sizes. A frame fails on a `[ui]` warning from `warnIfClipped()`, ink past
the glass, two lines with no clear pixel between them, text touching a pill it
does not label, or a run ending in *..* on a screen that does not show an
activity name. `--images <folder>` writes every frame as a PPM for a look.
A new screen or state belongs in its scenario list, `GlassRenderTest::scenarios()`
in `tests/glass_render/glass_render_test.cpp`; a new member the controller reads
from the board or the network needs a matching field in the stand-in.

Touch targets come from the same geometry: `drawPill()` records the rectangle it
drew and `handleTouch()` tests against those rectangles, so a tap can only
activate a control where the current frame actually shows it. There are no
coordinate thresholds left to drift out of step with a layout change.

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

Schema 19 appends every setting this release adds, as one block:
`Schema19Settings` in `CoreLogic.h`, stored as `DeviceConfig::s19`. It holds
networks 3 and 4 and the join order (with the slot last joined), the clock
format and date order, the week start, quiet hours, insistent finish, larger
text, travel quiet, reminders outside a session with their working hours, and
the screen break's own display time. It is one schema rather than one per
feature, because `ConfigStore` migrates a step at a time and every step is a
chance to strand a cube between two of them. If a later batch in this release
needs a field, it is added to this block before that batch merges, never as
schema 20. A schema-18 payload (712 bytes, frozen as `DeviceConfigV18`) is the
new layout's prefix and is read straight in. The 18 -> 19 step replaces the
whole block with `schema19FromSchema18()`: every field as the cube already
behaved, except that *Large names* carries over as larger text and the screen
break keeps the length every reminder had (`lifeSupportShowSeconds`). The
batches that build each behaviour wire the block up. The networks batch (B9)
reads networks 3 and 4, the join order and the slot last joined, and moved the
join order's default - first boot, migration and the fallback for a corrupt
value alike - from by-slot to last-joined-first, since that order is the
behaviour the field was stored for. A cube that joins nothing new keeps by-slot
behaviour in effect: with no slot recorded yet, the order is by slot.
`lastJoinedNetwork` is written only when it changes, so a cube that lives on one
network writes it once. The join loop itself is `networkJoinOrder()`,
`stationStageOver()`, `stationAttemptMs()` and `recoveryAttemptMs()` in
`CoreLogic.h`, with host tests.
`validateSchema19()` runs on every load and save and puts an out-of-range value
back on its default rather than the nearest legal one, since a quiet-hours
start of 25:00 says nothing about which hour was meant. The idle guard's range
(zero for off, otherwise 15-480 minutes) moved into `heldIdleGuardMinutes()`
unchanged; it already admits 15, 30 and 45.

The 18 -> 19 step also moves the screen-and-battery presets' timer levels.
They rose in this release (Longest battery 6 -> 20, Balanced 12 -> 30,
Brighter screen 20 -> 40, Brightest 30 -> 50), with 30 the level the owner's
bench read at a glance across a desk. A named choice is not stored, so a cube
still exactly on one of schema 18's four presets (`POWER_PRESETS_V18`,
`matchPowerPresetV18()`) is moved to the same name; a cube with any figure of
its own, a timer level of 12 included, keeps every figure. Only the timer
level differs between the two lists. `applyTimerDimDefaults()`, which only the
12 -> 13 step calls, still fills 12: the 15 -> 16 step recognises schema 15's
Balanced by that figure, and moves it straight to today's preset.

1.0.1 offers three presets where 1.0.0 had four: *Brighter screen* is gone,
and nothing is migrated for it, because a preset is not stored. A cube on its
figures keeps them and reads Custom. The two old lists stay four long
(`LEGACY_POWER_PRESET_COUNT`), and both migration steps that move a cube by
name go through `legacyPowerPresetValues()`, which maps an old index to the
same name's figures today and Brighter screen to the figures 1.0.0 gave it
(`POWER_BRIGHTER_SCREEN_1_0`). Indexing `POWER_PRESETS` with an old index, as
the steps used to, would move Brighter screen owners to Brightest and read past
the end of the list for Brightest itself. Schema is unchanged at 19.

Schema 20 (1.2) appends one field after the schema-19 block,
`dailyTargetOffMask`: bit *n* set means side *n+1*'s daily target is switched
off on Sides. It is a `uint32_t` so the struct grows - a narrower field would
have fitted in the old tail padding and given schema 19 and 20 the same size,
which is how `ConfigStore` tells layouts apart. A schema-19 payload, frozen as
`DeviceConfigV19`, is the new layout's prefix and is read straight in; the
19 -> 20 step sets the mask to zero, so every target stays counted as before.
`validate()` keeps only the four low bits. The same release takes Restart off
the glass (the menu's last segment became Today) and puts it on Device as
`POST /restart`, which sets a flag the main loop reads through
`Connectivity::restartDue()` 750 ms later, so the page is sent before the
session is closed and the chip restarts.

Schema 21 appends `buddyFlags`, the buddy's switches (`BUDDY_*` in
`CoreLogic.h`), each bit set to turn something of Pip's *off*, so zero - what
`factoryDefaults()` and the 20 -> 21 step leave - is the buddy as designed. Bit 0
is `BUDDY_NO_CAMEOS`, *Buddy cameos* on Appearance unticked; bit 1 is
`BUDDY_SAME_ON_USB`, *When plugged in* on Screen and power set to *Same as on
battery*, which `powerProfileFor()` reads. Both landed inside schema 21 before
it was released, so neither needed a step of its own. A `uint32_t` for
`dailyTargetOffMask`'s reason; a schema-20 payload, frozen as
`DeviceConfigV20`, is the new layout's prefix and is read straight in, and
`validate()` keeps only the known bits.

Deep sleep is on for a new cube (`factoryDefaults()`), now that touch wake has
passed on the owner's board. No migration touches `deepSleepEnabled`: an
upgrading cube keeps what it had stored, which for nearly all is off.

Separately, a new cube's hydration reminder is pre-filled at 30 minutes
(`HYDRATION_FIRST_BOOT_MINUTES`) instead of 60. No migration applies it, and
`LIFE_SUPPORT_DEFAULT_MINUTES` keeps 60 because the schema-11 step fills from
it. B8 re-staggered the named rhythms around it: *Regular* is now 30, 30 and 20
minutes, a new cube's intervals exactly, so it reads Regular; a cube on the old
Regular (30, 60, 20) keeps its figures and reads Custom. The clocks are also
phase-staggered (`LIFE_SUPPORT_STAGGER_MS`) so the three never fall due
together. The defaults, the migration and
the range checks are host-tested in `tests/core_logic/settings_test.cpp`.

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
stored. The idle guard arrives on, because it makes a session do what it
already looked like it should; nothing visible changes until the cube is left
alone. Turn to start arrived on too, and has since been retired: a session now
opens from Start session alone. `turnStartsSession` stays in the layout,
because a stored layout is told apart by its size, and is always written false
so firmware from before the retirement, flashed back, agrees.

History records are versioned separately from the settings schema. Version 5
makes history amendable without rewriting it: four new line kinds - `exclude`,
`restore`, `trim` and `note` - each sealed with the store's CRC like any record,
naming its target by place (`segBack` segments before its own, `offset` bytes
in) and by the target's own CRC (`target`). Timer and session lines are
unchanged from version 4. The parsing, the fold every figure reads through
(`forEachFoldedRecord`), the export's place markers (`{"seg":S,"offset":O}`
between lines wherever the next place cannot be worked out from the last) and
the import that follows them all live in `CoreLogic.h`, and
`tests/history_amendment_test.cpp` drives them against an in-memory segmented
store. Two consequences for anything that writes the store: a line must never
move, so `repair()` pads a damaged line with blank space instead of closing
the gap; and an amendment line must never carry `start`, `end`, `duration`,
`side` or `kind`, so firmware older than version 5 adds nothing for it on a
downgrade (its session list does show each one as a legacy card). Only one
batch per release may bump `HISTORY_RECORD_VERSION`.

Version 3 adds the record's zone (`tz`, minutes east of UTC), the
`extension` mode, the `ended` and `kept` statuses and the `unconfirmed` mark.
Every reader still takes versions 1 and 2, and the CRC covers the new fields
like any other, so an export from this firmware imports cleanly and one from
older firmware still does too. The open-session checkpoint moved to a second
layout for the same reason (it carries the extension flag and the zone); a
first-layout checkpoint left by older firmware is still recovered at boot.

**Battery learning is not a setting.** The drain the cube has learned for
each screen preset, and its discharge-run log (`BatteryLearning` in
`CoreLogic.h`), live in the `pomocube` namespace under their own key,
`battLearn`, beside `taught` and `focusUsed` rather than inside the `config`
blob. They carry their own `BATTERY_LEARNING_VERSION`. A blob of any other
version or size is dropped and relearned, which costs a few charges, and every
field is range-checked on load (`batteryLearningValidate()`). Change the struct's
shape and you bump that version; the settings schema is not involved, and a
settings migration never touches it. `AppController::updateBatteryLearning()`
writes it at a run's two ends and at most every half hour in between.

**The remembered view is not a setting either.** Which view the running
timers and standby open on (`viewMemory*` in `CoreLogic.h`) is one byte under
its own key, `views`, beside `taught`. Its top two bits are
`VIEW_MEMORY_VERSION`; a byte of any other version, or with bits that mean
nothing, loads as the defaults, and an absent key is decided once at boot - Pip
on standby for a cube still in setup, the clock for one set up before the key
existed - and written straight away. `ConfigStore::rememberViews()` writes only
when the byte changes, which is at a swipe or a double tap.

When changing the release version, also update `web/flash/manifest.json` and
`web/flash/index.html`. `python tests/release_metadata_test.py` rejects version
drift.

## Tests and automated releases

One command runs every check below and the host tests, carries on past a
failure so the whole picture arrives at once, and exits non-zero if anything
failed:

```powershell
.\scripts\verify_all.ps1
```

```bash
scripts/verify_all.sh
```

Neither compiles the firmware; that still needs Arduino CLI with the core,
libraries and FQBN pinned in `.github/workflows/verify.yml` (see [Arduino IDE
requirements](#arduino-ide-requirements)).

Design-layer checks, all pure Python and run in CI alongside the firmware build:

- `python scripts/check_layout.py` measures every string the round display draws
  against the real generated font metrics and the chord available at its row,
  holds the ring and digit gaps, and does both in each text size.
- `python tests/glass_render_test.py` draws every screen through the real
  `AppController.cpp` on the host, in both text sizes, and fails on clipping,
  touching lines or a cut value. It needs `g++` or `clang++` (or `CXX`).
- `python scripts/check_theme.py` requires both appearances to be complete -
  every CSS token valued on both grounds or explicitly exempt - measures every
  text role on every ground in both appearances (4.5:1 body, 3:1 large), rejects any rule that hardcodes its text
  colour on a ground that moves, and checks the device and browser values for a
  shared token still describe one colour.
- `python scripts/check_tokens.py` fails any margin, padding, gap or font size
  in the device stylesheet or the installer that is not a step of the scale in
  `docs/DESIGN.md` 1a, so a value one step off cannot slip in unnoticed.
  clamp() display type, `em` sizes and fractions of the live face are exempt.
- `python scripts/check_partitions.py` checks that `partitions.csv` is well
  formed and that its app slots equal the Huge APP limit builds are checked
  against. After a build, `--bin build/ESP32_S3_Pomodoro.ino.bin` also fails if
  the image passes 85% of its slot, and `--boards <boards.txt>` reads the limit
  from the installed core rather than the script's copy.
- `python scripts/verify_gfxfont.py <header> ""` confirms a generated font
  header's glyph sizes add up to its bitmap array; pass characters instead of
  `""` to render them as ASCII art.

Hardware-independent timer, orientation, calibration, migration, and
`millis()` rollover logic lives in `ESP32_S3_Pomodoro/CoreLogic.h`, and so does
the history amendment logic (record version 5); see *Source layout* for the
topic headers it is split across. Compile-time assertions run with every
Arduino build. `tests/run-tests.ps1` builds and runs both host suites: the core
tests, `tests/core_logic_test.cpp` with one file per topic header in
`tests/core_logic/` (`<topic>_test.cpp`, each a `test<Topic>()` that `main()`
calls), and `tests/history_amendment_test.cpp`; CI runs the
second under the address and undefined-behaviour sanitisers. On a computer with
`g++` or `clang++`, run:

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

`web-flasher.yml` publishes when a `v*` release tag is pushed, or when it is run
by hand from the Actions tab. It used to publish on every push to `main`, which
put each merged batch of a release in front of owners before the release was
finished, under the previous version number.
It runs `release_metadata_test.py` before the build rather than after:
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

The page walks the owner through every window ESP Web Tools shows - its menu,
**Erase device**, **Confirm Installation**, the progress and **Installation
complete!** - with a drawn figure of each (DESIGN.md 21a). With no Improv the
dialog asks about erasing on every install, update or not, so the page tells
an updating owner to leave the box unticked at the moment they meet it. The
figures copy the wording of esp-web-tools 10.4.0, the pinned version: moving
the pin means opening each window against the new version and redrawing any
that changed. `release_metadata_test.py` checks that the version drawn in
**Confirm Installation** is the release's.

For a local release build, use the Arduino CLI bundled with Arduino IDE:

```powershell
.\scripts\build-release.ps1 -ArduinoCli "C:\path\to\arduino-cli.exe"
```

It drops the four installer parts into `web/flash/firmware/` for a local test of
the installer page. The `.ino` sketch and Arduino IDE remain the
source workflow; PlatformIO is not introduced.

### README screenshots

`docs/images/` is rebuilt from the real pages, not edited by hand, with
`scripts/capture_screenshots.py` (Python Playwright, at device scale factor 2).
Run it before each release, after any change to the web app's look.

```bash
pip install playwright
python scripts/capture_screenshots.py --cube http://pomocube.local --pin 123456
```

- **The installer** (`installer.png`) is captured from `web/flash/` through a
  local server, so it needs no cube. Run with no arguments, the script does only
  this one.
- **The web app** (`web-dashboard.png`, `web-dashboard-phone.png`,
  `web-history.png`, `web-help-gestures.png`, `web-help-screens.png`) comes from
  a real cube: there is no host build of the `Connectivity*.cpp` pages. The script signs in
  with the PIN (or `POMO_PIN`), captures, and signs out again. Prepare the cube
  first - the example side names *Writing*, *Email*, *Reading* and *Admin*, a
  week or so of history, and a work timer running so the live panel shows.
- **The setup wizard** (`web-setup.png`) is only served before setup is
  finished, so it needs `--setup` and a cube freshly installed with **Erase
  device** ticked. On a set-up cube it is skipped with a note.
- **The glass** (`docs/images/glass/*.png`, and `session-strip.png` at the top
  of the README) is drawn on the host by `scripts/render_glass_screens.py`,
  through the same harness as `tests/glass_render_test.py`, so it needs only a
  C++ compiler and Pillow. Each frame is cut to the panel's circle and given a
  bezel. Rerun it after any change to a screen's layout or copy; a test case
  that is renamed makes it fail rather than leave an old picture behind.

```bash
python scripts/render_glass_screens.py
```
- `--only dashboard,history` limits a run to some of the images. The script
  uses the Chromium it finds (or `CHROMIUM`), honours `HTTPS_PROXY` for the
  installer's CDN script, and always reaches the cube directly.

### The marks' art

`ESP32_S3_Pomodoro/MarkArt.h` is generated, like the font headers, and never
edited by hand. `scripts/markart.py` draws every mark in code, renders it at
112 px against the ink ground (eight-times supersampled, then box-filtered),
lets each mark choose 15 colours by k-means, then cuts all of their choices
down to one shared pool - 32 colours for the crystals, 15 for the cairns,
merged by Ward's criterion in Lab - from which each mark takes its 16-entry
RGB565 palette with index 0 fixed to ink. It then applies a light ordered
dither and run-length packs each row. The pool exists because the glass's
indexed canvas never gives a colour slot back (DESIGN.md §10). It also writes the same
drawings as SVG to `docs/images/marks/` and a review sheet,
`docs/images/marks/sheet.png`: each mark large, and below it the glass bitmap
decoded from the packed runs and enlarged, so what is reviewed is what ships.

```bash
pip install numpy pillow
python scripts/markart.py
python scripts/verify_markart.py
```

Only whoever changes the art needs numpy and Pillow. `verify_markart.py` uses
the standard library and runs in CI: every mark must decode to exactly
112 x 112 with no run crossing a row, keep index 0 as ink, stay inside the fit
circle, and carry the names `CoreLogic.h` gives the ladders; across all of
them the palettes may use no more than `MARK_COLOUR_POOL` colours. The host tests
decode every mark with `MarkRunReader`, the decoder the glass uses.

The web's copy of the SVGs is `ESP32_S3_Pomodoro/MarkSprite.h`, also generated
and never edited by hand. `scripts/marksprite.py` (standard library only;
`markart.py` runs it after writing the SVGs) stacks the fifteen files into one
SVG, names each mark's square with a `<view>`, gzips it at level 9 with no
timestamp so the same drawings always make the same bytes, and writes the bytes
with their FNV-1a key. About 259 KB of SVG becomes about 45 KB of flash.
`/marks.svg?v=KEY` sends those bytes as they are with `Content-Encoding: gzip`,
immutable, and a page shows one mark as `<img src="/marks.svg?v=KEY#halite">`.
`verify_markart.py` inflates the header and fails unless it is exactly the
sprite the committed SVGs make, with the right key, ids and size, so an SVG
changed without regenerating the sprite fails CI.

```bash
python scripts/marksprite.py   # after an SVG changed without markart.py
```

### The life-support icons' art

`ESP32_S3_Pomodoro/LifeArt.h` is generated the same way and never edited by
hand. `scripts/lifeart.py` draws the four reminder icons in code with
`markart.py`'s renderer, at 64 px, as shade maps rather than pictures: each
pixel is 0 (not painted), one of `LIFE_ART_LEVELS` shades, or a light or dark
half-covered edge. The glass colours them through `lifeArtColour()` in
`CoreLogic.h` from the reminder's ground and the pulse's current tone, so the
art needs no palette of its own and follows the owner's colour for the manual
reminder. `lifeart.py` reads the level and edge indices from `CoreLogic.h`, so
the two cannot disagree. The same scenes go into the header as SVG templates
for the web, written with real circles, ellipses and arcs rather than sampled
polygons, because they are inlined into pages rather than served cached; every
colour is a level token (`~0` to `~8`, `~g` for the ground) and every id
starts with `@`, which `Connectivity::appendLifeArt()` fills in. It also writes
a review sheet, `docs/images/life-art-sheet.png`: each icon decoded from its
runs, on ink and at the top of its pulse.

```bash
python scripts/lifeart.py
python scripts/verify_markart.py
```

`verify_markart.py` checks `LifeArt.h` too: every icon decodes to exactly
64 x 64, uses only the indices `lifeArtColour()` knows, leaves its outermost
pixels bare, reaches its top shade, comes in `LifeSupportKind` order, and its
template holds only tokens `appendLifeArt()` fills and refers only to ids it
defines. The host tests decode the icons with `MarkRunReader`, check the ramp
climbs for every ground an owner can pick, and measure the lit half against
every tone of the pulse.

### The marks ledger

`/marks` on the history partition holds what trimmed segments contributed to
the marks, the best streak, and the newest segment folded in
(`throughSegment`). One text line, version-tagged, with an FNV-1a check;
anything that fails it reads as no ledger. `rotateAndTrim()` writes it, through
a temporary file and a rename, before deleting each segment, and the summary
scan skips every segment at or below `throughSegment`, so a power cut between
the write and the delete cannot count a segment twice. `clear()` removes it.
No settings migration is involved.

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

### HTTPS for the webhook: measured, not shipped (A04)

The webhook stays `http://`. An owner whose service is `https://` runs the small
relay in the user guide ("Sending to an https:// address"). The decision was
taken by measuring as much as can be measured without a board.

The spike changed `webhookTask()` to post through `NetworkClientSecure` when
the address starts `https://`. It verified the server against the Mozilla root
bundle already compiled into the core (`_binary_x509_crt_bundle_start`, from
`libmbedtls.a`), never with `setInsecure()`. It raised the task's stack from
6144 to 8192 bytes and let `validate()` and `/automation` accept `https://`. It
also logged `ESP.getMaxAllocHeap()` before the post and with the connection
open.

| What | Figure | How it was found |
| --- | --- | --- |
| Flash | +71,712 B (1,722,734 to 1,794,446; 57% of the slot) | Compiled, core 3.3.11, CI's FQBN |
| Static RAM | +0 B | Compiled |
| The root bundle itself | 68,983 B (`x509_crt_bundle_length`) | `nm` on the core's `libmbedtls.a` |
| Heap per connection | about 40 to 45 KB, of which two contiguous blocks of about 16.7 KB | Worked out from the core's sdkconfig: `MBEDTLS_SSL_MAX_CONTENT_LEN=16384` for both directions (no asymmetric lengths, no variable buffers), `MBEDTLS_INTERNAL_MEM_ALLOC`, `MBEDTLS_SSL_KEEP_PEER_CERTIFICATE`. Not measured |

Flash is no obstacle. The heap is the problem. The cube has no PSRAM in use,
and a post runs on its own task while the loop may be streaming Help, which
alone reserves a 27 KB body and holds its tail beside it, or Settings. Two 16.7
KB blocks taken out of the same internal heap at that moment are what
`check_web_shell.py` exists to stop: a page that cannot get its block arrives
as a bare footer, with nothing in the log. The bench plan has never recorded
the largest free block with Wi-Fi up (M2) or after `/help` (M3). Without those
figures there is no margin to show that TLS fits, so the relay is what ships.

To reopen the decision, rebuild the spike as described above and run bench
step 3.9a. It is worth building only if the smallest "with the connection
open" figure stays above the largest page body, about 30 KB, while Help and
Settings load and a post is in flight. Reducing
`MBEDTLS_SSL_MAX_CONTENT_LEN` needs a custom core build, which this project
does not ask of an owner.
