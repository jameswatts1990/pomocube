#pragma once

// The timer and the session around it: elapsed time, progress, the finished
// screens, breaks, offers, overtime, the idle guard, lessons, the summary,
// and setup's preview and practice.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreSides.h"

constexpr bool elapsedMs(uint32_t now, uint32_t since, uint32_t interval) {
  return static_cast<uint32_t>(now - since) >= interval;
}

// How long since `since`, or zero if `since` is later than `now`. A loop pass
// reads millis() once at the top, and a stamp taken with millis() further down
// the same pass - the backlight's reveal and dip start at the flush - is
// LATER than that now. Plain now - since then wraps to four billion ms, and
// the 1.4 s boot reveal was judged finished on its first pass: the glass came
// up at full brightness on every boot and wake, and the ground dip never
// showed. Rollover-safe for any span under 24 days.
constexpr uint32_t elapsedSince(uint32_t now, uint32_t since) {
  return static_cast<int32_t>(now - since) < 0 ? 0U
                                                : static_cast<uint32_t>(now - since);
}

constexpr uint32_t timerDisplaySeconds(uint32_t trackedMs,
                                       uint32_t targetMs) {
  if (targetMs == 0) return trackedMs / 1000UL;
  return trackedMs >= targetMs ? 0 : (targetMs - trackedMs + 999UL) / 1000UL;
}

constexpr bool timerComplete(uint32_t trackedMs, uint32_t targetMs) {
  return targetMs > 0 && trackedMs >= targetMs;
}

// Where the open-ended timer's pip sits, as a fraction of one revolution. One
// turn per minute: fast enough to be visibly alive at a glance, slow enough not
// to be a distraction on a screen someone is working beside.
//
// This replaces feeding an open-ended timer through timerProgress(), whose
// targetMs == 0 branch swept a FILLING ring once an hour. At 59 minutes that
// ring was 98% closed and indistinguishable from the solid one the completion
// and ended screens use to mean "finished" - so the screen that meant "still
// running" looked exactly like the screen that meant "done".
constexpr uint32_t ORBIT_PERIOD_MS = 60000UL;

constexpr float orbitPhase(uint32_t trackedMs) {
  return (trackedMs % ORBIT_PERIOD_MS) / static_cast<float>(ORBIT_PERIOD_MS);
}

constexpr float timerProgress(uint32_t trackedMs, uint32_t targetMs) {
  if (targetMs == 0) return (trackedMs % 3600000UL) / 3600000.0f;
  const float progress = trackedMs / static_cast<float>(targetMs);
  return progress < 0.0f ? 0.0f : (progress > 1.0f ? 1.0f : progress);
}

// ---------------------------------------------------------------------------
// The finished screens: the backlight, and a flood on the bell
// ---------------------------------------------------------------------------
// Pomodoro complete and Break over hold the glass until they are answered, and
// say so mostly with the backlight. The ground used to lean 18% towards a pale
// tint of the activity colour and back; on the glass that read as the screen
// going washed-out and then dark again, never as light. A duty change is the
// one thing the eye takes as brighter, and it is free to draw: the frame stays
// still, so the canvas is flushed only when a label changes. The bell is the
// exception - on its lit beats the face swaps its ground for the opposite one,
// ink for paper or paper for ink - because a tint is a half-measure and a full
// swing of the ground is not.
//
// Three phases, on two clocks:
//
// The bell. For the first five seconds after the timer ends, the glass flashes
// - the finish itself, and the part meant to be caught from the corner of an
// eye. Each lit beat draws the same face on the opposite ground
// (finishFloodShown(), below) with the backlight at full, and each dark beat
// shows the face on its own ground at the low level. Phased from the bell, so a press that
// restarts the calm period does not ring it again at the person pressing.
//
// The breath. Until two minutes have passed without an answer, a slow swing
// between the low level and the owner's own active level. Never above active
// here: someone at the desk set that level for their room.
//
// The reminder. After that it rests at the active level and rings the bell
// again once a minute, for someone who has looked away.
//
// Only targets are returned. BoardHardware fades towards them (250 ms up, 900 ms
// down from full), so a square wave here arrives on the glass as a quick rise
// and a slower fall, and the high slots are kept short for that reason.
// Two flashes a second. A swing of the whole ground is the one flash on this cube
// that photosensitivity guidance has to bound - no more than three a second
// (WCAG 2.3.1) - and two keeps clear of it while still reading as urgent.
constexpr uint32_t COMPLETION_PULSE_MS = 500UL;

constexpr uint32_t COMPLETION_PULSE_HIGH_MS = 250UL;

constexpr uint8_t COMPLETION_PULSES = 10;

constexpr uint32_t COMPLETION_BELL_MS = COMPLETION_PULSE_MS * COMPLETION_PULSES;

constexpr uint32_t COMPLETION_BREATH_MS = 3000UL;

constexpr uint32_t COMPLETION_BREATH_HIGH_MS = 1200UL;

constexpr uint32_t COMPLETION_CALM_MS = 120000UL;

constexpr uint32_t COMPLETION_FLASH_PERIOD_MS = 60000UL;

// A quarter of the active level, so the swing is the same proportion at any
// setting. Floored so a dark room's cube does not pulse to black, and never
// above active, where the floor would turn the dim end into a brightening.
constexpr uint8_t COMPLETION_LOW_FLOOR = 6;

