# Hardware notes

What the Waveshare ESP32-S3-Touch-LCD-1.28 can and cannot do for this
firmware, with the sources each claim rests on. Pins and the battery formula
follow the [official Waveshare board documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.28).

## Power, and what the gauge can honestly say

### Where the current goes

**Every figure in this section is modelled, not measured.** No voltage,
current or runtime has yet been recorded on a board; Part 5 of
[HARDWARE_TEST_PLAN.md](HARDWARE_TEST_PLAN.md) is how they will be.

The model assumes a 1000 mAh cell. *Waveshare names no capacity: the board
takes any single 3.7 V lithium cell on its MX1.25 connector, so the runtime
figures below scale with whichever cell is fitted.* Modelled with a timer
running, a station associated and the backlight at the shipped 60/255, dimming
to Balanced's timer level of 30/255:

| Modelled | before | now | figure from |
| --- | --- | --- | --- |
| SoC, Wi-Fi | ~100 mA | ~39 mA | Espressif: RX listening, then modem sleep without DFS |
| Backlight | ~8 mA | ~4 mA once dimmed | estimated - needs a meter |
| Panel and SPI | ~3 mA | ~3 mA | estimated |
| IMU, 6DOF at 125 Hz | ~0.8 mA | ~0.8 mA | QMI8658 datasheet |
| Touch controller | ~1 mA | ~1 mA | estimated |
| Rails, charger quiescent, divider | ~2.5 mA | ~2.5 mA | estimated |
| **Total** | **~115 mA** | **~50 mA** | |
| **Runtime** at 90% usable, estimated | **~7.8 h** | **~18 h** | |

**How the timer row was re-derived.** The table used to dim to 12/255, for
~2 mA. The backlight's cost is its PWM duty and nothing else (DESIGN.md 15), so
the row is taken as linear in the level from the ~8 mA estimate at 60/255:
8 × 30 / 60 = 4 mA at the new 30/255, where 8 × 12 / 60 = 1.6 mA rounded to the
old 2. That adds ~2 mA to the total, ~48 to ~50 mA, and 900 mAh (90% of
1000 mAh) / 50 mA ≈ 18 hours, against ~19 before. The other presets follow
the same line: Longest battery's 20/255 models at ~2.7 mA and Brighter
screen's 40/255 at ~5.3 mA, each about half an hour either side of Balanced on
this cell - smaller than the model's own uncertainty. The README's "up to
about 18 hours" is this figure, given as a ceiling: it is an estimate, and no
charge has yet been timed on a board.

Dropping the CPU from 240 to 160 MHz is expected to take another 10-15 mA off,
for something in the region of 24 hours - but that figure is the least certain
in the table and is the one most worth putting a meter on.

**The cube now idles at 80 MHz.** Once the radio is dozing, most of what the SoC
still draws is the CPU clock with both cores waiting for an interrupt, and
Espressif's modem-sleep figures for the S3 fall again from 160 to 80 MHz.
Nothing the cube does unattended - one repaint a second, an IMU read every
40 ms, a battery sample - needs more, so it runs at 80 MHz and goes back to
160 MHz while a finger is on the glass and for 8 seconds after, for 12 seconds
after any web request (longer than the dashboard's five-second poll, so a
visible tab holds it; a hidden one stops polling and lets it drop), and whenever the radio is listening continuously: the setup
access point, a scan, or an association. The main loop also yields 10 ms
between passes instead of 2 ms unless a finger is down or the backlight is
fading, which cuts the passes from about four hundred a second to under a
hundred. How much the two save together has not been measured; it belongs on
the meter alongside everything else in the table.

Three things worth knowing about this table. **The radio is nearly all of it**:
every other measure in this firmware together is worth less than putting the
Wi-Fi into modem sleep. **The rows marked estimated are estimates** - they come
from part sizes and typical figures, not from this board, and the runtime
numbers inherit that uncertainty. The protocols that will replace them - four
runtime runs, the current in each state, and what an open dashboard tab costs -
are Part 5 of [HARDWARE_TEST_PLAN.md](HARDWARE_TEST_PLAN.md). And **the largest win is not here at all**:
deep sleep is 6.9 uA against the 13 uA the battery divider itself draws, which
is months of idle standby rather than a day of it - for the chip. The board
draws more: the motion sensor is stopped before deep sleep, but the panel is
left awake with its backlight off (see screen off, below), and its current
has not been measured, so the real standby figure is the meter's to give
(Part 5 of the test plan). Deep sleep is on by default for a new cube now that
touch wake has passed on the author's board (below). Before
it, **screen off** is the first dark: the backlight at zero, which removes the
backlight row from the table, with the radio and CPU unchanged. The GC9A01 is
no longer sent SLPIN there (see Waking the panel), so the panel row stays;
what its sleep would have saved has never been measured.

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

