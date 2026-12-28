# Pomocube hardware test plan (firmware 0.13.0)

One ordered checklist for a single Waveshare ESP32-S3-Touch-LCD-1.28, to work
through after flashing 0.13.0. It gathers everything the second user-journey
review (batches A to J) left for a board and the old README's
"Hardware-dependent checks still required", with the duplicates merged. Nothing in it has been run on a board yet.

The order is by risk. Part 1 is the owner's data, part 2 is anything that
could lock the owner out, part 3 is timing, power and the network, part 4 is
the look of the glass. Stop at the first failure in parts 1 and 2 and report
it before going on; failures in parts 3 and 4 can be noted and passed over.

Each step says what to do, what should happen (quoting the firmware's own copy
where there is one, in quotation marks or as a log line), and what to note if
it does not. The results template at the end is the thing to paste back into a
session.

## What is and is not verified about the board

Taken from Waveshare's wiki for the board
(<https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28>) and its schematic
(<https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.28/ESP32-S3-Touch-LCD-1.28-Sch.pdf>,
"Rev3" in the title block; the `_Rev3.pdf` beside it draws the same circuit),
as cited in [DEVELOPMENT.md](DEVELOPMENT.md) and [HARDWARE_NOTES.md](HARDWARE_NOTES.md):

- The USB-C port goes through a CH343P USB-to-UART bridge to UART0
  (GPIO43/44), "for firmware flashing and log printing". The schematic wires
  the connector's data lines to the CH343P only: the native USB pins (GPIO19,
  GPIO20) are not connected, so the USB Mode setting has no effect. The serial
  log in this plan is read on the CH343 port, at 115200 baud.
- No 32.768 kHz crystal: only the 40 MHz one is fitted, and the chip's
  `XTAL_32K` pins are brought out to the GPIO header as GPIO15 and GPIO16.
- No power switch: the only keys are BOOT and RESET. "Remove power" means
  unplug USB *and* the cell.
- No buzzer or vibration motor: the two MOSFET footprints Waveshare offers for
  one (gates on GPIO4 and GPIO5) are marked not fitted.
- The cell is on GPIO1 through a 200k/100k divider, on an MX1.25 connector "for
  3.7V Lithium battery". The charger is an ETA6098 (the wiki's text says
  ETA6096; the schematic is followed here), set to 1 A by a 160 kΩ resistor
  per the schematic's own table. Its STAT pin is not connected, so there is no
  charge-status line. There is no protection IC on the board: any
  over-discharge cut-off is in the cell's own pack. With USB plugged in, the
  cube runs from USB through a diode and a MOSFET takes the cell off the load.
- CST816S touch, with INT on GPIO5, an RTC-capable pin.

Not verified against Waveshare's documentation, and marked *unverified* where
the plan relies on them:

- The port names the computer shows for the CH343 (`USB-Enhanced-SERIAL
  CH343`, `USB Serial Device`, `/dev/cu.usbmodem…`, `/dev/cu.wchusbserial…`).
  Waveshare says only "Select COM Port"; the schematic names only the chip.
- Cell capacity, any protection cut-off (it depends on the cell, if it has a
  protection circuit at all), the charger's termination voltage, and ADC
  attenuation. The 3.45 V critical line and the 60 s hold rest on generic
  single-cell lithium behaviour.
- Which board revision a given unit is. Waveshare also sells an
  `ESP32-S3-Touch-LCD-1.28-B` (SKU 26959), and neither schematic says which
  SKU it draws.
- The CST816S's own gesture and long-press behaviour (its configuration
  registers are documented only in a datasheet this project has not read).

## Before you start

1. **Have a serial console.** Arduino IDE Serial Monitor (or any terminal) at
   115200 baud on the CH343 port, with **Show timestamp** ticked: several steps
   are timed from the log. If the monitor stays silent, see
   "Reaching the serial console" in [DEVELOPMENT.md](DEVELOPMENT.md) before concluding anything.
2. **Export everything from the cube as it is now.** In the web app, History:
   a JSON export (the one that can be imported again) and a full CSV. Keep both
   files until part 1 has passed. This is the safety net for step 1.
3. **Note what the cube holds now.** From History and the dashboard: the record
   count or storage percentage, today's and this week's focus figures, and the
   oldest date shown. From Device: the browsers you are signed in on and
   whether the focus link (extension) works. You compare against these after
   the update.
4. **Get 0.13.0.** Built from `main` (see `RELEASE_NOTES.md`), with the FQBN
   and flags in
   `.github/workflows/verify.yml`, or its release files.