constexpr uint8_t completionLowBacklight(uint8_t active) {
  return active / 4 >= COMPLETION_LOW_FLOOR ? active / 4
         : COMPLETION_LOW_FLOOR < active    ? COMPLETION_LOW_FLOOR
                                            : active;
}

// Two bells, one for each finish (DESIGN.md 11a). The Watch gives each kind of
// event its own tap, so it is known before it is read. Work done rings fast:
// ten short flashes, two a second. Break over rings slow: two long ones, each
// lit for half its beat. They differ in speed AND count. Speed alone used to
// be ruled out because BoardHardware's fades (250 ms up, 900 ms down) blurred
// anything quick, but the ground swap is paint and lands on the next frame, so a
// fast pattern now arrives crisp; the count is kept as well, so the two still
// read apart from the corner of an eye. Same length, so everything phased from
// the end of the bell is shared.
enum class FinishKind : uint8_t { Work, Break };

constexpr uint8_t COMPLETION_SWELLS = 2;

constexpr uint32_t COMPLETION_SWELL_MS = COMPLETION_BELL_MS / COMPLETION_SWELLS;

constexpr uint32_t COMPLETION_SWELL_HIGH_MS = COMPLETION_SWELL_MS / 2;

// Whether a beat of the bell is lit, sinceRungMs into a ring of it.
constexpr bool completionBellLit(uint32_t sinceRungMs,
                                 FinishKind kind = FinishKind::Work) {
  return kind == FinishKind::Break
             ? sinceRungMs % COMPLETION_SWELL_MS < COMPLETION_SWELL_HIGH_MS
             : sinceRungMs % COMPLETION_PULSE_MS < COMPLETION_PULSE_HIGH_MS;
}

constexpr uint8_t completionBellBacklight(uint32_t sinceRungMs, uint8_t active,
                                          FinishKind kind = FinishKind::Work) {
  return completionBellLit(sinceRungMs, kind) ? 255
                                              : completionLowBacklight(active);
}

// sinceBellMs runs from the moment the timer ended; sinceAnsweredMs from the
// later of that and the last press that left the screen standing (Keep).
// Both are unsigned differences, so the phase survives the millis() rollover.
//
// rest is the level the glass holds between the once-a-minute bells: the
// active level while the finish is fresh, and the dim level once it has
// waited long enough to dim (AWAITING_DIM_MS), so a finish nobody has come
// back to stops holding the backlight at full between rings.

// ---------------------------------------------------------------------------
// Pulse, dim or rest: what an unanswered finish does at a given minute
// ---------------------------------------------------------------------------
// Two owner settings bend the curve above, and they are decided here, in one
// place, so the glass and the Help figure cannot disagree about them.
//
// Insistent finish (A19). The once-a-minute bell from the first minute rather
// than after two calm ones, for an owner who looks away and stays away. The
// calm minute that remains is the one in which a press of Keep or a glance
// back is likeliest; ringing inside it would be ringing at someone already
// there.
//
// Quiet hours (A43). Inside the owner's window an unanswered finish holds the
// dim level instead of breathing and ringing, because a cube that pulses all
// night in a shared room gets switched off for good. The opening bell still
// rings: it is the finish itself, five seconds long, and whoever set a timer
// at eleven at night is usually there to see it end. A window needs a clock to
// mean anything, so without a valid one quiet hours do nothing at all and the
// finish behaves as it always has - never the other way round, which would
// silence a daytime finish on a cube that has lost its time.
//
// Rest is the calm stretch (the breath), Pulse the stretch that rings once a
// minute, Dim the quiet-hours hold. The minute of day is local, or
// MINUTE_OF_DAY_UNKNOWN when the cube has no clock.
enum class FinishCue : uint8_t { Rest, Pulse, Dim };

constexpr int16_t MINUTE_OF_DAY_UNKNOWN = -1;

constexpr uint32_t COMPLETION_CALM_INSISTENT_MS = 60000UL;

// A daily window of [start, end) in minutes since local midnight. An end
// earlier than the start runs across midnight, which is the usual shape of
// quiet hours. Equal ends are an empty window rather than the whole day: an
// owner who has set both to the same minute has not described any hours.
constexpr bool withinDailyWindow(uint16_t minute, uint16_t start,
                                 uint16_t end) {
  return start == end  ? false
         : start < end ? (minute >= start && minute < end)
                       : (minute >= start || minute < end);
}

// A window that is switched on, read against a clock that is valid. Both the
// quiet hours and the working hours of a reminder outside a session ask this.
constexpr bool dailyWindowNow(bool enabled, uint16_t start, uint16_t end,
                              int16_t minuteOfDay) {
  return enabled && minuteOfDay >= 0 &&
         minuteOfDay < static_cast<int16_t>(24 * 60) &&
         withinDailyWindow(static_cast<uint16_t>(minuteOfDay), start, end);
}

constexpr uint32_t finishCalmMs(bool insistent) {
  return insistent ? COMPLETION_CALM_INSISTENT_MS : COMPLETION_CALM_MS;
}

constexpr FinishCue finishCue(uint32_t sinceAnsweredMs, bool insistent,
                              bool quietEnabled, uint16_t quietStart,
                              uint16_t quietEnd, int16_t minuteOfDay) {
  return dailyWindowNow(quietEnabled, quietStart, quietEnd, minuteOfDay)
             ? FinishCue::Dim
         : sinceAnsweredMs < finishCalmMs(insistent) ? FinishCue::Rest
                                                     : FinishCue::Pulse;
}

