#pragma once

// Power: the screen's phases, the CPU clock, external power, and the three
// ways to sleep - the hold, the glass down, and the panel's own.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreSides.h"
#include "CorePip.h"

// ---------------------------------------------------------------------------
// Screen power
// ---------------------------------------------------------------------------
// One derivation rather than a flag. The backlight level used to be pushed from
// whichever transition happened to know about it, and updatePower() returned
// early for the whole of a running timer - so a Pomodoro held the glass at full
// brightness for twenty-five minutes whether or not anyone was looking at it.
// Deriving the phase from the screen and the time since the last touch leaves
// nothing to go stale: setBrightness() only moves the fade target, so this can
// be recomputed and handed over on every pass.
//
// The screens are grouped by what they are FOR, because that is what decides
// how long the glass should hold them. One "dim after" used to cover the idle
// clock, a paused timer and an unanswered finish alike, and no single figure
// suits all three: fifteen minutes was far too long for a clock nobody was
// reading and the right order for a finish nobody had seen yet.
//
// Worth stating where someone will find it: on this panel the backlight costs
// what its PWM duty costs and nothing else. Drawing a darker screen saves no
// power whatever, so the dim has to be a duty change - see DESIGN.md.
enum class ScreenContext : uint8_t {
  Idle,      // The standby clock and its start question: nothing is held.
  Timing,    // A timer counting. Its job is to be read across the desk.
  Paused,    // A timer held by a tap or a lift, waiting to be picked back up.
  Awaiting,  // A finish, a timer ended, the break picker: owed an answer.
  Raised,    // The glance or the end question, pulled up over a held timer.
  Attention, // Raised by the cube to be seen, or over a running timer.
  Held       // Setup, calibration and the menu: someone is working through it.
};

enum class ScreenPhase : uint8_t { Full, Dim, Off };

// An unanswered finish holds full brightness well past the two minutes of its
// breathing, and stays lit at the dim level long after that, because it is the
// one screen that carries news. Fixed here rather than offered: they are the
// product's promise that a finish is not missed, and the owner's own off delay
// can only lengthen the second, never shorten it.
constexpr uint32_t AWAITING_DIM_MS = 5UL * 60UL * 1000UL;

constexpr uint32_t AWAITING_OFF_MS = 30UL * 60UL * 1000UL;

// offMs of zero is "never". Every delay is compared against an unsigned
// difference of millis() stamps, so the phase survives the rollover.
constexpr ScreenPhase screenPhase(ScreenContext context, uint32_t sinceMs,
                                  uint32_t timerDimMs, uint32_t idleDimMs,
                                  uint32_t offMs) {
  return context == ScreenContext::Timing
             ? (sinceMs >= timerDimMs ? ScreenPhase::Dim : ScreenPhase::Full)
         : context == ScreenContext::Idle || context == ScreenContext::Paused
             ? (offMs != 0 && sinceMs >= offMs ? ScreenPhase::Off
                : sinceMs >= idleDimMs         ? ScreenPhase::Dim
                                               : ScreenPhase::Full)
         : context == ScreenContext::Awaiting
             ? (offMs != 0 &&
                        sinceMs >= (offMs > AWAITING_OFF_MS ? offMs
                                                            : AWAITING_OFF_MS)
                    ? ScreenPhase::Off
                : sinceMs >= (idleDimMs > AWAITING_DIM_MS ? idleDimMs
                                                          : AWAITING_DIM_MS)
                    ? ScreenPhase::Dim
                    : ScreenPhase::Full)
         // Asked for by a deliberate pull, so it is never dimmed under the
         // person who pulled it - but a pull left standing over a held timer
         // is not someone reading, and it goes dark with the timer it covers.
         : context == ScreenContext::Raised
             ? (offMs != 0 && sinceMs >= offMs ? ScreenPhase::Off
                                               : ScreenPhase::Full)
             : ScreenPhase::Full;
}

