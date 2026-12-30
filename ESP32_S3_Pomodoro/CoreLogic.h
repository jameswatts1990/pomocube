#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Hardware-independent logic shared by the firmware and desktop tests.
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

constexpr bool calibrationComplete(uint8_t mask) {
  return (mask & 0x1FU) == 0x1FU;
}

// ---------------------------------------------------------------------------
// Colour blending
// ---------------------------------------------------------------------------
// Linear blend of two RGB565 values, each channel at its own bit depth. The
// clamp is load-bearing rather than defensive: an amount above one overshoots
// the five bits red is given, and the carry lands in green, so an unclamped
// 1.5 towards mint returns a dark blue-grey rather than a brighter mint. It
// lives here rather than in AppController.cpp so a host test can prove that.
constexpr uint16_t mixRgb565(uint16_t from, uint16_t to, float amount) {
  const float a = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
  const int32_t fr = (from >> 11) & 0x1F;
  const int32_t fg = (from >> 5) & 0x3F;
  const int32_t fb = from & 0x1F;
  const int32_t tr = (to >> 11) & 0x1F;
  const int32_t tg = (to >> 5) & 0x3F;
  const int32_t tb = to & 0x1F;
  return static_cast<uint16_t>(
      ((fr + static_cast<int32_t>((tr - fr) * a)) << 11) |
      ((fg + static_cast<int32_t>((tg - fg) * a)) << 5) |
      (fb + static_cast<int32_t>((tb - fb) * a)));
}

// ---------------------------------------------------------------------------
// The boot reveal: the backlight, not the paint
// ---------------------------------------------------------------------------
// The brand mark rising out of a dark glass. It is the one fade on the device
// that has to be smooth rather than merely quick, and DESIGN.md 10 rules out
// doing it with colour, so the frame is drawn whole with the backlight off and
// only the light behind it moves.
//
// Two curves, one inside the other. Time is eased with a smoothstep, so the
// light leaves black gently and settles without a visible stop. That eased
// value is treated as perceived lightness and cubed into backlight duty,
// because the eye's lightness is roughly the cube root of luminance: a linear
// duty ramp looks like a jump out of black followed by a long plateau, which is
// exactly the ordinary 250 ms fade-up and exactly what this is not.
//
// The cube is also why the backlight runs at BACKLIGHT_DUTY_BITS rather than at
// eight: the bottom of a cubed ramp spends a quarter of its time below 1/255,
// and at eight bits that quarter arrives as a few visible steps out of black.
constexpr uint32_t BOOT_REVEAL_MS = 1400UL;
constexpr uint8_t BACKLIGHT_DUTY_BITS = 12;
constexpr uint16_t BACKLIGHT_DUTY_MAX = (1U << BACKLIGHT_DUTY_BITS) - 1U;

// A 0-255 brightness level as a full-resolution duty, end to end: 0 stays 0 and
// 255 reaches BACKLIGHT_DUTY_MAX, so the ordinary levels light the glass
// exactly as they did at eight bits.
constexpr uint16_t backlightDuty(uint8_t level) {
  return static_cast<uint16_t>((static_cast<uint32_t>(level) *
                                BACKLIGHT_DUTY_MAX + 127U) / 255U);
}

// The duty the reveal has reached `elapsed` ms in, towards `targetDuty`.
// Integer throughout, in 1/1024ths, so the host test and the board agree to
// the count.
constexpr uint16_t bootRevealDuty(uint32_t elapsed, uint32_t duration,
                                  uint16_t targetDuty) {
  if (duration == 0 || elapsed >= duration) return targetDuty;
  const uint64_t t = static_cast<uint64_t>(elapsed) * 1024U / duration;
  const uint64_t eased = t * t * (3U * 1024U - 2U * t) / (1024U * 1024U);
  return static_cast<uint16_t>(targetDuty * eased * eased * eased /
                               (1024ULL * 1024ULL * 1024ULL));
}

static_assert(backlightDuty(0) == 0 && backlightDuty(255) == BACKLIGHT_DUTY_MAX,
              "the ordinary levels must keep both ends of the range");
static_assert(bootRevealDuty(0, BOOT_REVEAL_MS, 4000) == 0 &&
                  bootRevealDuty(BOOT_REVEAL_MS, BOOT_REVEAL_MS, 4000) == 4000,
              "the reveal starts dark and ends exactly on its target");
static_assert(bootRevealDuty(BOOT_REVEAL_MS / 2, BOOT_REVEAL_MS, 4096) == 512,
              "halfway in time is halfway in lightness, an eighth in duty");

// ---------------------------------------------------------------------------
// The finished screens: the backlight, not the ground
// ---------------------------------------------------------------------------
// Pomodoro complete and Break over hold the glass until they are answered, and
// say so with the backlight rather than with paint. The ground used to lean 18%
// towards a pale tint of the activity colour and back; on the glass that read
// as the screen going washed-out and then dark again, never as light. A duty
// change is the one thing the eye takes as brighter, and it is free to draw:
// the frame stays still, so the canvas is flushed only when a label changes.
//
// Three phases, on two clocks:
//
// The bell. For the first three seconds after the timer ends, three pulses to
// full and back to the low level - the finish itself, and the part meant to be
// caught from the corner of an eye. Phased from the bell, so a press that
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
constexpr uint32_t COMPLETION_PULSE_MS = 1000UL;
constexpr uint32_t COMPLETION_PULSE_HIGH_MS = 400UL;
constexpr uint8_t COMPLETION_PULSES = 3;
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
// event its own tap, so it is known before it is read; the cube's only voice
// is the backlight, and both finished screens used to ring the same three
// pulses. Work done keeps them - the bell owners already know. Break over
// rings once, a long swell: high for half the bell and then down. They differ
// in COUNT rather than in speed, because BoardHardware's fades (250 ms up,
// 900 ms down) would blur any pattern quicker than the pulses already are;
// three against one survives the fade and reads from the corner of an eye.
// Same length, so everything phased from the end of the bell is unchanged.
enum class FinishKind : uint8_t { Work, Break };
constexpr uint32_t COMPLETION_SWELL_HIGH_MS = COMPLETION_BELL_MS / 2;

constexpr uint8_t completionBellBacklight(uint32_t sinceRungMs, uint8_t active,
                                          FinishKind kind = FinishKind::Work) {
  return (kind == FinishKind::Break
              ? sinceRungMs % COMPLETION_BELL_MS < COMPLETION_SWELL_HIGH_MS
              : sinceRungMs % COMPLETION_PULSE_MS < COMPLETION_PULSE_HIGH_MS)
             ? 255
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
// rings: it is the finish itself, three seconds long, and whoever set a timer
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

// ---------------------------------------------------------------------------
// Life-support reminders
// ---------------------------------------------------------------------------
// Four reminders that ask for water, a stretch, a look away from the glass, or
// whatever the owner named the fourth. Each one is a notice the cube raises over
// a running timer for one pulse and then takes away itself: it never pauses the
// count, never writes history, and never becomes a screen the owner has to
// answer. The three fixed ones carry their identity here, in code, because a
// colour and a name the owner cannot edit are the product's rather than theirs;
// only the manual reminder's are stored.
//
// The declaration order below is the order everything uses - the stored array,
// the browser's form, and the order two reminders falling due on the same pass
// are shown in. The named rhythms are staggered so that collision does not
// happen (LIFE_SUPPORT_STAGGER_MS below), but intervals the owner typed can
// still meet, and the manual reminder is never staggered.
enum class LifeSupportKind : uint8_t { Stretch, Hydration, Screen, Manual };
constexpr uint8_t LIFE_SUPPORT_KINDS = 4;
// No kind is due. Kept as a value rather than a separate flag so the "which one
// next" answer is one field with one meaning.
constexpr uint8_t LIFE_SUPPORT_NONE = 0xFF;

constexpr uint8_t lifeSupportIndex(LifeSupportKind kind) {
  return static_cast<uint8_t>(kind);
}

// The intervals of TRACKED WORK each reminder ships with, in minutes. Zero is
// the manual reminder's: it has no default interval, and an interval of zero is
// what "not set yet" means everywhere below, so a manual reminder switched on
// before it has been given one stays quiet rather than firing at some invented
// cadence.
//
// The three are the common workplace advice rather than a standard - the UK's
// display screen rules ask for short, frequent breaks without fixing a number:
// move every half hour, the 20-20-20 rule for eyes, a drink each hour. This
// table is what the schema-11 migration fills and must not move; a new cube's
// drink is HYDRATION_FIRST_BOOT_MINUTES, half an hour, which is Regular.
constexpr uint16_t LIFE_SUPPORT_DEFAULT_MINUTES[LIFE_SUPPORT_KINDS] = {30, 60,
                                                                      20, 0};
constexpr uint16_t LIFE_SUPPORT_MAX_MINUTES = 240;
// The manual reminder's name, bounded to what the 18 pt face can hold on a row
// of the circle rather than to the 24 characters an activity name gets: this
// name is the whole of the message, where an activity name sits under a figure
// that is the subject.
constexpr size_t LIFE_SUPPORT_NAME_SIZE = 17;

// Sentence case, as all the product's copy is. The manual reminder answers with
// an empty string: its name comes from the configuration, and a default here
// would be a name the owner never chose appearing on the glass.
constexpr const char* lifeSupportName(LifeSupportKind kind) {
  return kind == LifeSupportKind::Stretch     ? "Stretch break"
         : kind == LifeSupportKind::Hydration ? "Hydration break"
         : kind == LifeSupportKind::Screen    ? "Screen break"
                                              : "";
}

// A reminder runs only when it is switched on AND has an interval. Both halves
// are asked here so the browser, the device menu and the loop cannot answer the
// question differently - the menu's count of what is running would otherwise
// include a reminder that never fires.
constexpr bool lifeSupportArmed(bool enabled, uint16_t intervalMinutes) {
  return enabled && intervalMinutes > 0;
}

constexpr uint32_t lifeSupportIntervalMs(uint16_t intervalMinutes) {
  return static_cast<uint32_t>(intervalMinutes) * 60000UL;
}

// Whether a reminder's own clock has reached its interval. The clock counts
// tracked work and nothing else, so this is a plain comparison rather than an
// elapsedMs() rollover test: it is a duration the firmware accumulated, not a
// difference of two millis() readings.
constexpr bool lifeSupportDue(uint32_t elapsedMs, uint16_t intervalMinutes) {
  return intervalMinutes > 0 &&
         elapsedMs >= lifeSupportIntervalMs(intervalMinutes);
}

// Which reminder to show next, out of those waiting. Only one notice can be on
// the glass at a time and two can fall due on the same pass, so the order has
// to be decided somewhere; deciding it here rather than at the raise site is
// what keeps it the declaration order above rather than whichever arm of an if
// was written first.
constexpr uint8_t firstDueLifeSupport(const bool* due) {
  for (uint8_t index = 0; index < LIFE_SUPPORT_KINDS; ++index) {
    if (due[index]) return index;
  }
  return LIFE_SUPPORT_NONE;
}

// The stagger (A62). Intervals of 30, 30 and 20 minutes - the rhythm a new
// cube ships with - share their multiples, so counted from the same zero the
// three would fall due together every hour, and two of them every half hour.
// No choice of round intervals avoids that for long, so instead each clock
// starts a fixed lag behind the stretch's after every reset: the drink five
// minutes behind, the screen break two and a half. A clock restarts when its
// reminder comes due (advanceLifeSupport), and every clock advances on the
// same tracked time, so the lag is a phase that holds for the whole session
// rather than only for the first round.
//
// The figures were searched for, not picked: they are the smallest lags that
// keep every pair of the three named rhythms at least two and a half minutes
// apart for eight hours of work, which the host test checks. With the
// Frequent rhythm's 15 and 20 minutes no lag does better than that. The cost
// is that a drink falls due at 35 minutes of work rather than 30, once per
// session. The manual reminder is the owner's and is not moved.
constexpr uint32_t LIFE_SUPPORT_STAGGER_MS[LIFE_SUPPORT_KINDS] = {
    0UL, 5UL * 60000UL, 150000UL, 0UL};
constexpr uint32_t LIFE_SUPPORT_MIN_SEPARATION_MS = 150000UL;

constexpr uint32_t lifeSupportStaggerMs(uint8_t index) {
  return index < LIFE_SUPPORT_KINDS ? LIFE_SUPPORT_STAGGER_MS[index] : 0;
}

// Reminders outside a session (A63, the owner's decision D4). Opt-in, and the
// one place the product counts wall time rather than tracked work: the
// meetings and email an owner never starts a session for are exactly the hours
// a stretch and a drink go missing, and with no timer there is no tracked work
// to count. So the clocks advance on the loop's own time, but only on the
// standby clock, only with no session open, and only inside the owner's
// working hours - which need a valid clock, so a cube that has lost its time
// counts nothing rather than reminding at three in the morning.
constexpr bool remindersCountOutside(bool optedIn, bool sessionOpen,
                                     bool onStandby, uint16_t workdayStart,
                                     uint16_t workdayEnd,
                                     int16_t minuteOfDay) {
  return optedIn && !sessionOpen && onStandby &&
         dailyWindowNow(true, workdayStart, workdayEnd, minuteOfDay);
}

// How much of a tick reaches a clock once its lag is paid off.
constexpr uint32_t lifeSupportPastLag(uint32_t lagMs, uint32_t deltaMs) {
  return deltaMs > lagMs ? deltaMs - lagMs : 0;
}

// ---------------------------------------------------------------------------
// The pulse
// ---------------------------------------------------------------------------
// The notice's ground goes from ink to the reminder's colour and back, and
// repeats for as long as the notice stands - so it opens and closes on the
// ground the timer behind it uses and there is no cut from a lit screen back to
// a dark one. Four steps on a 300 ms slot: the slot has to stay longer than the
// 250 ms animation cadence in loop() or a sample steps over one, and eight
// slots of it is one 2.4-second pulse.
//
// One pulse used to be the whole notice, and 2.4 seconds was too short: on a
// glass that had already dimmed, an owner who glanced up caught the end of it
// or nothing. How long it stands is now the owner's (lifeSupportShowMs()).
//
// Four steps also bounds what it costs. Arduino_Canvas_Indexed gives every
// distinct RGB565 value a palette slot it never reclaims, so the four
// reminders spend sixteen between them, once - and three each in practice,
// since step zero is the ink every other screen already uses.
constexpr uint8_t LIFE_PULSE_STEPS = 4;
constexpr uint32_t LIFE_PULSE_SLOT_MS = 300;
constexpr uint8_t LIFE_PULSE_SLOTS = LIFE_PULSE_STEPS * 2;  // up, then back down
constexpr uint32_t LIFE_PULSE_MS = LIFE_PULSE_SLOT_MS * LIFE_PULSE_SLOTS;

// Which of the four tones is showing, sinceMs after the notice appeared. Fed
// the time since the screen appeared rather than millis() itself: the
// unsigned difference wraps exactly where an absolute now % period does not,
// and the pulse then opens at the ink end.
constexpr uint8_t lifePulseStep(uint32_t sinceMs) {
  const uint32_t slot = (sinceMs / LIFE_PULSE_SLOT_MS) % LIFE_PULSE_SLOTS;
  return static_cast<uint8_t>(slot < LIFE_PULSE_STEPS
                                  ? slot
                                  : LIFE_PULSE_SLOTS - 1 - slot);
}

// How long a reminder stands on the glass, as the owner set it in seconds,
// rounded to the nearest whole pulse so it still ends on the ink frame it
// opened on. Ten seconds is four pulses, 9.6 s. Out-of-range values are held
// to the range rather than trusted, and never less than one pulse.
constexpr uint16_t LIFE_SHOW_DEFAULT_SECONDS = 10;
constexpr uint16_t LIFE_SHOW_MIN_SECONDS = 3;
constexpr uint16_t LIFE_SHOW_MAX_SECONDS = 60;

constexpr uint32_t lifeSupportShowMs(uint32_t seconds) {
  const uint32_t held = seconds < LIFE_SHOW_MIN_SECONDS   ? LIFE_SHOW_MIN_SECONDS
                        : seconds > LIFE_SHOW_MAX_SECONDS ? LIFE_SHOW_MAX_SECONDS
                                                          : seconds;
  const uint32_t pulses = (held * 1000UL + LIFE_PULSE_MS / 2) / LIFE_PULSE_MS;
  return (pulses < 1 ? 1 : pulses) * LIFE_PULSE_MS;
}

// Which display time a notice stands for. The screen break has its own, so
// that twenty seconds of looking away can be twenty seconds without holding a
// drink or a stretch on the glass as long; the others share the owner's one.
constexpr uint32_t lifeSupportShowSecondsFor(uint8_t index,
                                             uint32_t sharedSeconds,
                                             uint32_t screenSeconds) {
  return index == static_cast<uint8_t>(LifeSupportKind::Screen) ? screenSeconds
                                                                : sharedSeconds;
}

// The ground that step paints: ink at step 0, the colour itself at the top.
// It reaches the whole way to the colour, because the notice
// has to be seen from across the desk by someone who is not looking at it.
constexpr uint16_t lifePulseTone(uint16_t ink, uint16_t colour, uint8_t step) {
  const uint8_t held = step >= LIFE_PULSE_STEPS ? LIFE_PULSE_STEPS - 1 : step;
  return mixRgb565(ink, colour, static_cast<float>(held) /
                                    static_cast<float>(LIFE_PULSE_STEPS - 1));
}

// ---------------------------------------------------------------------------
// The life-support icons' colours
// ---------------------------------------------------------------------------
// The icons are lit art drawn by scripts/lifeart.py (LifeArt.h), and they are
// stored as shade maps rather than pictures: a level per pixel, coloured here
// at the moment of drawing. Two reasons. The manual reminder's ground is the
// owner's choice, so no colour baked at build time could match it; and the
// ground under every icon pulses, so an edge anti-aliased against one tone
// would show a fringe on the other three. The glass and the web both colour
// through lifeArtShade(), so the two surfaces cannot drift.
//
// The ramp runs from the ground pulled most of the way to paper, through paper
// at four fifths, to white at the glint: the shadows carry the reminder's hue,
// which is what keeps the four apart at a glance, and the lit side is the
// paper the flat icons were, so the notice reads as it always did from across
// a desk. scripts/lifeart.py reads these three numbers to draw the art, so
// they are written as plain literals.
constexpr uint8_t LIFE_ART_LEVELS = 9;
constexpr uint8_t LIFE_ART_EDGE_LIGHT = 10;
constexpr uint8_t LIFE_ART_EDGE_DARK = 11;
static_assert(LIFE_ART_EDGE_LIGHT == LIFE_ART_LEVELS + 1 &&
                  LIFE_ART_EDGE_DARK == LIFE_ART_LEVELS + 2 &&
                  LIFE_ART_EDGE_DARK < 16,
              "an icon's indices are 0, the levels, then the two edges, in "
              "one nibble");
// The shade each kind of edge pixel stands for before it is halved with the
// tone under it.
constexpr uint8_t LIFE_ART_EDGE_LIGHT_SHADE = 7;
constexpr uint8_t LIFE_ART_EDGE_DARK_SHADE = 2;
// How far the deepest shade is pulled from the ground towards paper, and where
// on the ramp paper itself falls.
constexpr float LIFE_ART_SHADOW_MIX = 0.38f;
constexpr float LIFE_ART_PAPER_AT = 0.82f;

constexpr uint16_t lifeArtShade(uint8_t level, uint16_t ground,
                                uint16_t paper) {
  const float t = level >= LIFE_ART_LEVELS - 1
                      ? 1.0f
                      : static_cast<float>(level) /
                            static_cast<float>(LIFE_ART_LEVELS - 1);
  return t < LIFE_ART_PAPER_AT
             ? mixRgb565(mixRgb565(ground, paper, LIFE_ART_SHADOW_MIX), paper,
                         t / LIFE_ART_PAPER_AT)
             : mixRgb565(paper, 0xFFFF,
                         (t - LIFE_ART_PAPER_AT) / (1.0f - LIFE_ART_PAPER_AT));
}

// The colour an icon's index takes this frame. tone is what is actually on the
// glass under the icon (the pulse's current step), which index 0 leaves alone
// and the two edges are halved with.
//
// What it costs the indexed canvas, which never gives a slot back (DESIGN.md
// 10): nine shades per reminder, and two edges per pulse tone - about sixty
// for the four built-in reminders, spent once, and nine or so more each time
// the owner settles on a new colour for their own.
constexpr uint16_t lifeArtColour(uint8_t index, uint16_t ground, uint16_t tone,
                                 uint16_t paper) {
  return index == 0 ? tone
         : index <= LIFE_ART_LEVELS
             ? lifeArtShade(static_cast<uint8_t>(index - 1), ground, paper)
         : index == LIFE_ART_EDGE_LIGHT
             ? mixRgb565(lifeArtShade(LIFE_ART_EDGE_LIGHT_SHADE, ground, paper),
                         tone, 0.5f)
         : index == LIFE_ART_EDGE_DARK
             ? mixRgb565(lifeArtShade(LIFE_ART_EDGE_DARK_SHADE, ground, paper),
                         tone, 0.5f)
             : tone;
}

// ---------------------------------------------------------------------------
// Relative luminance, in integers
// ---------------------------------------------------------------------------
// The sRGB transfer function applied to each channel at its own bit depth and
// scaled to 0..65535, so a colour's WCAG relative luminance can be had on the
// render path without powf(). 192 bytes of flash for the two tables, and the
// answer is the real one rather than a gamma-2 approximation - which matters
// because the thing it decides is whether text is legible, and a proxy that is
// wrong by a few percent either refuses colours that were fine or accepts ones
// that are not.
constexpr uint16_t SRGB_LIN5[32] = {
        0,   159,   340,   599,   997,  1453,  2013,  2681,
     3570,  4488,  5530,  6700,  8177,  9635, 11235, 12980,
    15122, 17187, 19407, 21787, 24658, 27386, 30282, 33350,
    37008, 40449, 44069, 47871, 52369, 56567, 60955, 65535,
};
constexpr uint16_t SRGB_LIN6[64] = {
        0,    80,   159,   241,   340,   458,   599,   761,
      947,  1156,  1391,  1651,  1937,  2250,  2592,  2961,
     3464,  3900,  4366,  4864,  5392,  5953,  6547,  7174,
     7834,  8528,  9258, 10022, 10822, 11658, 12530, 13440,
    14629, 15623, 16656, 17727, 18837, 19987, 21177, 22407,
    23678, 24990, 26344, 27739, 29176, 30656, 32179, 33745,
    35764, 37429, 39138, 40891, 42690, 44534, 46423, 48359,
    50341, 52369, 54445, 56567, 58737, 60955, 63221, 65535,
};

// 0..65535, matching the tables above.
constexpr uint32_t luminanceRgb565(uint16_t colour) {
  return (2126UL * SRGB_LIN5[(colour >> 11) & 0x1F] +
          7152UL * SRGB_LIN6[(colour >> 5) & 0x3F] +
          722UL * SRGB_LIN5[colour & 0x1F]) /
         10000UL;
}

// WCAG's 0.05 flare term, in the same units.
constexpr uint32_t LUMINANCE_FLARE = 3277;

// The brightest ground the given text colour can sit on and still clear 4.5:1.
// Expressed as a division by nine halves rather than by 4.5 so it stays integer
// arithmetic; the rounding is towards the safe side.
constexpr uint32_t maxGroundLuminance(uint16_t textColour) {
  return (luminanceRgb565(textColour) + LUMINANCE_FLARE) * 2UL / 9UL -
         LUMINANCE_FLARE;
}

// ---------------------------------------------------------------------------
// The ground dip: a change of register hidden behind the backlight
// ---------------------------------------------------------------------------
// The harshest thing the glass does is cut from a paper screen to an ink one,
// or back, at full duty: a whole disc jumping from #f3f1eb to #141916, and the
// flush that carries it scanning down the panel over some 15 ms. DESIGN.md 10
// says to move the backlight rather than the paint wherever an animation only
// has to soften something, so this does: the duty drops before the new frame
// is flushed and rises back to the owner's level over GROUND_DIP_MS. Nothing
// is drawn for it, it takes no palette slot, and it only ever lowers the light.
//
// The floor is a lightness, not a duty, for the reason bootRevealDuty() works
// in lightness: the eye reads the cube of duty as brightness, so 72% lightness
// is about 37% duty and reads as a dip rather than a blackout. The rise is
// eased in time and cubed into duty, which makes it even to the eye.
constexpr uint32_t GROUND_DIP_MS = 180UL;
constexpr uint16_t GROUND_DIP_FLOOR_LIGHTNESS = 737;  // of 1024, about 72%
// Below this level the dip is skipped altogether. The dim faces sit at 20 to
// 50, and a third of those is near enough black to read as the screen failing
// rather than as softness; a dim glass is also not bright enough for the cut
// to be harsh in the first place.
constexpr uint8_t GROUND_DIP_MIN_LEVEL = 64;

constexpr uint16_t groundDipDuty(uint32_t elapsed, uint16_t targetDuty) {
  if (elapsed >= GROUND_DIP_MS) return targetDuty;
  const uint64_t t = static_cast<uint64_t>(elapsed) * 1024U / GROUND_DIP_MS;
  const uint64_t eased = t * t * (3U * 1024U - 2U * t) / (1024U * 1024U);
  const uint64_t light = GROUND_DIP_FLOOR_LIGHTNESS +
                         (1024U - GROUND_DIP_FLOOR_LIGHTNESS) * eased / 1024U;
  return static_cast<uint16_t>(targetDuty * light * light * light /
                               (1024ULL * 1024ULL * 1024ULL));
}

// Which side of the line a ground sits on. Halfway in relative luminance, which
// puts paper and every accent on the light side and ink, ink surface and the
// four life-support grounds on the dark one.
constexpr bool groundIsLight(uint16_t colour) {
  return luminanceRgb565(colour) >= 32768UL;
}

// A dip is wanted only when the frame about to go out changes register. Two
// paper screens, or two ink ones, share a ground and the cut between them is
// only the content changing, which needs no hiding.
constexpr bool groundDipWanted(uint16_t shownGround, uint16_t nextGround) {
  return groundIsLight(shownGround) != groundIsLight(nextGround);
}

static_assert(groundDipDuty(0, 4095) < 4095 / 2 &&
                  groundDipDuty(0, 4095) > 4095 / 4,
              "the dip lands between a quarter and a half of the duty");
static_assert(groundDipDuty(GROUND_DIP_MS, 4095) == 4095 &&
                  groundDipDuty(UINT32_MAX, 4095) == 4095,
              "the dip ends exactly on the owner's level and never above it");

// A colour the owner picked, darkened towards ink until light text clears the
// contrast floor on it - and returned untouched when it already does.
//
// The manual reminder takes any of the 65536 colours the panel can hold, and
// the icon and name on its notice are paper, so a pale choice would be paper
// text on a near-paper ground. The alternative to darkening the colour was
// switching the text colour partway up the pulse, which is a face changing its
// mind in front of the owner. This is applied on the way INTO storage, in
// ConfigStore::validate(), so the browser shows back the colour the cube will
// actually paint - the same bargain the side colours already make with RGB565
// quantisation - and the renderer has nothing to decide.
//
// Idempotent by construction: a colour that clears the floor leaves the loop
// immediately, so validating twice cannot darken it twice. Four steps is the
// most any colour needs, measured over all 65536; the bound is eight.
constexpr uint16_t readableGroundRgb565(uint16_t colour, uint16_t ink,
                                        uint16_t textColour) {
  const uint32_t ceiling = maxGroundLuminance(textColour);
  uint16_t ground = colour;
  for (uint8_t step = 0; step < 8 && luminanceRgb565(ground) > ceiling;
       ++step) {
    ground = mixRgb565(ground, ink, 0.25f);
  }
  return ground;
}

// ---------------------------------------------------------------------------
// Side numbering: the shared language between the printed inserts and the code
// ---------------------------------------------------------------------------
// A single reference pose fixes every side number. Hold the cube so the glass
// faces you and the interface reads upright. From there:
//
//                     side 2  - the wall above the glass
//                   _______________
//                  |               |
//   side 1         |               |         side 3
//   the wall       |    glass 6    |         the wall
//   on your left   |               |         on your right
//                  |_______________|
//                     side 4  - the wall below the glass, which is the face
//                               the cube rests on in this pose
//
//   side 5  the base, directly behind the glass. Resting on it leaves the
//           screen horizontal and facing the ceiling: that is break mode.
//   side 6  the glass itself. Deliberately not an activity - resting the cube
//           screen-down matches no side, which pauses tracking.
//
// "Side N" always means the face carrying the printed numeral N, and a side is
// chosen by resting that face on the desk. Sides 1-4 are the activities and
// side 5 opens the break selector, so only 1-5 are ever calibrated.
constexpr uint8_t POMO_SIDES = 5;
constexpr uint8_t POMO_ACTIVITY_SIDES = 4;
constexpr uint8_t POMO_BREAK_SIDE = 5;
constexpr uint8_t POMO_GLASS_SIDE = 6;

// sideAxis[N - 1] holds the IMU axis pointing UP, away from the desk, while
// side N is the resting face. It is therefore the negated outward normal of
// side N: a still accelerometer reads +1 g along whichever axis points at the
// ceiling, so the face against the desk is the opposite one.
//
// Sides 1-4 are walls, so they can only measure a horizontal axis (X or Y);
// side 5 is the base, so it can only measure the glass normal (Z). The sign of
// that normal follows from how the board is mounted rather than from the
// numbering, which is why calibration is left free to choose it.
constexpr bool wallAxis(int8_t axis) {
  return axis == 1 || axis == -1 || axis == 2 || axis == -2;
}

constexpr bool glassNormalAxis(int8_t axis) {
  return axis == 3 || axis == -3;
}

constexpr bool sideAxisPlausible(uint8_t side, int8_t axis) {
  return side >= 1 && side <= POMO_ACTIVITY_SIDES
             ? wallAxis(axis)
             : (side == POMO_BREAK_SIDE ? glassNormalAxis(axis) : false);
}

// How the board sits in the reference enclosure: its USB-C edge faces side 3,
// the wall on the right. This is the mounting "Skip and use the standard
// layout" assumes, confirmed on a built cube; any other mounting
// needs calibrating.
constexpr uint8_t POMO_USB_EDGE_SIDE = 3;

// Factory map for the numbering above in that mounting, used until calibration
// measures the real one. Derived from two facts, not guessed:
//
// - Waveshare's silkscreen beside the QMI8658 prints +X towards the USB-C edge,
//   +Y towards the battery connector and Z out of the back of the board, the
//   side facing the base. (The schematic says nothing about placement; the
//   board photo on the wiki does.)
// - rotationForAxis() is confirmed upright on all four walls of a real cube,
//   which pins the panel's native bottom to +X and its native left to +Y. The
//   silkscreen and the rotation agree, and a right-handed sensor then puts +Z
//   towards the base.
//
// So with the USB-C edge on side 3, +X points at side 3 and +Y at side 4, and
// the axis pointing up is the one leaving the opposite wall. The base reads -Z
// up. The map before this one assumed the USB-C edge on side 4 and also had
// the two Y walls the wrong way round, so its side 5 was the glass:
// tests/core_logic_test.cpp builds the map from the geometry to keep it honest.
constexpr int8_t defaultSideAxis(uint8_t side) {
  return side == 1 ? 1
       : side == 2 ? 2
       : side == 3 ? -1
       : side == 4 ? -2
       : side == POMO_BREAK_SIDE ? -3
       : 0;
}

// The factory map earlier firmware shipped (USB-C edge assumed on side 4,
// with Y reversed and the base read as +Z). A real board cannot capture it -
// its side 5 is the glass - so a stored map equal to it is a cube that took
// "Skip and use the standard layout" on the old firmware, and ConfigStore
// moves it onto the corrected map.
constexpr int8_t retiredDefaultSideAxis(uint8_t side) {
  return side == 1 ? 2
       : side == 2 ? 1
       : side == 3 ? -2
       : side == 4 ? -1
       : side == POMO_BREAK_SIDE ? 3
       : 0;
}

inline bool isRetiredDefaultSideMap(const int8_t* sideAxis) {
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    if (sideAxis[side - 1] != retiredDefaultSideAxis(side)) return false;
  }
  return true;
}

// Where the resting face sits in the reference pose, given the axis measured
// while the cube rests on it. This is what makes a capture checkable by eye:
// ask for side 2 and the cube should answer "above". Any other answer means
// the numeral on the desk is not the one the screen asked for - or the board
// is not in the reference mounting. Read off defaultSideAxis() rather than
// written out again, so the two cannot disagree.
//
// baseAxis is the calibrated side 5 axis, so the two Z directions are named
// from what the cube actually measured rather than from an assumed sign.
constexpr const char* restingFaceText(
    int8_t axis, int8_t baseAxis = defaultSideAxis(POMO_BREAK_SIDE)) {
  return axis == 0 ? "--"
       : axis == defaultSideAxis(1) ? "left"
       : axis == defaultSideAxis(2) ? "above"
       : axis == defaultSideAxis(3) ? "right"
       : axis == defaultSideAxis(4) ? "below"
       : axis == baseAxis ? "base"
       : "glass";
}

// The position side N occupies by definition, for prompts that have to name a
// face before anything has been measured. Shared by the screen and the web
// page so one wording change cannot leave the two disagreeing.
constexpr const char* sideDescription(uint8_t side) {
  return side == 1 ? "the wall on your left"
       : side == 2 ? "the wall above the glass"
       : side == 3 ? "the wall on your right"
       : side == 4 ? "the wall below the glass"
       : side == POMO_BREAK_SIDE ? "the base behind the glass"
       : side == POMO_GLASS_SIDE ? "the glass itself"
       : "an unnumbered face";
}

// The same positions without "the wall", for the calibration face under larger
// text. At 12 pt the full wording needs up to 279 px and the row at 100 leaves
// 220; these need at most 178. "the glass itself" already fits and is kept.
constexpr const char* sideDescriptionShort(uint8_t side) {
  return side == 1 ? "on your left"
       : side == 2 ? "above the glass"
       : side == 3 ? "on your right"
       : side == 4 ? "below the glass"
       : side == POMO_BREAK_SIDE ? "behind the glass"
       : side == POMO_GLASS_SIDE ? "the glass itself"
       : "unnumbered face";
}

// Example starting points offered on setup's sides step: who the owner is,
// and the four activities that person most often has to protect time for.
// Each side is a Pomodoro where the work is best boxed in - revision, admin,
// a review - and a timer that counts up where it runs as long as it takes or
// is billed by the hour: client work, an experiment, a bug, a flow of code.
// None names a break - side 5 is the break for everyone, so a persona never
// spends one of the four on it. Choosing one only fills the cards; the owner
// can still change any side before saving, and nothing records which was
// chosen. Names stay well inside ActivityConfig::name (24 characters) so the
// glass's fitted() never has to cut one.
struct SidePersona {
  const char* name;
  const char* sides[POMO_ACTIVITY_SIDES];
  // Bit i set: side i + 1 is a Pomodoro; clear: a timer that counts up.
  uint8_t pomodoroMask;
};

constexpr SidePersona SIDE_PERSONAS[] = {
  {"Student", {"Revision", "Coursework", "Reading", "Research"}, 0b0111},
  {"Freelancer", {"Designing", "Writing", "Admin", "Invoicing"}, 0b1100},
  {"Software developer", {"Coding", "Code review", "Debugging", "Docs"}, 0b1010},
  {"Researcher", {"Lab work", "Analysis", "Writing", "Reading"}, 0b1110},
  {"Remote worker", {"Deep work", "Email", "Planning", "Learning"}, 0b0111},
};
constexpr uint8_t SIDE_PERSONA_COUNT =
    sizeof(SIDE_PERSONAS) / sizeof(SIDE_PERSONAS[0]);

constexpr bool personaSideIsPomodoro(const SidePersona& persona, uint8_t index) {
  return index < POMO_ACTIVITY_SIDES && (persona.pomodoroMask >> index) & 1;
}

// True when a measured axis agrees with the factory map for that side, which
// lets calibration tell the owner whether the face on the desk is the one the
// numbering expects. Side 5 accepts either glass normal direction so that a
// board mounted glass-out the other way still finishes calibrating.
//
// If every wall disagrees by the same quarter or half turn, the board is not
// in the reference mounting (POMO_USB_EDGE_SIDE). Captures stay correct either
// way, because they store the measured axis rather than the expected one.
constexpr bool axisMatchesNumbering(uint8_t side, int8_t axis) {
  return side == POMO_BREAK_SIDE ? glassNormalAxis(axis)
                                 : axis == defaultSideAxis(side);
}

// The order the guided calibration asks for the sides in. Side 4 comes first
// because resting on it stands the cube up with the glass facing the owner,
// which is the pose they are already holding; 1, 2 and 3 then walk round the
// remaining walls, and the base closes the set. Position is 0-based.
constexpr uint8_t calibrationOrder(uint8_t position) {
  return position == 0 ? 4
       : position == 1 ? 1
       : position == 2 ? 2
       : position == 3 ? 3
       : POMO_BREAK_SIDE;
}

constexpr uint8_t calibrationCaptured(uint8_t mask) {
  uint8_t captured = 0;
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    if (mask & (1U << (side - 1))) ++captured;
  }
  return captured;
}

// The side the guided flow should ask for next, or 0 once every side is
// captured. Derived from the stored mask rather than from a cursor, so a
// reload, a Back button, or a cube that arrives half-calibrated all resume at
// the right prompt instead of restarting or skipping a face.
constexpr uint8_t nextCalibrationSide(uint8_t mask) {
  for (uint8_t position = 0; position < POMO_SIDES; ++position) {
    const uint8_t side = calibrationOrder(position);
    if (!(mask & (1U << (side - 1)))) return side;
  }
  return 0;
}

// Only the four walls stand the cube upright, so only they give the screen a
// gravity-defined up to follow. Resting on the base (side 5) or the glass
// (side 6) leaves the panel horizontal, where every turn is equally correct:
// screens that track the resting face keep the turn they already had rather
// than snapping to an arbitrary one.
constexpr bool sideDefinesScreenUp(uint8_t side) {
  return side >= 1 && side <= POMO_ACTIVITY_SIDES;
}

// Whether a paused timer's screen should offer to start the face the cube is
// resting on, rather than closing the timer and starting it unasked.
//
// Pure, and here rather than inline in AppController, because the rule has four
// ways to say no and only one to say yes, and three of the four are silent on
// hardware until the wrong one fires: an offer over a provisional timer would
// discard work that was never written, an offer on the timer's own face would
// close a timer nobody asked to close, and an offer on a switched-off face would
// close one and start nothing. The one true case is the cheap one to notice.
//
// restingSideEnabled is read from the activity configuration and ignored for the
// break side, which carries no ActivityConfig and opens the break selector -
// still something the press can start.
constexpr bool offersSideStart(bool holdingTimer, bool stable,
                               uint8_t restingSide, uint8_t timerSide,
                               bool restingSideEnabled) {
  return holdingTimer && stable && restingSide != 0 &&
         restingSide != timerSide &&
         (restingSide == POMO_BREAK_SIDE || restingSideEnabled);
}

// Arduino_GFX rotation n turns what is drawn n * 90 degrees clockwise on the
// glass, so the map below runs anticlockwise through the four upright axes to
// cancel that out. Rotation 0 is the panel's native up: +X down, which is the
// board's USB-C edge on the desk. This is a fact about the board, not the
// enclosure - confirmed upright on all four walls of a real cube - so it holds
// in any mounting. In the reference mounting that edge faces side 3, so side 4
// is rotation 1. Side 5 (the base, screen facing up) has no gravity-defined
// "up", so it keeps rotation 0, and so does side 6 with the screen face down.
constexpr uint8_t rotationForAxis(int8_t axis) {
  return axis == 2 ? 3 : axis == -1 ? 0 : axis == -2 ? 1 : axis == 1 ? 2 : 0;
}

// The turn the screen should take for a measured gravity axis, given the one it
// already has. Stated in terms of what the accelerometer read rather than which
// numeral calibration wrote onto the face, so it still answers for a cube
// resting on a side nobody has taught it - and for one still in a hand, where
// no side matches at all. Off the walls it holds the current turn rather than
// taking rotationForAxis()'s fallback of zero: lying flat, no turn is more
// upright than another, and snapping to one spins the picture for a reason the
// owner cannot see. The rule sideDefinesScreenUp() states, applied to an axis.
constexpr uint8_t screenRotationForAxis(int8_t axis, uint8_t current) {
  return wallAxis(axis) ? rotationForAxis(axis)
                        : static_cast<uint8_t>(current & 0x03);
}

constexpr int8_t dominantAxis(float ax, float ay, float az,
                              float minimum = 0.72f) {
  float largest = ax < 0 ? -ax : ax;
  int8_t axis = ax >= 0 ? 1 : -1;
  const float absY = ay < 0 ? -ay : ay;
  const float absZ = az < 0 ? -az : az;
  if (absY > largest) {
    largest = absY;
    axis = ay >= 0 ? 2 : -2;
  }
  if (absZ > largest) {
    largest = absZ;
    axis = az >= 0 ? 3 : -3;
  }
  return largest >= minimum ? axis : 0;
}

// Returns the next supported schema, or zero when no safe migration exists.
constexpr uint32_t nextConfigSchemaVersion(uint32_t current) {
  return current == 3 ? 4 : current == 4 ? 5 : current == 5 ? 6
       : current == 6 ? 7 : current == 7 ? 8 : current == 8 ? 9
       : current == 9 ? 10 : current == 10 ? 11 : current == 11 ? 12
       : current == 12 ? 13 : current == 13 ? 14 : current == 14 ? 15
       : current == 15 ? 16
       : current == 16 ? 17 : current == 17 ? 18 : current == 18 ? 19
       : current == 19 ? 20 : current == 20 ? 21 : 0;
}

// ---------------------------------------------------------------------------
// Schema 19: the release's settings, stored ahead of the code that reads them
// ---------------------------------------------------------------------------
// One schema for every field this release needs, rather than one per feature:
// ConfigStore migrates a step at a time, and seven small bumps would be seven
// chances to strand a cube between them. Nothing reads these yet - the batches
// that build each behaviour wire them up - so every default below is the cube
// exactly as it behaved before the field existed.
//
// Kept here as one struct, appended whole to DeviceConfig, so that the defaults,
// the migration and the range checks are host-tested on the very type the cube
// stores. DeviceConfig itself cannot be: it lives behind Arduino.h.

// The order the saved networks are tried in. Last-success first tries
// lastJoinedNetwork before the rest, so a cube carried between home and office
// spends its first stage on the network it most likely sits beside. By slot is
// how the cube joined before it held four, and stays on offer on the Device
// page for an owner who wants network 1 asked first every time. The one
// default in this block that is not the old behaviour: B9 owns the behaviour
// the field was stored for, and that behaviour is the point of it.
constexpr uint8_t NETWORK_ORDER_BY_SLOT = 0;
constexpr uint8_t NETWORK_ORDER_LAST_SUCCESS = 1;
constexpr uint8_t NETWORK_SLOTS = 4;

constexpr uint8_t CLOCK_FORMAT_24H = 0;
constexpr uint8_t CLOCK_FORMAT_12H = 1;
constexpr uint8_t DATE_ORDER_DAY_MONTH = 0;
constexpr uint8_t DATE_ORDER_MONTH_DAY = 1;
constexpr uint8_t WEEK_START_MONDAY = 0;
constexpr uint8_t WEEK_START_SUNDAY = 1;

// Times of day are stored as minutes since local midnight, 0..1439. A window
// whose end is earlier than its start runs across midnight, which is the usual
// shape of quiet hours; reading it is the behaviour batch's business.
constexpr uint16_t MINUTES_PER_DAY = 24 * 60;
constexpr uint16_t QUIET_START_DEFAULT = 22 * 60;            // 22:00
constexpr uint16_t QUIET_END_DEFAULT = 7 * 60;               // 07:00
constexpr uint16_t WORKDAY_START_DEFAULT = 9 * 60;           // 09:00
constexpr uint16_t WORKDAY_END_DEFAULT = 17 * 60 + 30;       // 17:30

// The idle guard: zero is off, anything else is held to this range. The floor
// is low enough for the 15, 30 and 45 minute presets the form is to offer.
constexpr uint16_t IDLE_GUARD_MIN_MINUTES = 15;
constexpr uint16_t IDLE_GUARD_MAX_MINUTES = 480;

// A new cube's hydration pre-fill. Every reminder still ships off; this is
// only the figure already in the box when the owner ticks it. Not applied by
// any migration - an existing owner's interval is theirs - and not written into
// LIFE_SUPPORT_DEFAULT_MINUTES, which is what the schema-11 step has always
// filled and must go on filling for a cube coming up from that far back.
constexpr uint16_t HYDRATION_FIRST_BOOT_MINUTES = 30;

constexpr uint16_t SSID_SIZE = 33;
constexpr uint16_t WIFI_PASSWORD_SIZE = 65;

struct Schema19Settings {
  // Networks 3 and 4, tried after the two the cube already holds.
  char wifiSsid3[SSID_SIZE];
  char wifiPassword3[WIFI_PASSWORD_SIZE];
  char wifiSsid4[SSID_SIZE];
  char wifiPassword4[WIFI_PASSWORD_SIZE];
  uint8_t networkJoinOrder;
  // The slot (1..4) last joined, for last-success first; zero for none yet.
  uint8_t lastJoinedNetwork;
  uint8_t clockFormat;
  uint8_t dateOrder;
  uint8_t weekStart;
  // An unanswered finish dims rather than pulses inside this window. Does
  // nothing without a valid clock.
  bool quietHoursEnabled;
  uint16_t quietStartMinute;
  uint16_t quietEndMinute;
  // The once-a-minute finish pulse from the first minute rather than after
  // two quiet ones.
  bool insistentFinish;
  // Larger text on the glass. Large names folds into it; the migration carries
  // that flag over, and largeNames itself is left for the batch that retires it.
  bool largerText;
  // Screen off and no move-triggered network retry while the cube is carried
  // with no session open. On: it only ever darkens a screen nobody is reading.
  bool travelQuiet;
  // Life-support reminders counted on wall time from the standby clock, inside
  // working hours. Opt-in: it is the one mode that is not tracked work.
  bool remindOutsideSessions;
  uint16_t workdayStartMinute;
  uint16_t workdayEndMinute;
  // How long the screen break stands on the glass, apart from the other three,
  // so that twenty seconds of looking away can be twenty seconds. 3..60 s.
  uint16_t screenBreakShowSeconds;
};

constexpr bool validMinuteOfDay(uint16_t minute) {
  return minute < MINUTES_PER_DAY;
}

// A time of day as an <input type='time'> posts it, "HH:MM" (seconds, if a
// browser adds them, are ignored), to minutes since midnight. That field's
// value is always 24-hour whatever the browser shows, so this never reads a
// 12-hour clock. Anything else - empty, out of range, stray text - answers
// fallback, so a malformed post leaves the stored time where it was.
inline uint16_t parseMinuteOfDay(const char* text, uint16_t fallback) {
  if (!text) return fallback;
  const char* p = text;
  int fields[2] = {0, 0};
  for (int f = 0; f < 2; ++f) {
    if (*p < '0' || *p > '9') return fallback;
    int value = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 3) {
      value = value * 10 + (*p - '0');
      ++p;
      ++digits;
    }
    if (digits != 2) return fallback;
    fields[f] = value;
    if (f == 0) {
      if (*p != ':') return fallback;
      ++p;
    }
  }
  if (*p != '\0' && *p != ':') return fallback;
  if (fields[0] > 23 || fields[1] > 59) return fallback;
  return static_cast<uint16_t>(fields[0] * 60 + fields[1]);
}

// The other direction, for the field's value attribute: always "HH:MM".
inline void formatMinuteOfDay(uint16_t minute, char* out, size_t size) {
  if (!out || size == 0) return;
  const uint16_t held = minute < MINUTES_PER_DAY ? minute : 0;
  snprintf(out, size, "%02u:%02u", static_cast<unsigned>(held / 60),
           static_cast<unsigned>(held % 60));
}

constexpr uint16_t heldIdleGuardMinutes(uint16_t minutes) {
  return minutes == 0                         ? 0
         : minutes < IDLE_GUARD_MIN_MINUTES   ? IDLE_GUARD_MIN_MINUTES
         : minutes > IDLE_GUARD_MAX_MINUTES   ? IDLE_GUARD_MAX_MINUTES
                                              : minutes;
}

constexpr uint16_t heldScreenBreakShowSeconds(uint32_t seconds) {
  return static_cast<uint16_t>(
      seconds < LIFE_SHOW_MIN_SECONDS   ? LIFE_SHOW_MIN_SECONDS
      : seconds > LIFE_SHOW_MAX_SECONDS ? LIFE_SHOW_MAX_SECONDS
                                        : seconds);
}

// Every field as a new cube receives it.
inline Schema19Settings schema19FirstBoot() {
  Schema19Settings s;
  memset(&s, 0, sizeof(s));
  s.networkJoinOrder = NETWORK_ORDER_LAST_SUCCESS;
  s.lastJoinedNetwork = 0;
  s.clockFormat = CLOCK_FORMAT_24H;
  s.dateOrder = DATE_ORDER_DAY_MONTH;
  s.weekStart = WEEK_START_MONDAY;
  s.quietHoursEnabled = false;
  s.quietStartMinute = QUIET_START_DEFAULT;
  s.quietEndMinute = QUIET_END_DEFAULT;
  s.insistentFinish = false;
  s.largerText = false;
  s.travelQuiet = true;
  s.remindOutsideSessions = false;
  s.workdayStartMinute = WORKDAY_START_DEFAULT;
  s.workdayEndMinute = WORKDAY_END_DEFAULT;
  s.screenBreakShowSeconds = LIFE_SHOW_DEFAULT_SECONDS;
  return s;
}

// Every field as a cube upgrading from schema 18 receives it: the first-boot
// values, except where a schema-18 setting already said what the owner wanted.
// Large names becomes larger text, and the screen break keeps standing as long
// as every reminder stood before it had a length of its own.
inline Schema19Settings schema19FromSchema18(bool largeNames,
                                             uint32_t lifeSupportShowSeconds) {
  Schema19Settings s = schema19FirstBoot();
  s.largerText = largeNames;
  s.screenBreakShowSeconds = heldScreenBreakShowSeconds(lifeSupportShowSeconds);
  return s;
}

// Run on every load and every save. A value out of range is a corrupt or
// half-written record rather than a choice, so it falls back to the field's
// default rather than to the nearest legal value - a quiet-hours start of
// 25:00 says nothing about which hour was meant.
inline void validateSchema19(Schema19Settings& s) {
  const Schema19Settings d = schema19FirstBoot();
  s.wifiSsid3[sizeof(s.wifiSsid3) - 1] = '\0';
  s.wifiPassword3[sizeof(s.wifiPassword3) - 1] = '\0';
  s.wifiSsid4[sizeof(s.wifiSsid4) - 1] = '\0';
  s.wifiPassword4[sizeof(s.wifiPassword4) - 1] = '\0';
  if (s.networkJoinOrder > NETWORK_ORDER_LAST_SUCCESS) {
    s.networkJoinOrder = d.networkJoinOrder;
  }
  if (s.lastJoinedNetwork > NETWORK_SLOTS) s.lastJoinedNetwork = 0;
  if (s.clockFormat > CLOCK_FORMAT_12H) s.clockFormat = d.clockFormat;
  if (s.dateOrder > DATE_ORDER_MONTH_DAY) s.dateOrder = d.dateOrder;
  if (s.weekStart > WEEK_START_SUNDAY) s.weekStart = d.weekStart;
  if (!validMinuteOfDay(s.quietStartMinute)) {
    s.quietStartMinute = d.quietStartMinute;
  }
  if (!validMinuteOfDay(s.quietEndMinute)) s.quietEndMinute = d.quietEndMinute;
  if (!validMinuteOfDay(s.workdayStartMinute)) {
    s.workdayStartMinute = d.workdayStartMinute;
  }
  if (!validMinuteOfDay(s.workdayEndMinute)) {
    s.workdayEndMinute = d.workdayEndMinute;
  }
  s.screenBreakShowSeconds = heldScreenBreakShowSeconds(s.screenBreakShowSeconds);
}

// ---------------------------------------------------------------------------
// Clock and date wording (A39, A40)
// ---------------------------------------------------------------------------
// One formatter for a time of day and one for a date, and every surface - the
// glass, the pages, the CSV - goes through them. Before this each surface
// carried its own strftime pattern, and a setting honoured by four of them
// and forgotten by the fifth is the bug this section exists to make
// impossible.
//
// Months and weekdays are spelled here rather than taken from strftime's %b
// and %a: the cube has one language, and a host test that compared against the
// C library's locale would be testing the machine it ran on.
struct TimeLocale {
  uint8_t clockFormat = CLOCK_FORMAT_24H;
  uint8_t dateOrder = DATE_ORDER_DAY_MONTH;
  uint8_t weekStart = WEEK_START_MONDAY;
};

inline TimeLocale timeLocaleOf(const Schema19Settings& s) {
  TimeLocale locale;
  locale.clockFormat = s.clockFormat == CLOCK_FORMAT_12H ? CLOCK_FORMAT_12H
                                                         : CLOCK_FORMAT_24H;
  locale.dateOrder = s.dateOrder == DATE_ORDER_MONTH_DAY ? DATE_ORDER_MONTH_DAY
                                                         : DATE_ORDER_DAY_MONTH;
  locale.weekStart =
      s.weekStart == WEEK_START_SUNDAY ? WEEK_START_SUNDAY : WEEK_START_MONDAY;
  return locale;
}

// A time of day in two parts, because the glass draws them in two faces: the
// 24 pt face carries the digits and the colon and nothing else (DESIGN.md 8),
// so "pm" is set beside it in the 9 pt face. suffix is empty on a 24-hour
// clock. The hour is not padded on a 12-hour clock - "9:05 am", as it is
// written - and always is on a 24-hour one, where "09:05" is the convention.
struct ClockText {
  char digits[9];  // "13:05", "1:05", or with seconds "1:05:09"
  char suffix[3];  // "am", "pm" or ""
};

inline ClockText clockText(uint8_t hour, uint8_t minute, uint8_t clockFormat,
                           int8_t second = -1) {
  ClockText out;
  memset(&out, 0, sizeof(out));
  hour = static_cast<uint8_t>(hour % 24);
  minute = static_cast<uint8_t>(minute % 60);
  unsigned shown = hour;
  if (clockFormat == CLOCK_FORMAT_12H) {
    // 00:xx is 12:xx am and 12:xx is 12:xx pm: there is no hour zero on a
    // 12-hour clock, which is the case a modulo alone gets wrong.
    shown = hour % 12 == 0 ? 12u : hour % 12u;
    memcpy(out.suffix, hour < 12 ? "am" : "pm", 3);
  }
  const char* pattern = clockFormat == CLOCK_FORMAT_12H ? "%u:%02u" : "%02u:%02u";
  int used = snprintf(out.digits, sizeof(out.digits), pattern, shown,
                      static_cast<unsigned>(minute));
  if (second >= 0 && used > 0 && static_cast<size_t>(used) < sizeof(out.digits)) {
    snprintf(out.digits + used, sizeof(out.digits) - static_cast<size_t>(used),
             ":%02u", static_cast<unsigned>(second % 60));
  }
  return out;
}

// The same time as one line, for anywhere both parts share a face: "13:05" or
// "1:05 pm".
inline void formatClock(uint8_t hour, uint8_t minute, uint8_t clockFormat,
                        char* out, size_t size, int8_t second = -1) {
  if (out == nullptr || size == 0) return;
  const ClockText parts = clockText(hour, minute, clockFormat, second);
  if (parts.suffix[0]) {
    snprintf(out, size, "%s %s", parts.digits, parts.suffix);
  } else {
    snprintf(out, size, "%s", parts.digits);
  }
}

inline const char* monthAbbrev(uint8_t month) {  // 1..12
  static const char* const NAMES[12] = {"Jan", "Feb", "Mar", "Apr",
                                        "May", "Jun", "Jul", "Aug",
                                        "Sep", "Oct", "Nov", "Dec"};
  return month >= 1 && month <= 12 ? NAMES[month - 1] : "";
}

inline const char* weekdayAbbrev(uint8_t weekday) {  // 0 = Sunday, as tm_wday
  static const char* const NAMES[7] = {"Sun", "Mon", "Tue", "Wed",
                                       "Thu", "Fri", "Sat"};
  return weekday < 7 ? NAMES[weekday] : "";
}

// How a date is written. The day is never padded in words - "3 Mar", not
// "03 Mar" - and always is in figures, where a column of them should line up.
enum class DateStyle : uint8_t {
  Short,    // "3 Mar"        / "Mar 3"
  Weekday,  // "Tue 3 Mar"    / "Tue Mar 3"
  Long,     // "3 Mar 2026"   / "Mar 3, 2026"
  Numeric,  // "03/03/2026"   / "03/03/2026", day or month first
};

inline void formatDate(int32_t year, uint8_t month, uint8_t day,
                       uint8_t weekday, uint8_t dateOrder, DateStyle style,
                       char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const bool monthFirst = dateOrder == DATE_ORDER_MONTH_DAY;
  const char* mon = monthAbbrev(month);
  const unsigned d = day;
  switch (style) {
    case DateStyle::Short:
      if (monthFirst) snprintf(out, size, "%s %u", mon, d);
      else snprintf(out, size, "%u %s", d, mon);
      return;
    case DateStyle::Weekday:
      if (monthFirst) snprintf(out, size, "%s %s %u", weekdayAbbrev(weekday), mon, d);
      else snprintf(out, size, "%s %u %s", weekdayAbbrev(weekday), d, mon);
      return;
    case DateStyle::Long:
      if (monthFirst) snprintf(out, size, "%s %u, %ld", mon, d, static_cast<long>(year));
      else snprintf(out, size, "%u %s %ld", d, mon, static_cast<long>(year));
      return;
    case DateStyle::Numeric:
      snprintf(out, size, "%02u/%02u/%04ld", monthFirst ? month : d,
               monthFirst ? d : month, static_cast<long>(year));
      return;
  }
  out[0] = '\0';
}

// Days since the start of the week the given weekday falls in. tm_wday counts
// from Sunday, so on a Monday-start week a Sunday is six days in - the last day
// of the week that began on Monday, not the first of the one starting tomorrow.
constexpr uint8_t daysIntoWeek(uint8_t weekday, uint8_t weekStart) {
  return static_cast<uint8_t>(weekStart == WEEK_START_SUNDAY
                                  ? weekday % 7
                                  : (weekday % 7 + 6) % 7);
}
static_assert(daysIntoWeek(0, WEEK_START_MONDAY) == 6 &&
                  daysIntoWeek(1, WEEK_START_MONDAY) == 0 &&
                  daysIntoWeek(0, WEEK_START_SUNDAY) == 0 &&
                  daysIntoWeek(6, WEEK_START_SUNDAY) == 6,
              "a Sunday ends a Monday week and starts a Sunday one");

// The weekday of a civil day number (days since 1 January 1970, a Thursday),
// tm_wday's convention. For the summary CSV, whose rows carry a day number and
// no struct tm.
constexpr uint8_t weekdayOfCivilDay(int32_t day) {
  return static_cast<uint8_t>(((day % 7) + 7 + 4) % 7);
}

// ---------------------------------------------------------------------------
// Focus-signal endpoint (/focus.json)
// ---------------------------------------------------------------------------
// The one fact a browser add-on or a phone shortcut needs to lock itself down:
// is the cube in a state that should keep the owner off distractions right now?
// True only while a work timer is actually running - a paused timer is the
// owner deliberately stepping away, and a break is time the product hands back,
// so neither should hold a blocklist closed. Kept here, with a host test, so the
// cube and every consumer of the endpoint derive the boolean from the same rule
// rather than three subtly different ones drifting apart.
constexpr bool focusEnforcementActive(bool timing, bool paused, bool onBreak) {
  return timing && !paused && !onBreak;
}
static_assert(focusEnforcementActive(true, false, false),
              "a running, unpaused work timer must enforce focus");
static_assert(!focusEnforcementActive(false, false, false) &&
                  !focusEnforcementActive(true, true, false) &&
                  !focusEnforcementActive(true, false, true),
              "no timer, a paused timer, and a break must all release focus");

// Equality for the focus-link token, folded over the whole of both strings so a
// wrong guess does not return the instant its first character differs - the
// prefix-timing oracle a plain strcmp or String::operator!= leaks. This is not a
// defence against a determined attacker: the token crosses the LAN in clear HTTP
// and length still shows in the timing. It removes the free per-character oracle,
// and - the property that actually matters here - an empty stored token can
// never match, so an unset cube does not answer an empty ?token= as authorised.
inline bool focusTokenEquals(const char* provided, const char* stored) {
  if (provided == nullptr || stored == nullptr) return false;
  const size_t storedLen = strlen(stored);
  if (storedLen == 0) return false;  // an unset token authorises nobody
  const size_t providedLen = strlen(provided);
  uint32_t diff = static_cast<uint32_t>(storedLen ^ providedLen);
  const size_t span = storedLen > providedLen ? storedLen : providedLen;
  for (size_t i = 0; i < span; ++i) {
    const uint8_t a = i < providedLen ? static_cast<uint8_t>(provided[i]) : 0;
    const uint8_t b = i < storedLen ? static_cast<uint8_t>(stored[i]) : 0;
    diff |= static_cast<uint32_t>(a ^ b);
  }
  return diff == 0;
}

// ---------------------------------------------------------------------------
// Circular safe area
// ---------------------------------------------------------------------------
// Only the inscribed circle of the 240x240 panel is visible, so the usable
// width of a row depends on how far that row sits from the centre. Anything
// laid out against the square - a full-width pill, a long line of 9 pt text -
// is drawn into glass that does not exist at the top and bottom of the screen.
//
// Kept here rather than in the renderer so the geometry is checked by the host
// tests, in the same way the orientation map is.

constexpr int32_t integerSqrt(int32_t value) {
  if (value <= 0) return 0;
  int32_t guess = value;
  int32_t next = (guess + 1) / 2;
  while (next < guess) {
    guess = next;
    next = (guess + value / guess) / 2;
  }
  return guess;
}

// Half the chord length at vertical distance dy from the centre: the furthest a
// row may extend either side of x = 120 and still land on the glass.
constexpr int16_t safeHalfWidth(int16_t dy, int16_t radius = 112) {
  const int32_t r = radius;
  const int32_t d = dy < 0 ? -dy : dy;
  return d >= r ? 0
                : static_cast<int16_t>(integerSqrt(r * r - d * d));
}

// The widest a horizontally centred box spanning rows [top, top + height) may
// be. The binding row is whichever end is further from the centre, because the
// chord narrows monotonically away from it.
constexpr int16_t safeWidthForRows(int16_t top, int16_t height,
                                   int16_t radius = 112) {
  const int16_t centre = 120;
  const int16_t topDy = static_cast<int16_t>(top - centre);
  const int16_t bottomDy = static_cast<int16_t>(top + height - 1 - centre);
  const int16_t worst = (topDy < 0 ? -topDy : topDy) >
                                (bottomDy < 0 ? -bottomDy : bottomDy)
                            ? topDy
                            : bottomDy;
  return static_cast<int16_t>(2 * safeHalfWidth(worst, radius));
}

// ---------------------------------------------------------------------------
// The menu ring's touch zones
// ---------------------------------------------------------------------------
// The ring is two targets meeting at one radius: outside it a touch belongs to
// the segment it is in line with, inside it to the middle, which acts on
// whatever is selected. Kept here rather than in the renderer for the reason
// the safe area above is - it is arithmetic, and an off-by-one in the segment
// mapping would be invisible on ten of twelve segments, which is exactly how
// the rotation inverse bug survived two sides.
//
// The split sits well INSIDE the band that is drawn, so each segment answers a
// wedge deeper than it looks: a finger aiming at an entry and falling short
// selects that entry rather than pressing the last one. See
// T_MENU_TOUCH_INNER in Theme.h for why the asymmetry runs that way.
//
// There is no dead zone. One was tried here - a ring that answered nothing
// between the band and the middle - and the wedges are strictly better: they
// absorb the same undershoot and do the right thing with it instead of
// throwing the tap away.
enum class RingTouch : uint8_t { Outside, Band, Press };

constexpr RingTouch ringTouchZone(int32_t dx, int32_t dy, int16_t inner,
                                  int16_t outer) {
  const int32_t distance = dx * dx + dy * dy;
  return distance < static_cast<int32_t>(inner) * inner ? RingTouch::Press
         : distance <= static_cast<int32_t>(outer) * outer
             ? RingTouch::Band
             : RingTouch::Outside;
}

// Which segment a touch in the band belongs to, counting clockwise from twelve
// with segment zero CENTRED on twelve rather than starting there - the ring is
// drawn that way, and the two have to agree or every tap lands half a segment
// out. atan2(dx, -dy) instead of the usual (dy, dx) applies that quarter turn
// and the y-down flip in one step.
inline uint8_t ringSegmentIndex(int32_t dx, int32_t dy, uint8_t segments) {
  if (segments == 0) return 0;
  const float segment = 360.0f / static_cast<float>(segments);
  float degrees = atan2f(static_cast<float>(dx), static_cast<float>(-dy)) *
                  57.2957795f;
  if (degrees < 0.0f) degrees += 360.0f;
  degrees += segment / 2.0f;
  if (degrees >= 360.0f) degrees -= 360.0f;
  const uint8_t index = static_cast<uint8_t>(degrees / segment);
  // The float division can only reach `segments` exactly at the top of the last
  // segment, but a tap that answers segment twelve of twelve is a crash rather
  // than a mis-selection, so it is clamped rather than trusted.
  return index >= segments ? static_cast<uint8_t>(segments - 1) : index;
}

// ---------------------------------------------------------------------------
// The device menu's entries, by where they sit on the ring
// ---------------------------------------------------------------------------
// Named, because the ring has been reordered and every switch that reads an
// entry used to read it by number. Moving Sleep to twelve o'clock changed what
// eight of those numbers meant; one `case 7` left behind would have put the
// cube to sleep from Storage. With names, the order is stated here once and
// nowhere else.
//
// End session sits at twelve and Sleep now one clockwise of it, the order
// owners asked for: ending the session is the thing reached for most while one
// runs. The hold-to-sleep sweep still starts at twelve and runs clockwise round
// the whole ring - it is a timer, and needs no particular segment to start on.
// The two WiFi entries sit side by side, since an owner reading the address is
// usually about to need the setup password or has just used it.
//
// Today took Restart's place, last on the ring, so no other entry moved. A
// readout that answers "how is the day going?" earns a segment on a ring the
// owner opens every day. Restarting came back later as two taps on About
// (menuTapAction()), for the cube that cannot be reached in a browser and
// whose reset button is inside its case - not as a segment of its own.
enum MenuEntry : uint8_t {
  MENU_END_SESSION = 0,
  MENU_SLEEP,
  MENU_SCREEN,
  MENU_APPEARANCE,
  MENU_LIFE_SUPPORT,
  MENU_WIFI_STATUS,
  MENU_WIFI_PASSWORD,
  MENU_BATTERY,
  MENU_STORAGE,
  MENU_DEVICE_PIN,
  MENU_ABOUT,
  MENU_TODAY,
  MENU_ENTRY_COUNT
};
// The ring is closed at twelve (DESIGN.md 14a): a new feature extends an entry
// or goes to the browser. Swapping one entry for another is allowed; growing
// the ring is not, and this is what stops it quietly.
static_assert(MENU_ENTRY_COUNT == 12, "no new entries on the menu ring");

// "WiFi" without the hyphen, in these two labels only: at y 92 the menu's
// name row has 174 px inside the ring, and "Wi-Fi password" took 171 of them.
// Elsewhere - the browser, the guides - the product still writes Wi-Fi.
constexpr const char* menuLabel(uint8_t entry) {
  return entry == MENU_END_SESSION     ? "End session"
         : entry == MENU_SLEEP         ? "Sleep now"
         : entry == MENU_SCREEN        ? "Screen"
         : entry == MENU_APPEARANCE    ? "Appearance"
         : entry == MENU_LIFE_SUPPORT  ? "Life support"
         : entry == MENU_WIFI_STATUS   ? "WiFi status"
         : entry == MENU_WIFI_PASSWORD ? "WiFi password"
         : entry == MENU_BATTERY       ? "Battery status"
         : entry == MENU_STORAGE       ? "Storage"
         : entry == MENU_DEVICE_PIN    ? "Device PIN"
         : entry == MENU_ABOUT         ? "About"
         : entry == MENU_TODAY         ? "Today"
                                       : "";
}

// Where the menu opens. On Sleep when nothing is running - End session has
// nothing to end then, and Sleep is what the hold that opened the menu leads
// to. With a session running, on Screen: two places clockwise of End session
// and one of Sleep, so the first stray press in the middle changes the
// brightness rather than arming anything that stops the timer.
constexpr uint8_t menuOpeningEntry(bool sessionActive) {
  return sessionActive ? MENU_SCREEN : MENU_SLEEP;
}

// Two entries count their taps before they act. WiFi status takes three to
// raise the setup network on its own, and About takes one to show the help
// code and two to restart. A press there is held until MENU_TAP_RUN_MS passes
// with no further tap, and the whole run is answered at once: acting on the
// first tap would put the code over the glass, or arm offline mode, under the
// finger that was about to land again.
//
// 400 ms from one lift to the next, not DOUBLE_TAP_MS. The hardware's 260 ms
// is measured between two taps aimed at one spot on a screen that answers a
// single tap the moment the window closes; a run of three taken at a natural
// pace has lifts 250 to 350 ms apart, and a run cut short at two would switch
// the radio off instead of raising the setup network. Everywhere else in the
// menu a press still acts on its lift.
constexpr uint32_t MENU_TAP_RUN_MS = 400;
constexpr uint8_t MENU_TAPS_FOR_SETUP_NETWORK = 3;

enum class MenuTapAction : uint8_t {
  None,
  Press,          // the entry's own single press, as before
  PressTwice,     // two presses: arm and confirm, as two slower taps would
  SetupNetwork,   // WiFi status: the setup network alone, station paused
  InstallerCode,  // About: the code for the help page
  Restart         // About: restart now
};

constexpr bool menuEntryCountsTaps(uint8_t entry) {
  return entry == MENU_WIFI_STATUS || entry == MENU_ABOUT;
}

constexpr MenuTapAction menuTapAction(uint8_t entry, uint8_t taps) {
  return taps == 0 ? MenuTapAction::None
         : entry == MENU_WIFI_STATUS
             ? (taps >= MENU_TAPS_FOR_SETUP_NETWORK ? MenuTapAction::SetupNetwork
                : taps == 2                       ? MenuTapAction::PressTwice
                                                  : MenuTapAction::Press)
         : entry == MENU_ABOUT
             ? (taps >= 2 ? MenuTapAction::Restart : MenuTapAction::InstallerCode)
             : MenuTapAction::Press;
}

// ---------------------------------------------------------------------------
// Panel rotation and touch
// ---------------------------------------------------------------------------
// The UI is drawn into an unrotated back buffer and the turn lives in the
// panel's MADCTL, so the whole frame is rotated on its way to the glass.
// Arduino_GFX rotation n turns what is drawn n * 90 degrees CLOCKWISE, which
// puts a point drawn at canvas (x, y) on the glass at:
//
//   0: (x, y)    1: (239 - y, x)    2: (239 - x, 239 - y)    3: (y, 239 - x)
//
// The touch controller reports GLASS coordinates, so hit testing needs the
// inverse of that map, not the map itself. The two differ for rotations 1 and
// 3 - each is the other's inverse - and applying the forward map there puts
// every tap exactly 180 degrees from where the user pressed. Both directions
// are written out below and asserted to compose to the identity, so the pair
// cannot drift apart again.
constexpr uint16_t PANEL_MAX = 239;

constexpr uint16_t canvasToPanelX(uint16_t x, uint16_t y, uint8_t rotation) {
  return rotation == 1   ? static_cast<uint16_t>(PANEL_MAX - y)
         : rotation == 2 ? static_cast<uint16_t>(PANEL_MAX - x)
         : rotation == 3 ? y
                         : x;
}

constexpr uint16_t canvasToPanelY(uint16_t x, uint16_t y, uint8_t rotation) {
  return rotation == 1   ? x
         : rotation == 2 ? static_cast<uint16_t>(PANEL_MAX - y)
         : rotation == 3 ? static_cast<uint16_t>(PANEL_MAX - x)
                         : y;
}

constexpr uint16_t panelToCanvasX(uint16_t px, uint16_t py, uint8_t rotation) {
  return rotation == 1   ? py
         : rotation == 2 ? static_cast<uint16_t>(PANEL_MAX - px)
         : rotation == 3 ? static_cast<uint16_t>(PANEL_MAX - py)
                         : px;
}

constexpr uint16_t panelToCanvasY(uint16_t px, uint16_t py, uint8_t rotation) {
  return rotation == 1   ? static_cast<uint16_t>(PANEL_MAX - px)
         : rotation == 2 ? static_cast<uint16_t>(PANEL_MAX - py)
         : rotation == 3 ? px
                         : py;
}

// ---------------------------------------------------------------------------
// Swipe recognition
// ---------------------------------------------------------------------------
// The CST816S reports slide gestures of its own, but only once MotionMask
// (0xEC) is written, and its reset default is undocumented in everything
// reachable outside Waveshare's own datasheet. beginTouch() writes no
// configuration register at all, so a working controller would have to be
// reconfigured on a guess to use them. The gesture is recognised here instead,
// from the repeat contact reports the driver already receives.
//
// Every number below is stated against the physical glass rather than borrowed
// from a phone. The visible circle is 240 px across roughly 32 mm, so 7.5 px/mm,
// which puts an adult fingertip's ~8 mm contact patch at about 60 px - a quarter
// of the whole picture. A phone's screen is ten times the area and has no rim to
// run out of, so its thresholds mean nothing here.
constexpr int16_t FINGERTIP_PX = 60;

// The rows a swipe must START in: the top quarter of the picture for the pull
// that reveals the clock, and the mirrored bottom quarter for the push that
// ends the session.
// Deep enough to plant a finger in without aiming, and - the constraint that
// actually sizes it - deep enough to absorb one loop pass of report coalescing.
// The touch interrupt sets a single flag, so every report that arrives between
// two passes collapses into one register read, and the FIRST point the driver
// sees may already be some 35 px down the glass on a brisk pull. A tighter band
// would miss real swipes and pause the timer instead, which is the failure the
// owner would notice.
constexpr int16_t SWIPE_BAND_ROWS = 60;
// One fingertip of travel. A finger held still wanders a few pixels, and
// pressing then lifting rolls the reported centroid by up to a third of the
// patch with no intent to move; this is three times that roll. Nothing else on
// the glass competes for the distance, so there is no reason to shave it.
constexpr int16_t SWIPE_MIN_TRAVEL_PX = FINGERTIP_PX;
// 5.3 mm of sideways wander, which at the minimum travel bounds the gesture to
// 34 degrees off vertical: a thumb's natural arc fits, a diagonal drag does not.
// One absolute cap rather than a cap and a ratio, so there is a single number to
// keep in step.
constexpr int16_t SWIPE_MAX_DRIFT_PX = 40;
// Three to eight times a real pull, which covers 60 px at anything from a
// deliberate 60 mm/s to a brisk 150 mm/s. Measured from the first movement past
// TOUCH_SLOP_PX rather than from contact, so a finger that rests before it pulls
// is not timed out for resting.
constexpr uint32_t SWIPE_MAX_MS = 400;

// Three answers, not a boolean: the driver has to tell "not yet" from "never".
// Abandoned produces nothing at all - a contact that has moved is never a tap.
enum class SwipeState : uint8_t { Watching, Recognised, Abandoned };

// Where the finger started, and so which way it has to travel to mean
// anything: a pull down from the top reveals the clock, a push up from the
// bottom ends the session, and a drag either way across the middle steps along
// the four views (GlassView, at the end of this file).
//
// Middle is not a rim, and is named for where the contact begins like the other
// two rather than for an edge it does not have. It is the band the other two
// leave over, which is what keeps the three exhaustive and stops a press
// falling through to a tap the owner did not mean - the failure that made a
// sideways drag pause the timer.
//
// None is therefore no longer "the middle half". It is what armedEdgeAt()
// returns when the band a press landed in is not currently offering its
// gesture, which is every screen but the three running timers.
//
// The band is carried rather than re-derived at each step because "in the top
// band" and "in the top band while that gesture is armed" are different
// questions, and only the driver knows the second one.
enum class SwipeEdge : uint8_t { None, Top, Bottom, Middle };

constexpr bool topBandContains(int16_t y) {
  return y >= 0 && y < SWIPE_BAND_ROWS;
}

// Mirrored row for row rather than given a depth of its own, so the reasoning
// behind SWIPE_BAND_ROWS - a fingertip, plus one loop pass of report coalescing
// - sizes both bands and there is one number to keep honest.
constexpr bool bottomBandContains(int16_t y) {
  return y > static_cast<int16_t>(PANEL_MAX) - SWIPE_BAND_ROWS &&
         y <= static_cast<int16_t>(PANEL_MAX);
}

// Defined as whatever the two rim bands leave rather than as its own pair of
// bounds: a middle with a depth of its own could be edited into overlapping a
// rim, and the overlap would show up as a sideways drag that sometimes ends the
// session instead.
constexpr bool middleBandContains(int16_t y) {
  return y >= 0 && y <= static_cast<int16_t>(PANEL_MAX) &&
         !topBandContains(y) && !bottomBandContains(y);
}

constexpr SwipeEdge swipeEdgeAt(int16_t y) {
  return topBandContains(y)      ? SwipeEdge::Top
         : bottomBandContains(y) ? SwipeEdge::Bottom
         : middleBandContains(y) ? SwipeEdge::Middle
                                 : SwipeEdge::None;
}

// x before y throughout, matching panelToCanvasX(px, py, rotation) above. The
// rotation inverse bug was a swapped frame; a swapped argument pair is the same
// error one call site earlier, and the static assertions below are written to
// fail on it.
//
// travel is measured INWARDS from whichever rim the contact began at, so the
// four thresholds below read identically for both gestures and neither can
// drift from the other. The sign is the whole gesture - a pull that starts at
// the bottom and continues downwards is a finger sliding off the rim, not an
// end-session request - so the mirrored case is asserted as carefully as the
// original.
//
// The middle band turns that ninety degrees and drops the sign: travel is along
// x, the wander it tolerates is along y, and BOTH directions are the gesture,
// because the views it steps between sit either side of the one on screen.
// Which direction it was is not this function's answer - it reports only that
// the contact qualified - so the caller reads it off the same origin, and
// swipeGestureFor() below is the one place that does.
constexpr bool swipeIsHorizontal(SwipeEdge edge) {
  return edge == SwipeEdge::Middle;
}

// The middle band has a second axis on the marks views, which browse their
// ladder with an upright drag. Which axis a drag is on is read from its own
// travel so far - the larger component - and the drift cap is what keeps that
// honest: a recognised drag has travelled SWIPE_MIN_TRAVEL_PX along one axis and
// at most SWIPE_MAX_DRIFT_PX along the other, so it cannot be recognised on both,
// and a diagonal one exceeds the cap on whichever axis it is judged against.
// Off unless asked for, so every screen that only turns views reads a drag
// exactly as it always did.
constexpr bool middleDragUpright(bool uprightArmed, int16_t originX,
                                 int16_t originY, int16_t x, int16_t y) {
  return uprightArmed &&
         (y - originY < 0 ? originY - y : y - originY) >
             (x - originX < 0 ? originX - x : x - originX);
}

constexpr SwipeState classifySwipe(SwipeEdge edge, int16_t originX,
                                   int16_t originY, int16_t x, int16_t y,
                                   uint32_t heldMs, bool uprightArmed = false) {
  // The axis the gesture is measured along, and the one it merely tolerates.
  // An upright middle drag is measured as the rims are, along y.
  const bool horizontal =
      swipeIsHorizontal(edge) &&
      !middleDragUpright(uprightArmed, originX, originY, x, y);
  const bool unsignedTravel = swipeIsHorizontal(edge);
  const int16_t along = horizontal ? static_cast<int16_t>(x - originX)
                        : edge == SwipeEdge::Bottom
                            ? static_cast<int16_t>(originY - y)
                            : static_cast<int16_t>(y - originY);
  const int16_t wander = horizontal ? static_cast<int16_t>(y - originY)
                                    : static_cast<int16_t>(x - originX);
  // Unsigned for the middle, because a drag either way is the gesture on both
  // of its axes; the rim bands keep the signed value, where travelling back out
  // is a refusal.
  const int16_t travel =
      unsignedTravel ? (along < 0 ? static_cast<int16_t>(-along) : along)
                     : along;
  return edge == SwipeEdge::None                           ? SwipeState::Abandoned
         : swipeEdgeAt(originY) != edge                    ? SwipeState::Abandoned
         : heldMs >= SWIPE_MAX_MS                          ? SwipeState::Abandoned
         : (wander < 0 ? -wander : wander) > SWIPE_MAX_DRIFT_PX
             ? SwipeState::Abandoned
         : travel <= -SWIPE_MIN_TRAVEL_PX                  ? SwipeState::Abandoned
         : travel >= SWIPE_MIN_TRAVEL_PX                   ? SwipeState::Recognised
                                                           : SwipeState::Watching;
}

// Which way a recognised middle-band drag went. Separate from the classifier so
// the direction is read once, from the origin the classifier already approved,
// rather than re-derived at the call site from a point that may have travelled
// further since. Positive is rightwards on the canvas.
constexpr bool swipeWentRight(int16_t originX, int16_t x) {
  return x >= originX;
}

// ---------------------------------------------------------------------------
// One touch model for every screen
// ---------------------------------------------------------------------------
// A tap is delivered when the finger LIFTS, on every screen, and only if the
// finger neither moved nor stayed down long enough to be a hold. That one rule
// replaced three: taps on contact on most screens, taps on lift on the running
// timers, and a pre-tap undo that reached back after a long press to reverse
// whatever the hold's first contact had already done. The undo could not reach
// the menu - holding the words "Hold to exit" pressed the entry in the middle
// of the glass first - and a rule with an exception the size of the menu was
// not one rule.
//
// Further than this from where it landed and the finger is a drag, never a tap.
// A third of a fingertip, which is the roll the reported centroid shows between
// press and lift with no intent to move (see SWIPE_MIN_TRAVEL_PX).
constexpr int16_t TOUCH_SLOP_PX = FINGERTIP_PX / 3;
// A finger held still this long is a long press, recognised here rather than
// left to the controller's own unconfigured default. 700 ms is past any tap and
// short enough that a hold which is also the only way out of the menu does not
// feel like waiting.
constexpr uint32_t LONG_PRESS_MS = 700;
// A second tap landing within this long of the first lift, and within this far
// of the first tap, makes the pair a double tap. Armed only on the screens that
// give a double tap a meaning, since it delays a single tap there by the window.
constexpr uint32_t DOUBLE_TAP_MS = 260;
constexpr int16_t DOUBLE_TAP_RADIUS_PX = FINGERTIP_PX;
// A lift followed by a press this soon is the same finger bouncing, not a new
// touch. Replaces a 220 ms debounce that swallowed every second tap of a pair
// and every fast press of +5.
constexpr uint32_t TOUCH_CHATTER_MS = 60;

static_assert(TOUCH_SLOP_PX < SWIPE_MIN_TRAVEL_PX / 2,
              "a drag must be recognised as a drag well before it is a swipe");
static_assert(DOUBLE_TAP_MS < LONG_PRESS_MS,
              "a double tap must resolve before a hold could");

constexpr bool beyondSlop(int16_t originX, int16_t originY, int16_t x,
                          int16_t y) {
  return (x - originX > TOUCH_SLOP_PX || originX - x > TOUCH_SLOP_PX ||
          y - originY > TOUCH_SLOP_PX || originY - y > TOUCH_SLOP_PX);
}

// The same question classifySwipe() answers, asked at the lift with the last
// point the driver saw. The touch interrupt is one flag and the loop reads one
// report per pass, so a brisk flick can be over between two reads: the lift
// arrives carrying no coordinate, and the last point seen may be only part of
// the way along. That used to be abandoned - and an abandoned contact became a
// tap, which on a running timer is a pause. Half the travel in the right
// direction, inside the drift cap, is therefore a swipe; anything else is not,
// and the caller drops it rather than turning it into a tap.
constexpr SwipeState classifySwipeAtLift(SwipeEdge edge, int16_t originX,
                                         int16_t originY, int16_t x,
                                         int16_t y, bool uprightArmed = false) {
  // Doubled along the axis the drag is on, and only that one: doubling the
  // wander too would refuse a flick for drift it never had.
  return classifySwipe(
             edge, originX, originY,
             swipeIsHorizontal(edge) &&
                     !middleDragUpright(uprightArmed, originX, originY, x, y)
                 ? static_cast<int16_t>(originX + 2 * (x - originX))
                 : x,
             swipeIsHorizontal(edge) &&
                     !middleDragUpright(uprightArmed, originX, originY, x, y)
                 ? y
                 : static_cast<int16_t>(originY + 2 * (y - originY)),
             0, uprightArmed) == SwipeState::Recognised
             ? SwipeState::Recognised
             : SwipeState::Abandoned;
}

// ---------------------------------------------------------------------------
// The slide: a swipe that follows the finger
// ---------------------------------------------------------------------------
// The three swipes used to cut: the screen changed the instant the driver saw
// a fingertip of travel, and nothing on the glass moved before that. The
// running faces do not advertise their swipes (only /help teaches them), so a
// gesture that only ever arrived as a cut taught nothing about where the other
// view was. Now the picture follows the finger once it is past the slop - the
// two views side by side for the middle band, the clock dropping from above for
// the top rim, the end question rising from below for the bottom - and the lift
// decides: far enough and it carries on to the other view, short of that and
// it settles back. A partial drag is therefore a peek, and costs nothing.
//
// Recognition moves from mid-drag to the lift to allow that, and splits by
// speed. A FLICK - lifted within SWIPE_MAX_MS of its first movement - keeps the
// rule it always had at the lift, half a fingertip of travel seen, because the
// report coalescing that rule absorbs (see classifySwipeAtLift) is exactly what
// a flick suffers from. A slow DRAG has every report between, so the last point
// is the true one, and it has to cross the whole fingertip: that gap, from the
// slop to SWIPE_MIN_TRAVEL_PX, is the window a peek lives in. A drag that wanders
// past the drift cap, or a rim drag that backs out past its own rim, is still
// abandoned at once, and the view settles back.

// How far the picture moves for each pixel the finger does. Two, so the line a
// slow drag must cross - one fingertip, 60 px - puts the views exactly halfway:
// the eye sees the commit point as the moment the other view holds more of the
// glass than this one. The finger's own reach is the limit beyond that.
constexpr int16_t SLIDE_GAIN = 2;
constexpr int16_t SLIDE_SPAN = static_cast<int16_t>(PANEL_MAX) + 1;  // 240
// A full span settles in this long; a shorter remaining distance in
// proportion, never under SLIDE_MIN_MS so the last few pixels are still seen.
// Time-based rather than a fixed count of frames, so the slide is as smooth as
// the board can draw it - each frame is two renders and a blit - and arrives on
// time whatever that turns out to be.
constexpr uint32_t SLIDE_SETTLE_MS = 240;
constexpr uint32_t SLIDE_MIN_MS = 80;

// The picture's offset for a finger that has travelled `travel` px along the
// gesture's axis, clamped to the glass. Negative travel - a rim drag back
// towards its rim - shows nothing rather than the wrong view.
constexpr int16_t slideOffsetForTravel(int16_t travel) {
  return travel <= 0                            ? 0
         : travel * SLIDE_GAIN >= SLIDE_SPAN    ? SLIDE_SPAN
                                                : static_cast<int16_t>(travel * SLIDE_GAIN);
}

constexpr uint32_t slideSettleMs(int16_t from, int16_t to) {
  const int32_t distance = from > to ? from - to : to - from;
  const uint32_t ms = static_cast<uint32_t>(distance) * SLIDE_SETTLE_MS /
                      static_cast<uint32_t>(SLIDE_SPAN);
  return ms < SLIDE_MIN_MS ? SLIDE_MIN_MS : ms;
}

// Where a settle from `from` to `to` has reached `elapsed` ms in. A cubic ease
// out: it leaves at the finger's pace and lands softly, which is what makes a
// release read as the view being let go of rather than launched. Integer, in
// 1/1024ths, so the host test and the board agree to the pixel.
constexpr int16_t slideSettleOffset(int16_t from, int16_t to, uint32_t elapsed,
                                    uint32_t duration) {
  if (duration == 0 || elapsed >= duration) return to;
  const int64_t t = static_cast<int64_t>(elapsed) * 1024 / duration;
  const int64_t u = 1024 - t;
  const int64_t eased = 1024 - u * u * u / (1024 * 1024);
  return static_cast<int16_t>(from + (to - from) * eased / 1024);
}

// The rim hint (DESIGN.md 21c). Until both rim gestures are learned, a running
// timer face that has just arrived bounces once each way - a short dip that
// shows a sliver of the clock above it, then a short lift that shows a sliver
// of the end question below, twice - using the slide's own two pictures, so
// what peeks in is exactly what a pull would bring. It plays when the face
// arrives bright (a new timer, a wake from dim, a return from the glance), a
// moment after, so the face is seen standing first, and not again for a
// while: a hint that played every time the glass was looked at would be the
// cube fidgeting. Any touch ends it where it stands.
constexpr int16_t PEEK_HINT_PX = 14;
constexpr uint32_t PEEK_HINT_DELAY_MS = 700;
constexpr uint32_t PEEK_HINT_PAUSE_MS = 140;
constexpr uint32_t PEEK_HINT_GAP_MS = 2UL * 60UL * 1000UL;
// Top, bottom, top, bottom: each step is one out-and-back.
constexpr uint8_t PEEK_HINT_STEPS = 4;
constexpr SwipeEdge peekHintEdge(uint8_t step) {
  return step % 2 == 0 ? SwipeEdge::Top : SwipeEdge::Bottom;
}
// Whether a face that arrived `sinceArrivedMs` ago, with the last hint
// `sinceLastMs` ago (UINT32_MAX for never), should start one now.
constexpr bool peekHintDue(bool unlearned, uint32_t sinceArrivedMs,
                           uint32_t sinceLastMs) {
  return unlearned && sinceArrivedMs >= PEEK_HINT_DELAY_MS &&
         sinceLastMs >= PEEK_HINT_GAP_MS;
}

// A finished Pomodoro is first seen across a room, so it says only that it is
// done and what was done - the short look - and puts its choices up once
// someone comes to it: a pickup or a tap, which mean the same here (DESIGN.md
// 11b). Without a sensor there is no pickup to wait for, and a face that
// could be answered only by first touching it to see the answers would be one
// press longer for nothing, so the choices are up from the start.
constexpr bool completionShowsChoices(bool revealed, bool sensorAvailable,
                                      bool moving) {
  return revealed || !sensorAvailable || moving;
}

// A press that began before a frame had been up for settleMs was aimed at the
// frame before it. The state-change guard in handleTouch() asks this of a new
// screen; the long look asks it of the pills it has just put up, which arrive
// without a state change - a finger already down as the cube was lifted must
// not land on a pill it never saw.
constexpr bool pressPredates(uint32_t pressedAt, uint32_t shownAt,
                             uint32_t settleMs) {
  return static_cast<int32_t>(pressedAt - shownAt) <
         static_cast<int32_t>(settleMs);
}

// The along-axis travel the slide follows, signed the way classifySwipe() signs
// it: inwards from the rim for the two rims, rightwards for the middle.
constexpr int16_t swipeTravel(SwipeEdge edge, int16_t originX, int16_t originY,
                              int16_t x, int16_t y) {
  return edge == SwipeEdge::Middle   ? static_cast<int16_t>(x - originX)
         : edge == SwipeEdge::Bottom ? static_cast<int16_t>(originY - y)
         : edge == SwipeEdge::Top    ? static_cast<int16_t>(y - originY)
                                     : 0;
}

// Mid-drag, while the picture follows: never Recognised, because the lift
// decides now, and never timed out, because a slow drag is the peek. It still
// gives up on a drag that wanders past the drift cap or backs out past its rim.
constexpr SwipeState classifySwipeFollowing(SwipeEdge edge, int16_t originX,
                                            int16_t originY, int16_t x,
                                            int16_t y) {
  return classifySwipe(edge, originX, originY, x, y, 0) ==
                 SwipeState::Abandoned
             ? SwipeState::Abandoned
             : SwipeState::Watching;
}

// The lift, for a contact the picture has been following. See the slide notes
// above for why speed splits it.
constexpr SwipeState swipeCommitsAtLift(SwipeEdge edge, int16_t originX,
                                        int16_t originY, int16_t x, int16_t y,
                                        uint32_t sinceMovedMs) {
  return sinceMovedMs < SWIPE_MAX_MS
             ? classifySwipeAtLift(edge, originX, originY, x, y)
             : (classifySwipe(edge, originX, originY, x, y, 0) ==
                        SwipeState::Recognised
                    ? SwipeState::Recognised
                    : SwipeState::Abandoned);
}

// Whether the picture follows this drag. On a Marks view the middle band has a
// second axis (middleDragUpright()), and an upright drag browses the ladder in
// place: it is not a slide, so it is classified the unfollowed way - recognised
// once it has travelled far enough - and the driver reports no drag for the
// slide to follow. A sideways drag on the same view slides like any other.
constexpr bool swipeFollowed(bool followOffered, bool uprightArmed,
                             int16_t originX, int16_t originY, int16_t x,
                             int16_t y) {
  return followOffered &&
         !middleDragUpright(uprightArmed, originX, originY, x, y);
}

static_assert(swipeFollowed(true, true, 120, 120, 150, 125) &&
                  !swipeFollowed(true, true, 120, 120, 125, 150) &&
                  swipeFollowed(true, false, 120, 120, 125, 150) &&
                  !swipeFollowed(false, false, 120, 120, 150, 120),
              "an upright drag on a Marks view browses; every other drag follows");

static_assert(slideOffsetForTravel(SWIPE_MIN_TRAVEL_PX) == SLIDE_SPAN / 2,
              "a slow drag commits exactly where the two views share the glass");
static_assert(slideOffsetForTravel(-10) == 0 && slideOffsetForTravel(500) == SLIDE_SPAN,
              "the picture never shows the wrong view or leaves the glass");
static_assert(slideSettleOffset(0, SLIDE_SPAN, 0, 200) == 0 &&
                  slideSettleOffset(0, SLIDE_SPAN, 200, 200) == SLIDE_SPAN &&
                  slideSettleOffset(SLIDE_SPAN, 0, 100, 200) < SLIDE_SPAN / 2,
              "a settle starts where the finger left it and eases out to its end");
static_assert(swipeCommitsAtLift(SwipeEdge::Middle, 120, 120, 150, 120, 100) ==
                      SwipeState::Recognised &&
                  swipeCommitsAtLift(SwipeEdge::Middle, 120, 120, 150, 120, 900) ==
                      SwipeState::Abandoned,
              "half a fingertip is a flick, but only a full one commits a slow drag");

// ---------------------------------------------------------------------------
// The swing
// ---------------------------------------------------------------------------
// MADCTL can only turn the picture by whole quarters, and it does so between
// one frame and the next: roll the cube onto its next wall and the old screen,
// lying on its side, was replaced by an upright one in a single frame. Now the
// turn is carried back in software. The panel takes its new quarter at once, as
// before, and the back buffer is sent to it turned by the angle that undoes
// that quarter - so the first frame puts every pixel exactly where the old turn
// had it - and that angle eases to nothing. The picture is seen swinging
// upright with the cube rather than being swapped.
//
// It is possible at all because the glass is round. A turn about the centre
// keeps every pixel inside the inscribed circle on the circle, so a screen that
// passes the layout check at rest passes it at every angle on the way.
//
// Angles are in tenths of a degree, clockwise on the glass, which is the sense
// Arduino_GFX's rotation turns in - a turn that is not mirrored, since text on
// the glass reads the right way round at all four.
constexpr int16_t SWING_FULL_TURN = 3600;
constexpr uint32_t SWING_QUARTER_MS = 280;

// The angle the picture has to be sent at so that, under the panel's new turn,
// it stands where the old turn left it. `current` is the angle still owed by a
// swing already under way, so a second wall reached before the first swing has
// landed carries on from where the picture actually is. Wrapped into a half
// turn either way: a picture never swings the long way round.
constexpr int16_t swingStartAngle(uint8_t fromRotation, uint8_t toRotation,
                                  int16_t current = 0) {
  int32_t a = current + (static_cast<int32_t>(fromRotation & 0x03) -
                         static_cast<int32_t>(toRotation & 0x03)) * 900;
  while (a > SWING_FULL_TURN / 2) a -= SWING_FULL_TURN;
  while (a <= -SWING_FULL_TURN / 2) a += SWING_FULL_TURN;
  return static_cast<int16_t>(a);
}

// A quarter takes SWING_QUARTER_MS; a half turn half as long again, rather
// than twice, so a cube rolled over two walls at once is not kept waiting. The
// fixed half is also the floor, so the remnant of a swing that was overtaken
// still reads as motion rather than as a twitch.
constexpr uint32_t swingDurationMs(int16_t angle) {
  const uint32_t a = static_cast<uint32_t>(angle < 0 ? -angle : angle);
  return a == 0 ? 0 : SWING_QUARTER_MS / 2 + a * SWING_QUARTER_MS / 1800;
}

// The angle still owed `elapsed` ms into a swing that started at `start`. The
// slide's release ease, so the two motions the glass makes land alike: off at
// the pace of the cube that has just stopped, and down softly.
constexpr int16_t swingAngleAt(int16_t start, uint32_t elapsed,
                               uint32_t duration) {
  return slideSettleOffset(start, 0, elapsed, duration);
}

// The span of row y that lies on the glass, with a pixel's margin each side.
// Only the inscribed circle is sent while the picture swings: the corners are
// glass that does not exist, and skipping them is a fifth of every frame.
//
// Always an even number of pixels. GFX Library for Arduino 1.6.7 sends a row
// in pieces of up to 32 pixels through the SPI controller's sixteen data words,
// two pixels a word, and puts the odd last pixel of a piece in word len - 1
// rather than len / 2. For a piece of 19 or 21 pixels that is past the sixteen
// words, into the S3's SPI_SLAVE and SPI_CLK_GATE registers: a pixel's colour
// can put the controller in slave mode or stop its clock, and the library then
// waits for a transfer that never ends. That was 1.4.0's standby freeze - the
// watchdog's backtrace ended in Arduino_ESP32SPI::POLL() under flushTurned().
// A whole frame is 57,600 pixels and never meets it; only these rows did. An
// even row is whole 32-pixel pieces and an even remainder, so no piece is odd.
struct SwingSpan {
  int16_t x;
  int16_t w;
};

constexpr SwingSpan swingRowSpan(int16_t y) {
  // Doubled, about the true centre at 119.5, so every pixel centre is an odd
  // integer and the circle of radius 120 is exact.
  const int32_t dy = 2 * y - PANEL_MAX;
  const int32_t half = integerSqrt(240 * 240 - dy * dy);
  int32_t lo = (PANEL_MAX - half) / 2 - 1;
  int32_t hi = (PANEL_MAX + half) / 2 + 1;
  if (lo < 0) lo = 0;
  if (hi > PANEL_MAX) hi = PANEL_MAX;
  // Made even outward, past the circle, where the extra pixel is never seen.
  if ((hi - lo + 1) & 1) {
    if (hi < PANEL_MAX) {
      ++hi;
    } else {
      --lo;
    }
  }
  return SwingSpan{static_cast<int16_t>(lo), static_cast<int16_t>(hi - lo + 1)};
}

constexpr bool swingSpansEven() {
  for (int16_t y = 0; y <= PANEL_MAX; ++y) {
    const SwingSpan span = swingRowSpan(y);
    if ((span.w & 1) || span.x < 0 || span.x + span.w > PANEL_MAX + 1) return false;
  }
  return true;
}
static_assert(swingSpansEven(),
              "an odd row sends an odd SPI piece, which corrupts the controller");

// One angle's sine and cosine in 1/65536ths, worked out once a frame.
struct SwingTurn {
  int32_t cosQ;
  int32_t sinQ;
};

inline SwingTurn swingTurnFor(int16_t angle) {
  const float r = static_cast<float>(angle) * 3.14159265f /
                  static_cast<float>(SWING_FULL_TURN / 2);
  return SwingTurn{static_cast<int32_t>(lroundf(cosf(r) * 65536.0f)),
                   static_cast<int32_t>(lroundf(sinf(r) * 65536.0f))};
}

// Fills out[0, w) with row y of the picture turned clockwise by `turn`,
// starting at column x0, sampled from the 240 x 240 index buffer `src`: each
// pixel takes the source pixel whose centre the inverse turn puts it nearest.
// It moves palette indices and never blends them, so a swing spends no palette
// slot (DESIGN.md 10), and its in-between frames are no rougher than a quarter
// of a second can afford. Walked by addition, two adds a pixel, because this
// runs 45,000 times a frame on a board that has 15 ms for the whole frame.
//
// Fixed point in doubled coordinates about the centre, offset so that a
// shift by 17 is the floor of the nearest pixel. A quarter turn is exact: its
// sine and cosine are whole and every centre lands on a centre.
inline void swingSampleRow(const SwingTurn& turn, int16_t y, int16_t x0,
                           int16_t w, const uint8_t* src, uint8_t* out) {
  constexpr int32_t SIDE = PANEL_MAX + 1;
  constexpr int32_t OFFSET = SIDE * 65536;
  const int32_t dx0 = 2 * x0 - PANEL_MAX;
  const int32_t dy0 = 2 * y - PANEL_MAX;
  int32_t sx = dx0 * turn.cosQ + dy0 * turn.sinQ + OFFSET;
  int32_t sy = dy0 * turn.cosQ - dx0 * turn.sinQ + OFFSET;
  const int32_t stepX = 2 * turn.cosQ;
  const int32_t stepY = -2 * turn.sinQ;
  for (int16_t i = 0; i < w; ++i) {
    int32_t px = sx >> 17;
    int32_t py = sy >> 17;
    // A centre within the circle stays within it, but the margin and the
    // rounding can reach half a pixel past the square.
    px = px < 0 ? 0 : px > PANEL_MAX ? PANEL_MAX : px;
    py = py < 0 ? 0 : py > PANEL_MAX ? PANEL_MAX : py;
    out[i] = src[py * SIDE + px];
    sx += stepX;
    sy += stepY;
  }
}

static_assert(swingStartAngle(0, 1) == -900 && swingStartAngle(1, 0) == 900,
              "a quarter clockwise is undone by a quarter anticlockwise");
static_assert(swingStartAngle(3, 0) == -900 && swingStartAngle(0, 3) == 900,
              "the turn from 3 to 0 is one quarter, not three");
static_assert(swingStartAngle(0, 2) == 1800 && swingStartAngle(1, 2, 600) == -300,
              "a half turn is taken one way, and a swing in flight carries on");
static_assert(swingDurationMs(900) == SWING_QUARTER_MS &&
                  swingDurationMs(-1800) == SWING_QUARTER_MS * 3 / 2 &&
                  swingDurationMs(30) > SWING_QUARTER_MS / 2 && swingDurationMs(0) == 0,
              "a quarter, a half and a remnant each take their own time");
static_assert(swingAngleAt(-900, 0, 280) == -900 && swingAngleAt(-900, 280, 280) == 0,
              "a swing starts at the old turn and lands upright");
static_assert(swingRowSpan(120).x == 0 && swingRowSpan(120).w == 240 &&
                  swingRowSpan(0).w < 40,
              "the span is the glass's chord, widest across the middle");

// The menu ring deals itself in when the long press opens it: segment by
// segment, clockwise from twelve, over MENU_DEAL_MS. It is the direction the
// sleep timer fills the same ring in when the hold carries on, so the opening
// shows a first-time owner that this is a ring, where it starts, and which way
// the hold they are making is about to go. Every wedge answers a touch from the
// first frame; only the paint arrives in order.
constexpr uint32_t MENU_DEAL_MS = 180;

constexpr uint8_t menuDealtSegments(uint32_t elapsed, uint8_t segments) {
  return elapsed >= MENU_DEAL_MS
             ? segments
             : static_cast<uint8_t>(1U + (segments - 1U) * elapsed / MENU_DEAL_MS);
}

static_assert(menuDealtSegments(0, 12) == 1 && menuDealtSegments(MENU_DEAL_MS, 12) == 12,
              "the deal opens on twelve's segment and ends with the whole ring");

// The distance outside a drawn rectangle that still selects it. A fingertip is
// 60 px and the shallowest pill is 28, so a target exactly the size it is drawn
// asks for an aim this glass cannot give. Every pill answers at least this far
// beyond what it draws, and further where it is small (MIN_TARGET_PX).
// Neighbouring pills sit 6 to 8 px apart, so the grown targets overlap and the
// nearest drawn rectangle wins rather than the first one listed.
constexpr int16_t HIT_SLOP_PX = 12;

// The least a target answers on either axis (A6). 9 mm at 7.5 px/mm: the size
// touch guidance converges on for a target pressed without looking (Microsoft
// and Material both give about 9 mm; Apple's 44 pt is nearer 7, which is what
// the old 52 px reached). It is a fingertip plus the roll a tremor adds, which
// is the press the menu's Close pill was put there for. The drawn pills stay
// as they are - the circle has no rows to spare - and the target grows instead.
constexpr int16_t MIN_TARGET_PX = 68;

// How far beyond one side of a drawn extent its target reaches: the ordinary
// slop, or enough to make the extent MIN_TARGET_PX, rounded up.
constexpr int16_t targetSlop(int16_t extent) {
  return extent + 2 * HIT_SLOP_PX >= MIN_TARGET_PX
             ? HIT_SLOP_PX
             : static_cast<int16_t>((MIN_TARGET_PX - extent + 1) / 2);
}

// Whether a press falls inside a drawn rectangle's grown target. A rectangle,
// not a rounded one: a press off a pill's end cap is judged no more strictly
// than one above it. Where two targets overlap the caller picks the nearer
// drawn rectangle with rectDistanceSq().
//
// maxAbove caps the reach upwards alone, for a control that sits under text a
// finger may aim at for some other reason: the menu's Close pill, under the
// line that says what tapping the middle does.
constexpr bool inTarget(int16_t px, int16_t py, int16_t x, int16_t y,
                        int16_t width, int16_t height,
                        int16_t maxAbove = MIN_TARGET_PX) {
  return px >= x - targetSlop(width) && px < x + width + targetSlop(width) &&
         py >= y - (targetSlop(height) < maxAbove ? targetSlop(height)
                                                  : maxAbove) &&
         py < y + height + targetSlop(height);
}

static_assert(28 + 2 * targetSlop(28) >= MIN_TARGET_PX,
              "the shallowest pill is a full target");
static_assert(MIN_TARGET_PX <= 2 * FINGERTIP_PX,
              "a target is a finger's width or so, not half the glass");

// Squared distance from a point to a rectangle, 0 inside it.
constexpr int32_t rectDistanceSq(int16_t px, int16_t py, int16_t x, int16_t y,
                                 int16_t width, int16_t height) {
  return (px < x ? int32_t(x - px) * (x - px)
                 : px >= x + width ? int32_t(px - (x + width - 1)) *
                                         (px - (x + width - 1))
                                   : 0) +
         (py < y ? int32_t(y - py) * (y - py)
                 : py >= y + height ? int32_t(py - (y + height - 1)) *
                                          (py - (y + height - 1))
                                    : 0);
}

static_assert(rectDistanceSq(10, 10, 0, 0, 20, 20) == 0,
              "a point inside a rectangle is at distance zero");
static_assert(rectDistanceSq(-3, 10, 0, 0, 20, 20) == 9 &&
                  rectDistanceSq(10, 23, 0, 0, 20, 20) == 16,
              "outside, it is the gap to the nearest edge, x and y alike");
static_assert(classifySwipeAtLift(SwipeEdge::Top, 120, 20, 120,
                                  20 + SWIPE_MIN_TRAVEL_PX / 2) ==
                  SwipeState::Recognised,
              "half the travel seen before the lift is still the swipe");
static_assert(classifySwipeAtLift(SwipeEdge::Top, 120, 20, 120,
                                  20 - SWIPE_MIN_TRAVEL_PX / 2) ==
                  SwipeState::Abandoned,
              "but not half the travel the wrong way");
static_assert(classifySwipeAtLift(SwipeEdge::Middle, 120, 120,
                                  120 - SWIPE_MIN_TRAVEL_PX / 2, 125) ==
                  SwipeState::Recognised,
              "and the middle band reads x, either way, at the lift too");
static_assert(classifySwipeAtLift(SwipeEdge::Bottom, 120, 220, 120, 215) ==
                  SwipeState::Abandoned,
              "a few pixels of roll is never a swipe");
static_assert(!beyondSlop(100, 100, 100 + TOUCH_SLOP_PX, 100) &&
                  beyondSlop(100, 100, 100, 100 - TOUCH_SLOP_PX - 1),
              "the slop is inclusive, and measured on either axis");

// ---------------------------------------------------------------------------
// The buddy
// ---------------------------------------------------------------------------
// Pip, the character on the face view (DESIGN.md, "The buddy"). It keeps what
// the timer screen keeps - the ring, and the activity name at the row the timer
// screen already puts it on, so the drag holds the name still and changes
// everything under it - and trades the countdown for Pip and the time put in.
//
// The geometry lives here rather than in the renderer for the reason the swipe
// bands do: the ring is up on this screen, so every lit pixel has to clear
// T_SAFE_R_RING rather than the plain radius, and a host test is the only thing
// that can prove it. The panel drops whatever falls outside the circle without
// a word, and Pip is all shapes - there is no string for check_layout.py to
// catch. The host test sweeps a simulated day of poses, not a worst case
// assembled by hand, because squash, breath and gaze peak at different moments
// and the sum of their peaks is a pose Pip never makes.
constexpr int16_t FACE_EYE_CY = 117;
// Taller than wide reads as attentive and large reads as warm - the one
// finding on faces that is about the size of the eyes alone. 46 by 44 before.
constexpr int16_t FACE_EYE_W = 54;
constexpr int16_t FACE_EYE_H = 62;
constexpr int16_t FACE_EYE_GAP = 88;  // between centres
// The pupils do the looking. A whole lit eye moving two pixels is a quarter of
// a millimetre on this glass; a dark disc moving nine inside a light one is a
// look anyone can read from across a desk.
constexpr int16_t FACE_PUPIL_R = 15;
constexpr int16_t FACE_PUPIL_EDGE = 2;    // the soft ring round each pupil
constexpr int16_t FACE_PUPIL_MARGIN = 3;  // between the pupil and the eye's edge
constexpr int16_t FACE_GLINT_R = 5;
constexpr int16_t FACE_GLINT_SMALL_R = 2;
// 160 with a small mouth: the eyes do the acting, which is what lets the mouth
// stay small, and its glow ends clear of the figure on row 184.
constexpr int16_t FACE_MOUTH_CY = 160;
constexpr int16_t FACE_MOUTH_THICK = 7;

// The finish (DESIGN.md, "Finish"): a faint glow, a shaded surface and pupils
// with a soft edge. The old face's two hard rings read as a cut-out outline
// round a character, and ink pupils as holes.
//
// The glow is four 1 px-wide steps of 2 px, outermost first, standing in for a
// blur the library does not have. Each is a distinct RGB565 value and
// Arduino_Canvas_Indexed keeps every value it has seen until a restart, so the
// finish is budgeted: four glow steps, the shade and the pupil edge, six per
// colour Pip is drawn in on ink, against the old face's two. The blush reuses
// the strongest glow step rather than taking a seventh.
constexpr uint8_t FACE_GLOW_RINGS = 4;
constexpr int16_t FACE_GLOW_STEP = 2;
constexpr int16_t FACE_GLOW_REACH = FACE_GLOW_RINGS * FACE_GLOW_STEP;
constexpr float FACE_GLOW_MIX[FACE_GLOW_RINGS] = {0.05f, 0.10f, 0.16f, 0.24f};
// The shade is the lit colour taken a third of the way to ink, showing as a
// crescent under a core drawn smaller and lifted, so an eye reads as a bead.
constexpr float FACE_SHADE_MIX = 0.32f;
constexpr int16_t FACE_SHADE_INSET_W = 4;  // the core is this much narrower,
constexpr int16_t FACE_SHADE_INSET_H = 8;  // this much shorter,
constexpr int16_t FACE_SHADE_LIFT = 2;     // and lifted, leaving 6 px below
constexpr float FACE_PUPIL_EDGE_MIX = 0.55f;
// The paper face's outline. An accent sits within a few percent of paper's
// luminance, so on paper the accent is the eye's fill - which an accent may be
// there - and an ink outline is what holds the shape against the ground.
constexpr int16_t FACE_OUTLINE = 2;
// Standby on paper has no accent to fill with: a grey a quarter of the way from
// paper to ink, which reads as an uncoloured eye rather than as a second face.
constexpr float FACE_RIM_STANDBY_MIX = 0.25f;

// Pip's moods (PRODUCT_GUIDELINES.md, "Pip's life"), chosen by faceMoodFor()
// below from what the cube already knows. Appended in the order they arrived,
// so the first three keep the values the host tests were written against.
// Waiting, on a paused timer, is not here: the paused screen offers no views,
// so there is no Pip on it to wait. Plugged in arrives with external power.
enum class FaceMood : uint8_t {
  Working,
  Resting,
  Idle,
  DeepFocus,    // twenty minutes unbroken on one timer
  FinalMinute,  // the last minute of a Pomodoro
  LowBattery,
  Drowsy,       // a long idle on standby
  Asleep,       // standby at night, or dimmed on Pip
};
constexpr uint8_t FACE_MOOD_COUNT = 8;

// What Pip looks like in a mood, before it moves.
struct FaceShape {
  int16_t eyeW;
  int16_t eyeH;
  uint8_t lidPct;     // top lid, as a share of the eye's height
  int8_t lidTilt;     // px; positive lowers the inner corner, negative the outer
  uint8_t smilePct;   // the round bottom lid of a smiling squint
  int16_t mouthHalf;  // from the centre line to either end
  int16_t mouthSag;   // how far the arc bows below its ends; negative frowns
  bool blush;
};

// Working is attentive and level, the lids just lowered. A break is a soft
// smiling squint with a wider smile and a blush. Standby is round-eyed and
// curious, the lids right up. One character in three postures.
//
// Deep focus narrows a little and settles; the final minute is wide-eyed and
// keen; a low battery is heavy-lidded with the outer corners down; drowsy
// more so; asleep the eyes are shut.
constexpr FaceShape faceShapeFor(FaceMood mood) {
  return mood == FaceMood::Resting
             ? FaceShape{FACE_EYE_W, FACE_EYE_H, 8, -2, 28, 14, 7, true}
         : mood == FaceMood::Idle
             ? FaceShape{52, 58, 0, 0, 0, 10, 5, false}
         : mood == FaceMood::DeepFocus
             ? FaceShape{FACE_EYE_W, 60, 18, 1, 0, 8, 2, false}
         : mood == FaceMood::FinalMinute
             ? FaceShape{56, 64, 0, 0, 10, 11, 5, false}
         : mood == FaceMood::LowBattery
             ? FaceShape{FACE_EYE_W, 58, 28, -2, 0, 9, 0, false}
         : mood == FaceMood::Drowsy
             ? FaceShape{52, 58, 38, -3, 0, 8, 2, false}
         : mood == FaceMood::Asleep
             ? FaceShape{FACE_EYE_W, 60, 100, 0, 0, 7, 3, false}
             : FaceShape{FACE_EYE_W, FACE_EYE_H, 10, 1, 0, 9, 3, false};
}

// How Pip moves in a mood.
//
// Blinks follow people's. About seventeen a minute at rest, more in
// conversation, four or five while reading: so a timing Pip blinks like a
// reader, every 5 to 15 s and 10 on average, and a resting or idle one like
// someone at rest, every 2.5 to 8.5 s and 5.5 on average. The interval is
// placed as the old face's was, at a hashed offset inside a fixed slot of
// floor plus jitter: consecutive blinks fall between the floor and the floor
// plus twice the jitter apart, which makes the floor a guarantee rather than
// an average and leaves no rhythm to catch.
//
// The gaze steps every stepMs and a fixation lasts one, two or three steps, so
// the longest Pip holds still is three steps: 3 s timing, 3.6 s on a break and
// 3.3 s idle, inside the 4 s and 6 s PRODUCT_GUIDELINES.md promises.
struct FaceMotion {
  uint16_t stepMs;
  uint8_t centreOf8;      // how often an even fixation comes back to the owner
  uint8_t eyeSharePct;    // how much of the pupils' travel the eyes follow
  uint16_t blinkFloorMs;
  uint16_t blinkJitterMs;
  uint16_t blinkMs;
  uint16_t breathMs;
  uint8_t breathPx;
};

//
// Deep focus looks about less and blinks least, as someone deep in reading
// does; the final minute looks about quickly and keeps glancing at the owner;
// drowsy is slow, with long blinks and a deep breath. Asleep does not look
// about at all (facePoseAt() holds its gaze), and its blinks are hidden behind
// shut lids: only the breath moves, which is what lets a sleeping Pip cost the
// glass a frame or two a second.
constexpr FaceMotion faceMotionFor(FaceMood mood) {
  return mood == FaceMood::Resting
             ? FaceMotion{1200, 5, 30, 2500, 3000, 190, 6800, 2}
         : mood == FaceMood::Idle
             ? FaceMotion{1100, 3, 50, 2500, 3000, 190, 4500, 1}
         : mood == FaceMood::DeepFocus
             ? FaceMotion{1250, 6, 20, 6000, 6000, 190, 6000, 1}
         : mood == FaceMood::FinalMinute
             ? FaceMotion{800, 2, 35, 4000, 4000, 170, 4200, 1}
         : mood == FaceMood::LowBattery
             ? FaceMotion{1200, 5, 25, 3500, 3500, 260, 7000, 1}
         : mood == FaceMood::Drowsy
             ? FaceMotion{1900, 4, 30, 3000, 4000, 420, 7500, 2}
         : mood == FaceMood::Asleep
             ? FaceMotion{2000, 8, 0, 9000, 9000, 190, 8000, 2}
             : FaceMotion{1000, 5, 30, 5000, 5000, 190, 5200, 1};
}

// Whether a mood is shown on standby, whose stillness cap is 6 s, or on a
// running timer, whose cap is 4 s. Low battery is either; it is held to 4.
constexpr bool faceMoodIdle(FaceMood mood) {
  return mood == FaceMood::Idle || mood == FaceMood::Drowsy ||
         mood == FaceMood::Asleep;
}

// The two blinks of a double are one event, so the second has to fit in the
// same slot as the first however late the first falls.
constexpr bool faceBlinkFits(FaceMood mood) {
  return faceMotionFor(mood).blinkFloorMs >
         2U * faceMotionFor(mood).blinkMs + 90U;
}
constexpr bool faceMotionHolds(uint8_t i) {
  return i >= FACE_MOOD_COUNT ||
         (faceBlinkFits(static_cast<FaceMood>(i)) &&
          faceMotionFor(static_cast<FaceMood>(i)).blinkFloorMs >= 2500 &&
          3U * faceMotionFor(static_cast<FaceMood>(i)).stepMs <=
              (faceMoodIdle(static_cast<FaceMood>(i)) ? 6000U : 4000U) &&
          faceMotionHolds(static_cast<uint8_t>(i + 1)));
}
static_assert(faceMotionHolds(0),
              "in every mood a double blink closes inside its own slot, no two "
              "blinks fall closer than 2.5 s, and the longest fixation - three "
              "steps - sits inside the stillness cap");

// Which mood Pip is in: one pure function of what the cube already knows, so
// no flag joins the state machine (CLAUDE.md, Explicit states).
struct FaceMoodInputs {
  bool standby;          // the standby face, or its dim
  bool dim;              // standby dimmed with Pip on the glass
  bool breakTimer;
  bool pomodoro;         // a running Pomodoro, which has a final minute
  uint32_t trackedMs;    // on this timer
  uint32_t remainingMs;  // of a Pomodoro
  uint32_t untouchedMs;
  uint32_t drowsyAfterMs;
  bool batteryLow;
  bool night;
};
constexpr uint32_t FACE_DEEP_FOCUS_MS = 20UL * 60UL * 1000UL;
constexpr uint32_t FACE_FINAL_MINUTE_MS = 60UL * 1000UL;
// At night Pip sleeps once it has been left a minute, so a tap still wakes it
// for long enough to be seen.
constexpr uint32_t FACE_NIGHT_SETTLE_MS = 60UL * 1000UL;
constexpr FaceMood faceMoodFor(const FaceMoodInputs& in) {
  return in.standby
             ? (in.dim || (in.night && in.untouchedMs >= FACE_NIGHT_SETTLE_MS)
                    ? FaceMood::Asleep
                : in.untouchedMs >= in.drowsyAfterMs ? FaceMood::Drowsy
                : in.batteryLow                      ? FaceMood::LowBattery
                                                     : FaceMood::Idle)
         : in.breakTimer ? FaceMood::Resting
         : in.batteryLow ? FaceMood::LowBattery
         : in.pomodoro && in.remainingMs <= FACE_FINAL_MINUTE_MS
             ? FaceMood::FinalMinute
         : in.trackedMs >= FACE_DEEP_FOCUS_MS ? FaceMood::DeepFocus
                                              : FaceMood::Working;
}
// Drowsy comes on half way to standby's dim, so it is seen before the glass
// dims - the dim itself is when Pip falls asleep - and never later than ten
// minutes, nor sooner than thirty seconds. A glass that never dims takes the
// ten minutes.
constexpr uint32_t faceDrowsyAfterMs(uint32_t dimAfterSeconds) {
  return dimAfterSeconds == 0 ? 600000UL
       : dimAfterSeconds * 500UL > 600000UL ? 600000UL
       : dimAfterSeconds * 500UL < 30000UL  ? 30000UL
                                            : dimAfterSeconds * 500UL;
}
// Night is the quiet hours where the owner has set them, and otherwise ten at
// night to seven in the morning. With no clock it is never night.
constexpr bool faceNight(int16_t minute, bool quietEnabled, uint16_t quietStart,
                         uint16_t quietEnd) {
  return minute != MINUTE_OF_DAY_UNKNOWN &&
         (quietEnabled
              ? withinDailyWindow(static_cast<uint16_t>(minute), quietStart, quietEnd)
              : withinDailyWindow(static_cast<uint16_t>(minute), 22 * 60, 7 * 60));
}

// lowbias32. Any cheap integer hash would do; what earns this one its place is
// that it is constexpr, so the schedules it drives can be asserted at compile
// time rather than trusted at runtime.
constexpr uint32_t faceHash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

// Where the pupils can rest: five columns and three rows, in pupil pixels.
constexpr int16_t FACE_GAZE_X[5] = {-9, -5, 0, 5, 9};
constexpr int16_t FACE_GAZE_Y[3] = {-6, 0, 6};

// Fixations come three to a block of six steps, in one of seven orders of
// lengths: 1+2+3 in any order, or 2+2+2. A fixed count per block is what gives
// every fixation an ordinal without walking back through the schedule, and the
// ordinal is what keeps two in a row from landing in the same place (below).
constexpr uint8_t FACE_FIX_PATTERNS[7][3] = {{1, 2, 3}, {1, 3, 2}, {2, 1, 3},
                                             {2, 3, 1}, {3, 1, 2}, {3, 2, 1},
                                             {2, 2, 2}};

struct FaceFixation {
  uint32_t ordinal;
  uint32_t startStep;
};

constexpr FaceFixation faceFixationAt(uint32_t step) {
  const uint32_t block = step / 6U;
  const uint32_t within = step % 6U;
  const uint8_t* p = FACE_FIX_PATTERNS[faceHash(block + 0x2545f491U) % 7U];
  return within < p[0]          ? FaceFixation{block * 3U, block * 6U}
         : within < p[0] + p[1] ? FaceFixation{block * 3U + 1U, block * 6U + p[0]}
                                : FaceFixation{block * 3U + 2U,
                                               block * 6U + p[0] + p[1]};
}

struct FaceGazePoint {
  int16_t x;
  int16_t y;
};

// Even fixations come back to the owner centreOf8 times in eight and otherwise
// rest where column plus row is odd; odd fixations rest where it is even, never
// on the centre. The two sets share no point and any two points differ by at
// least four pixels, so consecutive fixations always differ visibly - which is
// what turns "never still for long" from a hope into a property the host test
// sweeps.
constexpr FaceGazePoint faceGazePoint(uint32_t ordinal, FaceMood mood) {
  const uint32_t h = faceHash(ordinal + 0x9e3779b9U);
  const bool even = (ordinal & 1U) == 0U;
  if (even && (h & 7U) < faceMotionFor(mood).centreOf8) return {0, 0};
  // The seventh point of the chosen parity, counting columns then rows.
  uint32_t pick = (h >> 3) % 7U;
  for (uint8_t y = 0; y < 3; ++y) {
    for (uint8_t x = 0; x < 5; ++x) {
      const bool odd = ((x + y) & 1U) == 1U;  // (x-2)+(y-1) has x+y's parity
      if (even != odd) continue;
      if (x == 2 && y == 1) continue;
      if (pick == 0) return {FACE_GAZE_X[x], FACE_GAZE_Y[y]};
      --pick;
    }
  }
  return {0, 0};
}

// One blink of d ms, t ms in: closes over the first third, holds, and opens
// over the second half. Shared by the schedule and the blink a tap ends on.
inline float faceBlinkCurve(int32_t t, uint32_t d) {
  if (t < 0 || t > static_cast<int32_t>(d)) return 0.0f;
  const float u = static_cast<float>(t) / static_cast<float>(d);
  if (u < 0.35f) {
    const float k = 1.0f - u / 0.35f;
    return 1.0f - k * k * k;
  }
  if (u < 0.5f) return 1.0f;
  const float k = (u - 0.5f) / 0.5f;
  return (1.0f - k) * (1.0f - k) * (1.0f - k);
}

// How shut the eyes are, 0 to 1, from the blink schedule alone. One blink in
// five is doubled.
inline float faceBlinkAmount(uint32_t since, FaceMood mood) {
  const FaceMotion m = faceMotionFor(mood);
  const uint32_t slotMs = static_cast<uint32_t>(m.blinkFloorMs) + m.blinkJitterMs;
  const uint32_t slot = since / slotMs;
  const uint32_t at = faceHash(slot + 0x51ed2701U) % m.blinkJitterMs;
  const int32_t into = static_cast<int32_t>(since % slotMs) - static_cast<int32_t>(at);
  const bool twice = faceHash(slot + 77U) % 5U == 0U;
  const auto one = [&](int32_t t) { return faceBlinkCurve(t, m.blinkMs); };
  float a = one(into);
  if (twice) {
    const float b = one(into - static_cast<int32_t>(m.blinkMs) - 90);
    if (b > a) a = b;
  }
  return a;
}

// When a blink starts, for the host test: the slot's offset.
inline uint32_t faceBlinkStartMs(uint32_t slot, FaceMood mood) {
  const FaceMotion m = faceMotionFor(mood);
  const uint32_t slotMs = static_cast<uint32_t>(m.blinkFloorMs) + m.blinkJitterMs;
  return slot * slotMs + faceHash(slot + 0x51ed2701U) % m.blinkJitterMs;
}

// A view opens on Pip's eyes opening rather than on a stare.
constexpr uint32_t FACE_WAKE_MS = 400;
// A look takes this long, eased out with a slight overshoot.
constexpr uint32_t FACE_SACCADE_MS = 120;
// At most one frame of Pip this often while something is moving.
constexpr uint32_t FACE_FRAME_MS = 33;

// Everything about Pip that can change from one frame to the next, in whole
// pixels - so the render loop draws only when a pixel would.
struct FacePose {
  int16_t eyeDx, eyeDy;      // both eyes together
  int16_t pupilDx, pupilDy;  // the pupils within the eyes
  int16_t eyeW, eyeH;
  int16_t bob;               // the whole face, with the breath
  uint8_t lidPct;
  int8_t lidTilt;
  uint8_t smilePct;
  bool closed;
  int16_t mouthHalf, mouthSag;
  bool blush;
  // An open mouth - surprise, a yawn - as an oval this many pixels tall and
  // 2 x mouthHalf wide, in place of the stroke. Zero is the stroke.
  int16_t mouthOpen;
};

// Pip at a moment, sinceMs after the view opened. A pure function of time, so
// a slide's frames and Pip's own agree, and the host test can replay any
// moment of a day.
inline FacePose facePoseAt(uint32_t since, FaceMood mood) {
  const FaceShape s = faceShapeFor(mood);
  const FaceMotion m = faceMotionFor(mood);

  // Where the pupils are: the current fixation, eased in from the last.
  const FaceFixation fix = faceFixationAt(since / m.stepMs);
  const FaceGazePoint to = faceGazePoint(fix.ordinal, mood);
  const FaceGazePoint from = fix.ordinal == 0
                                 ? FaceGazePoint{0, 0}
                                 : faceGazePoint(fix.ordinal - 1U, mood);
  const uint32_t into = since - fix.startStep * m.stepMs;
  float q = 1.0f, squash = 0.0f;
  const float ddx = static_cast<float>(to.x - from.x);
  const float ddy = static_cast<float>(to.y - from.y);
  const float dist = sqrtf(ddx * ddx + ddy * ddy);
  if (into < FACE_SACCADE_MS && fix.ordinal > 0) {
    // Ease-out-back: past the target by a few per cent, then settled.
    const float t = static_cast<float>(into) / FACE_SACCADE_MS - 1.0f;
    q = 1.0f + 2.6f * t * t * t + 1.6f * t * t;
    squash = sinf(3.14159265f * into / FACE_SACCADE_MS) *
             (dist >= 8.0f ? 1.0f : dist / 8.0f);
  }
  // Asleep, Pip does not look about.
  const bool still = mood == FaceMood::Asleep;
  if (still) squash = 0.0f;
  const float gx = still ? 0.0f : from.x + ddx * q;
  const float gy = still ? 0.0f : from.y + ddy * q;
  const float ux = dist > 0.0f ? fabsf(ddx) / dist : 0.0f;
  const float uy = dist > 0.0f ? fabsf(ddy) / dist : 0.0f;

  // The blink, and the eyes opening as the view arrives.
  float shut = faceBlinkAmount(since, mood);
  if (since < FACE_WAKE_MS) {
    const float k = static_cast<float>(since) / FACE_WAKE_MS;
    const float open = 1.0f - (1.0f - k) * (1.0f - k) * (1.0f - k);
    if (1.0f - open > shut) shut = 1.0f - open;
  }
  // Shut lids hide the blink, and a blink's widening would cost frames for
  // nothing the owner can see.
  if (mood == FaceMood::Asleep) shut = 0.0f;

  // The breath, which never stops.
  const float breath =
      sinf(6.2831853f * static_cast<float>(since % m.breathMs) / m.breathMs);
  const int16_t breathPx = static_cast<int16_t>(lroundf(breath * m.breathPx));

  FacePose p{};
  const float share = m.eyeSharePct / 100.0f;
  const int16_t travelX = static_cast<int16_t>(s.eyeW / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
  const int16_t travelY = static_cast<int16_t>(s.eyeH / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
  int16_t px = static_cast<int16_t>(lroundf(gx));
  int16_t py = static_cast<int16_t>(lroundf(gy));
  p.pupilDx = px < -travelX ? static_cast<int16_t>(-travelX) : px > travelX ? travelX : px;
  p.pupilDy = py < -travelY ? static_cast<int16_t>(-travelY) : py > travelY ? travelY : py;
  p.eyeDx = static_cast<int16_t>(lroundf(gx * share));
  p.eyeDy = static_cast<int16_t>(lroundf(gy * share * 0.6f));
  p.eyeW = static_cast<int16_t>(lroundf(
      s.eyeW * (1.0f + 0.09f * squash * ux - 0.045f * squash * uy + 0.06f * shut)));
  p.eyeH = static_cast<int16_t>(lroundf(
      (s.eyeH + breathPx) * (1.0f + 0.09f * squash * uy - 0.045f * squash * ux)));
  p.bob = breathPx;
  const float lid = s.lidPct + (100.0f - s.lidPct) * shut;
  p.lidPct = static_cast<uint8_t>(lroundf(lid));
  p.closed = p.lidPct >= 97;
  p.lidTilt = s.lidTilt;
  p.smilePct = s.smilePct;
  p.mouthHalf = s.mouthHalf;
  p.mouthSag = s.mouthSag;
  p.blush = s.blush;
  return p;
}

// How far the pupils may sit from the eye's centre in a pose: the mood's own
// travel, and never past the pose's eye with its soft edge - a breath out or a
// squash makes the eye a pixel or two smaller than the mood's shape.
inline void facePupilTravel(const FacePose& p, FaceMood mood, int16_t& x, int16_t& y) {
  const FaceShape s = faceShapeFor(mood);
  x = static_cast<int16_t>(s.eyeW / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
  y = static_cast<int16_t>(s.eyeH / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
  const int16_t px = static_cast<int16_t>(p.eyeW / 2 - FACE_PUPIL_R - FACE_PUPIL_EDGE);
  const int16_t py = static_cast<int16_t>(p.eyeH / 2 - FACE_PUPIL_R - FACE_PUPIL_EDGE);
  if (px < x) x = px;
  if (py < y) y = py;
}

// Tiny resting eye movements, on external power only (powerProfileFor()): a
// pixel's drift of the pupils every FACE_DRIFT_MS, the flicker a living eye
// never stops making. On battery each one would be a frame, and Pip at rest
// is meant to cost a few frames a second, so it waits for the cable. Never
// while asleep or with the lids shut, where nothing of it would show.
constexpr uint32_t FACE_DRIFT_MS = 700;
inline FacePose faceWithDrift(FacePose p, uint32_t since, FaceMood mood) {
  if (mood == FaceMood::Asleep || p.closed) return p;
  const uint32_t h = faceHash(since / FACE_DRIFT_MS + 0x7f4a7c15U);
  int16_t travelX, travelY;
  facePupilTravel(p, mood, travelX, travelY);
  const int16_t x = static_cast<int16_t>(p.pupilDx + static_cast<int16_t>(h % 3) - 1);
  const int16_t y = static_cast<int16_t>(p.pupilDy + static_cast<int16_t>((h / 3) % 3) - 1);
  p.pupilDx = x < -travelX ? static_cast<int16_t>(-travelX) : x > travelX ? travelX : x;
  p.pupilDy = y < -travelY ? static_cast<int16_t>(-travelY) : y > travelY ? travelY : y;
  return p;
}

// Pip notices a tilt (PRODUCT_GUIDELINES.md, Pip's life): the pupils lean
// towards the low side, as a marble would roll, and the eyes follow a little.
//
// The accelerometer reads +1 g on the axis pointing up, in the board's frame:
// +X towards the USB-C edge, which is the panel's native bottom, and +Y towards
// the native left (see defaultSideAxis() and rotationForAxis(), both confirmed
// on a real cube). Gravity is the reading reversed, so on the native picture it
// points right by +ay and down by -ax. The drawn picture is that one turned
// rotation quarter-turns clockwise by the panel, so a direction in the picture
// is the native one turned back anticlockwise. The rotation inverse bug lived
// exactly here once (CLAUDE.md), and the host test checks all four walls.
//
// x and y are fractions of g in the plane of the glass, +x right and +y down
// as drawn; n is the share along the glass's normal, which is about 1 lying
// on the base and about 0 standing on a wall.
struct GlassGravity {
  float x, y, n;
};
inline GlassGravity glassGravity(float ax, float ay, float az, uint8_t rotation) {
  const float m = sqrtf(ax * ax + ay * ay + az * az);
  if (!(m > 0.12f)) return GlassGravity{0.0f, 0.0f, 0.0f};  // no reading, or NaN
  float x = ay / m, y = -ax / m;
  for (uint8_t i = 0; i < (rotation & 0x03); ++i) {
    const float t = x;
    x = y;
    y = -t;
  }
  return GlassGravity{x, y, fabsf(az) / m};
}

// How far Pip leans, in pixels, for a gravity on the glass. Nothing inside
// FACE_TILT_DEAD of level, so a desk a few degrees out does not leave Pip
// permanently looking sideways; the whole lean by FACE_TILT_FULL, about thirty
// degrees. Standing on a wall, "down" is simply the floor of the picture and
// no side of it is lower, so only a roll leans: the upright lean is the share
// of the reading lying across the glass rather than up it, faded in as the
// cube is laid back towards its base.
constexpr float FACE_TILT_DEAD = 0.09f;  // about 5 degrees
constexpr float FACE_TILT_FULL = 0.5f;   // 30 degrees
constexpr float FACE_TILT_PX = 7.0f;
inline float faceTiltAxis(float g) {
  const float a = fabsf(g);
  if (a <= FACE_TILT_DEAD) return 0.0f;
  const float k = a >= FACE_TILT_FULL ? 1.0f
                                      : (a - FACE_TILT_DEAD) / (FACE_TILT_FULL - FACE_TILT_DEAD);
  return (g < 0 ? -k : k) * FACE_TILT_PX;
}
struct FaceTiltLean {
  float x, y;
};
inline FaceTiltLean faceTiltTarget(const GlassGravity& g) {
  // Up the glass only counts once the glass faces the ceiling: from n 0.8
  // (about 37 degrees from flat) to fully by 0.95 (about 18). A cube held laid
  // back in a hand is still standing, and Pip should not stare at its feet.
  const float w = g.n <= 0.8f ? 0.0f : g.n >= 0.95f ? 1.0f : (g.n - 0.8f) / 0.15f;
  return FaceTiltLean{faceTiltAxis(g.x), faceTiltAxis(g.y) * w};
}

// Smoothed in time as a weight eases: about a quarter of a second to settle,
// on top of the sensor's own filter, so a knock on the desk is not a twitch.
constexpr uint32_t FACE_TILT_EASE_MS = 250;
inline FaceTiltLean faceTiltEase(FaceTiltLean shown, FaceTiltLean target,
                                 uint32_t dtMs) {
  if (dtMs > 2000) return target;
  const float k = static_cast<float>(dtMs) / static_cast<float>(FACE_TILT_EASE_MS + dtMs);
  return FaceTiltLean{shown.x + (target.x - shown.x) * k,
                      shown.y + (target.y - shown.y) * k};
}

// The whole pixel drawn, with a little hysteresis: a lean sitting on a half
// pixel would flip on the sensor's noise and cost a frame each time.
inline int16_t faceTiltPixel(int16_t drawn, float lean) {
  return fabsf(lean - drawn) < 0.75f ? drawn : static_cast<int16_t>(lroundf(lean));
}

// The lean applied to a pose: the pupils all the way, inside the eye, and the
// eyes a third of it. Not asleep, where the lids are shut on it anyway.
inline FacePose faceWithTilt(FacePose p, int16_t dx, int16_t dy, FaceMood mood) {
  if (mood == FaceMood::Asleep || (dx == 0 && dy == 0)) return p;
  int16_t travelX, travelY;
  facePupilTravel(p, mood, travelX, travelY);
  const int16_t x = static_cast<int16_t>(p.pupilDx + dx);
  const int16_t y = static_cast<int16_t>(p.pupilDy + dy);
  p.pupilDx = x < -travelX ? static_cast<int16_t>(-travelX) : x > travelX ? travelX : x;
  p.pupilDy = y < -travelY ? static_cast<int16_t>(-travelY) : y > travelY ? travelY : y;
  p.eyeDx = static_cast<int16_t>(p.eyeDx + dx / 3);
  p.eyeDy = static_cast<int16_t>(p.eyeDy + dy / 3);
  return p;
}

// One number for a pose, so the render loop can ask "would this frame differ?"
// as it asks of the clock and the countdown.
constexpr uint32_t facePoseKey(const FacePose& p) {
  return faceHash(faceHash(faceHash(faceHash(static_cast<uint16_t>(p.eyeDx) * 65536U +
                                             static_cast<uint16_t>(p.eyeDy)) ^
                                    (static_cast<uint16_t>(p.pupilDx) * 65536U +
                                     static_cast<uint16_t>(p.pupilDy))) ^
                           (static_cast<uint16_t>(p.eyeW) * 65536U +
                            static_cast<uint16_t>(p.eyeH))) ^
                  (static_cast<uint16_t>(p.bob) * 65536U + p.lidPct * 256U +
                   static_cast<uint8_t>(p.lidTilt))) ^
         faceHash(p.smilePct * 65536U + static_cast<uint16_t>(p.mouthSag) * 256U +
                  (p.closed ? 2U : 0U) + (p.blush ? 1U : 0U)) ^
         (static_cast<uint32_t>(static_cast<uint16_t>(p.mouthHalf)) << 20) ^
         (static_cast<uint32_t>(static_cast<uint16_t>(p.mouthOpen)) << 10);
}

// A change of mood is blended over FACE_MOOD_BLEND_MS rather than cut: every
// shape interpolates, and the flags follow the newer pose past half way. A
// change of colour is not blended (it would spend palette slots); the mood
// carries none.
constexpr uint32_t FACE_MOOD_BLEND_MS = 300;
inline FacePose faceBlendPose(const FacePose& a, const FacePose& b, float k) {
  if (k <= 0.0f) return a;
  if (k >= 1.0f) return b;
  const float e = k * k * (3.0f - 2.0f * k);
  const auto mix = [e](int16_t x, int16_t y) {
    return static_cast<int16_t>(lroundf(x + (y - x) * e));
  };
  FacePose p = b;
  p.eyeDx = mix(a.eyeDx, b.eyeDx);
  p.eyeDy = mix(a.eyeDy, b.eyeDy);
  p.pupilDx = mix(a.pupilDx, b.pupilDx);
  p.pupilDy = mix(a.pupilDy, b.pupilDy);
  p.eyeW = mix(a.eyeW, b.eyeW);
  p.eyeH = mix(a.eyeH, b.eyeH);
  p.bob = mix(a.bob, b.bob);
  p.lidPct = static_cast<uint8_t>(mix(a.lidPct, b.lidPct));
  p.lidTilt = static_cast<int8_t>(mix(a.lidTilt, b.lidTilt));
  p.smilePct = static_cast<uint8_t>(mix(a.smilePct, b.smilePct));
  p.mouthHalf = mix(a.mouthHalf, b.mouthHalf);
  p.mouthSag = mix(a.mouthSag, b.mouthSag);
  p.mouthOpen = mix(a.mouthOpen, b.mouthOpen);
  if (p.mouthOpen < FACE_MOUTH_THICK) p.mouthOpen = 0;
  p.blush = e < 0.5f ? a.blush : b.blush;
  p.closed = p.lidPct >= 97;
  return p;
}

// Taps on Pip (PRODUCT_GUIDELINES.md, The Face View). A single tap on the face
// view is for Pip, never for the timer: Pip looks at the owner, squints
// happily, blushes and hops. Taps within FACE_TAP_RUN_MS of each other build
// up - a bigger smile, then a giggle - and more than six inside
// FACE_TAP_FLOOD_MS earn a mock-cross squint before Pip settles.
//
// The record is a handful of times rather than a mood flag, and the reaction
// is a pure function of the time since the tap that set it, so a slide's
// frames and Pip's own agree and the host test can replay any moment.
enum class FaceReaction : uint8_t { None, Noticed, Happier, Giggle, Cross };
constexpr uint32_t FACE_TAP_RUN_MS = 4000;
constexpr uint32_t FACE_TAP_FLOOD_MS = 10000;
constexpr uint8_t FACE_TAP_FLOOD = 7;  // "more than six"
constexpr uint32_t FACE_REACT_MS = 1300;
constexpr uint32_t FACE_REACT_GIGGLE_MS = 1500;
constexpr uint32_t FACE_REACT_CROSS_MS = 1400;
// The look in and back out, and the blink the reaction ends on.
constexpr uint32_t FACE_REACT_IN_MS = 120;
constexpr uint32_t FACE_REACT_OUT_MS = 220;
constexpr uint32_t FACE_REACT_BLINK_MS = 190;
// The hop: a 2 px dip for 80 ms, then up and down again over 300.
constexpr uint32_t FACE_HOP_DIP_MS = 80;
constexpr uint32_t FACE_HOP_MS = 300;
constexpr int16_t FACE_HOP_DIP_PX = 2;
constexpr int16_t FACE_HOP_PX[3] = {4, 5, 5};

struct FaceTaps {
  uint32_t at[FACE_TAP_FLOOD];  // the most recent first
  uint8_t count;                // how many of at[] are real
  uint8_t level;                // 1-3 within a run, 0 before any
  FaceReaction reaction;
  uint32_t reactAt;
};

constexpr uint32_t faceReactionMs(FaceReaction r) {
  return r == FaceReaction::None    ? 0
         : r == FaceReaction::Giggle ? FACE_REACT_GIGGLE_MS
         : r == FaceReaction::Cross  ? FACE_REACT_CROSS_MS
                                     : FACE_REACT_MS;
}

// Records a tap at now and answers the reaction it earns. Rollover-safe: every
// comparison is a difference of two millis() values.
inline FaceReaction faceNoteTap(FaceTaps& t, uint32_t now) {
  const bool inRun = t.count > 0 && now - t.at[0] < FACE_TAP_RUN_MS;
  for (uint8_t i = FACE_TAP_FLOOD - 1; i > 0; --i) t.at[i] = t.at[i - 1];
  t.at[0] = now;
  if (t.count < FACE_TAP_FLOOD) ++t.count;
  t.level = inRun ? static_cast<uint8_t>(t.level < 3 ? t.level + 1 : 3) : 1;
  if (t.count == FACE_TAP_FLOOD &&
      now - t.at[FACE_TAP_FLOOD - 1] < FACE_TAP_FLOOD_MS) {
    // Enough. The record starts again, so the next tap is a fresh hello
    // rather than a second telling-off.
    t.count = 0;
    t.level = 0;
    t.reaction = FaceReaction::Cross;
  } else {
    t.reaction = t.level == 1   ? FaceReaction::Noticed
                 : t.level == 2 ? FaceReaction::Happier
                                : FaceReaction::Giggle;
  }
  t.reactAt = now;
  return t.reaction;
}

// The reaction laid over a pose, sinceTap ms after the tap that set it. Every
// shape is blended in and back out by one weight, so the reaction starts and
// ends on whatever Pip was doing; motion stays geometry and spends no colour.
inline FacePose faceReact(FacePose p, FaceReaction r, uint32_t sinceTap) {
  const uint32_t len = faceReactionMs(r);
  if (r == FaceReaction::None || sinceTap >= len) return p;
  const uint32_t t = sinceTap;
  float w = 1.0f;
  if (t < FACE_REACT_IN_MS) {
    const float k = 1.0f - static_cast<float>(t) / FACE_REACT_IN_MS;
    w = 1.0f - k * k * k;
  } else if (t > len - FACE_REACT_OUT_MS) {
    const float k = static_cast<float>(len - t) / FACE_REACT_OUT_MS;
    w = k * k * (3.0f - 2.0f * k);
  }
  const auto mix = [w](int16_t from, int16_t to) {
    return static_cast<int16_t>(lroundf(from + (to - from) * w));
  };
  // Looking at the owner: the pupils and the eyes come to the middle.
  p.pupilDx = mix(p.pupilDx, 0);
  p.pupilDy = mix(p.pupilDy, 0);
  p.eyeDx = mix(p.eyeDx, 0);
  p.eyeDy = mix(p.eyeDy, 0);
  uint8_t lidTo = 0;
  if (r == FaceReaction::Cross) {
    // Mock-cross: lids down and tilted in, the smile gone, the mouth a little
    // turned down, and a short shake of the head.
    lidTo = 30;
    p.lidTilt = static_cast<int8_t>(mix(p.lidTilt, 5));
    p.smilePct = static_cast<uint8_t>(mix(p.smilePct, 0));
    p.mouthHalf = mix(p.mouthHalf, 10);
    p.mouthSag = mix(p.mouthSag, -2);
    if (w > 0.5f) p.blush = false;
    if (t < 360) {
      p.eyeDx = static_cast<int16_t>(
          p.eyeDx + lroundf(2.0f * sinf(6.2831853f * t / 120.0f)));
    }
  } else {
    const uint8_t level = r == FaceReaction::Noticed ? 0 : r == FaceReaction::Happier ? 1 : 2;
    const uint8_t smile[3] = {34, 46, 52};
    const int16_t half[3] = {13, 15, 16};
    const int16_t sag[3] = {7, 8, 9};
    p.lidTilt = static_cast<int8_t>(mix(p.lidTilt, 0));
    if (smile[level] > p.smilePct) p.smilePct = static_cast<uint8_t>(mix(p.smilePct, smile[level]));
    p.mouthHalf = mix(p.mouthHalf, half[level]);
    p.mouthSag = mix(p.mouthSag, sag[level]);
    if (w > 0.5f) p.blush = true;
    // The hop, with its anticipation.
    float hop = 0.0f;
    if (t < FACE_HOP_DIP_MS) {
      hop = FACE_HOP_DIP_PX * static_cast<float>(t) / FACE_HOP_DIP_MS;
    } else if (t < FACE_HOP_DIP_MS + FACE_HOP_MS) {
      const float u = static_cast<float>(t - FACE_HOP_DIP_MS) / FACE_HOP_MS;
      hop = FACE_HOP_DIP_PX * (1.0f - u) - FACE_HOP_PX[level] * sinf(3.14159265f * u);
    }
    p.bob = static_cast<int16_t>(p.bob + lroundf(hop));
    if (r == FaceReaction::Giggle && t >= FACE_HOP_DIP_MS + FACE_HOP_MS) {
      // A small sideways wiggle that dies away.
      const uint32_t g = t - FACE_HOP_DIP_MS - FACE_HOP_MS;
      if (g < 640) {
        const float decay = 1.0f - g / 640.0f;
        p.eyeDx = static_cast<int16_t>(
            p.eyeDx + lroundf(3.0f * decay * sinf(6.2831853f * g / 130.0f)));
      }
    }
  }
  // The lids follow the weight, the scheduled blink included: a reaction holds
  // its look, and ends on a blink of its own, as people do in conversation.
  float lid = p.lidPct + (static_cast<float>(lidTo) - p.lidPct) * w;
  const float shut = faceBlinkCurve(
      static_cast<int32_t>(t) - static_cast<int32_t>(len - FACE_REACT_BLINK_MS - 10),
      FACE_REACT_BLINK_MS);
  lid = lid + (100.0f - lid) * shut;
  p.lidPct = static_cast<uint8_t>(lroundf(lid));
  p.closed = p.lidPct >= 97;
  return p;
}

// Cameos (PRODUCT_GUIDELINES.md, Cameos; DESIGN.md, Cameos). Pip steps in
// front of a screen for a moment when something happens to the cube, then
// hands the glass to the screen that was owed it. A cameo is a timed phase
// drawn in front of that screen, not a state: the screen behind is already
// live, and nothing underneath waits for it.
enum class Cameo : uint8_t {
  None,
  Celebrating,  // a Pomodoro complete, and a new mark with it
  PickedUp,     // surprised, then the paused screen
  Turned,       // surprised, then that side's timer
  Nod,          // a session started; the timer is already running
  Yawn,         // a break complete: a stretch and a yawn
  Glance,       // a reminder arriving
  Tired,        // the battery falling under the low line
  Proud,        // the session summary
  PluggedIn,    // external power arriving: a contented squint
};
constexpr uint32_t cameoMs(Cameo c) {
  return c == Cameo::Celebrating ? 1500
       : c == Cameo::PickedUp    ? 600
       : c == Cameo::Turned      ? 500
       : c == Cameo::Nod         ? 700
       : c == Cameo::Yawn        ? 1200
       : c == Cameo::Glance      ? 900
       : c == Cameo::Tired       ? 1500
       : c == Cameo::Proud       ? 1500
       : c == Cameo::PluggedIn   ? 1200
                                 : 0;
}
constexpr uint32_t CAMEO_MAX_MS = 1500;
// Settings -> Appearance -> Buddy cameos, off. DeviceConfig::buddyFlags.
constexpr uint32_t BUDDY_NO_CAMEOS = 0x01;
// Settings -> Power -> When plugged in, Same as on battery. It shares the word
// rather than taking a schema of its own: it is the other half of how lively
// the cube is allowed to be. See powerProfileFor().
constexpr uint32_t BUDDY_SAME_ON_USB = 0x02;
constexpr uint32_t BUDDY_FLAGS_KNOWN = BUDDY_NO_CAMEOS | BUDDY_SAME_ON_USB;
static_assert(cameoMs(Cameo::Celebrating) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Yawn) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Tired) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Proud) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::PluggedIn) <= CAMEO_MAX_MS,
              "no cameo lasts longer than 1.5 seconds");
// A cameo pops in already awake, rather than opening its eyes as a view does:
// its pose is taken this far into Pip's own schedule.
constexpr uint32_t CAMEO_AWAKE_MS = 2000;
constexpr uint32_t CAMEO_IN_MS = 90;
constexpr uint32_t CAMEO_OUT_MS = 150;

// Pip in a cameo, t ms in. Each is a set of target shapes blended over the
// pose beneath by one weight, plus a little motion of its own - geometry only,
// so no cameo spends a colour the face view has not.
inline FacePose faceCameoPose(Cameo c, uint32_t t, FaceMood mood) {
  FacePose p = facePoseAt(CAMEO_AWAKE_MS + t, mood);
  const uint32_t len = cameoMs(c);
  if (c == Cameo::None || t >= len) return p;
  float w = 1.0f;
  if (t < CAMEO_IN_MS) {
    const float k = 1.0f - static_cast<float>(t) / CAMEO_IN_MS;
    w = 1.0f - k * k;
  } else if (t > len - CAMEO_OUT_MS) {
    const float k = static_cast<float>(len - t) / CAMEO_OUT_MS;
    w = k * k * (3.0f - 2.0f * k);
  }
  const auto mix = [w](int16_t from, int16_t to) {
    return static_cast<int16_t>(lroundf(from + (to - from) * w));
  };
  const float pi = 3.14159265f;
  int16_t lidTo = 0, tiltTo = 0, smileTo = 0, halfTo = p.mouthHalf, sagTo = p.mouthSag;
  int16_t lookX = 0, lookY = 0, grow = 0, bob = 0, openTo = 0;
  bool blush = false;
  switch (c) {
    case Cameo::Celebrating:
      smileTo = 52; halfTo = 16; sagTo = 9; blush = true;
      // Two bounces, the second smaller.
      if (t < 1000) {
        const float u = static_cast<float>(t % 500) / 500.0f;
        bob = static_cast<int16_t>(-lroundf((t < 500 ? 5.0f : 3.0f) * sinf(pi * u)));
      }
      break;
    case Cameo::PickedUp:
    case Cameo::Turned:
      // Eyes wide, the mouth a small o, and a start.
      grow = 4; halfTo = 8; sagTo = 0; openTo = 17;
      if (t < 260) bob = static_cast<int16_t>(-lroundf(3.0f * sinf(pi * t / 260.0f)));
      break;
    case Cameo::Nod:
      lidTo = 10; smileTo = 24; halfTo = 12; sagTo = 6;
      if (t < 380) bob = static_cast<int16_t>(lroundf(4.0f * sinf(pi * t / 380.0f)));
      break;
    case Cameo::Yawn:
      // Eyes squeezed shut and the mouth wide and deep while Pip stretches up,
      // then open again for the last third.
      halfTo = 10; sagTo = 0;
      if (t >= 120 && t < 820) {
        lidTo = 100;
        openTo = 22;
      }
      if (t < 820) bob = static_cast<int16_t>(-lroundf(2.0f * sinf(pi * t / 820.0f)));
      break;
    case Cameo::Glance:
      // Down at the card as it arrives, and back.
      lookY = t < 600 ? 6 : 0;
      lookX = t < 600 ? 3 : 0;
      break;
    case Cameo::Tired:
      lidTo = 45; tiltTo = -3; halfTo = 9; sagTo = 0;
      // One long, slow blink.
      if (t >= 700 && t < 1150) lidTo = static_cast<int16_t>(
          45 + lroundf(55.0f * faceBlinkCurve(static_cast<int32_t>(t - 700), 450)));
      break;
    case Cameo::Proud:
      lidTo = 15; tiltTo = -1; smileTo = 40; halfTo = 14; sagTo = 7; blush = true;
      bob = -2;  // chin up
      break;
    case Cameo::PluggedIn:
      // Eyes narrowed to a smile and a little settle, as a cat into a warm
      // spot: down, and back up for the last third.
      lidTo = 42; tiltTo = 0; smileTo = 44; halfTo = 13; sagTo = 6; blush = true;
      if (t < 800) bob = static_cast<int16_t>(lroundf(2.0f * sinf(pi * t / 800.0f)));
      break;
    case Cameo::None:
      break;
  }
  p.pupilDx = mix(p.pupilDx, lookX);
  p.pupilDy = mix(p.pupilDy, lookY);
  p.eyeDx = mix(p.eyeDx, 0);
  p.eyeDy = mix(p.eyeDy, 0);
  p.eyeW = mix(p.eyeW, static_cast<int16_t>(p.eyeW + grow));
  p.eyeH = mix(p.eyeH, static_cast<int16_t>(p.eyeH + grow + grow / 2));
  p.bob = static_cast<int16_t>(p.bob + lroundf(bob * w));
  p.lidPct = static_cast<uint8_t>(mix(p.lidPct, lidTo));
  p.lidTilt = static_cast<int8_t>(mix(p.lidTilt, tiltTo));
  p.smilePct = static_cast<uint8_t>(mix(p.smilePct, smileTo));
  p.mouthHalf = mix(p.mouthHalf, halfTo);
  p.mouthSag = mix(p.mouthSag, sagTo);
  p.mouthOpen = mix(0, openTo);
  // Below a few pixels an oval is only a fat stroke; the stroke stands in.
  if (p.mouthOpen < FACE_MOUTH_THICK) p.mouthOpen = 0;
  if (w > 0.5f) p.blush = blush;
  p.closed = p.lidPct >= 97;
  return p;
}

// The furthest any lit pixel of a pose sits from the centre of the glass, glow
// included. An eye is a capsule - a vertical segment swept by a disc - so its
// furthest point is an end of the segment plus the radius; the mouth's is an
// end of its stroke plus the cap and the glow, or the bottom of its bow.
inline float facePoseReach(const FacePose& p) {
  const float r = p.eyeW / 2.0f + FACE_GLOW_REACH;
  const float half = p.eyeH / 2.0f - p.eyeW / 2.0f;
  const float cx = 120.0f - FACE_EYE_GAP / 2.0f + p.eyeDx;  // the left eye,
  const float cxR = 120.0f + FACE_EYE_GAP / 2.0f + p.eyeDx;  // the right
  const float cy = FACE_EYE_CY + p.eyeDy + p.bob;
  float worst = 0.0f;
  const float ends[2] = {cy - (half > 0 ? half : 0), cy + (half > 0 ? half : 0)};
  const float xs[2] = {cx, cxR};
  for (float ey : ends) {
    for (float ex : xs) {
      const float d = sqrtf((ex - 120.0f) * (ex - 120.0f) + (ey - 120.0f) * (ey - 120.0f)) + r;
      if (d > worst) worst = d;
    }
  }
  const float cap = FACE_MOUTH_THICK / 2.0f + FACE_GLOW_REACH;
  const float my = FACE_MOUTH_CY + p.bob / 2.0f;
  const float endD = sqrtf(static_cast<float>(p.mouthHalf * p.mouthHalf) +
                           (my - 120.0f) * (my - 120.0f)) + cap;
  const float bowD = my + (p.mouthOpen > 0 ? p.mouthOpen / 2.0f + FACE_GLOW_REACH
                                           : (p.mouthSag > 0 ? p.mouthSag : 0) + cap) -
                     120.0f;
  if (endD > worst) worst = endD;
  if (bowD > worst) worst = bowD;
  return worst;
}

// ---------------------------------------------------------------------------
// Colour interchange
// ---------------------------------------------------------------------------
// Activity colours are stored as RGB565 because that is what the panel takes,
// but the web form edits them as a 24-bit CSS hex value and the dashboard needs
// the same value to tint its cards. One conversion pair serves both, so the
// cube and the browser cannot disagree about what a side looks like.
//
// The expansion replicates each channel's high bits into its low ones rather
// than shifting in zeros, so full scale stays full scale (0x1F -> 0xFF, not
// 0xF8) and rgb565ToHex24 -> hex24ToRgb565 is exactly the identity.

constexpr uint32_t rgb565ToHex24(uint16_t colour) {
  const uint32_t r5 = (colour >> 11) & 0x1F;
  const uint32_t g6 = (colour >> 5) & 0x3F;
  const uint32_t b5 = colour & 0x1F;
  return (((r5 << 3) | (r5 >> 2)) << 16) | (((g6 << 2) | (g6 >> 4)) << 8) |
         ((b5 << 3) | (b5 >> 2));
}

constexpr uint16_t hex24ToRgb565(uint32_t hex) {
  return static_cast<uint16_t>(((((hex >> 16) & 0xFF) >> 3) << 11) |
                               ((((hex >> 8) & 0xFF) >> 2) << 5) |
                               ((hex & 0xFF) >> 3));
}

// ---------------------------------------------------------------------------
// Daily focus statistics
// ---------------------------------------------------------------------------
// The standby face carries two figures: tracked work today, and the run of
// consecutive days with work behind it. Both are questions about local calendar
// days rather than about elapsed seconds, so a day is identified by its civil
// date instead of by dividing a difference by 86400. Under the default
// Europe/London zone that division is wrong twice a year - one day is 23 hours
// long and another 25 - which would file a late-evening session under the wrong
// date and break a streak for a reason nothing on the glass could explain.

// Days since 1970-01-01 in the proleptic Gregorian calendar, after Howard
// Hinnant's days_from_civil. month is 1-12 and day is 1-31 as printed, not as
// struct tm holds them.
constexpr int32_t civilDayNumber(int32_t year, int32_t month, int32_t day) {
  const int32_t shifted = year - (month <= 2 ? 1 : 0);
  const int32_t era = (shifted >= 0 ? shifted : shifted - 399) / 400;
  const int32_t yearOfEra = shifted - era * 400;                     // [0, 399]
  const int32_t dayOfYear =
      (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;      // [0, 365]
  const int32_t dayOfEra =
      yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + dayOfEra - 719468;
}

// How far back a streak may reach. This used to be the retention period plus
// slack, because a record older than ninety days did not exist to be counted.
// With history kept until the partition fills, the bound is no longer the file
// but the day array the scan fills: one uint32_t per day, which is why the
// window is a deliberate figure rather than "all of it". A year and five weeks
// outlasts any streak an owner is realistically holding, and the array it
// implies is 1.6 KB - small enough to keep, too large to leave on the loop
// task's stack, so focusSummary() holds it statically.
constexpr uint16_t STREAK_WINDOW_DAYS = 400;

// A day joins the streak once it holds a minute of tracked work. Without a
// floor, a cube knocked onto a side for twenty seconds would carry a streak
// through a day with no focus in it at all.
constexpr uint32_t STREAK_MIN_SECONDS = 60;

// daySeconds[0] is today, [1] yesterday, and so on. The count starts at today
// when today already qualifies and at yesterday when it does not: a streak that
// reset to zero every midnight would read "no streak" all morning, which is the
// hour it is least true.
constexpr uint16_t streakLength(const uint32_t* daySeconds, uint16_t count,
                                uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr || count == 0) return 0;
  uint16_t index = daySeconds[0] >= minimum ? 0 : 1;
  uint16_t days = 0;
  while (index < count && daySeconds[index] >= minimum) {
    ++days;
    ++index;
  }
  return days;
}

// summary.json's per-side figures (A05), tallied inside focusSummary()'s own
// day-share callback so they come out of the pass that makes the streak and
// the glass's "today": one fold, one set of day boundaries, and a side's
// minutes can never disagree with the day they are part of. back is days
// before today, as in daySeconds; weekBack is how many days of this week have
// gone before today (daysIntoWeek()), so the week reaches back to its own
// first day, Monday or Sunday as the owner chose. Sides outside 1-4 carry no
// activity and are not tallied.
struct SideWorkTally {
  uint32_t today[4] = {0, 0, 0, 0};
  uint32_t week[4] = {0, 0, 0, 0};
};

inline void tallySideWork(SideWorkTally& tally, int64_t side, int32_t back,
                          uint8_t weekBack, uint32_t seconds) {
  if (side < 1 || side > 4 || back < 0) return;
  const uint8_t i = static_cast<uint8_t>(side - 1);
  if (back == 0) tally.today[i] += seconds;
  if (back <= static_cast<int32_t>(weekBack)) tally.week[i] += seconds;
}

// This week's tracked work from the same day array: today and the weekBack
// days before it.
inline uint32_t weekSecondsFromDays(const uint32_t* daySeconds, uint16_t count,
                                    uint8_t weekBack) {
  if (daySeconds == nullptr) return 0;
  uint64_t total = 0;
  for (uint16_t i = 0; i < count && i <= weekBack; ++i) total += daySeconds[i];
  return total > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(total);
}

// Room for the widest line either helper below can produce.
constexpr size_t STAT_TEXT_SIZE = 28;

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

// The wording of the two stat rows, kept here rather than inline in the
// renderer so the host tests cover the boundaries the eye would miss: the hour
// that has no minutes with it, and the day with nothing on it yet.
inline void focusTodayText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const unsigned long minutes = seconds / 60UL;
  if (minutes == 0) {
    snprintf(out, size, "No focus yet today");
  } else if (minutes < 60) {
    snprintf(out, size, "%lum focused today", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh focused today", minutes / 60);
  } else {
    snprintf(out, size, "%luh %lum focused today", minutes / 60, minutes % 60);
  }
}

// The same figure in the shorter wording larger text uses. "focused today" at
// 12 pt is wider than any row of the circle can give (256 px for the widest
// day), so the larger face says "today" and leaves the rest to the eye: the
// row it sits in is still the figure under the clock.
inline void focusTodayShortText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const unsigned long minutes = seconds / 60UL;
  if (minutes == 0) {
    snprintf(out, size, "None yet today");
  } else if (minutes < 60) {
    snprintf(out, size, "%lum today", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh today", minutes / 60);
  } else {
    snprintf(out, size, "%luh %lum today", minutes / 60, minutes % 60);
  }
}

// ---------------------------------------------------------------------------
// The Wi-Fi mark's bars (1.2.1)
// ---------------------------------------------------------------------------
// Standby's connection mark is the usual Wi-Fi fan: a dot and two arcs. Online,
// how many of the three are lit says how well the cube hears its network -
// worth knowing on a desk at the edge of a router's reach, where the dashboard
// will be slow before it is gone. Zero is offline, which draws its own shape.
//
// The thresholds are the conventional ones for 2.4 GHz: -60 dBm and better is a
// strong link, -72 still a usable one. A level is left only once the reading
// is WIFI_BARS_HYSTERESIS_DB past its threshold, because RSSI wanders a few dB
// from one sample to the next and a mark that flickered between two and three
// arcs on the calm face would be the only thing on it moving.
constexpr int32_t WIFI_BARS_STRONG_DBM = -60;
constexpr int32_t WIFI_BARS_FAIR_DBM = -72;
constexpr int32_t WIFI_BARS_HYSTERESIS_DB = 4;

constexpr uint8_t wifiBarsFor(int32_t rssi) {
  return rssi >= WIFI_BARS_STRONG_DBM ? 3 : rssi >= WIFI_BARS_FAIR_DBM ? 2 : 1;
}

// shown is the level on the glass now (0 when offline or unknown). A reading
// of 0 dBm or above is the driver's "no reading", not a perfect link.
inline uint8_t wifiSignalBars(bool connected, int32_t rssi, uint8_t shown) {
  if (!connected) return 0;
  if (rssi >= 0) return shown >= 1 && shown <= 3 ? shown : 1;
  if (shown < 1 || shown > 3) return wifiBarsFor(rssi);
  // Up only when a reading H dB weaker would still earn the higher level, and
  // down only when one H dB stronger would still fall short of the current.
  const uint8_t up = wifiBarsFor(rssi - WIFI_BARS_HYSTERESIS_DB);
  if (up > shown) return up;
  const uint8_t down = wifiBarsFor(rssi + WIFI_BARS_HYSTERESIS_DB);
  if (down < shown) return down;
  return shown;
}

// ---------------------------------------------------------------------------
// The day ring: today's work against the daily targets (schema 20)
// ---------------------------------------------------------------------------
// The standby rim, the menu's Today entry and the Sides page all read the day
// the same way, so the arithmetic is here and host-tested once.
//
// Only a COUNTED side takes part: one that is enabled and whose daily target is
// switched on. A disabled side can never move its target, and a side whose
// target is off has asked to be left out of the day; counting either would
// keep the ring from ever closing.
//
// Each counted side owns the quarter of the ring beside its own wall - side 2's
// at twelve in the reference pose, side 3's at three, side 4's at six and side
// 1's at nine - and fills it clockwise from the quarter's start with its work
// today against its own target, capped at the quarter's end. Quarters rather
// than slots in proportion to the targets (as before 1.2.1), because the
// colour then sits next to the face that earns it: a glance at the orange
// stretch is a glance at the orange wall. The proportions are the Sides page's
// to show. Work past one side's target does not spill into the next quarter: a
// closed quarter says that side's target was met, which is the meaning
// DESIGN.md 6 gives a filled ring. A side not counted leaves its quarter as bare track.
//
// topSide is the side whose wall is above the glass as the screen is drawn -
// sideAtGlassTop() works it out from the panel's turn - so the quarters stay
// beside their walls whichever wall the cube stands on.
//
// Fractions of a whole turn, from twelve clockwise. The quarter at twelve
// starts before it, at -0.125. filled == start is a quarter with nothing in it
// yet.
struct DayRing {
  uint8_t counted = 0;       // sides with a target in the day
  uint8_t met = 0;           // of those, sides at or past their target
  uint32_t targetMinutes = 0;
  // Work on the counted sides, NOT capped: the menu says "5h 10m of 4h" when
  // the day ran over, which is the truth the owner asked for.
  uint32_t countedSeconds = 0;
  float start[4] = {0, 0, 0, 0};
  float end[4] = {0, 0, 0, 0};
  float filled[4] = {0, 0, 0, 0};
};

constexpr bool dailyTargetCounted(bool enabled, uint32_t offMask,
                                  uint8_t side) {
  return enabled && side >= 1 && side <= 4 &&
         ((offMask >> (side - 1)) & 1U) == 0;
}

// The four walls clockwise round the glass from the top in the reference pose:
// 2 above, 3 right, 4 below, 1 left. A side's place in that cycle.
constexpr uint8_t wallClockPlace(uint8_t side) {
  return side == 2 ? 0 : side == 3 ? 1 : side == 4 ? 2 : 3;
}

constexpr uint8_t oppositeWall(uint8_t side) {
  return side == 1 ? 3 : side == 3 ? 1 : side == 2 ? 4 : 2;
}

// The wall above the glass as the screen is drawn at this turn. The wall the
// cube stands on is the one whose calibrated turn is the panel's turn now, and
// the top is the wall opposite it. A turn no wall owns, or one two walls claim
// (a cube calibrated badly, or not yet), falls back to the reference pose.
inline uint8_t sideAtGlassTop(const uint8_t sideRotation[4], uint8_t rotation) {
  uint8_t below = 0;
  for (uint8_t side = 1; side <= 4; ++side) {
    if ((sideRotation[side - 1] & 0x03) != (rotation & 0x03)) continue;
    if (below != 0) return 2;
    below = side;
  }
  return below == 0 ? 2 : oppositeWall(below);
}

inline DayRing dayRing(const uint32_t todaySeconds[4],
                       const uint16_t targetMinutes[4], uint8_t countedMask,
                       uint8_t topSide = 2) {
  DayRing ring;
  if (topSide < 1 || topSide > 4) topSide = 2;
  for (uint8_t i = 0; i < 4; ++i) {
    if (((countedMask >> i) & 1U) == 0 || targetMinutes[i] == 0) continue;
    ++ring.counted;
    ring.targetMinutes += targetMinutes[i];
    ring.countedSeconds += todaySeconds[i];
    const uint32_t slotSeconds = static_cast<uint32_t>(targetMinutes[i]) * 60UL;
    const bool met = todaySeconds[i] >= slotSeconds;
    if (met) ++ring.met;
    const uint8_t place = static_cast<uint8_t>(
        (wallClockPlace(static_cast<uint8_t>(i + 1)) + 4 -
         wallClockPlace(topSide)) & 0x03);
    ring.start[i] = place * 0.25f - 0.125f;
    ring.end[i] = ring.start[i] + 0.25f;
    // Met is the quarter's end exactly, so rounding cannot leave a hairline of
    // track showing on a ring whose every target is met.
    ring.filled[i] =
        met ? ring.end[i]
            : ring.start[i] + 0.25f * static_cast<float>(todaySeconds[i]) /
                                  static_cast<float>(slotSeconds);
  }
  return ring;
}

// A side's share of the day's total target, as a whole percentage: the figure
// beside each side's ring on the Sides page. Rounded to nearest, so three
// equal targets read 33% each rather than one of them owning the remainder.
constexpr uint8_t targetSharePercent(uint32_t minutes, uint32_t totalMinutes) {
  return totalMinutes == 0 || minutes > totalMinutes
             ? 0
             : static_cast<uint8_t>((minutes * 200UL + totalMinutes) /
                                    (totalMinutes * 2UL));
}

// Minutes as the glass writes a span: "45m", "2h", "3h 10m".
inline void minutesSpanText(uint32_t minutes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (minutes < 60) {
    snprintf(out, size, "%lum", static_cast<unsigned long>(minutes));
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh", static_cast<unsigned long>(minutes / 60));
  } else {
    snprintf(out, size, "%luh %lum", static_cast<unsigned long>(minutes / 60),
             static_cast<unsigned long>(minutes % 60));
  }
}

// The menu's Today entry: the value row and the hint row under it. With
// targets counted it is today's work on those sides against their total and
// how many were met; with none, the day's work alone - the entry still answers
// the question its name asks.
constexpr size_t TODAY_TEXT_SIZE = 28;
inline void todayMenuText(const DayRing& ring, uint32_t allSeconds,
                          char* value, size_t valueSize, char* hint,
                          size_t hintSize) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  char work[12] = {};
  if (ring.counted == 0) {
    minutesSpanText(allSeconds / 60UL, work, sizeof(work));
    snprintf(value, valueSize, "%s today", work);
    snprintf(hint, hintSize, "No daily targets");
    return;
  }
  char target[12] = {};
  minutesSpanText(ring.countedSeconds / 60UL, work, sizeof(work));
  minutesSpanText(ring.targetMinutes, target, sizeof(target));
  snprintf(value, valueSize, "%s of %s", work, target);
  if (ring.counted == 1) {
    snprintf(hint, hintSize, ring.met ? "Target met" : "Target not met yet");
  } else {
    snprintf(hint, hintSize, "%u of %u targets met",
             static_cast<unsigned>(ring.met),
             static_cast<unsigned>(ring.counted));
  }
}

// A press on Today steps through the work sides, one at a time, and back to
// the day: page 0 is the day as todayMenuText() reads it, and pages 1 to 4 are
// the sides of those numbers. Only the enabled sides are visited - a disabled
// side has no work to report - and a counted side reads against its own
// target, so the owner can see which of "2 of 3 targets met" is the one still
// open. A side with no target says so rather than being skipped: its time is
// still the day's work.
//
// The next page after `page`, wrapping to the day after the last enabled side.
// With none enabled there is nothing to step to, and the day stays.
constexpr uint8_t TODAY_DAY_PAGE = 0;
inline uint8_t nextTodayPage(uint8_t page, uint8_t enabledMask) {
  for (uint8_t side = page + 1; side <= 4; ++side) {
    if ((enabledMask >> (side - 1)) & 1U) return side;
  }
  return TODAY_DAY_PAGE;
}

// One side's page: its work today, against its target when it is counted, and
// whether that target is met.
inline void todaySideText(uint32_t seconds, uint16_t targetMinutes,
                          bool counted, char* value, size_t valueSize,
                          char* hint, size_t hintSize) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  char work[12] = {};
  minutesSpanText(seconds / 60UL, work, sizeof(work));
  if (!counted || targetMinutes == 0) {
    snprintf(value, valueSize, "%s today", work);
    snprintf(hint, hintSize, "No daily target");
    return;
  }
  char target[12] = {};
  minutesSpanText(targetMinutes, target, sizeof(target));
  snprintf(value, valueSize, "%s of %s", work, target);
  snprintf(hint, hintSize, "%s",
           seconds >= static_cast<uint32_t>(targetMinutes) * 60UL
               ? "Target met"
               : "Target not met yet");
}

// The history page's day heading says the same thing as the Today entry, in a
// sentence's lower case because it follows the day's figure after a dot. A
// past day is over, so its unmet target is "not met" rather than "not met
// yet"; today's still has time, and says so.
inline void dayTargetsText(const DayRing& ring, bool today, char* out,
                           size_t size) {
  if (out == nullptr || size == 0) return;
  out[0] = '\0';
  if (ring.counted == 0) return;
  if (ring.counted == 1) {
    snprintf(out, size, "%s", ring.met ? "target met"
                              : today  ? "target not met yet"
                                       : "target not met");
  } else if (ring.met == ring.counted) {
    snprintf(out, size, "all %u targets met", static_cast<unsigned>(ring.counted));
  } else {
    snprintf(out, size, "%u of %u targets met%s", static_cast<unsigned>(ring.met),
             static_cast<unsigned>(ring.counted), today ? " so far" : "");
  }
}

// A session's strip on the history page: its span from start to end, with
// each timer where it ran. Sessions get a strip rather than a ring because a
// ring is a target filling (DESIGN.md 6) and a session has no target - a
// session ring would read "finished" at its end whatever happened in it.
//
// The timers are kept as they stream past, before the session record that
// gives the span arrives, so they are held as absolute times and placed only
// once the span is known. The array is fixed: sixteen is eight Pomodoros and
// their breaks, four hours of the commonest shape, and past that the two
// neighbours whose joined span is shortest are merged - the least visible
// change to the drawing - taking the kind of the longer. Nothing is dropped,
// so the strip's ends stay where the session's first and last timers were.
constexpr uint8_t SESSION_STRIP_MAX = 16;
constexpr uint8_t STRIP_BREAK = 0;  // kind for a break; 1 to 4 are sides

struct StripSegment {
  int64_t start = 0;
  uint32_t duration = 0;
  uint8_t kind = STRIP_BREAK;
};

struct SessionStrip {
  uint8_t count = 0;
  StripSegment segment[SESSION_STRIP_MAX];
};

inline void addStripSegment(SessionStrip& strip, int64_t start,
                            uint32_t duration, uint8_t kind) {
  if (start <= 0 || duration == 0) return;  // Nowhere to draw it.
  if (strip.count == SESSION_STRIP_MAX) {
    uint8_t best = 0;
    int64_t bestSpan = INT64_MAX;
    for (uint8_t i = 0; i + 1 < strip.count; ++i) {
      const StripSegment& a = strip.segment[i];
      const StripSegment& b = strip.segment[i + 1];
      const int64_t from = a.start < b.start ? a.start : b.start;
      const int64_t aEnd = a.start + a.duration, bEnd = b.start + b.duration;
      const int64_t span = (aEnd > bEnd ? aEnd : bEnd) - from;
      if (span < bestSpan) {
        bestSpan = span;
        best = i;
      }
    }
    StripSegment& a = strip.segment[best];
    const StripSegment& b = strip.segment[best + 1];
    const int64_t from = a.start < b.start ? a.start : b.start;
    const int64_t aEnd = a.start + a.duration, bEnd = b.start + b.duration;
    const int64_t to = aEnd > bEnd ? aEnd : bEnd;
    if (b.duration > a.duration) a.kind = b.kind;
    a.start = from;
    a.duration = static_cast<uint32_t>(to - from);
    for (uint8_t i = best + 1; i + 1 < strip.count; ++i) {
      strip.segment[i] = strip.segment[i + 1];
    }
    --strip.count;
  }
  StripSegment& added = strip.segment[strip.count++];
  added.start = start;
  added.duration = duration;
  added.kind = kind;
}

// Where a segment sits along its session, in thousandths of the span, clamped
// to it: a recovered timer can be stamped a second either side of its session.
struct StripSpan {
  uint16_t left = 0;
  uint16_t width = 0;
};

inline StripSpan stripSpan(int64_t sessionStart, uint32_t sessionDuration,
                           const StripSegment& segment) {
  StripSpan span;
  if (sessionStart <= 0 || sessionDuration == 0) return span;
  const int64_t end = sessionStart + sessionDuration;
  int64_t from = segment.start, to = segment.start + segment.duration;
  if (from < sessionStart) from = sessionStart;
  if (to > end) to = end;
  if (to <= from) return span;
  span.left = static_cast<uint16_t>((from - sessionStart) * 1000 / sessionDuration);
  // From the rounded ends rather than the rounded length, so two timers that
  // touch are drawn touching.
  const uint16_t right =
      static_cast<uint16_t>((to - sessionStart) * 1000 / sessionDuration);
  span.width = right > span.left ? static_cast<uint16_t>(right - span.left) : 1;
  return span;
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

// Recovery when the home network goes away. The setup access point used to come
// up on the first missed retry and stay up, with the station retrying every 30
// seconds beside it, for as long as the router was gone - a week's holiday with
// the cube left on the desk was a week of continuous listening and an open
// setup network nobody was using. Now the access point gets a window, renewed
// while a phone is joined to it; once the window passes with nobody there, the
// radio goes off and the station is tried once every fifteen minutes, for long
// enough to associate. The cube's menu can start a fresh window at any time.
constexpr uint32_t RECOVERY_WINDOW_MS = 10UL * 60UL * 1000UL;
constexpr uint32_t RECOVERY_BACKOFF_MS = 15UL * 60UL * 1000UL;
// A cold radio has to start, scan and associate. 45 s covers two networks, a
// slow router and the core's own first retry with room to spare; more networks
// lengthen it by a stage each (recoveryAttemptMs()).
constexpr uint32_t RECOVERY_ATTEMPT_MS = 45000UL;

constexpr bool recoveryWindowOver(uint32_t sinceWindowStart, bool clientJoined) {
  return !clientJoined && sinceWindowStart >= RECOVERY_WINDOW_MS;
}

// During back-off the radio is on only while an attempt runs -
// recoveryAttemptRunning(), beside the stage timings further down, since its
// length now depends on how many networks there are to try. The retry itself
// is due when that has been false for the rest of the back-off period.
constexpr bool recoveryRetryDue(uint32_t sinceAttempt) {
  return sinceAttempt >= RECOVERY_BACKOFF_MS;
}

// How many of the last `window` days, today included, cleared the floor. The
// gentler half of the streak row: a streak is all or nothing, so one missed
// Saturday used to turn "9 day streak" into "No streak yet" on Monday morning -
// a line that scolds the owner who just had their best fortnight.
constexpr uint8_t STREAK_WEEK_DAYS = 7;

constexpr uint8_t daysWithFocus(const uint32_t* daySeconds, uint16_t count,
                                uint8_t window = STREAK_WEEK_DAYS,
                                uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr) return 0;
  uint8_t days = 0;
  for (uint16_t index = 0; index < count && index < window; ++index) {
    if (daySeconds[index] >= minimum) ++days;
  }
  return days;
}

// A streak is only named once it is long enough to be worth protecting. Below
// that the row reports the week instead, which says the same thing for a new
// owner ("2 of last 7 days") and something kinder after a gap ("6 of last 7
// days" rather than "No streak yet").
constexpr uint16_t STREAK_NAMED_FROM = 3;

inline void focusStreakText(uint16_t streak, uint8_t week, char* out,
                            size_t size) {
  if (out == nullptr || size == 0) return;
  if (streak >= STREAK_NAMED_FROM) {
    snprintf(out, size, "%u day streak", static_cast<unsigned>(streak));
  } else if (week > 0) {
    snprintf(out, size, "%u of last %u days", static_cast<unsigned>(week),
             static_cast<unsigned>(STREAK_WEEK_DAYS));
  } else {
    snprintf(out, size, "No focus this week");
  }
}

// How full the history partition may get before the cube starts asking for a
// backup. History is no longer dropped at ninety days, which removes a silent
// and undated loss of the oldest records but gives the store an end it did not
// have before. An end that arrives unannounced is the worse failure of the two,
// so the warning is deliberately early: at 80% a daily owner still has weeks to
// export, where a threshold set at 95% would leave days.
constexpr uint8_t STORAGE_WARN_PERCENT = 80;

// Floored, so the figure never claims ground the store has not lost yet, and
// 100 is reserved for a partition with genuinely nothing left: a reading that
// rounded 99.6% up to full would present a working cube as a stopped one.
constexpr uint8_t storagePercentUsed(uint32_t usedBytes, uint32_t totalBytes) {
  if (totalBytes == 0) return 0;
  if (usedBytes >= totalBytes) return 100;
  return static_cast<uint8_t>((static_cast<uint64_t>(usedBytes) * 100ULL) /
                              totalBytes);
}

// A store whose size could not be read is not near full - it is unknown, and
// the caller reports that as a fault rather than as room to spare. Deciding it
// here would turn an unreadable partition into a reassuring 0%.
constexpr bool storageNearFull(uint32_t usedBytes, uint32_t totalBytes) {
  return totalBytes != 0 &&
         storagePercentUsed(usedBytes, totalBytes) >= STORAGE_WARN_PERCENT;
}

// Frames whole {...} objects out of a byte stream, for importing an export back
// onto a cube.
//
// It has to be a state machine rather than a split on newlines, for two
// reasons. The JSON export is one long line, so there are no newlines to split
// on; and the browser hands the file over in chunks whose boundaries fall
// wherever the network put them, so a record is routinely cut in half between
// two calls. Counting braces survives both.
//
// String-aware, and that is the part worth testing rather than eyeballing: an
// activity name is the owner's own text, so a name containing a brace must not
// be read as structure, a quote inside one must not end the string early, and a
// backslash before that quote must not be read as escaping it when it was
// itself escaped.
enum class FrameStep : uint8_t {
  Skip,    // Between records. The caller is holding nothing.
  Begin,   // Opened a record: start the buffer with this byte.
  Inside,  // Part of the record: append this byte.
  End      // Closed the record: append this byte, then take the buffer.
};

struct JsonObjectFramer {
  uint16_t depth = 0;
  bool inString = false;
  bool escaped = false;

  void reset() {
    depth = 0;
    inString = false;
    escaped = false;
  }

  constexpr FrameStep feed(char c) {
    if (depth == 0) {
      if (c != '{') return FrameStep::Skip;
      depth = 1;
      inString = false;
      escaped = false;
      return FrameStep::Begin;
    }
    if (escaped) {
      // Whatever this byte is, it was spoken for by the backslash before it -
      // including a backslash, which is why the flag is cleared rather than
      // toggled.
      escaped = false;
      return FrameStep::Inside;
    }
    if (c == '\\') {
      escaped = true;
      return FrameStep::Inside;
    }
    if (c == '"') {
      inString = !inString;
      return FrameStep::Inside;
    }
    if (inString) return FrameStep::Inside;
    if (c == '{') {
      ++depth;
      return FrameStep::Inside;
    }
    if (c == '}') {
      --depth;
      return depth == 0 ? FrameStep::End : FrameStep::Inside;
    }
    return FrameStep::Inside;
  }
};

static_assert(elapsedMs(4U, UINT32_MAX - 5U, 10U),
              "millis rollover arithmetic must remain unsigned");
static_assert(timerDisplaySeconds(500U, 1500U) == 1U,
              "countdowns must round partial seconds up");
static_assert(dominantAxis(0.1f, -0.9f, 0.2f) == -2,
              "orientation axis selection changed unexpectedly");
static_assert(nextConfigSchemaVersion(3) == 4 &&
                  nextConfigSchemaVersion(4) == 5 &&
                  nextConfigSchemaVersion(5) == 6 &&
                  nextConfigSchemaVersion(6) == 7 &&
                  nextConfigSchemaVersion(7) == 8 &&
                  nextConfigSchemaVersion(8) == 9 &&
                  nextConfigSchemaVersion(9) == 10 &&
                  nextConfigSchemaVersion(10) == 11 &&
                  nextConfigSchemaVersion(11) == 12 &&
                  nextConfigSchemaVersion(12) == 13 &&
                  nextConfigSchemaVersion(13) == 14 &&
                  nextConfigSchemaVersion(14) == 15 &&
                  nextConfigSchemaVersion(15) == 16 &&
                  nextConfigSchemaVersion(16) == 17 &&
                  nextConfigSchemaVersion(17) == 18 &&
                  nextConfigSchemaVersion(18) == 19 &&
                  nextConfigSchemaVersion(19) == 20 &&
                  nextConfigSchemaVersion(20) == 21,
              "the supported migration chain must be retained");
// The pulse has to visit every one of its steps, and the slot has to outlast
// the 250 ms animation cadence in loop() or a sample steps over one.
static_assert(LIFE_PULSE_SLOT_MS > 250,
              "a pulse slot shorter than the render cadence is not shown");
static_assert(lifePulseStep(0) == 0 &&
                  lifePulseStep(LIFE_PULSE_SLOT_MS * 3) ==
                      LIFE_PULSE_STEPS - 1 &&
                  lifePulseStep(LIFE_PULSE_SLOT_MS * 4) ==
                      LIFE_PULSE_STEPS - 1 &&
                  lifePulseStep(LIFE_PULSE_MS - 1) == 0,
              "the pulse must open and close on the ink end");
// The bell opens on full, the low end is below active at every setting worth
// dimming, and the dot row fits inside the ring at its widest.
static_assert(completionBacklight(0, 0, 128) == 255 &&
                  completionBacklight(COMPLETION_PULSE_HIGH_MS, 0, 128) == 32,
              "the bell must open on full and fall to the low level");
static_assert(completionLowBacklight(10) == COMPLETION_LOW_FLOOR &&
                  completionLowBacklight(4) == 4,
              "the low end is floored, and never above active");
static_assert((CYCLE_DOTS_MAX - 1) * CYCLE_DOT_PITCH + 2 * CYCLE_DOT_R + 2 <=
                  safeWidthForRows(CYCLE_DOT_Y - CYCLE_DOT_R,
                                   2 * CYCLE_DOT_R + 1, 100),
              "eight cycle dots must fit the eyebrow row inside the ring");
// Zero is "not set", not "every moment".
static_assert(!lifeSupportDue(600000UL, 0) && !lifeSupportArmed(true, 0) &&
                  lifeSupportDue(600000UL, 10) &&
                  !lifeSupportDue(599999UL, 10),
              "a reminder with no interval must never come due");
static_assert(civilDayNumber(1970, 1, 1) == 0 &&
                  civilDayNumber(1970, 1, 2) == 1 &&
                  civilDayNumber(2000, 3, 1) - civilDayNumber(2000, 2, 28) == 2 &&
                  civilDayNumber(1900, 3, 1) - civilDayNumber(1900, 2, 28) == 1 &&
                  civilDayNumber(2026, 3, 30) - civilDayNumber(2026, 3, 29) == 1,
              "civil days must survive leap years and the century rule");
// A partition whose size is unknown must not read as an empty one, and the
// percentage must floor rather than round - 819 of 1024 is 79%, one byte short
// of the warning, and rounding would raise it a day early every time.
static_assert(storagePercentUsed(0, 0) == 0 && !storageNearFull(0, 0) &&
                  !storageNearFull(500, 0) &&
                  storagePercentUsed(819, 1024) == 79 &&
                  storagePercentUsed(820, 1024) == 80 &&
                  !storageNearFull(819, 1024) && storageNearFull(820, 1024) &&
                  storagePercentUsed(1023, 1024) == 99 &&
                  storagePercentUsed(1024, 1024) == 100 &&
                  storagePercentUsed(2048, 1024) == 100,
              "the storage warning must floor and must not fire on an unknown "
              "partition");
static_assert(integerSqrt(0) == 0 && integerSqrt(1) == 1 &&
                  integerSqrt(6768) == 82 && integerSqrt(12544) == 112 &&
                  integerSqrt(12543) == 111,
              "integerSqrt must floor, including just below a perfect square");
static_assert(safeHalfWidth(0) == 112 && safeHalfWidth(76) == 82 &&
                  safeHalfWidth(-76) == 82 && safeHalfWidth(96) == 57 &&
                  safeHalfWidth(112) == 0 && safeHalfWidth(200) == 0,
              "the safe chord must be symmetric and vanish at the rim");
static_assert(safeWidthForRows(154, 42) == 2 * safeHalfWidth(75),
              "a box below the centre is bound by its bottom row");
static_assert(safeWidthForRows(24, 20) == 2 * safeHalfWidth(-96),
              "a box above the centre is bound by its top row");
// Composing the two directions must return the original point, for every
// rotation and in both orders. This is the assertion that would have caught
// taps landing 180 degrees out on sides 1 and 3.
static_assert(panelToCanvasX(canvasToPanelX(70, 30, 1),
                             canvasToPanelY(70, 30, 1), 1) == 70 &&
                  panelToCanvasY(canvasToPanelX(70, 30, 1),
                                 canvasToPanelY(70, 30, 1), 1) == 30 &&
                  panelToCanvasX(canvasToPanelX(70, 30, 3),
                                 canvasToPanelY(70, 30, 3), 3) == 70 &&
                  panelToCanvasY(canvasToPanelX(70, 30, 3),
                                 canvasToPanelY(70, 30, 3), 3) == 30,
              "the touch map must invert the rotation, not repeat it");
static_assert(canvasToPanelX(0, 0, 1) == 239 && canvasToPanelY(0, 0, 1) == 0,
              "rotation 1 sends the canvas origin to the top right of the glass");
static_assert(panelToCanvasX(239, 0, 1) == 0 && panelToCanvasY(239, 0, 1) == 0,
              "so a touch at the top right of the glass is the canvas origin");
// The swipe classifier, asserted against the two mistakes it is easiest to make
// and impossible to see on hardware: a negated axis, and a swapped pair.
static_assert(classifySwipe(SwipeEdge::Top, 120, 20, 120,
                            20 + SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Recognised,
              "a straight pull down from inside the top band is the gesture");
static_assert(classifySwipe(SwipeEdge::Top, 120, 20, 120,
                            20 - SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned,
              "the same travel upwards is not: the sign of dy IS the gesture");
static_assert(classifySwipe(SwipeEdge::Top, 20, 120, 20,
                            120 + SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned,
              "the band is rows, not columns: the left rim is not a top edge");
static_assert(classifySwipe(SwipeEdge::Top, 120, 20, 120 + SWIPE_MIN_TRAVEL_PX,
                            20, 200) == SwipeState::Abandoned,
              "a sideways drag of identical length is not a swipe down");
static_assert(classifySwipe(SwipeEdge::Top, 120, SWIPE_BAND_ROWS, 120,
                            SWIPE_BAND_ROWS + SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned,
              "the band is half-open, so its first row below is already out");
static_assert(classifySwipe(SwipeEdge::Top, 120, 20, 120, 30, 100) ==
                  SwipeState::Watching,
              "short of the travel the gesture is open and the tap withheld");
// The mirror. Written out rather than trusted to the shared arithmetic, because
// the whole point of the second band is that its sign is reversed, and a
// classifier that ignored the edge would pass every assertion above.
static_assert(classifySwipe(SwipeEdge::Bottom, 120, 220, 120,
                            220 - SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Recognised,
              "a straight push up from inside the bottom band is the gesture");
static_assert(classifySwipe(SwipeEdge::Bottom, 120, 220, 120,
                            220 + SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned,
              "a finger sliding further down off the bottom rim ends nothing");
static_assert(classifySwipe(SwipeEdge::Top, 120, 220, 120,
                            220 - SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned &&
                  classifySwipe(SwipeEdge::Bottom, 120, 20, 120,
                                20 + SWIPE_MIN_TRAVEL_PX, 200) ==
                      SwipeState::Abandoned,
              "an origin in the other band is not the gesture the edge claims");
// The middle band is the same classifier turned ninety degrees, so the two
// mistakes it guards against are the same two: a swapped axis pair, and a sign
// treated as meaningful when here it is not.
static_assert(classifySwipe(SwipeEdge::Middle, 120, 120,
                            120 + SWIPE_MIN_TRAVEL_PX, 120, 200) ==
                      SwipeState::Recognised &&
                  classifySwipe(SwipeEdge::Middle, 120, 120,
                                120 - SWIPE_MIN_TRAVEL_PX, 120, 200) ==
                      SwipeState::Recognised,
              "either way across the middle is the gesture; the sign is not");
static_assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120,
                            120 + SWIPE_MIN_TRAVEL_PX, 200) ==
                  SwipeState::Abandoned,
              "the same travel up or down the middle is not: the axes are not "
              "interchangeable");
static_assert(classifySwipe(SwipeEdge::Middle, 120, 20,
                            120 + SWIPE_MIN_TRAVEL_PX, 20, 200) ==
                  SwipeState::Abandoned,
              "an origin in a rim band is not the middle, however it travelled");
static_assert(swipeEdgeAt(SWIPE_BAND_ROWS) == SwipeEdge::Middle &&
                  swipeEdgeAt(SWIPE_BAND_ROWS - 1) == SwipeEdge::Top &&
                  swipeEdgeAt(static_cast<int16_t>(PANEL_MAX) -
                              SWIPE_BAND_ROWS) == SwipeEdge::Middle,
              "the middle begins exactly where each rim band stops");
static_assert(classifySwipe(SwipeEdge::None, 120, 120, 120,
                            120 - SWIPE_MIN_TRAVEL_PX, 200) ==
                      SwipeState::Abandoned &&
                  classifySwipe(SwipeEdge::None, 120, 20, 120,
                                20 + SWIPE_MIN_TRAVEL_PX, 200) ==
                      SwipeState::Abandoned,
              "an unarmed contact is never a gesture, wherever it landed");
static_assert(!topBandContains(static_cast<int16_t>(PANEL_MAX) -
                               SWIPE_BAND_ROWS + 1) &&
                  !bottomBandContains(SWIPE_BAND_ROWS - 1),
              "the two bands must not meet in the middle of the glass");
// Only the inscribed circle exists, so a band whose widest row is narrower than
// a fingertip could not be pressed at all - check_layout.py's failure mode
// applied to an input region rather than to a drawn string.
static_assert(2 * safeHalfWidth(SWIPE_BAND_ROWS - 1 - 120) >= FINGERTIP_PX,
              "the top band's widest row must hold a fingertip");
static_assert(2 * safeHalfWidth(static_cast<int16_t>(
                  static_cast<int16_t>(PANEL_MAX) - SWIPE_BAND_ROWS + 1 -
                  120)) >= FINGERTIP_PX,
              "and so must the bottom band's");
static_assert(hex24ToRgb565(0xF3F1EB) == 0xF79D &&
                  hex24ToRgb565(0x141916) == 0x10C2 &&
                  hex24ToRgb565(0xDFFF72) == 0xDFEE &&
                  hex24ToRgb565(0xD8D0FF) == 0xDE9F &&
                  hex24ToRgb565(0xFF826D) == 0xFC0D &&
                  hex24ToRgb565(0xC9EFE1) == 0xCF7C,
              "the web tokens must encode to the values Theme.h declares");
static_assert(hex24ToRgb565(rgb565ToHex24(0x0000)) == 0x0000 &&
                  hex24ToRgb565(rgb565ToHex24(0xFFFF)) == 0xFFFF &&
                  hex24ToRgb565(rgb565ToHex24(0xDFEE)) == 0xDFEE &&
                  hex24ToRgb565(rgb565ToHex24(0x10C2)) == 0x10C2,
              "RGB565 must survive a round trip through the web form");
static_assert(rotationForAxis(2) == 3 && rotationForAxis(-1) == 0 &&
                  rotationForAxis(-2) == 1 && rotationForAxis(1) == 2,
              "upright sides must cancel the panel's clockwise rotation");
static_assert(sideDefinesScreenUp(1) && sideDefinesScreenUp(4) &&
                  !sideDefinesScreenUp(POMO_BREAK_SIDE) &&
                  !sideDefinesScreenUp(POMO_GLASS_SIDE) &&
                  !sideDefinesScreenUp(0),
              "only the walls rest the cube upright");
static_assert(screenRotationForAxis(2, 1) == 3 && screenRotationForAxis(-1, 2) == 0 &&
                  screenRotationForAxis(1, 0) == 2 &&
                  screenRotationForAxis(-2, 3) == 1,
              "a wall decides the turn whatever the panel is showing now");
static_assert(screenRotationForAxis(3, 2) == 2 && screenRotationForAxis(-3, 1) == 1 &&
                  screenRotationForAxis(0, 3) == 3,
              "flat and unreadable poses keep the turn they already had");
static_assert(rotationForAxis(defaultSideAxis(POMO_USB_EDGE_SIDE)) == 0,
              "resting on the USB-C edge is the panel's native rotation");
static_assert(rotationForAxis(defaultSideAxis(4)) == 1 &&
                  rotationForAxis(defaultSideAxis(1)) == 2 &&
                  rotationForAxis(defaultSideAxis(2)) == 3,
              "each wall round from side 3 is one more quarter turn");
static_assert(sideAxisPlausible(1, defaultSideAxis(1)) &&
                  sideAxisPlausible(2, defaultSideAxis(2)) &&
                  sideAxisPlausible(3, defaultSideAxis(3)) &&
                  sideAxisPlausible(4, defaultSideAxis(4)) &&
                  sideAxisPlausible(POMO_BREAK_SIDE,
                                    defaultSideAxis(POMO_BREAK_SIDE)),
              "the factory map must satisfy the geometry it is checked against");
static_assert(!sideAxisPlausible(1, 3) &&
                  !sideAxisPlausible(POMO_BREAK_SIDE, 1) &&
                  !sideAxisPlausible(POMO_GLASS_SIDE, -3),
              "walls, the base and the glass must not be interchangeable");

// ---------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------
// What the cube can honestly say about its own cell, given one voltage divider
// and no fuel gauge. Three separate problems live here, and they were being
// answered by a single subtraction:
//
//   1. The reading moves. Wi-Fi transmit peaks pull the cell down through its
//      internal resistance, and the old gauge sampled on demand - twelve reads
//      in a tight loop, taken at the moment the radio was sending the very page
//      that would display them. The sag is always downward, which is what makes
//      it separable from the cell actually emptying.
//   2. The reading was uncalibrated. See BoardHardware::sampleBattery() for
//      that half; it is a property of the ADC, not of the arithmetic here.
//   3. Volts are not charge. A lithium cell spends about half its capacity
//      between 3.70 and 3.90 V, so a straight line across the range is wrong
//      where it matters most - at 3.70 V the old map read 44% of a cell holding
//      nearer 15%, and promised the better part of an hour that was not there.
//
// All of it is pure, so the host tests can walk a discharge that would take a
// day on the bench.

// Sampling cadence. Slow on purpose: nothing here needs to be timely, and a
// once-a-second sample is what lets the filter below be as heavy as it is.
constexpr uint32_t BATTERY_SAMPLE_INTERVAL_MS = 1000;

// How far below the filtered value a sample has to fall before it is read as
// transmit sag rather than as charge leaving. Only downward: an upward step of
// the same size is a charger being connected, and rejecting that would delay
// the charge detection below by minutes.
constexpr uint16_t BATTERY_SAG_REJECT_MV = 120;

// The escape valve the rule above needs and did not have. Rejecting on the
// FILTERED value rather than on the last sample means a filter that starts out
// wrong - one noisy first read seeding it high, say - has nothing that ever
// disagrees with it: every honest sample after that sits below the stuck
// value by more than the threshold and is refused forever, and the gauge
// reports a frozen, too-high reading for as long as the cube runs. A real
// transmit sag lasts tens of milliseconds; a rejection that has stood for this
// long is not one, and the filter's own history is what is wrong.
constexpr uint32_t BATTERY_STUCK_MS = 30000;

// How many reads make one sample. A median, not a mean: the S3's ADC throws the
// occasional wild single conversion, and a mean carries that outlier into the
// filter where a median discards it outright. Odd, so the middle is a reading
// the hardware actually returned rather than the average of two.
constexpr uint8_t BATTERY_SAMPLE_READS = 9;

// Reorders the caller's scratch array - it has no storage of its own and the
// caller has no further use for the order. Insertion sort because nine elements
// is below where anything cleverer starts paying for itself.
inline uint16_t medianMillivolts(uint16_t* samples, uint8_t count) {
  if (!samples || count == 0) return 0;
  for (uint8_t i = 1; i < count; ++i) {
    const uint16_t key = samples[i];
    uint8_t j = i;
    while (j > 0 && samples[j - 1] > key) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = key;
  }
  // For an even count this is the upper of the two middles, which is the
  // conservative choice here: the noise this rejects is downward.
  return samples[count / 2];
}

// The filter runs in fixed point because the obvious form does not converge.
// Written as filtered += (sample - filtered) / 64 on plain millivolts, every
// difference smaller than 64 mV truncates to zero and the gauge sticks - which
// is every difference that matters once it has settled. Holding the state
// scaled by 1024 keeps a 1 mV step worth 16 units after the division.
constexpr int32_t BATTERY_FILTER_SCALE = 1024;
// Alpha of 1/64 at one sample a second is a time constant near a minute.
constexpr int32_t BATTERY_FILTER_DIVISOR = 64;

constexpr int32_t batteryScaled(uint16_t millivolts) {
  return static_cast<int32_t>(millivolts) * BATTERY_FILTER_SCALE;
}

constexpr uint16_t batteryFilteredMillivolts(int32_t scaled) {
  if (scaled <= 0) return 0;
  // Rounded rather than truncated, so a filter settled just under a millivolt
  // boundary does not read a whole millivolt low for as long as it sits there.
  return static_cast<uint16_t>((scaled + BATTERY_FILTER_SCALE / 2) /
                               BATTERY_FILTER_SCALE);
}

constexpr int32_t batteryFilterStep(int32_t scaled, uint16_t sampleMillivolts) {
  return scaled +
         (batteryScaled(sampleMillivolts) - scaled) / BATTERY_FILTER_DIVISOR;
}

// Whether a fresh sample should reach the filter at all. An unseeded filter
// takes anything - it has nothing to compare against, and the first sample is
// what seeds it. msSinceAccepted is how long it has been since a sample last
// got through; once that passes BATTERY_STUCK_MS, the sag rule stops applying
// and the sample is taken regardless of how far it has fallen - see
// BATTERY_STUCK_MS for why a rejection cannot be trusted for that long.
constexpr bool batterySampleUsable(int32_t scaled, uint16_t sampleMillivolts,
                                   bool seeded, uint32_t msSinceAccepted) {
  if (!seeded) return true;
  if (msSinceAccepted >= BATTERY_STUCK_MS) return true;
  return sampleMillivolts + BATTERY_SAG_REJECT_MV >=
         batteryFilteredMillivolts(scaled);
}

// Whether the filter's own history should be thrown away rather than nudged
// towards this sample. True for the very first sample ever, and true again for
// the first one accepted after a stuck run: a filter that has been frozen for
// BATTERY_STUCK_MS is not off by a nudge, it is off by however far the cell has
// actually moved since it last got to update, and stepping towards the truth a
// sixty-fourth at a time would take minutes to catch up on ground already lost.
constexpr bool batteryShouldReseed(bool seeded, uint32_t msSinceAccepted) {
  return !seeded || msSinceAccepted >= BATTERY_STUCK_MS;
}

// A single-cell lithium polymer resting curve, in descending millivolts. The
// shape is the whole point: the steep ends carry little charge and the flat
// middle carries most of it, which is exactly what a straight line cannot say.
struct BatteryPoint {
  uint16_t millivolts;
  uint8_t percent;
};

constexpr BatteryPoint BATTERY_CURVE[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80},
    {3980, 75},  {3950, 70}, {3910, 65}, {3870, 60}, {3850, 55},
    {3840, 50},  {3820, 45}, {3800, 40}, {3790, 35}, {3770, 30},
    {3750, 25},  {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},
    {3270, 0}};
constexpr uint8_t BATTERY_CURVE_POINTS =
    static_cast<uint8_t>(sizeof(BATTERY_CURVE) / sizeof(BATTERY_CURVE[0]));

// Linear interpolation between the two points either side. Clamped at both
// ends: above the top of the curve the cell is full or on charge, and below the
// bottom it is at a cut-off the protection circuit will act on regardless.
constexpr uint8_t batteryPercentFor(uint16_t millivolts) {
  if (millivolts >= BATTERY_CURVE[0].millivolts) return 100;
  for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
    const BatteryPoint below = BATTERY_CURVE[i];
    if (millivolts >= below.millivolts) {
      const BatteryPoint above = BATTERY_CURVE[i - 1];
      const uint16_t span =
          static_cast<uint16_t>(above.millivolts - below.millivolts);
      const uint8_t rise = static_cast<uint8_t>(above.percent - below.percent);
      const uint16_t into = static_cast<uint16_t>(millivolts - below.millivolts);
      return static_cast<uint8_t>(
          below.percent + (static_cast<uint32_t>(into) * rise) / span);
    }
  }
  return 0;
}

// Charging has to be inferred. The board brings the cell out on a 200k/100k
// divider to GPIO1 and exposes no charge-status line, so there is nothing to
// read - only a voltage that behaves differently when something is pushing
// current back in. Two signatures, either being enough: a sustained rise, or a
// cell sitting at a float voltage no discharging cell reaches.
constexpr uint16_t BATTERY_CHARGE_RISE_MV = 20;
constexpr uint32_t BATTERY_CHARGE_RISE_MS = 180000UL;
constexpr uint16_t BATTERY_CHARGE_FLOAT_MV = 4150;

constexpr bool batteryChargingInferred(uint16_t filteredMillivolts,
                                       uint16_t referenceMillivolts,
                                       uint32_t sinceReferenceMs) {
  if (filteredMillivolts >= BATTERY_CHARGE_FLOAT_MV) return true;
  return sinceReferenceMs >= BATTERY_CHARGE_RISE_MS &&
         filteredMillivolts >= referenceMillivolts + BATTERY_CHARGE_RISE_MV;
}

// The other edge, which the test above has no way to see. Its reference is the
// lowest the cell reached BEFORE the charge, and a charging cell never revisits
// that - so on its own the test went on answering "charging" after the cable
// came out, for the whole of the discharge that followed, until the cell fell
// back to within 20 mV of where it had been when the charger went in. For all
// of that time the glass said Charging, no estimate was made, and batteryLow()
// and batteryCritical() - which both stand down for a charging cell - stayed
// silent however empty it got.
//
// A charging cell does not fall: constant current pushes it up and constant
// voltage holds it flat. One that has dropped this far below the highest it
// reached on charge is discharging again, whatever is plugged in. 30 mV is
// well clear of the filtered reading's wander and of the step a change of load
// puts in it, and well inside the drop an unplugged cell shows within a minute
// - the charge current's own IR drop plus the surface charge leaving.
constexpr uint16_t BATTERY_CHARGE_END_DROP_MV = 30;

// Once a charge has carried the cell to full, the rule above can no longer
// tell the cable coming out from the charger finishing. Both make the reading
// fall, and the second is the commoner: a cube left on its charger stops being
// pushed, the idle cell relaxes 30 mV over the next stretch, and the glass said
// "not charging" to an owner looking at the cable plugged into it.
//
// What separates them is speed. Unplugged, the cell takes the whole load at
// once and the reading drops within a minute or two - through the 64-second
// filter, most of the step shows inside five minutes. Resting on a finished
// charger it drifts. So at full a charge ends on a fall of the same 30 mV, but
// measured from the highest reading of the last five minutes, not of the whole
// charge; and in any case once the cell is below 4100 mV, which no cell held
// on a charger at full sits under for long, and which keeps a cube that was
// unplugged too gently to show the step from calling itself charging for more
// than the top few per cent. Hardware-dependent - see HARDWARE_TEST_PLAN.md.
constexpr uint32_t BATTERY_CHARGE_UNPLUG_WINDOW_MS = 300000UL;
constexpr uint16_t BATTERY_CHARGE_HOLD_FLOOR_MV = 4100;

struct BatteryChargeState {
  bool charging = false;
  // The lowest the cell has been seen at while discharging, and when. A rise is
  // measured off this rather than off an arbitrary earlier reading, because a
  // discharging cell keeps pushing it down and so can never satisfy the test by
  // drifting.
  uint16_t referenceMv = 0;
  uint32_t referenceAt = 0;
  // The highest it has reached on the current charge.
  uint16_t peakMv = 0;
  // The highest of the recent readings, and when it was taken: the unplug
  // window's reference once the cell is full.
  uint16_t recentPeakMv = 0;
  uint32_t recentPeakAt = 0;
  // Whether the float rule may still speak. It exists for a cube that boots
  // already sitting on a charger at full, where there is no rise left to see.
  // After a charge has been seen to end, a cell that came off charge full sits
  // above the float threshold for a while on battery alone, and the rule would
  // put it straight back on charge - so from then on only a measured rise does.
  bool floatArmed = true;
};

inline void batteryChargeSeed(BatteryChargeState& state, uint16_t millivolts,
                              uint32_t now) {
  state = BatteryChargeState{};
  state.referenceMv = millivolts;
  state.referenceAt = now;
  state.peakMv = millivolts;
  state.recentPeakMv = millivolts;
  state.recentPeakAt = now;
}

inline bool batteryChargeStep(BatteryChargeState& state,
                              uint16_t filteredMillivolts, uint32_t now) {
  if (state.charging) {
    if (filteredMillivolts > state.peakMv) state.peakMv = filteredMillivolts;
    if (filteredMillivolts >= state.recentPeakMv ||
        now - state.recentPeakAt >= BATTERY_CHARGE_UNPLUG_WINDOW_MS) {
      state.recentPeakMv = filteredMillivolts;
      state.recentPeakAt = now;
    }
    const bool full = state.peakMv >= BATTERY_CHARGE_FLOAT_MV;
    const uint16_t from = full ? state.recentPeakMv : state.peakMv;
    const bool fell =
        static_cast<uint32_t>(filteredMillivolts) + BATTERY_CHARGE_END_DROP_MV <= from;
    const bool belowHold = full && filteredMillivolts < BATTERY_CHARGE_HOLD_FLOOR_MV;
    if (fell || belowHold) {
      state.charging = false;
      state.floatArmed = false;
      // The new low starts here, so the next charge is measured from where
      // this one left off rather than from before it began.
      state.referenceMv = filteredMillivolts;
      state.referenceAt = now;
    }
    return state.charging;
  }
  if (filteredMillivolts <= state.referenceMv) {
    state.referenceMv = filteredMillivolts;
    state.referenceAt = now;
  }
  const bool rose = now - state.referenceAt >= BATTERY_CHARGE_RISE_MS &&
                    filteredMillivolts >=
                        state.referenceMv + BATTERY_CHARGE_RISE_MV;
  const bool atFloat =
      state.floatArmed && filteredMillivolts >= BATTERY_CHARGE_FLOAT_MV;
  if (rose || atFloat) {
    state.charging = true;
    state.peakMv = filteredMillivolts;
    state.recentPeakMv = filteredMillivolts;
    state.recentPeakAt = now;
  }
  return state.charging;
}

// When the glass warns, and when the cube closes a session on its own. Both read
// nothing below 2500 mV as a reading at all: a cube on USB with no cell, or one
// whose gauge has not sampled yet, reports a figure that means "unknown", and a
// warning on every such cube would be noise the owner learns to ignore.
//
// 3450 mV is where the discharge curve has under five per cent left and the cell
// starts to fall away under the radio's transmit peaks; closing the session
// there leaves charge to write it, which a brown-out a few minutes later would
// not.
// A clock offered by a browser, accepted only while the cube has no time of its
// own (see Connectivity::handleClock). Bounded so that a page with a wildly
// wrong clock - or a hostile one - cannot stamp history with a year nobody
// lived: anything before this firmware existed or past 2100 is refused.
constexpr int64_t BROWSER_CLOCK_EARLIEST = 1767225600;  // 2026-01-01T00:00:00Z
constexpr int64_t BROWSER_CLOCK_LATEST = 4102444800;    // 2100-01-01T00:00:00Z

constexpr bool browserClockAcceptable(int64_t epochSeconds) {
  return epochSeconds >= BROWSER_CLOCK_EARLIEST && epochSeconds < BROWSER_CLOCK_LATEST;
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

// The webhook remembers the phase it last DELIVERED, not the last it saw. It
// used to record a phase before posting it, so a post skipped while the radio
// was off, dropped behind one still in flight, or refused by the far end was
// never sent again, and a lamp could say "in focus" all evening. A phase is
// due when it differs from the delivered one: at once if it has not been tried
// yet, otherwise once the retry interval has passed since the last try. At
// boot nothing has been delivered, so the first phase goes out as soon as the
// network allows - a restart mid-session no longer leaves the lamp stale.
constexpr uint32_t WEBHOOK_RETRY_MS = 30000UL;

inline bool webhookPostDue(const char* phase, const char* delivered,
                           const char* attempted, uint32_t sinceAttemptMs) {
  if (phase == nullptr || delivered == nullptr || attempted == nullptr) return false;
  if (strcmp(phase, delivered) == 0) return false;
  return strcmp(phase, attempted) != 0 || sinceAttemptMs >= WEBHOOK_RETRY_MS;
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

constexpr uint16_t BATTERY_READING_FLOOR_MV = 2500;
constexpr uint8_t BATTERY_LOW_PERCENT = 20;
constexpr uint16_t BATTERY_CRITICAL_MV = 3450;
constexpr uint32_t CHECKPOINT_INTERVAL_MS = 60000UL;

constexpr bool batteryLow(uint16_t millivolts, uint8_t percent, bool charging) {
  return !charging && millivolts >= BATTERY_READING_FLOOR_MV &&
         percent <= BATTERY_LOW_PERCENT;
}

// The standby face's battery mark (A50). Strictly below the low line rather
// than at it: standby shows only what is worth seeing from across the desk
// (DESIGN.md 13), and a mark that came up at exactly 20% would arrive with the
// first reading under a fresh charge's long plateau, hours before it mattered.
constexpr bool batteryMarkDue(uint16_t millivolts, uint8_t percent,
                              bool charging) {
  return batteryLow(millivolts, percent, charging) &&
         percent < BATTERY_LOW_PERCENT;
}

constexpr bool batteryCritical(uint16_t millivolts, bool charging) {
  return !charging && millivolts >= BATTERY_READING_FLOOR_MV &&
         millivolts <= BATTERY_CRITICAL_MV;
}

// The figure the owner sees. Charge does not come back on its own, so while the
// cube is discharging the number is held non-increasing: the filter can still
// wander a point either way, and a gauge that ticks back up is one nobody
// believes afterwards. A rise is allowed only once charging is detected.
//
// Nor is the clamp applied while the filter is still settling. It used to start
// from the very first sample, which is taken with the radio associating and the
// panel just lit - the heaviest load the cube ever draws - so a reading pulled
// low by sag was then defended against every honest sample above it, and the
// figure sat a few points short until the cell had genuinely discharged down to
// meet it. In the flat middle of the curve a few points is the better part of
// an hour. Three of the filter's time constants is where it has closed 95% of
// any gap it was seeded across.
constexpr uint32_t BATTERY_SETTLE_MS =
    3UL * BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS;

constexpr uint8_t batteryDisplayPercent(uint8_t held, uint8_t measured,
                                        bool charging, bool seeded,
                                        bool settling = false) {
  if (!seeded || charging || settling) return measured;
  return measured < held ? measured : held;
}

// Time remaining, measured rather than modelled. The cube's load changes with
// every firmware that makes it thriftier - modem sleep, the timer dim, the
// idle clock - so the estimate comes from watching the cell actually fall
// rather than from a current budget that would need re-tuning each time.
//
// It used to watch the wrong thing. The slope was taken over the DISPLAYED
// percent - a whole number, held so it never rises - sampled five minutes
// apart. At the ~50 mA the cube draws on Balanced, one point goes every eleven
// minutes, so almost every five-minute interval fell by exactly 0 or exactly
// 1. The median of those is 0 (the glass said Estimating) or one point per
// five minutes (more than twice the real drain), and nothing in between could
// ever come out, however long the cube ran. Simulated on that code at the
// README's own 18-hour runtime, it never came within 30% of the truth in eight
// hours, and on Longest battery it never gave a figure at all.
//
// So the slope is now read from the filter itself, which already carries the
// cell to a 1/1024 of a millivolt, passed through the discharge curve to a
// fractional percent (batteryCentiPercentFor()). Anchors are a minute apart.
// The robustness the median was chosen for is kept, one level up: a repeated
// median (Siegel's) - for each anchor the median of its slopes to every other,
// then the median of those - shrugs off up to half the anchors being wrong,
// as the old median shrugged off one busy interval, and needs a few hundred
// bytes of scratch rather than the kilobytes a full Theil-Sen pair list would
// take from the loop's stack.
//
// Like for like (F): each anchor carries the load it was taken under (see
// BatteryLoad), and only anchors under the same load are compared. The cell
// sits lower under a lit glass and a busy radio than under a dim one, so a
// slope from a dim anchor to a bright one measures the owner picking the cube
// up, not charge leaving.
struct BatteryAnchor {
  uint32_t at;
  uint16_t centiPercent;  // 0-10000
  uint8_t load;           // BatteryLoad
};

// Two classes is all the board can tell apart honestly: it knows its own
// backlight duty, and the radio's busy spells follow a lit glass (a finger, a
// page being served) far more often than not. Settling covers the filter's
// own lag, a minute either side of a change, when the reading belongs to
// neither.
enum class BatteryLoad : uint8_t { Dim = 0, Lit = 1, Settling = 2 };

// The level at or under which the glass counts as dim: every preset's timer
// and standby level, and none of their active ones.
constexpr uint8_t BATTERY_LOAD_DIM_MAX = 50;
// The filter's time constant (BATTERY_FILTER_DIVISOR samples a second apart).
// An anchor this soon after a load change is still mostly the old load.
constexpr uint32_t BATTERY_LOAD_SETTLE_MS =
    BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS;

constexpr BatteryLoad batteryLoadFor(uint8_t backlight, uint32_t sinceChangeMs) {
  return sinceChangeMs < BATTERY_LOAD_SETTLE_MS ? BatteryLoad::Settling
         : backlight <= BATTERY_LOAD_DIM_MAX     ? BatteryLoad::Dim
                                                 : BatteryLoad::Lit;
}

// The curve again, in the filter's fixed point and to a hundredth of a point.
// Clamped at both ends for batteryPercentFor()'s reasons.
constexpr uint16_t batteryCentiPercentFor(int32_t scaled) {
  if (scaled >= batteryScaled(BATTERY_CURVE[0].millivolts)) return 10000;
  for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
    const int32_t below = batteryScaled(BATTERY_CURVE[i].millivolts);
    if (scaled >= below) {
      const int32_t above = batteryScaled(BATTERY_CURVE[i - 1].millivolts);
      const uint32_t rise = static_cast<uint32_t>(BATTERY_CURVE[i - 1].percent -
                                                  BATTERY_CURVE[i].percent) * 100U;
      const uint64_t into = static_cast<uint64_t>(scaled - below);
      return static_cast<uint16_t>(
          BATTERY_CURVE[i].percent * 100U +
          (into * rise) / static_cast<uint64_t>(above - below));
    }
  }
  return 0;
}

// An hour of anchors a minute apart, as the old ring held an hour at five.
constexpr uint8_t BATTERY_ANCHOR_SLOTS = 60;
constexpr uint32_t BATTERY_ANCHOR_INTERVAL_MS = 60000UL;
// Neighbouring anchors are a minute apart and their difference is mostly the
// filter's wander, so a pair closer than this does not get a vote.
constexpr uint32_t BATTERY_PAIR_MIN_MS = 3UL * 60000UL;
// Below this span the measured slope says nothing yet. Ten minutes, not the
// old twenty: a fractional reading sees a slow slope in half the time a whole
// point could, and the learned prior (below) covers the wait.
constexpr uint32_t BATTERY_ESTIMATE_MIN_MS = 10UL * 60000UL;
constexpr uint8_t BATTERY_ESTIMATE_MIN_ANCHORS = 6;
// A cube on a nearly flat slope would otherwise report a number of days that
// is arithmetically true and says nothing. Capped at four days.
constexpr uint16_t BATTERY_ESTIMATE_MAX_MINUTES = 5760;
// Drain is carried in hundredths of a point per hour: Balanced's ~5.5 %/h is
// 550. Anything outside these bounds is a fault, not a cube - a quarter of a
// point an hour is over two weeks awake, and a full point a minute is a short.
constexpr uint16_t BATTERY_DRAIN_MIN = 25;
constexpr uint16_t BATTERY_DRAIN_MAX = 6000;

constexpr bool batteryDrainPlausible(uint32_t centiPerHour) {
  return centiPerHour >= BATTERY_DRAIN_MIN && centiPerHour <= BATTERY_DRAIN_MAX;
}

// In place, upper of two middles on a tie. A rate is read cautiously by
// refusing to believe the cell is emptying slower than it is: overstating the
// drain costs an early warning; understating it costs the warning itself.
inline int32_t medianSigned(int32_t* values, uint8_t count) {
  if (!values || count == 0) return 0;
  for (uint8_t i = 1; i < count; ++i) {
    const int32_t key = values[i];
    uint8_t j = i;
    while (j > 0 && values[j - 1] > key) {
      values[j] = values[j - 1];
      --j;
    }
    values[j] = key;
  }
  return values[count / 2];
}

struct BatteryDrain {
  uint32_t centiPerHour;  // zero: nothing measured yet
  uint32_t windowMs;      // the span of the anchors that voted
};

// anchors oldest first. Falling is positive. A cell that is level or rising
// across the window reports nothing, as the old form did.
inline BatteryDrain batteryMeasuredDrain(const BatteryAnchor* anchors,
                                         uint8_t count) {
  BatteryDrain result{0, 0};
  if (!anchors || count < 2) return result;
  if (count > BATTERY_ANCHOR_SLOTS) count = BATTERY_ANCHOR_SLOTS;
  int32_t perAnchor[BATTERY_ANCHOR_SLOTS];
  int32_t slopes[BATTERY_ANCHOR_SLOTS];
  uint8_t voters = 0;
  uint32_t first = 0, last = 0;
  bool any = false;
  for (uint8_t i = 0; i < count; ++i) {
    const BatteryAnchor& a = anchors[i];
    if (a.load == static_cast<uint8_t>(BatteryLoad::Settling)) continue;
    uint8_t n = 0;
    for (uint8_t j = 0; j < count; ++j) {
      const BatteryAnchor& b = anchors[j];
      if (j == i || b.load != a.load) continue;
      const uint32_t dt = i < j ? b.at - a.at : a.at - b.at;
      if (dt < BATTERY_PAIR_MIN_MS) continue;
      const BatteryAnchor& older = i < j ? a : b;
      const BatteryAnchor& newer = i < j ? b : a;
      const int64_t fall = static_cast<int64_t>(older.centiPercent) -
                           static_cast<int64_t>(newer.centiPercent);
      slopes[n++] = static_cast<int32_t>(fall * 3600000LL / static_cast<int64_t>(dt));
    }
    if (n == 0) continue;
    perAnchor[voters++] = medianSigned(slopes, n);
    if (!any) first = a.at;
    last = a.at;
    any = true;
  }
  if (voters < BATTERY_ESTIMATE_MIN_ANCHORS) return result;
  const uint32_t window = last - first;
  if (window < BATTERY_ESTIMATE_MIN_MS) return result;
  const int32_t rate = medianSigned(perAnchor, voters);
  if (rate <= 0) return result;
  result.centiPerHour = static_cast<uint32_t>(rate);
  result.windowMs = window;
  return result;
}

// Where the figure came from, said beside it in the browser: an owner can
// weigh "measured over 34 minutes" and "from earlier charges" differently, and
// should be allowed to.
enum class BatteryEstimateSource : uint8_t { None = 0, Learned = 1, Measured = 2 };

// The learned rate (B) is what this cube has drained at on this screen profile
// before, kept across restarts and sleeps. It answers at once, and gives way
// to the measured slope as the window grows: wholly measured at half an hour.
constexpr uint32_t BATTERY_BLEND_FULL_MS = 30UL * 60000UL;

struct BatteryRate {
  uint32_t centiPerHour;
  BatteryEstimateSource source;
};

constexpr BatteryRate batteryBlendedRate(BatteryDrain measured, uint32_t learned) {
  return measured.centiPerHour == 0
             ? (batteryDrainPlausible(learned)
                    ? BatteryRate{learned, BatteryEstimateSource::Learned}
                    : BatteryRate{0, BatteryEstimateSource::None})
         : (!batteryDrainPlausible(learned) ||
            measured.windowMs >= BATTERY_BLEND_FULL_MS)
             ? BatteryRate{measured.centiPerHour, BatteryEstimateSource::Measured}
             : BatteryRate{static_cast<uint32_t>(
                               (static_cast<uint64_t>(measured.centiPerHour) *
                                    measured.windowMs +
                                static_cast<uint64_t>(learned) *
                                    (BATTERY_BLEND_FULL_MS - measured.windowMs)) /
                               BATTERY_BLEND_FULL_MS),
                           BatteryEstimateSource::Measured};
}

inline uint16_t batteryMinutesAt(uint32_t centiPercent, uint32_t centiPerHour) {
  if (centiPerHour == 0) return 0;
  const uint64_t minutes = static_cast<uint64_t>(centiPercent) * 60ULL / centiPerHour;
  if (minutes >= BATTERY_ESTIMATE_MAX_MINUTES) return BATTERY_ESTIMATE_MAX_MINUTES;
  // Zero reads as "estimating" everywhere, so a cell with seconds left says
  // the shortest true thing instead.
  return minutes == 0 ? 1 : static_cast<uint16_t>(minutes);
}

// The charge the time is counted from: the live fractional figure, but never
// more than the held whole one shows, so the sentence and the percentage
// beside it cannot disagree about which way the cube is going.
constexpr uint32_t batteryRemainingCenti(uint16_t measuredCenti, uint8_t heldPercent) {
  return measuredCenti < static_cast<uint32_t>(heldPercent) * 100U + 99U
             ? measuredCenti
             : static_cast<uint32_t>(heldPercent) * 100U + 99U;
}

// Learning (B). A measured window that has run its full half hour is folded
// into the profile's learned rate a quarter at a time, so one odd afternoon
// moves it but does not replace it. The first measurement is taken whole.
constexpr uint32_t BATTERY_LEARN_INTERVAL_MS = 30UL * 60000UL;

constexpr uint16_t batteryLearnStep(uint16_t learned, uint32_t measured) {
  return !batteryDrainPlausible(measured) ? learned
         : !batteryDrainPlausible(learned)
             ? static_cast<uint16_t>(measured)
             : static_cast<uint16_t>((3U * learned + measured + 2U) / 4U);
}

// Four rates: one per screen preset, and one for settings that match none.
constexpr uint8_t BATTERY_PROFILE_COUNT = 4;
constexpr uint8_t batteryProfileFor(uint8_t presetIndex) {
  return presetIndex < BATTERY_PROFILE_COUNT - 1 ? presetIndex
                                                 : BATTERY_PROFILE_COUNT - 1;
}

// Every discharge is a benchmark (C). A run opens when the cube is off charge
// at 90% or more with a clock to stamp it, and closes when a charge begins or
// the cell reaches the critical line. Wall-clock seconds, not millis(): a run
// spans deep sleeps and restarts, and the RTC keeps time through both. A run
// a brown-out cut short is closed at its last saved sighting the next time
// the cube sees a charger.
constexpr uint8_t BATTERY_RUN_OPEN_PERCENT = 90;
// Shorter than this is a cube unplugged for a moment, not a run.
constexpr uint32_t BATTERY_RUN_MIN_SECONDS = 1800;
// Longer than this is a clock that jumped, not a cell that lasted.
constexpr uint32_t BATTERY_RUN_MAX_SECONDS = 14UL * 86400UL;
// How often an open run's sighting is written, which bounds what a brown-out
// can lose and what the run costs the flash.
constexpr uint32_t BATTERY_RUN_SAVE_SECONDS = 1800;

struct BatteryRunLog {
  uint32_t runStart;      // epoch seconds; zero: no run open
  uint32_t runSeen;       // last sighting of the open run
  uint8_t runFrom;        // percent at the start
  uint8_t runSeenPercent;
  uint8_t runProfile;
  uint8_t lastProfile;
  uint32_t lastSeconds;   // zero: no run has completed
  uint8_t lastFrom;
  uint8_t lastTo;
};

enum class BatteryRunEvent : uint8_t { None, Progress, Opened, Closed };

inline void batteryRunClose(BatteryRunLog& log) {
  const uint32_t seconds = log.runSeen >= log.runStart ? log.runSeen - log.runStart : 0;
  if (seconds >= BATTERY_RUN_MIN_SECONDS && seconds <= BATTERY_RUN_MAX_SECONDS &&
      log.runSeenPercent < log.runFrom) {
    log.lastSeconds = seconds;
    log.lastFrom = log.runFrom;
    log.lastTo = log.runSeenPercent;
    log.lastProfile = log.runProfile;
  }
  log.runStart = 0;
  log.runSeen = 0;
}

// epoch is zero when the cube has no clock: an open run then simply waits.
inline BatteryRunEvent batteryRunStep(BatteryRunLog& log, bool charging,
                                      bool critical, uint8_t percent,
                                      uint8_t profile, uint32_t epoch) {
  if (log.runStart != 0) {
    if (charging) {
      batteryRunClose(log);
      return BatteryRunEvent::Closed;
    }
    if (epoch == 0) return BatteryRunEvent::None;
    // A clock that went backwards past the start is not a run anyone can
    // measure; dropped rather than kept with a negative length.
    if (epoch < log.runStart) {
      log.runStart = 0;
      log.runSeen = 0;
      return BatteryRunEvent::Closed;
    }
    log.runSeen = epoch;
    log.runSeenPercent = percent;
    if (critical) {
      batteryRunClose(log);
      return BatteryRunEvent::Closed;
    }
    return BatteryRunEvent::Progress;
  }
  if (charging || critical || epoch == 0 || percent < BATTERY_RUN_OPEN_PERCENT) {
    return BatteryRunEvent::None;
  }
  log.runStart = epoch;
  log.runSeen = epoch;
  log.runFrom = percent;
  log.runSeenPercent = percent;
  log.runProfile = profile;
  return BatteryRunEvent::Opened;
}

// A cube that restarted from power-on or a brown-out lost its clock and its
// cell together: whatever run was open ended at its last saved sighting, not
// at whatever the clock reads once the network restores it hours later.
inline bool batteryRunPowerLost(BatteryRunLog& log) {
  if (log.runStart == 0) return false;
  batteryRunClose(log);
  return true;
}

// What comes back from flash is checked before it is believed.
inline void batteryRunValidate(BatteryRunLog& log) {
  if (log.runStart != 0 &&
      (log.runSeen < log.runStart || log.runFrom > 100 || log.runSeenPercent > 100 ||
       log.runProfile >= BATTERY_PROFILE_COUNT)) {
    log.runStart = 0;
    log.runSeen = 0;
  }
  if (log.lastSeconds != 0 &&
      (log.lastSeconds < BATTERY_RUN_MIN_SECONDS || log.lastSeconds > BATTERY_RUN_MAX_SECONDS ||
       log.lastFrom > 100 || log.lastTo >= log.lastFrom ||
       log.lastProfile >= BATTERY_PROFILE_COUNT)) {
    log.lastSeconds = 0;
  }
}

// Everything the cube has learned about its own cell, kept in flash beside
// the settings rather than among them (ConfigStore, "battLearn"): it is a fact
// about this cube's history, like the lessons, and a change to the settings
// layout must never cost it, nor a change to it cost the settings. Versioned
// on its own; a blob of another version or size is dropped, which costs only
// a few charges of relearning.
constexpr uint8_t BATTERY_LEARNING_VERSION = 1;

struct BatteryLearning {
  uint8_t version;
  uint8_t reserved[3];
  uint16_t drain[BATTERY_PROFILE_COUNT];  // hundredths of a point an hour
  BatteryRunLog run;
};

inline void batteryLearningValidate(BatteryLearning& learning) {
  learning.version = BATTERY_LEARNING_VERSION;
  for (uint8_t i = 0; i < BATTERY_PROFILE_COUNT; ++i) {
    if (!batteryDrainPlausible(learning.drain[i])) learning.drain[i] = 0;
  }
  batteryRunValidate(learning.run);
}

// ASCII only, in the manner of the stat wordings above: the generated faces are
// subset and carry no en or em dash. "About" throughout, because every one of
// these is an extrapolation from a slope and none of them earns a decimal.
constexpr size_t BATTERY_TEXT_SIZE = 24;

inline void batteryRemainingText(uint16_t minutes, bool charging, char* out,
                                 size_t size) {
  if (!out || size == 0) return;
  if (charging) {
    snprintf(out, size, "Charging");
  } else if (minutes == 0) {
    snprintf(out, size, "Estimating");
  } else if (minutes < 10) {
    // The one case that is a warning rather than an estimate, so it does not
    // hedge and does not invite the owner to round it up.
    snprintf(out, size, "Under 10 minutes");
  } else if (minutes < 90) {
    snprintf(out, size, "About %u minutes", static_cast<unsigned>(minutes));
  } else {
    snprintf(out, size, "About %u hours", static_cast<unsigned>((minutes + 30U) / 60U));
  }
}

// The Battery entry in the device menu (A50). Time left leads once there is an
// estimate, because that is the figure the owner turned the ring to read; the
// percentage follows for comparison with the browser's Device page. Without an
// estimate - on charge, or still measuring the slope - the percentage is the
// only figure there is, so it leads and the state follows it. Sized for the
// widest remaining text plus " / 100%", so the format cannot truncate.
constexpr size_t BATTERY_MENU_TEXT_SIZE = BATTERY_TEXT_SIZE + 8;
inline void batteryMenuText(uint8_t percent, uint16_t minutes, bool charging,
                            char* out, size_t size) {
  if (!out || size == 0) return;
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(minutes, charging, remaining, sizeof(remaining));
  if (!charging && minutes > 0) {
    snprintf(out, size, "%s / %u%%", remaining, static_cast<unsigned>(percent));
  } else {
    snprintf(out, size, "%u%% / %s", static_cast<unsigned>(percent), remaining);
  }
}

// The three states the browser shows (B1 on the glass), from the same two
// predicates the glass uses, so the web app warns exactly when the standby
// face and the running timer do and never in between.
enum class BatteryLevel : uint8_t { Fine = 0, Low = 1, Critical = 2 };

constexpr BatteryLevel batteryLevelFor(uint16_t millivolts, uint8_t percent,
                                       bool charging) {
  return batteryCritical(millivolts, charging) ? BatteryLevel::Critical
         : batteryLow(millivolts, percent, charging) ? BatteryLevel::Low
                                                     : BatteryLevel::Fine;
}

// One word for /live, which scripts switch on.
constexpr const char* batteryLevelCode(BatteryLevel level) {
  return level == BatteryLevel::Critical ? "critical"
         : level == BatteryLevel::Low    ? "low"
                                         : "fine";
}

// The live panel's chip, mirroring the glass's "Battery low" line beneath the
// running timer, with the figures the glass leaves to the menu. Empty when the
// cell is fine, which is when the chip is not drawn at all. Web only, so the
// middle dot is UTF-8 rather than the ASCII the glass's subset fonts carry.
constexpr size_t BATTERY_WEB_TEXT_SIZE = 48;
inline void batteryChipText(BatteryLevel level, uint8_t percent, uint16_t minutes,
                            char* out, size_t size) {
  if (!out || size == 0) return;
  out[0] = '\0';
  if (level == BatteryLevel::Fine) return;
  if (level == BatteryLevel::Critical) {
    snprintf(out, size, "Battery %u%% \xC2\xB7 closing soon", static_cast<unsigned>(percent));
    return;
  }
  if (minutes == 0) {
    snprintf(out, size, "Battery %u%%", static_cast<unsigned>(percent));
    return;
  }
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(minutes, false, remaining, sizeof(remaining));
  // "About 2 hours" reads as a clause after the dot, so it starts lower case.
  if (remaining[0] >= 'A' && remaining[0] <= 'Z') remaining[0] = static_cast<char>(remaining[0] + 32);
  snprintf(out, size, "Battery %u%% \xC2\xB7 %s", static_cast<unsigned>(percent), remaining);
}

// Whole hours and minutes, for the last run: "17 h 40 m". ASCII, as above.
constexpr size_t BATTERY_RUN_TEXT_SIZE = 16;
inline void batteryRunLengthText(uint32_t seconds, char* out, size_t size) {
  if (!out || size == 0) return;
  const uint32_t minutes = seconds / 60U;
  if (minutes < 60U) {
    snprintf(out, size, "%lu m", static_cast<unsigned long>(minutes));
  } else {
    snprintf(out, size, "%lu h %lu m", static_cast<unsigned long>(minutes / 60U),
             static_cast<unsigned long>(minutes % 60U));
  }
}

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

// What a cube on an older layout is given for the off delay it never had. Four
// times the dim delay keeps the owner's own proportion: someone who chose a
// slow dim is given a slow dark, and a day's ceiling keeps it in range.
constexpr uint32_t migratedScreenOffSeconds(uint32_t dimAfterSeconds) {
  return dimAfterSeconds * 4UL > 86400UL ? 86400UL : dimAfterSeconds * 4UL;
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

// ---------------------------------------------------------------------------
// Named settings groups
// ---------------------------------------------------------------------------
// Three places in the configuration ask the owner for numbers they cannot
// reason about one at a time. A brighter glass with the same dim delay spends
// the cost twice over; a settling time means nothing without the hold that
// qualifies it; a reminder interval is a rhythm rather than a figure. Each is
// offered as a short list of named points, with the numbers themselves kept
// behind a disclosure for anyone who wants them.
//
// Nothing here is stored, and that is the whole design. The existing fields
// stay the record; a preset is a point in their space, matched on the way out
// and expanded on the way in. So there is no schema field, no version bump and
// no migration - and an owner who moves one number by hand has not created a
// state the configuration has to remember. They have simply stopped matching,
// and match*() says so by returning CUSTOM.
//
// The middle entry of every list is the shipped default exactly, so a cube that
// has never been configured resolves to a name rather than to Custom.

// Not an option the owner can pick. It is a readout of a state they reached by
// moving a number themselves, and DESIGN.md 14 is the rule it answers to:
// readouts are not buttons.
constexpr uint8_t PRESET_CUSTOM = 0xFF;

struct PowerSettings {
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint8_t timerBrightness;
  uint16_t timerDimAfterSeconds;
  uint32_t dimAfterSeconds;
  // Zero is never. Otherwise at least dimAfterSeconds, which validate() and
  // the form both hold it to.
  uint32_t screenOffAfterSeconds;
  uint32_t deepSleepAfterSeconds;
};

struct PowerPreset {
  const char* name;
  // What it does on the desk, never what it yields. The backlight is around
  // 8 mA of a ~115 mA budget (docs/HARDWARE_NOTES.md, "Where the current goes"), and the cube's
  // own time-remaining figure is a measured slope that takes the better part
  // of half an hour to notice a change - so a preset quoting hours would be
  // quoting the load it had just replaced. So each says what the glass looks like first - how a
  // running timer dims and when the idle clock goes dark, the figures below -
  // and only the direction of the battery cost after it (A53). Setup and
  // Settings both print it. The timer levels rest on docs/HARDWARE_TEST_PLAN.md
  // 5.8: on the owner's desk 30/255 reads at a glance from the chair, so
  // Balanced dims to that and the others step either side of it.
  const char* effect;
  PowerSettings values;
};

// Three, like the desk and reminder groups, and the three setup has always
// offered. 1.0.0 had a fourth, Brighter screen, between Balanced and Brightest;
// a step that small read as a fourth thing to decide rather than a choice, and
// Settings was the only place it appeared. Its figures are kept below
// (POWER_BRIGHTER_SCREEN_1_0) for the cubes that hold them.
constexpr uint8_t POWER_PRESET_COUNT = 3;
// The length of the lists schemas 15 to 18 shipped, which had all four.
constexpr uint8_t LEGACY_POWER_PRESET_COUNT = 4;

// deepSleepEnabled is deliberately absent. It takes the cube off the network,
// which is a different kind of choice from how bright the glass is, so picking
// the battery end of a list never switches it on or off. A new cube ships with
// it on (ConfigStore::factoryDefaults()); after that it is the owner's.
//
// The idle figures are the ones the owner notices. An idle clock used to hold
// full brightness for fifteen minutes and then sit at the standby level for as
// long as the battery lasted. Each preset now dims a clock nobody is reading
// within minutes and switches the glass off a few minutes after that; the cube
// itself stays awake, on the network and listening for a touch or a lift,
// until the deep-sleep delay - if deep sleep is on.
//
// The timer levels are set by legibility, not by what draws least. 30/255 is
// the level the owner read at a glance across a desk (HARDWARE_TEST_PLAN.md
// 5.8), and the backlight is linear in its duty: on the modelled 8 mA at 60,
// each step of 10 is about 1.3 mA of a ~50 mA load. Longest battery's whole
// glass runs at 30 already, so its timer goes to 20 - a visible step down,
// still read at arm's length - rather than back to the old 6, a glow nobody
// could read, which would save under 2 mA more (about 4% of the load).
// Brightest sits above Balanced at 50, the top of the range, so the list
// still rises.
constexpr PowerPreset POWER_PRESETS[POWER_PRESET_COUNT] = {
    {"Longest battery",
     "A low glass throughout: the timer dims after 20 seconds to a level read "
     "at arm's length, and the idle clock goes dark after five minutes. Lasts "
     "longest on battery.",
     {30, 1, 20, 20, 60UL, 300UL, 900UL}},
    {"Balanced",
     "The timer dims after a minute to a level still read at a glance across "
     "a desk, and the idle clock goes dark after ten. A middle path for "
     "battery.",
     {60, 3, 30, 60, 120UL, 600UL, 3600UL}},
    {"Brightest",
     "As bright as the glass goes: the timer stays bright for five minutes and "
     "the idle clock for an hour. Uses the most battery.",
     {200, 10, 50, 300, 900UL, 3600UL, 14400UL}},
};

// Brighter screen as 1.0.0 shipped it. No longer offered: a cube that holds
// these figures keeps them and reads Custom, which is what any hand-set screen
// reads, and its Advanced block shows them. Kept so the schema-19 step below
// still moves an 0.15.0 owner who picked it to what 1.0.0 would have given
// them, rather than to the neighbour that took its index.
constexpr PowerSettings POWER_BRIGHTER_SCREEN_1_0 = {120, 6, 40, 180, 300UL,
                                                     1800UL, 7200UL};

// The list as schemas 16 to 18 shipped it, which differs from 1.0.0's only in
// the timer levels (6, 12, 20 and 30). The schema-19 step moves an owner still
// on one of these exactly to the same name's new level, through
// legacyPowerPresetValues(); anything else keeps its figures.
constexpr PowerSettings POWER_PRESETS_V18[LEGACY_POWER_PRESET_COUNT] = {
    {30, 1, 6, 20, 60UL, 300UL, 900UL},
    {60, 3, 12, 60, 120UL, 600UL, 3600UL},
    {120, 6, 20, 180, 300UL, 1800UL, 7200UL},
    {200, 10, 30, 300, 900UL, 3600UL, 14400UL},
};

// The list as schema 15 shipped it, kept only so that migration can tell an
// owner who picked a name from one who typed numbers. A cube still on one of
// these is moved to the preset of the same name; anything else keeps its
// figures and is given an off delay in proportion (migratedScreenOffSeconds).
struct PowerSettingsV15 {
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint8_t timerBrightness;
  uint16_t timerDimAfterSeconds;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
};

constexpr PowerSettingsV15 POWER_PRESETS_V15[LEGACY_POWER_PRESET_COUNT] = {
    {30, 1, 6, 20, 120UL, 900UL},
    {60, 3, 12, 60, 900UL, 3600UL},
    {120, 6, 20, 180, 1800UL, 7200UL},
    {200, 10, 30, 300, 3600UL, 14400UL},
};

constexpr uint8_t matchPowerPresetV15(const PowerSettingsV15& v) {
  for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
    const PowerSettingsV15& p = POWER_PRESETS_V15[index];
    if (v.activeBrightness == p.activeBrightness &&
        v.standbyBrightness == p.standbyBrightness &&
        v.timerBrightness == p.timerBrightness &&
        v.timerDimAfterSeconds == p.timerDimAfterSeconds &&
        v.dimAfterSeconds == p.dimAfterSeconds &&
        v.deepSleepAfterSeconds == p.deepSleepAfterSeconds) {
      return index;
    }
  }
  return PRESET_CUSTOM;
}

constexpr bool powerSettingsEqual(const PowerSettings& a,
                                  const PowerSettings& b) {
  return a.activeBrightness == b.activeBrightness &&
         a.standbyBrightness == b.standbyBrightness &&
         a.timerBrightness == b.timerBrightness &&
         a.timerDimAfterSeconds == b.timerDimAfterSeconds &&
         a.dimAfterSeconds == b.dimAfterSeconds &&
         a.screenOffAfterSeconds == b.screenOffAfterSeconds &&
         a.deepSleepAfterSeconds == b.deepSleepAfterSeconds;
}

constexpr uint8_t matchPowerPreset(const PowerSettings& current) {
  for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
    if (powerSettingsEqual(current, POWER_PRESETS[index].values)) return index;
  }
  return PRESET_CUSTOM;
}

// Which schema-16-to-18 preset a stored record is still on exactly, or
// PRESET_CUSTOM. Only the schema-19 migration asks.
constexpr uint8_t matchPowerPresetV18(const PowerSettings& stored) {
  for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
    if (powerSettingsEqual(stored, POWER_PRESETS_V18[index])) return index;
  }
  return PRESET_CUSTOM;
}

// What a preset from one of the four-entry lists above (an index from
// matchPowerPresetV15() or matchPowerPresetV18()) becomes on this firmware: the
// same name's figures, and for the retired Brighter screen the figures 1.0.0
// gave it. Indexing POWER_PRESETS with a legacy index would put Brighter screen
// owners on Brightest, and read past the end for Brightest itself.
constexpr PowerSettings legacyPowerPresetValues(uint8_t legacyIndex) {
  return legacyIndex == 0   ? POWER_PRESETS[0].values
         : legacyIndex == 1 ? POWER_PRESETS[1].values
         : legacyIndex == 2 ? POWER_BRIGHTER_SCREEN_1_0
                            : POWER_PRESETS[2].values;
}
static_assert(LEGACY_POWER_PRESET_COUNT == 4 && POWER_PRESET_COUNT == 3,
              "legacyPowerPresetValues() maps the four old names onto three");

// How the cube reads the desk: the grace period before a new side starts
// timing, and the hold that qualifies a side as chosen. These two were the
// obscurest controls on the page - one was labelled in milliseconds - and they
// are the pair a knocked desk moves together.
struct DeskSettings {
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
};

struct DeskPreset {
  const char* name;
  const char* effect;
  DeskSettings values;
};

constexpr uint8_t DESK_PRESET_COUNT = 3;

constexpr DeskPreset DESK_PRESETS[DESK_PRESET_COUNT] = {
    {"Quick to notice", "Starts timing almost as soon as the cube lands.",
     {2, 400}},
    {"Balanced", "Waits long enough to tell a turn from a pass.", {3, 800}},
    {"Ignores knocks", "For a desk that gets bumped, or a cube that is handled.",
     {8, 2000}},
};

constexpr uint8_t matchDeskPreset(const DeskSettings& current) {
  for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
    const DeskSettings& v = DESK_PRESETS[index].values;
    if (current.provisionalSeconds == v.provisionalSeconds &&
        current.stableOrientationMs == v.stableOrientationMs) {
      return index;
    }
  }
  return PRESET_CUSTOM;
}

// The three product reminders move together as a rhythm; the manual one is the
// owner's own and keeps whatever interval they gave it. Manual being last in
// LifeSupportKind is what lets the fixed three be a prefix of the array.
constexpr uint8_t LIFE_SUPPORT_FIXED_KINDS = LIFE_SUPPORT_KINDS - 1;
static_assert(lifeSupportIndex(LifeSupportKind::Manual) ==
                  LIFE_SUPPORT_FIXED_KINDS,
              "the manual reminder must stay last, or a cadence would write "
              "over the interval the owner set for it");

struct ReminderCadence {
  const char* name;
  const char* effect;
  // Indexed as LifeSupportKind declares: Stretch, Hydration, Screen.
  uint16_t intervalMinutes[LIFE_SUPPORT_FIXED_KINDS];
};

constexpr uint8_t REMINDER_CADENCE_COUNT = 3;

constexpr ReminderCadence REMINDER_CADENCES[REMINDER_CADENCE_COUNT] = {
    {"Occasional", "Fewer interruptions.", {60, 90, 30}},
    // The shipped default: a new cube's intervals (HYDRATION_FIRST_BOOT_MINUTES
    // moved the drink from an hour to half an hour). An owner still on the old
    // Regular of 30, 60 and 20 keeps those figures and reads as Custom until a
    // rhythm is picked; no migration moves an interval the owner holds.
    {"Regular", "Move and drink every 30 minutes, eyes every 20. Never two at once.", {30, 30, 20}},
    {"Frequent", "More often, for long desk days.", {20, 30, 15}},
};

constexpr uint8_t matchReminderCadence(const uint16_t* intervalMinutes) {
  for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
    bool same = true;
    for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
      if (intervalMinutes[kind] !=
          REMINDER_CADENCES[index].intervalMinutes[kind]) {
        same = false;
      }
    }
    if (same) return index;
  }
  return PRESET_CUSTOM;
}

// Which control the owner actually moved, for a form that posts both a named
// choice and the numbers underneath it.
//
// A collapsed <details> still submits the fields inside it, so the numbers
// always arrive whether or not anyone opened the block. The page therefore
// sends back the preset it rendered, and a posted value that differs from it is
// the owner moving the row - which wins, because the numbers it arrived with
// are the ones the row was chosen to replace. When the two agree the row was
// not touched and the numbers are the intent.
//
// An out-of-range posted value is never a choice: PRESET_CUSTOM arrives that
// way whenever no row is checked, which is exactly the untouched Custom case.
constexpr bool presetChosen(long posted, long rendered, uint8_t count) {
  return posted != rendered && posted >= 0 && posted < static_cast<long>(count);
}

// ---------------------------------------------------------------------------
// History records and the export (batch B of the second user-journey review)
// ---------------------------------------------------------------------------

// Version 3 of the history line. It adds the record's UTC offset ("tz", in
// minutes, so a past day stays where it fell after the owner changes zone),
// an "extension" mode for +5, the "ended" and "kept" statuses for an owner's
// own choices, and an "unconfirmed" mark on a timer the idle guard closed with
// nobody there to answer. Every reader still takes versions 1 and 2: a field a
// line lacks falls back to what that version meant.
//
// Version 4 adds "tzEnd", the offset the end fell in, written only when it is
// not the start's: a timer across a clock change. Without it the CSV showed
// such a timer's end an hour out. A version 4 line without "tzEnd" ended in
// its start's zone; a version 3 line is derived (recordEndOffset below).
//
// Version 5 adds the amendment lines - exclude, restore, trim and note - that
// make history amendable without rewriting it (see "History record version 5"
// below). Timers and sessions are written exactly as in version 4, so every
// reader of them is unchanged.
constexpr uint8_t HISTORY_RECORD_VERSION = 5;

// How a timer closed. Owner choices and the cube's own decisions are kept
// apart, because a timesheet reads "interrupted" as something going wrong.
enum class TimerOutcome : uint8_t {
  Completed,    // A countdown reached its target.
  Switched,     // The owner turned to another activity.
  Ended,        // The owner ended the timer or the session.
  Kept,         // Overtime after the bell, filed by Keep.
  Interrupted,  // The cube closed it: timeout, battery, restart, nobody there.
};

constexpr const char* timerOutcomeName(TimerOutcome outcome) {
  return outcome == TimerOutcome::Completed  ? "completed"
         : outcome == TimerOutcome::Switched ? "switched"
         : outcome == TimerOutcome::Ended    ? "ended"
         : outcome == TimerOutcome::Kept     ? "kept"
                                             : "interrupted";
}

// A +5 extension is a countdown but not a Pomodoro: written as one, it was
// tallied as a finished Pomodoro on the dashboard and in every export (D3).
constexpr const char* timerModeName(bool pomodoro, bool extension) {
  return extension ? "extension" : (pomodoro ? "pomodoro" : "open");
}

inline bool countsAsPomodoro(const char* kind, const char* mode) {
  return kind && mode && strcmp(kind, "work") == 0 &&
         strcmp(mode, "pomodoro") == 0;
}

// The status a line written before version 3 would carry now. An open timer
// has no target to complete, and those lines say "completed" for the owner
// ending one; that is "ended". Nothing else on an old line can be told apart
// from what it was filed as, so the rest is read as written.
inline const char* recordStatusName(int version, const char* mode,
                                    const char* status) {
  if (status == nullptr) return "";
  if (version < 3 && mode && strcmp(mode, "open") == 0 &&
      strcmp(status, "completed") == 0) {
    return "ended";
  }
  return status;
}

// seconds / unitSeconds to exactly four decimal places, rounded half up in
// integer arithmetic. Two places per row was the D1 bug: 25 minutes is 0.4167
// h, written as 0.42, and a column of them summed to a figure nobody worked.
inline void fixed4Text(uint64_t seconds, uint32_t unitSeconds, char* out,
                       size_t size) {
  if (out == nullptr || size == 0) return;
  if (unitSeconds == 0) {
    snprintf(out, size, "0.0000");
    return;
  }
  const uint64_t scaled = (seconds * 10000ULL + unitSeconds / 2) / unitSeconds;
  snprintf(out, size, "%llu.%04llu",
           static_cast<unsigned long long>(scaled / 10000ULL),
           static_cast<unsigned long long>(scaled % 10000ULL));
}

// ISO 8601 offset, "+01:00". Half- and three-quarter-hour zones exist.
inline void utcOffsetText(int32_t minutes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const char sign = minutes < 0 ? '-' : '+';
  // Real offsets stay within a day. The clamp holds a corrupt record's figure
  // to two hour digits, which also lets GCC prove the text fits the caller's
  // 12-byte buffer (-Wformat-truncation), and keeps INT32_MIN from overflowing
  // on negation.
  const int64_t wide = minutes < 0 ? -static_cast<int64_t>(minutes) : minutes;
  const unsigned magnitude = static_cast<unsigned>(wide > 5999 ? 5999 : wide);
  snprintf(out, size, "%c%02u:%02u", sign, magnitude / 60u, magnitude % 60u);
}

// localCivilSeconds is the local wall clock read as if it were UTC (days from
// civilDayNumber times 86400 plus the time of day). newlib's struct tm has no
// tm_gmtoff, so this is how the offset is recovered from localtime_r().
constexpr int32_t utcOffsetMinutesFor(int64_t localCivilSeconds, int64_t utc) {
  return static_cast<int32_t>((localCivilSeconds - utc) / 60);
}

// The zone a record's end fell in, worked out from the zone installed now.
// That zone is trusted only if it gives the record's start the offset the
// record holds: a line written in Tokyo and read in London learns nothing
// about Tokyo's clocks from London's, and keeps its start's offset.
constexpr int32_t endOffsetMinutes(int32_t startOffset, int32_t installedAtStart,
                                   int32_t installedAtEnd) {
  return installedAtStart == startOffset ? installedAtEnd : startOffset;
}

// The offset a record's end is shown in. hasEnd is a "tzEnd" on the line;
// zoned is a "tz". A line with no zone is shown wholly in the zone installed
// now, as every reader before version 3 did.
constexpr int32_t recordEndOffset(int version, bool zoned, int32_t startOffset,
                                  bool hasEnd, int32_t endOffset,
                                  int32_t installedAtStart,
                                  int32_t installedAtEnd) {
  return hasEnd         ? endOffset
         : !zoned       ? installedAtEnd
         : version >= 4 ? startOffset
                        : endOffsetMinutes(startOffset, installedAtStart,
                                           installedAtEnd);
}

// Floor division, so a local time before 1970 still lands on its own day.
constexpr int32_t localDayOf(int64_t localSeconds) {
  return static_cast<int32_t>(localSeconds >= 0
                                  ? localSeconds / 86400
                                  : -((-localSeconds + 86399) / 86400));
}

// A timer's tracked seconds shared out across the local days they fall on
// (D11). Tracked time is taken as running from the start without a break: a
// record holds its start and its total, not where its pauses were, so this is
// the reading that needs nothing the record does not have - and it is the one
// that puts 23:40 to 00:05 as twenty minutes yesterday and five today.
template <typename Fn>
inline void forEachLocalDayShare(int64_t localStart, uint32_t duration, Fn&& fn) {
  int64_t cursor = localStart;
  uint32_t left = duration;
  while (left > 0) {
    const int32_t day = localDayOf(cursor);
    const int64_t nextMidnight = static_cast<int64_t>(day + 1) * 86400;
    const int64_t room = nextMidnight - cursor;
    const uint32_t share =
        room < static_cast<int64_t>(left) ? static_cast<uint32_t>(room) : left;
    fn(day, share);
    left -= share;
    cursor = nextMidnight;
  }
}

// The same reading against an instant rather than a day, for the browser's
// "today": the part of [start, start + duration) at or after since.
constexpr uint32_t secondsAtOrAfter(int64_t start, uint32_t duration,
                                    int64_t since) {
  return start >= since ? duration
         : start + static_cast<int64_t>(duration) <= since
             ? 0
             : static_cast<uint32_t>(start + static_cast<int64_t>(duration) - since);
}

// How many bytes of text fit in maxBytes without cutting a UTF-8 sequence. An
// activity name was copied with strlcpy into 25 bytes, so a name whose 24th
// byte fell inside an accented letter was stored, shown and exported with half
// a character on the end (D8).
inline size_t utf8FitLength(const char* text, size_t maxBytes) {
  if (text == nullptr) return 0;
  size_t length = strnlen(text, maxBytes + 1);
  if (length <= maxBytes) return length;
  length = maxBytes;
  // Back off any continuation bytes, then the lead byte they belonged to.
  while (length > 0 &&
         (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) {
    --length;
  }
  return length;
}

inline void utf8Copy(char* dst, const char* src, size_t size) {
  if (dst == nullptr || size == 0) return;
  const size_t length = utf8FitLength(src, size - 1);
  if (length) memcpy(dst, src, length);
  dst[length] = '\0';
}

// How far the last export reached (D12). It used to be the newest record's
// start time, which a record written before the clock was set (start 0) can
// never be behind - so "N added since your last export" never cleared - and
// whose date was offered as the day the export was taken. Now it is a place
// in the store: the segment the active file will be sealed as, and how far
// into it the export read. Appends only ever land after it, and trimming only
// removes segments before it, so the comparison stays true for both.
struct ExportMark {
  bool positional = false;
  uint16_t segment = 0;
  uint32_t offset = 0;
  int64_t takenAt = 0;        // When the export was served; 0 if the clock was unset.
  int64_t legacyThrough = 0;  // A mark from before version 3: the newest start.
};

inline bool parseExportMark(const char* text, ExportMark& out) {
  out = ExportMark{};
  if (text == nullptr || *text == '\0') return false;
  if (text[0] == 'P') {
    unsigned long segment = 0, offset = 0;
    long long taken = 0;
    if (sscanf(text, "P %lu %lu %lld", &segment, &offset, &taken) != 3) {
      return false;
    }
    if (segment > 65535UL) return false;
    out.positional = true;
    out.segment = static_cast<uint16_t>(segment);
    out.offset = static_cast<uint32_t>(offset);
    out.takenAt = static_cast<int64_t>(taken);
    return true;
  }
  char* end = nullptr;
  const long long through = strtoll(text, &end, 10);
  if (end == text || through <= 0) return false;
  out.legacyThrough = static_cast<int64_t>(through);
  return true;
}

inline void exportMarkText(const ExportMark& mark, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "P %u %lu %lld", static_cast<unsigned>(mark.segment),
           static_cast<unsigned long>(mark.offset),
           static_cast<long long>(mark.takenAt));
}

constexpr bool afterExportMark(const ExportMark& mark, uint16_t segment,
                               uint32_t offset) {
  return segment > mark.segment ||
         (segment == mark.segment && offset >= mark.offset);
}

// Item 21 (D9). The checkpoint is rewritten after every finish so it no longer
// carries the timer just written; if that write failed, the next boot would
// recover the same timer again. A recovered timer is skipped when the newest
// record is that timer: same session, side and start, and at least as long as
// the checkpoint says it was. The length is what separates it from a later
// timer on the same side while the clock was unset, when both starts read 0.
constexpr bool recoveredTimerAlreadyRecorded(
    uint32_t checkpointSession, uint8_t checkpointSide, int64_t checkpointStart,
    uint32_t checkpointSeconds, uint32_t recordSession, uint8_t recordSide,
    int64_t recordStart, uint32_t recordSeconds) {
  return checkpointSession == recordSession && checkpointSide == recordSide &&
         checkpointStart == recordStart && recordSeconds >= checkpointSeconds;
}

// ---------------------------------------------------------------------------
// History record version 5: amendments (B4, decision D1)
// ---------------------------------------------------------------------------
//
// History is append-only and amendable. A timer the owner forgot to stop is
// not corrected by rewriting its line - the store never rewrites a record, and
// a rewrite needs exactly the free space a full store does not have - but by
// appending a second line that says what to make of the first:
//
//   exclude  the timer counts towards nothing from here on
//   restore  the timer counts as it was recorded again, undoing both of these
//   trim     the timer ended earlier than recorded; never later
//   note     a short note on a session; the newest replaces any before it
//
// Each is a line like any other, sealed with the store's checksum, so a torn or
// altered amendment is skipped exactly as a torn record is. The original line
// is never touched: every amendment can be undone, and an export carries the
// record and what was later decided about it as two separate lines.
//
// A target is named by its place in the store, which is fixed for the life of
// the line: segments are numbered upwards and never reused, and a line never
// moves within its file (repair() pads a damaged line rather than closing the
// gap). The segment is written relative to the amendment's own - "segBack"
// segments earlier, 0 being its own file - so the place survives an import,
// which renumbers segments from 1 but keeps their spacing and every offset,
// and an imported amendment is byte for byte the one exported, checksum
// included. The target's own checksum rides along as "target", so a place
// that no longer holds that line - a segment trimmed away, a line lost to
// damage - names nothing rather than naming the wrong timer.
//
// None of the amendment lines carries "start", "end", "duration", "side" or
// "kind". Firmware that predates them reads every figure from those fields, so
// on a downgrade an amendment adds nothing to any total.

static_assert(HISTORY_RECORD_VERSION == 5, "amendments are record version 5");

inline uint32_t historyCrc32Update(uint32_t crc, const char* text, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    crc ^= static_cast<uint8_t>(text[i]);
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0U - (crc & 1U)));
    }
  }
  return crc;
}

// The store's checksum: CRC-32 of the line without its crc field, closing
// brace kept. One implementation, so a line the tests seal is a line the cube
// accepts.
inline uint32_t historyCrc32(const char* text, size_t length) {
  return ~historyCrc32Update(0xFFFFFFFFUL, text, length);
}

// Where the line's ",\"crc\":\"" field starts. The last one: a field of that
// shape inside owner text would be escaped, so only the real one is unquoted,
// and the real one is always last.
inline long historyCrcMarker(const char* line, size_t length) {
  static const char MARKER[] = ",\"crc\":\"";
  const size_t width = sizeof(MARKER) - 1;
  if (line == nullptr || length < width) return -1;
  for (size_t i = length - width + 1; i-- > 0;) {
    if (memcmp(line + i, MARKER, width) == 0) return static_cast<long>(i);
  }
  return -1;
}

inline int8_t hexDigitValue(char c) {
  if (c >= '0' && c <= '9') return static_cast<int8_t>(c - '0');
  if (c >= 'A' && c <= 'F') return static_cast<int8_t>(c - 'A' + 10);
  if (c >= 'a' && c <= 'f') return static_cast<int8_t>(c - 'a' + 10);
  return -1;
}

inline bool parseHex8(const char* text, uint32_t& out) {
  uint32_t value = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    const int8_t digit = text ? hexDigitValue(text[i]) : -1;
    if (digit < 0) return false;
    value = (value << 4) | static_cast<uint32_t>(digit);
  }
  out = value;
  return true;
}

// The checksum a line carries, read rather than recomputed. This is the
// line's identity in an amendment's "target".
inline bool historyLineCrc(const char* line, size_t length, uint32_t& out) {
  const long marker = historyCrcMarker(line, length);
  if (marker < 0) return false;
  const size_t value = static_cast<size_t>(marker) + 8;
  if (value + 8 > length) return false;
  return parseHex8(line + value, out);
}

inline bool historyLineValid(const char* line, size_t length) {
  if (line == nullptr || length < 2 || line[0] != '{' || line[length - 1] != '}') {
    return false;
  }
  uint32_t expected = 0;
  if (!historyLineCrc(line, length, expected)) return false;
  // Exactly ,"crc":"XXXXXXXX"} to the end, as every writer leaves it. The
  // reader this replaced checked the eight digits and the final brace but not
  // the quote between them, so that byte could be anything.
  const long marker = historyCrcMarker(line, length);
  if (static_cast<size_t>(marker) + 18 != length || line[length - 2] != '"') return false;
  uint32_t crc = historyCrc32Update(0xFFFFFFFFUL, line, static_cast<size_t>(marker));
  crc = historyCrc32Update(crc, "}", 1);
  return ~crc == expected;
}

// payload is a whole object with no crc yet. Writes it sealed, the crc field
// before the closing brace. Returns the sealed length; 0 if it did not fit.
inline size_t historySeal(const char* payload, size_t length, char* out, size_t size) {
  if (payload == nullptr || out == nullptr || length < 2 ||
      payload[length - 1] != '}') {
    return 0;
  }
  const size_t sealed = length - 1 + 17 + 1;  // ,"crc":"XXXXXXXX"}
  if (sealed + 1 > size) return 0;
  const uint32_t crc = historyCrc32(payload, length);
  memmove(out, payload, length - 1);
  snprintf(out + length - 1, size - (length - 1), ",\"crc\":\"%08lX\"}",
           static_cast<unsigned long>(crc));
  return sealed;
}

// ---- Reading fields ---------------------------------------------------------
//
// The first `"key":` on the line that is really a key: the store writes
// compact JSON, so a key's opening quote always follows '{' or ','. A quote
// inside owner text is escaped, so `\"start\":` in an activity name cannot pass
// for the field. Amendment lines go further and keep no quote in a note at
// all (encodeHistoryNote).
inline const char* jsonFieldValue(const char* line, const char* key) {
  if (line == nullptr || key == nullptr) return nullptr;
  const size_t keyLength = strlen(key);
  for (const char* p = strchr(line, '"'); p != nullptr; p = strchr(p + 1, '"')) {
    if (p > line && (p[-1] == '{' || p[-1] == ',') &&
        strncmp(p + 1, key, keyLength) == 0 && p[1 + keyLength] == '"' &&
        p[2 + keyLength] == ':') {
      return p + 3 + keyLength;
    }
  }
  return nullptr;
}

inline bool jsonFieldIntFound(const char* line, const char* key, int64_t& out) {
  const char* value = jsonFieldValue(line, key);
  if (value == nullptr) return false;
  const char* end = value;
  while ((*end >= '0' && *end <= '9') || *end == '-') ++end;
  if (end == value) return false;
  char digits[24];
  const size_t length = static_cast<size_t>(end - value);
  if (length >= sizeof(digits)) return false;
  memcpy(digits, value, length);
  digits[length] = '\0';
  out = static_cast<int64_t>(strtoll(digits, nullptr, 10));
  return true;
}

inline int64_t jsonFieldInt(const char* line, const char* key, int64_t fallback = 0) {
  int64_t value = 0;
  return jsonFieldIntFound(line, key, value) ? value : fallback;
}

// A string field's raw text, escapes kept, cut at size - 1. False if absent.
inline bool jsonFieldText(const char* line, const char* key, char* out, size_t size) {
  if (out == nullptr || size == 0) return false;
  out[0] = '\0';
  const char* value = jsonFieldValue(line, key);
  if (value == nullptr || *value != '"') return false;
  ++value;
  size_t written = 0;
  bool escaped = false;
  for (; *value; ++value) {
    if (!escaped && *value == '"') break;
    escaped = !escaped && *value == '\\';
    if (written + 1 < size) out[written++] = *value;
  }
  out[written] = '\0';
  return true;
}

// ---- Record kinds -----------------------------------------------------------

enum class HistoryRecordKind : uint8_t {
  Activity,  // A timer. Version 1 lines carry no "record" and are timers.
  Session,
  Exclude,
  Restore,
  Trim,
  Note,
  Unknown,   // A kind from newer firmware: in no figure, and never a guess.
};

inline HistoryRecordKind historyRecordKind(const char* line) {
  char value[12];
  if (!jsonFieldText(line, "record", value, sizeof(value)) || value[0] == '\0' ||
      strcmp(value, "activity") == 0) {
    return HistoryRecordKind::Activity;
  }
  if (strcmp(value, "session") == 0) return HistoryRecordKind::Session;
  if (strcmp(value, "exclude") == 0) return HistoryRecordKind::Exclude;
  if (strcmp(value, "restore") == 0) return HistoryRecordKind::Restore;
  if (strcmp(value, "trim") == 0) return HistoryRecordKind::Trim;
  if (strcmp(value, "note") == 0) return HistoryRecordKind::Note;
  return HistoryRecordKind::Unknown;
}

constexpr bool historyAmendmentKind(HistoryRecordKind kind) {
  return kind == HistoryRecordKind::Exclude || kind == HistoryRecordKind::Restore ||
         kind == HistoryRecordKind::Trim || kind == HistoryRecordKind::Note;
}

constexpr const char* historyRecordKindName(HistoryRecordKind kind) {
  return kind == HistoryRecordKind::Activity  ? "activity"
         : kind == HistoryRecordKind::Session ? "session"
         : kind == HistoryRecordKind::Exclude ? "exclude"
         : kind == HistoryRecordKind::Restore ? "restore"
         : kind == HistoryRecordKind::Trim    ? "trim"
         : kind == HistoryRecordKind::Note    ? "note"
                                              : "";
}

// ---- Trim -------------------------------------------------------------------
//
// Earlier only. A later end would count time the cube never tracked, so it is
// refused rather than clamped, here and again wherever a trim is read. A timer
// written before the clock was set has no end to move.
constexpr bool trimAllowed(int64_t start, int64_t end, int64_t until) {
  return start > 0 && end > start && until >= start && until < end;
}

// The same rule for both ends at once, as the history page's Edit sends them:
// a timer can be shortened from either side and never lengthened past what
// the cube recorded. from <= until, so a timer can be cut down to nothing, and
// at least one end has to move, or it is not a change.
constexpr bool trimRangeAllowed(int64_t start, int64_t end, int64_t from, int64_t until) {
  return start > 0 && end > start && from >= start && until <= end && from <= until &&
         (from > start || until < end);
}

// The record holds a total and its two ends, not where its pauses fell, so
// the seconds after the new end are taken to have all been tracked: the
// smaller reading, and the one that can never count a paused minute as work.
// For the timer left running by mistake - the case trim is for - it is exact.
constexpr uint32_t trimmedSeconds(int64_t end, uint32_t duration, int64_t until) {
  return end - until >= static_cast<int64_t>(duration)
             ? 0
             : static_cast<uint32_t>(duration - static_cast<uint32_t>(end - until));
}

// And from both ends: the seconds cut from the start are taken as tracked too,
// for the same reason - the smaller reading, never a paused minute as work.
constexpr uint32_t rangeTrimmedSeconds(int64_t start, int64_t end, uint32_t duration,
                                       int64_t from, int64_t until) {
  return (from - start) + (end - until) >= static_cast<int64_t>(duration)
             ? 0
             : static_cast<uint32_t>(duration -
                                     static_cast<uint32_t>((from - start) + (end - until)));
}

// ---- Amending from a page (B11) ---------------------------------------------
//
// The history page names a record by one form field, "segment.offset.crc" -
// the place an amendment is written against, and the checksum of the line the
// owner was looking at. One token rather than three fields because every timer
// row carries it, and the page holds up to twenty cards of twenty rows.
//
// The token arrives from a form, so it is read as hostile: decimal digits and
// eight hex digits exactly, nothing before or after, segment 0 (no segment)
// refused. A token that parses still names nothing until the store has found
// that checksum at that place.

inline size_t historyPlaceToken(uint16_t segment, uint32_t offset, uint32_t crc,
                                char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  const int written = snprintf(out, size, "%u.%lu.%08lx", static_cast<unsigned>(segment),
                               static_cast<unsigned long>(offset),
                               static_cast<unsigned long>(crc));
  if (written <= 0 || static_cast<size_t>(written) >= size) {
    out[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(written);
}

inline bool parseHistoryPlaceToken(const char* text, uint16_t& segment, uint32_t& offset,
                                   uint32_t& crc) {
  if (text == nullptr) return false;
  auto decimal = [&](const char*& p, uint64_t limit, uint64_t& value) {
    value = 0;
    const char* first = p;
    while (*p >= '0' && *p <= '9') {
      value = value * 10u + static_cast<uint64_t>(*p - '0');
      if (value > limit || p - first >= 10) return false;
      ++p;
    }
    return p != first;
  };
  const char* p = text;
  uint64_t seg = 0, off = 0;
  if (!decimal(p, UINT16_MAX, seg) || seg == 0 || *p++ != '.') return false;
  if (!decimal(p, UINT32_MAX, off) || *p++ != '.') return false;
  uint32_t value = 0;
  if (!parseHex8(p, value) || p[8] != '\0') return false;
  segment = static_cast<uint16_t>(seg);
  offset = static_cast<uint32_t>(off);
  crc = value;
  return true;
}

// An <input type=time> value: "HH:MM", or "HH:MM:SS" from a browser that
// shows seconds. Whatever the page displays, the value is always 24-hour.
inline bool parseClockInput(const char* text, uint8_t& hour, uint8_t& minute) {
  if (text == nullptr) return false;
  auto two = [](const char* p, uint8_t limit, uint8_t& out) {
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return false;
    out = static_cast<uint8_t>((p[0] - '0') * 10 + (p[1] - '0'));
    return out <= limit;
  };
  uint8_t h = 0, m = 0, s = 0;
  if (!two(text, 23, h) || text[2] != ':' || !two(text + 3, 59, m)) return false;
  if (text[5] == ':') {
    if (!two(text + 6, 59, s) || text[8] != '\0') return false;
  } else if (text[5] != '\0') {
    return false;
  }
  hour = h;
  minute = m;
  return true;
}

// The new end an owner means by a clock time: the first moment at that time
// of day on or after the timer started, on the wall clock the timer was
// written under (localStart is its start read that way, as localStartOf gives
// it). A timer left running past midnight is trimmed to the next morning's
// time if that is what follows its start. False for any time that is not
// strictly inside the timer - trim only ever moves an end earlier.
inline bool trimUntilFromClock(int64_t start, int64_t end, int64_t localStart,
                               uint8_t hour, uint8_t minute, int64_t& until) {
  if (start <= 0 || end <= start || hour > 23 || minute > 59) return false;
  const int64_t offset = localStart - start;
  int64_t day = localStart - (((localStart % 86400) + 86400) % 86400);
  int64_t local = day + static_cast<int64_t>(hour) * 3600 + static_cast<int64_t>(minute) * 60;
  if (local < localStart) local += 86400;
  const int64_t candidate = local - offset;
  if (!trimAllowed(start, end, candidate)) return false;
  until = candidate;
  return true;
}

// Edit's two clock times turned into a new start and end. Each field that
// still reads the minute the cube recorded means "leave this end alone" - the
// form shows a time to the minute, and a start of 15:57:23 sent back as 15:57
// is not a request to move it 23 seconds earlier, which would be refused as
// lengthening the timer. A time that does move is placed as Trim end places
// one: the first moment at that time of day on or after the timer started, on
// the wall clock it was written under. hour > 23 is a field that was not sent.
enum class TrimClock : uint8_t { Changed, Unchanged, OutOfRange };

inline TrimClock trimRangeFromClock(int64_t start, int64_t end, int64_t localStart,
                                    uint8_t fromHour, uint8_t fromMinute,
                                    uint8_t untilHour, uint8_t untilMinute,
                                    int64_t& from, int64_t& until) {
  if (start <= 0 || end <= start || fromMinute > 59 || untilMinute > 59) {
    return TrimClock::OutOfRange;
  }
  const int64_t offset = localStart - start;
  const int64_t day = localStart - (((localStart % 86400) + 86400) % 86400);
  auto minuteOf = [](int64_t local) {
    return static_cast<int32_t>((((local % 86400) + 86400) % 86400) / 60);
  };
  auto place = [&](uint8_t hour, uint8_t minute, int64_t recorded) {
    if (hour > 23) return recorded;
    if (minuteOf(recorded + offset) == hour * 60 + minute) return recorded;
    int64_t local = day + static_cast<int64_t>(hour) * 3600 + static_cast<int64_t>(minute) * 60;
    if (local < localStart) local += 86400;
    return local - offset;
  };
  from = place(fromHour, fromMinute, start);
  until = place(untilHour, untilMinute, end);
  if (from == start && until == end) return TrimClock::Unchanged;
  return trimRangeAllowed(start, end, from, until) ? TrimClock::Changed
                                                   : TrimClock::OutOfRange;
}

// ---- Notes ------------------------------------------------------------------

constexpr size_t HISTORY_NOTE_MAX_CHARS = 140;
constexpr size_t HISTORY_NOTE_MAX_BYTES = HISTORY_NOTE_MAX_CHARS * 4;
// Every character escaped to six bytes, the worst an encoded note can be.
constexpr size_t HISTORY_NOTE_MAX_ENCODED = HISTORY_NOTE_MAX_CHARS * 6;
// The buffer an amendment is prepared in, terminator included: the note at its
// worst plus every other field an amendment carries.
constexpr size_t HISTORY_AMENDMENT_PAYLOAD_MAX = HISTORY_NOTE_MAX_ENCODED + 200;

// ---- Segment size -------------------------------------------------------------
//
// The longest line an append can write. The amendment payload is the longest
// thing the cube writes, and an imported record is bounded below it (1 KB in
// Connectivity::importFeed). To that the store adds ,"crc":"XXXXXXXX" (17
// bytes), its own line ending, and the line ending that closes a torn line
// before it (two each).
constexpr uint32_t HISTORY_LINE_MAX_BYTES =
    static_cast<uint32_t>(HISTORY_AMENDMENT_PAYLOAD_MAX) - 1u + 17u + 4u;

// LittleFS on this core erases and allocates in the flash's 4 KB sectors.
constexpr uint32_t LITTLEFS_BLOCK_BYTES = 4096;

// How many bytes of file data `blocks` blocks can hold. LittleFS keeps a file
// as a CTZ skip-list: block n of the file, counting from 0, opens with
// ctz(n) + 1 four-byte pointers back to earlier blocks, and block 0 with none.
// So twelve blocks hold not 49152 bytes but 49076, and a file that is exactly
// 48 KB already needs a thirteenth.
constexpr uint32_t littlefsFileCapacity(uint32_t blocks, uint32_t blockBytes) {
  uint32_t data = 0;
  for (uint32_t n = 0; n < blocks; ++n) {
    uint32_t pointers = 0;
    if (n > 0) {
      uint32_t m = n;
      while ((m & 1u) == 0) {
        ++pointers;
        m >>= 1;
      }
      ++pointers;
    }
    data += blockBytes - pointers * 4u;
  }
  return data;
}

// A segment is sealed once the active file reaches HISTORY_SEGMENT_BYTES, which
// it can pass by at most one line. Up to 1.1.0 the threshold was 48 KB
// exactly, which meant every sealed segment ran a few hundred bytes into a
// thirteenth block: 4 KB of flash out of every 52 was spent holding the line
// that crossed the threshold. Leaving one longest line's room below twelve
// blocks seals every segment inside them, so the same partition keeps about a
// tenth more history.
constexpr uint32_t HISTORY_SEGMENT_BLOCKS = 12;
constexpr uint32_t HISTORY_SEGMENT_BYTES =
    littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS, LITTLEFS_BLOCK_BYTES) -
    HISTORY_LINE_MAX_BYTES + 1u;

static_assert(littlefsFileCapacity(1, 4096) == 4096 &&
                  littlefsFileCapacity(2, 4096) == 4096 + 4092 &&
                  littlefsFileCapacity(4, 4096) == 4096 * 4 - 4 * (1 + 2 + 1) &&
                  littlefsFileCapacity(12, 4096) == 49076,
              "LittleFS CTZ capacity: block n carries ctz(n) + 1 pointers");
// The line that crosses the threshold starts at most one byte below it.
static_assert(HISTORY_SEGMENT_BYTES - 1u + HISTORY_LINE_MAX_BYTES <=
                  littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS, LITTLEFS_BLOCK_BYTES),
              "a sealed segment must fit its blocks with the longest line included");
// Marked imports accept offsets up to twice the segment size. Exports from
// firmware that sealed at 48 KB carry offsets up to 48 KB plus one line, and
// must still be followed.
static_assert(2u * HISTORY_SEGMENT_BYTES > 48u * 1024u + HISTORY_LINE_MAX_BYTES,
              "older exports' segment offsets must stay inside the import's bound");

// The length of the well-formed UTF-8 sequence at p, or 0. Overlong forms,
// surrogates and anything past U+10FFFF are not well formed.
inline uint8_t utf8SequenceLength(const char* p, size_t left) {
  if (p == nullptr || left == 0) return 0;
  const uint8_t lead = static_cast<uint8_t>(p[0]);
  auto cont = [&](size_t i) {
    return i < left && (static_cast<uint8_t>(p[i]) & 0xC0) == 0x80;
  };
  if (lead < 0x80) return 1;
  if (lead >= 0xC2 && lead <= 0xDF) return cont(1) ? 2 : 0;
  if (lead >= 0xE0 && lead <= 0xEF) {
    if (!cont(1) || !cont(2)) return 0;
    const uint8_t second = static_cast<uint8_t>(p[1]);
    if (lead == 0xE0 && second < 0xA0) return 0;
    if (lead == 0xED && second > 0x9F) return 0;
    return 3;
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    if (!cont(1) || !cont(2) || !cont(3)) return 0;
    const uint8_t second = static_cast<uint8_t>(p[1]);
    if (lead == 0xF0 && second < 0x90) return 0;
    if (lead == 0xF4 && second > 0x8F) return 0;
    return 4;
  }
  return 0;
}

// Owner text made fit to keep: one line (any run of control characters and
// spaces becomes one space), no ill-formed bytes, no leading or trailing
// space, and at most HISTORY_NOTE_MAX_CHARS characters, cut between
// characters. Run on the way in and again on the way out, so a note that
// arrived in an import is held to the same rule as one typed on this cube.
inline size_t boundHistoryNote(const char* in, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  if (in == nullptr) {
    out[0] = '\0';
    return 0;
  }
  const size_t inLength = strlen(in);
  size_t written = 0, chars = 0;
  bool space = false;
  for (size_t i = 0; i < inLength && chars < HISTORY_NOTE_MAX_CHARS;) {
    const uint8_t c = static_cast<uint8_t>(in[i]);
    if (c < 0x20 || c == 0x7F || c == ' ') {
      space = written > 0;
      ++i;
      continue;
    }
    const uint8_t length = utf8SequenceLength(in + i, inLength - i);
    if (length == 0) {
      ++i;
      continue;
    }
    const size_t need = length + (space ? 1u : 0u);
    if (written + need + 1 > size) break;
    if (space) {
      if (chars + 1 >= HISTORY_NOTE_MAX_CHARS) break;
      out[written++] = ' ';
      ++chars;
      space = false;
    }
    memmove(out + written, in + i, length);  // In place is allowed: out never passes in.
    written += length;
    ++chars;
    i += length;
  }
  out[written] = '\0';
  return written;
}

// Into the line. A quote or a backslash would let a note forge a field the
// readers trust, so neither is ever written as itself; the markup characters
// go the same way so the stored text is inert wherever it lands. Every page
// and file still escapes the note for itself.
inline size_t encodeHistoryNote(const char* text, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  out[0] = '\0';
  size_t written = 0;
  for (const char* p = text ? text : ""; *p; ++p) {
    const char c = *p;
    const bool escape = c == '"' || c == '\\' || c == '<' || c == '>' ||
                        c == '&' || c == '\'';
    const size_t need = escape ? 6 : 1;
    if (written + need + 1 > size) return 0;
    if (escape) {
      snprintf(out + written, size - written, "\\u%04x", static_cast<unsigned>(c));
    } else {
      out[written] = c;
    }
    written += need;
  }
  out[written] = '\0';
  return written;
}

// Out of the line: the field's raw text, from its first byte to its closing
// quote, back to the owner's words and then bounded again. Only ASCII escapes
// are honoured; anything else came from somewhere other than this firmware and
// is dropped rather than guessed at. Decoded straight into out, which is then
// bounded in place - the text only ever gets shorter - so a page reading a
// note holds no second copy of it on the loop task's stack.
inline size_t decodeHistoryNote(const char* raw, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  size_t written = 0;
  for (const char* p = raw ? raw : ""; *p && *p != '"' && written + 1 < size; ++p) {
    if (*p != '\\') {
      out[written++] = *p;
      continue;
    }
    ++p;
    if (*p == '\0') break;
    if (*p == 'u') {
      uint32_t code = 0;
      bool ok = true;
      for (uint8_t i = 1; i <= 4; ++i) {
        const int8_t digit = hexDigitValue(p[i]);
        if (digit < 0) {
          ok = false;
          break;
        }
        code = (code << 4) | static_cast<uint32_t>(digit);
      }
      if (!ok) break;
      p += 4;
      if (code >= 0x20 && code < 0x7F) out[written++] = static_cast<char>(code);
      else if (code < 0x20) out[written++] = ' ';
    } else if (*p == 'n' || *p == 'r' || *p == 't') {
      out[written++] = ' ';
    } else {
      out[written++] = *p;
    }
  }
  out[written] = '\0';
  return boundHistoryNote(out, out, size);
}

// Whether a note has anything left once bounded: an empty one clears.
inline bool historyNoteHasText(const char* note) {
  if (note == nullptr) return false;
  const size_t length = strlen(note);
  for (size_t i = 0; i < length;) {
    const uint8_t c = static_cast<uint8_t>(note[i]);
    if (c <= ' ' || c == 0x7F) {
      ++i;
      continue;
    }
    if (utf8SequenceLength(note + i, length - i)) return true;
    ++i;
  }
  return false;
}

// ---- Amendment lines ----------------------------------------------------------

struct HistoryAmendment {
  HistoryRecordKind kind = HistoryRecordKind::Unknown;
  uint16_t segBack = 0;   // Segments before the amendment's own; 0 is its own.
  uint32_t offset = 0;    // The target line's byte offset in its segment.
  uint32_t target = 0;    // The target line's checksum.
  int64_t until = 0;      // Trim: the new end (the recorded one if only the start moved).
  int64_t from = 0;       // Trim: the new start, or 0 to keep the recorded one.
  uint32_t sessionId = 0; // Note: the session it is written on.
  bool hasText = false;   // Note: false clears the session's note.
};

// The line before it is sealed. The note is the owner's plain text, bounded
// here whatever the caller did. Returns the payload length; 0 if refused.
inline size_t formatHistoryAmendment(const HistoryAmendment& a, const char* note,
                                     char* out, size_t size) {
  if (out == nullptr || size == 0 || !historyAmendmentKind(a.kind)) return 0;
  out[0] = '\0';
  int length = snprintf(out, size,
                        "{\"v\":%u,\"record\":\"%s\",\"segBack\":%u,\"offset\":%lu,"
                        "\"target\":\"%08lX\"",
                        static_cast<unsigned>(HISTORY_RECORD_VERSION),
                        historyRecordKindName(a.kind), static_cast<unsigned>(a.segBack),
                        static_cast<unsigned long>(a.offset),
                        static_cast<unsigned long>(a.target));
  if (length < 0 || static_cast<size_t>(length) >= size) return 0;
  size_t used = static_cast<size_t>(length);
  if (a.kind == HistoryRecordKind::Trim) {
    if (a.until <= 0 || a.until > static_cast<int64_t>(UINT32_MAX)) return 0;
    length = snprintf(out + used, size - used, ",\"until\":%lld",
                      static_cast<long long>(a.until));
    if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
    used += static_cast<size_t>(length);
    // Written only when the start moved, so a trim of the end alone is the
    // same line it always was and reads the same on older firmware.
    if (a.from != 0) {
      if (a.from < 0 || a.from > static_cast<int64_t>(UINT32_MAX)) return 0;
      length = snprintf(out + used, size - used, ",\"from\":%lld",
                        static_cast<long long>(a.from));
      if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
      used += static_cast<size_t>(length);
    }
  } else if (a.kind == HistoryRecordKind::Note) {
    if (a.sessionId == 0) return 0;
    length = snprintf(out + used, size - used, ",\"sessionId\":%lu,\"text\":\"",
                      static_cast<unsigned long>(a.sessionId));
    if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
    used += static_cast<size_t>(length);
    char bounded[HISTORY_NOTE_MAX_BYTES + 1];
    if (boundHistoryNote(note, bounded, sizeof(bounded)) > 0) {
      const size_t encoded = encodeHistoryNote(bounded, out + used, size - used);
      if (encoded == 0) return 0;
      used += encoded;
    }
    if (used + 2 > size) return 0;
    out[used++] = '"';
  }
  if (used + 2 > size) return 0;
  out[used++] = '}';
  out[used] = '\0';
  return used;
}

// Every field checked, not just found: a line with a valid checksum can still
// have been written by hand.
inline bool parseHistoryAmendment(const char* line, HistoryAmendment& out) {
  out = HistoryAmendment{};
  const HistoryRecordKind kind = historyRecordKind(line);
  if (!historyAmendmentKind(kind)) return false;
  int64_t segBack = 0, offset = 0;
  if (!jsonFieldIntFound(line, "segBack", segBack) || segBack < 0 || segBack > 65535) {
    return false;
  }
  if (!jsonFieldIntFound(line, "offset", offset) || offset < 0 || offset > 0x7FFFFFFFLL) {
    return false;
  }
  char target[12];
  if (!jsonFieldText(line, "target", target, sizeof(target)) || strlen(target) != 8 ||
      !parseHex8(target, out.target)) {
    return false;
  }
  out.kind = kind;
  out.segBack = static_cast<uint16_t>(segBack);
  out.offset = static_cast<uint32_t>(offset);
  if (kind == HistoryRecordKind::Trim) {
    if (!jsonFieldIntFound(line, "until", out.until) || out.until <= 0 ||
        out.until > static_cast<int64_t>(UINT32_MAX)) {
      return false;
    }
    if (jsonFieldIntFound(line, "from", out.from) &&
        (out.from <= 0 || out.from > static_cast<int64_t>(UINT32_MAX))) {
      return false;
    }
  } else if (kind == HistoryRecordKind::Note) {
    int64_t session = 0;
    if (!jsonFieldIntFound(line, "sessionId", session) || session <= 0 ||
        session > static_cast<int64_t>(UINT32_MAX)) {
      return false;
    }
    out.sessionId = static_cast<uint32_t>(session);
    char first[2];
    if (!jsonFieldText(line, "text", first, sizeof(first))) return false;
    out.hasText = first[0] != '\0';
  }
  return true;
}

// A note line's text, back to the owner's words.
inline size_t historyNoteText(const char* line, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  out[0] = '\0';
  if (historyRecordKind(line) != HistoryRecordKind::Note) return 0;
  const char* value = jsonFieldValue(line, "text");
  if (value == nullptr || *value != '"') return 0;
  return decodeHistoryNote(value + 1, out, size);
}

// Whether the line at the place an amendment names is the one it was written
// about: the same checksum, the right kind of record, and for a trim an end
// that really is earlier. Asked when an amendment is written and when one is
// imported; a fold asks the checksum again as it passes, which is all a place
// that has not moved needs.
inline bool amendmentTargetMatches(const HistoryAmendment& a, const char* line,
                                   size_t length) {
  if (!historyLineValid(line, length)) return false;
  uint32_t crc = 0;
  if (!historyLineCrc(line, length, crc) || crc != a.target) return false;
  const HistoryRecordKind kind = historyRecordKind(line);
  switch (a.kind) {
    case HistoryRecordKind::Exclude:
    case HistoryRecordKind::Restore:
      return kind == HistoryRecordKind::Activity;
    case HistoryRecordKind::Trim:
      return kind == HistoryRecordKind::Activity &&
             trimRangeAllowed(jsonFieldInt(line, "start"), jsonFieldInt(line, "end"),
                              a.from ? a.from : jsonFieldInt(line, "start"), a.until);
    case HistoryRecordKind::Note:
      return kind == HistoryRecordKind::Session &&
             jsonFieldInt(line, "sessionId") == static_cast<int64_t>(a.sessionId);
    default:
      return false;
  }
}

// ---- What the amendments add up to --------------------------------------------
//
// Held in RAM rather than worked out per figure: the amendment comes after its
// target, so a fold reading forwards has to know about it before it reaches
// the target. Built in one pass and kept, so a figure still costs one read of
// the store. Sized by what the owner has amended - nothing at all for a store
// with no amendments - and grown on the heap, because a sum that quietly
// ignored the amendment that would not fit is the one failure here that
// nobody would see.

constexpr uint8_t AMEND_EXCLUDED = 0x01;
constexpr uint8_t AMEND_TRIMMED = 0x02;

struct AmendmentEffect {
  uint32_t offset = 0;
  uint32_t target = 0;
  uint32_t until = 0;
  uint32_t from = 0;  // 0: the recorded start stands.
  uint16_t segment = 0;
  uint8_t flags = 0;
};

template <typename T>
class HeapRun {
 public:
  HeapRun() = default;
  HeapRun(const HeapRun&) = delete;
  HeapRun& operator=(const HeapRun&) = delete;
  ~HeapRun() { free(items_); }

  uint16_t count() const { return count_; }
  T& operator[](uint16_t i) { return items_[i]; }
  const T& operator[](uint16_t i) const { return items_[i]; }

  // Releases the memory too: an owner who restores everything gets it back.
  void release() {
    free(items_);
    items_ = nullptr;
    count_ = capacity_ = 0;
  }

  bool insertAt(uint16_t at, const T& value, uint16_t limit) {
    if (count_ >= capacity_) {
      if (capacity_ >= limit) return false;
      uint32_t grown = capacity_ ? capacity_ * 2u : 8u;
      if (grown > limit) grown = limit;
      T* next = static_cast<T*>(realloc(items_, grown * sizeof(T)));
      if (next == nullptr) return false;
      items_ = next;
      capacity_ = static_cast<uint16_t>(grown);
    }
    memmove(items_ + at + 1, items_ + at, (count_ - at) * sizeof(T));
    items_[at] = value;
    ++count_;
    return true;
  }

  void eraseAt(uint16_t at) {
    memmove(items_ + at, items_ + at + 1, (count_ - at - 1) * sizeof(T));
    --count_;
    if (count_ == 0) release();
  }

 private:
  T* items_ = nullptr;
  uint16_t count_ = 0;
  uint16_t capacity_ = 0;
};

// The amended timers, sorted by place. Keyed on the checksum as well as the
// place, so a line that is not the one an amendment named is never folded by
// it.
class AmendmentEffects {
 public:
  // Far past anything an owner would correct by hand - one a day for a decade
  // - and 80 KB at the most.
  static constexpr uint16_t LIMIT = 4096;

  uint16_t count() const { return items_.count(); }
  const AmendmentEffect& at(uint16_t i) const { return items_[i]; }
  bool incomplete() const { return incomplete_; }
  void clear() {
    items_.release();
    incomplete_ = false;
  }

  const AmendmentEffect* find(uint16_t segment, uint32_t offset, uint32_t target) const {
    const uint16_t i = lowerBound(segment, offset, target);
    if (i < items_.count() && same(items_[i], segment, offset, target)) return &items_[i];
    return nullptr;
  }

  // In store order, so the newest amendment of a timer is the one that holds.
  void apply(HistoryRecordKind kind, uint16_t segment, uint32_t offset, uint32_t target,
             int64_t until, int64_t from = 0) {
    const uint16_t i = lowerBound(segment, offset, target);
    const bool found = i < items_.count() && same(items_[i], segment, offset, target);
    if (kind == HistoryRecordKind::Restore) {
      if (found) items_.eraseAt(i);
      return;
    }
    AmendmentEffect effect;
    if (found) effect = items_[i];
    effect.segment = segment;
    effect.offset = offset;
    effect.target = target;
    if (kind == HistoryRecordKind::Exclude) {
      effect.flags |= AMEND_EXCLUDED;
    } else if (kind == HistoryRecordKind::Trim) {
      effect.flags |= AMEND_TRIMMED;
      // Each trim states the whole range it keeps, so a later one that moves
      // only the end puts the start back as recorded.
      effect.until = static_cast<uint32_t>(until);
      effect.from = static_cast<uint32_t>(from);
    } else {
      return;
    }
    if (found) {
      items_[i] = effect;
    } else if (!items_.insertAt(i, effect, LIMIT)) {
      incomplete_ = true;
    }
  }

  // Targets in segments that are gone. Their amendments stay on disk until
  // their own segment goes, naming nothing.
  void dropBefore(uint16_t oldest) {
    while (items_.count() && items_[0].segment < oldest) items_.eraseAt(0);
  }

 private:
  static bool less(const AmendmentEffect& e, uint16_t segment, uint32_t offset,
                   uint32_t target) {
    if (e.segment != segment) return e.segment < segment;
    if (e.offset != offset) return e.offset < offset;
    return e.target < target;
  }
  static bool same(const AmendmentEffect& e, uint16_t segment, uint32_t offset,
                   uint32_t target) {
    return e.segment == segment && e.offset == offset && e.target == target;
  }
  uint16_t lowerBound(uint16_t segment, uint32_t offset, uint32_t target) const {
    uint16_t low = 0, high = items_.count();
    while (low < high) {
      const uint16_t mid = static_cast<uint16_t>((low + high) / 2);
      if (less(items_[mid], segment, offset, target)) low = static_cast<uint16_t>(mid + 1);
      else high = mid;
    }
    return low;
  }

  HeapRun<AmendmentEffect> items_;
  bool incomplete_ = false;
};

// Where each session's newest note line sits. The text stays on flash and is
// read by place when a file asks for it, so a thousand notes cost twelve
// bytes each here rather than their words.
struct SessionNoteRef {
  uint32_t sessionId = 0;
  uint32_t offset = 0;         // The note line's own place.
  uint16_t segment = 0;
  uint16_t targetSegment = 0;  // Where the session record it names sits.
};

class SessionNotes {
 public:
  static constexpr uint16_t LIMIT = 8192;

  uint16_t count() const { return items_.count(); }
  bool incomplete() const { return incomplete_; }
  void clear() {
    items_.release();
    incomplete_ = false;
  }

  const SessionNoteRef* find(uint32_t sessionId) const {
    const uint16_t i = lowerBound(sessionId);
    if (i < items_.count() && items_[i].sessionId == sessionId) return &items_[i];
    return nullptr;
  }

  void set(const SessionNoteRef& note, bool hasText) {
    const uint16_t i = lowerBound(note.sessionId);
    const bool found = i < items_.count() && items_[i].sessionId == note.sessionId;
    if (!hasText) {
      if (found) items_.eraseAt(i);
      return;
    }
    if (found) items_[i] = note;
    else if (!items_.insertAt(i, note, LIMIT)) incomplete_ = true;
  }

  void dropBefore(uint16_t oldest) {
    for (uint16_t i = 0; i < items_.count();) {
      if (items_[i].segment < oldest || items_[i].targetSegment < oldest) items_.eraseAt(i);
      else ++i;
    }
  }

 private:
  uint16_t lowerBound(uint32_t sessionId) const {
    uint16_t low = 0, high = items_.count();
    while (low < high) {
      const uint16_t mid = static_cast<uint16_t>((low + high) / 2);
      if (items_[mid].sessionId < sessionId) low = static_cast<uint16_t>(mid + 1);
      else high = mid;
    }
    return low;
  }

  HeapRun<SessionNoteRef> items_;
  bool incomplete_ = false;
};

struct AmendmentIndex {
  AmendmentEffects effects;
  SessionNotes notes;
  // Amendments naming a place before the oldest segment the store still has.
  uint32_t orphaned = 0;
  void clear() {
    effects.clear();
    notes.clear();
    orphaned = 0;
  }
  void dropBefore(uint16_t oldest) {
    effects.dropBefore(oldest);
    notes.dropBefore(oldest);
  }
  bool incomplete() const { return effects.incomplete() || notes.incomplete(); }
};

// One line into the index. segment and offset are the amendment line's own
// place; oldest is the lowest segment the store still holds. Returns true if
// the line was an amendment that names a place the store still has.
inline bool applyAmendmentLine(AmendmentIndex& index, const char* line, uint16_t segment,
                               uint32_t offset, uint16_t oldest) {
  HistoryAmendment a;
  if (!parseHistoryAmendment(line, a)) return false;
  if (a.segBack > segment) {
    ++index.orphaned;
    return false;
  }
  const uint16_t targetSegment = static_cast<uint16_t>(segment - a.segBack);
  // A target comes before the amendment written about it, always.
  if (a.segBack == 0 && a.offset >= offset) return false;
  if (targetSegment < oldest) {
    ++index.orphaned;
    return false;
  }
  if (a.kind == HistoryRecordKind::Note) {
    SessionNoteRef note;
    note.sessionId = a.sessionId;
    note.segment = segment;
    note.offset = offset;
    note.targetSegment = targetSegment;
    index.notes.set(note, a.hasText);
  } else {
    index.effects.apply(a.kind, targetSegment, a.offset, a.target, a.until, a.from);
  }
  return true;
}

// walk(visit) hands visit(line, text, length, segment, offset) every valid
// line, oldest first; line is whatever the caller reads lines as, passed
// through untouched.
template <typename Walk>
inline void buildAmendmentIndex(Walk&& walk, AmendmentIndex& index) {
  index.clear();
  bool first = true;
  uint16_t oldest = 0;
  walk([&](const auto&, const char* text, size_t, uint16_t segment, uint32_t offset) {
    if (first) {
      oldest = segment;
      first = false;
    }
    applyAmendmentLine(index, text, segment, offset, oldest);
    return true;
  });
}

// A timer or a session as every figure should see it.
struct FoldedRecord {
  HistoryRecordKind kind = HistoryRecordKind::Activity;
  uint16_t segment = 0;
  uint32_t offset = 0;
  int64_t start = 0;        // Amended: a trimmed start is the start it keeps.
  int64_t end = 0;          // Amended.
  uint32_t duration = 0;    // Amended: tracked seconds for a timer, wall for a session.
  bool trimmed = false;
};

inline uint32_t recordSeconds(int64_t value) {
  return value <= 0 ? 0u
         : value > static_cast<int64_t>(UINT32_MAX) ? UINT32_MAX
                                                    : static_cast<uint32_t>(value);
}

// The record a figure folds, or false for one that is in no figure: an
// excluded timer, an amendment, a kind this firmware does not know.
inline bool foldHistoryLine(const char* text, size_t length, uint16_t segment,
                            uint32_t offset, const AmendmentIndex& index,
                            FoldedRecord& out) {
  out = FoldedRecord{};
  out.kind = historyRecordKind(text);
  if (out.kind != HistoryRecordKind::Activity && out.kind != HistoryRecordKind::Session) {
    return false;
  }
  out.segment = segment;
  out.offset = offset;
  out.start = jsonFieldInt(text, "start");
  out.end = jsonFieldInt(text, "end");
  out.duration = recordSeconds(jsonFieldInt(text, "duration"));
  if (out.kind != HistoryRecordKind::Activity || index.effects.count() == 0) return true;
  uint32_t crc = 0;
  if (!historyLineCrc(text, length, crc)) return true;
  const AmendmentEffect* effect = index.effects.find(segment, offset, crc);
  if (effect == nullptr) return true;
  if (effect->flags & AMEND_EXCLUDED) return false;
  if (effect->flags & AMEND_TRIMMED) {
    const int64_t from = effect->from ? static_cast<int64_t>(effect->from) : out.start;
    if (trimRangeAllowed(out.start, out.end, from, effect->until)) {
      out.duration = rangeTrimmedSeconds(out.start, out.end, out.duration, from, effect->until);
      out.start = from;
      out.end = effect->until;
      out.trimmed = true;
    }
  }
  return true;
}

// Every record a figure should see, oldest first, with fn(line, folded). The
// walk is the same as buildAmendmentIndex's.
template <typename Walk, typename Fn>
inline void forEachFoldedRecord(Walk&& walk, const AmendmentIndex& index, Fn&& fn) {
  walk([&](const auto& line, const char* text, size_t length, uint16_t segment,
           uint32_t offset) -> bool {
    FoldedRecord record;
    if (!foldHistoryLine(text, length, segment, offset, index, record)) return true;
    return fn(line, record);
  });
}

// ---- Export and import keep every place -------------------------------------
//
// The JSON export is the store's own lines in order. Between them it says
// where the next line sat - {"seg":S,"offset":O} - wherever that cannot be
// worked out from the line before: the first line, the first of each segment,
// and after a gap where a damaged line was skipped. A marker has no checksum
// and is not a record; firmware from before version 5 refuses it as it would
// any line without one, and writes nothing for it.
//
// The importer follows the markers: a new source segment starts a new import
// segment the same distance on, and a gap is filled with a blank line of the
// same length. Every line lands at the offset it had, so every amendment's
// place still names its target with nothing rewritten.

struct ExportCursor {
  bool started = false;
  uint16_t segment = 0;
  uint32_t next = 0;
  bool needsMarker(uint16_t lineSegment, uint32_t lineOffset) const {
    return !started || lineSegment != segment || lineOffset != next;
  }
  // Lines are written with println, so each takes two bytes past its text.
  void passed(uint16_t lineSegment, uint32_t lineOffset, size_t length) {
    started = true;
    segment = lineSegment;
    next = lineOffset + static_cast<uint32_t>(length) + 2u;
  }
};

inline size_t historyMarkerText(uint16_t segment, uint32_t offset, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  const int length = snprintf(out, size, "{\"seg\":%u,\"offset\":%lu}",
                              static_cast<unsigned>(segment),
                              static_cast<unsigned long>(offset));
  return length < 0 || static_cast<size_t>(length) >= size ? 0
                                                            : static_cast<size_t>(length);
}

// Exactly the shape historyMarkerText writes, and nothing else.
inline bool parseHistoryMarker(const char* object, size_t length, uint16_t& segment,
                               uint32_t& offset) {
  if (object == nullptr || length < 20 || length > 40) return false;
  unsigned long s = 0, o = 0;
  int used = 0;
  char copy[41];
  memcpy(copy, object, length);
  copy[length] = '\0';
  if (sscanf(copy, "{\"seg\":%lu,\"offset\":%lu}%n", &s, &o, &used) != 2 ||
      static_cast<size_t>(used) != length || s == 0 || s > 65535UL ||
      o > 0x7FFFFFFFUL) {
    return false;
  }
  char check[41];
  if (historyMarkerText(static_cast<uint16_t>(s), static_cast<uint32_t>(o), check,
                        sizeof(check)) != length ||
      memcmp(check, copy, length) != 0) {
    return false;
  }
  segment = static_cast<uint16_t>(s);
  offset = static_cast<uint32_t>(o);
  return true;
}

// Where the importer writes. A step is carried out in order: seal the open
// segment and open sealTo (if not 0), then write pad bytes of filler.
struct ImportPlacement {
  struct Step {
    uint16_t sealTo = 0;
    uint32_t pad = 0;
    bool full = false;
  };

  uint16_t index = 1;        // The import segment open now.
  uint32_t bytes = 0;        // Bytes already in it.
  bool positioned = false;   // The file has said where its lines sat.
  uint16_t source = 0;       // The source segment that index stands for.
  uint32_t lost = 0;         // Markers that could not be followed.

  // A marker can only move forwards, by a bounded amount. Anything else is a
  // file that was edited, and is not followed: the amendments after it then
  // fail their check and are refused, which is the safe way to be wrong.
  Step atMarker(uint16_t segment, uint32_t offset, uint32_t segmentBytes,
                uint16_t maxIndex, uint8_t maxJump) {
    Step step;
    if (offset > 2u * segmentBytes) {
      ++lost;
      return step;
    }
    if (!positioned) {
      positioned = true;
      if (bytes > 0) {
        if (index >= maxIndex) {
          step.full = true;
          return step;
        }
        step.sealTo = static_cast<uint16_t>(index + 1);
        index = step.sealTo;
        bytes = 0;
      }
      source = segment;
      step.pad = offset;
      bytes = offset;
      return step;
    }
    if (segment > source) {
      const uint32_t jump = static_cast<uint32_t>(segment - source);
      const uint32_t to = index + (jump <= maxJump ? jump : 1u);
      if (jump > maxJump) ++lost;
      if (to > maxIndex) {
        step.full = true;
        return step;
      }
      step.sealTo = static_cast<uint16_t>(to);
      index = step.sealTo;
      source = segment;
      step.pad = offset;
      bytes = offset;
      return step;
    }
    if (segment == source && offset >= bytes) {
      step.pad = offset - bytes;
      bytes = offset;
      return step;
    }
    ++lost;
    return step;
  }

  // Before a line. A file with no markers - every export before version 5 -
  // is sealed by size exactly as the cube's own rotation seals. A marked file
  // that runs on far past any real segment is sealed too, and its places
  // given up.
  Step beforeLine(uint32_t segmentBytes, uint16_t maxIndex) {
    Step step;
    const bool due = positioned ? bytes >= 2u * segmentBytes : bytes >= segmentBytes;
    if (!due) return step;
    if (index >= maxIndex) {
      step.full = true;
      return step;
    }
    if (positioned) {
      ++lost;
      ++source;
    }
    step.sealTo = static_cast<uint16_t>(index + 1);
    index = step.sealTo;
    bytes = 0;
    return step;
  }

  void wrote(uint32_t count) { bytes += count; }
};

// A blank line of exactly `bytes`, for the place a refused or damaged line
// held. Spaces and a line ending: every reader trims it to nothing and skips
// it, and repair() does not count it as damage.
constexpr char historyFillerChar(uint32_t bytes, uint32_t i) {
  return bytes == 1 ? '\n' : i + 2 < bytes ? ' ' : i + 1 < bytes ? '\r' : '\n';
}

// repair() keeps every later line where it was. A damaged line is replaced by
// filler of its own length - but only once a good line turns up after it. A
// run of damage at the very end, a torn last append, is simply dropped: no
// line follows it, so nothing moves.
struct RepairPadding {
  uint32_t pending = 0;
  void damaged(uint32_t rawBytes) { pending += rawBytes; }
  uint32_t beforeGoodLine() {
    const uint32_t bytes = pending;
    pending = 0;
    return bytes;
  }
};

// ---- The three things that write or carry amendments ----------------------
//
// Templates over the file operations, so the host tests drive the same code
// the cube runs against an in-memory store rather than a copy of it.

// An amendment ready to append: checked against the line at its target's
// place, and addressed from the segment it is about to be written into.
// Returns the payload length, unsealed; 0 if the target is not what the
// caller thought it was or the change is not allowed (a later end, a session
// excluded, a timer noted).
inline size_t prepareHistoryAmendment(HistoryAmendment a, const char* note,
                                      const char* targetLine, size_t targetLength,
                                      uint16_t ownSegment, uint16_t targetSegment,
                                      char* out, size_t size) {
  if (targetSegment == 0 || targetSegment > ownSegment) return 0;
  a.segBack = static_cast<uint16_t>(ownSegment - targetSegment);
  if (a.kind == HistoryRecordKind::Note) a.hasText = historyNoteHasText(note);
  if (!amendmentTargetMatches(a, targetLine, targetLength)) return 0;
  return formatHistoryAmendment(a, note, out, size);
}

// The JSON export's objects in order: emit(text, length, isMarker). walk is as
// for buildAmendmentIndex. emit returns false to stop.
template <typename Walk, typename Emit>
inline void exportHistoryObjects(Walk&& walk, Emit&& emit) {
  ExportCursor cursor;
  walk([&](const auto&, const char* text, size_t length, uint16_t segment,
           uint32_t offset) -> bool {
    if (cursor.needsMarker(segment, offset)) {
      char marker[40];
      const size_t markerLength = historyMarkerText(segment, offset, marker, sizeof(marker));
      if (markerLength && !emit(marker, markerLength, true)) return false;
    }
    cursor.passed(segment, offset, length);
    return emit(text, length, false);
  });
}

struct ImportCounts {
  uint32_t accepted = 0;
  // Failed its checksum, or was not a record at all.
  uint32_t rejected = 0;
  // An amendment whose target is not in the file, or not where it says.
  uint32_t unmatched = 0;
  bool full = false;
};

// One object of an import. ops provides:
//   bool seal(uint16_t index)   close the open segment and open this one
//   bool pad(uint32_t bytes)    write that many bytes of filler
//   bool room()                 whether the store is inside its budget
//   bool write(text, length)    println the line
//   bool readAt(uint16_t index, uint32_t offset, char* out, size_t size,
//               size_t& length) the trimmed line at a place already written
// Any false from seal, pad or write ends the import as full.
template <typename Ops>
inline void importHistoryObject(ImportPlacement& place, ImportCounts& counts,
                                const char* object, size_t length,
                                uint32_t segmentBytes, uint16_t maxIndex,
                                uint8_t maxJump, Ops& ops) {
  // Every byte the import writes is measured against the budget, filler
  // included: a file of markers, or a long run of refused lines, would
  // otherwise pad the partition to the last block, past the point where the
  // cube can record or trim at all.
  auto carryOut = [&](const ImportPlacement::Step& step) {
    if (step.full || ((step.sealTo || step.pad) && !ops.room())) {
      counts.full = true;
      return false;
    }
    if (step.sealTo && !ops.seal(step.sealTo)) {
      counts.full = true;
      return false;
    }
    if (step.pad && !ops.pad(step.pad)) {
      counts.full = true;
      return false;
    }
    return true;
  };
  // A refused line still held a place in the file it came from, and later
  // lines in its segment are addressed past it.
  auto holdPlace = [&]() {
    if (counts.full) return;
    const uint32_t bytes = static_cast<uint32_t>(length) + 2u;
    if (!ops.room() || !ops.pad(bytes)) {
      counts.full = true;
      return;
    }
    place.wrote(bytes);
  };

  uint16_t markerSegment = 0;
  uint32_t markerOffset = 0;
  if (parseHistoryMarker(object, length, markerSegment, markerOffset)) {
    if (counts.full) return;
    carryOut(place.atMarker(markerSegment, markerOffset, segmentBytes, maxIndex, maxJump));
    return;
  }
  // The exported checksum is the only thing standing between the store and
  // whatever a spreadsheet did on the way round, so it is checked before
  // anything reaches the filesystem.
  if (!historyLineValid(object, length)) {
    ++counts.rejected;
    if (place.positioned) holdPlace();
    return;
  }
  if (counts.full) return;
  if (!carryOut(place.beforeLine(segmentBytes, maxIndex))) return;
  // Measured against the store's budget and refused rather than trimmed:
  // trimming here would delete the beginning of the history being restored.
  if (!ops.room()) {
    counts.full = true;
    return;
  }
  if (historyAmendmentKind(historyRecordKind(object))) {
    HistoryAmendment a;
    bool matched = parseHistoryAmendment(object, a) && a.segBack < place.index &&
                   (a.segBack > 0 || a.offset < place.bytes);
    if (matched) {
      char target[512];
      size_t targetLength = 0;
      matched = ops.readAt(static_cast<uint16_t>(place.index - a.segBack), a.offset,
                           target, sizeof(target), targetLength) &&
                amendmentTargetMatches(a, target, targetLength);
    }
    if (!matched) {
      ++counts.unmatched;
      holdPlace();
      return;
    }
  }
  if (!ops.write(object, length)) {
    counts.full = true;
    return;
  }
  place.wrote(static_cast<uint32_t>(length) + 2u);
  ++counts.accepted;
}

// One row of the per-day, per-activity summary export: what an accountant
// pivots on, already pivoted. Keyed by day, side AND name, so renaming side 2
// from "Client A" to "Client B" leaves A's hours under A (D10).
struct DaySummaryRow {
  int32_t day = 0;
  uint8_t side = 0;
  char name[25] = {};
  uint32_t workSeconds = 0;
  uint16_t pomodoros = 0;
  uint16_t extensions = 0;
  uint16_t timers = 0;
  uint16_t unconfirmed = 0;
  uint16_t order = 0;  // First seen, so names on one side keep their order.
  // The sessions with a note that gave this row work, by id: the text stays on
  // flash until the row is written. A row with more than NOTES of them says so
  // rather than dropping the rest silently.
  static constexpr uint8_t NOTES = 4;
  uint32_t noteSessions[NOTES] = {};
  uint8_t noteCount = 0;
  bool moreNotes = false;

  void addNoteSession(uint32_t sessionId) {
    if (sessionId == 0) return;
    for (uint8_t i = 0; i < noteCount; ++i) {
      if (noteSessions[i] == sessionId) return;
    }
    if (noteCount < NOTES) noteSessions[noteCount++] = sessionId;
    else moreNotes = true;
  }
};

// The table holds only a few days of rows. Records arrive nearly in day order
// - a timer recovered at boot is written a little late - so the caller
// flushes days older than the one before the newest it has seen. A row that
// arrives after its day was flushed would start a second row for that day;
// add() says so, and buildDaySummary() below uses that to hold such days back.
template <uint8_t N>
struct DaySummaryTable {
  DaySummaryRow rows[N];
  uint8_t count = 0;
  uint16_t nextOrder = 0;
  // Every day before this has been written out. Flushes are only ever "all
  // days before d", so one number describes everything emitted.
  int32_t flushedBefore = INT32_MIN;

  // In place, rather than assigning a fresh table: that would build a
  // kilobyte temporary on the loop task's stack.
  void reset() {
    count = 0;
    nextOrder = 0;
    flushedBefore = INT32_MIN;
  }

  bool holds(int32_t day, uint8_t side, const char* name) const {
    for (uint8_t i = 0; i < count; ++i) {
      if (rows[i].day == day && rows[i].side == side &&
          strncmp(rows[i].name, name ? name : "", sizeof(rows[i].name)) == 0) {
        return true;
      }
    }
    return false;
  }

  // Drops a day's rows unwritten.
  void forget(int32_t day) {
    for (uint8_t i = 0; i < count;) {
      if (rows[i].day == day) {
        rows[i] = rows[count - 1];
        --count;
      } else {
        ++i;
      }
    }
  }

  // True when this started a row for a day already written out: the day will
  // appear twice in what was emitted.
  // noteSession is the timer's session if that session has a note, else 0.
  template <typename Emit>
  bool add(int32_t day, uint8_t side, const char* name, uint32_t seconds,
           bool pomodoroCompleted, bool extension, bool unconfirmed,
           uint32_t noteSession, Emit&& emit) {
    DaySummaryRow* row = nullptr;
    bool late = false;
    for (uint8_t i = 0; i < count; ++i) {
      if (rows[i].day == day && rows[i].side == side &&
          strncmp(rows[i].name, name ? name : "", sizeof(rows[i].name)) == 0) {
        row = &rows[i];
        break;
      }
    }
    if (row == nullptr) {
      if (count >= N) {
        // Make room by emitting the oldest day, never by dropping time.
        int32_t oldest = rows[0].day;
        for (uint8_t i = 1; i < count; ++i) {
          if (rows[i].day < oldest) oldest = rows[i].day;
        }
        flushBefore(oldest + 1, emit);
      }
      late = day < flushedBefore;
      row = &rows[count++];
      *row = DaySummaryRow{};
      row->day = day;
      row->side = side;
      utf8Copy(row->name, name ? name : "", sizeof(row->name));
      row->order = nextOrder++;
    }
    row->workSeconds += seconds;
    if (pomodoroCompleted) ++row->pomodoros;
    if (extension) ++row->extensions;
    if (unconfirmed) ++row->unconfirmed;
    row->addNoteSession(noteSession);
    ++row->timers;
    return late;
  }

  // Emits every row before day, in day, side and first-seen order.
  template <typename Emit>
  void flushBefore(int32_t day, Emit&& emit) {
    if (day > flushedBefore) flushedBefore = day;
    for (;;) {
      int8_t best = -1;
      for (uint8_t i = 0; i < count; ++i) {
        if (rows[i].day >= day) continue;
        if (best < 0 || rows[i].day < rows[best].day ||
            (rows[i].day == rows[best].day &&
             (rows[i].side < rows[best].side ||
              (rows[i].side == rows[best].side &&
               rows[i].order < rows[best].order)))) {
          best = static_cast<int8_t>(i);
        }
      }
      if (best < 0) return;
      emit(rows[best]);
      rows[best] = rows[count - 1];
      --count;
    }
  }

  template <typename Emit>
  void flushAll(Emit&& emit) {
    flushBefore(INT32_MAX, emit);
  }
};

// One timer's seconds on one local day, as the summary is fed them.
// The daily summary's date range (A12): an invoice is a month, so the file can
// be the month and nothing else. Days are civil day numbers, local, as the
// summary's own rows are, and both ends are included.
struct DayRange {
  int32_t first = INT32_MIN;
  int32_t last = INT32_MAX;
  constexpr bool contains(int32_t day) const { return day >= first && day <= last; }
  constexpr bool bounded() const { return first != INT32_MIN || last != INT32_MAX; }
};

enum class SummaryPeriod : uint8_t { All, ThisMonth, LastMonth, Custom };

// YYYY-MM-DD, as an <input type="date"> sends it, and nothing looser: a date
// that does not exist (31 April) is refused rather than rolled into May.
inline bool parseIsoDay(const char* text, int32_t& day) {
  if (text == nullptr || strlen(text) != 10 || text[4] != '-' || text[7] != '-') {
    return false;
  }
  int32_t parts[3] = {0, 0, 0};
  const uint8_t starts[3] = {0, 5, 8};
  const uint8_t lengths[3] = {4, 2, 2};
  for (uint8_t p = 0; p < 3; ++p) {
    for (uint8_t i = 0; i < lengths[p]; ++i) {
      const char c = text[starts[p] + i];
      if (c < '0' || c > '9') return false;
      parts[p] = parts[p] * 10 + (c - '0');
    }
  }
  const int32_t year = parts[0], month = parts[1], dom = parts[2];
  if (year < 1970 || month < 1 || month > 12 || dom < 1) return false;
  const int32_t nextMonth = month == 12 ? civilDayNumber(year + 1, 1, 1)
                                        : civilDayNumber(year, month + 1, 1);
  const int32_t length = nextMonth - civilDayNumber(year, month, 1);
  if (dom > length) return false;
  day = civilDayNumber(year, month, dom);
  return true;
}

// The range a period names, from today's local year and month (month 1-12).
// Custom takes from and to as YYYY-MM-DD; either may be empty for an open
// end. False for a custom range that does not parse or runs backwards, which
// the page reports rather than exporting something the owner did not ask for.
inline bool summaryRange(SummaryPeriod period, int32_t year, int32_t month,
                         const char* from, const char* to, DayRange& out) {
  out = DayRange{};
  switch (period) {
    case SummaryPeriod::All:
      return true;
    case SummaryPeriod::ThisMonth:
    case SummaryPeriod::LastMonth: {
      if (period == SummaryPeriod::LastMonth) {
        month -= 1;
        if (month == 0) {
          month = 12;
          year -= 1;
        }
      }
      out.first = civilDayNumber(year, month, 1);
      out.last = (month == 12 ? civilDayNumber(year + 1, 1, 1)
                              : civilDayNumber(year, month + 1, 1)) - 1;
      return true;
    }
    case SummaryPeriod::Custom: {
      const bool hasFrom = from != nullptr && from[0] != '\0';
      const bool hasTo = to != nullptr && to[0] != '\0';
      if (hasFrom && !parseIsoDay(from, out.first)) return false;
      if (hasTo && !parseIsoDay(to, out.last)) return false;
      return out.first <= out.last;
    }
  }
  return false;
}

struct DaySummaryShare {
  int32_t day;
  uint8_t side;
  const char* name;
  uint32_t seconds;
  bool pomodoroCompleted;
  bool extension;
  bool unconfirmed;
  uint32_t noteSession;  // The timer's session, if it has a note; else 0.
};

// How many late days one export can hold back. A late day comes from a timer
// recovered at boot or a clock stepped back, so a handful is generous; past
// this, a day repeats as it did before, its seconds still all counted.
constexpr uint8_t DAY_SUMMARY_LATE_DAYS = 16;

// Everything the summary holds while it runs: the streaming table, the late
// days' rows, and which days are late. A few kilobytes, so the caller puts it
// on the heap rather than the loop task's stack.
template <uint8_t N, uint8_t H>
struct DaySummaryWork {
  DaySummaryTable<N> table;
  DaySummaryTable<H> held;
  int32_t lateDays[DAY_SUMMARY_LATE_DAYS] = {};
  uint8_t lateCount = 0;

  bool isLate(int32_t day) const {
    for (uint8_t i = 0; i < lateCount; ++i) {
      if (lateDays[i] == day) return true;
    }
    return false;
  }
  void noteLate(int32_t day) {
    if (!isLate(day) && lateCount < DAY_SUMMARY_LATE_DAYS) lateDays[lateCount++] = day;
  }
  void forgetLate(int32_t day) {
    for (uint8_t i = 0; i < lateCount; ++i) {
      if (lateDays[i] == day) {
        lateDays[i] = lateDays[--lateCount];
        return;
      }
    }
  }
};

// The per-day summary with one row per day, side and name, however late a
// record for a day arrives, without holding the store. replay(onShare) walks
// the store from the start, handing onShare every DaySummaryShare in store
// order; it is called two or three times:
//
// 1. A dry run of the streaming table, which notes every day that would be
//    written out and then receive another row.
// 2. Only if there were any: those days alone, totalled into the held table.
// 3. The stream itself, with the late days' shares skipped there and their
//    held rows slotted in, in day order, as the stream passes them.
//
// Pass 3 flushes on the same newest day as pass 1 and holds a subset of its
// rows, so it never writes out a day sooner than pass 1 did: a day pass 1 did
// not find late is not late in pass 3. A late day whose rows do not fit in the
// held table is given up and streamed as in pass 1, repeated but complete.
// Returns how many passes it took.
template <uint8_t N, uint8_t H, typename Replay, typename Emit>
inline uint8_t buildDaySummary(DaySummaryWork<N, H>& work, Replay&& replay,
                               Emit&& emit) {
  work.table.reset();
  work.held.reset();
  work.lateCount = 0;
  auto discard = [](const DaySummaryRow&) {};

  int32_t newestDay = INT32_MIN;
  replay([&](const DaySummaryShare& s) {
    if (work.table.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                       s.extension, s.unconfirmed, s.noteSession, discard)) {
      work.noteLate(s.day);
    }
    if (s.day > newestDay) newestDay = s.day;
    work.table.flushBefore(newestDay - 1, discard);
  });
  uint8_t passes = 1;

  if (work.lateCount > 0) {
    replay([&](const DaySummaryShare& s) {
      if (!work.isLate(s.day)) return;
      if (!work.held.holds(s.day, s.side, s.name) && work.held.count >= H) {
        work.held.forget(s.day);
        work.forgetLate(s.day);
        return;
      }
      work.held.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                    s.extension, s.unconfirmed, s.noteSession, discard);
    });
    ++passes;
  }

  work.table.reset();
  auto merged = [&](const DaySummaryRow& row) {
    work.held.flushBefore(row.day, emit);
    emit(row);
  };
  newestDay = INT32_MIN;
  replay([&](const DaySummaryShare& s) {
    if (s.day > newestDay) newestDay = s.day;
    if (!work.isLate(s.day)) {
      work.table.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                     s.extension, s.unconfirmed, s.noteSession, merged);
    }
    work.table.flushBefore(newestDay - 1, merged);
  });
  work.table.flushAll(merged);
  work.held.flushAll(emit);
  return passes + 1;
}

// A chart series: one side under one name (D10). The charts used to bucket by
// side and label with today's names, so a rename relabelled eight weeks of the
// old client's hours as the new one's.
struct SeriesKey {
  uint8_t side = 0;
  char name[25] = {};
  // More names than the chart has room for, folded into this one. Said on the
  // chart rather than hidden.
  bool merged = false;
};

constexpr uint8_t SERIES_NONE = 0xFF;

inline uint8_t seriesSlot(SeriesKey* keys, uint8_t capacity, uint8_t& count,
                          uint8_t side, const char* name) {
  const char* text = name ? name : "";
  for (uint8_t i = 0; i < count; ++i) {
    if (keys[i].side == side &&
        strncmp(keys[i].name, text, sizeof(keys[i].name)) == 0) {
      return i;
    }
  }
  if (count < capacity) {
    keys[count].side = side;
    utf8Copy(keys[count].name, text, sizeof(keys[count].name));
    keys[count].merged = false;
    return count++;
  }
  for (uint8_t i = 0; i < count; ++i) {
    if (keys[i].side == side) {
      keys[i].merged = true;
      return i;
    }
  }
  return SERIES_NONE;
}

// The printable week (A16): seven local days across, one column per side and
// name, filled from the daily summary's rows so it reads the same amended
// history the summary CSV does. A row outside the week is ignored, and a day
// the summary repeats (a late record past its limits) simply adds again, as
// the CSV's figures do. Names past the column limit fold into their side's
// first column, as the charts fold them, and only work with no column at all
// is counted aside.
struct WeekGrid {
  static const uint8_t DAYS = 7;
  static const uint8_t MAX_SERIES = 8;
  int32_t firstDay = 0;  // Civil day number of the week's first day.
  SeriesKey series[MAX_SERIES];
  uint8_t seriesCount = 0;
  uint32_t seconds[DAYS][MAX_SERIES] = {};
  uint16_t pomodoros[DAYS] = {};
  uint32_t unplacedSeconds = 0;
};

inline void weekGridAdd(WeekGrid& grid, int32_t day, uint8_t side,
                        const char* name, uint32_t seconds, uint16_t pomodoros) {
  const int32_t index = day - grid.firstDay;
  if (index < 0 || index >= WeekGrid::DAYS) return;
  grid.pomodoros[index] = static_cast<uint16_t>(grid.pomodoros[index] + pomodoros);
  const uint8_t slot = seriesSlot(grid.series, WeekGrid::MAX_SERIES,
                                  grid.seriesCount, side, name);
  if (slot == SERIES_NONE) {
    grid.unplacedSeconds += seconds;
    return;
  }
  grid.seconds[index][slot] += seconds;
}

// Side order, and within a side the order the names first appeared, as the
// history chart orders its series.
inline void weekGridSort(WeekGrid& grid) {
  for (uint8_t i = 1; i < grid.seriesCount; ++i) {
    for (uint8_t j = i; j > 0 && grid.series[j - 1].side > grid.series[j].side; --j) {
      const SeriesKey key = grid.series[j];
      grid.series[j] = grid.series[j - 1];
      grid.series[j - 1] = key;
      for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
        const uint32_t value = grid.seconds[d][j];
        grid.seconds[d][j] = grid.seconds[d][j - 1];
        grid.seconds[d][j - 1] = value;
      }
    }
  }
}

// Free space as the menu's second row writes it: whole kilobytes, or megabytes
// to one place from a whole megabyte up. Floored, so the row never promises
// room the partition does not have.
inline void storageFreeText(uint32_t freeBytes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const uint32_t kb = freeBytes / 1024UL;
  if (kb < 1024UL) {
    snprintf(out, size, "%lu KB free", static_cast<unsigned long>(kb));
  } else {
    const uint32_t tenths = freeBytes / (1024UL * 1024UL / 10UL);
    snprintf(out, size, "%lu.%lu MB free", static_cast<unsigned long>(tenths / 10UL),
             static_cast<unsigned long>(tenths % 10UL));
  }
}

// The device menu's Storage entry: the value row and the muted row under it,
// the words behind the caution mark on the standby face, which is a symbol and
// cannot say which state it means. Kept here with the other stat wordings so
// the host tests cover the boundaries the eye would miss.
//
// The value row is how full. The percentage floors, so a young store - most of
// them, for months - reads "Under 1% full" rather than 0%. That 0 used to be
// read as "not measured", and the entry said so on every cube with room to
// spare.
//
// The second row is the state, or failing one the space left: whether the
// store has stopped saving, how far back history now reaches once it has
// trimmed (item 12; keptFrom is a short date such as "3 Mar"), or how much
// room is left. Larger text gives that row up, so `folded` puts the state on
// the value row instead - the one fact the caution mark stands for may not go
// with it - and leaves the space left unsaid.
//
// ASCII only. The generated faces are subset and carry no en or em dash.
inline void storageMenuLines(bool valid, uint32_t usedBytes, uint32_t totalBytes,
                             bool trimmed, bool dropping, const char* keptFrom,
                             bool folded, char* value, size_t valueSize,
                             char* hint, size_t hintSize) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  if (!valid || totalBytes == 0) {
    // Unreadable, not empty: an unmeasured store may not be shown as room to
    // spare. The Device page in the browser says what was tried.
    snprintf(value, valueSize, "Cannot be read");
    snprintf(hint, hintSize, "See Device page");
    return;
  }
  const uint8_t percent = storagePercentUsed(usedBytes, totalBytes);
  const char* state = !folded   ? ""
                      : dropping ? ", not saving"
                      : trimmed  ? ", oldest deleted"
                                 : "";
  if (percent == 0) {
    snprintf(value, valueSize, "Under 1%% full%s", state);
  } else {
    snprintf(value, valueSize, "%u%% full%s", static_cast<unsigned>(percent),
             state);
  }
  if (dropping) {
    snprintf(hint, hintSize, "Not saving sessions");
  } else if (trimmed && keptFrom && *keptFrom) {
    snprintf(hint, hintSize, "Kept from %s", keptFrom);
  } else if (trimmed) {
    snprintf(hint, hintSize, "Oldest deleted");
  } else {
    storageFreeText(usedBytes >= totalBytes ? 0 : totalBytes - usedBytes, hint,
                    hintSize);
  }
}

// ---------------------------------------------------------------------------
// Time zones
// ---------------------------------------------------------------------------
// Human-readable zones over the POSIX TZ strings configTzTime() and tzset()
// need. Labels carry the standard-time offset - the daylight-saving rules in
// the value move the clock on their own - and name cities rather than the
// abbreviations, because "UTC+1 · Paris, Berlin" is answerable at setup while
// "CET-1CEST,M3.5.0,M10.5.0/3" is not. Anything outside the list is still
// reachable through the custom option, which takes a raw POSIX string. Every
// offset in use has a row, part-hour ones included (Marquesas, Eucla, Lord
// Howe, Chatham), so only a zone with unusual rules needs the custom option.
//
// Here rather than in Connectivity.cpp so the host tests can hold the table to
// the rules it claims: Mexico City was once listed under US daylight saving,
// which it abolished in 2022, and the Azores were given none at all.
//
// `iana` lists the browser zone names (Intl's timeZone) each entry stands for,
// space-separated, so first-time setup can preselect the owner's zone.
//
// Cairo, Jerusalem and Santiago change at hours past 24, or at 24 itself
// (Jerusalem's "M3.4.4/26" is the fourth Thursday of March plus 26 hours: the
// Friday at 02:00). newlib does not document that, but its source accepts it:
// Espressif's fork, on its esp-4.3.0 and esp-4.6.0 branches, reads the hour
// with sscanf "%hu" and no range check, and __tzcalc_limits adds the seconds
// to the day's midnight. posixZoneOffsetAt() models exactly that, and the host
// tests hold all three to their real 2026 changes. HARDWARE_TEST_PLAN.md has a
// board check that the toolchain built into core 3.3.11 behaves the same.
struct TimezoneChoice {
  const char* label;
  const char* posix;
  const char* iana;
};
constexpr TimezoneChoice TIMEZONE_CHOICES[] = {
    {"UTC-12 · Baker Island (no daylight saving)", "<-12>12", "Etc/GMT+12"},
    {"UTC-11 · Pago Pago, Niue (SST)", "SST11",
     "Pacific/Pago_Pago Pacific/Midway Pacific/Niue"},
    {"UTC-10 · Honolulu (HST)", "HST10", "Pacific/Honolulu"},
    {"UTC-9:30 · Marquesas Islands", "<-0930>9:30", "Pacific/Marquesas"},
    {"UTC-9 · Anchorage (AKST/AKDT)", "AKST9AKDT,M3.2.0,M11.1.0",
     "America/Anchorage America/Juneau America/Sitka America/Nome"},
    {"UTC-8 · Los Angeles, Vancouver (PST/PDT)", "PST8PDT,M3.2.0,M11.1.0",
     "America/Los_Angeles America/Vancouver America/Tijuana"},
    {"UTC-7 · Denver, Calgary (MST/MDT)", "MST7MDT,M3.2.0,M11.1.0",
     "America/Denver America/Edmonton America/Boise"},
    {"UTC-7 · Phoenix (MST, no daylight saving)", "MST7",
     "America/Phoenix America/Hermosillo"},
    {"UTC-6 · Chicago, Winnipeg (CST/CDT)", "CST6CDT,M3.2.0,M11.1.0",
     "America/Chicago America/Winnipeg"},
    {"UTC-6 · Mexico City, Guatemala (CST, no daylight saving)", "CST6",
     "America/Mexico_City America/Monterrey America/Guatemala "
     "America/Costa_Rica America/El_Salvador America/Regina"},
    {"UTC-5 · New York, Toronto (EST/EDT)", "EST5EDT,M3.2.0,M11.1.0",
     "America/New_York America/Toronto America/Detroit"},
    {"UTC-5 · Bogotá, Lima, Panama (no daylight saving)", "<-05>5",
     "America/Bogota America/Lima America/Guayaquil America/Panama "
     "America/Cancun America/Jamaica"},
    {"UTC-4 · Halifax (AST/ADT)", "AST4ADT,M3.2.0,M11.1.0",
     "America/Halifax Atlantic/Bermuda"},
    {"UTC-4 · Santiago (summer UTC-3)", "<-04>4<-03>,M9.1.6/24,M4.1.6/24",
     "America/Santiago"},
    {"UTC-4 · Caracas, La Paz, Puerto Rico", "<-04>4",
     "America/Caracas America/La_Paz America/Puerto_Rico "
     "America/Santo_Domingo America/Manaus"},
    {"UTC-3:30 · St John's (NST/NDT)", "NST3:30NDT,M3.2.0,M11.1.0",
     "America/St_Johns"},
    {"UTC-3 · São Paulo, Buenos Aires", "<-03>3",
     "America/Sao_Paulo America/Argentina/Buenos_Aires America/Montevideo"},
    {"UTC-2 · South Georgia, Fernando de Noronha", "<-02>2",
     "Atlantic/South_Georgia America/Noronha"},
    {"UTC-1 · Cape Verde (no daylight saving)", "<-01>1",
     "Atlantic/Cape_Verde"},
    {"UTC-1 · Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1", "Atlantic/Azores"},
    {"UTC+0 · London, Dublin, Lisbon (GMT/BST)", "GMT0BST,M3.5.0/1,M10.5.0",
     "Europe/London Europe/Dublin Europe/Lisbon Atlantic/Madeira "
     "Atlantic/Canary Atlantic/Faroe Europe/Jersey Europe/Guernsey "
     "Europe/Isle_of_Man"},
    {"UTC+0 · UTC (no daylight saving)", "UTC0",
     "UTC Etc/UTC Africa/Abidjan Africa/Accra Atlantic/Reykjavik"},
    {"UTC+1 · Paris, Berlin, Madrid, Rome (CET/CEST)",
     "CET-1CEST,M3.5.0,M10.5.0/3",
     "Europe/Paris Europe/Berlin Europe/Madrid Europe/Rome Europe/Amsterdam "
     "Europe/Brussels Europe/Vienna Europe/Zurich Europe/Stockholm "
     "Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague "
     "Europe/Budapest"},
    {"UTC+1 · Lagos, Algiers, Tunis (no daylight saving)", "WAT-1",
     "Africa/Lagos Africa/Algiers Africa/Tunis Africa/Kinshasa"},
    {"UTC+2 · Athens, Helsinki, Kyiv (EET/EEST)",
     "EET-2EEST,M3.5.0/3,M10.5.0/4",
     "Europe/Athens Europe/Helsinki Europe/Kyiv Europe/Kiev Europe/Bucharest "
     "Europe/Sofia Europe/Riga Europe/Tallinn Europe/Vilnius"},
    {"UTC+2 · Cairo (EET/EEST)", "EET-2EEST,M4.5.5/0,M10.5.4/24",
     "Africa/Cairo"},
    {"UTC+2 · Jerusalem (IST/IDT)", "IST-2IDT,M3.4.4/26,M10.5.0",
     "Asia/Jerusalem Asia/Tel_Aviv"},
    {"UTC+2 · Johannesburg (SAST)", "SAST-2",
     "Africa/Johannesburg Africa/Harare Africa/Maputo"},
    {"UTC+3 · Istanbul, Moscow, Nairobi", "<+03>-3",
     "Europe/Istanbul Europe/Moscow Africa/Nairobi Asia/Riyadh Asia/Baghdad "
     "Asia/Qatar Europe/Minsk"},
    {"UTC+3:30 · Tehran", "<+0330>-3:30", "Asia/Tehran"},
    {"UTC+4 · Dubai, Abu Dhabi", "<+04>-4",
     "Asia/Dubai Asia/Muscat Asia/Baku Asia/Tbilisi Asia/Yerevan"},
    {"UTC+4:30 · Kabul", "<+0430>-4:30", "Asia/Kabul"},
    {"UTC+5 · Karachi, Tashkent, Almaty", "<+05>-5",
     "Asia/Karachi Asia/Tashkent Indian/Maldives Asia/Almaty"},
    {"UTC+5:30 · Delhi, Mumbai, Colombo (IST)", "IST-5:30",
     "Asia/Kolkata Asia/Calcutta Asia/Colombo"},
    {"UTC+5:45 · Kathmandu", "<+0545>-5:45", "Asia/Kathmandu Asia/Katmandu"},
    {"UTC+6 · Dhaka, Bishkek", "<+06>-6", "Asia/Dhaka Asia/Bishkek"},
    {"UTC+6:30 · Yangon", "<+0630>-6:30", "Asia/Yangon Asia/Rangoon"},
    {"UTC+7 · Bangkok, Jakarta, Hanoi", "<+07>-7",
     "Asia/Bangkok Asia/Jakarta Asia/Ho_Chi_Minh Asia/Saigon"},
    {"UTC+8 · Singapore, Hong Kong, Beijing, Perth", "<+08>-8",
     "Asia/Singapore Asia/Hong_Kong Asia/Shanghai Asia/Taipei Asia/Manila "
     "Asia/Kuala_Lumpur Australia/Perth"},
    {"UTC+8:45 · Eucla", "<+0845>-8:45", "Australia/Eucla"},
    {"UTC+9 · Tokyo, Seoul", "<+09>-9", "Asia/Tokyo Asia/Seoul"},
    {"UTC+9:30 · Darwin (ACST, no daylight saving)", "ACST-9:30",
     "Australia/Darwin"},
    {"UTC+9:30 · Adelaide (ACST/ACDT)", "ACST-9:30ACDT,M10.1.0,M4.1.0/3",
     "Australia/Adelaide Australia/Broken_Hill"},
    {"UTC+10 · Brisbane (AEST, no daylight saving)", "AEST-10",
     "Australia/Brisbane Pacific/Guam Pacific/Port_Moresby"},
    {"UTC+10 · Sydney, Melbourne (AEST/AEDT)", "AEST-10AEDT,M10.1.0,M4.1.0/3",
     "Australia/Sydney Australia/Melbourne Australia/Canberra "
     "Australia/Hobart"},
    {"UTC+10:30 · Lord Howe Island", "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0",
     "Australia/Lord_Howe"},
    {"UTC+11 · Nouméa, Solomon Islands", "<+11>-11",
     "Pacific/Noumea Pacific/Guadalcanal Pacific/Efate"},
    {"UTC+12 · Fiji, Kamchatka, Marshall Islands", "<+12>-12",
     "Pacific/Fiji Asia/Kamchatka Pacific/Majuro Pacific/Tarawa"},
    {"UTC+12 · Auckland (NZST/NZDT)", "NZST-12NZDT,M9.5.0,M4.1.0/3",
     "Pacific/Auckland"},
    {"UTC+12:45 · Chatham Islands",
     "<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45", "Pacific/Chatham"},
    {"UTC+13 · Tonga, Samoa (no daylight saving)", "<+13>-13",
     "Pacific/Tongatapu Pacific/Apia Pacific/Fakaofo"},
    {"UTC+14 · Kiritimati", "<+14>-14", "Pacific/Kiritimati"},
};
// The zone a new cube starts in. First-time setup offers the browser's own
// zone in its place while this is still what is saved.
constexpr char FACTORY_TIMEZONE[] = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr size_t TIMEZONE_CHOICE_COUNT =
    sizeof(TIMEZONE_CHOICES) / sizeof(TIMEZONE_CHOICES[0]);

// What a POSIX TZ string says about the offsets, in minutes EAST of UTC - the
// sign people say aloud. POSIX writes it the other way round (west positive),
// which is why "CET-1" is an hour ahead. A string with a daylight name but no
// explicit daylight offset is one hour ahead of standard, as POSIX specifies.
struct ZoneOffsets {
  bool valid = false;
  bool daylight = false;
  int16_t standardEast = 0;
  int16_t daylightEast = 0;
};

namespace zone_detail {
// Skips a zone abbreviation: three or more letters, or anything in <...>.
inline const char* skipZoneName(const char* text) {
  if (*text == '<') {
    const char* close = strchr(text, '>');
    return close ? close + 1 : nullptr;
  }
  const char* start = text;
  while ((*text >= 'A' && *text <= 'Z') || (*text >= 'a' && *text <= 'z')) ++text;
  return text - start >= 3 ? text : nullptr;
}
// [+-]hh[:mm[:ss]], as minutes west. Returns the end, or nullptr.
inline const char* parseOffset(const char* text, int32_t& minutesWest) {
  int32_t sign = 1;
  if (*text == '+' || *text == '-') {
    if (*text == '-') sign = -1;
    ++text;
  }
  if (*text < '0' || *text > '9') return nullptr;
  int32_t hours = 0;
  while (*text >= '0' && *text <= '9') hours = hours * 10 + (*text++ - '0');
  int32_t minutes = 0;
  if (*text == ':') {
    ++text;
    while (*text >= '0' && *text <= '9') minutes = minutes * 10 + (*text++ - '0');
    if (*text == ':') {
      ++text;
      while (*text >= '0' && *text <= '9') ++text;
    }
  }
  if (hours > 24 || minutes > 59) return nullptr;
  minutesWest = sign * (hours * 60 + minutes);
  return text;
}
}  // namespace zone_detail

inline ZoneOffsets posixZoneOffsets(const char* tz) {
  ZoneOffsets result;
  if (tz == nullptr) return result;
  const char* cursor = zone_detail::skipZoneName(tz);
  if (cursor == nullptr) return result;
  int32_t standardWest = 0;
  cursor = zone_detail::parseOffset(cursor, standardWest);
  if (cursor == nullptr) return result;
  result.valid = true;
  result.standardEast = static_cast<int16_t>(-standardWest);
  result.daylightEast = result.standardEast;
  if (*cursor == '\0' || *cursor == ',') return result;
  const char* afterName = zone_detail::skipZoneName(cursor);
  if (afterName == nullptr) {
    result.valid = false;
    return result;
  }
  result.daylight = true;
  result.daylightEast = static_cast<int16_t>(result.standardEast + 60);
  int32_t daylightWest = 0;
  const char* afterOffset = zone_detail::parseOffset(afterName, daylightWest);
  if (afterOffset != nullptr) {
    result.daylightEast = static_cast<int16_t>(-daylightWest);
  }
  return result;
}

namespace zone_detail {
// Mm.w.d[/time], the only rule form the table uses. The time is read as
// newlib reads it: unsigned hours with no upper bound, then optional minutes
// and seconds. newlib reads a signed hour with "%hu", which wraps "-1" to
// 65535, so a sign is refused here rather than modelled.
struct ZoneRule {
  int32_t month = 0, week = 0, weekday = 0;
  int32_t seconds = 7200;  // POSIX's default, 02:00.
};
inline const char* parseRule(const char* text, ZoneRule& rule) {
  rule = ZoneRule{};
  if (text == nullptr || *text != 'M') return nullptr;
  ++text;
  int32_t* fields[3] = {&rule.month, &rule.week, &rule.weekday};
  for (int i = 0; i < 3; ++i) {
    if (i > 0) {
      if (*text != '.') return nullptr;
      ++text;
    }
    if (*text < '0' || *text > '9') return nullptr;
    while (*text >= '0' && *text <= '9') *fields[i] = *fields[i] * 10 + (*text++ - '0');
  }
  if (rule.month < 1 || rule.month > 12 || rule.week < 1 || rule.week > 5 ||
      rule.weekday > 6) {
    return nullptr;
  }
  if (*text == '/') {
    ++text;
    if (*text < '0' || *text > '9') return nullptr;
    int32_t parts[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
      while (*text >= '0' && *text <= '9') {
        parts[i] = parts[i] * 10 + (*text++ - '0');
        if (parts[i] > 65535) return nullptr;
      }
      if (i < 2 && *text == ':' && text[1] >= '0' && text[1] <= '9') {
        ++text;
      } else {
        break;
      }
    }
    rule.seconds = parts[0] * 3600 + parts[1] * 60 + parts[2];
  }
  return text;
}
// The local day the rule falls on in year: the week-th weekday of the month,
// week 5 meaning the last.
inline int32_t ruleDay(int32_t year, const ZoneRule& rule) {
  const int32_t first = civilDayNumber(year, rule.month, 1);
  const int32_t firstWeekday = ((first % 7) + 7 + 4) % 7;  // 1970-01-01, a Thursday.
  int32_t day = first + (rule.weekday - firstWeekday + 7) % 7 + (rule.week - 1) * 7;
  const int32_t next = rule.month == 12 ? civilDayNumber(year + 1, 1, 1)
                                        : civilDayNumber(year, rule.month + 1, 1);
  while (day >= next) day -= 7;
  return day;
}
}  // namespace zone_detail

// The offset, in minutes east, that a POSIX TZ string gives at the instant
// utc, computed as newlib's tzset() and __tzcalc_limits compute it: the start
// rule's time is local standard time, the end rule's local daylight time, the
// rule's seconds are added to its day however many there are, and a start
// later in the year than the end means southern summer. False for a string
// the model does not read (no rules, J or n rules, a signed time) - none of
// which the table uses.
inline bool posixZoneOffsetAt(const char* tz, int64_t utc, int32_t& east) {
  const ZoneOffsets offsets = posixZoneOffsets(tz);
  if (!offsets.valid) return false;
  if (!offsets.daylight) {
    east = offsets.standardEast;
    return true;
  }
  const char* rules = strchr(tz, ',');
  if (rules == nullptr) return false;
  zone_detail::ZoneRule start, end;
  const char* cursor = zone_detail::parseRule(rules + 1, start);
  if (cursor == nullptr || *cursor != ',') return false;
  cursor = zone_detail::parseRule(cursor + 1, end);
  if (cursor == nullptr || *cursor != '\0') return false;

  const int64_t localStandard = utc + static_cast<int64_t>(offsets.standardEast) * 60;
  const int32_t today = localDayOf(localStandard);
  int32_t year = 1970 + static_cast<int32_t>(today / 365);
  while (civilDayNumber(year, 1, 1) > today) --year;
  while (civilDayNumber(year + 1, 1, 1) <= today) ++year;

  const int64_t begins = static_cast<int64_t>(zone_detail::ruleDay(year, start)) * 86400 +
                         start.seconds - static_cast<int64_t>(offsets.standardEast) * 60;
  const int64_t ends = static_cast<int64_t>(zone_detail::ruleDay(year, end)) * 86400 +
                       end.seconds - static_cast<int64_t>(offsets.daylightEast) * 60;
  const bool daylight = begins < ends ? (utc >= begins && utc < ends)
                                      : (utc >= begins || utc < ends);
  east = daylight ? offsets.daylightEast : offsets.standardEast;
  return true;
}

// Whether a space-separated IANA list names `zone` exactly.
inline bool ianaListContains(const char* list, const char* zone) {
  if (list == nullptr || zone == nullptr || *zone == '\0') return false;
  const size_t length = strlen(zone);
  const char* cursor = list;
  while (*cursor) {
    while (*cursor == ' ') ++cursor;
    const char* end = cursor;
    while (*end && *end != ' ') ++end;
    if (static_cast<size_t>(end - cursor) == length &&
        strncmp(cursor, zone, length) == 0) {
      return true;
    }
    cursor = end;
  }
  return false;
}

// The table entry a browser zone maps to, or -1. The setup page runs the same
// rule in script (it has the browser's zone; the cube does not), and this is
// the reference for it.
inline int timezoneChoiceForIana(const char* zone) {
  for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
    if (ianaListContains(TIMEZONE_CHOICES[index].iana, zone)) {
      return static_cast<int>(index);
    }
  }
  return -1;
}

// ---------------------------------------------------------------------------
// The clock, and who set it
// ---------------------------------------------------------------------------
// A clock a browser offered can be wrong in a way NTP's cannot: the first page
// opened after an offline restart wins, and its computer may be minutes out.
// So a browser may correct a clock that only browsers have ever set, but never
// one a time server has answered for. Small differences are left alone, so two
// healthy browsers a second apart do not take turns stepping the clock.
enum class ClockSource : uint8_t { None, Browser, Network };
enum class BrowserClockVerdict : uint8_t { Accept, Unchanged, Refused, Implausible };
constexpr int64_t BROWSER_CLOCK_CORRECTION_SECONDS = 120;

constexpr BrowserClockVerdict browserClockVerdict(ClockSource source,
                                                  int64_t current,
                                                  int64_t offered) {
  return !browserClockAcceptable(offered) ? BrowserClockVerdict::Implausible
         : source == ClockSource::Network ? BrowserClockVerdict::Refused
         : source == ClockSource::None    ? BrowserClockVerdict::Accept
         : (offered - current >= BROWSER_CLOCK_CORRECTION_SECONDS ||
            current - offered >= BROWSER_CLOCK_CORRECTION_SECONDS)
             ? BrowserClockVerdict::Accept
             : BrowserClockVerdict::Unchanged;
}

// How far the wall clock jumped between two samples of it taken on the loop,
// or zero when it only moved as far as the millisecond clock did. Either sample
// being unset (zero) is not a jump: the clock arriving is handled by
// backfilledStart() rather than read as a forty-year step.
constexpr int64_t CLOCK_STEP_TOLERANCE_SECONDS = 2;

constexpr int64_t clockStepSeconds(int64_t lastEpoch, uint32_t lastMs,
                                   int64_t nowEpoch, uint32_t nowMs) {
  return (lastEpoch <= 0 || nowEpoch <= 0)
             ? 0
             : ((nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U)) >
                     CLOCK_STEP_TOLERANCE_SECONDS ||
                 nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U)) <
                     -CLOCK_STEP_TOLERANCE_SECONDS)
                    ? nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U))
                    : 0);
}

// The wall-clock start of something still open - a timer, a session, an
// overtime count - once the clock is known. A start stamped while the clock was
// unset is zero, and is worked out from how long ago in millis() it began; one
// stamped on a clock that has since been stepped moves with the step, because
// it was read off the clock that was wrong. Anything else stands.
constexpr int64_t backfilledStart(int64_t stored, int64_t nowEpoch, uint32_t nowMs,
                                  uint32_t startedMs, int64_t step) {
  return nowEpoch <= 0 ? stored
         : stored <= 0 ? nowEpoch - static_cast<int64_t>((nowMs - startedMs) / 1000U)
                       : stored + step;
}

// ---------------------------------------------------------------------------
// Which network an attempt is on
// ---------------------------------------------------------------------------
// Every attempt tries every saved network in turn, rather than one per attempt:
// alternating meant a hybrid worker arriving at the office waited for the
// attempt that happened to be the office's turn - thirty minutes in back-off.
// Each network gets a stage of up to fifteen seconds, or less once it has given
// a verdict (not found, password refused), so four networks cost a minute at
// most and a cube at a desk none of them reaches learns so in a few seconds each.
constexpr uint32_t STATION_STAGE_MS = 15000UL;

// A verdict that arrives this soon after a stage began is the network before
// it being let go, not this one answering: a scan of every channel takes
// longer than this before the driver can say "not found".
constexpr uint32_t STATION_VERDICT_SETTLE_MS = 1000UL;

constexpr bool stationVerdictCounts(uint32_t sinceStage) {
  return sinceStage >= STATION_VERDICT_SETTLE_MS;
}

// Whether the network being tried has had its turn.
constexpr bool stationStageOver(uint32_t sinceStage, bool refused) {
  return sinceStage >= STATION_STAGE_MS ||
         (refused && stationVerdictCounts(sinceStage));
}

// The saved networks in the order an attempt tries them: the one last joined
// first when the owner keeps that order, then the rest by slot. Slots are
// 1..NETWORK_SLOTS; `saved` is indexed by slot - 1. Returns how many were
// written. A last-joined slot that has since been cleared is skipped rather
// than tried empty.
inline uint8_t networkJoinOrder(const bool saved[NETWORK_SLOTS], uint8_t order,
                                uint8_t lastJoined,
                                uint8_t out[NETWORK_SLOTS]) {
  uint8_t count = 0;
  const bool lead = order == NETWORK_ORDER_LAST_SUCCESS && lastJoined >= 1 &&
                    lastJoined <= NETWORK_SLOTS && saved[lastJoined - 1];
  if (lead) out[count++] = lastJoined;
  for (uint8_t slot = 1; slot <= NETWORK_SLOTS; ++slot) {
    if (!saved[slot - 1] || (lead && slot == lastJoined)) continue;
    out[count++] = slot;
  }
  return count;
}

// How long one attempt runs in the recovery window before the next starts: a
// stage for each network, and never less than the thirty seconds the cube has
// always given its first network to reappear before raising the setup network.
constexpr uint32_t stationAttemptMs(uint8_t networks) {
  return (networks < 2 ? 2U : networks) * STATION_STAGE_MS;
}

// The back-off attempt, from a cold radio: every stage, plus the start-up the
// single 45-second figure was sized for.
constexpr uint32_t RECOVERY_RADIO_START_MS = RECOVERY_ATTEMPT_MS - 2 * STATION_STAGE_MS;
constexpr uint32_t recoveryAttemptMs(uint8_t networks) {
  return stationAttemptMs(networks) + RECOVERY_RADIO_START_MS;
}
constexpr bool recoveryAttemptRunning(uint32_t sinceAttempt, uint8_t networks) {
  return sinceAttempt < recoveryAttemptMs(networks);
}
static_assert(recoveryAttemptMs(2) == RECOVERY_ATTEMPT_MS,
              "two networks keep the attempt length the cube always had");
static_assert(recoveryAttemptMs(NETWORK_SLOTS) < RECOVERY_BACKOFF_MS,
              "a full sweep must end before the next one is due");

// "No known network here": an attempt in which every saved network said it was
// not there. A refusal or a silence is not that - the network may be here with
// a changed password, or slow - so the glass only says it on the one verdict
// that means it.
constexpr bool noKnownNetworkHere(uint8_t stagesNotFound, uint8_t stages) {
  return stages > 0 && stagesNotFound >= stages;
}

// Whether the station may try the saved networks on this pass of a recovery
// window. Not while the setup network was asked for on its own, and not while
// a phone is joined to it: the radio has one channel, and an attempt takes it
// away to scan and then to the router's channel, so the setup network that a
// phone has just found disappears under it - or, for a phone still looking,
// is never on air long enough to be found. The saved networks are tried again
// the pass the phone leaves.
constexpr bool homeRetryAllowed(bool setupOnly, bool phoneOnSetup) {
  return !setupOnly && !phoneOnSetup;
}

// A cube carried in from elsewhere during back-off should not wait out the
// rest of fifteen minutes before looking for the network it has just arrived
// at. Movement followed by rest - set down on a new desk - starts an attempt at
// once, but no more often than this, so a cube fidgeted with on one desk does
// not keep its radio cycling.
constexpr uint32_t SETTLED_RETRY_GAP_MS = 60000UL;

// A cube still travelling (travelStep() below) has not been set down on a new
// desk, however still it is for the moment: a bus at a stop is not an arrival.
// The retry waits for the travel to end, which is a minute of rest.
constexpr bool settledRetryDue(bool backoffRadioIdle, bool carried, bool settled,
                               uint32_t sinceAttempt, bool travelling) {
  return backoffRadioIdle && carried && settled && !travelling &&
         sinceAttempt >= SETTLED_RETRY_GAP_MS;
}

// Travel quiet (A49). A cube in a bag is handled for the length of a commute,
// and every rule that reads movement as a hand - motion wake, the settled
// network retry, turn-to-start - reads the bag as a hand over and over. So
// when movement has gone on for more than a minute with no session open, the
// cube is travelling: nothing it feels lights the glass, starts a session or
// sends the radio looking for a network, until it has rested for a minute.
//
// It is a condition those rules consult, not a state of the machine: what is
// on the glass is still standby or screen off, and a touch is still a person.
//
// "More than a minute" has to survive the gaps in a gyro reading of a walk -
// a step's dead point, a pause at a kerb - so a stillness shorter than
// TRAVEL_GAP_MS does not break the run. It has to NOT survive the gaps in a
// fidget: a cube picked up every twenty seconds on one desk rests fifteen
// seconds between handlings, and that is a desk, not a journey. Once
// travelling, only TRAVEL_REST_MS of stillness ends it, so a bus stop or a
// bag set on a station bench for half a minute is still the journey.
//
// The three figures are first estimates, to be tuned against a real commute on
// a board (HARDWARE_TEST_PLAN, travel quiet). The gyro threshold behind
// "moving" is BoardHardware's 80 dps, which a bag on a lap may not reach.
constexpr uint32_t TRAVEL_AFTER_MS = 60000UL;
constexpr uint32_t TRAVEL_GAP_MS = 15000UL;
constexpr uint32_t TRAVEL_REST_MS = 60000UL;

struct TravelState {
  bool travelling;
  bool inRun;            // a run of movement, gaps under TRAVEL_GAP_MS bridged
  uint32_t runStartedAt;
  uint32_t lastMovedAt;
};

constexpr TravelState TRAVEL_IDLE = {false, false, 0, 0};

// One pass. Off, without a sensor (moving reads true for ever there), or with a
// session open, nothing is tracked: a session's own movement rules are the
// ones that apply, and a run does not carry across one. Rollover-safe: every
// comparison is an unsigned difference.
constexpr TravelState travelStep(TravelState s, bool enabled,
                                 bool sensorAvailable, bool sessionOpen,
                                 bool moving, uint32_t now) {
  if (!enabled || !sensorAvailable || sessionOpen) return TRAVEL_IDLE;
  if (moving) {
    const bool fresh = !s.inRun || now - s.lastMovedAt >= TRAVEL_GAP_MS;
    const uint32_t start = fresh ? now : s.runStartedAt;
    return TravelState{s.travelling || now - start >= TRAVEL_AFTER_MS, true,
                       start, now};
  }
  if (s.travelling) {
    return now - s.lastMovedAt >= TRAVEL_REST_MS ? TRAVEL_IDLE : s;
  }
  if (s.inRun && now - s.lastMovedAt >= TRAVEL_GAP_MS) return TRAVEL_IDLE;
  return s;
}

// Why the station last lost or failed to reach its network, from the reason
// codes ESP-IDF reports with WIFI_EVENT_STA_DISCONNECTED (wifi_err_reason_t).
// The numbers are IDF's; written out so this header needs no IDF include.
//
// Refused and NoHandshake used to be one cause, "Password refused". They are
// not the same verdict. AUTH_FAIL (202) is the network saying no. A handshake
// that times out (AUTH_EXPIRE, the 4-way and group-key timeouts,
// HANDSHAKE_TIMEOUT) is the network never finishing: a wrong WPA2 passphrase
// is the usual reason, but a signal too weak to carry the exchange ends the
// same way - and the cube's transmit ceiling (MAX_TX_POWER_QUARTER_DBM) makes
// that likelier at the far end of a house. Telling an owner whose password is
// right that it was refused sends them to retype it, which fixes nothing.
enum class DisconnectCause : uint8_t {
  None, NotFound, Refused, NoHandshake, Lost, Left, Other
};

constexpr DisconnectCause disconnectCause(uint8_t reason) {
  return reason == 0 ? DisconnectCause::None
         // NO_AP_FOUND and its IDF 5 variants (security, authmode, RSSI).
         : (reason == 201 || reason == 210 || reason == 211 || reason == 212)
             ? DisconnectCause::NotFound
         // AUTH_FAIL: the network answered and turned the cube away.
         : reason == 202 ? DisconnectCause::Refused
         // AUTH_EXPIRE, 4-way and group-key timeouts, HANDSHAKE_TIMEOUT: the
         // network answered and the exchange never finished.
         : (reason == 2 || reason == 15 || reason == 16 || reason == 204)
             ? DisconnectCause::NoHandshake
         // BEACON_TIMEOUT and inactivity: out of range, or the router went.
         : (reason == 200 || reason == 4 || reason == 23) ? DisconnectCause::Lost
         // The cube itself left (a network change, offline mode).
         : (reason == 3 || reason == 8) ? DisconnectCause::Left
                                        : DisconnectCause::Other;
}

// Either kind of no: the network was there and did not let the cube in. An
// attempt moves on to the next saved network at once on either.
constexpr bool disconnectWasRefusal(DisconnectCause cause) {
  return cause == DisconnectCause::Refused ||
         cause == DisconnectCause::NoHandshake;
}

// One sentence for the Device page.
constexpr const char* disconnectCauseText(DisconnectCause cause) {
  return cause == DisconnectCause::NotFound
             ? "The network was not found. It may be out of range, renamed, or "
               "5 GHz only - the cube joins 2.4 GHz networks."
         : cause == DisconnectCause::Refused
             ? "The network refused the password. A campus or office network "
               "that signs people in with a username will not accept the cube "
               "this way - see Help."
         : cause == DisconnectCause::NoHandshake
             ? "The network did not finish checking the password. Usually the "
               "password is wrong, but a weak signal ends the same way, so try "
               "the cube nearer the router before typing it again."
         : cause == DisconnectCause::Lost
             ? "The network stopped answering: out of range, or the router went "
               "away."
         : cause == DisconnectCause::Left ? "The cube left the network itself."
         : cause == DisconnectCause::Other ? "The network dropped the connection."
                                           : "";
}

// A few words for the glass, which has one line - two with the MAC after it,
// which has no space to break at, so "Password or weak signal" left the MAC
// cut short. The Device page says the rest (disconnectCauseText()).
constexpr const char* disconnectCauseShort(DisconnectCause cause) {
  return cause == DisconnectCause::NotFound      ? "Network not found"
         : cause == DisconnectCause::Refused     ? "Password refused"
         : cause == DisconnectCause::NoHandshake ? "Password or signal"
         : cause == DisconnectCause::Lost        ? "Network lost"
                                                 : "Not connected";
}

// ---------------------------------------------------------------------------
// The setup network's name
// ---------------------------------------------------------------------------
// Every cube used to call its setup network POMO-CUBE-SETUP, so two being set
// up in one room were indistinguishable. The suffix is the last two bytes of
// the station MAC: fixed for the board, printed on the Device page beside the
// MAC itself, and short enough to read off the glass. The web address is not
// suffixed: it stays pomocube.local on every cube, which the owner preferred
// to a name per board.
constexpr size_t CUBE_SUFFIX_SIZE = 5;       // "A1B2" and the terminator
constexpr size_t CUBE_SETUP_SSID_SIZE = 15;  // "POMO-CUBE-A1B2"

inline void cubeNameSuffix(const uint8_t* mac, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (mac == nullptr) {
    out[0] = '\0';
    return;
  }
  snprintf(out, size, "%02X%02X", static_cast<unsigned>(mac[4]),
           static_cast<unsigned>(mac[5]));
}

inline void cubeSetupSsid(const char* suffix, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "POMO-CUBE-%s", suffix ? suffix : "");
}

constexpr size_t MAC_TEXT_SIZE = 18;

inline void macText(const uint8_t* mac, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (mac == nullptr) {
    out[0] = '\0';
    return;
  }
  snprintf(out, size, "%02X:%02X:%02X:%02X:%02X:%02X",
           static_cast<unsigned>(mac[0]), static_cast<unsigned>(mac[1]),
           static_cast<unsigned>(mac[2]), static_cast<unsigned>(mac[3]),
           static_cast<unsigned>(mac[4]), static_cast<unsigned>(mac[5]));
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

// Battery honesty (item 13).
//
// The reseed after a stuck run used to take the sample that broke the run,
// which under sustained radio load is a loaded reading: an aged cell could be
// reseeded below the critical line while it rested near 3.5 V. The highest
// sample refused during the run is the one taken between transmit bursts, so it
// is the nearest the run came to the resting voltage. Zero means none was seen.
constexpr uint16_t batteryReseedMillivolts(uint16_t sample, uint16_t stuckPeak) {
  return stuckPeak > sample ? stuckPeak : sample;
}

// A critical reading must stand this long before it closes a session. A cell
// that is really at its cut-off stays there; a sag does not.
constexpr uint32_t BATTERY_CRITICAL_HOLD_MS = 60000UL;

constexpr bool batteryCriticalHeld(uint32_t criticalForMs) {
  return criticalForMs >= BATTERY_CRITICAL_HOLD_MS;
}

// Starting is refused on the reading alone, with no hold: refusing a start
// loses nothing, and starting one the guard will close in a minute is worse.
constexpr bool sessionStartAllowed(uint16_t millivolts, bool charging) {
  return !batteryCritical(millivolts, charging);
}

// A side colour's floor (A4). The colour is the activity name's on the ink
// timer face, and the fill under ink text in the browser and on paper pills,
// so it has to clear 4.5:1 against ink. The reminder grounds are darkened
// towards ink for paper text; a side colour is lightened towards paper for ink.
constexpr uint32_t minAccentLuminance(uint16_t ink) {
  return (luminanceRgb565(ink) + LUMINANCE_FLARE) * 9UL / 2UL -
         LUMINANCE_FLARE + 1UL;
}

// Idempotent for the reason readableGroundRgb565() is. Twelve steps is
// enough for pure black against this ink; the host test walks the range.
constexpr uint16_t readableAccentRgb565(uint16_t colour, uint16_t ink,
                                        uint16_t paper) {
  uint16_t accent = colour;
  for (uint8_t step = 0;
       step < 12 && luminanceRgb565(accent) < minAccentLuminance(ink); ++step) {
    accent = mixRgb565(accent, paper, 0.25f);
  }
  return accent;
}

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

// How long the switch offer waits before it switches by itself (A7). Zero
// means the provisional threshold, as it always has; SWITCH_WAIT_NEVER means
// it waits for a press.
constexpr uint8_t SWITCH_WAIT_NEVER = 0xFF;

constexpr uint32_t offerWaitMs(uint8_t switchWaitSeconds,
                               uint16_t provisionalSeconds) {
  return switchWaitSeconds == SWITCH_WAIT_NEVER ? UINT32_MAX
         : switchWaitSeconds == 0
             ? static_cast<uint32_t>(provisionalSeconds) * 1000UL
             : static_cast<uint32_t>(switchWaitSeconds) * 1000UL;
}

// Seconds left on the glass; zero when nothing is counting, which includes an
// offer that waits for a press.
constexpr uint8_t offerCountdownSeconds(uint32_t waitMs, uint32_t restedMs) {
  return waitMs == UINT32_MAX || restedMs >= waitMs
             ? 0
             : static_cast<uint8_t>((waitMs - restedMs + 999UL) / 1000UL);
}

constexpr bool offerSwitchDue(uint32_t waitMs, uint32_t restedMs) {
  return waitMs != UINT32_MAX && restedMs >= waitMs;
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

// Remembering the prompt was not enough on its own. The turn still fired in the
// hand, so the glass swapped the prompt the owner had lifted the cube to answer
// for another side's countdown, and a few seconds more of holding it still
// started that side. The finished screens - Saved, Pomodoro complete, the break
// selector and Break over - are the ones an owner picks the cube up to press,
// so on them a turn counts only once the cube looks set down: its face within
// about 20 degrees of level. A desk gives that with room to spare, even with
// the board a few degrees off square in its insert; a hand at reading angle is
// nearer 30 to 60 degrees. It is geometry rather than a tremor threshold, so it
// needs no figure that only a bench could supply. Squared on both sides, so no
// root is taken.
constexpr float SET_DOWN_MIN_ALIGNMENT = 0.94f;

constexpr bool setDownSquare(float ax, float ay, float az, int8_t axis,
                             float minimum = SET_DOWN_MIN_ALIGNMENT) {
  return (axis == 1 || axis == -1   ? ax * ax
          : axis == 2 || axis == -2 ? ay * ay
          : axis == 3 || axis == -3 ? az * az
                                    : 0.0f) >=
             minimum * minimum * (ax * ax + ay * ay + az * az) &&
         axis != 0 && (ax * ax + ay * ay + az * az) > 0.0f;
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

// One bit per activity side, side 1 in bit 0. Sides outside 1-4 have none.
constexpr bool sideFlag(uint8_t mask, uint8_t side) {
  return side >= 1 && side <= 4 && ((mask >> (side - 1)) & 1U) != 0;
}

// ---------------------------------------------------------------------------
// Access and automation (batch E: items 9 and 20).

// /control's four verbs. Connectivity.h names this RemoteCommand, the word the
// rest of the firmware already used for it. Start carries a side, which travels
// beside the verb rather than inside it.
enum class RemoteVerb : uint8_t { None, Pause, Resume, End, Start };

// What the timer under any face is doing, as far as a remote verb cares.
// Finished covers every face that waits on the owner after a timer stops -
// Pomodoro complete, break over, timer ended, the break choice - and Starting
// the provisional seconds before a turn becomes a timer.
enum class RemoteTimer : uint8_t { None, Starting, Running, Paused, Moving, Finished };

// The glass as /control sees it. The clock glance and a reminder are not
// here: they are faces a verb looks through, as picking the cube up does.
// The menu and a question are not looked through: someone is at the cube, or
// the cube is waiting for the owner's own answer about this very timer.
struct RemoteGlass {
  bool menuOpen = false;
  bool asking = false;  // "Still on?" or "End this session?"
  bool sessionActive = false;
  RemoteTimer timer = RemoteTimer::None;
  // What start needs and the other three do not. ready is false before setup
  // has finished and on the screens that are not about timers at all
  // (calibration, sleep). restingSide is the face the cube is settled on, 0
  // while it moves, is unsettled, or is being carried. enabledSides is one bit
  // per activity side, as sideFlag() reads it.
  bool ready = true;
  bool batteryCutOff = false;
  uint8_t restingSide = 0;
  uint8_t enabledSides = 0;
};

enum class RemoteVerdict : uint8_t {
  Accept,
  MenuOpen,
  Asking,
  Starting,
  NothingRunning,
  AlreadyPaused,
  NotPaused,
  Moving,
  NoSession,
  // Another command arrived on the same loop pass and has not been applied.
  Busy,
  // Start's own refusals, appended so the earlier codes keep their numbers.
  NotReady,
  SideDisabled,
  BatteryLow,
  TimerRunning,
  OtherFace
};

// The one place a remote verb is judged. handleControl() answers from it, and
// applyRemoteCommand() asks again before acting, so a 202 is only ever given
// for a command the glass carries out and a command the glass has stopped
// being able to carry out is dropped rather than left waiting.
//
// Start begins an established timer on a side, the way a press on "Start
// Writing?" does: the command is the decision, so there is no provisional wait.
// It is a start and never a switch - a running or held timer is work the flash
// has not been told about, and closing it is a choice the owner makes by ending
// it first. And it starts only the face the cube is resting on. The cube's
// faces are labelled, and resting a face down is what an activity is: a timer
// for side 1 on a cube sitting on side 3 would show one name while the desk
// shows another, and the next lift and landing on side 3 would offer to switch
// away from a timer the owner had just asked for. So a script names the side
// it means, and the cube refuses it, with the side it is on, when they differ.
inline RemoteVerdict remoteVerdict(RemoteVerb verb, const RemoteGlass& glass,
                                   uint8_t side = 0) {
  if (glass.menuOpen) return RemoteVerdict::MenuOpen;
  if (glass.asking) return RemoteVerdict::Asking;
  if (verb == RemoteVerb::Start) {
    if (!glass.ready) return RemoteVerdict::NotReady;
    if (!sideFlag(glass.enabledSides, side)) return RemoteVerdict::SideDisabled;
    if (glass.batteryCutOff) return RemoteVerdict::BatteryLow;
    switch (glass.timer) {
      case RemoteTimer::Moving: return RemoteVerdict::Moving;
      case RemoteTimer::Starting: return RemoteVerdict::Starting;
      case RemoteTimer::Running:
      case RemoteTimer::Paused: return RemoteVerdict::TimerRunning;
      default: break;
    }
    if (glass.restingSide == 0) return RemoteVerdict::Moving;
    if (glass.restingSide != side) return RemoteVerdict::OtherFace;
    return RemoteVerdict::Accept;
  }
  switch (verb) {
    case RemoteVerb::Pause:
      switch (glass.timer) {
        case RemoteTimer::Running: return RemoteVerdict::Accept;
        case RemoteTimer::Paused:
        case RemoteTimer::Moving: return RemoteVerdict::AlreadyPaused;
        case RemoteTimer::Starting: return RemoteVerdict::Starting;
        default: return RemoteVerdict::NothingRunning;
      }
    case RemoteVerb::Resume:
      switch (glass.timer) {
        case RemoteTimer::Paused: return RemoteVerdict::Accept;
        case RemoteTimer::Moving: return RemoteVerdict::Moving;
        case RemoteTimer::Running:
        case RemoteTimer::Starting: return RemoteVerdict::NotPaused;
        default: return RemoteVerdict::NothingRunning;
      }
    case RemoteVerb::End:
      return glass.sessionActive ? RemoteVerdict::Accept : RemoteVerdict::NoSession;
    default:
      return RemoteVerdict::NothingRunning;
  }
}

// A word a script can switch on, in the style of /live's phase.
inline const char* remoteVerdictCode(RemoteVerdict verdict) {
  switch (verdict) {
    case RemoteVerdict::Accept: return "accepted";
    case RemoteVerdict::MenuOpen: return "menu-open";
    case RemoteVerdict::Asking: return "asking";
    case RemoteVerdict::Starting: return "starting";
    case RemoteVerdict::NothingRunning: return "nothing-running";
    case RemoteVerdict::AlreadyPaused: return "already-paused";
    case RemoteVerdict::NotPaused: return "not-paused";
    case RemoteVerdict::Moving: return "moving";
    case RemoteVerdict::NoSession: return "no-session";
    case RemoteVerdict::Busy: return "busy";
    case RemoteVerdict::NotReady: return "not-ready";
    case RemoteVerdict::SideDisabled: return "side-disabled";
    case RemoteVerdict::BatteryLow: return "battery-low";
    case RemoteVerdict::TimerRunning: return "timer-running";
    case RemoteVerdict::OtherFace: return "other-face";
  }
  return "busy";
}

// And a sentence a phone shortcut can show as it is.
inline const char* remoteVerdictText(RemoteVerdict verdict) {
  switch (verdict) {
    case RemoteVerdict::Accept: return "Done.";
    case RemoteVerdict::MenuOpen:
      return "The cube's menu is open. Close it on the cube, then try again.";
    case RemoteVerdict::Asking:
      return "The cube is asking a question on the glass. Answer it there.";
    case RemoteVerdict::Starting:
      return "A timer is still starting. Try again in a few seconds.";
    case RemoteVerdict::NothingRunning: return "No timer is running.";
    case RemoteVerdict::AlreadyPaused: return "The timer is already paused.";
    case RemoteVerdict::NotPaused: return "The timer is not paused.";
    case RemoteVerdict::Moving:
      return "The cube is moving. Set it down to carry on.";
    case RemoteVerdict::NoSession: return "No session is open.";
    case RemoteVerdict::Busy:
      return "Another command is being carried out. Try again.";
    case RemoteVerdict::NotReady:
      return "The cube is not on its timer screens. Finish what it shows first.";
    case RemoteVerdict::SideDisabled: return "That side is switched off.";
    case RemoteVerdict::BatteryLow:
      return "The battery is too low to start. Put the cube on charge.";
    case RemoteVerdict::TimerRunning:
      return "A timer is already running. End it first.";
    case RemoteVerdict::OtherFace:
      return "The cube is resting on another side. Turn it, or start that side.";
  }
  return "Try again.";
}

// Failed PINs on /login (P1). Three free tries cover the owner's own typos;
// after that each wrong PIN doubles the wait, to a five-minute ceiling. At the
// ceiling a million PINs take years to walk, and an owner locked out by
// someone else's guessing waits five minutes at most. The count is forgotten
// after a day with no failure, so a typo a month never builds to a wait.
constexpr uint16_t PIN_FREE_TRIES = 3;
constexpr uint32_t PIN_BACKOFF_CAP_MS = 300000UL;
constexpr uint32_t PIN_FAILURES_FORGOTTEN_MS = 86400000UL;

inline uint32_t pinBackoffMs(uint16_t failures) {
  if (failures <= PIN_FREE_TRIES) return 0;
  const uint16_t doublings = failures - PIN_FREE_TRIES;
  if (doublings >= 9) return PIN_BACKOFF_CAP_MS;
  const uint32_t wait = 1000UL << doublings;
  return wait < PIN_BACKOFF_CAP_MS ? wait : PIN_BACKOFF_CAP_MS;
}

inline uint32_t pinWaitRemainingMs(uint16_t failures, uint32_t sinceLastFailureMs) {
  const uint32_t wait = pinBackoffMs(failures);
  return sinceLastFailureMs >= wait ? 0 : wait - sinceLastFailureMs;
}

inline uint16_t pinFailuresAfterQuiet(uint16_t failures, uint32_t sinceLastFailureMs) {
  return sinceLastFailureMs >= PIN_FAILURES_FORGOTTEN_MS ? 0 : failures;
}

// Rounded up, so a wait of 400 ms is "1 second" rather than "0 seconds".
inline uint32_t pinWaitSecondsText(uint32_t remainingMs) {
  return (remainingMs + 999UL) / 1000UL;
}

// The PIN is compared the way the tokens are: every byte, whatever the first
// difference, and an unset PIN admits nobody.
inline bool pinEquals(const char* provided, const char* stored) {
  return focusTokenEquals(provided, stored);
}

// A stored browser session's age (stress test 5). Epoch seconds, 0 for "the
// clock was not set". A session issued before the clock was set is Undated
// and a session issued "after" the present - the clock has been stepped
// backwards since - is Ahead. Both are accepted and re-dated from the clock
// (sessionRedated), so the first lives thirty days from when the clock
// arrived rather than for ever, and the second is neither wrapped into an
// enormous age and expired nor left to outlive its cookie.
enum class SessionAge : uint8_t { Fresh, Expired, Undated, Ahead };

inline SessionAge sessionAge(uint32_t issued, uint32_t now, uint32_t maxAgeSeconds) {
  if (now == 0) return issued == 0 ? SessionAge::Undated : SessionAge::Fresh;
  if (issued == 0) return SessionAge::Undated;
  if (now < issued) return SessionAge::Ahead;
  return now - issued > maxAgeSeconds ? SessionAge::Expired : SessionAge::Fresh;
}

inline bool sessionAccepted(SessionAge age) { return age != SessionAge::Expired; }

inline uint32_t sessionRedated(uint32_t issued, uint32_t now) {
  if (now == 0) return issued;
  if (issued == 0 || issued > now) return now;
  return issued;
}

// Where a new sign-in goes: the first free slot, counting from `next`, else
// the oldest (undated counts as oldest), ties to the first in that rotation.
// Plain round robin used to overwrite a signed-in browser while a slot sat
// empty beside it.
inline uint8_t chooseSessionSlot(const bool* used, const uint32_t* issued,
                                 uint8_t count, uint8_t next) {
  if (count == 0) return 0;
  next %= count;
  for (uint8_t i = 0; i < count; ++i) {
    const uint8_t slot = static_cast<uint8_t>((next + i) % count);
    if (!used[slot]) return slot;
  }
  uint8_t oldest = next;
  for (uint8_t i = 1; i < count; ++i) {
    const uint8_t slot = static_cast<uint8_t>((next + i) % count);
    if (issued[slot] < issued[oldest]) oldest = slot;
  }
  return oldest;
}

// "Chrome on Windows", for the list of signed-in browsers (P3). Built only
// from fixed words, never copied from the header, so whatever a client claims
// to be cannot reach the page as markup.
constexpr size_t BROWSER_LABEL_SIZE = 24;

inline void browserLabel(const char* userAgent, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const char* ua = userAgent ? userAgent : "";
  const char* browser = nullptr;
  if (strstr(ua, "Edg/") || strstr(ua, "EdgA/") || strstr(ua, "EdgiOS/")) browser = "Edge";
  else if (strstr(ua, "OPR/")) browser = "Opera";
  else if (strstr(ua, "Firefox/") || strstr(ua, "FxiOS/")) browser = "Firefox";
  else if (strstr(ua, "Chrome/") || strstr(ua, "CriOS/")) browser = "Chrome";
  else if (strstr(ua, "Safari/")) browser = "Safari";
  const char* system = nullptr;
  if (strstr(ua, "iPhone")) system = "iPhone";
  else if (strstr(ua, "iPad")) system = "iPad";
  else if (strstr(ua, "Android")) system = "Android";
  else if (strstr(ua, "Windows")) system = "Windows";
  else if (strstr(ua, "CrOS")) system = "ChromeOS";
  else if (strstr(ua, "Macintosh") || strstr(ua, "Mac OS X")) system = "Mac";
  else if (strstr(ua, "Linux")) system = "Linux";
  if (browser == nullptr) {
    snprintf(out, size, "A browser");
  } else if (system == nullptr) {
    snprintf(out, size, "%s", browser);
  } else {
    snprintf(out, size, "%s on %s", browser, system);
  }
}

// The device menu lets go of the glass (P2, and A5's timeout): after a minute
// untouched it closes, back to the screen it opened over. Device PIN and Wi-Fi
// password are read as the ring reaches them, so this is also what takes a
// credential off a cube left on the desk with the menu open.
constexpr uint32_t MENU_CLOSE_MS = 60000UL;

enum class MenuTimeout : uint8_t { None, Close };

inline MenuTimeout menuTimeoutAction(uint32_t sinceTouchMs) {
  return sinceTouchMs >= MENU_CLOSE_MS ? MenuTimeout::Close : MenuTimeout::None;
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

// The stylesheet's cache key: FNV-1a over its bytes, as eight hex digits.
// The sheet is served immutable, so its URL has to change whenever a byte of
// it does. Keyed on the firmware version alone it did not, for a build whose
// sheet changed while its version stood still - and the browser kept the old
// file for a year. A page marked dark with a sheet that had never heard of
// dark stayed light, with nothing anywhere saying why.
inline uint32_t fnv1a32(const char* data, size_t length) {
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < length; ++i) {
    hash ^= static_cast<uint8_t>(data[i]);
    hash *= 16777619UL;
  }
  return hash;
}

// Whether a face standing over a running timer survives the cube being moved.
// Every other face is an answer the timer is owed, and picking the cube up is
// the answer, so they collapse and the pause lands on the timer. The menu is
// not about the timer at all: an owner reading the address or stepping the
// brightness with the cube in their hand lost the menu to the first movement. It
// stays, and the timer pauses behind it - movement still counts nothing.
constexpr bool motionKeepsMenu(bool menuOpen) { return menuOpen; }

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

// ---------------------------------------------------------------- diagnostics
// Why the chip last started, numbered exactly as ESP-IDF's esp_reset_reason_t
// numbers it (DiagnosticLog.cpp static_asserts each value against the real
// enum). Mirrored here rather than included so the host tests can read it, and
// so the wording an owner pastes into an issue is fixed in one place.
namespace ResetCause {
constexpr uint8_t Unknown = 0;
constexpr uint8_t PowerOn = 1;
constexpr uint8_t ExternalPin = 2;
constexpr uint8_t Software = 3;
constexpr uint8_t Panic = 4;
constexpr uint8_t InterruptWatchdog = 5;
constexpr uint8_t TaskWatchdog = 6;
constexpr uint8_t OtherWatchdog = 7;
constexpr uint8_t DeepSleep = 8;
constexpr uint8_t Brownout = 9;
constexpr uint8_t Sdio = 10;
constexpr uint8_t Usb = 11;
constexpr uint8_t Jtag = 12;
constexpr uint8_t Efuse = 13;
constexpr uint8_t PowerGlitch = 14;
constexpr uint8_t CpuLockup = 15;
}  // namespace ResetCause

// Plain words for the report. "Power-on" covers the RESET button as well: on
// the S3 the button pulls the chip's enable line, which the chip cannot tell
// apart from power arriving (an assumption the bench test plan checks).
inline const char* resetCauseText(uint8_t cause) {
  switch (cause) {
    case ResetCause::PowerOn: return "power-on or RESET button";
    case ResetCause::ExternalPin: return "external reset pin";
    case ResetCause::Software: return "restarted by the firmware";
    case ResetCause::Panic: return "crash (panic)";
    case ResetCause::InterruptWatchdog: return "crash (interrupt watchdog)";
    case ResetCause::TaskWatchdog: return "crash (task watchdog)";
    case ResetCause::OtherWatchdog: return "crash (watchdog)";
    case ResetCause::DeepSleep: return "woke from sleep";
    case ResetCause::Brownout: return "supply voltage dropped (brownout)";
    case ResetCause::Sdio: return "SDIO reset";
    case ResetCause::Usb: return "USB reset";
    case ResetCause::Jtag: return "JTAG reset";
    case ResetCause::Efuse: return "eFuse error";
    case ResetCause::PowerGlitch: return "power glitch";
    case ResetCause::CpuLockup: return "crash (CPU lock-up)";
    default: return "unknown";
  }
}

// The firmware stopped itself without being asked: a fault worth a bug report.
inline bool resetCauseIsCrash(uint8_t cause) {
  return cause == ResetCause::Panic || cause == ResetCause::InterruptWatchdog ||
         cause == ResetCause::TaskWatchdog || cause == ResetCause::OtherWatchdog ||
         cause == ResetCause::CpuLockup;
}

// The supply failed under the chip. Not a firmware fault, but the log from
// before it is the only account of what the cube was doing when it happened -
// a radio transmitting on a tired cell, say - so it is kept like a crash's.
inline bool resetCauseIsPowerFault(uint8_t cause) {
  return cause == ResetCause::Brownout || cause == ResetCause::PowerGlitch;
}

inline bool resetCauseKeepsLog(uint8_t cause) {
  return resetCauseIsCrash(cause) || resetCauseIsPowerFault(cause);
}

// Whether the board answering is the one the firmware is written for. The
// installer refuses any chip but an ESP32-S3 before it writes a byte, so a
// firmware that is running at all is on an S3; what it cannot know is whose.
// The two I2C devices on Waveshare's board are the only parts the firmware can
// ask - the GC9A01 panel is driven write-only and says nothing back - so the
// verdict is read from them alone, and both silent is the one case that is
// almost certainly another board rather than a fault on this one.
enum class BoardVerdict : uint8_t { Supported, NoTouch, NoMotion, Unrecognised };

inline BoardVerdict boardVerdict(bool touchSeen, bool motionSeen) {
  if (touchSeen && motionSeen) return BoardVerdict::Supported;
  if (motionSeen) return BoardVerdict::NoTouch;
  if (touchSeen) return BoardVerdict::NoMotion;
  return BoardVerdict::Unrecognised;
}

inline const char* boardVerdictText(BoardVerdict verdict) {
  switch (verdict) {
    case BoardVerdict::Supported:
      return "matches the Waveshare ESP32-S3-Touch-LCD-1.28";
    case BoardVerdict::NoTouch:
      return "touch controller not found - a board without a touch panel, "
             "or its connection";
    case BoardVerdict::NoMotion:
      return "motion sensor not found - the sensor or its connection";
    default:
      return "not recognised - neither the touch controller nor the motion "
             "sensor answered, so this is probably not a Waveshare "
             "ESP32-S3-Touch-LCD-1.28";
  }
}

// The log ring kept in RTC memory. head is where the next byte goes and used
// how many bytes are held, so the oldest is used bytes behind head. Written
// out here because the ring survives a crash: its indexes come back from
// memory nobody initialised, and must be checked before they are trusted.
inline bool logRingValid(uint16_t capacity, uint16_t head, uint16_t used) {
  return capacity > 0 && head < capacity && used <= capacity;
}

inline void logRingAppend(char* data, uint16_t capacity, uint16_t& head,
                          uint16_t& used, const char* source, size_t length) {
  if (capacity == 0) return;
  // Only the last capacity bytes of a long write can survive it anyway.
  if (length > capacity) {
    source += length - capacity;
    length = capacity;
  }
  for (size_t i = 0; i < length; ++i) {
    data[head] = source[i];
    head = static_cast<uint16_t>((head + 1) % capacity);
  }
  const size_t total = static_cast<size_t>(used) + length;
  used = static_cast<uint16_t>(total > capacity ? capacity : total);
}

// Copies up to size bytes, oldest first, starting offset bytes into what is
// held. Returns how many were copied; zero once offset reaches the end.
inline size_t logRingRead(const char* data, uint16_t capacity, uint16_t head,
                          uint16_t used, size_t offset, char* out, size_t size) {
  if (!logRingValid(capacity, head, used) || offset >= used) return 0;
  const size_t oldest = (static_cast<size_t>(head) + capacity - used) % capacity;
  size_t copied = 0;
  while (copied < size && offset + copied < used) {
    out[copied] = data[(oldest + offset + copied) % capacity];
    ++copied;
  }
  return copied;
}

// What a report may carry of a byte read back from the ring. A brownout can
// leave RTC memory half-written, and the report is pasted into a web form, so
// anything but printable ASCII and line breaks comes out as '?'.
inline char reportSafeChar(char c) {
  if (c == '\n' || c == '\t') return c;
  return (c >= 0x20 && c < 0x7F) ? c : '?';
}

// "3d 4h", "2h 10m", "5m 12s", "40s": two units, enough to tell a crash a
// minute in from one after a week, and short enough for a table row.
inline void durationShortText(uint32_t seconds, char* out, size_t size) {
  if (size == 0) return;
  const uint32_t days = seconds / 86400UL;
  const uint32_t hours = (seconds / 3600UL) % 24UL;
  const uint32_t minutes = (seconds / 60UL) % 60UL;
  const uint32_t secs = seconds % 60UL;
  if (days > 0) {
    snprintf(out, size, "%lud %luh", static_cast<unsigned long>(days),
             static_cast<unsigned long>(hours));
  } else if (hours > 0) {
    snprintf(out, size, "%luh %lum", static_cast<unsigned long>(hours),
             static_cast<unsigned long>(minutes));
  } else if (minutes > 0) {
    snprintf(out, size, "%lum %lus", static_cast<unsigned long>(minutes),
             static_cast<unsigned long>(secs));
  } else {
    snprintf(out, size, "%lus", static_cast<unsigned long>(secs));
  }
}

// ---------------------------------------------------------------------------
// Marks
// ---------------------------------------------------------------------------
//
// Two ladders of earned marks: lifetime tracked work, drawn as crystals of the
// cubic system, and lifetime completed Pomodoros, drawn as a cairn that gains a
// stone at each step. Nothing else earns one. The art is MarkArt.h, generated
// by scripts/markart.py; the order of the names below is the order of the art.
//
// A mark is a reading of the record, not a trophy kept apart from it. Totals
// come from the same amended pass as every other figure, so a timer the owner
// excludes takes back a mark it alone carried - time that was not tracked is
// not counted, even after it has been celebrated. The one thing the record
// cannot show is history the store has trimmed away to make room, so that part
// is carried forward in a small ledger (MarkLedger) when its segment goes.

constexpr uint8_t HOUR_MARK_COUNT = 8;
constexpr uint8_t POMODORO_MARK_COUNT = 7;
constexpr uint16_t HOUR_MARK_HOURS[HOUR_MARK_COUNT] = {10,  25,  50,   100,
                                                      250, 500, 1000, 2500};
constexpr uint16_t POMODORO_MARK_COUNTS[POMODORO_MARK_COUNT] = {
    10, 50, 100, 250, 500, 1000, 2500};
// Minerals that grow as cubes, commonest first. Galena and pyrite are drawn
// in the cubic habit they are known for; spinel, garnet and diamond belong to
// the same crystal system in its other forms.
constexpr const char* HOUR_MARK_NAMES[HOUR_MARK_COUNT] = {
    "Halite", "Fluorite", "Galena",  "Pyrite",
    "Spinel", "Garnet",   "Diamond", "Gold"};
// The stone count is the name, so the cairn on the glass and the word under it
// can be checked against each other: three stones at the first mark.
constexpr const char* POMODORO_MARK_NAMES[POMODORO_MARK_COUNT] = {
    "Cairn of three", "Cairn of four",  "Cairn of five", "Cairn of six",
    "Cairn of seven", "Cairn of eight", "Cairn of nine"};

constexpr uint32_t hourMarkSeconds(uint8_t index) {
  return index < HOUR_MARK_COUNT ? static_cast<uint32_t>(HOUR_MARK_HOURS[index]) * 3600u
                                 : UINT32_MAX;
}

// How many marks of a ladder a total has reached. The ladders are ascending,
// so this is also the index of the next mark to earn.
inline uint8_t hourMarksEarned(uint64_t workSeconds) {
  uint8_t n = 0;
  while (n < HOUR_MARK_COUNT && workSeconds >= hourMarkSeconds(n)) ++n;
  return n;
}

inline uint8_t pomodoroMarksEarned(uint32_t pomodoros) {
  uint8_t n = 0;
  while (n < POMODORO_MARK_COUNT && pomodoros >= POMODORO_MARK_COUNTS[n]) ++n;
  return n;
}

// The distance to the next mark, in the ladder's own unit: seconds of work, or
// Pomodoros. Zero once the ladder is complete.
inline uint32_t secondsToNextHourMark(uint64_t workSeconds) {
  const uint8_t next = hourMarksEarned(workSeconds);
  return next >= HOUR_MARK_COUNT ? 0u
                                 : static_cast<uint32_t>(hourMarkSeconds(next) - workSeconds);
}

inline uint32_t pomodorosToNextMark(uint32_t pomodoros) {
  const uint8_t next = pomodoroMarksEarned(pomodoros);
  return next >= POMODORO_MARK_COUNT ? 0u : POMODORO_MARK_COUNTS[next] - pomodoros;
}

// A count with its thousands grouped by commas - "1,000", "2,500" - for the
// web, which has the width for them. The glass writes "1500" bare: its rows
// cannot spare the comma, and a figure there is read at a glance, not compared.
inline void groupThousands(uint64_t value, char* out, size_t size) {
  if (!out || size == 0) return;
  char digits[24];
  snprintf(digits, sizeof(digits), "%llu", static_cast<unsigned long long>(value));
  const size_t n = strlen(digits);
  size_t o = 0;
  for (size_t i = 0; i < n && o + 1 < size; ++i) {
    if (i && (n - i) % 3 == 0) {
      if (o + 2 >= size) break;
      out[o++] = ',';
    }
    out[o++] = digits[i];
  }
  out[o] = '\0';
}

// The web's distance to the next mark: markDistanceText()'s rounding - whole
// hours rounded up, minutes for the last hour - with the count grouped and the
// Pomodoros given their noun. False once the ladder is complete.
inline bool markDistanceWebText(bool hours, uint64_t workSeconds,
                                uint32_t pomodoros, char* out, size_t size) {
  if (!out || size == 0) return false;
  out[0] = '\0';
  char count[24];
  if (hours) {
    const uint64_t left = secondsToNextHourMark(workSeconds);
    if (!left) return false;
    const bool minutes = left < 3600u;
    const uint64_t n = minutes ? (left + 59u) / 60u : (left + 3599u) / 3600u;
    groupThousands(n, count, sizeof(count));
    snprintf(out, size, "%s %s to go", count,
             minutes ? (n == 1 ? "minute" : "minutes") : (n == 1 ? "hour" : "hours"));
    return true;
  }
  const uint32_t left = pomodorosToNextMark(pomodoros);
  if (!left) return false;
  groupThousands(left, count, sizeof(count));
  snprintf(out, size, "%s %s to go", count, left == 1 ? "Pomodoro" : "Pomodoros");
  return true;
}

// How far a ladder has come from its last mark towards its next, in
// thousandths: the dashboard's ring round the next mark. It measures the step
// being climbed, not the whole ladder, so the ring is never a sliver on the way
// to 2,500 hours; from nothing to the first mark the step starts at zero. A
// complete ladder is 1000.
inline uint16_t markProgressPermille(bool hours, uint64_t workSeconds,
                                     uint32_t pomodoros) {
  if (hours) {
    const uint8_t n = hourMarksEarned(workSeconds);
    if (n >= HOUR_MARK_COUNT) return 1000;
    const uint64_t from = n ? hourMarkSeconds(n - 1) : 0;
    const uint64_t to = hourMarkSeconds(n);
    return static_cast<uint16_t>((workSeconds - from) * 1000u / (to - from));
  }
  const uint8_t n = pomodoroMarksEarned(pomodoros);
  if (n >= POMODORO_MARK_COUNT) return 1000;
  const uint32_t from = n ? POMODORO_MARK_COUNTS[n - 1] : 0;
  const uint32_t to = POMODORO_MARK_COUNTS[n];
  return static_cast<uint16_t>(static_cast<uint64_t>(pomodoros - from) * 1000u /
                               (to - from));
}

// Totals and the moment each mark was crossed, folded record by record in the
// order the store holds them. A date of 0 is a mark earned by a record written
// before the clock was set, or one crossed in trimmed history before the
// ledger existed: earned, but with no day to name. Whether a mark is earned is
// read from the totals, never from its date.
struct MarkTally {
  uint64_t workSeconds = 0;
  uint32_t pomodoros = 0;
  int64_t hourAt[HOUR_MARK_COUNT] = {};
  int64_t pomodoroAt[POMODORO_MARK_COUNT] = {};

  void addWork(uint32_t seconds, int64_t endedAt) {
    const uint64_t before = workSeconds;
    workSeconds += seconds;
    for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
      const uint64_t line = hourMarkSeconds(i);
      if (before < line && workSeconds >= line) hourAt[i] = endedAt > 0 ? endedAt : 0;
    }
  }

  void addPomodoro(int64_t endedAt) {
    if (pomodoros == UINT32_MAX) return;
    ++pomodoros;
    for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i) {
      if (pomodoros == POMODORO_MARK_COUNTS[i]) pomodoroAt[i] = endedAt > 0 ? endedAt : 0;
    }
  }
};

// How many marks one record crossed, on each ladder.
struct MarksCrossed {
  uint8_t hours = 0;
  uint8_t pomodoros = 0;
  uint8_t total() const { return static_cast<uint8_t>(hours + pomodoros); }
};

// What one record adds to the marks: its duration if it is work, and a
// Pomodoro if it is a work countdown in Pomodoro mode that completed. The one
// rule, used by the scan below and by the completion screens as a record is
// written, so the line that says a mark was earned and the view that shows it
// cannot count differently. ended falls back to start plus duration, then to
// undated.
inline MarksCrossed tallyMarkRecord(MarkTally& tally, bool work,
                                    bool completedPomodoro, uint32_t duration,
                                    int64_t start, int64_t end) {
  MarksCrossed crossed;
  if (!work) return crossed;
  const uint8_t hoursBefore = hourMarksEarned(tally.workSeconds);
  const uint8_t pomodorosBefore = pomodoroMarksEarned(tally.pomodoros);
  const int64_t ended = end > 0 ? end : start > 0 ? start + duration : 0;
  if (duration > 0) tally.addWork(duration, ended);
  if (completedPomodoro) tally.addPomodoro(ended);
  crossed.hours = static_cast<uint8_t>(hourMarksEarned(tally.workSeconds) - hoursBefore);
  crossed.pomodoros =
      static_cast<uint8_t>(pomodoroMarksEarned(tally.pomodoros) - pomodorosBefore);
  return crossed;
}

// What one history line adds to the marks, read the way the dashboard reads
// it: tracked work is a work timer's amended duration; a Pomodoro is a work
// timer in Pomodoro mode that completed. Breaks carry "mode":"pomodoro" too, so
// mode alone would count every break; extensions and overtime have modes of
// their own and are never Pomodoros.
inline void tallyMarkLine(MarkTally& tally, const char* text, const FoldedRecord& record) {
  if (text == nullptr || record.kind != HistoryRecordKind::Activity) return;
  char kind[8] = {};
  if (!jsonFieldText(text, "kind", kind, sizeof(kind)) || strcmp(kind, "work") != 0) return;
  char mode[12] = {};
  char status[12] = {};
  const bool completedPomodoro =
      jsonFieldText(text, "mode", mode, sizeof(mode)) && strcmp(mode, "pomodoro") == 0 &&
      jsonFieldText(text, "status", status, sizeof(status)) &&
      strcmp(status, "completed") == 0;
  tallyMarkRecord(tally, true, completedPomodoro,
                  record.duration > 0 ? static_cast<uint32_t>(record.duration) : 0,
                  record.start, record.end);
}

// The longest run of qualifying days anywhere in the window, by the streak's
// own floor. The current streak is the run that touches today; this is the
// best one the window still holds.
inline uint16_t longestStreak(const uint32_t* daySeconds, uint16_t count,
                              uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr) return 0;
  uint16_t best = 0, run = 0;
  for (uint16_t i = 0; i < count; ++i) {
    run = daySeconds[i] >= minimum ? static_cast<uint16_t>(run + 1) : 0;
    if (run > best) best = run;
  }
  return best;
}

// What the store can no longer show: the totals and mark dates of segments it
// has trimmed, and the best streak ever reached (the streak window is 400 days
// and the store may outlive it). A marker file beside the export mark, for the
// same reasons - it belongs to the history, clear() takes it, and it costs no
// settings migration.
//
// throughSegment is the newest segment folded in. The ledger is written before
// the segment is deleted, so a power cut between the two leaves a segment that
// is both carried and still on disk; the scan skips every segment at or below
// this number, which makes the pair safe in either order of failure.
//
// partial says the store had already trimmed before this firmware began
// carrying totals forward, so the lifetime figures start at the oldest record
// the cube still holds. It is set once and never cleared except by clear().
struct MarkLedger {
  MarkTally carried;
  uint16_t bestStreak = 0;
  uint16_t throughSegment = 0;
  bool partial = false;
};

constexpr uint8_t MARK_LEDGER_VERSION = 1;
// "M1" + 5 header numbers + 15 dates, each at most 20 characters, and the check.
constexpr size_t MARK_LEDGER_TEXT_SIZE = 3 + 24 * (5 + HOUR_MARK_COUNT + POMODORO_MARK_COUNT) + 16;

// FNV-1a over the text before the check field. Not a defence against an
// adversary, only against a half-written or hand-edited file being read as a
// ledger: anything that fails it reads as no ledger at all.
inline uint32_t markLedgerCheck(const char* text, size_t length) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < length; ++i) {
    h ^= static_cast<uint8_t>(text[i]);
    h *= 16777619u;
  }
  return h;
}

inline bool markLedgerText(const MarkLedger& ledger, char* out, size_t size) {
  if (out == nullptr || size < MARK_LEDGER_TEXT_SIZE) return false;
  int n = snprintf(out, size, "M%u %llu %lu %u %u %u",
                   static_cast<unsigned>(MARK_LEDGER_VERSION),
                   static_cast<unsigned long long>(ledger.carried.workSeconds),
                   static_cast<unsigned long>(ledger.carried.pomodoros),
                   static_cast<unsigned>(ledger.bestStreak),
                   static_cast<unsigned>(ledger.throughSegment), ledger.partial ? 1u : 0u);
  for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
    n += snprintf(out + n, size - n, " %lld", static_cast<long long>(ledger.carried.hourAt[i]));
  }
  for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i) {
    n += snprintf(out + n, size - n, " %lld",
                  static_cast<long long>(ledger.carried.pomodoroAt[i]));
  }
  const uint32_t check = markLedgerCheck(out, static_cast<size_t>(n));
  n += snprintf(out + n, size - n, " #%08lx", static_cast<unsigned long>(check));
  return n > 0 && static_cast<size_t>(n) < size;
}

inline bool parseMarkLedger(const char* text, MarkLedger& out) {
  out = MarkLedger{};
  if (text == nullptr || text[0] != 'M') return false;
  const char* hash = strrchr(text, '#');
  if (hash == nullptr || hash == text || hash[-1] != ' ') return false;
  unsigned long check = 0;
  if (sscanf(hash, "#%8lx", &check) != 1) return false;
  if (markLedgerCheck(text, static_cast<size_t>(hash - 1 - text)) != check) return false;
  unsigned version = 0, best = 0, through = 0, partial = 0;
  unsigned long long work = 0;
  unsigned long pomodoros = 0;
  int used = 0;
  if (sscanf(text, "M%u %llu %lu %u %u %u%n", &version, &work, &pomodoros, &best, &through,
             &partial, &used) != 6 ||
      version != MARK_LEDGER_VERSION || best > 65535u || through > 65535u || partial > 1u) {
    return false;
  }
  MarkLedger ledger;
  ledger.carried.workSeconds = work;
  ledger.carried.pomodoros = static_cast<uint32_t>(pomodoros);
  ledger.bestStreak = static_cast<uint16_t>(best);
  ledger.throughSegment = static_cast<uint16_t>(through);
  ledger.partial = partial == 1u;
  const char* p = text + used;
  for (uint8_t i = 0; i < HOUR_MARK_COUNT + POMODORO_MARK_COUNT; ++i) {
    long long value = 0;
    int step = 0;
    if (sscanf(p, " %lld%n", &value, &step) != 1 || value < 0) return false;
    if (i < HOUR_MARK_COUNT) ledger.carried.hourAt[i] = value;
    else ledger.carried.pomodoroAt[i - HOUR_MARK_COUNT] = value;
    p += step;
  }
  if (p != hash - 1) return false;
  out = ledger;
  return true;
}

// The ledger's figures carried into a fresh tally, so a scan of the history
// the store still holds continues from where the trimmed part ended.
inline MarkTally markTallyFrom(const MarkLedger& ledger) { return ledger.carried; }

// Unpacks a mark's art (MarkArt.h) one row at a time into colour indices, for
// drawIndexedBitmap(). Each byte is one run: its length less one in the high
// nibble, its palette index in the low. Rows never share a run, so a row is
// complete when width pixels have been written; a stream that ends early, or
// a run that would cross the row's end, is damage, and the row reports false
// rather than drawing half of one.
struct MarkRunReader {
  const uint8_t* runs = nullptr;
  size_t length = 0;
  size_t at = 0;

  MarkRunReader(const uint8_t* data, size_t bytes) : runs(data), length(bytes) {}

  bool nextRow(uint8_t* out, uint16_t width) {
    if (runs == nullptr || out == nullptr) return false;
    uint16_t x = 0;
    while (x < width) {
      if (at >= length) return false;
      const uint8_t b = runs[at++];
      const uint16_t n = static_cast<uint16_t>((b >> 4) + 1);
      if (x + n > width) return false;
      memset(out + x, b & 0x0F, n);
      x = static_cast<uint16_t>(x + n);
    }
    return true;
  }

  bool finished() const { return at == length; }
};

// The palette a mark not yet earned is drawn in: the same art in four dim
// tones of the ground, picked by how light each colour is, so the next mark
// shows as a silhouette of itself and needs no second image. Index 0, the
// ground, stays exactly ink.
//
// Four fixed tones rather than every colour pulled towards ink: the indexed
// canvas never gives a colour slot back (DESIGN.md 10), and dimming each of the
// marks' 47 colours would spend up to 47 more. These spend four, once. Lightness
// rather than hue is what survives - which is the point of a silhouette: it is
// the form that says what is coming, not the material.
constexpr uint8_t MARK_SILHOUETTE_TONES = 4;
constexpr float MARK_SILHOUETTE_MIX[MARK_SILHOUETTE_TONES] = {0.08f, 0.13f,
                                                              0.19f, 0.26f};

constexpr uint8_t markSilhouetteTone(uint16_t colour) {
  // Rec. 601 weights on the 8-bit expansion of each channel.
  return static_cast<uint8_t>(
      ((77u * (((colour >> 11) & 0x1F) * 255u / 31u) +
        150u * (((colour >> 5) & 0x3F) * 255u / 63u) +
        29u * ((colour & 0x1F) * 255u / 31u)) >> 8) *
      MARK_SILHOUETTE_TONES / 256u);
}

constexpr uint16_t markSilhouetteColour(uint16_t colour, uint16_t ink,
                                        uint16_t light) {
  return colour == ink
             ? ink
             : mixRgb565(ink, light,
                         MARK_SILHOUETTE_MIX[markSilhouetteTone(colour)]);
}

// ---------------------------------------------------------------------------
// The four views
// ---------------------------------------------------------------------------
// Every screen that offers the face offers four views in a line: the timer or
// the clock, the face, the hour marks, the Pomodoro marks. A sideways drag
// steps along them - leftwards forward, as a page turns, rightwards back - and
// wraps at either end, so no drag is ever refused and the owner who only ever
// swipes one way still reaches every view. The ladders are two views rather
// than one because they count different things, and one view switching ladder
// on an upright drag would leave the drag nothing to browse with.
enum class GlassView : uint8_t { Main, Face, HourMarks, PomodoroMarks };
constexpr uint8_t GLASS_VIEW_COUNT = 4;

constexpr GlassView glassViewAfter(GlassView view, bool forward) {
  return static_cast<GlassView>(
      (static_cast<uint8_t>(view) + (forward ? 1 : GLASS_VIEW_COUNT - 1)) %
      GLASS_VIEW_COUNT);
}

// A double tap is the dependable way between the first two views - a drag
// across a 32 mm glass has little room to be recognised in - and from anywhere
// further along it is the way home: straight back to the timer or the clock,
// rather than a step the owner has to count.
constexpr GlassView glassViewOnDoubleTap(GlassView view) {
  return view == GlassView::Main ? GlassView::Face : GlassView::Main;
}

constexpr bool glassViewShowsMarks(GlassView view) {
  return view == GlassView::HourMarks || view == GlassView::PomodoroMarks;
}

// The remembered view (PRODUCT_GUIDELINES.md, The Face View). Each screen
// that has views opens on the one the owner left it on - kept apart for the
// running timers and for standby. Only the timer or clock and Pip are
// remembered: the Marks views are for browsing, so arriving on one leaves the
// memory as it was, and leaving a screen from one remembers the view before it.
//
// One byte, stored under its own key beside the lessons rather than in the
// settings blob: it is written at a swipe, not at a settings save, and a save
// from the web page must not be able to put back a stale view. The top two
// bits carry the record's version, so a byte of any other shape - a key never
// written, or a layout from a later firmware - reads as the defaults.
constexpr uint8_t VIEW_MEMORY_VERSION = 1;
constexpr uint8_t VIEW_MEMORY_TIMERS_FACE = 0x01;
constexpr uint8_t VIEW_MEMORY_STANDBY_FACE = 0x02;
// A new cube opens standby on Pip and the timers on the digits. A cube set up
// on firmware from before the view was remembered keeps the clock its owner
// is used to: the same courtesy the lessons pay (initialLessons()).
constexpr uint8_t viewMemoryDefault(bool setUpBefore) {
  return static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) |
                              (setUpBefore ? 0 : VIEW_MEMORY_STANDBY_FACE));
}
constexpr uint8_t viewMemoryLoaded(uint8_t stored, bool present, bool setUpBefore) {
  return present && (stored >> 6) == VIEW_MEMORY_VERSION && (stored & 0x3C) == 0
             ? stored
             : viewMemoryDefault(setUpBefore);
}
constexpr GlassView viewMemoryOpening(uint8_t memory, bool standby) {
  return (memory & (standby ? VIEW_MEMORY_STANDBY_FACE : VIEW_MEMORY_TIMERS_FACE))
             ? GlassView::Face
             : GlassView::Main;
}
// The memory once the owner has arrived on a view of a screen.
constexpr uint8_t viewMemoryAfter(uint8_t memory, bool standby, GlassView arrived) {
  return arrived == GlassView::Face
             ? static_cast<uint8_t>(memory | (standby ? VIEW_MEMORY_STANDBY_FACE
                                                      : VIEW_MEMORY_TIMERS_FACE))
         : arrived == GlassView::Main
             ? static_cast<uint8_t>(memory & ~(standby ? VIEW_MEMORY_STANDBY_FACE
                                                       : VIEW_MEMORY_TIMERS_FACE))
             : memory;
}

static_assert(glassViewAfter(GlassView::Main, true) == GlassView::Face &&
                  glassViewAfter(GlassView::PomodoroMarks, true) ==
                      GlassView::Main &&
                  glassViewAfter(GlassView::Main, false) ==
                      GlassView::PomodoroMarks &&
                  glassViewAfter(GlassView::HourMarks, false) ==
                      GlassView::Face,
              "four views in a line, wrapping at both ends");
static_assert(glassViewOnDoubleTap(GlassView::Main) == GlassView::Face &&
                  glassViewOnDoubleTap(GlassView::Face) == GlassView::Main &&
                  glassViewOnDoubleTap(GlassView::PomodoroMarks) ==
                      GlassView::Main,
              "a double tap opens the face, and from anywhere else goes home");

// ---------------------------------------------------------------------------
// Browsing a ladder
// ---------------------------------------------------------------------------
// A Marks view shows one entry at a time. The entries are the marks earned,
// oldest first, then - while the ladder has one left - the next mark to earn,
// drawn as a silhouette. The view opens on the latest mark earned, or on the
// silhouette when none is. An upright drag moves one entry: up to older, down
// to newer, which puts the next mark above the latest - higher up the ladder,
// where it is. A drag past either end does nothing; there is nothing there to
// wrap to that would not read as the ladder starting again.
constexpr uint8_t markEntries(uint8_t earned, uint8_t ladderCount) {
  return earned < ladderCount ? static_cast<uint8_t>(earned + 1) : ladderCount;
}

constexpr uint8_t markOpeningEntry(uint8_t earned) {
  return earned ? static_cast<uint8_t>(earned - 1) : 0;
}

constexpr uint8_t markEntryAfterDrag(uint8_t entry, uint8_t entries,
                                     bool towardsOlder) {
  return towardsOlder ? (entry ? static_cast<uint8_t>(entry - 1) : 0)
         : entry + 1 < entries ? static_cast<uint8_t>(entry + 1)
         : entry;
}

// Whether the entry is a mark still to earn. Its index is the ladder's index,
// so the same art draws both.
constexpr bool markEntryIsNext(uint8_t entry, uint8_t earned) {
  return entry >= earned;
}

static_assert(markEntries(0, 8) == 1 && markEntries(3, 8) == 4 &&
                  markEntries(8, 8) == 8,
              "earned marks, and the next while one is left");
static_assert(markOpeningEntry(0) == 0 && markOpeningEntry(3) == 2,
              "opens on the latest mark, or the silhouette when none");
static_assert(markEntryAfterDrag(2, 4, false) == 3 &&
                  markEntryAfterDrag(3, 4, false) == 3 &&
                  markEntryAfterDrag(0, 4, true) == 0 &&
                  markEntryAfterDrag(2, 4, true) == 1,
              "down to newer, up to older, still at either end");

// A mark is unseen until its ladder's view has been opened since it was earned.
// The count seen is kept, not the marks: a mark taken back by an amendment and
// earned again is new again, so a refresh that finds fewer earned than seen
// lowers the seen count to match (markSeenAfterRefresh) rather than letting the
// old count hide the next one.
constexpr bool markUnseen(uint8_t earned, uint8_t seen) { return earned > seen; }

constexpr uint8_t markSeenAfterRefresh(uint8_t earned, uint8_t seen) {
  return seen > earned ? earned : seen;
}

static_assert(markUnseen(3, 2) && !markUnseen(3, 3) && !markUnseen(2, 3) &&
                  markSeenAfterRefresh(2, 3) == 2 &&
                  markSeenAfterRefresh(4, 3) == 3,
              "a mark lights its dot until its view is opened");

// The silhouette's line: how far there is to go. Hours in whole hours rounded
// up, so the line never reads "0 hours" while a mark is still unearned, and in
// minutes for the last hour. Pomodoros are counted as they are: the line has no
// room for the word, and the cairn above it and /help say what is counted. The
// short forms are for larger text, where "1500 h to go" is wider than the row.
// Returns false, writing nothing useful, when there is no next mark.
inline bool markDistanceText(bool hours, uint64_t workSeconds,
                             uint32_t pomodoros, bool shortForm, char* out,
                             size_t size) {
  if (!out || size == 0) return false;
  out[0] = '\0';
  if (hours) {
    const uint64_t left = secondsToNextHourMark(workSeconds);
    if (!left) return false;
    if (left < 3600u) {
      const unsigned minutes = static_cast<unsigned>((left + 59u) / 60u);
      snprintf(out, size, shortForm ? "%u min left" : "%u minutes to go",
               minutes);
    } else {
      const unsigned long whole =
          static_cast<unsigned long>((left + 3599u) / 3600u);
      snprintf(out, size, shortForm ? "%lu h left" : "%lu hours to go", whole);
    }
    return true;
  }
  const uint32_t left = pomodorosToNextMark(pomodoros);
  if (!left) return false;
  snprintf(out, size, "%lu to go", static_cast<unsigned long>(left));
  return true;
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

// Every lesson learned: what a cube already set up before lessons were kept
// is given, so an owner of a year does not meet a beginner's line.
constexpr uint16_t allLessonsLearned() {
  uint16_t taught = 0;
  for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
    taught = static_cast<uint16_t>(taught | (LESSON_USES << (2U * i)));
  }
  return taught;
}

// The value a cube starts from when no lessons have been stored: a cube that
// is still in setup has everything to learn; one already set up has nothing.
constexpr uint16_t initialLessons(bool setupComplete) {
  return setupComplete ? allLessonsLearned() : 0;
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
// Setup's sixth step runs one real session with nothing recorded. The browser
// draws the session strip (SESSION_STRIP_STAGES frames) and highlights the
// frame the owner has reached; the cube moves that marker on from what really
// happened on the glass, so the page never claims a step the cube did not see.
//
// Each event is the frame it completes. The marker only goes forward, and an
// event further along carries it past anything skipped: resting the cube on
// its base before the finish has been shown still reaches "Rest on the base".
enum class PracticeEvent : uint8_t {
  Provisional = 0,  // a side turned down: "Starting in 3"
  Established = 1,  // the settle passed and the timer counts
  Lifted = 2,       // a counting timer picked up
  SetBack = 3,      // ... and set back on the same side
  Switched = 4,     // a timer established on a second side
  Finished = 5,     // a finish seen: a timer ended, or the preview shown
  BreakSide = 6,    // the break selector
  EndAsked = 7,     // "End this session?"
  Summary = 8,      // the session added up
};

// The marker after the last frame: practice is over.
constexpr uint8_t PRACTICE_DONE = 9;

constexpr uint8_t practiceStageAfter(uint8_t stage, PracticeEvent event) {
  return static_cast<uint8_t>(event) + 1 > stage
             ? static_cast<uint8_t>(static_cast<uint8_t>(event) + 1)
             : stage;
}

// The step's page keeps practice alive by asking for the stage every second
// and a half. A minute without a request ends it: long enough for a phone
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

// ---------------------------------------------------------------------------
// A QR code for the help page
// ---------------------------------------------------------------------------
// About shows a code a phone can open: the installer site's help, for an owner
// whose cube cannot be reached any other way - no network, and so no web app
// to read Help in. The address is fixed, so the code could have been drawn
// once and kept as art; it is encoded here instead, on the device and in the
// host test, so an address that changes takes its code with it and the test
// can read the result back against a reference.
//
// Deliberately small: byte mode, error correction level L, versions 1 to 5 -
// one Reed-Solomon block each, no version information - which holds 106 bytes.
// The glass is emissive and the code is read from a hand's width away, so the
// lowest level of correction buys the largest modules: the help address is
// version 3, 29 modules, four pixels each.
constexpr uint8_t QR_VERSION_MAX = 5;
constexpr uint8_t QR_SIZE_MAX = 17 + 4 * QR_VERSION_MAX;
constexpr uint8_t QR_ROW_BYTES = (QR_SIZE_MAX + 7) / 8;
// Data and error-correction codewords at level L, versions 1 to 5.
constexpr uint8_t QR_DATA_CODEWORDS[QR_VERSION_MAX + 1] = {0, 19, 34, 55, 80, 108};
constexpr uint8_t QR_EC_CODEWORDS[QR_VERSION_MAX + 1] = {0, 7, 10, 15, 20, 26};

struct QrCode {
  uint8_t version = 0;  // 0: the text does not fit version 5
  uint8_t size = 0;
  uint8_t mask = 0;
  uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES] = {};
  bool module(uint8_t x, uint8_t y) const {
    return x < size && y < size && ((dark[y][x >> 3] >> (x & 7)) & 1);
  }
};

// The largest text versions 1 to 5 hold in byte mode: the data codewords
// less four bits of mode and eight of length, at most.
constexpr size_t qrCapacityBytes(uint8_t version) {
  return version >= 1 && version <= QR_VERSION_MAX
             ? static_cast<size_t>(QR_DATA_CODEWORDS[version]) - 2
             : 0;
}

namespace qr_detail {

inline void put(uint8_t grid[QR_SIZE_MAX][QR_ROW_BYTES], int x, int y, bool on) {
  if (on) grid[y][x >> 3] |= static_cast<uint8_t>(1u << (x & 7));
  else grid[y][x >> 3] &= static_cast<uint8_t>(~(1u << (x & 7)));
}
inline bool get(const uint8_t grid[QR_SIZE_MAX][QR_ROW_BYTES], int x, int y) {
  return (grid[y][x >> 3] >> (x & 7)) & 1;
}

// GF(2^8) under the QR polynomial x^8 + x^4 + x^3 + x^2 + 1.
inline uint8_t gfMultiply(uint8_t x, uint8_t y) {
  unsigned z = 0;
  for (int i = 7; i >= 0; --i) {
    z = (z << 1) ^ ((z >> 7) * 0x11Du);
    z ^= ((y >> i) & 1u) * x;
  }
  return static_cast<uint8_t>(z);
}

// A module of the code itself, drawn into both grids: `dark` for its colour,
// `fixed` so the data and the mask leave it alone.
struct Painter {
  uint8_t (*dark)[QR_ROW_BYTES];
  uint8_t (*fixed)[QR_ROW_BYTES];
  int size;
  void set(int x, int y, bool on) const {
    put(dark, x, y, on);
    put(fixed, x, y, true);
  }
};

// The 15 format bits for level L (01) and a mask, with their BCH check.
inline uint16_t formatBits(uint8_t mask) {
  const unsigned data = (1u << 3) | mask;
  unsigned rem = data;
  for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
  return static_cast<uint16_t>(((data << 10) | (rem & 0x3FFu)) ^ 0x5412u);
}

inline void drawFormat(const Painter& p, uint8_t mask) {
  const uint16_t bits = formatBits(mask);
  auto bit = [bits](int i) { return ((bits >> i) & 1u) != 0; };
  for (int i = 0; i <= 5; ++i) p.set(8, i, bit(i));
  p.set(8, 7, bit(6));
  p.set(8, 8, bit(7));
  p.set(7, 8, bit(8));
  for (int i = 9; i < 15; ++i) p.set(14 - i, 8, bit(i));
  for (int i = 0; i < 8; ++i) p.set(p.size - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; ++i) p.set(8, p.size - 15 + i, bit(i));
  p.set(8, p.size - 8, true);  // the dark module
}

inline bool maskHits(uint8_t mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

inline void applyMask(uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES],
                      const uint8_t fixed[QR_SIZE_MAX][QR_ROW_BYTES], int size,
                      uint8_t mask) {
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      if (!get(fixed, x, y) && maskHits(mask, x, y)) {
        put(dark, x, y, !get(dark, x, y));
      }
    }
  }
}

// The standard's four penalties: runs of five or more, 2x2 blocks, the
// finder-like 1:1:3:1:1 with four light modules beside it, and imbalance.
inline long penalty(const uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES], int size) {
  long score = 0;
  for (int pass = 0; pass < 2; ++pass) {
    for (int a = 0; a < size; ++a) {
      int run = 1;
      for (int b = 1; b <= size; ++b) {
        const bool here = b < size && (pass ? get(dark, a, b) : get(dark, b, a)) ==
                                          (pass ? get(dark, a, b - 1) : get(dark, b - 1, a));
        if (here) {
          ++run;
        } else {
          if (run >= 5) score += 3 + (run - 5);
          run = 1;
        }
      }
      for (int b = 0; b + 11 <= size; ++b) {
        static const bool shapeA[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
        static const bool shapeB[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};
        bool matchA = true, matchB = true;
        for (int k = 0; k < 11; ++k) {
          const bool m = pass ? get(dark, a, b + k) : get(dark, b + k, a);
          matchA = matchA && m == shapeA[k];
          matchB = matchB && m == shapeB[k];
        }
        if (matchA) score += 40;
        if (matchB) score += 40;
      }
    }
  }
  long darkCount = 0;
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const bool m = get(dark, x, y);
      darkCount += m;
      if (x + 1 < size && y + 1 < size && m == get(dark, x + 1, y) &&
          m == get(dark, x, y + 1) && m == get(dark, x + 1, y + 1)) {
        score += 3;
      }
    }
  }
  const long total = static_cast<long>(size) * size;
  // Ten for every whole five per cent the dark modules stray from half.
  long deviation = darkCount * 20 - total * 10;
  if (deviation < 0) deviation = -deviation;
  const long steps = (deviation + total - 1) / total - 1;
  if (steps > 0) score += steps * 10;
  return score;
}

}  // namespace qr_detail

// The smallest version that holds `text`, with the mask the penalties choose -
// or `forcedMask` (0 to 7), which the host test uses to compare all eight.
//
// `minVersion` lifts a short text to a larger version, which costs nothing but
// padding. The glass draws one size of code, version 3, so the web app's
// address - a version 2 text at its longest - is padded up to it rather than
// given a second geometry to keep inside the circle.
inline QrCode qrEncode(const char* text, int forcedMask = -1,
                       uint8_t minVersion = 1) {
  using namespace qr_detail;
  QrCode code;
  const size_t length = strlen(text);
  uint8_t version = minVersion < 1 ? 1 : minVersion;
  while (version <= QR_VERSION_MAX && length > qrCapacityBytes(version)) ++version;
  if (version > QR_VERSION_MAX) return code;
  const int size = 17 + 4 * version;
  const int dataCount = QR_DATA_CODEWORDS[version];
  const int ecCount = QR_EC_CODEWORDS[version];

  // The bit stream: byte mode, an 8-bit length, the text, a terminator of up
  // to four zero bits, zeros to the byte, then the alternating pad bytes.
  uint8_t codewords[QR_DATA_CODEWORDS[QR_VERSION_MAX] + QR_EC_CODEWORDS[QR_VERSION_MAX]] = {};
  int bitLength = 0;
  auto append = [&codewords, &bitLength](unsigned value, int count) {
    for (int i = count - 1; i >= 0; --i, ++bitLength) {
      if ((value >> i) & 1u) {
        codewords[bitLength >> 3] |= static_cast<uint8_t>(0x80u >> (bitLength & 7));
      }
    }
  };
  append(0x4, 4);
  append(static_cast<unsigned>(length), 8);
  for (size_t i = 0; i < length; ++i) append(static_cast<uint8_t>(text[i]), 8);
  const int capacityBits = dataCount * 8;
  append(0, capacityBits - bitLength < 4 ? capacityBits - bitLength : 4);
  append(0, (8 - bitLength % 8) % 8);
  for (uint8_t pad = 0xEC; bitLength < capacityBits; pad ^= 0xEC ^ 0x11) append(pad, 8);

  // Reed-Solomon over the one block.
  uint8_t divisor[QR_EC_CODEWORDS[QR_VERSION_MAX]] = {};
  divisor[ecCount - 1] = 1;
  uint8_t root = 1;
  for (int i = 0; i < ecCount; ++i) {
    for (int j = 0; j < ecCount; ++j) {
      divisor[j] = gfMultiply(divisor[j], root);
      if (j + 1 < ecCount) divisor[j] ^= divisor[j + 1];
    }
    root = gfMultiply(root, 0x02);
  }
  uint8_t* ec = codewords + dataCount;
  for (int i = 0; i < dataCount; ++i) {
    const uint8_t factor = codewords[i] ^ ec[0];
    for (int j = 0; j + 1 < ecCount; ++j) ec[j] = ec[j + 1];
    ec[ecCount - 1] = 0;
    for (int j = 0; j < ecCount; ++j) ec[j] ^= gfMultiply(divisor[j], factor);
  }

  // The fixed patterns: timing, three finders, one alignment pattern from
  // version 2, and the format area, reserved here and written per mask.
  uint8_t fixed[QR_SIZE_MAX][QR_ROW_BYTES] = {};
  const Painter paint{code.dark, fixed, size};
  for (int i = 0; i < size; ++i) {
    paint.set(6, i, i % 2 == 0);
    paint.set(i, 6, i % 2 == 0);
  }
  const int finders[3][2] = {{3, 3}, {size - 4, 3}, {3, size - 4}};
  for (const auto& centre : finders) {
    for (int dy = -4; dy <= 4; ++dy) {
      for (int dx = -4; dx <= 4; ++dx) {
        const int x = centre[0] + dx, y = centre[1] + dy;
        if (x < 0 || y < 0 || x >= size || y >= size) continue;
        const int ring = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        paint.set(x, y, ring != 2 && ring != 4);
      }
    }
  }
  if (version >= 2) {
    const int at = size - 7;
    for (int dy = -2; dy <= 2; ++dy) {
      for (int dx = -2; dx <= 2; ++dx) {
        paint.set(at + dx, at + dy, (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) != 1);
      }
    }
  }
  drawFormat(paint, 0);

  // The codewords, two columns at a time from the right, up then down,
  // stepping over the vertical timing column. Remainder bits stay light.
  const int totalBits = (dataCount + ecCount) * 8;
  int next = 0;
  for (int right = size - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int vert = 0; vert < size; ++vert) {
      for (int j = 0; j < 2; ++j) {
        const int x = right - j;
        const bool upward = ((right + 1) & 2) == 0;
        const int y = upward ? size - 1 - vert : vert;
        if (!get(fixed, x, y) && next < totalBits) {
          put(code.dark, x, y, (codewords[next >> 3] >> (7 - (next & 7))) & 1);
          ++next;
        }
      }
    }
  }

  uint8_t mask = 0;
  if (forcedMask >= 0 && forcedMask <= 7) {
    mask = static_cast<uint8_t>(forcedMask);
  } else {
    long best = -1;
    for (uint8_t candidate = 0; candidate < 8; ++candidate) {
      applyMask(code.dark, fixed, size, candidate);
      drawFormat(paint, candidate);
      const long score = penalty(code.dark, size);
      if (best < 0 || score < best) {
        best = score;
        mask = candidate;
      }
      applyMask(code.dark, fixed, size, candidate);  // undone: XOR twice
    }
  }
  applyMask(code.dark, fixed, size, mask);
  drawFormat(paint, mask);
  code.version = version;
  code.size = static_cast<uint8_t>(size);
  code.mask = mask;
  return code;
}

// Device PIN's code: the web app's address, for the owner who would otherwise
// type the address off WiFi status into a phone. The bare address over http,
// exactly what the owner would type, and never the PIN: an address in a
// phone's history is harmless, a PIN in it is not. The longest IPv4 form must
// go into the one version the glass draws.
constexpr size_t WEB_APP_URL_SIZE = sizeof("http://255.255.255.255/");
static_assert(WEB_APP_URL_SIZE - 1 <= qrCapacityBytes(3),
              "the web app's address must fit the code the glass draws");
inline void webAppUrl(const char* ip, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "http://%s/", ip == nullptr ? "" : ip);
}