// The backlight for that cue. dim is the level a quiet-hours finish holds:
// the timer's own dim level, which is the level the rest of the cube already
// uses for a face someone may read across a dark room.
constexpr uint8_t finishBacklight(uint32_t sinceBellMs,
                                  uint32_t sinceAnsweredMs, FinishCue cue,
                                  bool insistent, uint8_t active, uint8_t rest,
                                  uint8_t dim,
                                  FinishKind kind = FinishKind::Work) {
  return sinceBellMs < COMPLETION_BELL_MS
             ? completionBellBacklight(sinceBellMs, active, kind)
         : cue == FinishCue::Dim ? (dim < active ? dim : active)
         : cue == FinishCue::Rest
             ? (sinceAnsweredMs % COMPLETION_BREATH_MS <
                        COMPLETION_BREATH_HIGH_MS
                    ? active
                    : completionLowBacklight(active))
         : (sinceAnsweredMs - finishCalmMs(insistent)) %
                       COMPLETION_FLASH_PERIOD_MS <
                   COMPLETION_BELL_MS
             ? completionBellBacklight((sinceAnsweredMs -
                                        finishCalmMs(insistent)) %
                                           COMPLETION_FLASH_PERIOD_MS,
                                       active, kind)
             : rest;
}

constexpr uint8_t completionBacklight(uint32_t sinceBellMs,
                                      uint32_t sinceAnsweredMs,
                                      uint8_t active, uint8_t rest) {
  return finishBacklight(
      sinceBellMs, sinceAnsweredMs,
      finishCue(sinceAnsweredMs, false, false, 0, 0, MINUTE_OF_DAY_UNKNOWN),
      false, active, rest, rest);
}

constexpr uint8_t completionBacklight(uint32_t sinceBellMs,
                                      uint32_t sinceAnsweredMs,
                                      uint8_t active) {
  return completionBacklight(sinceBellMs, sinceAnsweredMs, active, active);
}

// ---------------------------------------------------------------------------
// The flood: the bell painted as well as lit
// ---------------------------------------------------------------------------
// The backlight alone was too quiet. Pomodoro complete is nearly all ink, and
// ink under a full backlight is still ink - the duty change moved only the
// ring and a few words, a small share of a small glass. So on each lit beat of
// a bell the face is drawn again on the opposite ground: paper under an ink
// face, ink under a paper one. The ring keeps its colour and the words stay
// where they are, recoloured for the new ground, so the glass swings between
// its two registers - the largest change it can make - without ever being
// blank; and paint arrives on the next frame rather than through the
// backlight's fade. (A plain white flood came first, and lost the face.)
//
// sinceRungMs is how far into the current ring the glass is, or none when no
// bell is ringing: the opening bell, and the once-a-minute ring while the cue
// is Pulse. Quiet hours ring the opening bell with the backlight only - a
// white glass at night in a shared room is the thing quiet hours are for.
//
// A ring stops flooding once someone has touched or lifted the cube since it
// began (sinceInteractionMs shorter than the ring), so the choices they came
// for are on the glass and not under a flash. An interaction stamped at the
// very moment the ring began is the finish itself, not an answer.
constexpr uint32_t FINISH_NO_RING = UINT32_MAX;

constexpr uint32_t finishRingElapsed(uint32_t sinceBellMs,
                                     uint32_t sinceAnsweredMs, FinishCue cue,
                                     bool insistent) {
  return sinceBellMs < COMPLETION_BELL_MS ? sinceBellMs
         : cue == FinishCue::Pulse &&
                 (sinceAnsweredMs - finishCalmMs(insistent)) %
                         COMPLETION_FLASH_PERIOD_MS <
                     COMPLETION_BELL_MS
             ? (sinceAnsweredMs - finishCalmMs(insistent)) %
                   COMPLETION_FLASH_PERIOD_MS
             : FINISH_NO_RING;
}

constexpr bool finishFloodShown(uint32_t sinceBellMs, uint32_t sinceAnsweredMs,
                                FinishCue cue, bool insistent,
                                uint32_t sinceInteractionMs,
                                FinishKind kind = FinishKind::Work) {
  return cue != FinishCue::Dim &&
         finishRingElapsed(sinceBellMs, sinceAnsweredMs, cue, insistent) !=
             FINISH_NO_RING &&
         sinceInteractionMs >=
             finishRingElapsed(sinceBellMs, sinceAnsweredMs, cue, insistent) &&
         completionBellLit(
             finishRingElapsed(sinceBellMs, sinceAnsweredMs, cue, insistent),
             kind);
}

// The cycle dots on Pomodoro complete, in the row the eyebrow would hold. They
// used to sit at 3 px in the gap above the break pill, on a ground breathing
// towards their own colour, and the outlined ones vanished into it.
constexpr int16_t CYCLE_DOT_Y = 58;      // centre

constexpr int16_t CYCLE_DOT_R = 5;

constexpr int16_t CYCLE_DOT_PITCH = 16;

constexpr uint8_t CYCLE_DOTS_MAX = 8;    // ConfigStore caps longBreakEvery at 8

// ---------------------------------------------------------------------------
// Extending a finished Pomodoro
// ---------------------------------------------------------------------------
// The completion prompt offers five more minutes on the same activity instead
// of the break. The extension is its own countdown on its own history record:
// the finished Pomodoro is written the moment it reaches its target, exactly as
// before, so no completed work is ever held unwritten in RAM waiting for the
// owner to answer a prompt.
constexpr uint16_t POMODORO_EXTENSION_MINUTES = 5;