// Whether a touch on a running timer only wakes it (DESIGN.md 10a): while its
// backlight is at the timer level, where "Tap to pause" is hard to read, so a
// finger there is someone asking to see the timer. Only on the timer's own
// view - the face and the marks answer as they are - and never while it is
// still settling, whose countdown is the reason to look at it. The face itself
// never changes with the dim: it stays the full timer.
constexpr bool timerTouchWakesFirst(ScreenContext context, ScreenPhase phase,
                                    bool provisional, bool mainView) {
  return context == ScreenContext::Timing && phase == ScreenPhase::Dim &&
         !provisional && mainView;
}

// What each phase puts on the backlight. timerDim is timerDimTarget()'s answer
// for the owner's running-timer level, and it serves a held timer and an
// unanswered finish too: all three are faces someone may read across a desk,
// where the standby level (chosen for a clock nobody is reading) reads as off.
//
// Never brighter than the owner's own active level, on either dim path.
// Someone who has set the cube to 10 has already said what their room needs,
// and a dim that read 12 would raise the backlight in the name of saving power.
// Standby carried that risk once and not the clamp: its range tops out at 50
// against an active floor of 10, so a cube set dark for a dark room got FIVE
// TIMES brighter at the moment it was supposed to settle.
constexpr uint8_t phaseBrightness(ScreenContext context, ScreenPhase phase,
                                  uint8_t active, uint8_t timerDim,
                                  uint8_t standby) {
  return phase == ScreenPhase::Off    ? 0
         : phase == ScreenPhase::Full ? active
         : context == ScreenContext::Idle
             ? (standby < active ? standby : active)
             : (timerDim < active ? timerDim : active);
}

// A code on the glass - the menu's two, and the hand-over on the first
// standby - is read by a phone's camera, which wants contrast the owner's
// level, chosen for an eye across a room, does not give it: a dim LCD is a
// low-contrast picture, and the backlight's PWM can lay bands across a
// camera's rolling shutter at low duty. So a code is shown at full, over the
// owner's level and the night scale alike - only while the screen is in its
// full phase, though. A code left standing until it dims is not being
// scanned, and it dims and goes dark as any other screen in its context does.
constexpr uint8_t CODE_BRIGHTNESS = 255;

constexpr uint8_t codeBacklight(uint8_t level, bool codeShowing, ScreenPhase phase) {
  return codeShowing && phase == ScreenPhase::Full ? CODE_BRIGHTNESS : level;
}

// Whether the cube being handled should light a dim or dark glass. A knock on
// the desk is a gyro spike of a few tens of milliseconds, so movement has to
// last before it counts; a settled new side always counts, because it is the
// one thing on the desk that only a hand can do. No sensor, no wake: without
// the IMU, moving reads true for ever and would hold the glass lit.
constexpr uint32_t MOTION_WAKE_MS = 250;

constexpr bool motionWakes(bool sensorAvailable, bool moving,
                           uint32_t movingForMs, bool stable, uint8_t side,
                           uint8_t darkSide) {
  return sensorAvailable &&
         ((moving && movingForMs >= MOTION_WAKE_MS) ||
          (!moving && stable && side != 0 && side != darkSide));
}

// Whether handling a running timer is a lift, which pauses it, or a knock,
// which does not. The IMU calls the cube moving on any one reading over 80 dps,
// and the timer used to pause on that reading alone - so a nudge, or the jolt
// of a firm tap or swipe on the glass, paused the timer, played Pip's
// picked-up cameo, dropped the face view for the paused card and resumed a
// moment later on whichever view was remembered. From the face view that read
// as Pip flinching and a stray "Tap to pause" screen.
//
// A lift is one of: motion that lasts (LIFT_SUSTAIN_MS, short gaps between
// readings bridged), several separate jolts close together (LIFT_JOLTS within
// LIFT_JOLT_WINDOW_MS), or the cube at rest off the face it was timing - turned
// or tipped, which only a hand does. A finger on the glass is someone at the
// cube rather than a hand lifting it, so a touch forgets the jolts counted so
// far and the jolts just after it are not counted at all; a lift made with a
// thumb on the glass still lasts, or still turns the cube. No sensor is a lift,
// as no sensor has always read as moving.
constexpr uint32_t LIFT_SUSTAIN_MS = 300;