5. **Useful to have:** a phone and a laptop on the same network as the cube; a
   second Wi-Fi network you can switch off (a phone hotspot will do); `curl`; a
   small HTTP listener for the webhook (anything that prints the requests it
   receives); a multimeter; and for the battery steps, a bench supply that can
   be set between 3.3 and 4.2 V.

---

## Part 1. Data safety

### 1.1 The update keeps settings and history

*Do.* Flash 0.13.0 over the existing firmware with **Erase device unticked**
in the browser installer, or with esptool writing only the app image
(`PomoCube-esp32s3-app.bin` at 0x10000). Watch the serial log through the
first boot.

*Expect.* The installer page promises that "your sides, Wi-Fi, PIN and history
stay where they are". The log shows `[boot] Pomocube v0.13.0 (config schema
17)` and `[config] migrated schema 14 -> 17` on a cube that was on 0.10.0, or
`15 -> 17` on one that was on 0.11.0. A cube already on 0.12.0 is on schema
17 and shows no migration line.
No `[config] unsupported schema … starting first-time setup`, no `[history]
LittleFS mount failed`, no `[boot] history storage unavailable`. The cube
comes up on its own Wi-Fi without the setup network. History, the dashboard
figures, the sides and their colours match what you noted in "Before you
start". A browser that was signed in is still signed in (the session table
moves from layout 1 to layout 2 and is carried over because setup is
complete). Settings shows a timer level of full if "keep bright" had been on
(migration 15 carries it over that way). Side 1 is apricot if it was still
mint, and any other colour is unchanged (migration 17). Sessions recorded
before the update still appear in History and the exports: 0.13.0 writes
history records in format 4 and reads formats 1 to 3 as before.

*If not.* Stop. Do not erase. Note the boot log in full, which of the above
is missing, and the installer you used and whether Erase was ticked. Keep the
JSON export from before: it is the way back (History, "Move your history to a
new cube", on an empty cube).

*Note:* a cube on 0.9.0 or earlier loses its history once on this update by
design (the partition moved; DEVELOPMENT.md, "Moving to this layout erases
history once"). That is not a failure; import the JSON export afterwards.

### 1.1a Schema 18 to 19 keeps settings and history

*Do.* Start from a cube on 0.15.0 (config schema 18) that has been in use: at
least a week of history, a renamed side with its own colour, a second network
saved, **Large names** on, **Show each reminder for** set to something other
than 10 seconds, and the idle guard on a value other than 90 minutes. Export
the JSON history first. Flash this build over it with **Erase device unticked**,
as in 1.1, and watch the serial log through the first boot. Then restart the
cube once more.

*Expect.* The first boot logs `(config schema 19)` and `[config] migrated
schema 18 -> 19`; the second boot logs no migration line. No `unsupported
schema … starting first-time setup`. The cube joins its saved network without
the setup network, a signed-in browser stays signed in, and the PIN is
unchanged. History, the dashboard figures, the sides and their colours, the
second network, Large names, the reminder length, the reminder intervals
(hydration included) and the idle guard all read as before. The clock still
draws 24-hour, and nothing new appears on the glass or in Settings: schema 19
only stores its fields. A JSON export afterwards matches the one taken before,
session for session.

*If not.* Stop. Do not erase. Keep the full boot log and the export, and note
which item changed. A configuration that came back on factory defaults means
the stored 712-byte layout was not recognised.

### 1.2 A power cut mid-session is recovered

*Do.* Start a session and let a timer run for at least three minutes. Remove
all power (USB out and the cell unplugged), wait ten seconds, restore it.

*Expect.* The log shows `[history] recovered an open session id=… tracked=… s`
with a tracked figure within a minute of what ran (the checkpoint can only
vouch for the last whole minute). History shows the timer and the session,
the session marked `interrupted`. If the cut landed in the middle of a write,
`[history] N damaged line(s), rewriting` may appear once and History still
reads; that is the repair working.

*If not.* Note the boot log, what History shows for that session, and the
tracked figure against the time you saw on the glass. A recovery that writes
the timer twice (two identical rows) is the item 21 check failing.

### 1.3 A cut straight after a session ends is not recorded twice

*Do.* Start a session, let a timer establish, end the session from the menu
("Tap twice to end", then "Tap again to end"), and remove power within a
second or two. Restore it.

*Expect.* One copy of the session in History. The log may say `[history]
checkpoint's session is already recorded; cleared` or `[history] checkpoint's
timer is already recorded; not written again`; either means the duplicate
guard worked. If the cut was too slow to catch it, neither line appears and
there is still one copy.

*If not.* Note the duplicate rows (start times and durations) and the boot log.

### 1.4 Exports read correctly

*Do.* Export the full CSV, `/export-work.csv` and `/export-summary.csv`, and
open each in Excel (and, if you use one, the other spreadsheet you bill from).
Then start a JSON export and pull the network (switch the laptop's Wi-Fi off)
part way through; reconnect and look at the delete form on History.

*Expect.* Names with accents read correctly in Excel (the UTF-8 BOM), the
`utc_offset` and `end_utc_offset` columns match your zone, the duration
columns sum, and the summary has one row per local day, side and name - none
repeated, including the day of the session 1.2 recovered. The summary
downloads rather than showing "The cube is short of memory for the daily
summary just now" (it holds a few kilobytes while it runs; if the message
appears, note the Memory card on Device). After the interrupted
export, the delete form's count of records "added since your last export" is
unchanged: an export only marks when the browser was still there at the end.

*If not.* Note which file, which column, and a sample row. For the interrupted
export, note the count before and after.

### 1.5 History scan time on a large store (measurement M1)

*Do.* Return to standby and read the log line `[history] standby figures:
summary scan N ms, storage P%`. Do it on the store as it is now. Then, if you
can, fill the store near its trim target: the quick way is an import of a
large JSON export into an empty cube (History, "Move your history to a new
cube"; the cube must be empty, so export first). Return to standby again and
read the line once more. Also open the dashboard and note whether it feels
slow.

*Expect.* A figure for each store size. Item 14's daily index is only worth
building if the figure on a near-full store is more than a frame or two.

*If not.* If no store large enough can be made, record the figure with its
storage percentage anyway; that is still useful. If the line never appears,
note it.

### 1.6 The menu's storage line after a trim

*Only if 1.5 filled the store far enough to trim.* The log says `[history]
trimmed segment N to make room`.

*Do.* Open the menu and turn to **Storage**.

*Expect.* A reading like "84% full, from 3 Mar", where the date is the oldest
record still held, and the line fits the row.

*If not.* Note what it says and the oldest date History shows.

---

## Part 2. Lock-out risks

### 2.1 The PIN back-off

*Do.* In a private browser window, open the cube's sign-in page and enter a
wrong PIN four times, then the right PIN straight away, then the right PIN
again after the wait has passed.

*Expect.* The first three: "That PIN did not match. Try again." The fourth:
"That PIN did not match. After several wrong PINs the cube waits before it
checks another. Try again in 2 seconds." Each further wrong PIN doubles the
wait, to five minutes at most. During a wait, even the right PIN is not
checked and the page repeats the wait. After it, the right PIN signs in. The
log says `[security] wrong PIN (N in a row)` for each.

*If not.* Note the wait the page gave after each attempt, and whether the
right PIN was ever refused after the wait had passed. A wait longer than five
minutes, or a right PIN refused once the wait is over, is a lock-out bug.

### 2.2 The menu closes on its own

*Do.* Long-press the glass to open the menu, turn to **Device PIN**, then leave
the cube alone.

*Expect.* The PIN shows as soon as the entry is reached, with no tap. After
60 s untouched the menu closes back to the screen it was opened from.

*If not.* Note the times you saw, and which screen it returned to.

### 2.3 Offline mode on, off, and across a restart

*Do.* Menu, **Wi-Fi status**. Tap once, then once more. Confirm the web app is
unreachable. Restart the cube (menu, **Restart**, two taps). Then menu,
**Wi-Fi status**, one tap.

*Expect.* The hint reads "Tap twice: offline", then "Tap again: offline";
after the second tap the detail line reads "Radio off" and the log says
`[network] offline mode: radio off`. It stays off after the restart. One tap
brings it back: `[network] offline mode off: reconnecting`, and the web app
answers again within about thirty seconds.

*If not.* Note the step at which it stuck. A cube that will not bring its
radio back from the menu is reachable only by reflashing with Erase ticked,
which loses data: report this before going on.

### 2.4 The setup network as a way back

*Do.* With the cube on your network, switch the access point off (or move the
cube out of range). Watch the log and the menu's **Wi-Fi status** for ten
minutes. Then join `POMO-CUBE-XXXX` from a phone (XXXX from the last two bytes
of the cube's MAC) and leave the phone on it.

*Expect.* The setup network appears while the cube is looking for the lost
one. With nobody joined, after ten minutes the log says `[network] recovery
window over: radio off, retrying every 15 min` and Wi-Fi status reads
"Retrying every 15m" with the MAC. With the phone joined, the window does not
close. Tapping Wi-Fi status during back-off says "Tap to try now", then
"Trying now". Switching the access point back on brings `[network] home
network back`.

*If not.* Note how long the setup network stayed up, and whether a phone that
has joined it once auto-joins again during the outage and holds the window
open indefinitely (the review's open question). Note whether the phone was
dropped when the cube's station changed channel.

### 2.5 Network changes from Device are tried first

*Do.* On Device, Wi-Fi: save a network you can reach with a wrong password.
Then save it with the right one. Keep the "Trying" page open throughout.

*Expect.* With the wrong password, the cube returns to the old network and
Device names the refusal above the form. With the right one, it stays on the
new network. The "Trying" page survives the cube stepping away and gives a
verdict. The log shows `[network] trying … as network N before saving it` and
`[network] change trial of … -> …`.

*If not.* Note which network the cube ended on, what the page showed, and the
log lines.

### 2.6 New PIN only, and the signed-in browsers

*Do.* Sign in on a phone and a laptop. On Device, **Signed-in browsers**:
check both are listed with sensible labels, and revoke the phone from the
laptop. Then **New PIN only**, typing NEW PIN.

*Expect.* The phone is signed out on its next request; the laptop stays. After
the new PIN, the setup password and both tokens are unchanged: the focus
extension keeps working without being given anything new, and a `/control`
call with the old control token still works.

*If not.* Note which browser kept or lost access and what the extension shows.

### 2.7 Touch wake from deep sleep (only if you will turn deep sleep on)

Automatic deep sleep is off by default because GPIO5 touch wake is unverified
on this board. Skip this step unless you mean to turn it on.

*Do.* With USB connected and the serial console open, use menu, **Sleep
now**. Touch the glass to wake it. Repeat twenty times, at different points
on the glass.

*Expect.* Every touch wakes the cube. If the touch line is stuck the log says
`[power] touch INT stuck low; refusing deep sleep` and the cube stays in dim
standby instead.

*If not.* Note how many of twenty woke it. If it does not wake, remove power
to recover, and leave automatic deep sleep off.

---

## Part 3. Timing, power and the network

### 3.1 Time from a time server, and the zone offline

*Do.* Boot with the network up. Then restart the cube with the network off,
set the clock from a browser, and open the web app from a second browser whose
clock is five minutes out.

*Expect.* With the network, `[time] clock set by a time server` (this is the
SNTP callback batch C added after `configTzTime()`), and pages stop offering
the browser's clock. Offline, after a browser sets it, `[time] clock set from a
browser; NTP will correct it when reachable` ("corrected" for the second
browser) and the standby clock shows
local time; the second browser corrects it. When a clock arrives or steps
mid-session, `[time] clock arrived: open starts brought into line` (or "stepped").

*If not.* If the time-server line never appears, pages keep offering the
browser's clock: harmless, but note it. Note whether the clock survived the
soft restart, and how far it had drifted after a day without a time server
(the board has no 32 kHz crystal, so time kept through deep sleep runs on the
chip's internal RC oscillator).

### 3.1a Cairo, Jerusalem and Santiago

These three zones change their clocks at hours past 24 (Jerusalem's rule is
"the fourth Thursday of March plus 26 hours"). Espressif's newlib source reads
that hour with no range check, and the host tests model it, but which newlib
core 3.3.11's toolchain was built from is not stated anywhere, so check it on
the cube.

*Do.* On Settings, choose **UTC+2 · Jerusalem (IST/IDT)** and save; read the
standby clock against a phone set to Jerusalem time. Repeat with **UTC+2 ·
Cairo (EET/EEST)** and **UTC-4 · Santiago (summer UTC-3)**. Put your own zone
back afterwards.

*Expect.* The standby clock reads each place's local time now: UTC+2 for
Jerusalem and Cairo in winter, UTC-3 for Santiago in its summer. A zone newlib
refused would read UTC.

*Optional, for the change itself.* With offline mode on and the cube
restarted, set a laptop's clock to 26 March 2026, 23:58 UTC, open a page from
it, accept its clock, and with Jerusalem chosen watch the standby clock go
from 01:59 to 03:00 at 00:00 UTC. Then set the laptop's clock right again.

*If not.* Note the zone, what the cube read, and what the phone read.

### 3.2 The name

*Do.* Read the boot log for the cube's names, then open `http://pomocube.local/`
from a laptop, a phone (Android and iPhone if you have them), and the
extension.

