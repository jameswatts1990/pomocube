#pragma once

// Side numbering, calibration and the axes the cube rests on: the shared
// language between the printed inserts and the code.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

constexpr bool calibrationComplete(uint8_t mask) {
  return (mask & 0x1FU) == 0x1FU;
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

// Calibration captures a side by itself once the cube has rested on a face
// that side could be, steady, for CALIBRATION_HOLD_MS: the owner's hands are
// on the cube, and a Capture button on a phone was the one thing pulling
// them off it five times running. The hold restarts whenever the face or the
// side asked for changes, so a cube turned mid-hold never captures the face it
// left. It holds only for a capture that would be accepted - a plausible face
// that no other side already answers to - so the cube never commits a refusal.
constexpr uint32_t CALIBRATION_HOLD_MS = 1500;

struct CalibrationHold {
  uint8_t side = 0;    // the side being held for; 0 when nothing is held
  int8_t axis = 0;     // the face resting on the desk while it is
  uint32_t since = 0;  // when that face became steady
};

// One step of the hold: the side the page asks for (0 for none), whether the
// reading is steady, the face down, whether that face would be accepted for
// the side, and now. Returns true on the step the hold completes, and clears
// the hold then, so a capture is asked for once. Rollover-safe: only
// differences of uint32_t are compared.
inline bool calibrationHoldStep(CalibrationHold& hold, uint8_t side, bool steady,
                                int8_t axis, bool acceptable, uint32_t now) {
  if (side == 0 || !steady || !acceptable) {
    hold = CalibrationHold{};
    return false;
  }
  if (hold.side != side || hold.axis != axis) {
    hold.side = side;
    hold.axis = axis;
    hold.since = now;
    return false;
  }
  if (now - hold.since < CALIBRATION_HOLD_MS) return false;
  hold = CalibrationHold{};
  return true;
}

// How far through the hold, for the ring the glass fills: 0 with nothing
// held, 1 at the moment of capture.
constexpr float calibrationHoldFill(const CalibrationHold& hold, uint32_t now) {
  return hold.side == 0 ? 0.0f
         : now - hold.since >= CALIBRATION_HOLD_MS
             ? 1.0f
             : static_cast<float>(now - hold.since) /
                   static_cast<float>(CALIBRATION_HOLD_MS);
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
//
// setDown is setDownOnSide(), not mere stillness. A cube held up to read the
// paused face is still, glass-up, on the break side, and used to be offered
// "Start a break?" in the hand.
//
// alsoOwnSide is a break's work side when it was started from the Pomodoro
// complete pill (onOwnFace() in CoreTimer.h): resting there is resting on the
// break's own face, never an offer.
constexpr bool offersSideStart(bool holdingTimer, bool setDown,
                               uint8_t restingSide, uint8_t timerSide,
                               bool restingSideEnabled, uint8_t alsoOwnSide = 0) {
  return holdingTimer && setDown && restingSide != 0 &&
         restingSide != timerSide && restingSide != alsoOwnSide &&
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

// Start session no longer starts the side under the press. The press is made
// with the cube in the hand or tipped back towards the owner, and glass-up at
// reading angle is "stable" on the base (see setDownSquare above), so the old
// hand-over opened the break selector for nearly everyone. After Start the
// glass asks for a side, and the side is taken once the cube has sat set down
// on it - square, not merely leading - for this long, timed afresh whenever the
// side it is set down on changes. Long enough to outlast the hand letting go,
// short enough that a cube already standing on its side starts without a wait
// anyone would notice ahead of the provisional count.
constexpr uint32_t SIDE_PICK_SETTLE_MS = 1500;

struct SidePick {
  uint8_t side;    // The side the cube is set down on, 0 for none.
  uint32_t since;  // millis() when it was first seen set down there.
};

constexpr SidePick sidePickStep(SidePick pick, uint8_t setDownSide, uint32_t now) {
  return setDownSide == pick.side ? pick : SidePick{setDownSide, now};
}

// Unsigned subtraction, so the wait survives the millis() rollover.
constexpr bool sidePickDue(SidePick pick, uint32_t now) {
  return pick.side != 0 && now - pick.since >= SIDE_PICK_SETTLE_MS;
}

// One bit per activity side, side 1 in bit 0. Sides outside 1-4 have none.
constexpr bool sideFlag(uint8_t mask, uint8_t side) {
  return side >= 1 && side <= 4 && ((mask >> (side - 1)) & 1U) != 0;
}