constexpr uint32_t LIFT_SPELL_GAP_MS = 200;

constexpr uint32_t LIFT_JOLT_WINDOW_MS = 2000;

constexpr uint8_t LIFT_JOLTS = 3;

constexpr uint32_t LIFT_TOUCH_GRACE_MS = 400;

struct LiftGate {
  bool inSpell = false;      // a run of moving readings is under way
  uint32_t spellStartedAt = 0;
  uint32_t lastMovingAt = 0;
  uint8_t jolts = 0;         // separate spells, counted from firstJoltAt
  uint32_t firstJoltAt = 0;
  bool touched = false;      // touchedAt holds a real stamp
  uint32_t touchedAt = 0;
  bool lifted = false;
};

inline LiftGate liftNoteTouch(LiftGate g, uint32_t now) {
  g.jolts = 0;
  g.touched = true;
  g.touchedAt = now;
  return g;
}

inline LiftGate liftStep(LiftGate g, bool sensorAvailable, bool moving,
                         bool offRestingFace, uint32_t now) {
  if (!sensorAvailable) {
    g.lifted = true;
    return g;
  }
  if (moving) {
    if (!g.inSpell || now - g.lastMovingAt > LIFT_SPELL_GAP_MS) {
      g.inSpell = true;
      g.spellStartedAt = now;
      const bool touchedRecently =
          g.touched && now - g.touchedAt <= LIFT_TOUCH_GRACE_MS;
      if (!touchedRecently) {
        if (g.jolts == 0 || now - g.firstJoltAt > LIFT_JOLT_WINDOW_MS) {
          g.jolts = 0;
          g.firstJoltAt = now;
        }
        if (g.jolts < 255) ++g.jolts;
      }
    }
    g.lastMovingAt = now;
  } else if (g.inSpell && now - g.lastMovingAt > LIFT_SPELL_GAP_MS) {
    g.inSpell = false;
  }
  const bool sustained =
      g.inSpell && g.lastMovingAt - g.spellStartedAt >= LIFT_SUSTAIN_MS;
  const bool jolted =
      g.jolts >= LIFT_JOLTS && now - g.firstJoltAt <= LIFT_JOLT_WINDOW_MS;
  g.lifted = sustained || jolted || (!moving && offRestingFace);
  return g;
}

// ---------------------------------------------------------------------------
// CPU clock and loop pace
// ---------------------------------------------------------------------------
// With the radio in modem sleep, what is left of the SoC's draw is mostly the
// CPU clock itself: both cores spend nearly all their time waiting for an
// interrupt, and a core waiting at 160 MHz costs measurably more than one
// waiting at 80 (Espressif's modem-sleep table for the S3). Nothing the cube
// does unattended - one repaint a second, an IMU read every 40 ms, a battery
// sample - needs more than 80. A finger on the glass or a browser on the
// dashboard does, so those raise it, and the hold keeps it raised across the
// pauses inside a gesture or between two dashboard polls.
//
// 80 is the floor rather than 40 because two things are fixed to it. Wi-Fi will
// not run below 80 MHz, and at 80 and above the APB bus stays at 80 MHz - so
// LEDC's backlight PWM, the panel's SPI clock and I2C keep exactly the timing
// they were set up with. Below 80 every one of them would move.
//
// Derived from the raw inputs on every pass, in the manner of
// screenPhase(), so there is no "boosted" flag to forget to clear.
constexpr uint32_t CPU_MHZ_FAST = 160;  // the FQBN's CPUFreq, so boot is unchanged

constexpr uint32_t CPU_MHZ_THRIFTY = 80;

constexpr uint32_t CPU_TOUCH_HOLD_MS = 8000;

// Longer than the dashboard's five-second poll, so an open tab holds it.
constexpr uint32_t CPU_REQUEST_HOLD_MS = 12000;