*Expect.* `[network] this cube is POMO-CUBE-XXXX / pomocube.local (MAC …)` and
`[network] dashboard http://pomocube.local/`. That address opens the web app
on every device that resolves `.local` names; the setup network carries the
board's own four characters.

*If not.* Note which device failed to resolve the name.

### 3.3 The second network and the settled retry

*Do.* Save a second network (a phone hotspot). Switch the first off. Later,
while the cube is in back-off (2.4), pick it up, carry it across the room and
set it down.

*Expect.* The cube joins the second network within about thirty seconds. In
back-off, after setting it down: `[network] set down after moving: retrying
now`.

*If not.* Note the time to join and the log around it.

### 3.4 The webhook

*Do.* Point Device > Automation at your listener. Change phase (start, pause,
resume, end). Stop the listener, change phase, start it again. Restart the
cube mid-session. Leave a timer untouched until "Still on?" asks.

*Expect.* One POST per phase change, and an unreachable address costs the glass
nothing (no stutter in the timer). After the outage, the current phase arrives
within 30 seconds of the listener coming back. After the restart, the phase is
posted once Wi-Fi is up. "Still on?" posts `asking`. Device > Automation shows
the last attempt, how long ago, and its result; **Send now** posts at once.
The log shows `[webhook] … -> status` for each.

