// Host tests for CoreTimer.h, one of the topic headers CoreLogic.h includes.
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

void testTimer() {
  // millis() subtraction must remain correct across the 32-bit rollover.
  assert(!elapsedMs(3U, UINT32_MAX - 5U, 10U));
  assert(elapsedMs(4U, UINT32_MAX - 5U, 10U));
  // A stamp taken after the pass's now reads as just begun, not as finished.
  assert(elapsedSince(1000U, 1040U) == 0U);
  assert(elapsedSince(1040U, 1000U) == 40U);
  assert(elapsedSince(4U, UINT32_MAX - 5U) == 10U);
  assert(elapsedSince(UINT32_MAX - 5U, 4U) == 0U);

  // Countdown display rounds partial seconds up and clamps at completion.
  assert(timerDisplaySeconds(0, 1500) == 2);
  assert(timerDisplaySeconds(500, 1500) == 1);
  assert(timerDisplaySeconds(1500, 1500) == 0);
  assert(timerComplete(1500, 1500));
  assert(!timerComplete(1499, 1500));

  // Open timers count upward; their ring cycles once per hour.
  assert(timerDisplaySeconds(61500, 0) == 61);
  assert(fabsf(timerProgress(1800000, 0) - 0.5f) < 0.0001f);
  assert(fabsf(timerProgress(750, 1500) - 0.5f) < 0.0001f);
  assert(timerProgress(2000, 1500) == 1.0f);

  {
    // Today, yesterday, the day before, and so on backwards.
    const uint32_t threeInARow[] = {3600, 3600, 3600, 0, 3600};
    assert(streakLength(threeInARow, 5) == 3);

    // Nothing tracked yet today, but yesterday counts: the streak stands until
    // a whole day passes without work, rather than resetting every midnight.
    const uint32_t notYetToday[] = {0, 3600, 3600, 0};
    assert(streakLength(notYetToday, 4) == 2);

    // Two clear days ends it.
    const uint32_t broken[] = {0, 0, 3600, 3600};
    assert(streakLength(broken, 4) == 0);

    // A cube knocked onto a side for a moment is not a day of focus.
    const uint32_t brushed[] = {30, 3600, 3600};
    assert(streakLength(brushed, 3) == 2);
    const uint32_t justEnough[] = {STREAK_MIN_SECONDS, 3600};
    assert(streakLength(justEnough, 2) == 2);

    // A run that fills the window reports the window, not one past it.
    uint32_t full[STREAK_WINDOW_DAYS];
    for (uint16_t day = 0; day < STREAK_WINDOW_DAYS; ++day) full[day] = 3600;
    assert(streakLength(full, STREAK_WINDOW_DAYS) == STREAK_WINDOW_DAYS);

    const uint32_t nothing[] = {0};
    assert(streakLength(nothing, 1) == 0);
    assert(streakLength(nothing, 0) == 0);
    assert(streakLength(nullptr, 4) == 0);

    // Recovery: the window holds while someone is joined, and back-off keeps
    // the radio on only long enough to try.
    assert(!recoveryWindowOver(RECOVERY_WINDOW_MS - 1, false));
    assert(recoveryWindowOver(RECOVERY_WINDOW_MS, false));
    assert(!recoveryWindowOver(RECOVERY_WINDOW_MS * 3, true));
    assert(recoveryAttemptRunning(0, 1));
    assert(!recoveryAttemptRunning(RECOVERY_ATTEMPT_MS, 2));
    // One or two networks keep the 45 s the cube always had; each further one
    // adds its stage, and four still end long before the next retry.
    assert(recoveryAttemptMs(1) == RECOVERY_ATTEMPT_MS);
    assert(recoveryAttemptMs(3) == RECOVERY_ATTEMPT_MS + STATION_STAGE_MS);
    assert(recoveryAttemptRunning(RECOVERY_ATTEMPT_MS, 4));
    assert(!recoveryAttemptRunning(RECOVERY_ATTEMPT_MS + 2 * STATION_STAGE_MS, 4));
    assert(!recoveryRetryDue(RECOVERY_BACKOFF_MS - 1));
    assert(recoveryRetryDue(RECOVERY_BACKOFF_MS));
    static_assert(RECOVERY_ATTEMPT_MS < RECOVERY_BACKOFF_MS,
                  "an attempt must end before the next one is due");

    // Overtime is offered after a minute, kept in the whole minutes the pill
    // shows - 2m 05s on the glass reads "Keep +2m" and must file 120 s, not
    // 125 - and capped.
    assert(!overtimeOffered(OVERTIME_OFFER_MS - 1));
    assert(overtimeOffered(OVERTIME_OFFER_MS));
    assert(overtimeKeptSeconds(125000) == 120);
    assert(overtimeKeptSeconds(59999) == 0);
    assert(overtimeKeptSeconds(OVERTIME_MAX_MS * 4) == OVERTIME_MAX_MS / 1000UL);
    // A press in the first second after "+5 minutes" becomes Keep was aimed
    // at "+5 minutes", so the new job ignores it.
    assert(!overtimeSwapGuard(OVERTIME_OFFER_MS - 1));
    assert(overtimeSwapGuard(OVERTIME_OFFER_MS));
    assert(overtimeSwapGuard(OVERTIME_OFFER_MS + OVERTIME_SWAP_GUARD_MS - 1));
    assert(!overtimeSwapGuard(OVERTIME_OFFER_MS + OVERTIME_SWAP_GUARD_MS));
    // The completion face does not time the session out before overtime has
    // run to its cap; elsewhere the owner's timeout stands.
    assert(sessionIdleTimeoutMs(30UL * 60000UL, true) == OVERTIME_MAX_MS);
    assert(sessionIdleTimeoutMs(30UL * 60000UL, false) == 30UL * 60000UL);
    assert(sessionIdleTimeoutMs(120UL * 60000UL, true) == 120UL * 60000UL);
    {
      char keep[16] = {};
      overtimeKeepText(12UL * 60000UL + 59000UL, keep, sizeof(keep));
      assert(strcmp(keep, "Keep +12m") == 0);
      overtimeKeepText(OVERTIME_MAX_MS * 4, keep, sizeof(keep));
      assert(strcmp(keep, "Keep +99m") == 0);
    }

    // The week count ignores order and looks only seven days back.
    const uint32_t gappy[] = {600, 0, 600, 600, 30, 600, 600, 600, 600};
    assert(daysWithFocus(gappy, 9) == 5);
    assert(daysWithFocus(gappy, 3) == 2);
    assert(daysWithFocus(nullptr, 9) == 0);
    assert(daysWithFocus(full, STREAK_WINDOW_DAYS) == STREAK_WEEK_DAYS);
  }

  {
    // The digits on the timer face, which the cube and the dashboard both draw
    // and which the dashboard's script re-implements in JavaScript to step its
    // own local ticks. Pinning the boundaries here is what keeps that copy
    // honest: the point the string gains a third pair, and the point it must
    // not gain one early.
    char text[TIMER_DIGITS_SIZE];
    timerDigitsText(0, text, sizeof(text));
    assert(strcmp(text, "00:00") == 0);
    timerDigitsText(9, text, sizeof(text));
    assert(strcmp(text, "00:09") == 0);
    timerDigitsText(60, text, sizeof(text));
    assert(strcmp(text, "01:00") == 0);
    timerDigitsText(25 * 60, text, sizeof(text));
    assert(strcmp(text, "25:00") == 0);
    // The last second that fits in MM:SS, and the first that does not. The
    // renderer steps the face down a size on the longer string, and the
    // dashboard steps its own type down on the same test - a string of more
    // than five characters.
    timerDigitsText(3599, text, sizeof(text));
    assert(strcmp(text, "59:59") == 0);
    assert(strlen(text) == 5);
    timerDigitsText(3600, text, sizeof(text));
    assert(strcmp(text, "01:00:00") == 0);
    assert(strlen(text) > 5);
    timerDigitsText(3661, text, sizeof(text));
    assert(strcmp(text, "01:01:01") == 0);
    // The widest string the buffer has to hold: a session left running for
    // more than a day still has to fit, not truncate.
    timerDigitsText(99 * 3600 + 59 * 60 + 59, text, sizeof(text));
    assert(strcmp(text, "99:59:59") == 0);
  }

  // -------------------------------------------------------------------------
  // The finished screens' backlight
  // -------------------------------------------------------------------------
  {
    const uint8_t active = 160;
    const uint8_t low = completionLowBacklight(active);
    assert(low == 40);
    // The bell: three pulses to full, each falling back to the low level.
    for (uint8_t p = 0; p < COMPLETION_PULSES; ++p) {
      const uint32_t at = p * COMPLETION_PULSE_MS;
      assert(completionBacklight(at, at, active) == 255);
      assert(completionBacklight(at + COMPLETION_PULSE_HIGH_MS - 1, at, active) == 255);
      assert(completionBacklight(at + COMPLETION_PULSE_HIGH_MS, at, active) == low);
    }
    // The breath swings between low and the owner's level, never above it.
    for (uint32_t t = COMPLETION_BELL_MS; t < COMPLETION_CALM_MS; t += 250) {
      const uint8_t level = completionBacklight(t, t, active);
      assert(level == active || level == low);
    }
    assert(completionBacklight(COMPLETION_BREATH_MS * 2, COMPLETION_BREATH_MS * 2,
                               active) == active);
    assert(completionBacklight(COMPLETION_BREATH_MS * 2 + COMPLETION_BREATH_HIGH_MS,
                               COMPLETION_BREATH_MS * 2 + COMPLETION_BREATH_HIGH_MS,
                               active) == low);
    // A press restarts the calm period without ringing the bell again.
    assert(completionBacklight(90000UL, 0, active) == active);
    // Unanswered: rests at active and rings once a minute.
    assert(completionBacklight(COMPLETION_CALM_MS, COMPLETION_CALM_MS, active) == 255);
    assert(completionBacklight(COMPLETION_CALM_MS + COMPLETION_BELL_MS,
                               COMPLETION_CALM_MS + COMPLETION_BELL_MS, active) == active);
    const uint32_t next = COMPLETION_CALM_MS + COMPLETION_FLASH_PERIOD_MS;
    assert(completionBacklight(next, next, active) == 255);
    assert(completionBacklight(next + COMPLETION_PULSE_HIGH_MS,
                               next + COMPLETION_PULSE_HIGH_MS, active) == low);
    // A dark room's cube is floored, and the floor never brightens it.
    assert(completionLowBacklight(10) == COMPLETION_LOW_FLOOR);
    assert(completionLowBacklight(COMPLETION_LOW_FLOOR - 1) == COMPLETION_LOW_FLOOR - 1);
    assert(completionLowBacklight(255) == 63);
  }

  // -------------------------------------------------------------------------
  // Extending a finished Pomodoro
  // -------------------------------------------------------------------------
  // Five minutes, and a fresh countdown rather than a bump to one already at
  // its target - so the button can never be pressed into a timer that is
  // already complete and bounces straight back to the prompt.
  // -------------------------------------------------------------------------
  // The open-ended timer's orbiting pip
  // -------------------------------------------------------------------------
  // One revolution a minute, and - the whole point - never a value that a
  // filling ring would read as "nearly complete". The old open-ended branch of
  // timerProgress() reached 0.98 at 59 minutes, which is what made a running
  // timer look like a finished one.
  assert(orbitPhase(0) == 0.0f);
  assert(orbitPhase(30000) == 0.5f);
  assert(orbitPhase(59999) > 0.999f);
  // Wraps rather than saturating, so the mark keeps moving for as long as the
  // timer runs.
  assert(orbitPhase(60000) == 0.0f);
  assert(orbitPhase(90000) == 0.5f);
  assert(orbitPhase(3600000UL - 1000UL) == orbitPhase(59000));
  // An hour in, the pip is where it was a minute in - a position, not a level.
  assert(orbitPhase(3660000UL) == orbitPhase(60000UL));
  // Always a legal fraction of a turn, at every point across a long timer.
  for (uint32_t ms = 0; ms < 7200000UL; ms += 997UL) {
    const float phase = orbitPhase(ms);
    assert(phase >= 0.0f && phase < 1.0f);
  }

  assert(extensionTargetMs() == 5UL * 60000UL);
  assert(!timerComplete(0, extensionTargetMs()));
  assert(timerDisplaySeconds(0, extensionTargetMs()) == 300);
  assert(timerComplete(extensionTargetMs(), extensionTargetMs()));

  // Where a lifted timer has come to rest (liftedRest). Arguments: setDown,
  // side, timerSide, awayWindowPassed.
  {
    // Set back down on its own face inside the window: it resumes.
    assert(liftedRest(true, 1, 1, false) == LiftedRest::Resume);
    // Held still in the hand on its own face - the reading that used to resume
    // a timer still being looked at - holds the pause, and so does every other
    // face in the hand, the break side under an upturned glass included.
    assert(liftedRest(false, 1, 1, false) == LiftedRest::Held);
    assert(liftedRest(false, POMO_BREAK_SIDE, 1, false) == LiftedRest::Held);
    assert(liftedRest(false, 1, 1, true) == LiftedRest::Held);
    assert(liftedRest(true, 0, 1, false) == LiftedRest::Held);
    // Set down on another face, window or not: a turn.
    assert(liftedRest(true, 2, 1, false) == LiftedRest::OtherSide);
    assert(liftedRest(true, POMO_BREAK_SIDE, 1, true) == LiftedRest::OtherSide);
    // Back on its own face after the window: asked, not resumed.
    assert(liftedRest(true, 1, 1, true) == LiftedRest::Away);

    // A break started from the Pomodoro complete pill over side 2 owns side 2
    // as well as the break side: picked up to press the pill and set back on
    // side 2, it carries on rather than turning to side 2's activity.
    assert(onOwnFace(2, POMO_BREAK_SIDE, 2));
    assert(onOwnFace(POMO_BREAK_SIDE, POMO_BREAK_SIDE, 2));
    assert(!onOwnFace(3, POMO_BREAK_SIDE, 2));
    assert(!onOwnFace(0, POMO_BREAK_SIDE, 2));
    assert(!onOwnFace(2, POMO_BREAK_SIDE));
    assert(liftedRest(true, 2, POMO_BREAK_SIDE, false, 2) == LiftedRest::Resume);
    assert(liftedRest(true, POMO_BREAK_SIDE, POMO_BREAK_SIDE, false, 2) ==
           LiftedRest::Resume);
    assert(liftedRest(true, 3, POMO_BREAK_SIDE, false, 2) == LiftedRest::OtherSide);
    assert(liftedRest(false, 2, POMO_BREAK_SIDE, false, 2) == LiftedRest::Held);
    // A break from the break side owns that side alone, as before.
    assert(liftedRest(true, 2, POMO_BREAK_SIDE, false) == LiftedRest::OtherSide);
  }

  // Break over on the side the break was resting on (breakOverHolds): the
  // cube is already there, so nothing starts until it has been lifted.
  {
    assert(breakOverHolds(2, 2, false));
    assert(!breakOverHolds(2, 2, true));
    assert(!breakOverHolds(2, 3, false));
    assert(!breakOverHolds(0, 2, false));
  }

  // The offer a paused timer makes when the cube is set down on another face.
  // Arguments: holdingTimer, setDown, restingSide, timerSide, restingSideEnabled.
  {
    // The one true case: an established timer for side 1, cube at rest on an
    // enabled side 2.
    assert(offersSideStart(true, true, 2, 1, true));

    // Nothing to offer against. A provisional timer has not earned a place in
    // history, so closing it would discard it rather than write it - the press
    // must never be able to reach that.
    assert(!offersSideStart(false, true, 2, 1, true));

    // In the hand, or on a face no calibration answers to. Both report
    // setDown=false - a cube held up to read reads still, glass-up, on the
    // break side, and is still not set down - so held time can never be handed to an activity
    // by a press on a screen that is describing a cube in mid-air.
    assert(!offersSideStart(true, false, 2, 1, true));
    assert(!offersSideStart(true, false, 0, 1, true));
    assert(!offersSideStart(true, true, 0, 1, true));

    // The timer's own face is resumed, never offered - offering it would ask
    // whether to close a timer that nothing has stopped.
    assert(!offersSideStart(true, true, 1, 1, true));

    // A switched-off face would close the held timer and start nothing.
    assert(!offersSideStart(true, true, 3, 1, false));

    // The break side has no ActivityConfig to be enabled, and is offered anyway:
    // its press opens break selection, which is still something to start.
    assert(offersSideStart(true, true, POMO_BREAK_SIDE, 1, false));
    // Including from a break already running on the base, which is the same
    // face and so is still not offered.
    assert(!offersSideStart(true, true, POMO_BREAK_SIDE, POMO_BREAK_SIDE, false));
    // And a break running on the base offers an enabled activity face normally.
    assert(offersSideStart(true, true, 4, POMO_BREAK_SIDE, true));
    // Except the work side a pill-started break was resting on: that is the
    // break's own face, and offering it would close the break.
    assert(!offersSideStart(true, true, 4, POMO_BREAK_SIDE, true, 4));
    assert(offersSideStart(true, true, 3, POMO_BREAK_SIDE, true, 4));

    // Every activity face behaves the same way, so the rule cannot be right for
    // the side it was written against and wrong for the other three.
    for (uint8_t resting = 1; resting <= POMO_ACTIVITY_SIDES; ++resting) {
      for (uint8_t timer = 1; timer <= POMO_ACTIVITY_SIDES; ++timer) {
        assert(offersSideStart(true, true, resting, timer, true) ==
               (resting != timer));
        assert(!offersSideStart(true, true, resting, timer, false));
      }
    }
  }

  // Batch D, item 6: the break side keeps its promises.
  {
    // H1: the owed long break is offered first, and the presets follow
    // without repeating it.
    const uint16_t presets[4] = {5, 10, 15, 20};
    uint16_t choices[4] = {};
    assert(breakChoices(presets, false, 15, choices) == BREAK_CHOICE_NONE);
    assert(choices[0] == 5 && choices[1] == 10 && choices[2] == 15 && choices[3] == 20);
    assert(breakChoices(presets, true, 15, choices) == 0);
    assert(choices[0] == 15 && choices[1] == 5 && choices[2] == 10 && choices[3] == 20);
    assert(breakChoices(presets, true, 30, choices) == 0);
    assert(choices[0] == 30 && choices[1] == 5 && choices[2] == 10 && choices[3] == 15);
    // Taking a break at least as long as the long one settles the cycle.
    assert(breakSettlesCycle(true, 15, 15));
    assert(breakSettlesCycle(true, 20, 15));
    assert(!breakSettlesCycle(true, 10, 15));
    assert(!breakSettlesCycle(false, 30, 15));
  }

  // Batch D, item 8: a glass everyone can read.
  {
    // A side colour must carry ink text and read as text on ink: a dark pick
    // is lightened, a shipped accent is left alone.
    const uint16_t navy = 0x0010;
    const uint16_t lifted = readableAccentRgb565(navy, T_INK, T_PAPER);
    assert(lifted != navy);
    assert(luminanceRgb565(lifted) >= minAccentLuminance(T_INK));
    for (uint8_t i = 0; i < 4; ++i) {
      assert(readableAccentRgb565(T_SIDE_DEFAULTS[i], T_INK, T_PAPER) == T_SIDE_DEFAULTS[i]);
    }
    assert(readableAccentRgb565(lifted, T_INK, T_PAPER) == lifted);

    // A8: side 1 no longer ships the break's mint, and no default is the
    // break colour at all.
    assert(T_SIDE_DEFAULTS[0] == T_APRICOT);
    assert(hex24ToRgb565(0xFFCE94) == T_APRICOT);
    for (uint8_t i = 0; i < 4; ++i) assert(T_SIDE_DEFAULTS[i] != T_ACCENT_BREAK);
    for (uint32_t c = 0; c < 65536; c += 97) {
      const uint16_t r = readableAccentRgb565(static_cast<uint16_t>(c), T_INK, T_PAPER);
      assert(luminanceRgb565(r) >= minAccentLuminance(T_INK));
    }

    // The timer's brightness is a level, not on or off.
    assert(timerDimTarget(TIMER_LEVEL_DIM, 200, 12) == 12);
    assert(timerDimTarget(TIMER_LEVEL_QUARTER, 200, 12) == 50);
    assert(timerDimTarget(TIMER_LEVEL_HALF, 200, 12) == 100);
    assert(timerDimTarget(TIMER_LEVEL_FULL, 200, 12) == 200);
    // Never brighter than active, never darker than the dim level.
    assert(timerDimTarget(TIMER_LEVEL_QUARTER, 30, 12) == 12);
    assert(timerDimTarget(9, 200, 12) == 12);

    // The switch offer waits for the provisional threshold, longer, or a press.
    assert(offerWaitMs(0, 3) == 3000UL);
    assert(offerWaitMs(10, 3) == 10000UL);
    assert(offerWaitMs(SWITCH_WAIT_NEVER, 3) == UINT32_MAX);
  }

  // One countdown on a turn (E0). The running face holds still in the hand
  // for the grace, and only for a timer the lift paused while it ran.
  {
    assert(turnGraceHoldsFace(true, 0));
    assert(turnGraceHoldsFace(true, TURN_GRACE_MS - 1));
    assert(!turnGraceHoldsFace(true, TURN_GRACE_MS));
    // A tap-paused timer lifted is already on its paused face.
    assert(!turnGraceHoldsFace(false, 0));
    // The grace is short enough that a turn is over inside it, and no longer
    // than the shortest provisional threshold the form allows plus a beat.
    assert(TURN_GRACE_MS >= 1000 && TURN_GRACE_MS <= 2000);

    // Landing on another face: a lift-paused timer counts, a tap-paused one
    // asks, and "Only when I press Start" asks for both.
    const uint32_t usual = offerWaitMs(0, 3);
    assert(turnLanding(true, true, usual) == TurnLanding::Count);
    assert(turnLanding(true, false, usual) == TurnLanding::Ask);
    assert(turnLanding(true, true, offerWaitMs(SWITCH_WAIT_NEVER, 3)) ==
           TurnLanding::Ask);
    assert(turnLanding(true, true, offerWaitMs(30, 3)) == TurnLanding::Count);
    // Nothing offered - the timer's own face, a side switched off, the air.
    assert(turnLanding(false, true, usual) == TurnLanding::None);
    assert(turnLanding(false, false, usual) == TurnLanding::None);

    // Only the count running out closes the held timer; a tap or a lift gives
    // it back, held or lift-paused, and the end of the session closes it.
    assert(heldTimerFate(TurnEvent::CountDone) == HeldFate::CloseSwitched);
    assert(heldTimerFate(TurnEvent::Tapped) == HeldFate::BackHeld);
    assert(heldTimerFate(TurnEvent::Lifted) == HeldFate::BackLifted);
    assert(heldTimerFate(TurnEvent::SessionEnded) == HeldFate::CloseWithSession);

    // The switched record ends at the lift: a three-second count on a cube
    // lifted 1.4 s before landing ends 4 s back, in whole seconds.
    assert(heldEndBackdateSeconds(4400) == 4);
    assert(heldEndBackdateSeconds(999) == 0);
  }

  // A finished screen left in the hand comes back when the cube lands on the
  // side it waits on, and only then.
  {
    assert(owedPromptSide(OwedPrompt::PomodoroComplete, 2) == 2);
    assert(owedPromptSide(OwedPrompt::BreakComplete, 2) == POMO_BREAK_SIDE);
    assert(owedPromptSide(OwedPrompt::None, 2) == 0);
    // Lifted from Writing's finished screen and set back on Writing.
    assert(landsOnOwedPrompt(OwedPrompt::PomodoroComplete, 2, 2));
    // Lifted and set on the base: the break side's own flow, not the prompt.
    assert(!landsOnOwedPrompt(OwedPrompt::PomodoroComplete, 2, POMO_BREAK_SIDE));
    // Another activity is a real answer.
    assert(!landsOnOwedPrompt(OwedPrompt::PomodoroComplete, 2, 3));
    // A finished break set back on the base waits again.
    assert(landsOnOwedPrompt(OwedPrompt::BreakComplete, POMO_BREAK_SIDE,
                             POMO_BREAK_SIDE));
    assert(!landsOnOwedPrompt(OwedPrompt::BreakComplete, POMO_BREAK_SIDE, 1));
    // Nothing owed, nothing restored - the ordinary landing on any side.
    assert(!landsOnOwedPrompt(OwedPrompt::None, 0, 0));
    assert(!landsOnOwedPrompt(OwedPrompt::None, 2, 2));
    assert(!landsOnOwedPrompt(OwedPrompt::PomodoroComplete, 0, 0));
  }

  // Batch D, item 11: gentle start.
  {
    assert(gentleStartMinutes(true, false, 25) == GENTLE_START_MINUTES);
    assert(gentleStartMinutes(true, true, 25) == 0);   // once per session
    assert(gentleStartMinutes(false, false, 25) == 0);
    assert(gentleStartMinutes(true, false, 10) == 0);  // nothing to ease into
    assert(gentleStartMinutes(true, false, 8) == 0);
    assert(gentleOffersMore(10, 25));
    assert(gentleOffersMore(20, 25));
    assert(!gentleOffersMore(30, 25));
    assert(!gentleOffersMore(25, 25));
    assert(sideFlag(0x05, 1) && !sideFlag(0x05, 2) && sideFlag(0x05, 3));
    assert(!sideFlag(0xFF, 0) && !sideFlag(0xFF, 5));
  }

  // A tap on the starting count holds the next start back: nothing at all for
  // the hold, then any other side, and the cancelled side once lifted.
  {
    assert(!cancelHoldsStart(0, 0, false, 2));
    assert(cancelHoldsStart(2, 0, false, 3));
    assert(cancelHoldsStart(2, PROVISIONAL_CANCEL_HOLD_MS - 1, true, 3));
    assert(!cancelHoldsStart(2, PROVISIONAL_CANCEL_HOLD_MS, false, 3));
    assert(cancelHoldsStart(2, PROVISIONAL_CANCEL_HOLD_MS, false, 2));
    assert(cancelHoldsStart(2, 60000, false, 2));
    assert(!cancelHoldsStart(2, PROVISIONAL_CANCEL_HOLD_MS, true, 2));
  }

  // -------------------------------------------------------------------------
  // B8: pulse, dim or rest; daily windows; the stagger; outside a session
  // -------------------------------------------------------------------------
  {
    // Windows, across midnight and not.
    assert(withinDailyWindow(23 * 60, 22 * 60, 7 * 60));
    assert(withinDailyWindow(0, 22 * 60, 7 * 60));
    assert(withinDailyWindow(22 * 60, 22 * 60, 7 * 60));
    assert(withinDailyWindow(7 * 60 - 1, 22 * 60, 7 * 60));
    assert(!withinDailyWindow(7 * 60, 22 * 60, 7 * 60));
    assert(!withinDailyWindow(22 * 60 - 1, 22 * 60, 7 * 60));
    assert(!withinDailyWindow(12 * 60, 22 * 60, 7 * 60));
    assert(withinDailyWindow(9 * 60, 9 * 60, 17 * 60 + 30));
    assert(!withinDailyWindow(17 * 60 + 30, 9 * 60, 17 * 60 + 30));
    assert(!withinDailyWindow(8 * 60 + 59, 9 * 60, 17 * 60 + 30));
    // Equal ends describe no hours at all.
    for (uint16_t m = 0; m < MINUTES_PER_DAY; m += 7) {
      assert(!withinDailyWindow(m, 600, 600));
    }
    // No clock, no window; off, no window.
    assert(!dailyWindowNow(true, 22 * 60, 7 * 60, MINUTE_OF_DAY_UNKNOWN));
    assert(!dailyWindowNow(false, 22 * 60, 7 * 60, 23 * 60));
    assert(!dailyWindowNow(true, 22 * 60, 7 * 60, 24 * 60));
    assert(dailyWindowNow(true, 22 * 60, 7 * 60, 23 * 60));

    const uint16_t qs = 22 * 60, qe = 7 * 60;
    // The default finish: calm for two minutes, then a bell each minute.
    assert(finishCue(0, false, false, qs, qe, 23 * 60) == FinishCue::Rest);
    assert(finishCue(COMPLETION_CALM_MS - 1, false, false, qs, qe, 600) ==
           FinishCue::Rest);
    assert(finishCue(COMPLETION_CALM_MS, false, false, qs, qe, 600) ==
           FinishCue::Pulse);
    // Insistent: the bell from the first minute.
    assert(finishCue(59999UL, true, false, qs, qe, 600) == FinishCue::Rest);
    assert(finishCue(60000UL, true, false, qs, qe, 600) == FinishCue::Pulse);
    // Quiet hours dim at every minute inside the window, across midnight,
    // whether insistent or not - and do nothing without a clock.
    for (int16_t minute : {int16_t(22 * 60), int16_t(23 * 60 + 59), int16_t(0),
                           int16_t(3 * 60), int16_t(7 * 60 - 1)}) {
      for (uint32_t waited : {0UL, 60000UL, 600000UL}) {
        assert(finishCue(waited, false, true, qs, qe, minute) ==
               FinishCue::Dim);
        assert(finishCue(waited, true, true, qs, qe, minute) == FinishCue::Dim);
      }
    }
    assert(finishCue(600000UL, false, true, qs, qe, 7 * 60) == FinishCue::Pulse);
    assert(finishCue(600000UL, false, true, qs, qe, 21 * 60) ==
           FinishCue::Pulse);
    assert(finishCue(600000UL, false, true, qs, qe, MINUTE_OF_DAY_UNKNOWN) ==
           FinishCue::Pulse);
    assert(finishCue(0, true, true, qs, qe, MINUTE_OF_DAY_UNKNOWN) ==
           FinishCue::Rest);

    // The backlight for each cue.
    const uint8_t active = 160, rest = 12, dim = 12;
    // The opening bell rings even in quiet hours.
    assert(finishBacklight(0, 0, FinishCue::Dim, false, active, rest, dim) ==
           255);
    assert(finishBacklight(COMPLETION_BELL_MS, COMPLETION_BELL_MS,
                           FinishCue::Dim, false, active, rest, dim) == dim);
    // A dim level above active is held to active.
    assert(finishBacklight(COMPLETION_BELL_MS, COMPLETION_BELL_MS,
                           FinishCue::Dim, false, 10, 10, 30) == 10);
    // Insistent rings at one minute, rests after the bell, rings at two.
    assert(finishBacklight(60000UL, 60000UL, FinishCue::Pulse, true, active,
                           rest, dim) == 255);
    assert(finishBacklight(60000UL + COMPLETION_BELL_MS,
                           60000UL + COMPLETION_BELL_MS, FinishCue::Pulse, true,
                           active, rest, dim) == rest);
    assert(finishBacklight(120000UL, 120000UL, FinishCue::Pulse, true, active,
                           rest, dim) == 255);
    // The plain curve is the old one exactly.
    for (uint32_t t = 0; t < 400000UL; t += 250) {
      const FinishCue cue =
          finishCue(t, false, false, qs, qe, MINUTE_OF_DAY_UNKNOWN);
      assert(finishBacklight(t, t, cue, false, active, rest, rest) ==
             completionBacklight(t, t, active, rest));
    }

    // The stagger: walk each named rhythm through eight hours of tracked work
    // with the controller's own arithmetic, and no two of the three come due
    // within two and a half minutes of each other.
    for (uint8_t c = 0; c < REMINDER_CADENCE_COUNT; ++c) {
      uint32_t lag[LIFE_SUPPORT_FIXED_KINDS];
      uint32_t elapsed[LIFE_SUPPORT_FIXED_KINDS] = {0, 0, 0};
      uint32_t lastDue[LIFE_SUPPORT_FIXED_KINDS] = {0, 0, 0};
      bool seen[LIFE_SUPPORT_FIXED_KINDS] = {false, false, false};
      for (uint8_t k = 0; k < LIFE_SUPPORT_FIXED_KINDS; ++k) {
        lag[k] = lifeSupportStaggerMs(k);
      }
      const uint32_t step = 10000UL;
      uint8_t dueCount = 0;
      for (uint32_t t = step; t <= 8UL * 3600000UL; t += step) {
        for (uint8_t k = 0; k < LIFE_SUPPORT_FIXED_KINDS; ++k) {
          const uint32_t paid = step - lifeSupportPastLag(lag[k], step);
          lag[k] -= paid;
          elapsed[k] += step - paid;
          if (lifeSupportDue(elapsed[k],
                             REMINDER_CADENCES[c].intervalMinutes[k])) {
            elapsed[k] = 0;
            for (uint8_t o = 0; o < LIFE_SUPPORT_FIXED_KINDS; ++o) {
              if (o != k && seen[o]) {
                assert(t - lastDue[o] >= LIFE_SUPPORT_MIN_SEPARATION_MS);
              }
            }
            lastDue[k] = t;
            seen[k] = true;
            ++dueCount;
          }
        }
      }
      assert(dueCount > 10);
    }
    // The lag delays only the first round, and only the staggered two.
    assert(lifeSupportStaggerMs(lifeSupportIndex(LifeSupportKind::Stretch)) ==
           0);
    assert(lifeSupportStaggerMs(lifeSupportIndex(LifeSupportKind::Manual)) ==
           0);
    assert(lifeSupportStaggerMs(LIFE_SUPPORT_NONE) == 0);
    assert(lifeSupportPastLag(0, 500) == 500);
    assert(lifeSupportPastLag(300, 500) == 200);
    assert(lifeSupportPastLag(800, 500) == 0);

    // Outside a session: opted in, no session, on standby, inside the hours,
    // with a clock. Any one missing counts nothing.
    const uint16_t ws = WORKDAY_START_DEFAULT, we = WORKDAY_END_DEFAULT;
    assert(remindersCountOutside(true, false, true, ws, we, 10 * 60));
    assert(!remindersCountOutside(false, false, true, ws, we, 10 * 60));
    assert(!remindersCountOutside(true, true, true, ws, we, 10 * 60));
    assert(!remindersCountOutside(true, false, false, ws, we, 10 * 60));
    assert(!remindersCountOutside(true, false, true, ws, we, 8 * 60));
    assert(!remindersCountOutside(true, false, true, ws, we, 17 * 60 + 30));
    assert(!remindersCountOutside(true, false, true, ws, we,
                                  MINUTE_OF_DAY_UNKNOWN));
    // A night shift's hours run across midnight like quiet hours do.
    assert(remindersCountOutside(true, false, true, 22 * 60, 6 * 60, 2 * 60));

    // The screen break stands for its own time; the rest share one.
    assert(lifeSupportShowSecondsFor(
               lifeSupportIndex(LifeSupportKind::Screen), 10, 20) == 20);
    assert(lifeSupportShowSecondsFor(
               lifeSupportIndex(LifeSupportKind::Hydration), 10, 20) == 10);
    assert(lifeSupportShowSecondsFor(
               lifeSupportIndex(LifeSupportKind::Manual), 10, 20) == 10);

    // Times of day from an <input type='time'>.
    assert(parseMinuteOfDay("22:00", 1) == 22 * 60);
    assert(parseMinuteOfDay("07:05", 1) == 7 * 60 + 5);
    assert(parseMinuteOfDay("00:00", 1) == 0);
    assert(parseMinuteOfDay("23:59", 1) == 1439);
    assert(parseMinuteOfDay("23:59:30", 1) == 1439);
    assert(parseMinuteOfDay("24:00", 1) == 1);
    assert(parseMinuteOfDay("12:60", 1) == 1);
    assert(parseMinuteOfDay("7:05", 1) == 1);
    assert(parseMinuteOfDay("", 1) == 1);
    assert(parseMinuteOfDay("ab:cd", 1) == 1);
    assert(parseMinuteOfDay("12:345", 1) == 1);
    assert(parseMinuteOfDay("12:30pm", 1) == 1);
    assert(parseMinuteOfDay(nullptr, 1) == 1);
    char hhmm[6];
    formatMinuteOfDay(17 * 60 + 30, hhmm, sizeof(hhmm));
    assert(strcmp(hhmm, "17:30") == 0);
    formatMinuteOfDay(5, hhmm, sizeof(hhmm));
    assert(strcmp(hhmm, "00:05") == 0);
    formatMinuteOfDay(5000, hhmm, sizeof(hhmm));
    assert(strcmp(hhmm, "00:00") == 0);
    for (uint16_t m = 0; m < MINUTES_PER_DAY; ++m) {
      formatMinuteOfDay(m, hhmm, sizeof(hhmm));
      assert(parseMinuteOfDay(hhmm, 9999) == m);
    }

    // The idle guard's presets all survive the save path's clamp (A22).
    for (uint16_t preset : {uint16_t(30), uint16_t(45)}) {
      assert(heldIdleGuardMinutes(preset) == preset);
    }
  }

  // Lessons: two uses each, saturating, and each lesson in its own bits.
  {
    uint16_t t = 0;
    assert(!lessonLearned(t, Lesson::Glance));
    t = noteLessonUse(t, Lesson::Glance);
    assert(lessonUses(t, Lesson::Glance) == 1 && !lessonLearned(t, Lesson::Glance));
    t = noteLessonUse(t, Lesson::Glance);
    assert(lessonLearned(t, Lesson::Glance));
    // Saturates: a third use leaves the word alone, so NVS is not written.
    assert(noteLessonUse(t, Lesson::Glance) == t);
    // Neighbours untouched.
    for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
      const Lesson l = static_cast<Lesson>(i);
      if (l != Lesson::Glance) assert(lessonUses(t, l) == 0);
    }
    uint16_t all = 0;
    for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
      for (uint8_t use = 0; use < LESSON_USES; ++use) {
        all = noteLessonUse(all, static_cast<Lesson>(i));
      }
    }
    for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
      assert(lessonLearned(all, static_cast<Lesson>(i)));
      assert(noteLessonUse(all, static_cast<Lesson>(i)) == all);
    }
    assert(all == 0x0AAA);
    // The finished screens alternate until learned, and never after.
    assert(!showSessionOpenHint(0, 0) && showSessionOpenHint(0, 4000));
    assert(!showSessionOpenHint(0, 8000));
    uint16_t open = noteLessonUse(noteLessonUse(0, Lesson::SessionOpen), Lesson::SessionOpen);
    assert(!showSessionOpenHint(open, 4000));
  }

  // The session summary's wording, and when it is shown.
  {
    char text[32];
    spanText(59, text, sizeof(text));
    assert(std::string(text) == "0m");
    spanText(42 * 60 + 59, text, sizeof(text));
    assert(std::string(text) == "42m");
    spanText(3600, text, sizeof(text));
    assert(std::string(text) == "1h");
    spanText(3600 + 5 * 60, text, sizeof(text));
    assert(std::string(text) == "1h 5m");
    spanText(99 * 3600 + 59 * 60, text, sizeof(text));
    assert(std::string(text) == "99h 59m");
    sessionSpanText(2 * 3600 + 5 * 60, text, sizeof(text));
    assert(std::string(text) == "in a 2h 5m session");
    sessionSpanText(2 * 3600 + 5 * 60, text, sizeof(text), true);
    assert(std::string(text) == "in 2h 5m");
    assert(sessionSummaryShown(false) && !sessionSummaryShown(true));
    assert(SESSION_SUMMARY_MS == 15000);
  }

  // The setup preview's clock: ten seconds to fill, two held full, again.
  {
    assert(setupPreviewFill(0) == 0.0f);
    assert(setupPreviewFill(5000) == 0.5f);
    assert(setupPreviewFill(10000) == 1.0f);
    assert(setupPreviewFill(11999) == 1.0f);
    assert(setupPreviewFill(12000) == 0.0f);
    // A minute of count-up is one turn of the pip, every four seconds.
    assert(4000UL * SETUP_PREVIEW_SPEED == ORBIT_PERIOD_MS);
  }

  // The practice marker: forward only, carried past anything skipped, five
  // beats and then done.
  {
    uint8_t stage = 0;
    stage = practiceStageAfter(stage, PracticeEvent::Established);
    assert(stage == 1);
    stage = practiceStageAfter(stage, PracticeEvent::SetBack);
    assert(stage == 2);
    // A second timer establishing does not send it back.
    stage = practiceStageAfter(stage, PracticeEvent::Established);
    assert(stage == 2);
    // Break before the glance: straight on to the last beat.
    stage = practiceStageAfter(stage, PracticeEvent::BreakSide);
    assert(stage == 4);
    stage = practiceStageAfter(stage, PracticeEvent::Glance);
    assert(stage == 4);
    stage = practiceStageAfter(stage, PracticeEvent::Summary);
    assert(stage == PRACTICE_DONE);
    assert(static_cast<uint8_t>(PracticeEvent::Summary) + 1 == PRACTICE_DONE);
    assert(PRACTICE_DONE == PRACTICE_BEATS && PRACTICE_BEATS == 5);
    // The poll runs twice a second; a lapse is many missed polls, not one.
    assert(PRACTICE_KEEPALIVE_MS > 500 * 10);
  }

  // The glass's instruction for each beat: one on every face that has the
  // next step to give, none once practice is done, and a larger-text form for
  // each line the standard form has.
  {
    assert(strcmp(practiceCue(0, PracticeFace::Clock), "Press Start session") == 0);
    assert(strcmp(practiceCue(0, PracticeFace::Waiting), "Turn side 1 down") == 0);
    assert(strcmp(practiceCue(0, PracticeFace::Running), "Lift the cube") == 0);
    assert(strcmp(practiceCue(1, PracticeFace::Running), "Lift the cube") == 0);
    assert(strcmp(practiceCue(2, PracticeFace::Running), "Pull down for clock") == 0);
    assert(strcmp(practiceCue(3, PracticeFace::Running), "Rest on break") == 0);
    assert(strcmp(practiceCue(3, PracticeFace::Clock), "Push up to go back") == 0);
    assert(strcmp(practiceCue(4, PracticeFace::Running), "Push up to end") == 0);
    for (uint8_t face = 0; face < 3; ++face) {
      const PracticeFace f = static_cast<PracticeFace>(face);
      assert(strcmp(practiceCue(PRACTICE_DONE, f), "") == 0);
      for (uint8_t stage = 0; stage <= PRACTICE_DONE; ++stage) {
        assert((strlen(practiceCue(stage, f)) == 0) ==
               (strlen(practiceCueShort(stage, f)) == 0));
      }
    }
    assert(practiceBeatShown(0) == 1);
    assert(practiceBeatShown(4) == 5);
    assert(practiceBeatShown(PRACTICE_DONE) == 5);
  }

  // A screen shown from the browser stands only over the idle clock, and
  // the refusals come in the order the owner can do something about them.
  {
    PreviewGlass glass;
    assert(previewVerdict(glass) == PreviewVerdict::NotReady);
    glass.ready = true;
    assert(previewVerdict(glass) == PreviewVerdict::Elsewhere);
    glass.onClock = true;
    assert(previewVerdict(glass) == PreviewVerdict::Accept);
    glass.sessionOpen = true;
    assert(previewVerdict(glass) == PreviewVerdict::SessionOpen);
    glass.menuOpen = true;
    assert(previewVerdict(glass) == PreviewVerdict::MenuOpen);
    glass.ready = false;
    assert(previewVerdict(glass) == PreviewVerdict::NotReady);
    assert(std::string(previewVerdictText(PreviewVerdict::Accept)).find("ten") !=
           std::string::npos);
    assert(SCREEN_PREVIEW_MS == 10000);
  }
}