constexpr uint32_t intendedCpuMhz(bool radioListening, bool fingerDown,
                                  uint32_t sinceInteractionMs,
                                  uint32_t sinceRequestMs) {
  // The access point, a scan and an association are all the radio listening
  // continuously; the setup portal is the one interactive case among them and
  // none of them last long enough to be worth economising.
  if (radioListening || fingerDown) return CPU_MHZ_FAST;
  if (sinceInteractionMs < CPU_TOUCH_HOLD_MS) return CPU_MHZ_FAST;
  if (sinceRequestMs < CPU_REQUEST_HOLD_MS) return CPU_MHZ_FAST;
  return CPU_MHZ_THRIFTY;
}

// How long loop() yields between passes. Each delay() is time both cores spend
// in WAITI, and the old fixed 2 ms ran the whole loop - web server poll, touch
// check, state machine - some four hundred times a second for a screen that
// changes once a second. Fast only while something is actually in motion: a
// finger on the glass, whose swipe is tracked report by report, or a backlight
// fade. 10 ms otherwise is still four reads inside every IMU interval and adds
// at most 10 ms to answering a press, which arrives by interrupt regardless.
constexpr uint32_t LOOP_BUSY_DELAY_MS = 2;

constexpr uint32_t LOOP_IDLE_DELAY_MS = 10;

constexpr uint32_t loopDelayMs(bool busy) {
  return busy ? LOOP_BUSY_DELAY_MS : LOOP_IDLE_DELAY_MS;
}

// How long loop() may go without coming round before the task watchdog
// restarts the cube. A loop that stops is otherwise silent: the glass keeps its
// last frame, touch goes unanswered and nothing more reaches the log, which is
// how 1.4.0's standby freeze reached an owner with no trace of where it was.
// Restarted by the watchdog, the cube comes back by itself, the run before is
// kept as a crash (DiagnosticLog), and the core dump's backtrace names the code
// that held it. A minute, far above any pass that is working: the slowest is a
// write to a browser that has stopped reading, which the network client gives
// up on after about 30 s.
constexpr uint32_t LOOP_WATCHDOG_MS = 60000;
static_assert(LOOP_WATCHDOG_MS >= 2 * 30000UL,
              "a stalled browser write must not be mistaken for a hang");

// Where the loop is (DiagnosticLog::step()). Each part of a pass names itself
// as it starts, into memory a restart leaves alone, so a cube that stopped -
// whether the watchdog restarted it or the owner pressed RESET - can say on its
// next start what it was doing. A backtrace answers the same question better
// when there is one; this answers it when there is not (a dump cleared, or a
// RESET pressed before the watchdog fired), and it is read by an owner's
// report without a matching ELF. Values are stored: append, never renumber.
enum class LoopStep : uint8_t {
  None,     // nothing recorded
  Setup,    // setup(), before the first pass
  Touch,    // reading the touch controller
  Network,  // the web server, Wi-Fi and time
  App,      // the state machine
  Render,   // drawing a frame into the back buffer
  Flush,    // sending the frame to the panel
  Swing,    // the turned frames of a swing
  Power,    // backlight, battery gauge
  Storage,  // a settings or history write the loop waits on
  Idle,     // the pause between passes
  Sleep,    // entering deep sleep
};
constexpr uint8_t LOOP_STEP_COUNT = 12;

constexpr const char* loopStepName(LoopStep step) {
  return step == LoopStep::Setup     ? "setup"
         : step == LoopStep::Touch   ? "reading touch"
         : step == LoopStep::Network ? "network"
         : step == LoopStep::App     ? "state machine"
         : step == LoopStep::Render  ? "drawing a frame"
         : step == LoopStep::Flush   ? "sending a frame to the panel"
         : step == LoopStep::Swing   ? "swinging the picture"
         : step == LoopStep::Power   ? "backlight and battery"
         : step == LoopStep::Storage ? "writing settings or history"
         : step == LoopStep::Idle    ? "idle between passes"
         : step == LoopStep::Sleep   ? "entering deep sleep"
                                     : "not recorded";
}