constexpr uint32_t extensionTargetMs() {
  return static_cast<uint32_t>(POMODORO_EXTENSION_MINUTES) * 60000UL;
}

// The digits on the timer face: MM:SS, gaining a third pair once an hour is on
// the clock. It lived as a file-static in the renderer until the dashboard
// began drawing the same face - a second implementation in JavaScript is
// unavoidable, since the browser formats its own local ticks between polls, but
// a third one in C++ was not. Both surfaces now format from here.
// Sized for the widest uint32_t can give, 1193046:59:59, not the widest a
// session reaches: a smaller buffer would be correct in practice but trips
// -Wformat-truncation in the firmware build.
constexpr size_t TIMER_DIGITS_SIZE = 16;

inline void timerDigitsText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (seconds >= 3600) {
    snprintf(out, size, "%02lu:%02lu:%02lu",
             static_cast<unsigned long>(seconds / 3600),
             static_cast<unsigned long>((seconds / 60) % 60),
             static_cast<unsigned long>(seconds % 60));
  } else {
    snprintf(out, size, "%02lu:%02lu",
             static_cast<unsigned long>(seconds / 60),
             static_cast<unsigned long>(seconds % 60));
  }
}

// The hand-over prompt names the window it is reporting. That window is the
// configurable resumeWindowSeconds (30 s to 30 min), and the screen used to
// assert "five minutes" regardless - so every cube whose owner had changed it
// read out a number that was not the one being applied.
//
// Abbreviated, and a numeral rather than a spelled word. The line sits inside
// the progress ring, and the sentence it used to make - "Away over seven
// minutes" - needed 201 px at 9 pt where the ring leaves 190, and every one of
// its 70 wordings ran off both sides of the glass at 12 pt (1.1.0). "Away over
// 29 min" is the standard line and "Away 29 min" the larger one; both clear the
// ring by more than the 12 px check_layout.py asks. A value with a remainder
// rounds down to whole minutes rather than inventing "four and a half".
inline void awayWindowShortText(uint16_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (seconds < 60) {
    snprintf(out, size, "%u sec", static_cast<unsigned>(seconds));
    return;
  }
  snprintf(out, size, "%u min", static_cast<unsigned>(seconds / 60U));
}

// A long break is owed once `every` Pomodoros have been completed since the
// last one. Zero switches long breaks off, which is how an owner who plans
// their own breaks keeps the completion face exactly as it was.
constexpr bool longBreakDue(uint8_t completedSinceLong, uint8_t every) {
  return every > 0 && completedSinceLong >= every;
}

// The idle guard watches an open-ended timer, which has no target to end it,
// for the evening it was left running on an empty desk. Zero minutes is off.
// The question then stands for IDLE_GUARD_ANSWER_MS; unanswered, or answered
// End, the timer is closed at the last touch or movement - see
// idleGuardKeptMs() - because the stretch before the question and the wait
// after it are both time nobody worked.
constexpr uint32_t IDLE_GUARD_ANSWER_MS = 10UL * 60000UL;

constexpr bool idleGuardDue(uint32_t sinceActivityMs, uint16_t minutes) {
  return minutes > 0 && sinceActivityMs >= static_cast<uint32_t>(minutes) * 60000UL;
}

// What an idle-closed timer keeps: the tracked time as it stood at the last
// touch or movement. The question used to keep everything up to the moment it
// was raised, which billed the whole untouched stretch before it - a lunch, an
// afternoon - as work. Clamped at zero; finishSession() then discards a timer
// that keeps less than the provisional window, as it would any other.
constexpr uint32_t idleGuardKeptMs(uint32_t trackedMs, uint32_t sinceActivityMs) {
  return trackedMs > sinceActivityMs ? trackedMs - sinceActivityMs : 0;
}

// Overtime on a finished Pomodoro. The bell is not always where the work stops:
// an owner deep in something keeps going, and the completion face sat there
// for twenty minutes recording none of it. It is still not counted on its own -
// nobody may be at the desk at all, and time that was not tracked is not
// counted - so after a minute the quieter pill offers to keep it, and a press
// is what writes it. Starting the break or turning to another side leaves it
// behind. Capped, so the pill always fits and a cube left at the prompt
// overnight cannot be asked to file ten hours.
constexpr uint32_t OVERTIME_OFFER_MS = 60000UL;

constexpr uint32_t OVERTIME_MAX_MS = 99UL * 60000UL;

constexpr bool overtimeOffered(uint32_t sinceBell) {
  return sinceBell >= OVERTIME_OFFER_MS;
}

// Whole minutes, because that is what the pill offers: "Keep +12m" used to
// file up to 59 s more than it said. The caller carries the remainder over
// into the next count rather than dropping it.
constexpr uint32_t overtimeKeptSeconds(uint32_t sinceBell) {
  return (sinceBell < OVERTIME_MAX_MS ? sinceBell : OVERTIME_MAX_MS) / 60000UL * 60UL;
}

// The lower pill changes job at OVERTIME_OFFER_MS, in the same rectangle, so a
// press aimed at "+5 minutes" can land on Keep. For one second after the swap
// a press there is ignored rather than taken as the new answer.
constexpr uint32_t OVERTIME_SWAP_GUARD_MS = 1000UL;

constexpr bool overtimeSwapGuard(uint32_t sinceBell) {
  return sinceBell >= OVERTIME_OFFER_MS &&
         sinceBell - OVERTIME_OFFER_MS < OVERTIME_SWAP_GUARD_MS;
}