*If not.* Note the listener's timestamps against the phase changes.

### 3.5 Remote control refusals

*Do.* With the control token from Device, send
`curl -X POST -d action=pause -d token=… http://pomocube.local/control`
(and `resume`, `end`) in each of these states: the menu open; "Still on?" on
the glass; the cube moving in your hand; a timer dimmed while paused, then
resume.

*Expect.* `202` only when the glass will carry it out. Otherwise `409` with a
`reason` and the message, for example `menu-open` with "The cube's menu is
open. Close it on the cube, then try again.", `asking` with "The cube is
asking a question on the glass. Answer it there.", and `moving` with "The cube
is moving. Set it down to carry on." Resume of a dimmed paused timer is
accepted and wakes it.

*If not.* Note the state, the verb, and the reply.

### 3.6 The focus extension when the cube goes away

*Do.* With a session open and the extension's lock on, unplug the cube (USB
out and the cell unplugged).

*Expect.* On the first failed poll, a "Cube unreachable" notice saying whether
the lock is off or holding; the badge reads OFF. With no session open,
unplugging raises no notice.

*If not.* Note what the extension showed and how long it took.

### 3.7 Turn to start, knocks and lifts

*Do.* From standby, turn the cube to each wall in turn. Knock the desk beside
it. Turn to the break side and back. Tip onto another side and lift straight
back, then set it down.