constexpr const char* glassViewName(uint8_t view) {
  return view == 0 ? "main view" : view == 1 ? "Pip" : view == 2 ? "hour marks"
                                                                 : "Pomodoro marks";
}

// The step, the screen (DeviceState, 6 bits) and the view (2 bits) in the two
// bytes a boot record has spare, with a top bit so that a record written before
// this existed - all zero - reads as unknown rather than as "setup, boot".
struct LoopWhere {
  bool known;
  LoopStep step;
  uint8_t state;
  uint8_t view;
};
constexpr uint16_t loopWherePack(LoopStep step, uint8_t state, uint8_t view) {
  return static_cast<uint16_t>(0x8000U | (static_cast<uint8_t>(step) & 0x0FU) |
                               ((view & 0x03U) << 4) | ((state & 0x3FU) << 6));
}
constexpr LoopWhere loopWhereUnpack(uint16_t packed) {
  return LoopWhere{(packed & 0x8000U) != 0,
                   static_cast<LoopStep>(packed & 0x0FU),
                   static_cast<uint8_t>((packed >> 6) & 0x3FU),
                   static_cast<uint8_t>((packed >> 4) & 0x03U)};
}
static_assert(LOOP_STEP_COUNT <= 16, "the step has four bits");

// A pass this long is logged, with the step that took most of it: far above a
// working pass (a full frame and its flush are about 40 ms), far below the
// watchdog, so a stall that recovers by itself still leaves a line. At most one
// line per LOOP_SLOW_LOG_GAP_MS, with a count of the ones held back, because a
// cube that has turned slow on every pass would otherwise fill the 2.5 KB kept
// log with one line and push out everything that led up to it.
constexpr uint32_t LOOP_SLOW_PASS_MS = 500;
constexpr uint32_t LOOP_SLOW_LOG_GAP_MS = 10000;
constexpr bool loopSlowPassLogged(uint32_t passMs, bool loggedBefore,
                                  uint32_t sinceLastLogMs) {
  return passMs >= LOOP_SLOW_PASS_MS &&
         (!loggedBefore || sinceLastLogMs >= LOOP_SLOW_LOG_GAP_MS);
}

// ---------------------------------------------------------------------------
// External power
// ---------------------------------------------------------------------------
// While the cube runs from USB the battery is paying for nothing, so the cube
// spends more (PRODUCT_GUIDELINES "On external power"). The board has no VBUS
// sense and no charge-status line, so external power is the charging inference
// and nothing else: batteryChargeStep() holds it through a charge and through a
// finished charge held at 4.1 V on the cable, and its 30 mV fall is the unplug.
// Every boost reads this one profile, worked out afresh on every pass, so none
// can outlive the cable by more than that inference does.
//
// The CPU is held at the 160 MHz the cube already reaches when touched, never
// 240 MHz: the charger is pushing up to 1 A into a cell inside a closed box,
// and a faster clock waits for a bench temperature check (HARDWARE_TEST_PLAN.md).
constexpr uint32_t FACE_FRAME_PLUGGED_MS = 20;

constexpr uint32_t LIVE_POLL_MS = 5000;

constexpr uint32_t LIVE_POLL_PLUGGED_MS = 2000;

struct PowerProfile {
  bool external;          // external power inferred, whatever the setting says
  bool boosted;           // and the owner lets the cube spend it
  uint32_t faceFrameMs;   // Pip's frame cap while moving
  bool restingDrift;      // faceWithDrift()
  bool holdCpu;           // never fall to CPU_MHZ_THRIFTY
  bool fastLoop;          // LOOP_BUSY_DELAY_MS on every pass
  bool radioAwake;        // no modem sleep between beacons
  uint32_t livePollMs;    // the dashboard's poll while a timer runs
  bool timerStaysBright;  // a running timer is not dimmed
  bool deepSleepAllowed;
};

constexpr bool externalPowerInferred(bool batteryValid, bool charging) {
  return batteryValid && charging;
}