// The session inactivity timeout counts from the bell on the completion face,
// and at the default 30 minutes it ended the session - and with it the
// overtime nobody had pressed Keep on yet - long before the 99-minute cap. The
// hyperfocus day the feature exists for is exactly the one where nobody looks
// up at minute 30. So while the face is offering overtime the timeout is at
// least the cap; anywhere else the owner's setting stands.
constexpr uint32_t sessionIdleTimeoutMs(uint32_t baseMs, bool overtimeOpen) {
  return overtimeOpen && baseMs < OVERTIME_MAX_MS ? OVERTIME_MAX_MS : baseMs;
}

inline void overtimeKeepText(uint32_t sinceBell, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "Keep +%lum",
           static_cast<unsigned long>(overtimeKeptSeconds(sinceBell) / 60UL));
}

// Hyperfocus: one unbroken run of work on a single activity. Zero is off.
constexpr bool hyperfocusDue(uint32_t continuousWorkMs, uint16_t minutes) {
  return minutes > 0 && continuousWorkMs >= static_cast<uint32_t>(minutes) * 60000UL;
}

// ---------------------------------------------------------------------------
// Batch D: the glass
// ---------------------------------------------------------------------------

// The break selector's four choices. With a long break owed it comes first,
// in the place the eye lands, and the presets follow in order without
// repeating it; the last preset is the one that gives way. Returns the index
// of the long break, or BREAK_CHOICE_NONE.
constexpr uint8_t BREAK_CHOICE_NONE = 0xFF;

inline uint8_t breakChoices(const uint16_t presets[4], bool longOwed,
                            uint16_t longMinutes, uint16_t out[4]) {
  if (!longOwed) {
    for (uint8_t i = 0; i < 4; ++i) out[i] = presets[i];
    return BREAK_CHOICE_NONE;
  }
  out[0] = longMinutes;
  uint8_t filled = 1;
  for (uint8_t i = 0; i < 4 && filled < 4; ++i) {
    if (presets[i] != longMinutes) out[filled++] = presets[i];
  }
  // Only reached when the presets repeat the long break more than once.
  while (filled < 4) {
    out[filled] = presets[filled];
    ++filled;
  }
  return 0;
}

// Any break at least as long as the long one counts as the long one, from
// whichever screen it was started (H1). A shorter break leaves it owed.
constexpr bool breakSettlesCycle(bool longOwed, uint16_t minutes,
                                 uint16_t longMinutes) {
  return longOwed && minutes >= longMinutes;
}

// How long the count on a turn runs (A7). Zero means the provisional threshold,
// as it always has; SWITCH_WAIT_NEVER means the turn does not count at all and
// asks for a press instead, as a tap-paused timer does.
constexpr uint8_t SWITCH_WAIT_NEVER = 0xFF;

constexpr uint32_t offerWaitMs(uint8_t switchWaitSeconds,
                               uint16_t provisionalSeconds) {
  return switchWaitSeconds == SWITCH_WAIT_NEVER ? UINT32_MAX
         : switchWaitSeconds == 0
             ? static_cast<uint32_t>(provisionalSeconds) * 1000UL
             : static_cast<uint32_t>(switchWaitSeconds) * 1000UL;
}

// ---------------------------------------------------------------------------
// One countdown on a turn (1.9, ROADMAP_V2.md E0)
// ---------------------------------------------------------------------------
// A running timer turned to another side used to put three screens on the
// glass in a row: the paused face on the lift, the same face counting the
// switch down ("Writing in 3", with Keep and Start), and only then the new
// side's circle count. The owner asked for the last of them alone, so a turn
// now reads as one movement: the running face holds still in the hand, and the
// landing goes straight to the new side's count. The old timer is held aside,
// untouched, until that count decides what becomes of it.

// How long the running face stays on the glass, frozen, once a lift has paused
// it. A turn from one side to the next is over well inside this, so the paused
// face - with its pills - never flashes up between the two timers; a cube held
// longer than this is being looked at, and gets the face that says it is paused.
// Time in the hand is not counted either way: the figure is frozen, not running.
constexpr uint32_t TURN_GRACE_MS = 1500;

constexpr bool turnGraceHoldsFace(bool liftedFromRunning, uint32_t sinceLiftMs) {
  return liftedFromRunning && sinceLiftMs < TURN_GRACE_MS;
}

// Where a timer paused by a lift has come to rest, and so what the paused face
// does next. Set down, not merely still: a cube held up to read its glass is
// still for seconds at a time, and the face pointing at the floor is then as
// often the timer's own as the break side. Resuming on stillness alone meant
// a cube looked at in the hand - offered a break, then Keep and End - went
// back to timing while it was still in the hand. Only a face within about 20
// degrees of level (setDownSquare() in CoreSides.h) is a landing; anything
// else holds the pause, however still.
enum class LiftedRest : uint8_t { Held, OtherSide, Away, Resume };

// A timer's own faces: the side it is timed on, and for a break started from
// the Pomodoro complete screen's pill, the work side it was started over as
// well (alsoSide, 0 for none). That break is the cube resting where it was:
// the pill is pressed with the cube on, or lifted from, the side that just
// finished, and setting it back there used to read as turning to that
// activity - the break was closed and a Pomodoro counted in over it.
constexpr bool onOwnFace(uint8_t side, uint8_t timerSide, uint8_t alsoSide = 0) {
  return side != 0 && (side == timerSide || (alsoSide != 0 && side == alsoSide));
}