*Expect.* One session per deliberate turn (`[session] turned to side N from
standby`); a knock starts nothing; the break side starts nothing. The tip and
lift logs `[session] turn-started timer discarded: closing the empty session`
and setting it down starts nothing.

*If not.* Note which movement started what. If knocks start sessions, raise
*Hold still this long* under the desk settings and note the value that works.

### 3.8 "Still on?", Keep and overtime

*Do.* Let a timer run untouched until "Still on?" asks; answer End once and
Yes once. Let a Pomodoro finish and stay in overtime; press Keep as soon as it
appears, and again deliberately a few seconds later.

*Expect.* "Still on?" shows "Last seen HH:MM" (or "End keeps H:MM:SS" without a
clock). End keeps time only up to the last sighting; Yes keeps everything. A
Keep in the first second after the pill changes job is ignored; a deliberate
Keep after that is not swallowed.

*If not.* Note the times on the glass and in History, and whether a deliberate
Keep was lost.

### 3.9 Heap with Wi-Fi up, and while serving `/help` (measurements M2, M3)

*Do.* Open Device and read the **Memory** card ("N KB block", "N KB free in
total"). Then load `/help` on a phone and on a desktop browser, and Settings
on both, and read Device again straight after each. Repeat on a cube that has
been running for a day.

*Expect.* Every page arrives complete, ending in its footer. The memory card
gives the largest block and the total with Wi-Fi up. There is no firmware
readout taken *during* a page; the block figure just after `/help` and whether
`/help` arrived whole are the measurement. For item 16, a TLS handshake wants
roughly 40 to 50 KB on the webhook task while pages stream (the review's
estimate, not measured), so the block figure with Wi-Fi up is the number that
decides it.

*If not.* A page that arrives as a bare footer timestamp, or cut short, is the
known silent failure: note which page, which browser, and the memory card just
before and after.

### 3.10 80 MHz idle and a day associated

*Do.* Leave the cube untouched until the log says `[power] cpu 160 -> 80 MHz`.
Then watch the timer, touch the glass, and load Settings and `/help`. Leave the
cube associated with modem sleep on for a day.

*Expect.* The timer still ticks once a second, the backlight does not flicker,
the first tap is not noticeably slower, and both pages arrive complete. After
a day it is still reachable, or it reconnects on its own.

*If not.* Note what you saw and, for the day, when it dropped and whether it
came back.

### 3.10a A hidden dashboard tab (measurement M6)

*Do.* Power the cube from the cell with a multimeter in series (or from a USB
power meter with the cell removed, so nothing is charging). Start a long
Pomodoro, wait for `[power] cpu 160 -> 80 MHz`, and read the average current
over two minutes with **no** browser tab open on the cube. Then open the
dashboard in a desktop browser, switch to another tab in the same window, wait
for the `[power]` line again, and read two minutes more. Repeat with the
dashboard tab visible, for comparison. Last, switch back to the hidden tab.

*Expect.* With the tab hidden the log falls back to 80 MHz within about twelve
seconds of switching away and stays there, and the current matches the no-tab
reading to within the meter's noise. With the tab visible it stays at 160 MHz
and draws more. On switching back, the face is dimmed and says "Catching up
with the cube." for no more than a moment, then shows the cube's own figure -
not the one it held when it was hidden.

*If not.* Note the three currents, whether the `[power]` line came back while
hidden, and the browser and version: a browser that reports a background tab
as visible keeps polling, which is a browser finding, not a firmware one.

### 3.11 The battery critical line and the 60 s hold (measurement M5)

The figures here rest on generic cell behaviour, not on Waveshare's
documentation (*unverified*). When feeding the battery connector from a bench
supply, unplug USB first: with USB in, the schematic's power path runs the cube
from USB, takes the supply off the load, and puts the 1 A charger across it.
The board has no protection IC, so on a real cell, whatever stops the
discharge below the firmware's line is the cell's own protection circuit;
use a protected cell.

*Do, on a bench supply.* Check the gauge at 4.10, 3.85, 3.70 and 3.45 V
against Device's volts reading and a multimeter. Then start a session at
3.60 V, step the supply to 3.40 V, and time from the step to the log line.
Step back above 3.45 V within 30 s once, to see that a brief dip does not
close the session.

*Do, on a real cell.* Run one full discharge with a session open. Note when
the battery line closes it, and the meter reading across the cell at that
moment. Then plug in.

*Expect.* `[battery] N mV: closing the session before the cell gives out`, no
sooner than 60 s after the reading reached 3450 mV (the filter adds its own
lag on top). A dip shorter than that closes nothing. Standby then says
"Session closed: battery" and "Charge to start"; turning the cube starts
nothing; both clear on charge, with `[battery] charge ended at N mV` when
unplugged later. The percentage converges rather than wanders.

*If not.* Note the meter voltage at the close, the time from step to close,
any `[battery] gauge stuck … ms; was … mV, resampling at … mV` lines (and the
reseed figure against the meter), and whether the cube browned out before the
line closed the session. A consistent offset at every bench step points at the
divider's tolerance rather than the ADC.

### 3.12 Charging while plugged in at full

The charging state is inferred from the voltage (`batteryChargeStep()`); the
rule for a full cell rests on generic cell behaviour (*unverified*).

*Do.* Charge the cube until Device reads 100 % and *charging*, then leave it
plugged in for two hours, checking Device every 15 minutes. Then unplug it
and watch Device and the serial log for ten minutes.

*Expect.* *Charging* the whole time it is plugged in. After unplugging,
`[battery] charge ended at N mV` within about five minutes.

*If not.* Note the mV reading at each check, when *charging* dropped while
plugged in, and the mV readings each minute after unplugging. The five-minute
window and the 4100 mV floor in `CoreLogic.h` are what to tune.

---

## Part 4. The glass

### 4.1 Calibration, colour and rotation

*Do.* Mount the board with its USB-C edge towards side 4, as
`USER_GUIDE.md` (Mounting the board) tells owners to. Run the face calibration
in the web app and check the result; look at the glass on all four walls;
check colours against the web app.

*Expect.* The summary reads `1 left`, `2 above`, `3 right`, `4 below`,
`5 base` against the printed inserts. The mirrored calibration screen shows
the same numeral as the browser, turns green when the page says steady, and
nothing is clipped by the bezel. Text is upright on every wall. Colours match
(no red and blue swapped), and touches land where the finger is, including
near the rim.

*If not.* Note the side, the screen, and a photo if you can. If the summary
disagrees with the printed inserts in that mounting, either the USB-C edge is
not the panel's bottom or the IMU's Y axis runs the other way (see
`defaultSideAxis()` in `CoreLogic.h`); record which, so the mounting note and
the standard layout can be corrected together.

### 4.2 The completion face: cycle dots and "Complete" (measurement M4)

*Do.* With long breaks on, finish a Pomodoro and look at the completion face
from your seat, then up close.

*Expect.* The cycle dots sit in the eyebrow's row above "Complete". By the
code, the dots end at row 63 and "Complete" starts at row 68, a 5 px gap.
Filled and outlined dots are told apart at a glance, and the dots do not read
as touching the title. The backlight bell at the finish, its slow breath, and
the flashes after two minutes are visible from a monitor's distance.

*If not.* Note whether the gap looks too tight or too loose and, if you can,
by how much (a close photo helps). Note whether the bell or flashes went
unnoticed.

### 4.3 The new rows and pills

*Do.* Look at: "Still on?" and its "Last seen" line (13 px text); the
completion face with **+5** and **Keep +Nm** side by side; a gentle-start
completion with **+10 minutes**; the break selector with *Long break* owed;
the menu's **Close** pill.

*Expect.* Every line fits inside the round glass. Tapping Close closes the
menu rather than counting as a press on the middle.

*If not.* Note the screen and what was clipped or mis-tapped.

### 4.3a Touch targets (A6)

*Do.* On standby, press just above and just below **Start session**, about a
fingertip's width from its edge. In the menu, press **Close** from below,
towards the ring, and press the hint line above it. On a paused timer, tap
empty space a little above and below **End**. If you can, have someone with a
less steady hand try the same.

*Expect.* The near misses on Start session and Close still press them. The
hint line above Close presses the middle, not Close. On the paused timer,
empty space resumes and only a press close to End ends.

*If not.* Note which press went where. The targets are 68 px (9 mm) on each
axis, the menu's Close about 50 px tall.

### 4.3b Setup and the side colours

*Do.* Run first-time setup on a phone (factory reset first, if you can spare
the cube's data). Look at the welcome animation, the time zone list, the
Pomodoro-or-timer step and the reminder switches. Afterwards open the
dashboard on a default cube.

*Expect.* The animations play and stay inside their frames on a phone. The
zone list offers your offset, including part-hour ones, and preselects it.
Reminders arrive as set on their switches. Side 1 is apricot and the break is
mint, on the glass and in the browser alike.

*If not.* Note the step and what was wrong.

### 4.4 Readable across a desk

*Do.* At arm's length and across the desk, in office light and in daylight,
look at: the standby status mark online (filled dot) and offline (open ring);
a running name with *Large names* on; the timer at each *timer level*, and the
dim level (12/255); the pastel side colours.

*Expect.* Each is readable from where you sit, and the online and offline
marks are told apart.

*If not.* Note which, in which light, and the brightness you had to raise it
to.

### 4.5 Swipes and the rim

*Do.* Many times each: the downward swipe from the top rim (clock glance), the
upward pull from the bottom rim (end session), including a pull that starts at
the very bottom row. Use a firm swipe on a cube resting on the desk.

*Expect.* Each is recognised, the two are not mistaken for each other, and a
firm swipe does not trip the movement test and pause the timer.

*If not.* Note how many of how many were recognised, which was mistaken for
which, and whether the timer went to moving or paused.

### 4.5a The menu over a moving cube, and reminder length

*Do.* Open the menu over a running timer, pick the cube up and set it down on
the same side, then close the menu. Separately, raise each life-support
reminder.

*Expect.* The menu stays while the cube moves, the timer reads paused behind
it, and closing the menu on the same side resumes it. Each reminder stands
about ten seconds, and *Screen break* and *Hydration break* draw on two rows,
uncut, clear of the icon.

*If not.* Note whether the menu closed, whether the timer resumed, and which
reminder was cut or overlapped its icon.

### 4.6 The dashboard updates in place

*Do.* Scroll down the dashboard, then pause a timer on the cube; later, let a
Pomodoro complete.

*Expect.* The top, the strip and the figures update without the page
reloading, and the scroll position is kept.

*If not.* Note whether the page reloaded or jumped.

### 4.7 Week-long impressions

Not pass-or-fail; note them in the template when you have them. A life-support
notice on the real glass (does the ten-second notice read as a flash, is the arrival
welcome). Which way the glass faces on each side, and whether a colleague
could read it (item 19).

---

## Measurements later work depends on

| | What | Where it is read | Needed by |
|---|---|---|---|
| M1 | History scan time, with the storage percentage, on a store as full as can be made | `[history] standby figures: summary scan N ms, storage P%` (1.5) | Item 14's daily index |
| M2 | Largest block and free total with Wi-Fi up | Device, Memory card (3.9) | Item 16's TLS cost |
| M3 | Largest block just after `/help` is served, and whether `/help` arrived whole | Device, Memory card after loading `/help` (3.9) | `/help` headroom, item 16 |
| M4 | The 5 px gap between the cycle dots and "Complete" as seen | Completion face (4.2) | The eyebrow-row layout |
| M5 | Cell voltage at the battery close, and time from 3450 mV to the close | Multimeter and the `[battery] … closing the session` line (3.11) | The 3.45 V line and the 60 s hold |
| M6 | Average current with no tab, a hidden dashboard tab and a visible one | Multimeter or USB power meter and the `[power]` line (3.10a) | A02, and H1's runtime figures |

---

## Results template

Copy this, fill it in, and paste it into a session. "Pass", "Fail" or "Skipped"
for each step, with a line of detail for anything not a pass.

```text
Pomocube hardware test results
Firmware: 0.13.0 (built from: ...)   Previous firmware: ...
Date: ...   Board: Waveshare ESP32-S3-Touch-LCD-1.28   Cell: ... mAh, age ...
Serial port shown as: ...   Browsers/phones used: ...

Part 1. Data safety
1.1 Update keeps data:            ...  (migration line seen: yes/no)
1.2 Power-cut recovery:           ...  (tracked ... s vs ... on the glass)
1.3 No duplicate after end+cut:   ...
1.4 Exports in Excel:             ...  (interrupted export count: before ... after ...)
1.5 Scan time:                    ...
1.6 Storage line after trim:      ...

Part 2. Lock-out risks
2.1 PIN back-off:                 ...  (waits seen: ...)
2.2 Menu 30 s / 60 s:             ...
2.3 Offline on/off/restart:       ...
2.4 Setup network window:         ...  (phone auto-join held it open: yes/no)
2.5 Network change trial:         ...
2.6 New PIN / browsers:           ...
2.7 Touch wake (if tested):       ... of 20

Part 3. Timing, power and network
3.1 Time server / offline clock:  ...  (drift after a day: ...)
3.1a Cairo/Jerusalem/Santiago:    ...  (change watched: yes/no)
3.2 Name:                         ...  (failed on: ...)
3.3 Second network / settled:     ...  (time to join: ... s)
3.4 Webhook:                      ...
3.5 Control refusals:             ...
3.6 Extension notice:             ...
3.7 Turn to start / knocks:       ...  (hold-still value if changed: ...)
3.8 Still on? / Keep:             ...
3.9 Pages complete:               ...
3.10 80 MHz / a day associated:   ...
3.10a Hidden tab current:         ...  (none ... mA, hidden ... mA, visible ... mA)
3.11 Battery close:               ...  (browned out first: yes/no)

Part 4. The glass
4.1 Calibration/colour/rotation:  ...
4.2 Cycle dots and Complete:      ...
4.3 New rows and pills:           ...
4.3a Touch targets:               ...  (mis-taps: ...)
4.3b Setup and side colours:      ...
4.4 Readable across a desk:       ...
4.5 Swipes:                       ...  (down ... of ..., up ... of ..., moved timer: yes/no)
4.6 Dashboard in place:           ...
4.7 Impressions:                  ...

Measurements
M1 scan:          ... ms at ...% storage (and ... ms at ...%)
M2 Wi-Fi up:      ... KB block, ... KB free
M3 after /help:   ... KB block, ... KB free, arrived whole: yes/no
                  (after a day: ... KB block, ... KB free)
M4 dots/Complete: looks right / too tight / too loose: ...
M5 battery:       closed at ... mV (meter ... V), ... s after 3450 mV
                  bench: 4.10 V -> ... V, 3.85 -> ..., 3.70 -> ..., 3.45 -> ...
                  gauge stuck lines: ...

Log lines worth keeping (paste):
...
```
