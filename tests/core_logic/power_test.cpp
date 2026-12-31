// Host tests for CorePower.h, one of the topic headers CoreLogic.h includes.
// Called from main() in ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include "../../ESP32_S3_Pomodoro/Theme.h"
#include "../../ESP32_S3_Pomodoro/LifeArt.h"
#include "../../ESP32_S3_Pomodoro/MarkArt.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>
#include "../core_logic_test.h"

void testPower() {
  // A code on the glass is at full while it can be scanned, over a dark
  // room's level and the night scale alike; once its screen dims it is not
  // being scanned, and the level the cube chose stands, off included.
  {
    using P = ScreenPhase;
    assert(codeBacklight(10, true, P::Full) == CODE_BRIGHTNESS);
    assert(codeBacklight(3, true, P::Full) == 255);
    assert(codeBacklight(10, true, P::Dim) == 10);
    assert(codeBacklight(0, true, P::Off) == 0);
    assert(codeBacklight(10, false, P::Full) == 10);
  }
  {
    // The CPU clock. Raised for a finger, the setup radio, or a browser, and
    // held across the gaps inside a gesture and between dashboard polls.
    const uint32_t idle = 60000;
    assert(intendedCpuMhz(false, false, idle, idle) == CPU_MHZ_THRIFTY);
    assert(intendedCpuMhz(true, false, idle, idle) == CPU_MHZ_FAST);
    assert(intendedCpuMhz(false, true, idle, idle) == CPU_MHZ_FAST);
    assert(intendedCpuMhz(false, false, CPU_TOUCH_HOLD_MS - 1, idle) ==
           CPU_MHZ_FAST);
    assert(intendedCpuMhz(false, false, CPU_TOUCH_HOLD_MS, idle) ==
           CPU_MHZ_THRIFTY);
    assert(intendedCpuMhz(false, false, idle, CPU_REQUEST_HOLD_MS - 1) ==
           CPU_MHZ_FAST);
    assert(intendedCpuMhz(false, false, idle, CPU_REQUEST_HOLD_MS) ==
           CPU_MHZ_THRIFTY);
    // The dashboard polls every five seconds; an open tab must hold the clock.
    static_assert(CPU_REQUEST_HOLD_MS > 5000, "dashboard poll must hold it");
    // Never below the 80 MHz that Wi-Fi and a steady APB need.
    static_assert(CPU_MHZ_THRIFTY >= 80, "Wi-Fi and APB need 80 MHz");

    // Loop pace: fast only while something is in motion, and the idle pace
    // still samples several times inside each 40 ms IMU interval.
    assert(loopDelayMs(true) == LOOP_BUSY_DELAY_MS);
    assert(loopDelayMs(false) == LOOP_IDLE_DELAY_MS);
    static_assert(LOOP_IDLE_DELAY_MS * 4 <= 40, "idle pace vs IMU interval");

    // External power: every boost on together, and only with a reading that
    // says charging and the owner's leave; every one off otherwise.
    for (int valid = 0; valid < 2; ++valid) {
      for (int charging = 0; charging < 2; ++charging) {
        for (uint32_t flags = 0; flags <= BUDDY_FLAGS_KNOWN; ++flags) {
          const PowerProfile p = powerProfileFor(valid, charging, flags);
          const bool external = valid && charging;
          const bool boost = external && !(flags & BUDDY_SAME_ON_USB);
          assert(p.external == external);
          assert(p.boosted == boost);
          assert(p.restingDrift == boost && p.holdCpu == boost &&
                 p.fastLoop == boost && p.radioAwake == boost &&
                 p.timerStaysBright == boost && p.deepSleepAllowed == !boost);
          assert(p.faceFrameMs == (boost ? FACE_FRAME_PLUGGED_MS : FACE_FRAME_MS));
          assert(p.livePollMs == (boost ? LIVE_POLL_PLUGGED_MS : LIVE_POLL_MS));
          // Cameos off changes nothing about power.
          assert(p.boosted == powerProfileFor(valid, charging, flags ^ BUDDY_NO_CAMEOS).boosted);
        }
      }
    }
    // The CPU is held at the clock touch already reaches, never above it.
    static_assert(CPU_MHZ_FAST == 160, "240 MHz waits for the bench's heat check");
    static_assert(FACE_FRAME_PLUGGED_MS < FACE_FRAME_MS, "plugged in is smoother");
    static_assert(CPU_REQUEST_HOLD_MS > LIVE_POLL_MS, "the quicker poll holds it too");
  }

  // -------------------------------------------------------------------------
  // Screen power
  // -------------------------------------------------------------------------
  {
    using C = ScreenContext;
    using P = ScreenPhase;
    const uint32_t timerDim = 60000UL;
    const uint32_t idleDim = 120000UL;
    const uint32_t off = 600000UL;

    // A timer that has just been touched stays where the owner set it, and
    // falls to the timer level once the wait is up - and never goes dark,
    // however long nobody looks: counting is its job.
    assert(screenPhase(C::Timing, 0, timerDim, idleDim, off) == P::Full);
    assert(screenPhase(C::Timing, timerDim - 1, timerDim, idleDim, off) ==
           P::Full);
    assert(screenPhase(C::Timing, timerDim, timerDim, idleDim, off) == P::Dim);
    assert(screenPhase(C::Timing, off * 100, timerDim, idleDim, off) ==
           P::Dim);
    // "Stays at full brightness" is passed as a wait that never arrives.
    assert(screenPhase(C::Timing, off * 100, UINT32_MAX, idleDim, off) ==
           P::Full);

    // The idle clock is the case this exists for: full, dim, then dark. It
    // used to stop at dim for as long as the battery lasted.
    assert(screenPhase(C::Idle, idleDim - 1, timerDim, idleDim, off) ==
           P::Full);
    assert(screenPhase(C::Idle, idleDim, timerDim, idleDim, off) == P::Dim);
    assert(screenPhase(C::Idle, off - 1, timerDim, idleDim, off) == P::Dim);
    assert(screenPhase(C::Idle, off, timerDim, idleDim, off) == P::Off);
    // Zero is never.
    assert(screenPhase(C::Idle, off * 100, timerDim, idleDim, 0) == P::Dim);
    // A held timer keeps the idle clock's rhythm.
    assert(screenPhase(C::Paused, idleDim, timerDim, idleDim, off) == P::Dim);
    assert(screenPhase(C::Paused, off, timerDim, idleDim, off) == P::Off);

    // An unanswered finish holds the glass far longer than the clock does,
    // whatever the owner set: the product's floor, lengthened but never
    // shortened by their own delays.
    assert(screenPhase(C::Awaiting, AWAITING_DIM_MS - 1, timerDim, idleDim,
                       off) == P::Full);
    assert(screenPhase(C::Awaiting, AWAITING_DIM_MS, timerDim, idleDim, off) ==
           P::Dim);
    assert(screenPhase(C::Awaiting, AWAITING_OFF_MS - 1, timerDim, idleDim,
                       off) == P::Dim);
    assert(screenPhase(C::Awaiting, AWAITING_OFF_MS, timerDim, idleDim, off) ==
           P::Off);
    assert(screenPhase(C::Awaiting, AWAITING_OFF_MS, timerDim, idleDim,
                       AWAITING_OFF_MS * 2) == P::Dim);
    assert(screenPhase(C::Awaiting, AWAITING_OFF_MS * 9, timerDim, idleDim,
                       0) == P::Dim);
    assert(screenPhase(C::Awaiting, AWAITING_DIM_MS, timerDim,
                       AWAITING_DIM_MS * 2, 0) == P::Full);

    // A pull is never dimmed under the finger that made it, but one left over
    // a held timer goes dark with the timer.
    assert(screenPhase(C::Raised, off - 1, timerDim, idleDim, off) == P::Full);
    assert(screenPhase(C::Raised, off, timerDim, idleDim, off) == P::Off);

    // A dimmed timer's first touch only wakes it (DESIGN.md 10a): a dimmed,
    // settled timer on its own view, and nothing else - not a paused one, not
    // the face or the marks, not a timer still counting itself in.
    assert(timerTouchWakesFirst(C::Timing, P::Dim, false, true));
    assert(!timerTouchWakesFirst(C::Timing, P::Full, false, true));
    assert(!timerTouchWakesFirst(C::Timing, P::Dim, true, true));
    assert(!timerTouchWakesFirst(C::Timing, P::Dim, false, false));
    assert(!timerTouchWakesFirst(C::Paused, P::Dim, false, true));
    assert(!timerTouchWakesFirst(C::Awaiting, P::Dim, false, true));
    // Each finish its own light (DESIGN.md 11a): work rings ten quick
    // flashes, a break two long ones, over the same bell, so the reminder ring
    // and everything after the bell are phased alike.
    {
      const uint8_t active = 128;
      const uint8_t low = completionLowBacklight(active);
      int workRises = 0, breakRises = 0;
      uint8_t lastWork = low, lastBreak = low;
      for (uint32_t t = 0; t < COMPLETION_BELL_MS; t += 50) {
        const uint8_t w = completionBellBacklight(t, active, FinishKind::Work);
        const uint8_t b = completionBellBacklight(t, active, FinishKind::Break);
        workRises += w == 255 && lastWork != 255;
        breakRises += b == 255 && lastBreak != 255;
        lastWork = w;
        lastBreak = b;
      }
      assert(workRises == COMPLETION_PULSES && breakRises == COMPLETION_SWELLS);
      assert(completionBellBacklight(COMPLETION_SWELL_HIGH_MS - 1, active,
                                     FinishKind::Break) == 255);
      assert(completionBellBacklight(COMPLETION_SWELL_HIGH_MS, active,
                                     FinishKind::Break) == low);
      // The default is the work bell, which every older caller meant.
      for (uint32_t t = 0; t < COMPLETION_BELL_MS; t += 50) {
        assert(completionBellBacklight(t, active) ==
               completionBellBacklight(t, active, FinishKind::Work));
      }
      // The once-a-minute ring repeats each finish's own shape.
      const uint32_t ring = COMPLETION_CALM_MS;
      assert(finishBacklight(ring + COMPLETION_SWELL_HIGH_MS - 1, ring +
                                 COMPLETION_SWELL_HIGH_MS - 1,
                             FinishCue::Pulse, false, active, active, active,
                             FinishKind::Break) == 255);
      assert(finishBacklight(ring + COMPLETION_PULSE_HIGH_MS, ring +
                                 COMPLETION_PULSE_HIGH_MS,
                             FinishCue::Pulse, false, active, active, active,
                             FinishKind::Work) == low);
      // And the breath between is the same for both.
      for (uint32_t t = COMPLETION_BELL_MS; t < COMPLETION_CALM_MS; t += 700) {
        assert(finishBacklight(t, t, FinishCue::Rest, false, active, active,
                               active, FinishKind::Break) ==
               finishBacklight(t, t, FinishCue::Rest, false, active, active,
                               active, FinishKind::Work));
      }
    }
    // The flood (DESIGN.md 11): painted on exactly the lit beats of a bell,
    // never in the breath or between rings, never in quiet hours, and no
    // longer once someone has touched the cube during the ring.
    {
      const uint32_t idle = UINT32_MAX;
      // Under three flashes a second, for photosensitivity (WCAG 2.3.1).
      assert(1000 / COMPLETION_PULSE_MS <= 3 && 1000 / COMPLETION_SWELL_MS <= 3);
      for (uint32_t t = 0; t < COMPLETION_BELL_MS; t += 50) {
        for (FinishKind k : {FinishKind::Work, FinishKind::Break}) {
          assert(finishFloodShown(t, t, FinishCue::Rest, false, idle, k) ==
                 (completionBellBacklight(t, 128, k) == 255));
          assert(!finishFloodShown(t, t, FinishCue::Dim, false, idle, k));
        }
      }
      // The interaction that is the finish itself does not stop it.
      assert(finishFloodShown(0, 0, FinishCue::Rest, false, 0));
      // A touch a second into the bell does.
      assert(!finishFloodShown(COMPLETION_PULSE_MS * 2, COMPLETION_PULSE_MS * 2,
                               FinishCue::Rest, false, COMPLETION_PULSE_MS));
      // The breath is the backlight's alone.
      for (uint32_t t = COMPLETION_BELL_MS; t < COMPLETION_CALM_MS; t += 125) {
        assert(!finishFloodShown(t, t, FinishCue::Rest, false, idle));
      }
      // The once-a-minute ring floods again, and the minute between does not.
      const uint32_t ring = COMPLETION_CALM_MS;
      assert(finishFloodShown(ring, ring, FinishCue::Pulse, false, idle));
      assert(!finishFloodShown(ring + COMPLETION_PULSE_HIGH_MS,
                               ring + COMPLETION_PULSE_HIGH_MS,
                               FinishCue::Pulse, false, idle));
      assert(!finishFloodShown(ring + COMPLETION_BELL_MS,
                               ring + COMPLETION_BELL_MS, FinishCue::Pulse,
                               false, idle));
      assert(finishFloodShown(ring + COMPLETION_FLASH_PERIOD_MS,
                              ring + COMPLETION_FLASH_PERIOD_MS,
                              FinishCue::Pulse, false, idle));
      // Insistent rings from the first minute.
      assert(finishFloodShown(COMPLETION_CALM_INSISTENT_MS,
                              COMPLETION_CALM_INSISTENT_MS, FinishCue::Pulse,
                              true, idle));
      // A touch before this ring began does not hold it back; one during it does.
      assert(finishFloodShown(ring + 10, ring + 10, FinishCue::Pulse, false,
                              5000));
      assert(!finishFloodShown(ring + COMPLETION_PULSE_MS,
                               ring + COMPLETION_PULSE_MS, FinishCue::Pulse,
                               false, 100));
      // White over ink, black over paper.
      assert(finishFloodColour(T_INK) == FINISH_FLOOD_ON_DARK);
      assert(finishFloodColour(T_PAPER) == FINISH_FLOOD_ON_LIGHT);
    }
    // The rim hint (DESIGN.md 21c): both ways, twice, top first.
    assert(peekHintEdge(0) == SwipeEdge::Top);
    assert(peekHintEdge(1) == SwipeEdge::Bottom);
    assert(peekHintEdge(2) == SwipeEdge::Top);
    assert(peekHintEdge(PEEK_HINT_STEPS - 1) == SwipeEdge::Bottom);
    // Not before the face has stood a moment, not while both rims are
    // learned, and not again inside the gap.
    assert(!peekHintDue(true, PEEK_HINT_DELAY_MS - 1, UINT32_MAX));
    assert(peekHintDue(true, PEEK_HINT_DELAY_MS, UINT32_MAX));
    assert(!peekHintDue(false, PEEK_HINT_DELAY_MS, UINT32_MAX));
    assert(!peekHintDue(true, PEEK_HINT_DELAY_MS, PEEK_HINT_GAP_MS - 1));
    assert(peekHintDue(true, PEEK_HINT_DELAY_MS, PEEK_HINT_GAP_MS));
    // The short look: a pickup and a tap both bring the choices up, and a
    // cube with no sensor never waits for a pickup it cannot sense.
    assert(!completionShowsChoices(false, true, false));
    assert(completionShowsChoices(false, true, true));
    assert(completionShowsChoices(true, true, false));
    assert(completionShowsChoices(false, false, false));
    // A press from before the pills were up was aimed at the short look,
    // across the millis() wrap as well.
    assert(pressPredates(1000, 1000, 250));
    assert(pressPredates(1249, 1000, 250));
    assert(!pressPredates(1250, 1000, 250));
    assert(pressPredates(900, 1000, 250));
    assert(!pressPredates(200, UINT32_MAX - 100, 250));
    assert(pressPredates(100, UINT32_MAX - 100, 250));
    // A bounce small enough to stay a hint and never reach the commit point.
    static_assert(PEEK_HINT_PX > 0 && PEEK_HINT_PX < SLIDE_SPAN / 4,
                  "the hint peeks; it never threatens to commit");

    // A screen that raised itself to be seen outranks every timeout, and so
    // does one someone is working through.
    assert(screenPhase(C::Attention, UINT32_MAX, timerDim, idleDim, off) ==
           P::Full);
    assert(screenPhase(C::Held, UINT32_MAX, timerDim, idleDim, off) ==
           P::Full);

    // The phase is read off an unsigned difference, so a stamp taken just
    // before the millis() rollover still reads as moments ago.
    const uint32_t stamp = UINT32_MAX - 500UL;
    const uint32_t now = 1000UL;
    assert(screenPhase(C::Idle, now - stamp, timerDim, idleDim, off) ==
           P::Full);

    const uint8_t active = 60;
    const uint8_t timer = 12;
    const uint8_t standby = 3;
    assert(phaseBrightness(C::Idle, P::Full, active, timer, standby) == active);
    assert(phaseBrightness(C::Idle, P::Dim, active, timer, standby) == standby);
    assert(phaseBrightness(C::Idle, P::Off, active, timer, standby) == 0);
    // A held timer and a finish dim to the timer level, which is set for
    // reading across a desk, not to the standby level, which reads as off.
    assert(phaseBrightness(C::Paused, P::Dim, active, timer, standby) == timer);
    assert(phaseBrightness(C::Awaiting, P::Dim, active, timer, standby) ==
           timer);
    assert(phaseBrightness(C::Timing, P::Dim, active, timer, standby) == timer);

    // The dim may never be brighter than the owner's own active level, or a
    // cube set dark for a dark room would raise its backlight to save power.
    assert(phaseBrightness(C::Timing, P::Dim, 10, timer, standby) == 10);
    // Standby carried the same risk and not the same clamp. Its range tops out
    // at 50 against an active floor of 10, so this pair - both legal, both
    // reachable from the form - used to make the glass five times brighter at
    // the moment it was supposed to settle.
    assert(phaseBrightness(C::Idle, P::Dim, 10, timer, 50) == 10);

    // A finish that has waited long enough to dim rings its bell up from the
    // dim level, and still rings it to full.
    const uint32_t late = COMPLETION_CALM_MS + COMPLETION_BELL_MS;
    assert(completionBacklight(late, late, active, timer) == timer);
    assert(completionBacklight(late, late, active) == active);
    assert(completionBacklight(COMPLETION_CALM_MS, COMPLETION_CALM_MS, active,
                               timer) == 255);

    // A knock is a spike; a lift lasts. A settled new side is a hand.
    assert(!motionWakes(true, true, MOTION_WAKE_MS - 1, false, 0, 1));
    assert(motionWakes(true, true, MOTION_WAKE_MS, false, 0, 1));
    assert(!motionWakes(true, false, 0, true, 1, 1));
    assert(motionWakes(true, false, 0, true, 2, 1));
    assert(!motionWakes(true, false, 0, false, 2, 1));
    assert(!motionWakes(true, false, 0, true, 0, 1));
    // No sensor reads as moving for ever, and must not hold the glass lit.
    assert(!motionWakes(false, true, UINT32_MAX, true, 2, 1));

    // A running timer pauses on a lift, not a knock.
    {
      // One spike - a nudge - is not a lift, however long the cube then rests.
      LiftGate g;
      g = liftStep(g, true, true, false, 1000);
      assert(!g.lifted);
      g = liftStep(g, true, false, false, 1050);
      g = liftStep(g, true, false, false, 5000);
      assert(!g.lifted);
      // Motion that lasts is, with the gaps between readings bridged.
      g = LiftGate{};
      g = liftStep(g, true, true, false, 0);
      g = liftStep(g, true, false, false, 100);
      g = liftStep(g, true, true, false, 180);
      g = liftStep(g, true, true, false, LIFT_SUSTAIN_MS - 1);
      assert(!g.lifted);
      g = liftStep(g, true, true, false, LIFT_SUSTAIN_MS);
      assert(g.lifted);
      // A gap longer than the bridge starts a new spell, and its clock over.
      g = LiftGate{};
      g = liftStep(g, true, true, false, 0);
      g = liftStep(g, true, true, false, LIFT_SPELL_GAP_MS + 100);
      g = liftStep(g, true, true, false, LIFT_SPELL_GAP_MS + 300);
      assert(!g.lifted);
      // Several knocks in quick succession are a lift...
      g = LiftGate{};
      for (uint8_t i = 0; i < LIFT_JOLTS; ++i) {
        const uint32_t at = 1000 + i * 500U;
        assert(!g.lifted);
        g = liftStep(g, true, true, false, at);
        g = liftStep(g, true, false, false, at + LIFT_SPELL_GAP_MS + 1);
      }
      assert(g.lifted);
      // ...but not spread out beyond the window.
      g = LiftGate{};
      for (uint8_t i = 0; i < LIFT_JOLTS; ++i) {
        const uint32_t at = 1000 + i * (LIFT_JOLT_WINDOW_MS / 2 + 100);
        g = liftStep(g, true, true, false, at);
        g = liftStep(g, true, false, false, at + LIFT_SPELL_GAP_MS + 1);
      }
      assert(!g.lifted);
      // A finger on the glass forgets the jolts and spends the ones after it:
      // the double tap that goes home from Pip does not pause the timer.
      g = LiftGate{};
      g = liftStep(g, true, true, false, 1000);
      g = liftStep(g, true, false, false, 1300);
      g = liftNoteTouch(g, 1400);
      g = liftStep(g, true, true, false, 1410);
      g = liftStep(g, true, false, false, 1700);
      g = liftNoteTouch(g, 1650);
      g = liftStep(g, true, true, false, 1700 + LIFT_SPELL_GAP_MS + 1);
      g = liftStep(g, true, false, false, 2200);
      assert(!g.lifted && g.jolts == 0);
      // A held lift with a thumb on the glass still lasts.
      g = liftNoteTouch(LiftGate{}, 0);
      g = liftStep(g, true, true, false, 10);
      g = liftStep(g, true, true, false, 160);
      g = liftStep(g, true, true, false, 10 + LIFT_SUSTAIN_MS);
      assert(g.lifted);
      // Turned or tipped off the face it was timing, once still, is a lift.
      g = liftStep(LiftGate{}, true, false, true, 0);
      assert(g.lifted);
      g = liftStep(LiftGate{}, true, false, false, 0);
      assert(!g.lifted);
      // No sensor reads as lifted, as it always read as moving.
      assert(liftStep(LiftGate{}, false, false, false, 0).lifted);
    }

  }

  // Hold to sleep: a grace that shows nothing, a sweep that fills in steps
  // and counts 3, 2, 1, then full - measured from the menu opening.
  {
    assert(sleepHoldPhase(0) == SleepHoldPhase::Grace);
    assert(sleepHoldPhase(SLEEP_HOLD_GRACE_MS - 1) == SleepHoldPhase::Grace);
    assert(sleepHoldPhase(SLEEP_HOLD_GRACE_MS) == SleepHoldPhase::Sweeping);
    const uint32_t full = SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS;
    assert(sleepHoldPhase(full - 1) == SleepHoldPhase::Sweeping);
    assert(sleepHoldPhase(full) == SleepHoldPhase::Full);
    assert(sleepHoldPhase(full + 60000UL) == SleepHoldPhase::Full);

    assert(sleepHoldSteps(0) == 0);
    assert(sleepHoldSteps(SLEEP_HOLD_GRACE_MS) == 0);
    assert(sleepHoldSteps(SLEEP_HOLD_GRACE_MS + SLEEP_HOLD_SWEEP_MS / 2) ==
           SLEEP_HOLD_STEPS / 2);
    assert(sleepHoldSteps(full - 1) == SLEEP_HOLD_STEPS - 1);
    assert(sleepHoldSteps(full) == SLEEP_HOLD_STEPS);
    // Never goes backwards, so the frame key only moves forwards.
    uint8_t last = 0;
    for (uint32_t t = 0; t <= full + 100; t += 7) {
      const uint8_t steps = sleepHoldSteps(t);
      assert(steps >= last && steps <= SLEEP_HOLD_STEPS);
      last = steps;
    }

    // 3 through the grace and the first second, then 2, then 1, then 0 only
    // once the ring is full.
    assert(sleepHoldSecondsLeft(0) == 3);
    assert(sleepHoldSecondsLeft(SLEEP_HOLD_GRACE_MS + 999) == 3);
    assert(sleepHoldSecondsLeft(SLEEP_HOLD_GRACE_MS + 1000) == 2);
    assert(sleepHoldSecondsLeft(SLEEP_HOLD_GRACE_MS + 2000) == 1);
    assert(sleepHoldSecondsLeft(full - 1) == 1);
    assert(sleepHoldSecondsLeft(full) == 0);

    // The controller passes now - openedAt; across the millis() wrap that is
    // still the true elapsed time.
    const uint32_t openedAt = 0xFFFFFF00UL;
    const uint32_t now = openedAt + SLEEP_HOLD_GRACE_MS + 10;  // wraps
    assert(now < openedAt);
    assert(sleepHoldPhase(now - openedAt) == SleepHoldPhase::Sweeping);
    assert(sleepHoldSecondsLeft(now - openedAt) == 3);
  }

  // The panel's sleep: SLPIN only under a dark backlight, SLPOUT only after
  // the settle, and the frame sent again before the backlight may rise.
  {
    PanelSleep s;
    s.changedAt = 0;
    // Awake and settled: lit, nothing to send.
    PanelStep p = panelSleepStep(s, true, false, 1000);
    assert(p.action == PanelAction::None && p.backlightAllowed);
    // Asked to sleep while the fade is still lit: wait for the dark.
    p = panelSleepStep(s, false, false, 1000);
    assert(p.action == PanelAction::None && !p.next.asleep);
    p = panelSleepStep(s, false, true, 1000);
    assert(p.action == PanelAction::SleepIn && p.next.asleep);
    assert(!p.backlightAllowed);
    s = p.next;
    // Woken inside the 120 ms after SLPIN: SLPOUT has to wait.
    p = panelSleepStep(s, true, true, 1000 + PANEL_SLEEP_SETTLE_MS - 1);
    assert(p.action == PanelAction::None && !p.backlightAllowed);
    p = panelSleepStep(s, true, true, 1000 + PANEL_SLEEP_SETTLE_MS);
    assert(p.action == PanelAction::SleepOut && p.next.frameOwed);
    assert(!p.backlightAllowed);
    s = p.next;
    const uint32_t out = s.changedAt;
    // The frame written around the wake is not lit: nothing until settled,
    p = panelSleepStep(s, true, true, out + PANEL_SLEEP_SETTLE_MS - 1);
    assert(p.action == PanelAction::None && !p.backlightAllowed);
    // then the frame is sent again, still dark,
    p = panelSleepStep(s, true, true, out + PANEL_SLEEP_SETTLE_MS);
    assert(p.action == PanelAction::ResendFrame && !p.backlightAllowed);
    assert(!p.next.frameOwed);
    s = p.next;
    // and only after that may the backlight rise - and the frame goes once.
    p = panelSleepStep(s, true, true, out + PANEL_SLEEP_SETTLE_MS + 5);
    assert(p.action == PanelAction::None && p.backlightAllowed);

    // Sent back to sleep before the owed frame went: SLPIN clears the debt,
    // and the next wake owes a fresh one.
    PanelSleep w;
    w.frameOwed = true;
    w.changedAt = 0;
    p = panelSleepStep(w, false, true, PANEL_SLEEP_SETTLE_MS);
    assert(p.action == PanelAction::SleepIn && !p.next.frameOwed);

    // A dim never sleeps the panel, so it never owes a frame either.
    PanelSleep d;
    p = panelSleepStep(d, true, false, 50000);
    assert(p.action == PanelAction::None && p.backlightAllowed);

    // Across the millis() rollover the settle still holds.
    PanelSleep r;
    r.asleep = true;
    r.changedAt = UINT32_MAX - 10U;
    p = panelSleepStep(r, true, true, 50U);
    assert(p.action == PanelAction::None);
    p = panelSleepStep(r, true, true, PANEL_SLEEP_SETTLE_MS - 11U);
    assert(p.action == PanelAction::SleepOut);

    // Screen off no longer sleeps the panel: a dark glass still wants it
    // awake, so the sequence above never sends SLPIN and a wake from off is
    // lit at once, like a wake from dim.
    static_assert(!PANEL_SLEEPS_AT_SCREEN_OFF, "screen off keeps the panel awake");
    static_assert(panelWantedAwake(false) && panelWantedAwake(true), "");
    PanelSleep o;
    p = panelSleepStep(o, panelWantedAwake(true), true, 50000);
    assert(p.action == PanelAction::None && !p.next.asleep && p.backlightAllowed);
  }

  // Glass down to sleep. Outside a session the settled rest sleeps; with one
  // open it only darkens, once, and goes on to sleep if the session closes
  // while the cube still lies on its glass. Nothing is ever asked twice.
  {
    using G = GlassDownStep;
    assert(glassDownStep(false, true, false, false, G::None) == G::None);
    assert(glassDownStep(true, false, false, false, G::None) == G::None);
    assert(glassDownStep(true, true, false, false, G::None) == G::Sleep);
    assert(glassDownStep(true, true, false, true, G::None) == G::Sleep);
    // A refused sleep is the end of this rest: no retry at the loop rate.
    assert(glassDownStep(true, true, false, true, G::Sleep) == G::None);
    // A session open: darken, once, and never sleep.
    assert(glassDownStep(true, true, true, false, G::None) == G::Darken);
    assert(glassDownStep(true, true, true, false, G::Darken) == G::None);
    assert(glassDownStep(true, true, true, true, G::None) == G::None);
    // The held session closes on its timeout with the cube still face down.
    assert(glassDownStep(true, true, false, true, G::Darken) == G::Sleep);

    // The glass is read from the calibrated base, in either mounting, and
    // the factory map's glass is the axis restingFaceText() calls "glass".
    const int8_t base = defaultSideAxis(POMO_BREAK_SIDE);
    assert(restsOnGlass(static_cast<int8_t>(-base), base));
    assert(!restsOnGlass(base, base));
    assert(std::string(restingFaceText(static_cast<int8_t>(-base), base)) ==
           "glass");
    for (uint8_t side = 1; side <= POMO_ACTIVITY_SIDES; ++side) {
      assert(!restsOnGlass(defaultSideAxis(side), base));
    }
  }

  // Where a stopped loop was: every step, every screen and every view comes back
  // out of the two bytes exactly, and a record from before they existed - zero -
  // reads as unknown rather than as "setup on the boot screen".
  {
    assert(!loopWhereUnpack(0).known);
    for (uint8_t step = 0; step < LOOP_STEP_COUNT; ++step) {
      for (uint8_t state = 0; state < 64; ++state) {
        for (uint8_t view = 0; view < GLASS_VIEW_COUNT; ++view) {
          const LoopWhere w =
              loopWhereUnpack(loopWherePack(static_cast<LoopStep>(step), state, view));
          assert(w.known && static_cast<uint8_t>(w.step) == step &&
                 w.state == state && w.view == view);
        }
      }
    }
    // Each step has its own name, and none reads as unrecorded but None.
    for (uint8_t a = 1; a < LOOP_STEP_COUNT; ++a) {
      assert(strcmp(loopStepName(static_cast<LoopStep>(a)), "not recorded") != 0);
      for (uint8_t b = static_cast<uint8_t>(a + 1); b < LOOP_STEP_COUNT; ++b) {
        assert(strcmp(loopStepName(static_cast<LoopStep>(a)),
                      loopStepName(static_cast<LoopStep>(b))) != 0);
      }
    }
    // A slow pass is logged at once the first time, then at most once per gap;
    // a working pass never is.
    assert(!loopSlowPassLogged(LOOP_SLOW_PASS_MS - 1, false, 0));
    assert(loopSlowPassLogged(LOOP_SLOW_PASS_MS, false, 0));
    assert(!loopSlowPassLogged(5000, true, LOOP_SLOW_LOG_GAP_MS - 1));
    assert(loopSlowPassLogged(5000, true, LOOP_SLOW_LOG_GAP_MS));
    assert(LOOP_SLOW_PASS_MS * 10 < LOOP_WATCHDOG_MS);
  }
}