constexpr LiftedRest liftedRest(bool setDown, uint8_t side, uint8_t timerSide,
                                bool awayWindowPassed, uint8_t alsoSide = 0) {
  return !setDown || side == 0                    ? LiftedRest::Held
         : !onOwnFace(side, timerSide, alsoSide) ? LiftedRest::OtherSide
         : awayWindowPassed                       ? LiftedRest::Away
                                                  : LiftedRest::Resume;
}

// Break over, for a break that was resting on its work side: the cube is still
// on that side when the break ends, and starting it there by itself would be
// work begun automatically - which a break's end never does. It waits for the
// cube to be lifted (and set down there again) or for a tap, as Break over
// says; any other face starts at once, as it always has.
constexpr bool breakOverHolds(uint8_t restSide, uint8_t side, bool liftedSince) {
  return restSide != 0 && side == restSide && !liftedSince;
}

// What landing on another face does to a timer paused by a lift. The offer
// itself is offersSideStart()'s to judge; this decides only how it is answered.
// A timer paused by a tap always asks, and so does every timer when the owner
// has chosen "Only when I press Start"; otherwise the landing starts the count.
enum class TurnLanding : uint8_t { None, Count, Ask };

constexpr TurnLanding turnLanding(bool offered, bool pausedByLift,
                                  uint32_t waitMs) {
  return !offered                               ? TurnLanding::None
         : pausedByLift && waitMs != UINT32_MAX ? TurnLanding::Count
                                                : TurnLanding::Ask;
}

// What becomes of the timer held aside while the new side counts. Only the
// count running out closes it, as switched; every other way out of the count
// gives it back. A tap is the owner saying "not that one", so it comes back
// held, as Keep used to make it. A lift is a cube moved out of the way, so it
// comes back paused by the lift, and setting it back down resumes it. The
// session ending closes it the way the session closes any timer.
enum class TurnEvent : uint8_t { CountDone, Tapped, Lifted, SessionEnded };
enum class HeldFate : uint8_t { CloseSwitched, BackHeld, BackLifted, CloseWithSession };

constexpr HeldFate heldTimerFate(TurnEvent event) {
  return event == TurnEvent::CountDone ? HeldFate::CloseSwitched
         : event == TurnEvent::Tapped  ? HeldFate::BackHeld
         : event == TurnEvent::Lifted  ? HeldFate::BackLifted
                                       : HeldFate::CloseWithSession;
}

// The switched timer's record ends where it stopped counting - at the lift -
// rather than when the new side established a few seconds later. Its tracked
// duration never included that time; this keeps its end on the wall clock in
// step, so the two records do not overlap in History.
constexpr uint32_t heldEndBackdateSeconds(uint32_t sinceLiftMs) {
  return sinceLiftMs / 1000UL;
}

// A finished screen the cube was turned away from without being answered.
// "Stable" means one axis has led for under a second with the gyro quiet, and a
// cube held still in the hand to read the glass meets that easily - glass-up it
// reads as the break side. So the turn rules on the finished screens fire in the
// air, and the cube used to forget it had been waiting: set back down on the
// side it had just finished, it read the landing as a fresh choice of that
// activity and started its timer again, with the break owed dropped.
//
// The prompt is therefore remembered until something actually answers it - a
// break, more time, another timer past its provisional window, the end of the
// session - and a landing on the side it waits on puts it back.
enum class OwedPrompt : uint8_t { None, PomodoroComplete, BreakComplete };

// The side a finished screen waits on: the activity that finished, or the break
// side for a finished break.
constexpr uint8_t owedPromptSide(OwedPrompt owed, uint8_t activitySide) {
  return owed == OwedPrompt::PomodoroComplete ? activitySide
         : owed == OwedPrompt::BreakComplete  ? POMO_BREAK_SIDE
                                              : 0;
}

constexpr bool landsOnOwedPrompt(OwedPrompt owed, uint8_t owedSide,
                                 uint8_t landedSide) {
  return owed != OwedPrompt::None && owedSide != 0 && landedSide == owedSide;
}

// Gentle start (item 11). A side with it set starts its first Pomodoro of a
// session at ten minutes, and the finished face offers ten more in place of
// the break until the run reaches the side's own length. Ten because it is
// short enough to say yes to; a side whose Pomodoro is already that short has
// nothing to ease into.
constexpr uint16_t GENTLE_START_MINUTES = 10;

constexpr uint16_t gentleStartMinutes(bool gentle, bool usedThisSession,
                                      uint16_t workMinutes) {
  return gentle && !usedThisSession && workMinutes > GENTLE_START_MINUTES
             ? GENTLE_START_MINUTES
             : 0;
}

constexpr bool gentleOffersMore(uint16_t runMinutes, uint16_t workMinutes) {
  return runMinutes < workMinutes;
}

// A starting timer cancelled by a tap holds the next start back. For
// PROVISIONAL_CANCEL_HOLD_MS nothing starts at all, so the hand that tapped has
// time to settle the cube without a fresh count appearing under it; after that
// any other side starts as usual, and the cancelled side only once the cube has
// been lifted - otherwise a cancel on a cube left where it was would be no more
// than a three-second delay before the same timer counted in again.
constexpr uint32_t PROVISIONAL_CANCEL_HOLD_MS = 3000;

constexpr bool cancelHoldsStart(uint8_t cancelledSide, uint32_t sinceCancelMs,
                                bool movedSince, uint8_t side) {
  return cancelledSide != 0 &&
         (sinceCancelMs < PROVISIONAL_CANCEL_HOLD_MS ||
          (!movedSince && side == cancelledSide));
}