The backlight PWM runs at 5 kHz with 12-bit duty (`BACKLIGHT_DUTY_BITS`),
raised from 8 bits for the boot reveal's dark end. That needs a 20.48 MHz timer
clock against the 80 MHz APB, which allows up to 13 bits at this frequency. The 0-255 levels in settings map onto it end to end, so every
ordinary level lights the glass as it did. Not yet confirmed on the bench: that
the backlight driver follows duties this small cleanly rather than cutting in
at some minimum on-time, which would show as the reveal starting late or with
a small step (`HARDWARE_TEST_PLAN.md` 4.5b).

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

**Time remaining is measured, not modelled - and measured on the filter, not
the figure.** The estimate used to be a median of rates between five-minute
anchors of the *displayed* percent: a whole number, held so it never rises. At
the ~50 mA modelled below, one point goes every eleven minutes, so almost every
interval fell by exactly 0 or exactly 1, and the median of those is either 0
(*Estimating*) or one point per five minutes, more than twice the real drain.
Nothing in between could come out. Simulated on that code at the README's 18
hours, it never came within 30% of the truth in eight hours, and on Longest
battery it never gave a figure at all.

It now reads the filter itself, which carries the cell to 1/1024 mV, through
the discharge curve to a hundredth of a point (`batteryCentiPercentFor()`), and
anchors it once a minute for an hour. The slope is a repeated median (Siegel's):
for each anchor, the median of its slopes to every other anchor at least three
minutes away, then the median of those. That keeps the robustness the old median
was chosen for, so a quarter of the anchors can be wildly wrong and it still
answers from the rest, in under a kilobyte of stack where a full Theil-Sen pair
list would need seven. Pairs are only compared like for like: each anchor is
tagged dim or lit from the backlight duty, and anchors taken within the filter's
64-second lag of a change are tagged as settling and compared with nothing. The
cell sits lower under a lit glass and a busy radio, so a slope from a dim anchor
to a lit one measures the owner picking the cube up, not charge leaving. No
anchors are taken while the filter is still closing on its seed. On the host
test's drains from 2.5 to 12 %/h, with half a point of read noise, it is within
30% by twenty minutes (half an hour at 2.5 %/h) and stays there.

**A learned prior covers the wait.** For each screen preset, and one slot for
custom settings, the cube keeps the drain it has measured before, folded in a
quarter at a time from every full half-hour window. It is kept in NVS under its
own versioned key (`battLearn`), apart from the settings, and written at most
every half hour. After a restart, a wake from deep sleep or unplugging, the
estimate starts from that rate at once and blends linearly into the measured
slope, which stands alone once its window reaches 30 minutes. The Device card
says which it is quoting.

**Every discharge is timed.** A run opens when the cube is off charge at 90% or
more with its clock set, and closes when a charge starts or the cell reaches
3.45 V. It is timed on the wall clock, because a run spans deep sleeps and
restarts and the RTC keeps time through both. A power-on or brown-out reset means
the clock and the cell went together, so an open run is closed at its last
sighting, which is written every half hour. Runs under half an hour, or over
two weeks (a clock that jumped), are dropped. The last one is the *Last charge
lasted* line on the Device card. It is the measured runtime that the table
above still lacks (`HARDWARE_TEST_PLAN.md`, Part 5).

**Not done: correcting the reading for load.** The cube changes its own load
many times a day: the backlight fades between levels, and the radio dozes and
wakes. The voltage step across a known change is the cell's internal resistance
times the change in current. Measured, it would let every reading be corrected
to resting voltage, settling the filter in seconds rather than 192, and over
months it would track the cell ageing. It needs a meter to confirm the current
steps first, so it is a bench item (`HARDWARE_TEST_PLAN.md`, Part 5) rather than
firmware. A fuel-gauge IC such as the MAX17048 would answer all of this
directly, but whether the board brings out usable I²C pads has not been checked
against the schematic.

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

A cube left on its charger after the charger has finished reports a slowly
falling figure until the charger tops the cell up again. Going by the schematic
the cube itself runs from USB meanwhile, so what falls is the idle cell's
resting voltage, not a load on it. That used to end *charging* after a 30 mV
fall, so a cube sitting on its cable said it was not charging. Once a charge
has reached full (4150 mV), the firmware now ends it only on a 30 mV fall
inside five minutes - the step an unplug puts in the reading - or below
4100 mV. The native USB pins are not wired (see the CI workflow's note), so
the ESP32 cannot see a computer on the cable either. *How large the resting
fall is, how fast an unplugged full cell drops, and how often the charger
restarts, needs a board* - `HARDWARE_TEST_PLAN.md` 3.12.

## Waking the panel

**Owner report.** Tapping a cube whose screen had gone fully dark brought
the brightness back, but the near-black ground (`T_INK`, #141916) showed
red-purple until the next repaint replaced it. It happened from screen off
only, never from a dim. Only the dark areas were affected, and the cube was
on the cell.

**What the GC9A01 datasheet says** (GC9A01 Datasheet V1.0 Preliminary,
LCD-DST-3014, §6.2.3 and §6.2.4, as Waveshare host it at
<https://files.waveshare.com/upload/5/5e/GC9A01A.pdf>): Sleep In stops the
DC/DC converter, the internal oscillator and panel scanning, while "MCU
interface and memory are still working and the memory keeps its contents".
Sleep Out restarts all three, shows a blank screen for two frames, "charge[s]
offset voltage for LCD panel", and needs 5 ms before the next command and
120 ms before Sleep In again. The datasheet does not say whether a frame
written to GRAM *during* Sleep In comes back exactly as written.

**What the report rules out.** A dim sends no SLPIN, so only the sleep path
can be at fault. Hypotheses about the CPU moving from 80 to 160 MHz on touch
do not fit: they would affect a dim as well, and on arduino-esp32 3.3.11 the
S3's APB is fixed at 80 MHz (`calculateApb()` in `esp32-hal-cpu.c`). The
panel's SPI clock is recomputed to the same 80 MHz divider by Arduino_GFX
1.6.7's APB callback, and LEDC runs from the crystal (`LEDC_USE_XTAL_CLK`),
not APB. Backlight bleed would not clear on a repaint. Neither would lost
analogue settings (VCOM, gamma, VREG), because a repaint sends only an
address window and pixels. So those registers survive the sleep, and what is
wrong is the frame itself.

**What the firmware did.** The touch that wakes a dark cube repaints on the
same loop pass, and `updateBrightness()` only sends SLPOUT afterwards. So the
wake face was written to GRAM while the panel was still in Sleep In, and the
backlight was raised over it 120 ms after SLPOUT.

**What it does now.** The firmware does not trust a frame written while the
panel slept. Once SLPOUT has settled, the back buffer is sent to the panel
again (or, on the unbuffered fallback, the app is asked to repaint), and the
backlight may only rise on the pass after that. The sequence is
`panelSleepStep()` in `CoreLogic.h`, with a host test. It costs one 57,600-pixel
blit per wake, about 12 ms at 80 MHz SPI. The serial log marks each step:
`[panel] <ms> SLPIN`, `[panel] <ms> SLPOUT` and
`[panel] <ms> frame re-sent after wake (buffer)`.

*Why the frame written during sleep comes back wrong is not documented, and
this fix rests on the owner's observation that a fresh write clears it.* The
cell is a plausible factor (a lower supply could leave the DC/DC start-up
less settled at 120 ms), but that is unmeasured. If the tint still shows
after the re-send, the next steps are to re-send later (for example 200 ms
after SLPOUT), and then to leave the panel awake at screen off with only the
backlight at zero. That last one is the safe fallback: it gives up the
panel's sleep current, which has never been measured, and keeps true black.
`HARDWARE_TEST_PLAN.md` 4.1a is the check.

**Third owner report** (29 December 2026, on 1.1.0, re-send included): the
blacks still come up red on a wake from screen off - the glass fully dark,
coming straight back to the face with no boot page. So the re-send did not
help, and a fresh write does not clear it after all.

**What it does now.** The safe fallback above: screen off no longer sends
SLPIN. The backlight fades to zero and the panel stays awake and scanning,
exactly as at a dim, which has never shown the tint. A wake from off is then
a dim brought back up, and logs none of the `[panel]` sleep lines.
`PANEL_SLEEPS_AT_SCREEN_OFF` in `CoreLogic.h` is the switch; the SLPIN and
SLPOUT sequence and its host test stay, so the panel's sleep can come back
in one line if a board ever shows it to be safe. The cost is the panel's
sleep current, unmeasured, against a cube whose idle state is deep sleep by
default. *Whether this removes the tint is for a board to say*; if red ever
shows on a panel that was never sent SLPIN, the sleep was not the cause and
the next place to look is the frame drawn on the wake itself.

### Waking from deep sleep

**Second owner report** (29 December 2026, on 1.0.1, after the re-send above
had shipped): waking a dark cube still showed the blacks as red for a few
seconds. Which wake it was - from screen off or from deep sleep - was not
recorded, and on the Balanced preset a cube left an hour goes from one to
the other.

**What the firmware did on that path.** A tap on a cube in deep sleep is a
restart, so none of the sequence above applies. `BoardHardware::begin()`
reset the panel and ran Arduino_GFX's init (SLPOUT, its own 120 ms delay,
DISPON), filled GRAM with black, and raised the backlight straight to the
active level. It then stayed lit over that black fill through the touch and
IMU set-up, the battery seed, the LittleFS mount and checkpoint recovery and
the radio's start - setup() as a whole - before the app drew its first face.
On the dark appearance the boot page that follows is ink as well. A few
seconds of lit black after a wake is what that path produced, whatever the
panel did with it.

**What it does now.** The boot screen's fade-in closed that window. The
backlight is no longer raised in `begin()`: the boot page's reveal
(`revealNextFrame()`) waits for the app's first flush and then brings the
glass up over `BOOT_REVEAL_MS`, so the panel's black fill is never lit. If no
frame ever comes, a one-second guard lights the glass anyway rather than
leave it dark for good. Normal power-up and RESET take the same path.

The serial log times it: `[panel] <ms> init done (touch wake)` (or
`(power-up)`), `[panel] <ms> first face sent` and
`[panel] <ms> backlight may rise`. The last is when the panel would allow
the backlight, not when the reveal raises it; at boot that is the same loop
pass as the first face. A wake from screen off ends with the same last line.

*This removes the lit black window; whether it removes the tint is for a
board to say.* If the boot page still comes up tinted, those three lines say
how long the panel had been out of reset when it was lit, so any hold added
after them can be set from a measurement rather than a guess.
`HARDWARE_TEST_PLAN.md` 4.1a covers both wakes.

## Deep-sleep limitation

Waveshare connects CST816S INT to GPIO5, and GPIO5 is an RTC-capable ESP32-S3
pin. The firmware leaves CST816S automatic standby enabled and configures GPIO5
as an EXT0 active-low wake source. It deliberately does not issue the CST816S
deep-sleep command, because that controller mode requires reset to wake.

**Touch wake has passed on the author's board** (`HARDWARE_TEST_PLAN.md` 5.7,
reported on 28 December 2026). The author reports that a touch woke the
cube from deep sleep reliably; the cycles were not counted, so this is a
reported pass rather than the plan's counted fifty. On that basis automatic
deep sleep is **on by default**, and since 1.6 every cube starts from that
default. It never sleeps while a timer runs.

The fallback stays. When enabled, firmware refuses to sleep if INT is already
low or the ESP sleep API rejects the wake source; it stays at screen off
instead, and **Sleep now** says *Touch wake unavailable*. A board or enclosure
other than the owner's has not been tested: if a touch ever fails to wake a
cube, press RESET (or unplug USB and the cell), then untick **Deep sleep when
idle** in Settings. Keep RESET reachable in any enclosure.

**Hold to sleep** sleeps on the lift, never at the end of its timer: with a
finger on the glass the INT line is low and the refusal above would fire every
time. The firmware waits 150 ms (`SLEEP_HOLD_SETTLE_MS`) after the lift before
asking, a figure chosen rather than measured - how long INT stays low after a
lift is one of the things `HARDWARE_TEST_PLAN.md` 2.7a records. The hold itself
assumes the CST816S keeps reporting a still finger for 4.5 s and does not
reset itself on its own long-press timer in that time; the firmware does not
configure that timer, so both are unverified until 2.7a has run.

## What survives a restart

The diagnostic report (DEVELOPMENT.md, **Diagnostics and bug reports**) depends
on three things the board does not document, taken from ESP-IDF's documentation
for the ESP32-S3:

- **RTC slow memory** (8 KB at 0x50000000) is not cleared by a software
  restart, a panic, a watchdog reset or deep sleep. Variables marked
  `RTC_NOINIT_ATTR` keep their contents through all of these and are lost only
  when power goes. The kept log uses about 5 KB of it. Because the firmware
  already keeps data in RTC slow memory (`.rtc.force_slow`), the domain was
  already powered in deep sleep, and the log adds no sleep current.
- **The reset reason** (`esp_reset_reason()`) tells a crash from a restart from
  a wake. The board's RESET button pulls the chip's EN line, as does the
  CH343P's automatic download circuit when an installer connects. An EN reset
  is expected to read as power-on, and whether RTC memory survives it is
  *unverified* (bench test 3.13).
- **The crash dump** is written by ESP-IDF itself to the `coredump` partition
  (64 KB at 0x810000) on a panic, because the ESP32 core is built with core
  dumps to flash. A brownout or a hardware watchdog may stop the chip before
  the dump is written, in which case the report has the reset reason and the
  kept log but no dump.


## Updates and rollback

The updater (2.0, `ConnectivityUpdate.cpp`, `UpdateGuard.cpp`) leans on three
things the board does not do for itself. They were read from the ESP32 core
3.3.11 this project pins, as installed by Arduino CLI, on 31 December 2026,
and none has yet run on a board (bench tests U1 to U8).

- **The prebuilt bootloader has app rollback on.** The core's
  `tools/esp32s3-libs/3.3.11/sdkconfig`, from which its bootloaders
  (`bin/bootloader_qio_80m.elf` and the rest) are built, sets
  `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` and leaves
  `CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK` and secure boot off; the bootloader
  binary carries the `ESP_OTA_IMG_PENDING_VERIFY` handling. So no custom
  bootloader or rebuilt core is needed. ESP-IDF's documented behaviour: a slot
  set by `esp_ota_set_boot_partition()` is NEW; on its first start the
  bootloader marks it PENDING_VERIFY; if the chip resets again before the app
  calls `esp_ota_mark_app_valid_cancel_rollback()`, the bootloader marks it
  ABORTED and starts the previous valid slot.
- **The Arduino core would confirm every image at once.** Its `initArduino()`
  (`cores/esp32/esp32-hal-misc.c`) calls the weak `verifyOta()` - which
  returns true - and marks a pending image valid before `setup()` runs, unless
  the weak `verifyRollbackLater()` returns true. `UpdateGuard.cpp` defines
  `verifyRollbackLater()` returning true, with C linkage (the original is C and
  declared in no header, so a C++ definition would silently be a different
  symbol), and confirms the image itself later.
- **Arduino's `Update` library checks only the first byte.** Its own
  `_verifyHeader()` looks for 0xE9 and nothing else; the real check is
  ESP-IDF's, inside `esp_ota_set_boot_partition()`, which `Update.end()` calls:
  it reads the written image back and verifies its segments, checksum and the
  SHA-256 the build appends, and refuses to set an image that fails. The cube
  adds its own check of the first 36 bytes (`checkUpdateImage()`,
  `CoreUpdate.h`) so a wrong file is refused before the idle slot is erased.

**What confirms an image.** Settings read from NVS, and the web server
reachable: the station joined, or the setup network up. Either is a way to
send the next update. Five minutes with neither (`UPDATE_CONFIRM_DEADLINE_MS`)
and the image calls `esp_ota_mark_app_invalid_rollback_and_reboot()`; with the
radio switched off by the owner it keeps itself at that bound instead, since
there is no network to reach. The loop watchdog (60 s) is what turns a hung
image into a reset, and so into a rollback. While an image is confirming,
`BoardHardware::enterDeepSleep()` refuses - a wake from deep sleep is a reset,
which the bootloader would read as a failed start - and another update is
refused, because the idle slot is the way back.

**What the bootloader cannot tell apart.** Any reset before the image
confirms is a failed start to it: a crash, the watchdog, the RESET button, a
restart from Device, a flat battery or the owner unplugging it. All of them
roll back. Normally the image confirms within seconds of joining Wi-Fi, so
the window is short; the docs tell the owner not to unplug the cube in its
first minute after an update.

**Rollback across a settings schema.** The record of an update
(`UpdateRecord`, NVS namespace `pomo-ota`, outside the settings schema) holds
the schema of the firmware that wrote it. A new image whose schema differs
keeps itself at once, before `ConfigStore` reads anything, so a later reset
cannot start the old firmware on settings it would read as a new cube. The cost: such an image has no automatic
way back; a cable and the installer are the fallback.

**What the updater does not cover.** The bootloader, the partition table and
`otadata`'s initial state come only from the installer; an update over the
network replaces the app and nothing else, so it can never move the partition
table or fix a bootloader. A cube first installed with a core other than
3.3.11 keeps that core's bootloader, whose rollback setting this note does not
vouch for. Images are not signed (Q4): the checks prove a file is whole and
for this chip, not who built it, and the PIN is what stands between a
stranger on the network and the slot.
