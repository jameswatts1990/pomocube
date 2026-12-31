#pragma once

// Pip, the buddy on the face view (DESIGN.md, "The buddy").

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreTimer.h"
#include "CoreBattery.h"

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
  // Pip noticing the day (1.9, E1), under Buddy cameos and the day-cameos bit.
  TargetMet,    // a side's daily target reached: a look up at the ring, a nod
  MarkEarned,   // a mark earned away from a finish: a delighted hop
  Moved,        // handled while Pip is on the glass: the picked-up start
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
       : c == Cameo::TargetMet   ? 1300
       : c == Cameo::MarkEarned  ? 1500
       : c == Cameo::Moved       ? 600
                                 : 0;
}

constexpr uint32_t CAMEO_MAX_MS = 1500;

// Settings -> Appearance -> Buddy cameos, off. DeviceConfig::buddyFlags.
constexpr uint32_t BUDDY_NO_CAMEOS = 0x01;

// Settings -> Power -> When plugged in, Same as on battery. It shares the word
// rather than taking a schema of its own: it is the other half of how lively
// the cube is allowed to be. See powerProfileFor().
constexpr uint32_t BUDDY_SAME_ON_USB = 0x02;

// Pip's day cameos - a side's target met, a mark earned - off, under the
// Buddy cameos switch (ROADMAP_V2.md E1). Settings -> Appearance.
constexpr uint32_t BUDDY_NO_DAY_CAMEOS = 0x04;

constexpr uint32_t BUDDY_FLAGS_KNOWN =
    BUDDY_NO_CAMEOS | BUDDY_SAME_ON_USB | BUDDY_NO_DAY_CAMEOS;

static_assert(cameoMs(Cameo::Celebrating) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Yawn) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Tired) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::Proud) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::PluggedIn) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::TargetMet) <= CAMEO_MAX_MS &&
                  cameoMs(Cameo::MarkEarned) <= CAMEO_MAX_MS,
              "no cameo lasts longer than 1.5 seconds");

// The day cameos ask both switches: Buddy cameos, which covers every cameo,
// and the day-cameos bit beneath it.
constexpr bool dayCameosOn(uint32_t buddyFlags) {
  return (buddyFlags & (BUDDY_NO_CAMEOS | BUDDY_NO_DAY_CAMEOS)) == 0;
}

// A side's daily target reached: the day's work on it crossing the target on
// this pass, not standing above it, so a cube started on a day already done
// does not congratulate itself, and only on a side whose target counts. Once a
// day per side - shownToday is that bit, cleared at local midnight.
constexpr bool targetMetCameoDue(bool counted, uint16_t targetMinutes,
                                 uint32_t beforeSeconds, uint32_t nowSeconds,
                                 bool shownToday) {
  return counted && targetMinutes != 0 && !shownToday &&
         beforeSeconds < static_cast<uint32_t>(targetMinutes) * 60UL &&
         nowSeconds >= static_cast<uint32_t>(targetMinutes) * 60UL;
}

// A mark earned plays its own cameo except on a screen that already
// celebrates: Pomodoro complete, where Celebrating plays for it
// (PRODUCT_GUIDELINES.md, Cameos), and the session summary, where Proud does.
// A second cameo would stand in front of the same news twice.
constexpr bool markCameoDue(uint8_t marksCrossed, bool onCelebratingScreen) {
  return marksCrossed != 0 && !onCelebratingScreen;
}

// Pip on the glass and the cube handled: past this much of one unbroken run
// of movement, Pip starts as it does when picked up. Long enough that a knock,
// a nudge or a swipe's wobble shows nothing, short enough that a cube in the
// hand gets its reaction while still in the hand.
constexpr uint32_t MOVED_CAMEO_GRACE_MS = 800;

// And not again for this long after the last one started, however many runs
// come between. A cube held near still in the hand reads as one run after
// another as it wavers, and Pip starting at every waver would stop being a
// reaction. A lift from Pip inside the cooldown still gets the picked-up
// cameo when the grace ends, so a pause is never left without its start.
constexpr uint32_t MOVED_CAMEO_COOLDOWN_MS = 30000;

// Once a run, outside the cooldown, and only for a run that began with Pip up
// and still has Pip up - which, for a timer lifted from Pip, is Pip held
// through the turn's grace. sinceLastMs is ignored until one has played.
constexpr bool movedCameoDue(bool moving, bool pipAtRunStart, bool pipNow,
                             bool spentThisRun, uint32_t sinceRunStartMs,
                             bool playedBefore, uint32_t sinceLastMs) {
  return moving && pipAtRunStart && pipNow && !spentThisRun &&
         sinceRunStartMs >= MOVED_CAMEO_GRACE_MS &&
         (!playedBefore || sinceLastMs >= MOVED_CAMEO_COOLDOWN_MS);
}

// A timer lifted from Pip plays this cameo instead of Picked up, so it has to
// be over before the turn's grace ends and the paused face arrives under it.
static_assert(MOVED_CAMEO_GRACE_MS + cameoMs(Cameo::Moved) <= TURN_GRACE_MS,
              "the moved cameo ends inside the turn's grace");

// The moment /help draws a cameo at: the middle of it, where the pose is held
// fully rather than easing in or out.
constexpr uint32_t cameoPeakMs(Cameo c) { return cameoMs(c) / 2; }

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
    case Cameo::Moved:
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
    case Cameo::TargetMet:
      // A look up at the ring the day has just filled, then a satisfied nod
      // with a smile - quieter than a finish, which is the point.
      smileTo = 38; halfTo = 13; sagTo = 7; blush = true;
      lookY = t < 520 ? -6 : 0;
      if (t >= 560 && t < 980) {
        bob = static_cast<int16_t>(lroundf(4.0f * sinf(pi * (t - 560) / 420.0f)));
      }
      break;
    case Cameo::MarkEarned:
      // Eyes wide and a big smile, and three quick hops.
      grow = 3; smileTo = 48; halfTo = 15; sagTo = 9; blush = true;
      if (t < 1080) {
        const float u = static_cast<float>(t % 360) / 360.0f;
        bob = static_cast<int16_t>(-lroundf(4.0f * sinf(pi * u)));
      }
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

// The pose as the static shape /help draws Pip from (eyes, lids, mouth), so a
// cameo on the page is the firmware's own pose at a moment rather than a
// drawing made by eye.
inline FaceShape faceShapeOfPose(const FacePose& p) {
  FaceShape s{};
  s.eyeW = p.eyeW;
  s.eyeH = p.eyeH;
  s.lidPct = p.lidPct;
  s.lidTilt = p.lidTilt;
  s.smilePct = p.smilePct;
  s.mouthHalf = p.mouthHalf;
  s.mouthSag = p.mouthSag;
  s.blush = p.blush;
  return s;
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