// ---------------------------------------------------------------------------
// Lessons the glass teaches, and when each retires
// ---------------------------------------------------------------------------
// A handful of screens carry a line for a new owner - "Set it back to resume"
// on a lifted timer, the swipe hints on a running one - that a
// practised one does not need. Each retires once its lesson has been used
// twice, and the count is kept in NVS beside setupDone, so a restart or a
// wake from deep sleep does not start teaching again. The swipe hints used to
// live in two per-boot flags, which put them back on the glass every morning.
//
// Two bits a lesson, saturating at LESSON_USES, in one 16-bit word.
enum class Lesson : uint8_t {
  TurnToStart = 0,  // retired with turn to start; its line never shows
  LiftToCancel,     // counted only: the settle count always says Tap to cancel
  SetBack,          // a lifted timer: "Set it back to resume"
  SessionOpen,      // Saved and Break over: "Session still open"
  Glance,           // the running face: "Pull down for clock"
  EndSwipe,         // the running face: "Push up to end"
};

constexpr uint8_t LESSON_COUNT = 6;

constexpr uint8_t LESSON_USES = 2;

constexpr uint8_t lessonUses(uint16_t taught, Lesson lesson) {
  return static_cast<uint8_t>((taught >> (2U * static_cast<uint8_t>(lesson))) & 0x3U);
}

constexpr bool lessonLearned(uint16_t taught, Lesson lesson) {
  return lessonUses(taught, lesson) >= LESSON_USES;
}

// One more use, saturating. Returns the word unchanged once learned, which is
// what lets the caller write NVS only when the value actually moves.
constexpr uint16_t noteLessonUse(uint16_t taught, Lesson lesson) {
  return lessonLearned(taught, lesson)
             ? taught
             : static_cast<uint16_t>(
                   (taught & ~(0x3U << (2U * static_cast<uint8_t>(lesson)))) |
                   ((lessonUses(taught, lesson) + 1U)
                    << (2U * static_cast<uint8_t>(lesson))));
}

// Which line a finished screen's second row shows: until SessionOpen is
// learned it takes turns, four seconds apiece, with the line it normally
// carries - the running face's swipe hints borrow their row the same way.
constexpr bool showSessionOpenHint(uint16_t taught, uint32_t now) {
  return !lessonLearned(taught, Lesson::SessionOpen) && (now / 4000UL) % 2 == 1;
}

// ---------------------------------------------------------------------------
// The session summary
// ---------------------------------------------------------------------------
// A session closed by the owner ends on a card - what was focused, out of how
// long the session stood open - for SESSION_SUMMARY_MS, or until a tap or a
// turn, and then the clock. Nothing else on the cube shows a session as the
// thing that adds the timers up, and it is the moment the two figures the
// product keeps apart, tracked work and wall time, can be read side by side.
// A session the cube closed itself (the inactivity timeout, the battery, an
// unanswered idle guard) goes straight to the clock: nobody is there to read
// it, and the battery's own notice already takes the standby face.
constexpr uint32_t SESSION_SUMMARY_MS = 15000;

constexpr bool sessionSummaryShown(bool automatic) { return !automatic; }

// A span as the glass writes one: "42m", "1h", "1h 5m"; under a minute is
// "0m", because the card reports tracked minutes and does not round up.
inline void spanText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const unsigned long minutes = seconds / 60UL;
  if (minutes < 60) {
    snprintf(out, size, "%lum", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh", minutes / 60);
  } else {
    snprintf(out, size, "%luh %lum", minutes / 60, minutes % 60);
  }
}

// The line under the figure: the session's wall time, which carries pauses,
// moves and waiting that the figure above it does not.
// Larger text says "in 2h 5m": the full line needs 225 px at 12 pt for the
// widest span, and the row has 214.
inline void sessionSpanText(uint32_t wallSeconds, char* out, size_t size,
                            bool brief = false) {
  if (out == nullptr || size == 0) return;
  char span[16];
  spanText(wallSeconds, span, sizeof(span));
  snprintf(out, size, brief ? "in %s" : "in a %s session", span);
}

// ---------------------------------------------------------------------------
// The setup preview's clock
// ---------------------------------------------------------------------------
// The glass runs a previewed side fast, as the browser's figure does: a
// countdown fills in ten seconds and holds full for two, and a count-up gains
// a minute - one turn of the orbit pip - every four seconds.
constexpr uint32_t SETUP_PREVIEW_FILL_MS = 10000;

constexpr uint32_t SETUP_PREVIEW_CYCLE_MS = 12000;

constexpr uint32_t SETUP_PREVIEW_SPEED = 15;

constexpr float setupPreviewFill(uint32_t ranMs) {
  return (ranMs % SETUP_PREVIEW_CYCLE_MS) >= SETUP_PREVIEW_FILL_MS
             ? 1.0f
             : static_cast<float>(ranMs % SETUP_PREVIEW_CYCLE_MS) /
                   static_cast<float>(SETUP_PREVIEW_FILL_MS);
}