constexpr PowerProfile powerProfileFor(bool batteryValid, bool charging,
                                       uint32_t buddyFlags) {
  const bool external = externalPowerInferred(batteryValid, charging);
  const bool boost = external && !(buddyFlags & BUDDY_SAME_ON_USB);
  return PowerProfile{external,
                      boost,
                      boost ? FACE_FRAME_PLUGGED_MS : FACE_FRAME_MS,
                      boost,
                      boost,
                      boost,
                      boost,
                      boost ? LIVE_POLL_PLUGGED_MS : LIVE_POLL_MS,
                      boost,
                      !boost};
}

static_assert(!powerProfileFor(false, true, 0).boosted,
              "no reading, no boost: an unsampled gauge is not a cable");

static_assert(!powerProfileFor(true, false, 0).boosted &&
                  powerProfileFor(true, false, 0).deepSleepAllowed,
              "on battery every row is as it was");

// The running timer's level once it dims (A3). It used to be the dim level or,
// with "keep bright", full; the two between are for a cube read across a
// desk by someone for whom the dim level reads as off.
constexpr uint8_t TIMER_LEVEL_DIM = 0;

constexpr uint8_t TIMER_LEVEL_QUARTER = 1;

constexpr uint8_t TIMER_LEVEL_HALF = 2;

constexpr uint8_t TIMER_LEVEL_FULL = 3;

constexpr uint8_t timerDimTarget(uint8_t level, uint8_t active,
                                 uint8_t dimLevel) {
  return level == TIMER_LEVEL_FULL ? active
         : level == TIMER_LEVEL_HALF
             ? (active / 2 > dimLevel ? static_cast<uint8_t>(active / 2) : dimLevel)
         : level == TIMER_LEVEL_QUARTER
             ? (active / 4 > dimLevel ? static_cast<uint8_t>(active / 4) : dimLevel)
             : dimLevel;
}

// ---------------------------------------------------------------------------
// Hold to sleep
// ---------------------------------------------------------------------------
// The long press that opens the menu can carry on into sleep. Every figure
// here is measured from the moment the menu opened (LONG_PRESS_MS into the
// hold), and the caller passes `now - openedAt` so the subtraction is the
// rollover-safe one.
//
// The grace is what keeps the gesture from being found by accident: anyone
// slow to lift after opening the menu would otherwise see a countdown begin.
// 0.8 s past the 0.7 s that opened the menu is past any hold that was only
// meant to open it.
constexpr uint32_t SLEEP_HOLD_GRACE_MS = 800;

// The timer itself, as a sweep round the ring from the segment at twelve.
constexpr uint32_t SLEEP_HOLD_SWEEP_MS = 3000;

// After the lift, before enterDeepSleep(). It refuses while the touch INT line
// is low, and a finger that has only just left the glass can still hold it
// there; waited out without blocking, in the hold's own state.
constexpr uint32_t SLEEP_HOLD_SETTLE_MS = 150;

// How many steps the sweep is drawn in: a frame each ~83 ms, smooth enough to
// read as a timer and far fewer frames than the loop could produce.
constexpr uint8_t SLEEP_HOLD_STEPS = 36;

enum class SleepHoldPhase : uint8_t { Grace, Sweeping, Full };

constexpr SleepHoldPhase sleepHoldPhase(uint32_t sinceOpenMs) {
  return sinceOpenMs < SLEEP_HOLD_GRACE_MS ? SleepHoldPhase::Grace
         : sinceOpenMs < SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS
             ? SleepHoldPhase::Sweeping
             : SleepHoldPhase::Full;
}

// How much of the ring is filled, in sweep steps: 0 through the grace, and
// SLEEP_HOLD_STEPS once full. Also the hold's frame key - a step that moves
// is the only reason the face needs repainting.
constexpr uint8_t sleepHoldSteps(uint32_t sinceOpenMs) {
  return sinceOpenMs < SLEEP_HOLD_GRACE_MS ? 0
         : sinceOpenMs >= SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS
             ? SLEEP_HOLD_STEPS
             : static_cast<uint8_t>(
                   (static_cast<uint64_t>(sinceOpenMs - SLEEP_HOLD_GRACE_MS) *
                    SLEEP_HOLD_STEPS) /
                   SLEEP_HOLD_SWEEP_MS);
}

