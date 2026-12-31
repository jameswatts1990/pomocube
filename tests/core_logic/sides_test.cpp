// Host tests for CoreSides.h, one of the topic headers CoreLogic.h includes.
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

void testSides() {
  assert(dominantAxis(0.95f, 0.1f, 0.0f) == 1);
  assert(dominantAxis(0.1f, -0.94f, 0.2f) == -2);
  assert(dominantAxis(0.1f, 0.2f, 0.98f) == 3);
  assert(dominantAxis(0.4f, 0.3f, 0.2f) == 0);

  assert(!calibrationComplete(0x0F));
  assert(calibrationComplete(0x1F));

  // The guided capture order starts on side 4, the pose that stands the cube
  // up facing the owner, then walks the remaining walls and ends on the base.
  assert(calibrationOrder(0) == 4);
  assert(calibrationOrder(1) == 1);
  assert(calibrationOrder(2) == 2);
  assert(calibrationOrder(3) == 3);
  assert(calibrationOrder(4) == POMO_BREAK_SIDE);

  assert(calibrationCaptured(0x00) == 0);
  assert(calibrationCaptured(0x09) == 2);
  assert(calibrationCaptured(0x1F) == POMO_SIDES);

  // The prompt is derived from the mask alone, so a reload, a redo, or a cube
  // that arrives part-calibrated all resume on the first uncaptured side in
  // order rather than restarting or skipping one.
  assert(nextCalibrationSide(0x00) == 4);
  assert(nextCalibrationSide(0x08) == 1);          // side 4 done.
  assert(nextCalibrationSide(0x09) == 2);          // sides 4 and 1 done.
  assert(nextCalibrationSide(0x0B) == 3);          // only side 3 and base left.
  assert(nextCalibrationSide(0x0F) == POMO_BREAK_SIDE);
  assert(nextCalibrationSide(0x1E) == 1);          // a gap mid-order is filled.
  assert(nextCalibrationSide(0x1F) == 0);

  // Each upright side cancels the panel's clockwise rotation, and stepping
  // once anticlockwise round the four axes must stay a bijection onto 0..3.
  assert(rotationForAxis(2) == 3);
  assert(rotationForAxis(-1) == 0);
  assert(rotationForAxis(-2) == 1);
  assert(rotationForAxis(1) == 2);
  // Side 5 faces up, where gravity gives no "up" to align to.
  assert(rotationForAxis(3) == 0);
  assert(rotationForAxis(0) == 0);

  // Screens that follow the resting face may only do so on the four walls:
  // the base and the glass leave the panel horizontal, and side 0 means the
  // cube is between faces.
  assert(sideDefinesScreenUp(1));
  assert(sideDefinesScreenUp(2));
  assert(sideDefinesScreenUp(3));
  assert(sideDefinesScreenUp(4));
  assert(!sideDefinesScreenUp(POMO_BREAK_SIDE));
  assert(!sideDefinesScreenUp(POMO_GLASS_SIDE));
  assert(!sideDefinesScreenUp(0));

  // Side numbering. With the glass facing you and the interface upright:
  // 1 left wall, 2 above the glass, 3 right wall, 4 below the glass, 5 the
  // base behind it, 6 the glass itself. The reference mounting puts the
  // board's USB-C edge on side 3.
  assert(POMO_USB_EDGE_SIDE == 3);
  assert(defaultSideAxis(1) == 1);
  assert(defaultSideAxis(2) == 2);
  assert(defaultSideAxis(3) == -1);
  assert(defaultSideAxis(4) == -2);
  assert(defaultSideAxis(POMO_BREAK_SIDE) == -3);
  assert(defaultSideAxis(POMO_GLASS_SIDE) == 0);

  // The map, the screen rotation and the numbering composed from the geometry
  // alone, so none of the three can be right only by agreeing with another.
  // This is the test that would have caught the old map: it named the walls
  // for a USB-C edge on side 4 and had Y the wrong way round, so on the real
  // board it read the glass as the base.
  //
  // Angles are clockwise from "above", looking at the glass. The board's
  // native edges (the edge the panel's rotation 0 has at its top, right,
  // bottom and left) carry the IMU axes the silkscreen prints: +X at the USB-C
  // edge, which is the native bottom, and +Y at the native left. Z leaves the
  // back of the board, towards the base.
  {
    const int wallAngle[POMO_ACTIVITY_SIDES + 1] = {0, 270, 0, 90, 180};
    // Native edge at 0 / 90 / 180 / 270 degrees -> the axis pointing out of it.
    const int8_t axisOutOfNativeEdge[4] = {-1, -2, 1, 2};
    // Native bottom (180) turned to face the USB-C wall.
    const int boardTurn = (wallAngle[POMO_USB_EDGE_SIDE] - 180 + 360) % 360;
    for (uint8_t side = 1; side <= POMO_ACTIVITY_SIDES; ++side) {
      // The native edge now facing this wall points down when it rests there;
      // the accelerometer reads +1 g along the opposite axis.
      const int nativeEdge = (wallAngle[side] - boardTurn + 720) % 360;
      const int8_t up = static_cast<int8_t>(-axisOutOfNativeEdge[nativeEdge / 90]);
      assert(defaultSideAxis(side) == up);
      // Rolling the cube to rest on this wall turns it (180 - angle) clockwise
      // as seen from the front; the board was already turned boardTurn. The
      // drawing has to turn back by the total.
      const int panelTurn = (boardTurn + 180 - wallAngle[side] + 720) % 360;
      const uint8_t upright = static_cast<uint8_t>(((360 - panelTurn) % 360) / 90);
      assert(rotationForAxis(defaultSideAxis(side)) == upright);
      assert(screenRotationForAxis(up, 0) == upright);
    }
    // Resting on the base puts the back of the board, and so +Z, down.
    assert(defaultSideAxis(POMO_BREAK_SIDE) == -3);
    // And a cube shown screen-down must not be taken for the break side.
    assert(defaultSideAxis(POMO_BREAK_SIDE) != 3);
  }

  // The five default axes must be distinct, or two numerals would select the
  // same physical orientation.
  for (uint8_t a = 1; a <= POMO_SIDES; ++a) {
    for (uint8_t b = 1; b <= POMO_SIDES; ++b) {
      assert((a == b) == (defaultSideAxis(a) == defaultSideAxis(b)));
    }
  }

  // Sides 1-4 are the walls, so they can only ever measure a horizontal axis;
  // side 5 is the base, so it can only measure the glass normal.
  for (uint8_t side = 1; side <= POMO_ACTIVITY_SIDES; ++side) {
    assert(wallAxis(defaultSideAxis(side)));
    assert(sideAxisPlausible(side, defaultSideAxis(side)));
    assert(!sideAxisPlausible(side, 3) && !sideAxisPlausible(side, -3));
  }
  assert(glassNormalAxis(defaultSideAxis(POMO_BREAK_SIDE)));
  assert(sideAxisPlausible(POMO_BREAK_SIDE, 3));
  assert(sideAxisPlausible(POMO_BREAK_SIDE, -3));
  assert(!sideAxisPlausible(POMO_BREAK_SIDE, 1));
  assert(!sideAxisPlausible(POMO_GLASS_SIDE, -3));

  // Resting on the USB-C edge is the panel's native rotation, and each quarter
  // turn round the walls from there steps the compensation by one.
  assert(rotationForAxis(defaultSideAxis(3)) == 0);
  assert(rotationForAxis(defaultSideAxis(4)) == 1);
  assert(rotationForAxis(defaultSideAxis(1)) == 2);
  assert(rotationForAxis(defaultSideAxis(2)) == 3);
  assert(rotationForAxis(defaultSideAxis(POMO_BREAK_SIDE)) == 0);

  // The numbering is checkable by eye: the position reported back for a
  // measured axis is the position the numeral claims.
  assert(strcmp(restingFaceText(defaultSideAxis(1)), "left") == 0);
  assert(strcmp(restingFaceText(defaultSideAxis(2)), "above") == 0);
  assert(strcmp(restingFaceText(defaultSideAxis(3)), "right") == 0);
  assert(strcmp(restingFaceText(defaultSideAxis(4)), "below") == 0);
  assert(strcmp(restingFaceText(-3), "base") == 0);
  assert(strcmp(restingFaceText(3), "glass") == 0);
  // Side 5 names the two glass directions from what it measured, so a board
  // mounted glass-out the other way still calls the base the base.
  assert(strcmp(restingFaceText(3, 3), "base") == 0);
  assert(strcmp(restingFaceText(-3, 3), "glass") == 0);
  assert(strcmp(restingFaceText(0), "--") == 0);

  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    assert(axisMatchesNumbering(side, defaultSideAxis(side)));
  }
  assert(!axisMatchesNumbering(2, defaultSideAxis(4)));
  assert(!axisMatchesNumbering(4, defaultSideAxis(2)));
  // Only the mounting decides the sign of the glass normal, so either
  // direction is an acceptable answer for the base.
  assert(axisMatchesNumbering(POMO_BREAK_SIDE, -3));
  assert(!axisMatchesNumbering(POMO_BREAK_SIDE, 1));

  assert(strcmp(sideDescription(1), "the wall on your left") == 0);
  assert(strcmp(sideDescription(POMO_BREAK_SIDE), "the base behind the glass") == 0);
  assert(strcmp(sideDescription(POMO_GLASS_SIDE), "the glass itself") == 0);

  // Which way up the picture sits is measured, not looked up: the same axis
  // must give the same turn whether or not a side has been calibrated onto that
  // face. Following the matched side instead is why a cube resting on an
  // untaught face - or simply still in a hand, where no side matches at all -
  // never turned, and sat the wrong way up until it was next picked up.
  for (uint8_t current = 0; current < 4; ++current) {
    assert(screenRotationForAxis(2, current) == rotationForAxis(2));
    assert(screenRotationForAxis(-1, current) == rotationForAxis(-1));
    assert(screenRotationForAxis(1, current) == rotationForAxis(1));
    assert(screenRotationForAxis(-2, current) == rotationForAxis(-2));
    // Flat on the base, flat on the glass, and a reading too weak to call: no
    // turn is more upright than another, so the frame keeps the one it has
    // rather than snapping to rotationForAxis()'s fallback of zero.
    assert(screenRotationForAxis(3, current) == current);
    assert(screenRotationForAxis(-3, current) == current);
    assert(screenRotationForAxis(0, current) == current);
  }

  // The measured map and the stored map must agree on every wall: the paused
  // screens take their turn from the axis while the hand-overs take theirs from
  // sideRotation[], so a disagreement would sit the same face at two different
  // angles depending on which route reached it. Checked here for the factory
  // map; ConfigStore::validate() is what holds it for a calibrated one, by
  // re-deriving every stored rotation from the axis it belongs to.
  for (uint8_t side = 1; side <= POMO_ACTIVITY_SIDES; ++side) {
    const int8_t axis = defaultSideAxis(side);
    assert(wallAxis(axis));
    assert(sideDefinesScreenUp(side));
    assert(screenRotationForAxis(axis, 0) == rotationForAxis(axis));
  }
  // The base is the exception applySideRotation()'s guard exists for: it has no
  // gravity-defined up, so a hand-over onto it leaves the turn alone rather
  // than applying the zero the side map stores.
  assert(!sideDefinesScreenUp(POMO_BREAK_SIDE));
  assert(screenRotationForAxis(defaultSideAxis(POMO_BREAK_SIDE), 2) == 2);

  // -------------------------------------------------------------------------
  // The away window the hand-over prompt names
  // -------------------------------------------------------------------------
  // The prompt used to assert "five minutes" while the window it reported came
  // from resumeWindowSeconds, which the owner can set anywhere from 30 s to
  // 30 min. Both ends of that range, and the default, have to read correctly,
  // and the widest form is the one check_layout.py measures.
  {
    char text[STAT_TEXT_SIZE];
    awayWindowShortText(30, text, sizeof(text));
    assert(strcmp(text, "30 sec") == 0);
    awayWindowShortText(59, text, sizeof(text));
    assert(strcmp(text, "59 sec") == 0);
    awayWindowShortText(60, text, sizeof(text));
    assert(strcmp(text, "1 min") == 0);
    awayWindowShortText(300, text, sizeof(text));  // the shipped default
    assert(strcmp(text, "5 min") == 0);
    awayWindowShortText(1800, text, sizeof(text));
    assert(strcmp(text, "30 min") == 0);
    // A remainder rounds down rather than reading as seconds.
    awayWindowShortText(270, text, sizeof(text));
    assert(strcmp(text, "4 min") == 0);
    awayWindowShortText(119, text, sizeof(text));
    assert(strcmp(text, "1 min") == 0);
  }
  // Larger text's calibration wording names the same face, without "the wall".
  assert(strcmp(sideDescriptionShort(4), "below the glass") == 0);
  assert(strcmp(sideDescriptionShort(POMO_BREAK_SIDE), "behind the glass") == 0);
  assert(strcmp(sideDescriptionShort(POMO_GLASS_SIDE),
                sideDescription(POMO_GLASS_SIDE)) == 0);

  // Setup's example personas: five of them, four named sides each, every name
  // short enough for the activity name field and none of them the break. Each
  // mixes the two kinds, and the mask names no side past the fourth.
  assert(SIDE_PERSONA_COUNT == 5);
  for (uint8_t p = 0; p < SIDE_PERSONA_COUNT; ++p) {
    assert(SIDE_PERSONAS[p].name && SIDE_PERSONAS[p].name[0]);
    assert((SIDE_PERSONAS[p].pomodoroMask & ~0x0F) == 0);
    assert(SIDE_PERSONAS[p].pomodoroMask != 0 && SIDE_PERSONAS[p].pomodoroMask != 0x0F);
    assert(!personaSideIsPomodoro(SIDE_PERSONAS[p], POMO_ACTIVITY_SIDES));
    for (uint8_t i = 0; i < POMO_ACTIVITY_SIDES; ++i) {
      const char* side = SIDE_PERSONAS[p].sides[i];
      assert(side && side[0] && strlen(side) <= 24);
      assert(strcmp(side, "Break") != 0);
      for (uint8_t j = 0; j < i; ++j) assert(strcmp(side, SIDE_PERSONAS[p].sides[j]) != 0);
    }
  }
  // The freelancer's client work counts up, to be billed; their admin is boxed in.
  assert(!personaSideIsPomodoro(SIDE_PERSONAS[1], 0) && personaSideIsPomodoro(SIDE_PERSONAS[1], 3));
  // -------------------------------------------------------------------------
  // Colour blending
  // -------------------------------------------------------------------------
  // The clamp is the whole point of the function. Red has five bits, so an
  // amount above one overshoots into green's bits and the result is a different
  // hue rather than a brighter one - which is why an out-of-range amount must
  // saturate at the endpoint instead of extrapolating past it.
  assert(mixRgb565(T_INK, T_MINT, 0.0f) == T_INK);
  assert(mixRgb565(T_INK, T_MINT, 1.0f) == T_MINT);
  assert(mixRgb565(T_INK, T_MINT, -1.0f) == T_INK);
  assert(mixRgb565(T_INK, T_MINT, 2.0f) == T_MINT);
  // Monotone per channel is what actually catches the overflow class, rather
  // than the two endpoints above catching two instances of it.
  {
    uint16_t previous = mixRgb565(T_INK, T_LIME, 0.0f);
    for (int i = 1; i <= 32; ++i) {
      const uint16_t next = mixRgb565(T_INK, T_LIME, i / 32.0f);
      assert(((next >> 11) & 0x1F) >= ((previous >> 11) & 0x1F));
      assert(((next >> 5) & 0x3F) >= ((previous >> 5) & 0x3F));
      assert((next & 0x1F) >= (previous & 0x1F));
      previous = next;
    }
  }

  // A finished screen takes a turn only from a cube that looks set down: the
  // face within about 20 degrees of level, not merely leading the other two.
  {
    // Square on a desk, on a wall and on the base, either sign.
    assert(setDownSquare(0.0f, 0.0f, 1.0f, 3));
    assert(setDownSquare(0.0f, 0.0f, -0.98f, -3));
    assert(setDownSquare(0.99f, 0.05f, 0.02f, 1));
    assert(setDownSquare(0.0f, -1.02f, 0.0f, -2));
    // The scale does not matter, only the direction: a board reading 0.9 g.
    assert(setDownSquare(0.0f, 0.1f, 0.9f, 3));
    // A desk a few degrees off level, and a board a little off square in its
    // insert: 15 degrees is still set down.
    assert(setDownSquare(0.0f, 0.2588f, 0.9659f, 3));
    // Held glass-up at reading angle. 45 degrees passes the 0.68 cone that
    // makes the base "stable", and is not set down.
    assert(dominantAxis(0.0f, 0.70f, 0.714f, 0.68f) == 3);
    assert(!setDownSquare(0.0f, 0.70f, 0.714f, 3));
    // A wrist turned 30 degrees towards a wall, still nearest that wall.
    assert(!setDownSquare(0.866f, 0.5f, 0.0f, 1));
    // 25 degrees is past the line.
    assert(!setDownSquare(0.0f, 0.4226f, 0.9063f, 3));
    // No axis, or no reading, is never set down.
    assert(!setDownSquare(0.0f, 0.0f, 1.0f, 0));
    assert(!setDownSquare(0.0f, 0.0f, 0.0f, 3));
  }

  // Calibration captures by itself after CALIBRATION_HOLD_MS on one
  // acceptable face, once, and starts the hold again on any change.
  {
    CalibrationHold hold;
    // Nothing asked for, moving, or a face that would be refused: no hold.
    assert(!calibrationHoldStep(hold, 0, true, 1, true, 1000));
    assert(hold.side == 0);
    assert(!calibrationHoldStep(hold, 4, false, 1, true, 1000));
    assert(!calibrationHoldStep(hold, 4, true, 3, false, 1000));
    assert(calibrationHoldFill(hold, 5000) == 0.0f);
    // A face held: not yet, then once at the hold, then cleared.
    assert(!calibrationHoldStep(hold, 4, true, 1, true, 1000));
    assert(calibrationHoldFill(hold, 1750) == 0.5f);
    assert(!calibrationHoldStep(hold, 4, true, 1, true, 1000 + CALIBRATION_HOLD_MS - 1));
    assert(calibrationHoldStep(hold, 4, true, 1, true, 1000 + CALIBRATION_HOLD_MS));
    assert(hold.side == 0);
    assert(!calibrationHoldStep(hold, 4, true, 1, true, 1000 + CALIBRATION_HOLD_MS + 1));
    // Turned to another face mid-hold: the hold starts again from the turn.
    hold = CalibrationHold{};
    assert(!calibrationHoldStep(hold, 1, true, 2, true, 0));
    assert(!calibrationHoldStep(hold, 1, true, -2, true, 1000));
    assert(!calibrationHoldStep(hold, 1, true, -2, true, 1000 + CALIBRATION_HOLD_MS - 1));
    assert(calibrationHoldStep(hold, 1, true, -2, true, 1000 + CALIBRATION_HOLD_MS));
    // The page moving to the next side restarts it too, even on the same face.
    hold = CalibrationHold{};
    assert(!calibrationHoldStep(hold, 1, true, 2, true, 0));
    assert(!calibrationHoldStep(hold, 2, true, 2, true, CALIBRATION_HOLD_MS));
    // A wobble clears it.
    assert(!calibrationHoldStep(hold, 2, false, 2, true, CALIBRATION_HOLD_MS + 10));
    assert(hold.side == 0);
    // Across the millis() rollover.
    hold = CalibrationHold{};
    assert(!calibrationHoldStep(hold, 5, true, 3, true, 0xFFFFFF00UL));
    assert(calibrationHoldStep(hold, 5, true, 3, true,
                               static_cast<uint32_t>(0xFFFFFF00UL + CALIBRATION_HOLD_MS)));
  }

  // Choosing a side after Start session: the side is taken only once the cube
  // has sat set down on it for SIDE_PICK_SETTLE_MS, timed afresh on any change.
  {
    SidePick pick{0, 0};
    // Tipped back for the press: nothing set down, nothing due however long.
    pick = sidePickStep(pick, 0, 1000);
    assert(!sidePickDue(pick, 900000));
    // Let go, and it lands on side 1.
    pick = sidePickStep(pick, 1, 2000);
    assert(pick.side == 1 && pick.since == 2000);
    assert(!sidePickDue(pick, 2000 + SIDE_PICK_SETTLE_MS - 1));
    // The same side again keeps its stamp.
    pick = sidePickStep(pick, 1, 2500);
    assert(pick.since == 2000);
    assert(sidePickDue(pick, 2000 + SIDE_PICK_SETTLE_MS));
    // Turned to the base before the wait was up: the wait starts again there.
    pick = sidePickStep(pick, 1, 2100);
    pick = sidePickStep(pick, 5, 3000);
    assert(pick.side == 5 && !sidePickDue(pick, 3000 + SIDE_PICK_SETTLE_MS - 1));
    assert(sidePickDue(pick, 3000 + SIDE_PICK_SETTLE_MS));
    // Picked up again: the side is dropped, and with it the wait.
    pick = sidePickStep(pick, 0, 4000);
    assert(!sidePickDue(pick, 9000));
    // Across the millis() rollover.
    pick = sidePickStep(SidePick{0, 0}, 2, 0xFFFFFF00UL);
    assert(!sidePickDue(pick, 0x00000100UL));
    assert(sidePickDue(pick, static_cast<uint32_t>(0xFFFFFF00UL + SIDE_PICK_SETTLE_MS)));
  }
}
