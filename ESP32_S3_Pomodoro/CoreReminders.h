#pragma once

// Life-support reminders: when each is due, its pulse, and its icon's colours.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreColour.h"
#include "CoreTimer.h"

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