// The figure in the middle while the ring fills: whole seconds left, rounded
// up, so it reads 3, 2, 1 and never 0 while the timer is still running.
constexpr uint8_t sleepHoldSecondsLeft(uint32_t sinceOpenMs) {
  return sinceOpenMs >= SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS
             ? 0
             : static_cast<uint8_t>(
                   (SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS -
                    (sinceOpenMs < SLEEP_HOLD_GRACE_MS ? SLEEP_HOLD_GRACE_MS
                                                       : sinceOpenMs) +
                    999UL) /
                   1000UL);
}

static_assert(sleepHoldSecondsLeft(SLEEP_HOLD_GRACE_MS) == 3,
              "the sleep timer starts on a whole three");

static_assert(sleepHoldSteps(SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS) ==
                  SLEEP_HOLD_STEPS,
              "a full sweep fills every step");

// ---------------------------------------------------------------------------
// Glass down to sleep
// ---------------------------------------------------------------------------
// Side 6 is never an activity, so resting the cube on its glass has always
// matched no side and paused tracking. It is also the one pose in which nobody
// can be reading the screen, and the most natural way to say "I'm done" to a
// cube: turn it over. So a rest on the glass that lasts GLASS_DOWN_SLEEP_MS
// puts the cube to sleep, through the same refusals Sleep now has.
//
// A session open on the cube changes what the rest may do, not whether it is
// noticed. The cube never sleeps with a session open (PRODUCT_GUIDELINES.md,
// power behaviour), and the glass-down pause is the pause the owner already
// knows; so with a session open the rest only darkens the glass, and the timer
// waits behind it. If the held session later closes on its inactivity timeout
// with the cube still face down, the same rest goes on to sleep.
//
// Long enough that a cube rolled across the glass on its way to another face,
// or set down glass-first for a moment, does not sleep; short enough that it
// has gone to sleep by the time the hand that turned it has left. Counted from
// the rest settling (BoardHardware's own stableOrientationMs debounce), not
// from the first sample.
constexpr uint32_t GLASS_DOWN_SLEEP_MS = 3000;

// What a rest on the glass has done so far, kept by the caller for as long as
// the rest lasts, so each step is taken once: a refused sleep is not retried at
// the loop rate (enterDeepSleep() spends a 15 ms settle each time it asks), and
// a woken glass is not darkened again while the cube still lies on it.
enum class GlassDownStep : uint8_t { None, Darken, Sleep };

// The glass's own axis, read from the calibrated base rather than assumed: it
// is the base's opposite. Calibration lets side 5 take either Z sign, so the
// glass is whichever one the base is not, and an uncalibrated map (axis 0)
// names no glass at all.
constexpr bool restsOnGlass(int8_t axis, int8_t baseAxis) {
  return glassNormalAxis(baseAxis) && axis == static_cast<int8_t>(-baseAxis);
}

// The next thing a settled rest on the glass should do, or None. `settled`
// already includes GLASS_DOWN_SLEEP_MS; `done` is what this rest has already
// done. Sleep is the end of the line whether it was granted or refused.
constexpr GlassDownStep glassDownStep(bool onGlass, bool settled,
                                      bool sessionOpen, bool glassDark,
                                      GlassDownStep done) {
  return !onGlass || !settled || done == GlassDownStep::Sleep
             ? GlassDownStep::None
         : !sessionOpen                ? GlassDownStep::Sleep
         : done == GlassDownStep::Darken || glassDark ? GlassDownStep::None
                                                      : GlassDownStep::Darken;
}

static_assert(restsOnGlass(3, -3) && restsOnGlass(-3, 3),
              "the glass is the base's opposite, whichever Z sign it took");