// ---------------------------------------------------------------------------
// The setup practice
// ---------------------------------------------------------------------------
// Setup's sixth step runs one real session with nothing recorded, in five
// beats: start a timer, pause it by lifting, glance at the clock, rest on
// break, and end the session. The glass says what to do next in the row the
// lessons borrow (practiceCue() below), and the page keeps a map of the five
// beats that follows the stage the cube reports, so neither surface claims a
// step the cube did not see.
//
// Each event is the beat it completes. The marker only goes forward, and an
// event further along carries it past anything skipped: resting the cube on
// break before glancing still reaches the last beat.
enum class PracticeEvent : uint8_t {
  Established = 0,  // the settle passed and the timer counts
  SetBack = 1,      // a counting timer lifted and set back on the same side
  Glance = 2,       // the clock pulled down over the timer
  BreakSide = 3,    // the break selector
  Summary = 4,      // the session ended and added up
};

// The marker after the last beat: practice is over.
constexpr uint8_t PRACTICE_BEATS = 5;
constexpr uint8_t PRACTICE_DONE = PRACTICE_BEATS;

constexpr uint8_t practiceStageAfter(uint8_t stage, PracticeEvent event) {
  return static_cast<uint8_t>(event) + 1 > stage
             ? static_cast<uint8_t>(static_cast<uint8_t>(event) + 1)
             : stage;
}

// Which screen is asking for the next instruction.
enum class PracticeFace : uint8_t {
  Clock,     // standby, and the clock pulled down over a timer
  Waiting,   // a session open with no side read yet
  Running,   // a counting timer, work or break
};

// What the glass tells the owner to do next, in the 9 pt face; "" when this
// face has nothing to add at this beat. practiceCueShort() is the same line
// for larger text, where the 12 pt face has to fit the same row. Both are
// measured by check_layout.py.
constexpr const char* practiceCue(uint8_t stage, PracticeFace face) {
  return face == PracticeFace::Clock
             ? (stage == 0 ? "Press Start session"
                : stage == 3 ? "Push up to go back"
                             : "")
         : face == PracticeFace::Waiting
             ? (stage == 0 ? "Turn side 1 down" : "")
         : stage <= 1 ? "Lift the cube"
         : stage == 2 ? "Pull down for clock"
         : stage == 3 ? "Rest on break"
         : stage == 4 ? "Push up to end"
                      : "";
}
constexpr const char* practiceCueShort(uint8_t stage, PracticeFace face) {
  return face == PracticeFace::Clock
             ? (stage == 0 ? "Press Start"
                : stage == 3 ? "Push up"
                             : "")
         : face == PracticeFace::Waiting
             ? (stage == 0 ? "Side 1 down" : "")
         : stage <= 1 ? "Lift the cube"
         : stage == 2 ? "Pull for clock"
         : stage == 3 ? "Rest on break"
         : stage == 4 ? "Push to end"
                      : "";
}

// The beat the running face's eyebrow counts, "Practice N of 5": the one the
// owner is on, held at the last once it is done.
constexpr uint8_t practiceBeatShown(uint8_t stage) {
  return stage < PRACTICE_BEATS ? static_cast<uint8_t>(stage + 1) : PRACTICE_BEATS;
}

// The step's page keeps practice alive by asking for the stage twice a second,
// so the map keeps up with the hand. A minute without a request ends it: long enough for a phone
// that locked its screen while both hands were on the cube, short enough that
// a closed tab does not leave the glass in practice for the rest of setup.
constexpr uint32_t PRACTICE_KEEPALIVE_MS = 60000;

// How long a screen shown on request - the finish, during practice - holds
// the glass before handing it back.
constexpr uint32_t SCREEN_PREVIEW_MS = 10000;

// ---------------------------------------------------------------------------
// Showing a screen on the cube from the browser
// ---------------------------------------------------------------------------
// The help page's screen cards, and setup's practice, can put a screen on the
// glass for SCREEN_PREVIEW_MS. It is a write to the glass from the network, so
// it is judged in one place, like /control's verbs: the browser's answer comes
// from here, and AppController asks again before showing anything.
//
// A preview only ever stands over the idle clock. Over a timer it would hide
// the count; over an open session, a finished screen or a question it would
// stand where the owner is owed an answer; over the menu, someone is at the
// cube. So the rule is not "what is safe to cover" but "is there nothing to
// cover".
struct PreviewGlass {
  // Setup finished (or practising), and not on the setup, calibration or sleep
  // screens.
  bool ready = false;
  bool menuOpen = false;
  bool sessionOpen = false;  // a session, or any timer, open
  // The clock, dimmed or lit, the summary card or another preview, or a dark
  // glass over the clock: the screens with nothing on them to lose.
  bool onClock = false;
};

enum class PreviewVerdict : uint8_t { Accept, NotReady, MenuOpen, SessionOpen, Elsewhere };

constexpr PreviewVerdict previewVerdict(const PreviewGlass& glass) {
  return !glass.ready      ? PreviewVerdict::NotReady
         : glass.menuOpen  ? PreviewVerdict::MenuOpen
         : glass.sessionOpen ? PreviewVerdict::SessionOpen
         : !glass.onClock  ? PreviewVerdict::Elsewhere
                           : PreviewVerdict::Accept;
}

inline const char* previewVerdictText(PreviewVerdict verdict) {
  switch (verdict) {
    case PreviewVerdict::Accept: return "On the cube for ten seconds.";
    case PreviewVerdict::NotReady: return "The cube is not on its clock yet.";
    case PreviewVerdict::MenuOpen: return "The cube's menu is open. Close it first.";
    case PreviewVerdict::SessionOpen:
      return "A session is open. Screens are shown only over the clock.";
    case PreviewVerdict::Elsewhere: return "The cube is showing something else. Try again from the clock.";
  }
  return "The cube is not on its clock yet.";
}