static_assert(!restsOnGlass(-3, -3) && !restsOnGlass(3, 0) &&
                  !restsOnGlass(1, -1),
              "the base, an uncalibrated map and a wall are not the glass");

// ---------------------------------------------------------------------------
// The panel's own sleep: SLPIN, SLPOUT, and the frame owed after it
// ---------------------------------------------------------------------------
// The GC9A01 asks for 120 ms after SLPOUT before SLPIN may follow, and the
// same after SLPIN before SLPOUT (datasheet 6.2.3 and 6.2.4).
constexpr uint32_t PANEL_SLEEP_SETTLE_MS = 120;

// A frame that reached GRAM while the panel was in Sleep In is not trusted
// once it wakes. The touch that wakes a dark cube repaints on the same loop
// pass, before SLPOUT has gone, and on the bench that frame came up with its
// near-black ground tinted red-purple until the next repaint replaced it - on
// the cell, from fully dark only, never from dim (which sends no SLPIN). A
// repaint carries only an address window and pixels, never VCOM, gamma or
// VREG, so the panel's analogue registers survived the sleep; what was wrong
// was the frame. So the frame is sent again once SLPOUT has settled, and the
// backlight waits for that rather than lighting whatever the wake left. See
// docs/HARDWARE_NOTES.md, "Waking the panel".
enum class PanelAction : uint8_t { None, SleepIn, SleepOut, ResendFrame };

// Whether screen off sends the panel SLPIN at all. It does not: the owner
// still saw red blacks on every wake from screen off on 1.1.0, re-send and
// all, and never from a dim, which leaves the panel scanning. So screen off
// is now a dim taken to zero - backlight off, panel awake, GRAM and the
// DC/DC untouched - which is the fallback docs/HARDWARE_NOTES.md named. It
// gives up the panel's sleep current, which has never been measured. The
// sequence below stays, with its host test, so turning this back on is one
// line if a board ever shows the sleep to be safe.
constexpr bool PANEL_SLEEPS_AT_SCREEN_OFF = false;

constexpr bool panelWantedAwake(bool screenDark) {
  return !(screenDark && PANEL_SLEEPS_AT_SCREEN_OFF);
}

struct PanelSleep {
  bool asleep = false;
  bool frameOwed = false;
  uint32_t changedAt = 0;
};

struct PanelStep {
  PanelSleep next;
  PanelAction action;
  bool backlightAllowed;
};

// One pass of the sequence. wanted is whether the panel should be awake;
// backlightDark is whether the fade has reached zero, without which SLPIN
// shows as a flash of the panel's blank output on the way out. Unsigned
// differences throughout, so a wake across the millis() rollover still waits.
inline PanelStep panelSleepStep(PanelSleep s, bool wanted, bool backlightDark,
                                uint32_t now) {
  const bool settled = now - s.changedAt >= PANEL_SLEEP_SETTLE_MS;
  PanelAction action = PanelAction::None;
  if (!wanted && !s.asleep && backlightDark && settled) {
    s.asleep = true;
    s.frameOwed = false;
    s.changedAt = now;
    action = PanelAction::SleepIn;
  } else if (wanted && s.asleep && settled) {
    s.asleep = false;
    s.frameOwed = true;
    s.changedAt = now;
    action = PanelAction::SleepOut;
  } else if (wanted && !s.asleep && s.frameOwed && settled) {
    // Settled covers the datasheet's 5 ms after SLPOUT in which no command
    // may follow, as well as the 120 ms before the panel is scanning cleanly.
    s.frameOwed = false;
    action = PanelAction::ResendFrame;
  }
  // The pass that re-sends the frame keeps the glass dark too: the backlight
  // rises on the next, behind a frame that was written to a waking panel.
  const bool allowed =
      !s.asleep && action != PanelAction::ResendFrame &&
      (!wanted || (!s.frameOwed && now - s.changedAt >= PANEL_SLEEP_SETTLE_MS));
  return PanelStep{s, action, allowed};
}
