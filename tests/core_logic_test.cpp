#include "../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include "../ESP32_S3_Pomodoro/Theme.h"
#include "../ESP32_S3_Pomodoro/LifeArt.h"
#include "../ESP32_S3_Pomodoro/MarkArt.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

int main() {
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

  // A cube that skipped calibration on earlier firmware stored the retired
  // map; it is recognised so ConfigStore can move it, and a calibrated map -
  // including the corrected default - is not mistaken for it.
  {
    int8_t retired[POMO_SIDES] = {2, 1, -2, -1, 3};
    assert(isRetiredDefaultSideMap(retired));
    int8_t current[POMO_SIDES];
    for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
      current[side - 1] = defaultSideAxis(side);
    }
    assert(!isRetiredDefaultSideMap(current));
    retired[POMO_BREAK_SIDE - 1] = -3;  // a capture would read the base as -Z
    assert(!isRetiredDefaultSideMap(retired));
  }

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

  // Schema 6 relabels rather than remeasures: schemas up to 5 numbered the two
  // horizontal walls the other way round, so swapping the stored entries for
  // sides 2 and 4 is exactly what turned that map into the schema-6 factory
  // map - which is the retired one, so a pre-6 cube that never calibrated is
  // then recognised and moved onto the corrected map with the rest.
  const int8_t legacyDefaults[5] = {2, -1, -2, 1, 3};
  int8_t relabelled[5];
  for (uint8_t i = 0; i < 5; ++i) relabelled[i] = legacyDefaults[i];
  const int8_t above = relabelled[3];
  relabelled[3] = relabelled[1];
  relabelled[1] = above;
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    assert(relabelled[side - 1] == retiredDefaultSideAxis(side));
  }
  assert(isRetiredDefaultSideMap(relabelled));

  assert(nextConfigSchemaVersion(3) == 4);
  assert(nextConfigSchemaVersion(4) == 5);
  assert(nextConfigSchemaVersion(5) == 6);
  assert(nextConfigSchemaVersion(6) == 7);
  assert(nextConfigSchemaVersion(2) == 0);
  assert(nextConfigSchemaVersion(7) == 8);
  assert(nextConfigSchemaVersion(8) == 9);
  assert(nextConfigSchemaVersion(9) == 10);
  assert(nextConfigSchemaVersion(10) == 11);
  assert(nextConfigSchemaVersion(11) == 12);
  assert(nextConfigSchemaVersion(12) == 13);
  assert(nextConfigSchemaVersion(13) == 14);
  // The head of the chain, which is what makes an unknown schema a refusal
  // rather than an endless migration loop.
  assert(nextConfigSchemaVersion(14) == 15);
  assert(nextConfigSchemaVersion(15) == 16);
  assert(nextConfigSchemaVersion(16) == 17);
  assert(nextConfigSchemaVersion(17) == 18);
  assert(nextConfigSchemaVersion(18) == 19);
  assert(nextConfigSchemaVersion(19) == 20);
  assert(nextConfigSchemaVersion(20) == 21);
  assert(nextConfigSchemaVersion(21) == 0);

  // ---------------------------------------------------------------------
  // Circular safe area
  // ---------------------------------------------------------------------
  // Only the inscribed circle of the panel is visible. The chord must be
  // symmetric about the centre, widest there, and vanish at the rim.
  assert(safeHalfWidth(0) == 112);
  assert(safeHalfWidth(75) == 83);
  assert(safeHalfWidth(96) == 57);
  assert(safeHalfWidth(112) == 0);
  assert(safeHalfWidth(240) == 0);
  for (int16_t dy = 0; dy < 112; ++dy) {
    assert(safeHalfWidth(dy) == safeHalfWidth(static_cast<int16_t>(-dy)));
    assert(safeHalfWidth(dy) >= safeHalfWidth(static_cast<int16_t>(dy + 1)));
    // Never optimistic: the returned half-chord must actually be inside the
    // circle it describes, which is what makes it safe to lay out against.
    assert(safeHalfWidth(dy) * safeHalfWidth(dy) + dy * dy <= 112 * 112);
  }

  // Regressions for elements that are clipped by the glass today. Each is the
  // geometry the renderer passes, and each must now be rejected as too wide.
  // Completion's "START BREAK" pill: x 20..113 across rows 154..195.
  assert(safeWidthForRows(154, 42) == 166);   // so x must stay within 37..203
  assert(20 < 120 - safeWidthForRows(154, 42) / 2);
  // Boot page 3's closing line and the menu's footer, both 9 pt.
  assert(safeWidthForRows(204, 13) < 156);
  assert(safeWidthForRows(216, 13) < 110);
  // The ring encloses less than the glass, so ringed screens are stricter.
  assert(safeWidthForRows(48, 20, 100) < safeWidthForRows(48, 20, 112));

  // ---------------------------------------------------------------------
  // Panel rotation and touch
  // ---------------------------------------------------------------------
  // Every point, every rotation: mapping the canvas onto the glass and back
  // must return where it started. Applying the forward map to a touch instead
  // of its inverse is a 180-degree error that only shows on two of the four
  // resting faces, which is exactly how it survived unnoticed.
  for (uint8_t rotation = 0; rotation < 4; ++rotation) {
    for (uint16_t x = 0; x <= 239; x += 7) {
      for (uint16_t y = 0; y <= 239; y += 7) {
        const uint16_t px = canvasToPanelX(x, y, rotation);
        const uint16_t py = canvasToPanelY(x, y, rotation);
        assert(px <= 239 && py <= 239);
        assert(panelToCanvasX(px, py, rotation) == x);
        assert(panelToCanvasY(px, py, rotation) == y);
      }
    }
  }
  // Rotation 1 is a quarter turn clockwise, so the canvas origin lands top
  // right and rotations 1 and 3 are each other's inverse rather than their own.
  assert(canvasToPanelX(0, 0, 1) == 239 && canvasToPanelY(0, 0, 1) == 0);
  assert(canvasToPanelX(0, 0, 3) == 0 && canvasToPanelY(0, 0, 3) == 239);
  assert(panelToCanvasX(0, 0, 1) == 0 && panelToCanvasY(0, 0, 1) == 239);
  assert(panelToCanvasX(0, 0, 3) == 239 && panelToCanvasY(0, 0, 3) == 0);
  // Rotations 0 and 2 are their own inverse, which is why they always worked.
  for (uint16_t v = 0; v <= 239; v += 13) {
    assert(panelToCanvasX(v, v, 0) == canvasToPanelX(v, v, 0));
    assert(panelToCanvasX(v, v, 2) == canvasToPanelX(v, v, 2));
  }

  // The swing. Two buffers hold each pixel's own column and row, so sampling
  // them says exactly which source pixel every sent pixel came from.
  {
    static uint8_t srcX[240 * 240];
    static uint8_t srcY[240 * 240];
    for (int y = 0; y < 240; ++y) {
      for (int x = 0; x < 240; ++x) {
        srcX[y * 240 + x] = static_cast<uint8_t>(x);
        srcY[y * 240 + x] = static_cast<uint8_t>(y);
      }
    }
    uint8_t rowX[240];
    uint8_t rowY[240];
    // The first frame of every swing, for every pair of turns: each pixel sent
    // under the new turn lands on the glass exactly where the old turn had put
    // it, so the swing starts from the picture the eye last saw. A sign error
    // here would start the picture half a turn out on two of the four walls -
    // the rotation inverse bug again - so every pair is walked, not one.
    for (uint8_t from = 0; from < 4; ++from) {
      for (uint8_t to = 0; to < 4; ++to) {
        const SwingTurn turn = swingTurnFor(swingStartAngle(from, to));
        for (int16_t y = 0; y < 240; ++y) {
          const SwingSpan span = swingRowSpan(y);
          swingSampleRow(turn, y, span.x, span.w, srcX, rowX);
          swingSampleRow(turn, y, span.x, span.w, srcY, rowY);
          for (int16_t i = 0; i < span.w; ++i) {
            const uint16_t x = static_cast<uint16_t>(span.x + i);
            assert(canvasToPanelX(x, y, to) == canvasToPanelX(rowX[i], rowY[i], from));
            assert(canvasToPanelY(x, y, to) == canvasToPanelY(rowX[i], rowY[i], from));
          }
        }
      }
    }
    // Part of the way round, nothing new reaches the glass: every sent pixel
    // comes from the same distance out, to within the rounding, so a picture
    // that fits the circle at rest fits it at every angle of the swing.
    for (int16_t angle = -1800; angle <= 1800; angle += 75) {
      const SwingTurn turn = swingTurnFor(angle);
      for (int16_t y = 0; y < 240; y += 3) {
        const SwingSpan span = swingRowSpan(y);
        swingSampleRow(turn, y, span.x, span.w, srcX, rowX);
        swingSampleRow(turn, y, span.x, span.w, srcY, rowY);
        for (int16_t i = 0; i < span.w; ++i) {
          const double dx = span.x + i - 119.5, dy = y - 119.5;
          const double sx = rowX[i] - 119.5, sy = rowY[i] - 119.5;
          const double before = sqrt(dx * dx + dy * dy);
          const double after = sqrt(sx * sx + sy * sy);
          assert(fabs(before - after) <= 1.5 || (before > 119.0 && after > 118.0));
        }
      }
    }
    // The span covers the glass and no more than a pixel past it.
    for (int16_t y = 0; y < 240; ++y) {
      const SwingSpan span = swingRowSpan(y);
      assert(span.x >= 0 && span.x + span.w <= 240 && span.w > 0);
      // Even, so no piece the SPI library sends is odd (swingRowSpan()).
      assert(span.w % 2 == 0 && (span.w % 32) % 2 == 0);
      for (int16_t x = 0; x < 240; ++x) {
        const double dx = x - 119.5, dy = y - 119.5;
        if (dx * dx + dy * dy <= 120.0 * 120.0) {
          assert(x >= span.x && x < span.x + span.w);
        }
      }
      if (span.x > 0) {
        const double dx = span.x - 1 - 119.5, dy = y - 119.5;
        assert(dx * dx + dy * dy > 120.0 * 120.0);
      }
    }
    // The ease lands on the upright picture and never swings past it.
    int16_t last = -900;
    for (uint32_t t = 0; t <= swingDurationMs(-900); t += 7) {
      const int16_t a = swingAngleAt(-900, t, swingDurationMs(-900));
      assert(a >= last && a <= 0);
      last = a;
    }
    assert(swingAngleAt(-900, swingDurationMs(-900), swingDurationMs(-900)) == 0);
  }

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

  // A hit rectangle recorded under one rotation is not reachable by a press
  // mapped under another, which is the whole of "the button does not respond"
  // once the panel has turned under a frame that was never repainted. The
  // rectangle is the decision pill on the in-the-air screen, drawn at
  // (52, 158, 136, 40); the press is aimed at its centre on the glass.
  {
    const uint16_t hx = 52, hy = 158, hw = 136, hh = 40;
    const uint16_t cxMid = 120, cyMid = 178;  // the pill's centre on the canvas
    for (uint8_t drawn = 0; drawn < 4; ++drawn) {
      // Where that centre actually sits on the glass in the frame the owner is
      // looking at, which is the point a finger aiming at the pill presses.
      const uint16_t pressX = canvasToPanelX(cxMid, cyMid, drawn);
      const uint16_t pressY = canvasToPanelY(cxMid, cyMid, drawn);
      for (uint8_t mapped = 0; mapped < 4; ++mapped) {
        const uint16_t cx = panelToCanvasX(pressX, pressY, mapped);
        const uint16_t cy = panelToCanvasY(pressX, pressY, mapped);
        const bool inside = cx >= hx && cx < hx + hw && cy >= hy && cy < hy + hh;
        // Only when the frame on the glass and the touch map agree does the
        // centre of the pill press the pill. Every mismatch is a miss, so a
        // turn without a repaint is a dead control, not a slightly offset one.
        assert(inside == (drawn == mapped));
      }
    }
    // Named explicitly, because these are the two the owner actually hit. With
    // the decision frame drawn at rotation 0, a half turn of the cube puts the
    // press at canvas (119, 61) and a quarter turn at (178, 119) - both well
    // clear of the pill's x 52..187, y 158..197.
    assert(panelToCanvasX(120, 178, 2) == 119 && panelToCanvasY(120, 178, 2) == 61);
    assert(panelToCanvasX(120, 178, 1) == 178 && panelToCanvasY(120, 178, 1) == 119);
  }

  // ---------------------------------------------------------------------
  // Colour interchange
  // ---------------------------------------------------------------------
  // The website's tokens must encode to the constants Theme.h declares, or the
  // same side ends up a different colour on the cube and in the browser.
  assert(hex24ToRgb565(0xF3F1EB) == 0xF79D);  // paper
  assert(hex24ToRgb565(0xFBFAF6) == 0xFFDE);  // surface
  assert(hex24ToRgb565(0x141916) == 0x10C2);  // ink
  assert(hex24ToRgb565(0x6F756F) == 0x6BAD);  // muted
  assert(hex24ToRgb565(0xAEB6AF) == 0xADB5);  // muted on ink
  assert(hex24ToRgb565(0xDEDFD8) == 0xDEFB);  // hairline
  assert(hex24ToRgb565(0xE4E5DF) == 0xE73B);  // track
  assert(hex24ToRgb565(0x4F5650) == 0x4AAA);  // label
  assert(hex24ToRgb565(0xDFFF72) == 0xDFEE);  // lime
  assert(hex24ToRgb565(0xD8D0FF) == 0xDE9F);  // lilac
  assert(hex24ToRgb565(0xFF826D) == 0xFC0D);  // coral
  assert(hex24ToRgb565(0xC9EFE1) == 0xCF7C);  // mint
  assert(hex24ToRgb565(0xFFE3DF) == 0xFF1B);  // danger fill
  assert(hex24ToRgb565(0x8D281E) == 0x8943);  // danger ink

  // A colour chosen in the browser is stored as RGB565 and read back out to
  // tint the same card, so the trip has to be lossless in that direction for
  // every representable value - not just the palette.
  for (uint32_t raw = 0; raw <= 0xFFFF; ++raw) {
    const uint16_t colour = static_cast<uint16_t>(raw);
    assert(hex24ToRgb565(rgb565ToHex24(colour)) == colour);
  }
  // Full scale must stay full scale rather than landing on 0xF8F8F8.
  assert(rgb565ToHex24(0xFFFF) == 0xFFFFFF);
  assert(rgb565ToHex24(0x0000) == 0x000000);

  // ---------------------------------------------------------------------
  // The standby figures
  // ---------------------------------------------------------------------
  // Consecutive dates must differ by exactly one, including across the clock
  // changes that make a local day 23 or 25 hours long. This is the property
  // that a (now - start) / 86400 bucket does not have, and the reason the
  // streak counts civil dates instead.
  assert(civilDayNumber(2026, 3, 30) - civilDayNumber(2026, 3, 29) == 1);
  assert(civilDayNumber(2026, 10, 26) - civilDayNumber(2026, 10, 25) == 1);
  assert(civilDayNumber(2026, 1, 1) - civilDayNumber(2025, 12, 31) == 1);
  assert(civilDayNumber(2024, 3, 1) - civilDayNumber(2024, 2, 29) == 1);
  assert(civilDayNumber(2024, 2, 29) - civilDayNumber(2024, 2, 28) == 1);
  assert(civilDayNumber(2100, 3, 1) - civilDayNumber(2100, 2, 28) == 1);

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

  // The daily summary's date range (A12).
  {
    int32_t day = 0;
    assert(parseIsoDay("2026-12-28", day) && day == civilDayNumber(2026, 12, 28));
    assert(parseIsoDay("2028-02-29", day));          // a leap day
    assert(!parseIsoDay("2026-02-29", day));         // not this year
    assert(!parseIsoDay("2026-04-31", day));
    assert(!parseIsoDay("2026-13-01", day));
    assert(!parseIsoDay("2026-12-1", day));
    assert(!parseIsoDay("28/12/2026", day));
    assert(!parseIsoDay("2026-12-2x", day));
    assert(!parseIsoDay("", day) && !parseIsoDay(nullptr, day));

    DayRange range;
    assert(summaryRange(SummaryPeriod::All, 2026, 12, "", "", range));
    assert(!range.bounded() && range.contains(0) && range.contains(INT32_MAX));
    assert(summaryRange(SummaryPeriod::ThisMonth, 2026, 12, "", "", range));
    assert(range.first == civilDayNumber(2026, 12, 1));
    assert(range.last == civilDayNumber(2026, 12, 31));
    // Last month from January is December of the year before.
    assert(summaryRange(SummaryPeriod::LastMonth, 2027, 1, "", "", range));
    assert(range.first == civilDayNumber(2026, 12, 1));
    assert(range.last == civilDayNumber(2026, 12, 31));
    // And from March, a February of the right length.
    assert(summaryRange(SummaryPeriod::LastMonth, 2028, 3, "", "", range));
    assert(range.last - range.first == 28);
    assert(range.contains(civilDayNumber(2028, 2, 29)));
    assert(!range.contains(civilDayNumber(2028, 3, 1)));
    // Custom, both ends included; either end open; backwards or malformed refused.
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-03", "2026-11-03", range));
    assert(range.first == range.last && range.contains(civilDayNumber(2026, 11, 3)));
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-03", "", range));
    assert(range.last == INT32_MAX && range.bounded());
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "", "2026-11-03", range));
    assert(range.first == INT32_MIN);
    assert(!summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-04", "2026-11-03", range));
    assert(!summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-31", "", range));
  }

  // The printable week's grid (A16).
  {
    WeekGrid grid;
    grid.firstDay = civilDayNumber(2026, 12, 21);
    weekGridAdd(grid, grid.firstDay + 2, 3, "Email", 600, 0);
    weekGridAdd(grid, grid.firstDay, 1, "Writing", 1500, 1);
    weekGridAdd(grid, grid.firstDay + 2, 1, "Writing", 300, 0);
    weekGridAdd(grid, grid.firstDay + 2, 1, "Writing", 60, 0);  // a repeated day adds
    weekGridAdd(grid, grid.firstDay - 1, 1, "Writing", 999, 1); // the week before
    weekGridAdd(grid, grid.firstDay + 7, 1, "Writing", 999, 1); // the week after
    assert(grid.seriesCount == 2);
    weekGridSort(grid);
    assert(grid.series[0].side == 1 && strcmp(grid.series[0].name, "Writing") == 0);
    assert(grid.series[1].side == 3);
    assert(grid.seconds[0][0] == 1500 && grid.seconds[2][0] == 360);
    assert(grid.seconds[2][1] == 600 && grid.seconds[0][1] == 0);
    assert(grid.pomodoros[0] == 1 && grid.pomodoros[2] == 0);
    // Past eight names, a side's further names fold into its first column.
    WeekGrid full;
    full.firstDay = 0;
    const char* names[9] = {"a", "b", "c", "d", "e", "f", "g", "h", "i"};
    for (uint8_t i = 0; i < 8; ++i) weekGridAdd(full, 0, 1 + i % 4, names[i], 60, 0);
    weekGridAdd(full, 1, 2, names[8], 120, 0);
    assert(full.seriesCount == 8 && full.unplacedSeconds == 0);
    assert(full.seconds[1][1] == 120 && full.series[1].merged);
  }

  // summary.json's per-side and week figures (A05) share the streak's days.
  {
    SideWorkTally tally;
    // A Wednesday on a Monday week: two days before today are this week.
    const uint8_t weekBack = daysIntoWeek(3, WEEK_START_MONDAY);
    assert(weekBack == 2);
    tallySideWork(tally, 1, 0, weekBack, 600);   // today, side 1
    tallySideWork(tally, 1, 2, weekBack, 300);   // Monday, side 1
    tallySideWork(tally, 2, 3, weekBack, 900);   // last Sunday: not this week
    tallySideWork(tally, 5, 0, weekBack, 120);   // the break side carries none
    tallySideWork(tally, 0, 0, weekBack, 120);
    tallySideWork(tally, 3, -1, weekBack, 120);  // tomorrow: a clock set back
    assert(tally.today[0] == 600 && tally.week[0] == 900);
    assert(tally.today[1] == 0 && tally.week[1] == 0);
    assert(tally.today[2] == 0 && tally.week[2] == 0);
    const uint32_t days[5] = {600, 0, 300, 900, 50};
    assert(weekSecondsFromDays(days, 5, weekBack) == 900);
    // On a Sunday week the same Sunday opens it.
    assert(weekSecondsFromDays(days, 5, daysIntoWeek(3, WEEK_START_SUNDAY)) == 1800);
    // The first day of the week is today alone.
    assert(weekSecondsFromDays(days, 5, 0) == 600);
    assert(weekSecondsFromDays(nullptr, 5, 3) == 0);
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

  {
    char text[STAT_TEXT_SIZE];
    focusTodayText(0, text, sizeof(text));
    assert(strcmp(text, "No focus yet today") == 0);
    // Under a minute has been tracked but cannot be shown as one.
    focusTodayText(45, text, sizeof(text));
    assert(strcmp(text, "No focus yet today") == 0);
    focusTodayText(60, text, sizeof(text));
    assert(strcmp(text, "1m focused today") == 0);
    focusTodayText(45 * 60, text, sizeof(text));
    assert(strcmp(text, "45m focused today") == 0);
    // A whole number of hours drops the minutes rather than reading "2h 0m".
    focusTodayText(2 * 3600, text, sizeof(text));
    assert(strcmp(text, "2h focused today") == 0);
    focusTodayText(2 * 3600 + 15 * 60 + 59, text, sizeof(text));
    assert(strcmp(text, "2h 15m focused today") == 0);
    // The widest wording the row can be asked to carry, which is what
    // scripts/check_layout.py measures against the chord at that row.
    focusTodayText(24 * 3600 + 59 * 60, text, sizeof(text));
    assert(strcmp(text, "24h 59m focused today") == 0);
    // Larger text's shorter wording, on the same boundaries.
    focusTodayShortText(45, text, sizeof(text));
    assert(strcmp(text, "None yet today") == 0);
    focusTodayShortText(45 * 60, text, sizeof(text));
    assert(strcmp(text, "45m today") == 0);
    focusTodayShortText(2 * 3600, text, sizeof(text));
    assert(strcmp(text, "2h today") == 0);
    focusTodayShortText(24 * 3600 + 59 * 60, text, sizeof(text));
    assert(strcmp(text, "24h 59m today") == 0);

    // The Wi-Fi mark's bars: offline is none, and a level moves only once the
    // reading is past the next threshold by the hysteresis.
    {
      assert(wifiSignalBars(false, -40, 3) == 0);
      assert(wifiSignalBars(true, -55, 0) == 3);
      assert(wifiSignalBars(true, -65, 0) == 2);
      assert(wifiSignalBars(true, -80, 0) == 1);
      // No reading yet: online, so at least one arc, and never a fake three.
      assert(wifiSignalBars(true, 0, 0) == 1);
      assert(wifiSignalBars(true, 0, 2) == 2);
      // Wandering a dB or two across -60 holds the level shown.
      assert(wifiSignalBars(true, -61, 3) == 3);
      assert(wifiSignalBars(true, -63, 3) == 3);
      assert(wifiSignalBars(true, -59, 2) == 2);
      assert(wifiSignalBars(true, -57, 2) == 2);
      // Clearly past it moves.
      assert(wifiSignalBars(true, -65, 3) == 2);
      assert(wifiSignalBars(true, -55, 2) == 3);
      assert(wifiSignalBars(true, -90, 3) == 1);
      assert(wifiSignalBars(true, -50, 1) == 3);
    }

    // The day ring. Each counted side owns the quarter beside its own wall,
    // filling clockwise from the quarter's start against its own target.
    {
      const uint16_t targets[4] = {60, 120, 60, 30};
      const uint32_t none[4] = {0, 0, 0, 0};
      // Side 4 left out. Reference pose: side 2 at twelve, 3 at three, 1 at
      // nine, and side 4's quarter at six left as bare track.
      DayRing ring = dayRing(none, targets, 0x07);
      assert(ring.counted == 3 && ring.met == 0);
      assert(ring.targetMinutes == 240);
      assert(ring.start[1] == -0.125f && ring.end[1] == 0.125f);
      assert(ring.start[2] == 0.125f && ring.end[2] == 0.375f);
      assert(ring.start[0] == 0.625f && ring.end[0] == 0.875f);
      assert(ring.filled[0] == ring.start[0] && ring.filled[2] == ring.start[2]);
      assert(ring.end[3] == 0.0f && ring.filled[3] == 0.0f);

      // Half of side 2, and side 1 well past its own: the excess stays in
      // side 1's quarter and is not lent to side 2. The menu's figure is not
      // capped. Side 4's work counts for nothing while it is left out.
      const uint32_t worked[4] = {150 * 60, 60 * 60, 0, 90 * 60};
      ring = dayRing(worked, targets, 0x07);
      assert(ring.met == 1);
      assert(ring.filled[0] == ring.end[0]);
      assert(ring.filled[1] == 0.0f);
      assert(ring.countedSeconds == 210UL * 60UL);

      // Every target met: every quarter closed exactly, with no hairline of
      // track left by rounding.
      const uint16_t odd[4] = {7, 13, 29, 1};
      const uint32_t full[4] = {7 * 60, 13 * 60, 29 * 60, 60};
      ring = dayRing(full, odd, 0x0F);
      assert(ring.met == 4);
      for (uint8_t i = 0; i < 4; ++i) assert(ring.filled[i] == ring.end[i]);

      // Standing on side 1 puts side 3 above the glass: its quarter moves to
      // twelve and the rest follow it round, so each colour stays beside its
      // own wall.
      ring = dayRing(none, targets, 0x0F, 3);
      assert(ring.start[2] == -0.125f);  // side 3 at twelve
      assert(ring.start[3] == 0.125f);   // side 4 at three
      assert(ring.start[0] == 0.375f);   // side 1 at six, on the desk
      assert(ring.start[1] == 0.625f);   // side 2 at nine

      // The wall above the glass, from the panel's turn. The reference
      // mounting's turns: 1 -> 2, 2 -> 3, 3 -> 0, 4 -> 1.
      const uint8_t turns[4] = {2, 3, 0, 1};
      assert(sideAtGlassTop(turns, 1) == 2);  // standing on 4
      assert(sideAtGlassTop(turns, 3) == 4);  // standing on 2
      assert(sideAtGlassTop(turns, 2) == 3);  // standing on 1
      assert(sideAtGlassTop(turns, 0) == 1);  // standing on 3
      // An uncalibrated cube, every turn the same: the reference pose.
      const uint8_t unset[4] = {0, 0, 0, 0};
      assert(sideAtGlassTop(unset, 0) == 2);
      assert(sideAtGlassTop(unset, 1) == 2);

      // Nothing counted, or nothing to count towards: no ring at all.
      ring = dayRing(worked, targets, 0x00);
      assert(ring.counted == 0 && ring.targetMinutes == 0);

      // Counted means enabled and not switched off.
      assert(dailyTargetCounted(true, 0x00, 1));
      assert(!dailyTargetCounted(false, 0x00, 1));
      assert(!dailyTargetCounted(true, 0x04, 3));
      assert(dailyTargetCounted(true, 0x04, 4));
      assert(!dailyTargetCounted(true, 0x00, 5));

      // Shares round to nearest, so three equal targets read 33% each.
      assert(targetSharePercent(100, 300) == 33);
      assert(targetSharePercent(100, 330) == 30);
      assert(targetSharePercent(200, 300) == 67);
      assert(targetSharePercent(60, 60) == 100);
      assert(targetSharePercent(60, 0) == 0);

      char value[TODAY_TEXT_SIZE];
      char hint[TODAY_TEXT_SIZE];
      ring = dayRing(worked, targets, 0x07);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "3h 30m of 4h") == 0);
      assert(strcmp(hint, "1 of 3 targets met") == 0);
      ring = dayRing(worked, targets, 0x01);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "2h 30m of 1h") == 0);
      assert(strcmp(hint, "Target met") == 0);
      ring = dayRing(worked, targets, 0x02);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "Target not met yet") == 0);
      ring = dayRing(worked, targets, 0x00);
      todayMenuText(ring, 190 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "3h 10m today") == 0);
      assert(strcmp(hint, "No daily targets") == 0);
      // The widest the value row can be asked to carry: four full days of
      // target and almost a day of work.
      const uint16_t most[4] = {1439, 1439, 1439, 1439};
      const uint32_t long_day[4] = {86340, 0, 0, 0};
      ring = dayRing(long_day, most, 0x0F);
      todayMenuText(ring, 86340, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "23h 59m of 95h 56m") == 0);

      // A press on Today steps through the enabled sides and back to the day.
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x0F) == 1);
      assert(nextTodayPage(1, 0x0F) == 2);
      assert(nextTodayPage(4, 0x0F) == TODAY_DAY_PAGE);
      // A disabled side is passed over, and the last enabled one leads home.
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x0A) == 2);
      assert(nextTodayPage(2, 0x0A) == 4);
      assert(nextTodayPage(4, 0x0A) == TODAY_DAY_PAGE);
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x00) == TODAY_DAY_PAGE);
      // A page past the sides, however it got there, goes home.
      assert(nextTodayPage(9, 0x0F) == TODAY_DAY_PAGE);

      // One side's page: against its own target, or alone without one.
      todaySideText(80 * 60, 120, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "1h 20m of 2h") == 0);
      assert(strcmp(hint, "Target not met yet") == 0);
      todaySideText(120 * 60, 120, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "Target met") == 0);
      todaySideText(0, 45, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "0m of 45m") == 0);
      todaySideText(80 * 60, 120, false, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "1h 20m today") == 0);
      assert(strcmp(hint, "No daily target") == 0);
      todaySideText(80 * 60, 0, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "No daily target") == 0);
      // The widest a side can be asked for fits the day's own budget.
      todaySideText(86340, 1439, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "23h 59m of 23h 59m") == 0);

      // The history page's day heading: a past day is over, today is not.
      char said[40];
      ring = dayRing(worked, targets, 0x07);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "1 of 3 targets met so far") == 0);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(strcmp(said, "1 of 3 targets met") == 0);
      ring = dayRing(full, odd, 0x0F);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "all 4 targets met") == 0);
      ring = dayRing(worked, targets, 0x02);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "target not met yet") == 0);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(strcmp(said, "target not met") == 0);
      ring = dayRing(worked, targets, 0x00);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(said[0] == '\0');
    }

    // A session's strip: timers placed along the session's span.
    {
      const int64_t t0 = 1767000000;
      SessionStrip strip;
      addStripSegment(strip, t0, 540, 1);
      addStripSegment(strip, t0 + 600, 660, 1);
      addStripSegment(strip, 0, 300, 2);       // no clock: nowhere to draw it
      addStripSegment(strip, t0 + 1320, 0, 3); // nothing to draw
      assert(strip.count == 2);

      // A 46-minute session: the first timer from 0 to 540 of 2760 seconds.
      StripSpan span = stripSpan(t0, 2760, strip.segment[0]);
      assert(span.left == 0 && span.width == 195);
      span = stripSpan(t0, 2760, strip.segment[1]);
      assert(span.left == 217 && span.width == 456 - 217);
      // Clamped to the session at both ends, and nothing outside it at all.
      StripSegment early;
      early.start = t0 - 60;
      early.duration = 120;
      span = stripSpan(t0, 2760, early);
      assert(span.left == 0 && span.width == 21);
      early.start = t0 + 3000;
      span = stripSpan(t0, 2760, early);
      assert(span.width == 0);
      // A session with no span, or no clock, draws nothing.
      assert(stripSpan(t0, 0, strip.segment[0]).width == 0);
      assert(stripSpan(0, 2760, strip.segment[0]).width == 0);
      // A sliver keeps a width the stylesheet can widen to be seen.
      StripSegment sliver;
      sliver.start = t0 + 100;
      sliver.duration = 1;
      assert(stripSpan(t0, 7200, sliver).width == 1);

      // Past the cap, the shortest joined pair merges and nothing is lost
      // from either end. Eight Pomodoros and their breaks fill it; one more
      // timer merges a pair rather than dropping the newest.
      SessionStrip full;
      int64_t at = t0;
      for (uint8_t i = 0; i < SESSION_STRIP_MAX; ++i) {
        const bool work = i % 2 == 0;
        addStripSegment(full, at, work ? 1500 : 300, work ? 1 : STRIP_BREAK);
        at += work ? 1500 : 300;
      }
      assert(full.count == SESSION_STRIP_MAX);
      addStripSegment(full, at, 600, 2);
      assert(full.count == SESSION_STRIP_MAX);
      assert(full.segment[0].start == t0);
      const StripSegment& last = full.segment[SESSION_STRIP_MAX - 1];
      assert(last.start == at && last.duration == 600 && last.kind == 2);
      // The first pair (1500 + 300) is the shortest span; the work wins.
      assert(full.segment[0].duration == 1800 && full.segment[0].kind == 1);
    }

    focusStreakText(0, 0, text, sizeof(text));
    assert(strcmp(text, "No focus this week") == 0);
    // Too short to name: the week speaks instead.
    focusStreakText(1, 1, text, sizeof(text));
    assert(strcmp(text, "1 of last 7 days") == 0);
    focusStreakText(2, 2, text, sizeof(text));
    assert(strcmp(text, "2 of last 7 days") == 0);
    // A gap yesterday: no streak, but the week was good, and the row says so.
    focusStreakText(0, 6, text, sizeof(text));
    assert(strcmp(text, "6 of last 7 days") == 0);
    focusStreakText(3, 3, text, sizeof(text));
    assert(strcmp(text, "3 day streak") == 0);
    // The longest streak the window can name. Asserted against the constant
    // rather than a pinned string: the window is no longer a retention period
    // in disguise, so it can move, and the wording must survive three digits
    // in the buffer it shares with the storage warning.
    focusStreakText(STREAK_WINDOW_DAYS, 7, text, sizeof(text));
    char widest[STAT_TEXT_SIZE] = {};
    snprintf(widest, sizeof(widest), "%u day streak",
             static_cast<unsigned>(STREAK_WINDOW_DAYS));
    assert(strcmp(text, widest) == 0);
    assert(strlen(text) < STAT_TEXT_SIZE);
  }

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

  // -------------------------------------------------------------------------
  // The boot reveal
  // -------------------------------------------------------------------------
  {
    // The ordinary levels keep their order and both ends at twelve bits.
    for (uint16_t level = 1; level <= 255; ++level) {
      assert(backlightDuty(static_cast<uint8_t>(level)) >
             backlightDuty(static_cast<uint8_t>(level - 1)));
    }
    // The reveal never steps backwards, ends exactly on its target at every
    // level an owner can set, and leaves black gently: the first tenth of the
    // time lights less than a thousandth of the way.
    for (uint16_t level = 1; level <= 255; ++level) {
      const uint16_t target = backlightDuty(static_cast<uint8_t>(level));
      uint16_t previous = 0;
      for (uint32_t t = 0; t <= BOOT_REVEAL_MS; t += 7) {
        const uint16_t duty = bootRevealDuty(t, BOOT_REVEAL_MS, target);
        assert(duty >= previous && duty <= target);
        previous = duty;
      }
      assert(bootRevealDuty(BOOT_REVEAL_MS, BOOT_REVEAL_MS, target) == target);
      assert(bootRevealDuty(BOOT_REVEAL_MS / 10, BOOT_REVEAL_MS, target) * 1000U <=
             target);
    }
    // The slide: a settle never overshoots either end and never steps back,
    // in either direction and from any starting point.
    for (int16_t from = 0; from <= SLIDE_SPAN; from += 12) {
      for (int16_t to : {static_cast<int16_t>(0), SLIDE_SPAN}) {
        const uint32_t ms = slideSettleMs(from, to);
        assert(ms >= SLIDE_MIN_MS && ms <= SLIDE_SETTLE_MS);
        int16_t previous = from;
        for (uint32_t t = 0; t <= ms; ++t) {
          const int16_t at = slideSettleOffset(from, to, t, ms);
          assert(at >= 0 && at <= SLIDE_SPAN);
          assert(to >= from ? at >= previous : at <= previous);
          previous = at;
        }
        assert(slideSettleOffset(from, to, ms, ms) == to);
      }
    }
    // Following never recognises mid-drag, however far, and never times out;
    // it still gives up on drift and on a rim drag backing out.
    assert(classifySwipeFollowing(SwipeEdge::Middle, 120, 120, 230, 120) ==
           SwipeState::Watching);
    assert(classifySwipeFollowing(SwipeEdge::Middle, 120, 120, 200, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipeFollowing(SwipeEdge::Top, 120, 20, 120, 200) ==
           SwipeState::Watching);
    assert(classifySwipeFollowing(SwipeEdge::Bottom, 120, 220, 120, 239 + 70) ==
           SwipeState::Abandoned);
    // At the lift a slow drag needs the whole fingertip, and a flick half of
    // it, in both directions across the middle and inwards from either rim.
    for (int16_t sign : {static_cast<int16_t>(-1), static_cast<int16_t>(1)}) {
      const int16_t half = static_cast<int16_t>(sign * SWIPE_MIN_TRAVEL_PX / 2);
      const int16_t full = static_cast<int16_t>(sign * SWIPE_MIN_TRAVEL_PX);
      assert(swipeCommitsAtLift(SwipeEdge::Middle, 120, 120, 120 + half, 120, 50) ==
             SwipeState::Recognised);
      assert(swipeCommitsAtLift(SwipeEdge::Middle, 120, 120, 120 + half, 120, 2000) ==
             SwipeState::Abandoned);
      assert(swipeCommitsAtLift(SwipeEdge::Middle, 120, 120, 120 + full, 120, 2000) ==
             SwipeState::Recognised);
    }
    assert(swipeCommitsAtLift(SwipeEdge::Top, 120, 20, 120, 80, 2000) ==
           SwipeState::Recognised);
    assert(swipeCommitsAtLift(SwipeEdge::Bottom, 120, 220, 120, 160, 2000) ==
           SwipeState::Recognised);
    assert(swipeCommitsAtLift(SwipeEdge::Bottom, 120, 220, 120, 200, 2000) ==
           SwipeState::Abandoned);
    assert(swipeTravel(SwipeEdge::Bottom, 120, 220, 120, 160) == 60 &&
           swipeTravel(SwipeEdge::Top, 120, 20, 120, 80) == 60 &&
           swipeTravel(SwipeEdge::Middle, 120, 120, 60, 120) == -60);
    // The menu deal only ever adds segments, and always shows twelve's first.
    for (uint32_t t = 0, previous = 0; t <= MENU_DEAL_MS + 10; ++t) {
      const uint8_t dealt = menuDealtSegments(t, 12);
      assert(dealt >= 1 && dealt <= 12 && dealt >= previous);
      previous = dealt;
    }
    // The ground dip never rises above the owner's level, never steps back
    // down once it is rising, and ends exactly where it started from.
    for (uint16_t level = GROUND_DIP_MIN_LEVEL; level <= 255; ++level) {
      const uint16_t target = backlightDuty(static_cast<uint8_t>(level));
      uint16_t previous = 0;
      for (uint32_t t = 0; t <= GROUND_DIP_MS; t += 3) {
        const uint16_t duty = groundDipDuty(t, target);
        assert(duty >= previous && duty <= target);
        previous = duty;
      }
      assert(groundDipDuty(GROUND_DIP_MS, target) == target);
      // Never deeper than a third of the duty: a dip, not a blackout.
      assert(groundDipDuty(0, target) * 3U >= target);
    }
    // Paper and the accents are light; ink, ink surface and the life-support
    // grounds are dark - so only a change between those two families dips.
    assert(groundIsLight(T_PAPER) && groundIsLight(T_SURFACE));
    assert(!groundIsLight(T_INK));
    assert(groundDipWanted(T_PAPER, T_INK) && groundDipWanted(T_INK, T_PAPER));
    assert(!groundDipWanted(T_PAPER, T_SURFACE) && !groundDipWanted(T_INK, T_INK));
    // Past the end, and with no duration, it simply holds the target.
    assert(bootRevealDuty(UINT32_MAX, BOOT_REVEAL_MS, 3000) == 3000);
    assert(bootRevealDuty(0, 0, 3000) == 3000);
    // The step each pass can take stays small at the loop's slowest busy
    // cadence, so no frame of the rise is a visible jump.
    const uint16_t full = BACKLIGHT_DUTY_MAX;
    for (uint32_t t = 10; t <= BOOT_REVEAL_MS; t += 10) {
      const uint16_t step = bootRevealDuty(t, BOOT_REVEAL_MS, full) -
                            bootRevealDuty(t - 10, BOOT_REVEAL_MS, full);
      assert(step <= full / 40);
    }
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

  // -------------------------------------------------------------------------
  // The two rim swipes: the clock glance, and the end-session push
  // -------------------------------------------------------------------------
  // Recognised from the repeat contact reports rather than from the CST816S's
  // own gesture byte, which would need MotionMask written on a guess. The panel
  // has no way to show that any of this is wrong: a negated dy reveals the clock
  // on an upward flick, and a swapped pair makes the left rim behave like the top
  // edge. Both are the rotation inverse bug's shape, and both are cheap here.
  //
  // The second band raises the stakes rather than merely doubling the surface.
  // An edge the classifier failed to honour would end the owner's session on the
  // pull that was meant to reveal the clock behind it - a mistake that writes
  // history and cannot be taken back, from a gesture whose whole promise is that
  // it changes nothing. So the mirror is asserted move for move, and the crossed
  // cases are asserted on their own.
  {
    const int16_t travel = SWIPE_MIN_TRAVEL_PX;
    const SwipeEdge edges[2] = {SwipeEdge::Top, SwipeEdge::Bottom};
    // Mirror images about the centre line: 20 rows inside each rim.
    const int16_t origins[2] = {20, 219};

    // The row a finger reaches after travelling `inward` px towards the middle
    // of the glass, which is downwards from the top rim and upwards from the
    // bottom one. Every shared assertion below is written in these terms, so
    // neither gesture can quietly acquire a threshold the other does not have.
    const auto inwards = [](SwipeEdge edge, int16_t origin, int16_t inward) {
      return static_cast<int16_t>(edge == SwipeEdge::Bottom ? origin - inward
                                                            : origin + inward);
    };

    for (int i = 0; i < 2; ++i) {
      const SwipeEdge edge = edges[i];
      const int16_t oy = origins[i];

      // The gesture itself, and the sign of dy that defines it. Outwards is a
      // finger sliding off the rim it came from, never the gesture.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           200) == SwipeState::Recognised);
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, -travel),
                           200) == SwipeState::Abandoned);

      // Just short of the travel the gesture is still open, which is what keeps
      // the finger's tap withheld rather than delivered or dropped.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel - 1),
                           200) == SwipeState::Watching);
      assert(classifySwipe(edge, 120, oy, 120, oy, 0) == SwipeState::Watching);

      // A sideways drag of identical length is not a pull, and neither is a
      // diagonal one past the drift cap. One pixel inside it still is.
      assert(classifySwipe(edge, 120, oy, 120 + travel, oy, 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 + SWIPE_MAX_DRIFT_PX + 1,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 - SWIPE_MAX_DRIFT_PX - 1,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 + SWIPE_MAX_DRIFT_PX,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Recognised);
      assert(classifySwipe(edge, 120, oy, 120 - SWIPE_MAX_DRIFT_PX,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Recognised);

      // The window is closed at its edge and open a millisecond inside it, so a
      // finger that rests in the band and then slides off is not a swipe.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           SWIPE_MAX_MS) == SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           SWIPE_MAX_MS - 1) == SwipeState::Recognised);
    }

    // The bands are rows, not columns. Origin (20, 120) is on the left rim, and
    // a predicate that indexed x would accept it as "near the top".
    assert(swipeEdgeAt(120) == SwipeEdge::Middle);
    assert(classifySwipe(SwipeEdge::Top, 20, 120, 20, 120 + travel, 200) ==
           SwipeState::Abandoned);

    // Each band, its first row and its last, and the first row outside it. The
    // top band is half-open at the bottom and the bottom band at the top, which
    // is the only way 60 rows each can mirror on a 240 row panel.
    assert(topBandContains(0) && topBandContains(SWIPE_BAND_ROWS - 1));
    assert(!topBandContains(SWIPE_BAND_ROWS));
    assert(!topBandContains(239));
    assert(bottomBandContains(239) && bottomBandContains(240 - SWIPE_BAND_ROWS));
    assert(!bottomBandContains(240 - SWIPE_BAND_ROWS - 1));
    assert(!bottomBandContains(0));
    // Mirror images row for row, and the middle of the glass belongs to
    // neither, so no press can be a candidate for both gestures at once.
    for (int16_t y = 0; y < 240; ++y) {
      assert(topBandContains(y) == bottomBandContains(239 - y));
      assert(!(topBandContains(y) && bottomBandContains(y)));
      assert(swipeEdgeAt(y) == (topBandContains(y)      ? SwipeEdge::Top
                                : bottomBandContains(y) ? SwipeEdge::Bottom
                                                        : SwipeEdge::Middle));
      // The three are exhaustive over the panel and pairwise exclusive. That is
      // the property the sideways gesture rests on: a press that matched none
      // of them used to fall through to a tap, and a tap on a running timer
      // pauses it - which is exactly what a sideways drag used to do.
      assert(topBandContains(y) + bottomBandContains(y) +
                 middleBandContains(y) ==
             1);
    }
    assert(!middleBandContains(-1) && !middleBandContains(240));
    // A full-travel pull that starts on the first row outside a band is not the
    // gesture, checked through the classifier as well as through the predicate.
    assert(classifySwipe(SwipeEdge::Top, 120, SWIPE_BAND_ROWS, 120,
                         SWIPE_BAND_ROWS + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 240 - SWIPE_BAND_ROWS - 1, 120,
                         240 - SWIPE_BAND_ROWS - 1 - travel, 200) ==
           SwipeState::Abandoned);

    // The crossed cases. A classifier that took the direction from the origin
    // rather than from the edge it was handed would pass every assertion above
    // and still end a session on the pull meant to reveal the clock - so the
    // edge and the origin are made to disagree here on purpose, both ways round
    // and in both directions of travel.
    assert(classifySwipe(SwipeEdge::Bottom, 120, 20, 120, 20 - travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Top, 120, 219, 120, 219 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 20, 120, 20 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Top, 120, 219, 120, 219 - travel, 200) ==
           SwipeState::Abandoned);

    // An unarmed contact - which is what the driver reports for every press
    // outside both bands, and for a band whose gesture the current screen does
    // not offer - is never a gesture, wherever it landed and however it moved.
    for (int16_t oy = 0; oy < 240; oy += 7) {
      for (int16_t y = 0; y < 240; y += 7) {
        assert(classifySwipe(SwipeEdge::None, 120, oy, 120, y, 100) ==
               SwipeState::Abandoned);
      }
    }

    // ---------------------------------------------------------------------
    // The middle band, which is the same classifier turned ninety degrees.
    // ---------------------------------------------------------------------
    // Both directions are the gesture here, which is the one way this band
    // differs from the two rims - so each is asserted, and the vertical
    // equivalent of each is asserted to still be refused.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120, 200) ==
           SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 - travel, 120, 200) ==
           SwipeState::Recognised);
    assert(swipeWentRight(120, 120 + travel));
    assert(!swipeWentRight(120, 120 - travel));
    // A drag of identical length up or down the middle is not it. This is the
    // assertion that fails if the axes are swapped, which is the rotation
    // inverse bug's shape one call site earlier.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 - travel, 200) ==
           SwipeState::Abandoned);
    // The wander it tolerates is now the other axis, bounded by the same cap.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + SWIPE_MAX_DRIFT_PX, 200) ==
           SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + SWIPE_MAX_DRIFT_PX + 1, 200) ==
           SwipeState::Abandoned);
    // Short of the travel it is still open, so the tap stays withheld.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel - 1, 120,
                         200) == SwipeState::Watching);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120, 0) ==
           SwipeState::Watching);
    // And it closes on the same clock as the other two.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120,
                         SWIPE_MAX_MS) == SwipeState::Abandoned);
    // An origin in either rim is not the middle, whichever way it then went.
    const int16_t rimRows[2] = {20, 219};
    for (int i = 0; i < 2; ++i) {
      const int16_t oy = rimRows[i];
      assert(classifySwipe(SwipeEdge::Middle, 120, oy, 120 + travel, oy, 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(SwipeEdge::Middle, 120, oy, 120 - travel, oy, 200) ==
             SwipeState::Abandoned);
    }
    // The reverse crossing: a rim edge handed a middle origin is refused too,
    // so neither band can be made to answer for the other.
    assert(classifySwipe(SwipeEdge::Top, 120, 120, 120, 120 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 120, 120, 120 - travel, 200) ==
           SwipeState::Abandoned);

    // The marks views arm the middle band's upright axis as well. Then an
    // upright drag either way is the gesture, judged by the same travel and
    // drift, and the sideways drag is unchanged; a diagonal is still neither.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 - travel, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + SWIPE_MAX_DRIFT_PX,
                         120 + travel, 200, true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120,
                         120 + SWIPE_MAX_DRIFT_PX + 1, 120 + travel, 200,
                         true) == SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + travel, 200, true) == SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel - 1,
                         200, true) == SwipeState::Watching);
    assert(middleDragUpright(true, 120, 120, 125, 60) &&
           !middleDragUpright(false, 120, 120, 125, 60) &&
           !middleDragUpright(true, 120, 120, 60, 125));
    // A rim origin is still not the middle, on either axis.
    assert(classifySwipe(SwipeEdge::Middle, 120, 20, 120, 20 + travel, 200,
                         true) == SwipeState::Abandoned);
    // At the lift, half the travel on the axis the drag is on is enough, and
    // the wander is not doubled with it.
    assert(classifySwipeAtLift(SwipeEdge::Middle, 120, 120, 120 + 10,
                               120 - travel / 2, true) ==
           SwipeState::Recognised);
    assert(classifySwipeAtLift(SwipeEdge::Middle, 120, 120, 120,
                               120 - travel / 2, false) ==
           SwipeState::Abandoned);
    // Never Recognised on both axes from one drag: the sweep below, upright.
    for (int16_t dx = -100; dx <= 100; dx += 5) {
      for (int16_t dy = -100; dy <= 100; dy += 5) {
        const int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        const SwipeState state = classifySwipe(
            SwipeEdge::Middle, 120, 120, static_cast<int16_t>(120 + dx),
            static_cast<int16_t>(120 + dy), 200, true);
        if (state == SwipeState::Recognised) {
          assert((ax >= travel && ay <= SWIPE_MAX_DRIFT_PX) ||
                 (ay >= travel && ax <= SWIPE_MAX_DRIFT_PX));
        }
      }
    }

    // The same sweep the two rims get: only ever one of the three answers, and
    // never Recognised without the full sideways travel and a bounded wander.
    for (int16_t oy = 0; oy < 240; oy += 7) {
      for (int16_t ox = 0; ox < 240; ox += 7) {
        for (int16_t x = 0; x < 240; x += 7) {
          for (int16_t dy = -60; dy <= 60; dy += 15) {
            const SwipeState state = classifySwipe(SwipeEdge::Middle, ox, oy, x,
                                                   static_cast<int16_t>(oy + dy),
                                                   100);
            assert(state == SwipeState::Watching ||
                   state == SwipeState::Recognised ||
                   state == SwipeState::Abandoned);
            if (state == SwipeState::Recognised) {
              assert(middleBandContains(oy));
              const int16_t moved = static_cast<int16_t>(x - ox);
              assert((moved < 0 ? -moved : moved) >= SWIPE_MIN_TRAVEL_PX);
              assert((dy < 0 ? -dy : dy) <= SWIPE_MAX_DRIFT_PX);
              assert(swipeWentRight(ox, x) == (x >= ox));
            }
          }
        }
      }
    }

    // Whatever the report stream does, the classifier only ever answers one of
    // the three - and never Recognised without the full travel inwards from the
    // band the edge names.
    for (int i = 0; i < 2; ++i) {
      const SwipeEdge edge = edges[i];
      for (int16_t oy = 0; oy < 240; oy += 7) {
        for (int16_t y = 0; y < 240; y += 7) {
          for (int16_t dx = -60; dx <= 60; dx += 15) {
            const SwipeState state =
                classifySwipe(edge, 120, oy, 120 + dx, y, 100);
            assert(state == SwipeState::Watching ||
                   state == SwipeState::Recognised ||
                   state == SwipeState::Abandoned);
            if (state == SwipeState::Recognised) {
              assert(swipeEdgeAt(oy) == edge);
              assert((edge == SwipeEdge::Bottom ? oy - y : y - oy) >=
                     SWIPE_MIN_TRAVEL_PX);
              assert((dx < 0 ? -dx : dx) <= SWIPE_MAX_DRIFT_PX);
            }
          }
        }
      }
    }

    // ---------------------------------------------------------------------
    // Pip, which is all shapes and so invisible to check_layout.py.
    // ---------------------------------------------------------------------
    {
      const FaceMood moods[3] = {FaceMood::Working, FaceMood::Resting,
                                 FaceMood::Idle};
      // Every mood, and every mood with its eyes open.
      const FaceMood allMoods[FACE_MOOD_COUNT] = {
          FaceMood::Working,    FaceMood::Resting,     FaceMood::Idle,
          FaceMood::DeepFocus,  FaceMood::FinalMinute, FaceMood::LowBattery,
          FaceMood::Drowsy,     FaceMood::Asleep};
      const FaceMood awakeMoods[FACE_MOOD_COUNT - 1] = {
          FaceMood::Working,    FaceMood::Resting,     FaceMood::Idle,
          FaceMood::DeepFocus,  FaceMood::FinalMinute, FaceMood::LowBattery,
          FaceMood::Drowsy};
      // The ring is up on a timer, so the budget is T_SAFE_R_RING. Every
      // pose of six simulated hours is measured, glow and all, in every mood:
      // squash, breath and gaze peak at different moments, and the panel drops
      // what falls outside the circle without a word. Standby has no ring and
      // the plainer 112 px, but holding it to the tighter budget too keeps the
      // moods interchangeable between the two screens.
      int16_t widestEye = 0;
      for (const FaceMood mood : allMoods) {
        float worst = 0;
        for (uint32_t t = 0; t < 6UL * 3600UL * 1000UL; t += 5) {
          const FacePose p = facePoseAt(t, mood);
          const float reach = facePoseReach(p);
          if (reach > worst) worst = reach;
          if (p.eyeW > widestEye) widestEye = p.eyeW;
          // The pupil and its soft edge stay inside the eye.
          assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
          assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
        }
        assert(worst <= T_SAFE_R_RING);
      }
      // The two eyes and their glow never touch, or the pair would read as one
      // bar.
      assert(FACE_EYE_GAP > widestEye + 2 * FACE_GLOW_REACH);
      // The shaded core is inset from the shade on every side, so the crescent
      // is a crescent and not a core spilling over its own edge.
      assert(FACE_SHADE_LIFT * 2 < FACE_SHADE_INSET_H &&
             FACE_SHADE_INSET_W > 0);

      // Never still for long (PRODUCT_GUIDELINES.md, "Pip's life"): no stretch
      // without a visible change longer than 4 s while timing or 6 s idle,
      // over a simulated day. Visible means the pupils moving more than 2 px
      // from where they last visibly were, or the eyes starting to shut. The
      // breath is not counted, because a one-pixel move is not seen from
      // across a desk; the promise has to hold without it.
      // Asleep is the one mood exempt: only its breath moves, by design.
      for (const FaceMood mood : awakeMoods) {
        const uint32_t cap = faceMoodIdle(mood) ? 6000 : 4000;
        uint32_t lastChange = 0, longest = 0;
        int16_t refX = 0, refY = 0;
        bool wasShutting = true;
        for (uint32_t t = FACE_WAKE_MS; t < 24UL * 3600UL * 1000UL; t += 10) {
          const FacePose p = facePoseAt(t, mood);
          const int16_t x = static_cast<int16_t>(p.eyeDx + p.pupilDx);
          const int16_t y = static_cast<int16_t>(p.eyeDy + p.pupilDy);
          const bool shutting = p.lidPct > faceShapeFor(mood).lidPct + 30;
          if (abs(x - refX) > 2 || abs(y - refY) > 2 || (shutting && !wasShutting)) {
            if (t - lastChange > longest) longest = t - lastChange;
            lastChange = t;
            refX = x;
            refY = y;
          }
          wasShutting = shutting;
        }
        assert(longest <= cap);
        assert(longest > 1000);  // and it does hold still for a moment
      }

      // Consecutive fixations never rest in the same place, and their pupils
      // differ by at least four pixels - five and more on the glass once the
      // eyes' own share of the look is added. The stillness promise stands on
      // this.
      for (const FaceMood mood : awakeMoods) {
        for (uint32_t o = 1; o < 200000; ++o) {
          const FaceGazePoint a = faceGazePoint(o - 1, mood);
          const FaceGazePoint b = faceGazePoint(o, mood);
          assert(abs(a.x - b.x) >= 4 || abs(a.y - b.y) >= 4);
        }
      }
      // A fixation lasts one, two or three steps, and all three happen.
      {
        bool seen[4] = {false, false, false, false};
        uint32_t run = 1;
        FaceFixation previous = faceFixationAt(0);
        for (uint32_t step = 1; step < 60000; ++step) {
          const FaceFixation f = faceFixationAt(step);
          if (f.ordinal == previous.ordinal) {
            ++run;
          } else {
            assert(f.ordinal == previous.ordinal + 1);  // none skipped
            assert(f.startStep == step);
            assert(run >= 1 && run <= 3);
            seen[run] = true;
            run = 1;
          }
          previous = f;
        }
        assert(seen[1] && seen[2] && seen[3]);
      }
      // The gaze reaches its extremes and comes back to the owner, the idle
      // one less often than the timing one - that order is the difference
      // between the two moods and a swapped pair would be invisible.
      {
        uint32_t centre[3] = {0, 0, 0};
        for (int m = 0; m < 3; ++m) {
          bool left = false, right = false, up = false, down = false;
          for (uint32_t o = 0; o < 100000; ++o) {
            const FaceGazePoint g = faceGazePoint(o, moods[m]);
            if (g.x == 0 && g.y == 0) ++centre[m];
            left |= g.x == FACE_GAZE_X[0];
            right |= g.x == FACE_GAZE_X[4];
            up |= g.y == FACE_GAZE_Y[0];
            down |= g.y == FACE_GAZE_Y[2];
          }
          assert(left && right && up && down);
          // Centre only ever on even fixations, so at most half of them.
          assert(centre[m] * 2 <= 100000 && centre[m] * 10 > 100000);
        }
        assert(centre[2] < centre[0]);
      }

      // The blink schedule, swept rather than sampled: every gap over four
      // hours of slots, from the schedule itself.
      for (const FaceMood mood : awakeMoods) {
        const FaceMotion m = faceMotionFor(mood);
        const uint32_t slotMs = static_cast<uint32_t>(m.blinkFloorMs) + m.blinkJitterMs;
        uint32_t shortest = UINT32_MAX, longest = 0;
        uint64_t sum = 0;
        uint32_t gaps = 0;
        for (uint32_t slot = 1; slot < 4UL * 3600UL * 1000UL / slotMs; ++slot) {
          const uint32_t start = faceBlinkStartMs(slot, mood);
          const uint32_t gap = start - faceBlinkStartMs(slot - 1, mood);
          assert(gap >= m.blinkFloorMs && gap >= 2500);
          if (gap < shortest) shortest = gap;
          if (gap > longest) longest = gap;
          sum += gap;
          ++gaps;
          // The blink is shut in the middle of itself and open either side.
          assert(faceBlinkAmount(start + m.blinkMs * 4 / 10, mood) > 0.99f);
          assert(faceBlinkAmount(start + m.blinkMs * 3 + 200, mood) < 0.01f ||
                 faceHash(slot + 77U) % 5U == 0U);
          assert(faceBlinkAmount(start - 1, mood) < 0.01f);
        }
        // Not a metronome, and within the floor plus twice the jitter.
        assert(longest - shortest > m.blinkJitterMs);
        assert(longest <= m.blinkFloorMs + 2U * m.blinkJitterMs);
        // The average, against people's: a reader blinks every ten seconds or
        // so, someone at rest every five or six.
        const uint32_t mean = static_cast<uint32_t>(sum / gaps);
        // Deep focus reads deeper still, and the final minute and a low
        // battery sit between; a drowsy Pip blinks slowly and often.
        if (mood == FaceMood::Working) assert(mean >= 8000 && mean <= 12000);
        else if (mood == FaceMood::DeepFocus) assert(mean >= 10000 && mean <= 14000);
        else if (mood == FaceMood::FinalMinute || mood == FaceMood::LowBattery)
          assert(mean >= 5000 && mean <= 9000);
        else assert(mean >= 4000 && mean <= 7000);
      }
      // Pip's eyes are open far more often than shut: under 3 % of an hour.
      for (const FaceMood mood : awakeMoods) {
        uint32_t shut = 0;
        for (uint32_t t = 0; t < 3600000UL; t += 10) {
          if (facePoseAt(t, mood).closed) shut += 10;
        }
        assert(shut * 100UL < 3UL * 3600000UL);
      }
      // A view opens on Pip's eyes opening: shut at once, open by the end of
      // the wake unless a blink happens to fall there.
      for (const FaceMood mood : allMoods) {
        assert(facePoseAt(0, mood).closed);
        const FacePose awake = facePoseAt(FACE_WAKE_MS, mood);
        assert(awake.lidPct == faceShapeFor(mood).lidPct ||
               faceBlinkAmount(FACE_WAKE_MS, mood) > 0.0f);
      }

      // The pose key changes when, and only when, the picture would - and a
      // look is drawn as a movement, several frames, not as one cut.
      for (const FaceMood mood : allMoods) {
        uint32_t changes = 0;
        FacePose last = facePoseAt(0, mood);
        uint32_t key = facePoseKey(last), drawn = key, drawnAt = 0;
        for (uint32_t t = 1; t < 600000UL; ++t) {
          const FacePose p = facePoseAt(t, mood);
          const uint32_t k = facePoseKey(p);
          if (k == key)
            assert(p.eyeDx == last.eyeDx && p.eyeDy == last.eyeDy &&
                   p.pupilDx == last.pupilDx && p.pupilDy == last.pupilDy &&
                   p.eyeW == last.eyeW && p.eyeH == last.eyeH &&
                   p.bob == last.bob && p.lidPct == last.lidPct &&
                   p.closed == last.closed);
          // Drawn as the loop draws: a changed key, and a frame's time gone.
          if (k != drawn && t - drawnAt >= FACE_FRAME_MS) {
            ++changes;
            drawn = k;
            drawnAt = t;
          }
          key = k;
          last = p;
        }
        // Ten minutes is a couple of thousand frames - well under the eighteen
        // thousand a steady thirty a second would cost - and a good deal more
        // than the old face's few hundred, which is what alive costs.
        // Asleep moves only with its breath, and so costs a small fraction:
        // that is what lets a sleeping Pip stand in for the dim clock.
        if (mood == FaceMood::Asleep) assert(changes > 50 && changes < 1500);
        else assert(changes > 1500 && changes < 9000);
      }
      // On external power: the resting drift moves the pupils a pixel at
      // most, never out of the eye, never while asleep or shut, and Pip awake
      // at rest is never still for longer than a drift step. Paced at the
      // plugged-in cap it still stays well short of a steady fifty a second.
      for (const FaceMood mood : allMoods) {
        const FaceShape s = faceShapeFor(mood);
        const int16_t tx = static_cast<int16_t>(s.eyeW / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
        const int16_t ty = static_cast<int16_t>(s.eyeH / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
        uint32_t moved = 0, frames = 0, drawn = 0, drawnAt = 0;
        for (uint32_t t = 0; t < 600000UL; t += 1) {
          const FacePose p = facePoseAt(t, mood);
          const FacePose d = faceWithDrift(p, t, mood);
          assert(abs(d.pupilDx - p.pupilDx) <= 1 && abs(d.pupilDy - p.pupilDy) <= 1);
          assert(abs(d.pupilDx) <= tx && abs(d.pupilDy) <= ty);
          assert(d.eyeW == p.eyeW && d.lidPct == p.lidPct && d.bob == p.bob);
          if (mood == FaceMood::Asleep || p.closed) {
            assert(facePoseKey(d) == facePoseKey(p));
          } else if (d.pupilDx != p.pupilDx || d.pupilDy != p.pupilDy) {
            ++moved;
          }
          const uint32_t k = facePoseKey(d);
          if (k != drawn && t - drawnAt >= FACE_FRAME_PLUGGED_MS) {
            ++frames;
            drawn = k;
            drawnAt = t;
          }
        }
        if (mood == FaceMood::Asleep) assert(moved == 0);
        else assert(moved > 100000);
        assert(frames < 600000UL / FACE_FRAME_PLUGGED_MS / 2);
      }

      // Tilt (PRODUCT_GUIDELINES.md, Pip's life). Built from the geometry
      // forwards - the picture's right and down in the board's frame, through
      // the clockwise turn the panel applies - and checked against
      // glassGravity()'s inverse on all four walls, as every rotation is.
      {
        struct V { float x, y, z; };
        // Native picture: down is +X, right is -Y (left is +Y).
        const auto boardOf = [](float px, float py, uint8_t r) {
          for (uint8_t i = 0; i < r; ++i) {  // clockwise: (x, y) -> (-y, x)
            const float t = px;
            px = -py;
            py = t;
          }
          return V{py, -px, 0.0f};
        };
        const int8_t walls[4] = {-1, -2, 1, 2};
        for (const int8_t axis : walls) {
          const uint8_t r = rotationForAxis(axis);
          const V down = boardOf(0, 1, r), right = boardOf(1, 0, r);
          // The picture's floor is the wall the cube rests on: the reading's up
          // axis is the other way.
          const int idx = abs(axis) - 1;
          const float upAlong[3] = {-down.x, -down.y, -down.z};
          assert(fabsf(upAlong[idx] - (axis > 0 ? 1.0f : -1.0f)) < 1e-5f);
          // Upright: gravity straight down the picture, no lean.
          GlassGravity g = glassGravity(-down.x, -down.y, -down.z, r);
          assert(fabsf(g.x) < 1e-5f && fabsf(g.y - 1.0f) < 1e-5f && g.n < 1e-5f);
          FaceTiltLean l = faceTiltTarget(g);
          assert(l.x == 0.0f && l.y == 0.0f);
          // Rolled so the picture's right side is low: Pip leans right, and
          // the further the roll the further, up to the whole lean.
          float last = 0.0f;
          for (int deg = 0; deg <= 60; deg += 5) {
            const float th = deg * 3.14159265f / 180.0f;
            const V grav{down.x * cosf(th) + right.x * sinf(th),
                         down.y * cosf(th) + right.y * sinf(th), 0.0f};
            g = glassGravity(-grav.x, -grav.y, -grav.z, r);
            l = faceTiltTarget(g);
            assert(l.x >= last && l.y == 0.0f);
            if (deg <= 5) assert(l.x == 0.0f);  // a desk a little out is level
            if (deg >= 30) assert(l.x == FACE_TILT_PX);
            last = l.x;
            // And the mirror image leans left.
            const V mirror{down.x * cosf(th) - right.x * sinf(th),
                           down.y * cosf(th) - right.y * sinf(th), 0.0f};
            assert(faceTiltTarget(glassGravity(-mirror.x, -mirror.y, 0.0f, r)).x == -l.x);
          }
          // Laid back towards the base, the floor of the picture is still the
          // floor: tipping the glass to the ceiling leans nothing until it
          // faces up, and a roll still leans the same way.
          const float th = 40.0f * 3.14159265f / 180.0f;
          g = glassGravity(-down.x * cosf(th), -down.y * cosf(th), sinf(th), r);
          assert(faceTiltTarget(g).y == 0.0f && faceTiltTarget(g).x == 0.0f);
        }
        // The anchor itself: USB-C edge on the desk (rotation 0) and the
        // board's +Y side - the native left - dipped: Pip leans left.
        {
          const float th = 20.0f * 3.14159265f / 180.0f;
          // Up reads -X; gravity gains +Y, so the reading gains -Y.
          const GlassGravity g = glassGravity(-cosf(th), -sinf(th), 0.0f, 0);
          assert(g.x < 0.0f && faceTiltTarget(g).x < 0.0f);
        }
        // Flat on the base, glass up: both ways lean, towards the low edge.
        for (uint8_t r = 0; r < 4; ++r) {
          const V down = boardOf(0, 1, r), right = boardOf(1, 0, r);
          const float th = 25.0f * 3.14159265f / 180.0f;
          // Gravity mostly into the base (+Z out of the back of the board,
          // so the reading is -Z up... either sign is a glass normal).
          GlassGravity g = glassGravity(-down.x * sinf(th), -down.y * sinf(th), -cosf(th), r);
          FaceTiltLean l = faceTiltTarget(g);
          assert(g.n > 0.8f && l.y > 0.0f && l.x == 0.0f);
          g = glassGravity(-right.x * sinf(th), -right.y * sinf(th), cosf(th), r);
          l = faceTiltTarget(g);
          assert(l.x > 0.0f && l.y == 0.0f);
          // Level on the base: nothing.
          g = glassGravity(0.0f, 0.0f, -1.0f, r);
          assert(faceTiltTarget(g).x == 0.0f && faceTiltTarget(g).y == 0.0f);
        }
        // No reading, no lean.
        assert(glassGravity(0, 0, 0, 1).x == 0.0f && glassGravity(NAN, 0, 0, 0).y == 0.0f);

        // Eased: settles inside a second, and holds whole pixels against noise.
        FaceTiltLean shown{0.0f, 0.0f};
        for (uint32_t t = 0; t < 1000; t += 10)
          shown = faceTiltEase(shown, FaceTiltLean{FACE_TILT_PX, 0.0f}, 10);
        assert(fabsf(shown.x - FACE_TILT_PX) < 0.25f);  // under the hysteresis
        {
          FaceTiltLean half = faceTiltEase(FaceTiltLean{0, 0}, FaceTiltLean{FACE_TILT_PX, 0}, 10);
          assert(half.x > 0.0f && half.x < FACE_TILT_PX / 2);
        }
        int16_t px = 3;
        for (float n = 2.4f; n <= 3.6f; n += 0.05f) px = faceTiltPixel(px, n);
        assert(px == 3);
        assert(faceTiltPixel(3, 3.8f) == 4 && faceTiltPixel(3, 2.2f) == 2);

        // Leaning, every mood stays inside the circle, the pupils inside the
        // eye and the eyes clear of the name; asleep, nothing leans.
        const int16_t full = static_cast<int16_t>(FACE_TILT_PX);
        for (const FaceMood mood : allMoods) {
          for (uint32_t t = 0; t < 1800000UL; t += 37) {
            const FacePose base = facePoseAt(t, mood);
            for (int16_t dx = -full; dx <= full; dx += full) {
              for (int16_t dy = -full; dy <= full; dy += full) {
                const FacePose p = faceWithTilt(base, dx, dy, mood);
                assert(facePoseReach(p) <= T_SAFE_R_RING);
                assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
                assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
                assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
                if (mood == FaceMood::Asleep) assert(facePoseKey(p) == facePoseKey(base));
              }
            }
          }
        }
      }

      // Asleep the eyes stay shut and still.
      for (uint32_t t = FACE_WAKE_MS; t < 3600000UL; t += 7) {
        const FacePose p = facePoseAt(t, FaceMood::Asleep);
        assert(p.closed && p.pupilDx == 0 && p.pupilDy == 0 && p.eyeDx == 0);
      }

      // Which mood: standby idles, drowses half way to its dim and sleeps
      // when dimmed or at night once left a minute; a low battery shows on
      // either; a timer works, focuses deep after twenty minutes, perks up in
      // a Pomodoro's last minute, and rests on a break.
      {
        FaceMoodInputs in{};
        in.drowsyAfterMs = faceDrowsyAfterMs(120);
        assert(in.drowsyAfterMs == 60000);
        in.trackedMs = 5 * 60000;
        in.remainingMs = 20 * 60000;
        assert(faceMoodFor(in) == FaceMood::Working);
        in.trackedMs = 21 * 60000;
        assert(faceMoodFor(in) == FaceMood::DeepFocus);
        in.pomodoro = true;
        in.remainingMs = 59000;
        assert(faceMoodFor(in) == FaceMood::FinalMinute);
        in.batteryLow = true;
        assert(faceMoodFor(in) == FaceMood::LowBattery);
        in.breakTimer = true;
        assert(faceMoodFor(in) == FaceMood::Resting);
        FaceMoodInputs sb{};
        sb.standby = true;
        sb.drowsyAfterMs = faceDrowsyAfterMs(120);
        assert(faceMoodFor(sb) == FaceMood::Idle);
        sb.batteryLow = true;
        assert(faceMoodFor(sb) == FaceMood::LowBattery);
        sb.untouchedMs = 61000;
        assert(faceMoodFor(sb) == FaceMood::Drowsy);
        sb.untouchedMs = 10000;
        sb.night = true;
        assert(faceMoodFor(sb) != FaceMood::Asleep);  // just tapped: awake
        sb.untouchedMs = FACE_NIGHT_SETTLE_MS;
        assert(faceMoodFor(sb) == FaceMood::Asleep);
        sb.night = false;
        sb.untouchedMs = 0;
        sb.dim = true;
        assert(faceMoodFor(sb) == FaceMood::Asleep);
        // Drowsy is always before the dim it leads to, inside 30 s to 10 min.
        for (uint32_t dim = 1; dim < 20000; ++dim) {
          const uint32_t d = faceDrowsyAfterMs(dim);
          assert(d >= 30000 && d <= 600000);
          if (dim * 1000UL > 30000UL) assert(d < dim * 1000UL);
        }
        assert(faceDrowsyAfterMs(0) == 600000);
        // Night: the quiet hours where set, else ten to seven; never without
        // a clock.
        assert(faceNight(23 * 60, false, 0, 0) && faceNight(6 * 60 + 59, false, 0, 0));
        assert(!faceNight(7 * 60, false, 0, 0) && !faceNight(12 * 60, false, 0, 0));
        assert(faceNight(13 * 60, true, 12 * 60, 14 * 60) &&
               !faceNight(23 * 60, true, 12 * 60, 14 * 60));
        assert(!faceNight(MINUTE_OF_DAY_UNKNOWN, false, 0, 0));
      }
      // A change of mood blends: the ends are the two poses, and every frame
      // between stays inside the circle and keeps its pupils in its eyes.
      for (const FaceMood a : allMoods) {
        for (const FaceMood b : allMoods) {
          for (uint32_t t = 900; t < 60000; t += 997) {
            const FacePose pa = facePoseAt(t, a), pb = facePoseAt(t, b);
            assert(facePoseKey(faceBlendPose(pa, pb, 0.0f)) == facePoseKey(pa));
            assert(facePoseKey(faceBlendPose(pa, pb, 1.0f)) == facePoseKey(pb));
            for (int k = 1; k < 10; ++k) {
              const FacePose p = faceBlendPose(pa, pb, k / 10.0f);
              assert(facePoseReach(p) <= T_SAFE_R_RING);
              assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
              assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
            }
          }
        }
      }
      {
        // A look in progress: the pupils pass through the points between, so
        // the loop has frames to draw rather than one jump.
        const FaceMotion m = faceMotionFor(FaceMood::Working);
        uint32_t frames = 0;
        for (uint32_t step = 6; step < 600; ++step) {
          const FaceFixation f = faceFixationAt(step);
          if (f.startStep != step) continue;
          const uint32_t t0 = step * m.stepMs;
          int16_t prev = facePoseAt(t0 - 1, FaceMood::Working).pupilDx;
          uint32_t distinct = 0;
          for (uint32_t t = t0; t < t0 + FACE_SACCADE_MS; t += FACE_FRAME_MS) {
            const int16_t x = facePoseAt(t, FaceMood::Working).pupilDx;
            if (x != prev) ++distinct;
            prev = x;
          }
          frames += distinct;
        }
        assert(frames > 100);
      }

      // The moods differ where they should: a break squints and blushes,
      // standby's lids are right up, a working Pip's just lowered.
      assert(faceShapeFor(FaceMood::Resting).smilePct > 0 &&
             faceShapeFor(FaceMood::Resting).blush);
      assert(faceShapeFor(FaceMood::Idle).lidPct == 0 &&
             faceShapeFor(FaceMood::Working).lidPct > 0);
      assert(faceShapeFor(FaceMood::Resting).mouthSag >
             faceShapeFor(FaceMood::Working).mouthSag);
      assert(faceMotionFor(FaceMood::Idle).eyeSharePct >
             faceMotionFor(FaceMood::Working).eyeSharePct);

      // The remembered view. A new cube opens standby on Pip and the timers
      // on the digits; one set up before the view was remembered keeps the
      // clock. Arriving on Pip or the digits is remembered, per screen;
      // arriving on a Marks view changes nothing. A byte of any other shape
      // reads as the defaults rather than as a view.
      {
        const uint8_t fresh = viewMemoryDefault(false);
        const uint8_t old = viewMemoryDefault(true);
        assert(viewMemoryOpening(fresh, true) == GlassView::Face);
        assert(viewMemoryOpening(fresh, false) == GlassView::Main);
        assert(viewMemoryOpening(old, true) == GlassView::Main);
        assert(viewMemoryOpening(old, false) == GlassView::Main);
        uint8_t m = fresh;
        m = viewMemoryAfter(m, false, GlassView::Face);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        assert(viewMemoryOpening(m, true) == GlassView::Face);
        m = viewMemoryAfter(m, false, GlassView::HourMarks);
        m = viewMemoryAfter(m, false, GlassView::PomodoroMarks);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        m = viewMemoryAfter(m, true, GlassView::Main);
        assert(viewMemoryOpening(m, true) == GlassView::Main);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        m = viewMemoryAfter(m, false, GlassView::Main);
        assert(viewMemoryOpening(m, false) == GlassView::Main);
        // What is stored is what loads, for every reachable memory.
        for (uint8_t bits = 0; bits < 4; ++bits) {
          const uint8_t stored = static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) | bits);
          assert(viewMemoryLoaded(stored, true, true) == stored);
        }
        // Absent, from another version, or with stray bits: the defaults.
        assert(viewMemoryLoaded(0, false, false) == fresh);
        assert(viewMemoryLoaded(0, false, true) == old);
        assert(viewMemoryLoaded(0x00, true, false) == fresh);
        assert(viewMemoryLoaded(0xC1, true, true) == old);
        assert(viewMemoryLoaded(static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) | 0x04), true, false) == fresh);
      }

      // Taps on Pip (PRODUCT_GUIDELINES.md, The Face View). Taps within four
      // seconds build up to a giggle and stay there; a pause starts again; a
      // seventh inside ten seconds earns the cross squint and wipes the slate.
      // Run from just short of the rollover, since every comparison is a
      // difference of millis() values.
      {
        FaceTaps taps{};
        uint32_t now = 0xFFFFF000U;
        assert(faceNoteTap(taps, now) == FaceReaction::Noticed);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Happier);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Giggle);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Giggle);
        assert(faceNoteTap(taps, now += 4000) == FaceReaction::Noticed);
        FaceTaps flood{};
        now = 0xFFFFE000U;
        FaceReaction last = FaceReaction::None;
        for (int i = 0; i < 7; ++i) {
          last = faceNoteTap(flood, now);
          if (i < 6) assert(last != FaceReaction::Cross);
          now += 1400;
        }
        assert(last == FaceReaction::Cross);
        assert(faceNoteTap(flood, now) == FaceReaction::Noticed);
        // Six in ten seconds is not "more than six".
        FaceTaps six{};
        for (int i = 0; i < 6; ++i) assert(faceNoteTap(six, 500U * i) != FaceReaction::Cross);
        // Seven spread past ten seconds is not a flood either.
        FaceTaps slow{};
        for (int i = 0; i < 7; ++i) assert(faceNoteTap(slow, 1700U * i) != FaceReaction::Cross);
      }
      {
        const FaceReaction kinds[4] = {FaceReaction::Noticed, FaceReaction::Happier,
                                       FaceReaction::Giggle, FaceReaction::Cross};
        for (const FaceMood mood : allMoods) {
          for (const FaceReaction r : kinds) {
            const uint32_t len = faceReactionMs(r);
            // Laid over many moments of the day: inside the circle, pupils
            // inside the eyes, and starting and ending on the pose beneath.
            for (uint32_t base = FACE_WAKE_MS; base < 3600000UL; base += 7919) {
              const FacePose under = facePoseAt(base, mood);
              assert(facePoseKey(faceReact(under, r, 0)) == facePoseKey(under));
              assert(facePoseKey(faceReact(facePoseAt(base + len, mood), r, len)) ==
                     facePoseKey(facePoseAt(base + len, mood)));
              for (uint32_t t = 0; t < len; t += 5) {
                const FacePose p = faceReact(facePoseAt(base + t, mood), r, t);
                assert(facePoseReach(p) <= T_SAFE_R_RING);
                assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
                assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
                // The hop never lifts Pip into the name: the eye's top, glow and
                // all, stays on row 70 or below - three rows above the highest
                // a resting Pip reaches, and a dozen clear of the name's
                // baseline at 58 (54, with descenders, under larger text).
                assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
              }
            }
            // Drawn as a movement: a reaction is many frames, not one cut.
            uint32_t frames = 0, key = 0;
            int16_t lowest = 0;
            uint8_t lidMid = 0, smileMid = 0;
            bool shutAtEnd = false;
            for (uint32_t t = 0; t < len; t += FACE_FRAME_MS) {
              const FacePose under = facePoseAt(60000 + t, mood);
              const FacePose p = faceReact(under, r, t);
              const uint32_t k = facePoseKey(p);
              if (k != key) ++frames;
              key = k;
              if (p.bob - under.bob < lowest) lowest = static_cast<int16_t>(p.bob - under.bob);
              if (t >= len / 2 && t < len / 2 + FACE_FRAME_MS) {
                lidMid = p.lidPct;
                smileMid = p.smilePct;
              }
              if (t + FACE_REACT_BLINK_MS + 40 > len && p.closed) shutAtEnd = true;
            }
            assert(frames > 15);
            assert(shutAtEnd);  // it ends on a blink
            if (r == FaceReaction::Cross) {
              assert(lidMid >= 25 && smileMid == 0);
            } else {
              assert(lowest <= -3);  // the hop is seen
              assert(smileMid >= 30 && lidMid <= 5);
            }
          }
        }
      }

      // Cameos: none longer than a second and a half, each inside the circle
      // and clear of the name in every mood, starting and ending on the pose
      // beneath, and drawn as a movement rather than a still.
      {
        const Cameo cameos[9] = {Cameo::Celebrating, Cameo::PickedUp, Cameo::Turned,
                                 Cameo::Nod, Cameo::Yawn, Cameo::Glance,
                                 Cameo::Tired, Cameo::Proud, Cameo::PluggedIn};
        for (const Cameo c : cameos) {
          const uint32_t len = cameoMs(c);
          assert(len > 0 && len <= CAMEO_MAX_MS);
          for (const FaceMood mood : allMoods) {
            assert(facePoseKey(faceCameoPose(c, 0, mood)) ==
                   facePoseKey(facePoseAt(CAMEO_AWAKE_MS, mood)));
            assert(facePoseKey(faceCameoPose(c, len, mood)) ==
                   facePoseKey(facePoseAt(CAMEO_AWAKE_MS + len, mood)));
            uint32_t frames = 0, key = 0;
            for (uint32_t t = 0; t < len; ++t) {
              const FacePose p = faceCameoPose(c, t, mood);
              assert(facePoseReach(p) <= T_SAFE_R_RING);
              assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
              assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
              assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
              if (t % FACE_FRAME_MS == 0) {
                const uint32_t k = facePoseKey(p);
                if (k != key) ++frames;
                key = k;
              }
            }
            assert(frames >= 6);
          }
        }
        // The ones that say something with the eyes do: a yawn shuts them, a
        // start widens them, tiredness lowers the lids, celebration smiles.
        const FaceMood m = FaceMood::Working;
        assert(faceCameoPose(Cameo::Yawn, 500, m).closed);
        assert(faceCameoPose(Cameo::PickedUp, 300, m).eyeW >
               facePoseAt(CAMEO_AWAKE_MS + 300, m).eyeW);
        assert(faceCameoPose(Cameo::Tired, 400, m).lidPct >= 40);
        assert(faceCameoPose(Cameo::Celebrating, 700, m).smilePct >= 50 &&
               faceCameoPose(Cameo::Celebrating, 700, m).blush);
        assert(faceCameoPose(Cameo::Glance, 400, m).pupilDy > 3);
      }

      // The finish's palette cost: Arduino_Canvas_Indexed never gives a slot
      // back, so each colour Pip is drawn in may add at most six on ink and
      // three on paper, whatever the owner picks.
      const uint16_t fills[6] = {T_LIME, T_LILAC, T_CORAL, T_MINT, T_PAPER,
                                 0x0000};
      for (const uint16_t fill : fills) {
        std::vector<uint16_t> inkSet, paperSet;
        const auto add = [](std::vector<uint16_t>& v, uint16_t c) {
          if (c == T_INK || c == T_PAPER) return;
          for (uint16_t x : v) if (x == c) return;
          v.push_back(c);
        };
        for (uint8_t i = 0; i < FACE_GLOW_RINGS; ++i)
          add(inkSet, mixRgb565(T_INK, fill, FACE_GLOW_MIX[i]));
        add(inkSet, mixRgb565(fill, T_INK, FACE_SHADE_MIX));
        add(inkSet, mixRgb565(fill, T_INK, FACE_PUPIL_EDGE_MIX));
        add(inkSet, fill);
        add(paperSet, mixRgb565(fill, T_INK, FACE_SHADE_MIX));
        add(paperSet, mixRgb565(fill, T_INK, FACE_PUPIL_EDGE_MIX));
        add(paperSet, fill);
        assert(inkSet.size() <= 7 && paperSet.size() <= 3);
      }
    }

    // Both bands have to be reachable on a circle, not just on the 240 px
    // square: the widest row of each must hold a fingertip, or the gesture
    // could not be started. The bottom band's widest row is its first.
    assert(2 * safeHalfWidth(SWIPE_BAND_ROWS - 1 - 120) >= FINGERTIP_PX);
    assert(2 * safeHalfWidth(240 - SWIPE_BAND_ROWS - 120) >= FINGERTIP_PX);
    // And a pull that starts at either band's deepest row still has room to
    // finish inside the glass, which is what makes the travel achievable.
    assert(SWIPE_BAND_ROWS - 1 + SWIPE_MIN_TRAVEL_PX < 240);
    assert(240 - SWIPE_BAND_ROWS - SWIPE_MIN_TRAVEL_PX >= 0);
  }

  // Touch targets (A6). Every pill answers at least MIN_TARGET_PX on each
  // axis, and never less than HIT_SLOP_PX beyond what it draws.
  {
    // The shallowest pill, 28 px, is lifted to the full 68 rather than 52.
    assert(MIN_TARGET_PX == 68);
    assert(28 + 2 * targetSlop(28) >= MIN_TARGET_PX);
    assert(28 + 2 * targetSlop(28) <= MIN_TARGET_PX + 1);
    // An odd shortfall rounds up, never down.
    assert(29 + 2 * targetSlop(29) >= MIN_TARGET_PX);
    // A side already large enough keeps the ordinary slop, no more.
    assert(targetSlop(64) == HIT_SLOP_PX);
    assert(targetSlop(120) == HIT_SLOP_PX);
    assert(targetSlop(MIN_TARGET_PX - 2 * HIT_SLOP_PX) == HIT_SLOP_PX);

    // Standby's Start session, 126 x 28 at (57, 174): the grown target reaches
    // 20 px above and below, 12 px either side.
    assert(inTarget(120, 174 - 20, 57, 174, 126, 28));
    assert(!inTarget(120, 174 - 21, 57, 174, 126, 28));
    assert(inTarget(120, 174 + 28 + 19, 57, 174, 126, 28));
    assert(!inTarget(120, 174 + 28 + 20, 57, 174, 126, 28));
    assert(inTarget(57 - 12, 188, 57, 174, 126, 28));
    assert(!inTarget(57 - 13, 188, 57, 174, 126, 28));
    // The corner of the grown target is in: the target is a rectangle, so a
    // press off a pill's end cap is not judged more strictly than one above it.
    assert(inTarget(57 - 12, 174 - 20, 57, 174, 126, 28));

    // A narrow pill grows sideways as well: +5 is 44 wide.
    assert(44 + 2 * targetSlop(44) >= MIN_TARGET_PX);
    assert(inTarget(38 - 12, 159, 38, 144, 44, 30));

    // The menu's Close, 64 x 28 at (88, 176), under the hint row: it reaches
    // only the ordinary slop upwards, and the full growth downwards.
    assert(inTarget(120, 176 - HIT_SLOP_PX, 88, 176, 64, 28, HIT_SLOP_PX));
    assert(!inTarget(120, 176 - HIT_SLOP_PX - 1, 88, 176, 64, 28,
                     HIT_SLOP_PX));
    assert(inTarget(120, 176 + 28 + 19, 88, 176, 64, 28, HIT_SLOP_PX));
    // A cap larger than the growth changes nothing.
    assert(inTarget(120, 176 - 20, 88, 176, 64, 28, 40) &&
           !inTarget(120, 176 - 21, 88, 176, 64, 28, 40));
  }

  // The offer a paused timer makes when the cube is set down on another face.
  // Arguments: holdingTimer, stable, restingSide, timerSide, restingSideEnabled.
  {
    // The one true case: an established timer for side 1, cube at rest on an
    // enabled side 2.
    assert(offersSideStart(true, true, 2, 1, true));

    // Nothing to offer against. A provisional timer has not earned a place in
    // history, so closing it would discard it rather than write it - the press
    // must never be able to reach that.
    assert(!offersSideStart(false, true, 2, 1, true));

    // In the hand, or on a face no calibration answers to. Both report
    // stable=false with side 0, so held time can never be handed to an activity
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

  {
    // The light and dark appearances, which are one setting resolving to one
    // palette. Pure arithmetic and a flag, so it belongs here rather than on
    // the glass - and the two claims worth holding are structural rather than
    // aesthetic, which is exactly what a host test can hold.
    // Both new constants are claimed to be EXACTLY encodable, so the panel and
    // the browser quote the same colour for the same token rather than the
    // nearest one. rgb565ToHex24 is the exact inverse, so this is that claim.
    assert(rgb565ToHex24(T_INK_SURFACE) == 0x212821u);
    assert(rgb565ToHex24(T_DANGER_INK_LIGHT) == 0xff9e8cu);

    // Light until a configuration says otherwise - a new cube's says dark, and
    // ConfigStore applies it before the first frame - and unchanged from the
    // palette the product had.
    assert(!themeIsDark());
    assert(theme().groundCalm == T_PAPER);
    assert(theme().text == T_INK);
    assert(theme().muted == T_MUTED);
    assert(theme().hairline == T_HAIRLINE);
    assert(theme().surface == T_SURFACE);
    assert(theme().label == T_LABEL);
    assert(theme().dangerText == T_DANGER_INK);
    assert(theme().brandDisc == T_INK);

    setThemeDark(true);
    assert(themeIsDark());
    // The load-bearing one. The dark calm ground is not merely dark, it is
    // T_GROUND_FOCUS itself - which is what lets drawPill(), drawRing() and
    // drawOrbitPip() reach their ink treatment through the ground_ == T_INK
    // test they already had, with no branch on the setting anywhere in the
    // renderer. If these two ever stop being the same value, every pill on
    // every calm screen silently reverts to its paper styling on a dark
    // ground: a white fill with white text, and nothing to show for it on a
    // machine without a panel attached.
    assert(theme().groundCalm == T_GROUND_FOCUS);
    assert(theme().groundCalm == T_INK);
    // And the text roles arrive at the ink values the focused screens use, so
    // a calm screen in dark reads exactly as the timer beside it does.
    assert(theme().text == T_TEXT_ON_INK);
    assert(theme().muted == T_MUTED_ON_INK);
    assert(theme().hairline == T_TRACK_INK);
    assert(theme().dangerText == T_DANGER_INK_LIGHT);
    // A refusal has to be readable on the ground it is refused on, which the
    // paper danger ink is not: keeping it here would have left "Not saved" at
    // 1.3:1 on the calibration screen.
    assert(theme().dangerText != T_DANGER_INK);
    // The mark's disc must not be the ground it sits on, or the brand mark is
    // a lime ring around nothing.
    assert(theme().brandDisc != theme().groundCalm);

    // The setting is a toggle, so it has to come back.
    setThemeDark(false);
    assert(!themeIsDark());
    assert(theme().groundCalm == T_PAPER);
    assert(theme().text == T_INK);
  }

  // -------------------------------------------------------------------------
  // Life-support reminders
  // -------------------------------------------------------------------------
  {
    // Zero is "no interval yet", not "every instant". Both halves of the
    // question are asked through the same two helpers everywhere - the loop,
    // the menu's count and the browser's form - so a reminder that is ticked
    // but unset behaves the same way in all three.
    assert(!lifeSupportArmed(true, 0));
    assert(!lifeSupportArmed(false, 30));
    assert(lifeSupportArmed(true, 30));
    assert(!lifeSupportDue(60UL * 60000UL, 0));
    assert(lifeSupportDue(10UL * 60000UL, 10));
    assert(!lifeSupportDue(10UL * 60000UL - 1UL, 10));

    // The shipped intervals are the ones the product promises: half an hour,
    // an hour, twenty minutes, and nothing at all for the owner's own.
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Stretch)] == 30);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Hydration)] == 60);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Screen)] == 20);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Manual)] == 0);

    // Two reminders falling due together is routine rather than exotic at
    // those defaults - hydration and the screen break coincide every twenty
    // minutes of tracked work - so the order they are shown in is decided
    // once, here, and is the order the browser lists them in.
    bool due[LIFE_SUPPORT_KINDS] = {false, false, false, false};
    assert(firstDueLifeSupport(due) == LIFE_SUPPORT_NONE);
    due[lifeSupportIndex(LifeSupportKind::Screen)] = true;
    due[lifeSupportIndex(LifeSupportKind::Hydration)] = true;
    assert(firstDueLifeSupport(due) ==
           lifeSupportIndex(LifeSupportKind::Hydration));
    due[lifeSupportIndex(LifeSupportKind::Stretch)] = true;
    assert(firstDueLifeSupport(due) ==
           lifeSupportIndex(LifeSupportKind::Stretch));

    // The three fixed reminders carry the product's own name and colour; only
    // the manual one takes the owner's, and it takes it whole.
    assert(strcmp(lifeSupportName(LifeSupportKind::Hydration),
                  "Hydration break") == 0);
    assert(strcmp(lifeSupportName(LifeSupportKind::Manual), "") == 0);
    assert(lifeSupportColour(LifeSupportKind::Screen, T_CORAL) ==
           T_LIFE_SCREEN);
    assert(lifeSupportColour(LifeSupportKind::Manual, T_CORAL) == T_CORAL);
  }

  // -------------------------------------------------------------------------
  // The pulse, and the contrast floor it holds on every step
  // -------------------------------------------------------------------------
  {
    // One pulse per notice: it opens on ink, reaches the colour in the middle,
    // and is back on ink by the end - so the notice never cuts from a lit
    // screen to the timer's dark one.
    assert(lifePulseStep(0) == 0);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS - 1) == 0);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS) == 1);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS * 3) == LIFE_PULSE_STEPS - 1);
    // The top step is held for two slots, which is what keeps the peak from
    // reading as a flicker at the 250 ms render cadence.
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS * 4) == LIFE_PULSE_STEPS - 1);
    assert(lifePulseStep(LIFE_PULSE_MS - 1) == 0);
    assert(LIFE_PULSE_MS == 2400);

    // Every step is visited by a sampler running at the loop's 250 ms
    // animation cadence. This is the failure an earlier ring breath had: a
    // 1200 ms fade quantised into six steps and then sampled every 250 ms
    // showed four or five of them, and a different four depending on when the
    // screen appeared.
    bool seen[LIFE_PULSE_STEPS] = {false, false, false, false};
    for (uint32_t at = 0; at < LIFE_PULSE_MS; at += 250) {
      seen[lifePulseStep(at)] = true;
    }
    for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) assert(seen[step]);

    // The ends are exact: ink itself, and the colour itself. It reaches
    // the colour itself, because it has to be seen from across the desk.
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, 0) == T_INK);
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, LIFE_PULSE_STEPS - 1) ==
           T_LIFE_HYDRATION);
    // A step past the end is held rather than allowed to overshoot the five
    // bits red is given - the clamp mixRgb565() documents.
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, 200) == T_LIFE_HYDRATION);

    // The integer luminance tables have to agree with the real transfer
    // function, since what they decide is whether text is legible.
    assert(luminanceRgb565(0x0000) == 0);
    assert(luminanceRgb565(0xFFFF) == 65535);
    assert(luminanceRgb565(T_PAPER) > luminanceRgb565(T_MUTED));
    assert(luminanceRgb565(T_MUTED) > luminanceRgb565(T_INK));

    // WCAG contrast, computed the way the browser computes it. The tables are
    // an integer restatement of this, and this is what proves the two are the
    // same thing rather than merely similar.
    auto expand5 = [](int v) { return (v << 3) | (v >> 2); };
    auto expand6 = [](int v) { return (v << 2) | (v >> 4); };
    auto channel = [](double v) {
      v /= 255.0;
      return v <= 0.03928 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
    };
    auto trueLuminance = [&](uint16_t colour) {
      const double red = channel(expand5((colour >> 11) & 0x1F));
      const double green = channel(expand6((colour >> 5) & 0x3F));
      const double blue = channel(expand5(colour & 0x1F));
      return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
    };
    auto contrast = [&](uint16_t a, uint16_t b) {
      const double first = trueLuminance(a), second = trueLuminance(b);
      const double high = first > second ? first : second;
      const double low = first > second ? second : first;
      return (high + 0.05) / (low + 0.05);
    };
    for (uint32_t colour = 0; colour <= 0xFFFF; colour += 257) {
      const double integer =
          luminanceRgb565(static_cast<uint16_t>(colour)) / 65535.0;
      assert(fabs(integer - trueLuminance(static_cast<uint16_t>(colour))) <
             0.0005);
    }

    // The shipped grounds are deep enough to carry the icon and the name, and
    // light enough that the step up from ink is a flash rather than a shrug.
    // Both bounds are measured rather than eyeballed.
    const uint16_t shipped[4] = {T_LIFE_STRETCH, T_LIFE_HYDRATION,
                                 T_LIFE_SCREEN, T_LIFE_MANUAL_DEFAULT};
    for (uint16_t ground : shipped) {
      assert(contrast(ground, T_PAPER) >= 4.5);
      assert(contrast(ground, T_INK) >= 2.9);
      // And each is exactly what readableGroundRgb565() leaves it as, so no
      // shipped colour is quietly repainted by the rule that exists for a
      // colour the owner picked.
      assert(readableGroundRgb565(ground, T_INK, T_PAPER) == ground);
      // Four distinct tones, so the pulse is a pulse.
      uint16_t tones[LIFE_PULSE_STEPS];
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        tones[step] = lifePulseTone(T_INK, ground, step);
        for (uint8_t earlier = 0; earlier < step; ++earlier) {
          assert(tones[earlier] != tones[step]);
        }
      }
    }

    // The manual reminder takes any of the 65536 colours the panel can hold,
    // and the icon and name on its notice are paper - so the invariant is
    // brute-forced rather than argued: whatever an owner picks, every step of
    // the pulse it produces carries paper text at 4.5:1 or better.
    //
    // This is the check that makes the free colour picker safe. Without it the
    // failure is a notice nobody can read, on a screen that is up for two
    // seconds, and only for the colours nobody tried.
    uint32_t darkened = 0;
    double worst = 100.0;
    for (uint32_t raw = 0; raw <= 0xFFFF; ++raw) {
      const uint16_t picked = static_cast<uint16_t>(raw);
      const uint16_t ground = readableGroundRgb565(picked, T_INK, T_PAPER);
      if (ground != picked) ++darkened;
      // Idempotent, which matters because validate() runs on every load and
      // every save: a colour that had to be darkened must not be darkened
      // again each time it is read back.
      assert(readableGroundRgb565(ground, T_INK, T_PAPER) == ground);
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        const double ratio =
            contrast(lifePulseTone(T_INK, ground, step), T_PAPER);
        if (ratio < worst) worst = ratio;
        assert(ratio >= 4.5);
      }
    }
    // A little over two thirds of the colour space is too light to carry paper
    // text and is darkened. The figure is asserted loosely, as a guard against
    // the rule silently becoming either a no-op or a repaint of everything.
    assert(darkened > 40000 && darkened < 50000);
    assert(worst >= 4.5);
  }

  // Storage pressure. The percentage floors, so the warning never fires a day
  // early on a rounding, and an unreadable partition (total 0) is neither empty
  // nor near full - the caller reports that as a fault instead.
  {
    assert(storagePercentUsed(0, 0) == 0);
    assert(!storageNearFull(0, 0));
    assert(!storageNearFull(999999, 0));
    assert(storagePercentUsed(0, 917504) == 0);
    // The real partition: huge_app gives the store 896 KB, so the warning lands
    // at 716,800 bytes used and not a byte before.
    assert(storagePercentUsed(734003, 917504) == 79);
    assert(!storageNearFull(734003, 917504));
    assert(storagePercentUsed(734004, 917504) == 80);
    assert(storageNearFull(734004, 917504));
    // 100 is reserved for a store with nothing left, so that the figure on the
    // glass cannot read "full" while records are still being written.
    assert(storagePercentUsed(917503, 917504) == 99);
    assert(storagePercentUsed(917504, 917504) == 100);
    assert(storagePercentUsed(1000000, 917504) == 100);
    // The product of used and 100 must not wrap. A 32-bit multiply overflows
    // above ~43 MB, which a future partition table could reach.
    assert(storagePercentUsed(60000000U, 100000000U) == 60);

    // The menu readout behind the caution mark. The mark is a symbol and cannot
    // say which state it means, so the distinction between a full store, one
    // that has begun forgetting, and one that has stopped saving lives in the
    // value row - the row that survives larger text.
    char value[STAT_TEXT_SIZE] = {};
    char hint[STAT_TEXT_SIZE] = {};
    // A young store floors to 0%, which used to read as "not measured" on
    // nearly every cube. It is measured; it is under one percent.
    storageMenuLines(true, 8192, 917504, false, false, "", false, value, sizeof(value),
                     hint, sizeof(hint));
    assert(strcmp(value, "Under 1% full") == 0);
    assert(strcmp(hint, "888 KB free") == 0);
    storageMenuLines(true, 770704, 917504, false, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "143 KB free") == 0);
    // Unreadable is not empty, and says where to look.
    storageMenuLines(false, 0, 0, false, false, "", false, value, sizeof(value), hint,
                     sizeof(hint));
    assert(strcmp(value, "Cannot be read") == 0);
    assert(strcmp(hint, "See Device page") == 0);
    storageMenuLines(true, 0, 0, false, false, "", false, value, sizeof(value), hint,
                     sizeof(hint));
    assert(strcmp(value, "Cannot be read") == 0);
    // Stopped saving: the second row says so at standard size, and under
    // larger text, which has no second row, the value carries it.
    storageMenuLines(true, 1000000, 917504, false, true, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full") == 0);
    assert(strcmp(hint, "Not saving sessions") == 0);
    storageMenuLines(true, 1000000, 917504, true, true, "3 Mar", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full, not saving") == 0);
    // The widest folded form, which is the one that has to survive the buffer.
    storageMenuLines(true, 917504, 917504, true, false, "", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full, oldest deleted") == 0);
    assert(strlen(value) < STAT_TEXT_SIZE);
    // Folding adds nothing to a store with no state to report.
    storageMenuLines(true, 8192, 917504, false, false, "", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "Under 1% full") == 0);
    // Over-reported use must not wrap the free figure round to gigabytes.
    storageMenuLines(true, 1000000, 917504, false, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "0 KB free") == 0);
    // A larger partition reads in megabytes, floored to the tenth.
    char text[STAT_TEXT_SIZE] = {};
    storageFreeText(1048575, text, sizeof(text));
    assert(strcmp(text, "1023 KB free") == 0);
    storageFreeText(1048576, text, sizeof(text));
    assert(strcmp(text, "1.0 MB free") == 0);
    storageFreeText(1572864, text, sizeof(text));
    assert(strcmp(text, "1.5 MB free") == 0);
  }

  // The streak window is no longer tied to a retention period, so a streak may
  // now run past the ninety days the prune used to allow. The window is the
  // only bound left.
  {
    static uint32_t days[STREAK_WINDOW_DAYS];
    for (uint16_t i = 0; i < STREAK_WINDOW_DAYS; ++i) days[i] = 3600;
    assert(streakLength(days, STREAK_WINDOW_DAYS) == STREAK_WINDOW_DAYS);
    assert(STREAK_WINDOW_DAYS > 365);
    // A day under the floor still ends it, wherever it falls.
    days[120] = STREAK_MIN_SECONDS - 1;
    assert(streakLength(days, STREAK_WINDOW_DAYS) == 120);
  }

  // The two rules /focus.json shares with every add-on and shortcut that reads
  // it, pinned here so the cube and its consumers cannot drift apart on either.
  {
    // Enforcement is on only while a work timer is genuinely running: not when
    // there is no timer, not when it is paused (the owner stepped away), and not
    // on a break (time the product is handing back).
    assert(focusEnforcementActive(true, false, false));
    assert(!focusEnforcementActive(false, false, false));
    assert(!focusEnforcementActive(true, true, false));
    assert(!focusEnforcementActive(true, false, true));
    assert(!focusEnforcementActive(true, true, true));

    // The token compare admits the exact token and nothing else. The property
    // that matters most: an unset (empty) token admits no one, so a cube that
    // never generated one cannot be read by an empty ?token=.
    assert(focusTokenEquals("abc123def456ghij", "abc123def456ghij"));
    assert(!focusTokenEquals("abc123def456ghi", "abc123def456ghij"));    // short
    assert(!focusTokenEquals("abc123def456ghijk", "abc123def456ghij"));  // long
    assert(!focusTokenEquals("Abc123def456ghij", "abc123def456ghij"));   // 1 char
    assert(!focusTokenEquals("", ""));
    assert(!focusTokenEquals("anything", ""));
    assert(!focusTokenEquals("", "realtoken"));
    assert(!focusTokenEquals(nullptr, "realtoken"));
    assert(!focusTokenEquals("realtoken", nullptr));
  }

  // Framing records out of an import upload. Driven at every chunk size from 1
  // byte upwards, because the boundary is the whole risk: the browser splits
  // the file wherever it likes, and a split inside a quoted activity name is
  // the case that would survive every hand test and fail on a real export.
  {
    // Records the framer must survive: a brace and a quote inside an owner's
    // own activity name, an escaped backslash immediately before a quote (so
    // the quote really does close the string), and the export's own wrapping.
    const char* records[] = {
        "{\"v\":2,\"name\":\"Deep work\",\"crc\":\"AAAAAAAA\"}",
        "{\"v\":2,\"name\":\"{not structure}\",\"crc\":\"BBBBBBBB\"}",
        "{\"v\":2,\"name\":\"say \\\"hi\\\"\",\"crc\":\"CCCCCCCC\"}",
        "{\"v\":2,\"name\":\"back\\\\\",\"crc\":\"DDDDDDDD\"}",
    };
    const size_t recordCount = sizeof(records) / sizeof(records[0]);

    // The stream as handleJsonExport writes it: one line, no newlines.
    std::string stream = "[";
    for (size_t i = 0; i < recordCount; ++i) {
      if (i) stream += ",";
      stream += records[i];
    }
    stream += "]";

    for (size_t chunk = 1; chunk <= stream.size(); ++chunk) {
      JsonObjectFramer framer;
      std::vector<std::string> found;
      std::string buffer;
      for (size_t at = 0; at < stream.size(); at += chunk) {
        const std::string piece = stream.substr(at, chunk);
        for (char c : piece) {
          switch (framer.feed(c)) {
            case FrameStep::Skip:
              break;
            case FrameStep::Begin:
              buffer = std::string(1, c);
              break;
            case FrameStep::Inside:
              buffer += c;
              break;
            case FrameStep::End:
              buffer += c;
              found.push_back(buffer);
              buffer.clear();
              break;
          }
        }
      }
      assert(found.size() == recordCount);
      for (size_t i = 0; i < recordCount; ++i) {
        assert(found[i] == records[i]);
      }
      // Nothing left half-read: every record the stream contained came out.
      assert(buffer.empty());
    }

    // Newline-delimited input has to frame identically - the store's own file
    // format is one record per line, and an owner may well hand that back.
    {
      JsonObjectFramer framer;
      int complete = 0;
      std::string lines;
      for (size_t i = 0; i < recordCount; ++i) {
        lines += records[i];
        lines += "\r\n";
      }
      for (char c : lines) {
        if (framer.feed(c) == FrameStep::End) ++complete;
      }
      assert(complete == static_cast<int>(recordCount));
    }

    // A record that never closes leaves the framer inside it rather than
    // emitting a truncated one. Connectivity's caller is what bounds the
    // buffer; the framer's job is only to never claim a record it did not see
    // the end of.
    {
      JsonObjectFramer framer;
      int complete = 0;
      for (char c : std::string("{\"v\":2,\"name\":\"unclosed")) {
        if (framer.feed(c) == FrameStep::End) ++complete;
      }
      assert(complete == 0);
      assert(framer.depth == 1);
      assert(framer.inString);
      // And reset really does clear it, so the next upload starts clean rather
      // than inheriting the last one's half-record.
      framer.reset();
      assert(framer.depth == 0 && !framer.inString && !framer.escaped);
    }

    // A brace outside any record is structure, not the start of one - so the
    // framer must not be fooled into opening a record by the export's brackets
    // or by trailing whitespace.
    {
      JsonObjectFramer framer;
      int complete = 0;
      for (char c : std::string("[ , \r\n ]")) {
        if (framer.feed(c) != FrameStep::Skip) ++complete;
      }
      assert(complete == 0);
    }
  }

  // -------------------------------------------------------------------------
  // Battery
  // -------------------------------------------------------------------------
  {
    // The median rejects the outlier a mean would carry. Eight honest reads
    // around 3850 and one wild conversion: the mean lands 100 mV low, which is
    // eleven points of charge on the curve below.
    uint16_t noisy[BATTERY_SAMPLE_READS] = {3851, 3849, 3850, 3852, 2900,
                                            3848, 3850, 3851, 3849};
    assert(medianMillivolts(noisy, BATTERY_SAMPLE_READS) == 3850);
    // Reordering the caller's array is the documented cost, not a surprise.
    assert(noisy[0] == 2900);

    uint16_t single[1] = {4000};
    assert(medianMillivolts(single, 1) == 4000);
    assert(medianMillivolts(nullptr, 4) == 0);
    assert(medianMillivolts(single, 0) == 0);
  }

  {
    // The curve is monotonic in the direction a cell actually discharges. This
    // is what the old straight line could not go wrong at and the table can:
    // one transposed pair would make the gauge climb as the cube emptied.
    for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
      assert(BATTERY_CURVE[i].millivolts < BATTERY_CURVE[i - 1].millivolts);
      assert(BATTERY_CURVE[i].percent < BATTERY_CURVE[i - 1].percent);
    }
    uint8_t previous = 0;
    for (uint16_t mv = 3200; mv <= 4300; ++mv) {
      const uint8_t percent = batteryPercentFor(mv);
      assert(percent >= previous);
      previous = percent;
    }

    // Both ends clamp rather than wrapping or extrapolating.
    assert(batteryPercentFor(4200) == 100);
    assert(batteryPercentFor(4500) == 100);
    assert(batteryPercentFor(3270) == 0);
    assert(batteryPercentFor(3000) == 0);
    assert(batteryPercentFor(0) == 0);

    // Table points land exactly on themselves.
    for (uint8_t i = 0; i < BATTERY_CURVE_POINTS; ++i) {
      assert(batteryPercentFor(BATTERY_CURVE[i].millivolts) ==
             BATTERY_CURVE[i].percent);
    }
    // And a point between two of them interpolates rather than stepping.
    assert(batteryPercentFor(3830) == 47);

    // The reason the table exists. The old map was
    // (v - 3.30) * 100 / 0.90, which reads 44% at 3.70 V - a cell holding
    // nearer fifteen, and about six hours of runtime that was never there.
    assert(batteryPercentFor(3700) <= 15);
    assert(batteryPercentFor(3700) >= 10);
  }

  {
    // The filter converges. Written on plain millivolts with a divide by 64
    // this loop would stall the moment the gap fell under 64 mV and the gauge
    // would sit permanently short of the truth.
    int32_t scaled = batteryScaled(3700);
    for (int i = 0; i < 2000; ++i) scaled = batteryFilterStep(scaled, 4000);
    assert(batteryFilteredMillivolts(scaled) == 4000);

    // And it is slow: one sample a second, so a step change takes minutes, not
    // the two seconds it would take to make the reading jump on screen again.
    scaled = batteryScaled(3700);
    for (int i = 0; i < 10; ++i) scaled = batteryFilterStep(scaled, 4000);
    assert(batteryFilteredMillivolts(scaled) < 3750);
  }

  {
    // Transmit sag is refused; a rise of the same size is not, because that is
    // a charger being connected and delaying it costs minutes of wrong answer.
    const int32_t settled = batteryScaled(3900);
    assert(!batterySampleUsable(settled, 3700, true, 0));
    assert(batterySampleUsable(settled, 3790, true, 0));
    assert(batterySampleUsable(settled, 4100, true, 0));
    // An unseeded filter takes whatever arrives - it has nothing to judge it
    // against, and that first sample is what seeds it.
    assert(batterySampleUsable(0, 3700, false, 0));

    // The escape valve. A rejection that would otherwise stand forever - the
    // bug this exists to close - is let through once it has stood for
    // BATTERY_STUCK_MS, on the reasoning that a real transmit sag never lasts
    // anywhere near that long.
    assert(!batterySampleUsable(settled, 3700, true, BATTERY_STUCK_MS - 1));
    assert(batterySampleUsable(settled, 3700, true, BATTERY_STUCK_MS));

    // And the escape valve is exactly what decides whether the filter is
    // reseeded outright rather than nudged - a stuck filter's history is not
    // worth stepping towards a sixty-fourth at a time.
    assert(batteryShouldReseed(false, 0));
    assert(!batteryShouldReseed(true, BATTERY_STUCK_MS - 1));
    assert(batteryShouldReseed(true, BATTERY_STUCK_MS));
  }

  {
    // Long breaks: owed on the Nth Pomodoro, never when switched off.
    assert(!longBreakDue(3, 4));
    assert(longBreakDue(4, 4));
    assert(longBreakDue(5, 4));
    assert(!longBreakDue(9, 0));
    // The idle guard and the hyperfocus nudge: zero minutes is off.
    assert(!idleGuardDue(UINT32_MAX, 0));
    assert(!idleGuardDue(90UL * 60000UL - 1UL, 90));
    assert(idleGuardDue(90UL * 60000UL, 90));
    // "Still on?" keeps the timer as it stood at the last touch or movement:
    // the 90 minutes nobody touched the cube are not work.
    assert(idleGuardKeptMs(150UL * 60000UL, 90UL * 60000UL) == 60UL * 60000UL);
    assert(idleGuardKeptMs(60UL * 60000UL, 90UL * 60000UL) == 0);
    assert(idleGuardKeptMs(0, 0) == 0);
    // The webhook posts a phase until one post of it is answered: at once on a
    // change, then every WEBHOOK_RETRY_MS after a failure, never again after
    // a success.
    assert(webhookPostDue("running", "", "", 0));
    assert(!webhookPostDue("running", "running", "running", 0));
    assert(!webhookPostDue("running", "idle", "running", WEBHOOK_RETRY_MS - 1));
    assert(webhookPostDue("running", "idle", "running", WEBHOOK_RETRY_MS));
    assert(webhookPostDue("complete", "idle", "running", 0));
    assert(!webhookPostDue(nullptr, "", "", WEBHOOK_RETRY_MS));
    assert(!hyperfocusDue(UINT32_MAX, 0));
    assert(hyperfocusDue(120UL * 60000UL, 120));
    // A browser's clock is taken only inside a sane window.
    assert(browserClockAcceptable(1798000000LL));
    assert(!browserClockAcceptable(0));
    assert(!browserClockAcceptable(BROWSER_CLOCK_EARLIEST - 1));
    assert(!browserClockAcceptable(BROWSER_CLOCK_LATEST));
    // The low-battery mark and the graceful close. No reading is not a low one,
    // and a charging cell is never low however it reads.
    assert(batteryLow(3700, 15, false));
    assert(!batteryLow(3700, 15, true));
    assert(!batteryLow(0, 0, false));
    assert(!batteryLow(3900, 21, false));
    // The standby mark waits until the cell is strictly below the line.
    assert(batteryLow(3700, 20, false));
    assert(!batteryMarkDue(3700, 20, false));
    assert(batteryMarkDue(3700, 19, false));
    assert(!batteryMarkDue(3700, 19, true));
    assert(!batteryMarkDue(0, 0, false));
    assert(batteryCritical(3440, false));
    assert(batteryCritical(BATTERY_CRITICAL_MV, false));
    assert(!batteryCritical(BATTERY_CRITICAL_MV + 1, false));
    assert(!batteryCritical(3440, true));
    assert(!batteryCritical(0, false));
  }

  {
    // Charging is inferred two ways. A sustained rise off the running minimum:
    assert(batteryChargingInferred(3920, 3890, BATTERY_CHARGE_RISE_MS));
    // ...but not one that has not been held long enough,
    assert(!batteryChargingInferred(3920, 3890, BATTERY_CHARGE_RISE_MS - 1));
    // ...nor one too small to be anything but the filter wandering.
    assert(!batteryChargingInferred(3900, 3890, BATTERY_CHARGE_RISE_MS * 4));
    // A cell at float voltage is charging or has just come off charge, and
    // either way it is full - so no rise is required to say so.
    assert(batteryChargingInferred(4180, 4180, 0));
    assert(!batteryChargingInferred(4140, 4140, 0));
  }

  {
    // The displayed figure never climbs while discharging, however the filter
    // wanders. This is most of what makes the gauge believable.
    assert(batteryDisplayPercent(70, 68, false, true) == 68);
    assert(batteryDisplayPercent(70, 72, false, true) == 70);
    // On charge it tracks freely in both directions.
    assert(batteryDisplayPercent(70, 72, true, true) == 72);
    // And the very first reading is taken as-is rather than clamped against
    // the zero the field was initialised to.
    assert(batteryDisplayPercent(0, 64, false, false) == 64);
    // While the filter settles from its seed it may rise: a seed pulled low by
    // the radio associating is not a figure to defend.
    assert(batteryDisplayPercent(60, 63, false, true, true) == 63);
    assert(batteryDisplayPercent(60, 63, false, true, false) == 60);
    // Three time constants of the filter, so it has closed 95% of the gap.
    assert(BATTERY_SETTLE_MS ==
           3UL * BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS);
  }

  {
    // Both edges of a charge, walked through the tracker the way updateBattery()
    // drives it. A discharging cell first: never charging, the reference
    // following it down.
    BatteryChargeState s;
    batteryChargeSeed(s, 3800, 0);
    uint32_t t = 0;
    for (uint16_t mv = 3800; mv >= 3760; mv -= 5) {
      t += 60000;
      assert(!batteryChargeStep(s, mv, t));
    }
    assert(s.referenceMv == 3760);

    // A charger: a sustained rise off that low is charging.
    const uint32_t lowAt = t;
    assert(!batteryChargeStep(s, 3790, lowAt + BATTERY_CHARGE_RISE_MS - 1));
    assert(batteryChargeStep(s, 3790, lowAt + BATTERY_CHARGE_RISE_MS));
    t = lowAt + BATTERY_CHARGE_RISE_MS;
    // It climbs to full and holds there at constant voltage.
    for (uint16_t mv = 3800; mv <= 4200; mv += 20) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    // Wander well inside the end threshold is still a charge.
    assert(batteryChargeStep(s, 4200 - BATTERY_CHARGE_END_DROP_MV + 1, t += 1000));

    // The cable comes out. This is the regression: the old test measured the
    // rise off the pre-charge low of 3760 mV and so said "charging" until the
    // cell got all the way back down there, hours later.
    assert(!batteryChargeStep(s, 4200 - BATTERY_CHARGE_END_DROP_MV, t += 1000));
    // ...and a cell that came off charge full, still sitting above float, is
    // not put straight back on charge by the float rule.
    for (uint16_t mv = 4165; mv >= 3700; mv -= 5) {
      t += 60000;
      assert(!batteryChargeStep(s, mv, t));
    }

    // Plugged in again later: the rise is measured from the new low.
    const uint32_t secondLow = t;
    assert(batteryChargeStep(s, 3700 + BATTERY_CHARGE_RISE_MV,
                             secondLow + BATTERY_CHARGE_RISE_MS));
  }

  {
    // A cube that boots already on a charger at full has no rise left to show,
    // which is what the float rule is for - until a charge has been seen to end.
    BatteryChargeState s;
    batteryChargeSeed(s, 4190, 0);
    assert(batteryChargeStep(s, 4190, 1000));
    // A stuck-filter reseed starts the tracker over, float rule included.
    assert(!batteryChargeStep(s, 4150, 2000));
    batteryChargeSeed(s, 4180, 3000);
    assert(batteryChargeStep(s, 4180, 4000));
    // Below float with no rise is never charging on its own.
    batteryChargeSeed(s, 4100, 0);
    assert(!batteryChargeStep(s, 4100, BATTERY_CHARGE_RISE_MS * 4));
  }

  {
    // Left on the charger after it finishes: the cell drifts down slowly and
    // is still on charge. The regression was "not charging" with the cable in.
    BatteryChargeState s;
    batteryChargeSeed(s, 4100, 0);
    uint32_t t = 0;
    for (uint16_t mv = 4100; mv <= 4200; mv += 10) {
      t += 60000;
      batteryChargeStep(s, mv, t);
    }
    assert(s.charging);
    // 1 mV a minute, 60 mV in all: past the old whole-charge drop, never past
    // the five-minute one.
    for (uint16_t mv = 4199; mv >= 4140; --mv) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    // Steady there, then the cable comes out: the filtered reading steps
    // down inside the window.
    for (int i = 0; i < 6; ++i) {
      t += 60000;
      assert(batteryChargeStep(s, 4140, t));
    }
    t += 60000;
    assert(batteryChargeStep(s, 4125, t));
    t += 60000;
    assert(!batteryChargeStep(s, 4140 - BATTERY_CHARGE_END_DROP_MV, t));
  }

  {
    // Unplugged too gently to show the step: the floor still ends it.
    BatteryChargeState s;
    batteryChargeSeed(s, 4190, 0);
    assert(batteryChargeStep(s, 4190, 1000));
    uint32_t t = 1000;
    for (uint16_t mv = 4189; mv >= BATTERY_CHARGE_HOLD_FLOOR_MV; --mv) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    assert(!batteryChargeStep(s, BATTERY_CHARGE_HOLD_FLOOR_MV - 1, t + 60000));
  }

  {
    // Below full the old rule stands: a charge mid-way ends on 30 mV under its
    // own peak, however slowly it gets there.
    BatteryChargeState s;
    batteryChargeSeed(s, 3800, 0);
    assert(batteryChargeStep(s, 3800 + BATTERY_CHARGE_RISE_MV, BATTERY_CHARGE_RISE_MS));
    uint32_t t = BATTERY_CHARGE_RISE_MS;
    assert(batteryChargeStep(s, 3900, t += 60000));
    for (uint16_t mv = 3899; mv > 3900 - BATTERY_CHARGE_END_DROP_MV; --mv) {
      t += 600000;
      assert(batteryChargeStep(s, mv, t));
    }
    assert(!batteryChargeStep(s, 3900 - BATTERY_CHARGE_END_DROP_MV, t + 600000));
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

  {
    // The fractional curve agrees with the whole one at every point and in
    // between, and is clamped at both ends.
    for (uint16_t mv = 3200; mv <= 4250; ++mv) {
      const uint16_t centi = batteryCentiPercentFor(batteryScaled(mv));
      assert(centi / 100 == batteryPercentFor(mv));
    }
    assert(batteryCentiPercentFor(batteryScaled(4300)) == 10000);
    assert(batteryCentiPercentFor(batteryScaled(3000)) == 0);
    // A sixty-fourth of a millivolt moves it, which a whole point never could.
    assert(batteryCentiPercentFor(batteryScaled(3830)) <
           batteryCentiPercentFor(batteryScaled(3830) + 512));
  }

  {
    // Load classes: settling inside the filter's lag, then dim or lit.
    assert(batteryLoadFor(30, 0) == BatteryLoad::Settling);
    assert(batteryLoadFor(30, BATTERY_LOAD_SETTLE_MS - 1) == BatteryLoad::Settling);
    assert(batteryLoadFor(30, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Dim);
    assert(batteryLoadFor(BATTERY_LOAD_DIM_MAX, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Dim);
    assert(batteryLoadFor(BATTERY_LOAD_DIM_MAX + 1, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Lit);
    // Every preset's timer level counts as dim, so a Pomodoro is one class.
    for (uint8_t i = 0; i < POWER_PRESET_COUNT; ++i) {
      assert(POWER_PRESETS[i].values.timerBrightness <= BATTERY_LOAD_DIM_MAX);
    }
  }

  {
    // Too little to say anything: no anchors, too few, too short a span, a
    // level or rising cell.
    assert(batteryMeasuredDrain(nullptr, 0).centiPerHour == 0);
    BatteryAnchor a[BATTERY_ANCHOR_SLOTS];
    for (uint8_t i = 0; i < 9; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(8000 - i * 10), 0};
    assert(batteryMeasuredDrain(a, 9).centiPerHour == 0);  // eight minutes
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, 8000, 0};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(5000 + i * 5), 0};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
    // Settling anchors vote for nothing, however many there are.
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(8000 - i * 9), 2};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
  }

  {
    // A clean 5.5 %/h fall, a minute apart, reads back as 550.
    BatteryAnchor a[BATTERY_ANCHOR_SLOTS];
    for (uint8_t i = 0; i < 60; ++i) {
      a[i] = BatteryAnchor{1000 + i * 60000U, static_cast<uint16_t>(8000 - (i * 550) / 60), 0};
    }
    const BatteryDrain d = batteryMeasuredDrain(a, 60);
    assert(d.centiPerHour >= 540 && d.centiPerHour <= 560);
    assert(d.windowMs == 59UL * 60000UL);

    // Like for like: lit anchors sit 3 points lower under the extra load. A
    // slope across classes would see a sawtooth; within them the fall is the
    // same 5.5 %/h.
    for (uint8_t i = 0; i < 60; ++i) {
      const bool lit = (i / 7) % 2 == 1;
      a[i] = BatteryAnchor{1000 + i * 60000U,
                           static_cast<uint16_t>(8000 - (i * 550) / 60 - (lit ? 300 : 0)),
                           static_cast<uint8_t>(lit ? 1 : 0)};
    }
    const BatteryDrain mixed = batteryMeasuredDrain(a, 60);
    assert(mixed.centiPerHour >= 520 && mixed.centiPerHour <= 580);

    // A quarter of the anchors wildly wrong - a stuck reading, a reseed - and
    // the repeated median still answers from the rest.
    for (uint8_t i = 0; i < 60; ++i) {
      a[i] = BatteryAnchor{1000 + i * 60000U, static_cast<uint16_t>(8000 - (i * 550) / 60), 0};
      if (i % 4 == 1) a[i].centiPercent = static_cast<uint16_t>(a[i].centiPercent - 1500);
    }
    const BatteryDrain robust = batteryMeasuredDrain(a, 60);
    assert(robust.centiPerHour >= 500 && robust.centiPerHour <= 600);
  }

  {
    // The regression this replaced the whole-point median for. Linear drains
    // from 2.5 to 12 %/h with read noise of up to half a point either way: the
    // estimate must be within 30% of the truth by twenty minutes (half an hour
    // at the slowest) and stay there for four hours. The old estimator, on the same drains, never came within 30% in
    // eight hours at 4-8 %/h and gave no figure at all at 2.5.
    const uint32_t drains[] = {250, 400, 550, 800, 1200};
    for (uint32_t drain : drains) {
      BatteryAnchor ring[BATTERY_ANCHOR_SLOTS];
      uint8_t head = 0, count = 0;
      uint32_t seed = 12345u + drain;
      for (uint32_t minute = 0; minute <= 240; ++minute) {
        seed = seed * 1103515245u + 12345u;
        const int32_t noise = static_cast<int32_t>((seed >> 16) % 101) - 50;
        const int32_t truth = 8000 - static_cast<int32_t>((minute * drain) / 60);
        ring[head] = BatteryAnchor{minute * 60000U + 7, static_cast<uint16_t>(truth + noise), 0};
        head = static_cast<uint8_t>((head + 1) % BATTERY_ANCHOR_SLOTS);
        if (count < BATTERY_ANCHOR_SLOTS) ++count;
        BatteryAnchor ordered[BATTERY_ANCHOR_SLOTS];
        const uint8_t oldest = count < BATTERY_ANCHOR_SLOTS ? 0 : head;
        for (uint8_t i = 0; i < count; ++i) ordered[i] = ring[(oldest + i) % BATTERY_ANCHOR_SLOTS];
        const BatteryDrain d = batteryMeasuredDrain(ordered, count);
        // The slowest drain moves less in twenty minutes than the noise
        // does, so it is held to half an hour; the learned prior answers
        // before then on a cube that has run before.
        if (minute < (drain < 400 ? 30u : 20u)) continue;
        assert(d.centiPerHour > 0);
        const uint16_t shown = batteryMinutesAt(static_cast<uint32_t>(truth), d.centiPerHour);
        const uint32_t real = static_cast<uint32_t>(truth) * 60u / drain;
        assert(shown * 10u >= real * 7u && shown * 10u <= real * 13u);
      }
    }
  }

  {
    // Blending: the prior answers alone, gives way as the window grows, and
    // a measured window of half an hour stands alone.
    const BatteryRate none = batteryBlendedRate(BatteryDrain{0, 0}, 0);
    assert(none.centiPerHour == 0 && none.source == BatteryEstimateSource::None);
    const BatteryRate learned = batteryBlendedRate(BatteryDrain{0, 0}, 500);
    assert(learned.centiPerHour == 500 && learned.source == BatteryEstimateSource::Learned);
    // An implausible prior is ignored rather than quoted.
    assert(batteryBlendedRate(BatteryDrain{0, 0}, 5).source == BatteryEstimateSource::None);
    const BatteryRate half = batteryBlendedRate(BatteryDrain{700, BATTERY_BLEND_FULL_MS / 2}, 500);
    assert(half.centiPerHour == 600 && half.source == BatteryEstimateSource::Measured);
    const BatteryRate full = batteryBlendedRate(BatteryDrain{700, BATTERY_BLEND_FULL_MS}, 500);
    assert(full.centiPerHour == 700);
    assert(batteryBlendedRate(BatteryDrain{700, 60000}, 0).centiPerHour == 700);

    assert(batteryMinutesAt(5000, 0) == 0);
    assert(batteryMinutesAt(5000, 500) == 600);
    assert(batteryMinutesAt(5, 6000) == 1);  // seconds left still reads as time
    assert(batteryMinutesAt(10000, BATTERY_DRAIN_MIN) == BATTERY_ESTIMATE_MAX_MINUTES);
    // Never counted from more than the held figure shows.
    assert(batteryRemainingCenti(1580, 14) == 1499);
    assert(batteryRemainingCenti(1420, 14) == 1420);

    // Learning a quarter at a time; the first measurement whole; nonsense refused.
    assert(batteryLearnStep(0, 600) == 600);
    assert(batteryLearnStep(500, 900) == 600);
    assert(batteryLearnStep(500, 1) == 500);
    assert(batteryLearnStep(500, 99999) == 500);
    assert(batteryProfileFor(0) == 0 && batteryProfileFor(2) == 2);
    assert(batteryProfileFor(PRESET_CUSTOM) == BATTERY_PROFILE_COUNT - 1);
  }

  {
    // The discharge log. Opens off charge at 90% or more with a clock.
    BatteryRunLog log{};
    assert(batteryRunStep(log, false, false, 95, 1, 0) == BatteryRunEvent::None);   // no clock
    assert(batteryRunStep(log, false, false, 80, 1, 1000) == BatteryRunEvent::None);  // too low
    assert(batteryRunStep(log, true, false, 99, 1, 1000) == BatteryRunEvent::None);   // charging
    assert(batteryRunStep(log, false, false, 98, 1, 1000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 60, 1, 1000 + 30000) == BatteryRunEvent::Progress);
    assert(batteryRunStep(log, false, false, 60, 1, 0) == BatteryRunEvent::None);  // clock lost
    assert(batteryRunStep(log, false, false, 12, 1, 1000 + 63600) == BatteryRunEvent::Progress);
    // A charge closes it, at the last sighting.
    assert(batteryRunStep(log, true, false, 12, 1, 1000 + 70000) == BatteryRunEvent::Closed);
    assert(log.runStart == 0 && log.lastSeconds == 63600 && log.lastFrom == 98 &&
           log.lastTo == 12 && log.lastProfile == 1);
    // The critical line closes it too.
    assert(batteryRunStep(log, false, false, 100, 0, 200000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, true, 3, 0, 200000 + 72000) == BatteryRunEvent::Closed);
    assert(log.lastSeconds == 72000 && log.lastTo == 3 && log.lastProfile == 0);
    // A run shorter than half an hour is not a run, and leaves the last one.
    assert(batteryRunStep(log, false, false, 99, 2, 300000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 97, 2, 300600) == BatteryRunEvent::Progress);
    assert(batteryRunStep(log, true, false, 97, 2, 300700) == BatteryRunEvent::Closed);
    assert(log.lastSeconds == 72000);
    // A clock that went backwards past the start drops the run.
    assert(batteryRunStep(log, false, false, 99, 2, 400000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 98, 2, 100) == BatteryRunEvent::Closed);
    assert(log.runStart == 0 && log.lastSeconds == 72000);

    // Power lost with a run open closes it where it was last seen.
    assert(batteryRunStep(log, false, false, 99, 1, 500000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 40, 1, 500000 + 40000) == BatteryRunEvent::Progress);
    assert(batteryRunPowerLost(log));
    assert(log.runStart == 0 && log.lastSeconds == 40000 && log.lastTo == 40);
    assert(!batteryRunPowerLost(log));

    // Validation of what comes back from flash.
    BatteryRunLog bad{};
    bad.runStart = 500; bad.runSeen = 100; bad.runFrom = 99;
    bad.lastSeconds = 60; bad.lastFrom = 90; bad.lastTo = 10;
    batteryRunValidate(bad);
    assert(bad.runStart == 0 && bad.lastSeconds == 0);
    BatteryRunLog good = log;
    batteryRunValidate(good);
    assert(good.lastSeconds == 40000);

    BatteryLearning learning{};
    learning.version = 9;
    learning.drain[0] = 550;
    learning.drain[1] = 3;       // implausible
    learning.drain[2] = 60000;   // implausible
    batteryLearningValidate(learning);
    assert(learning.version == BATTERY_LEARNING_VERSION);
    assert(learning.drain[0] == 550 && learning.drain[1] == 0 && learning.drain[2] == 0);
  }

  {
    // The browser's three states follow the glass's two predicates exactly.
    assert(batteryLevelFor(3900, 60, false) == BatteryLevel::Fine);
    assert(batteryLevelFor(3720, BATTERY_LOW_PERCENT, false) == BatteryLevel::Low);
    assert(batteryLevelFor(3720, BATTERY_LOW_PERCENT + 1, false) == BatteryLevel::Fine);
    assert(batteryLevelFor(BATTERY_CRITICAL_MV, 2, false) == BatteryLevel::Critical);
    // Charging, or no cell at all, is never a warning.
    assert(batteryLevelFor(BATTERY_CRITICAL_MV, 2, true) == BatteryLevel::Fine);
    assert(batteryLevelFor(0, 0, false) == BatteryLevel::Fine);
    assert(strcmp(batteryLevelCode(BatteryLevel::Low), "low") == 0);
    assert(strcmp(batteryLevelCode(BatteryLevel::Critical), "critical") == 0);
    assert(strcmp(batteryLevelCode(BatteryLevel::Fine), "fine") == 0);

    char chip[BATTERY_WEB_TEXT_SIZE];
    batteryChipText(BatteryLevel::Fine, 60, 300, chip, sizeof(chip));
    assert(chip[0] == '\0');
    batteryChipText(BatteryLevel::Low, 14, 120, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 14% \xC2\xB7 about 2 hours") == 0);
    batteryChipText(BatteryLevel::Low, 14, 0, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 14%") == 0);
    batteryChipText(BatteryLevel::Low, 4, 6, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 4% \xC2\xB7 under 10 minutes") == 0);
    batteryChipText(BatteryLevel::Critical, 3, 6, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 3% \xC2\xB7 closing soon") == 0);
    // The widest it can be still fits whole.
    batteryChipText(BatteryLevel::Low, 100, 89, chip, sizeof(chip));
    assert(strlen(chip) + 1 < sizeof(chip));

    char run[BATTERY_RUN_TEXT_SIZE];
    batteryRunLengthText(63600, run, sizeof(run));
    assert(strcmp(run, "17 h 40 m") == 0);
    batteryRunLengthText(1800, run, sizeof(run));
    assert(strcmp(run, "30 m") == 0);
    batteryRunLengthText(BATTERY_RUN_MAX_SECONDS, run, sizeof(run));
    assert(strcmp(run, "336 h 0 m") == 0);
  }

  {
    char text[BATTERY_TEXT_SIZE];
    batteryRemainingText(0, true, text, sizeof(text));
    assert(strcmp(text, "Charging") == 0);
    // Charging outranks a stale slope rather than quoting it.
    batteryRemainingText(300, true, text, sizeof(text));
    assert(strcmp(text, "Charging") == 0);
    batteryRemainingText(0, false, text, sizeof(text));
    assert(strcmp(text, "Estimating") == 0);
    batteryRemainingText(6, false, text, sizeof(text));
    assert(strcmp(text, "Under 10 minutes") == 0);
    batteryRemainingText(45, false, text, sizeof(text));
    assert(strcmp(text, "About 45 minutes") == 0);
    batteryRemainingText(89, false, text, sizeof(text));
    assert(strcmp(text, "About 89 minutes") == 0);
    batteryRemainingText(90, false, text, sizeof(text));
    assert(strcmp(text, "About 2 hours") == 0);
    batteryRemainingText(540, false, text, sizeof(text));
    assert(strcmp(text, "About 9 hours") == 0);
    // The widest wording the buffer has to hold, at the cap.
    batteryRemainingText(BATTERY_ESTIMATE_MAX_MINUTES, false, text,
                         sizeof(text));
    assert(strlen(text) < BATTERY_TEXT_SIZE);
    // A null destination is ignored rather than dereferenced.
    batteryRemainingText(45, false, nullptr, sizeof(text));

    // The menu entry (A50): time left leads once there is an estimate, and
    // the percentage leads when there is none to lead with.
    char line[BATTERY_MENU_TEXT_SIZE];
    batteryMenuText(64, 200, false, line, sizeof(line));
    assert(strcmp(line, "About 3 hours / 64%") == 0);
    batteryMenuText(8, 6, false, line, sizeof(line));
    assert(strcmp(line, "Under 10 minutes / 8%") == 0);
    batteryMenuText(64, 0, false, line, sizeof(line));
    assert(strcmp(line, "64% / Estimating") == 0);
    batteryMenuText(64, 200, true, line, sizeof(line));
    assert(strcmp(line, "64% / Charging") == 0);
    // The widest it can be, which scripts/check_layout.py samples as
    // "About 89 minutes / 100%" and the buffer has to hold whole.
    batteryMenuText(100, 89, false, line, sizeof(line));
    assert(strcmp(line, "About 89 minutes / 100%") == 0);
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
    // Each finish its own light (DESIGN.md 11a): work rings three pulses, a
    // break one long swell, the same three seconds, so the reminder ring and
    // everything after the bell are phased as before.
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
      assert(workRises == COMPLETION_PULSES && breakRises == 1);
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

    // A cube on an older layout keeps its own proportion, within a day.
    assert(migratedScreenOffSeconds(900UL) == 3600UL);
    assert(migratedScreenOffSeconds(86400UL) == 86400UL);
    // Schema 15's own presets are recognised so they can be moved by name, and
    // its shipped default is the Balanced one.
    for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPresetV15(POWER_PRESETS_V15[index]) == index);
    }
    const PowerSettingsV15 shippedV15 = {60, 3, 12, 60, 900UL, 3600UL};
    assert(matchPowerPresetV15(shippedV15) == 1);
    const PowerSettingsV15 typedV15 = {60, 3, 12, 60, 901UL, 3600UL};
    assert(matchPowerPresetV15(typedV15) == PRESET_CUSTOM);
  }

  // -------------------------------------------------------------------------
  // Named settings groups
  // -------------------------------------------------------------------------
  {
    // Every preset resolves back to itself. This is what lets the browser store
    // nothing: the page reads the name off the fields it already had.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPreset(POWER_PRESETS[index].values) == index);
    }
    for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
      assert(matchDeskPreset(DESK_PRESETS[index].values) == index);
    }
    for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
      assert(matchReminderCadence(REMINDER_CADENCES[index].intervalMinutes) ==
             index);
    }

    // The middle entry is the shipped configuration exactly, so a cube that has
    // never been configured reads as Balanced rather than as Custom. These are
    // ConfigStore::factoryDefaults(); if that file moves a default, this fails
    // rather than the owner quietly losing the name for their settings.
    const PowerSettings shippedPower = {60, 3, 30, 60, 120UL, 600UL, 3600UL};
    assert(matchPowerPreset(shippedPower) == 1);
    // Balanced's timer level is the one the owner's bench read at a glance
    // across a desk (HARDWARE_TEST_PLAN.md 5.8), and the levels rise down the
    // list, so Brightest is never dimmer than Balanced.
    assert(POWER_PRESETS[1].values.timerBrightness == 30);
    for (uint8_t index = 1; index < POWER_PRESET_COUNT; ++index) {
      assert(POWER_PRESETS[index].values.timerBrightness >
             POWER_PRESETS[index - 1].values.timerBrightness);
    }
    // Schema 18's presets are recognised by name so the schema-19 step can
    // move them, and differ from today's in the timer level alone - so moving
    // one changes nothing else the owner chose. The old Balanced is the 12
    // every cube up to this release shipped with.
    for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPresetV18(POWER_PRESETS_V18[index]) == index);
      assert(matchPowerPreset(POWER_PRESETS_V18[index]) == PRESET_CUSTOM);
      PowerSettings moved = POWER_PRESETS_V18[index];
      moved.timerBrightness = legacyPowerPresetValues(index).timerBrightness;
      assert(powerSettingsEqual(moved, legacyPowerPresetValues(index)));
    }
    // Three names now. The four old ones land on the same name, and the
    // retired Brighter screen on the figures 1.0.0 gave it - which read as
    // Custom, as any hand-set screen does, rather than as its neighbour.
    assert(powerSettingsEqual(legacyPowerPresetValues(0), POWER_PRESETS[0].values));
    assert(powerSettingsEqual(legacyPowerPresetValues(1), POWER_PRESETS[1].values));
    assert(powerSettingsEqual(legacyPowerPresetValues(2), POWER_BRIGHTER_SCREEN_1_0));
    assert(matchPowerPreset(POWER_BRIGHTER_SCREEN_1_0) == PRESET_CUSTOM);
    assert(powerSettingsEqual(legacyPowerPresetValues(3), POWER_PRESETS[2].values));
    assert(strcmp(POWER_PRESETS[2].name, "Brightest") == 0);
    const PowerSettings oldBalanced = {60, 3, 12, 60, 120UL, 600UL, 3600UL};
    assert(matchPowerPresetV18(oldBalanced) == 1);
    // An owner who chose 12 with anything else of their own is left alone.
    const PowerSettings ownTwelve = {60, 3, 12, 90, 120UL, 600UL, 3600UL};
    assert(matchPowerPresetV18(ownTwelve) == PRESET_CUSTOM);
    // Today's presets are not mistaken for schema 18's, so the step cannot
    // fire twice on a cube the schema-16 step has already moved.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPresetV18(POWER_PRESETS[index].values) == PRESET_CUSTOM);
    }
    const DeskSettings shippedDesk = {3, 800};
    assert(matchDeskPreset(shippedDesk) == 1);
    // The reminder intervals a migration fills are Regular. A new cube's
    // hydration pre-fill (HYDRATION_FIRST_BOOT_MINUTES) departs from them until
    // the named rhythms are re-staggered around it.
    // Regular is what a new cube ships with: the migration table with the
    // drink at HYDRATION_FIRST_BOOT_MINUTES rather than an hour (A62).
    {
      uint16_t firstBoot[LIFE_SUPPORT_FIXED_KINDS];
      for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
        firstBoot[kind] = LIFE_SUPPORT_DEFAULT_MINUTES[kind];
      }
      firstBoot[lifeSupportIndex(LifeSupportKind::Hydration)] =
          HYDRATION_FIRST_BOOT_MINUTES;
      assert(matchReminderCadence(firstBoot) == 1);
      // The old Regular is an owner's own figures now, and reads Custom.
      assert(matchReminderCadence(LIFE_SUPPORT_DEFAULT_MINUTES) ==
             PRESET_CUSTOM);
    }

    // One field moved by hand is Custom, not the nearest neighbour. The page
    // opens its Advanced block on this and says so.
    PowerSettings edited = POWER_PRESETS[1].values;
    edited.activeBrightness = 137;
    assert(matchPowerPreset(edited) == PRESET_CUSTOM);
    DeskSettings nudged = DESK_PRESETS[1].values;
    nudged.stableOrientationMs = 1234;
    assert(matchDeskPreset(nudged) == PRESET_CUSTOM);

    // Every value sits inside the range the save path clamps to, or a preset
    // would be altered on the way in and never match itself again. The bounds
    // are ConfigStore::validate()'s, mirrored by the form's min and max.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      const PowerSettings& v = POWER_PRESETS[index].values;
      assert(v.activeBrightness >= 10 && v.activeBrightness <= 255);
      assert(v.standbyBrightness >= 1 && v.standbyBrightness <= 50);
      assert(v.timerBrightness >= 1 && v.timerBrightness <= 50);
      assert(v.timerDimAfterSeconds >= 15 && v.timerDimAfterSeconds <= 900);
      assert(v.dimAfterSeconds >= 60UL && v.dimAfterSeconds <= 86400UL);
      // validate() raises the sleep delay to the dim delay whenever it is set
      // below it, so a preset that broke this would not survive its own save.
      assert(v.deepSleepAfterSeconds >= v.dimAfterSeconds);
      // The off delay sits between the dim and the sleep, as validate()
      // holds it: zero, or no sooner than the dim and no later than a day.
      assert(v.screenOffAfterSeconds == 0 ||
             (v.screenOffAfterSeconds >= v.dimAfterSeconds &&
              v.screenOffAfterSeconds <= 86400UL));
      assert(v.deepSleepAfterSeconds >= v.screenOffAfterSeconds);
      assert(v.deepSleepAfterSeconds <= 604800UL);
      // And neither dim may outrank the level it is dimming from, or
      // phaseBrightness() clamps it and the preset stops matching.
      assert(v.standbyBrightness < v.activeBrightness);
      assert(v.timerBrightness < v.activeBrightness);
    }
    for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
      const DeskSettings& v = DESK_PRESETS[index].values;
      assert(v.provisionalSeconds >= 2 && v.provisionalSeconds <= 60);
      assert(v.stableOrientationMs >= 300 && v.stableOrientationMs <= 5000);
    }
    for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
      for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
        const uint16_t minutes = REMINDER_CADENCES[index].intervalMinutes[kind];
        // One rather than zero: zero is "not set", which is the manual
        // reminder's shipped state and never a rhythm the product offers.
        assert(minutes >= 1 && minutes <= LIFE_SUPPORT_MAX_MINUTES);
      }
    }
  }

  // -------------------------------------------------------------------------
  // Which control the owner moved
  // -------------------------------------------------------------------------
  {
    // Moving the row wins: the numbers that arrived with it are the ones it was
    // chosen to replace. This is the case that used to make a preset appear to
    // do nothing at all.
    assert(presetChosen(0, 1, POWER_PRESET_COUNT));
    assert(presetChosen(2, 1, POWER_PRESET_COUNT));
    // An old page's Brightest, the fourth row, is not a row any more.
    assert(!presetChosen(3, 1, POWER_PRESET_COUNT));

    // Leaving it alone does not: the numbers underneath are then the intent,
    // which is how an edit under Advanced survives a save.
    assert(!presetChosen(1, 1, POWER_PRESET_COUNT));

    // A page showing Custom checks no row at all, so nothing is posted and the
    // fallback arrives on both sides. That is the untouched Custom case, and it
    // must read as untouched rather than as a choice.
    assert(!presetChosen(PRESET_CUSTOM, PRESET_CUSTOM, POWER_PRESET_COUNT));

    // Coming off Custom by picking a row is a choice.
    assert(presetChosen(2, PRESET_CUSTOM, POWER_PRESET_COUNT));

    // Nothing out of range is ever a choice, whatever it is compared against -
    // a posted index the table does not have would otherwise index past it.
    assert(!presetChosen(PRESET_CUSTOM, 1, POWER_PRESET_COUNT));
    assert(!presetChosen(POWER_PRESET_COUNT, 1, POWER_PRESET_COUNT));
    assert(!presetChosen(-1, 1, POWER_PRESET_COUNT));

    // The same rule serves the shorter tables.
    assert(presetChosen(0, 2, DESK_PRESET_COUNT));
    assert(!presetChosen(DESK_PRESET_COUNT, 0, DESK_PRESET_COUNT));
    assert(presetChosen(2, 1, REMINDER_CADENCE_COUNT));
    assert(!presetChosen(REMINDER_CADENCE_COUNT, 1, REMINDER_CADENCE_COUNT));
  }

  // -------------------------------------------------------------------------
  // The menu ring's touch zones
  // -------------------------------------------------------------------------
  {
    // The menu's own radii, from Theme.h. The band that is TOUCHED reaches a
    // whole band's depth further in than the band that is drawn: entries are
    // selected from r 72 outwards, the fills are painted from r 94 outwards,
    // and the middle - which acts - is everything inside 72.
    const int16_t touchInner = 72, outer = 116, drawnInner = 94;

    // Straight up from the centre, out through both zones.
    assert(ringTouchZone(0, 0, touchInner, outer) == RingTouch::Press);
    assert(ringTouchZone(0, -71, touchInner, outer) == RingTouch::Press);
    assert(ringTouchZone(0, -72, touchInner, outer) == RingTouch::Band);
    assert(ringTouchZone(0, -116, touchInner, outer) == RingTouch::Band);
    assert(ringTouchZone(0, -117, touchInner, outer) == RingTouch::Outside);
    // The extension is the point of the whole arrangement: every pixel between
    // where the touched band starts and where the drawn one does must select,
    // not press. This is the assertion that a finger falling short of a
    // segment gets that segment rather than acting on the last one.
    for (int16_t r = touchInner; r < drawnInner; ++r) {
      assert(ringTouchZone(0, -r, touchInner, outer) == RingTouch::Band);
      assert(ringTouchZone(r, 0, touchInner, outer) == RingTouch::Band);
    }
    // And it is one drawn band deep, so the reach is not a number someone
    // picked twice: 116 - 94 is 22, and 94 - 72 is 22.
    assert(drawnInner - touchInner == outer - drawnInner);
    // The zones are radial, so a diagonal at the same distance answers the
    // same thing: 50, 50 is r = 70.7, inside the middle; 60, 60 is r = 84.9,
    // in the extension and so on the band. A square test would get both wrong.
    assert(ringTouchZone(50, 50, touchInner, outer) == RingTouch::Press);
    assert(ringTouchZone(60, 60, touchInner, outer) == RingTouch::Band);

    // A wedge is in line with its own segment all the way in. Twelve o'clock
    // at the drawn band and twelve o'clock deep in the extension must both be
    // segment zero, or the wedges would fan away from the fills they belong to.
    assert(ringSegmentIndex(0, -105, 12) == ringSegmentIndex(0, -75, 12));
    assert(ringSegmentIndex(105, 0, 12) == ringSegmentIndex(75, 0, 12));

    // Segment zero is CENTRED on twelve, not starting there - so straight up,
    // and a little either side of straight up, are all segment zero. If this
    // ever comes back as 11 or 1, every tap on the ring is half a segment out.
    const uint8_t segments = 12;
    assert(ringSegmentIndex(0, -105, segments) == 0);
    assert(ringSegmentIndex(-8, -105, segments) == 0);
    assert(ringSegmentIndex(8, -105, segments) == 0);
    // Clockwise from there, one segment at a time. Three o'clock is a quarter
    // of the way round, which with twelve segments is exactly segment three.
    assert(ringSegmentIndex(105, 0, segments) == 3);
    assert(ringSegmentIndex(0, 105, segments) == 6);
    assert(ringSegmentIndex(-105, 0, segments) == 9);
    // The last segment, anticlockwise of twelve: its centre is at -30 degrees,
    // which is where 105 px puts (-52, -91). Note that (-14, -104) is only 8
    // degrees off twelve and so is still segment ZERO - segment zero straddles
    // twelve, and half of it lies anticlockwise of it.
    assert(ringSegmentIndex(-52, -91, segments) == 11);
    assert(ringSegmentIndex(-14, -104, segments) == 0);
    // Every direction answers a segment that exists, and each of the twelve is
    // reachable - a mapping that skipped one would leave an entry that cannot
    // be selected at all.
    bool seen[12] = {};
    for (int degrees = 0; degrees < 360; ++degrees) {
      const float radians = static_cast<float>(degrees) * 0.0174532925f;
      const int32_t dx = static_cast<int32_t>(sinf(radians) * 105.0f);
      const int32_t dy = static_cast<int32_t>(-cosf(radians) * 105.0f);
      const uint8_t index = ringSegmentIndex(dx, dy, segments);
      assert(index < segments);
      seen[index] = true;
    }
    for (uint8_t i = 0; i < segments; ++i) assert(seen[i]);

    // The fourteen-segment ring this replaced, so the mapping is not quietly
    // tied to one count: twelve o'clock is still segment zero, and six
    // o'clock - which is 7.5 segments round, comfortably inside one - is seven.
    // A quarter turn is deliberately NOT asserted here: at 25.71 degrees a
    // segment, three o'clock falls exactly on the boundary between segments
    // three and four, and which side a float lands on is not a property worth
    // pinning down.
    assert(ringSegmentIndex(0, -105, 14) == 0);
    assert(ringSegmentIndex(0, 105, 14) == 7);
    // A degenerate ring answers zero rather than dividing by it.
    assert(ringSegmentIndex(0, -105, 0) == 0);
  }

  // The menu's order, entry by entry. Every switch in the firmware reads these
  // names, so this is the one place a reorder is written down - and the test
  // that a reorder has to be made on purpose.
  {
    assert(MENU_ENTRY_COUNT == T_MENU_SEGMENTS);
    // End session at twelve, Sleep now one clockwise of it.
    assert(MENU_END_SESSION == 0);
    assert(MENU_SLEEP == 1);
    assert(ringSegmentIndex(0, -105, T_MENU_SEGMENTS) == MENU_END_SESSION);
    const char* const expected[] = {
        "End session",   "Sleep now",      "Screen",     "Appearance",
        "Life support",  "WiFi status",    "WiFi password", "Battery status",
        "Storage",       "Device PIN",     "About",      "Today"};
    for (uint8_t i = 0; i < MENU_ENTRY_COUNT; ++i) {
      assert(strcmp(menuLabel(i), expected[i]) == 0);
    }
    assert(strcmp(menuLabel(MENU_ENTRY_COUNT), "") == 0);
    // The two network entries are neighbours, password clockwise of status.
    assert(MENU_WIFI_PASSWORD == MENU_WIFI_STATUS + 1);
    // Opening: Sleep with nothing running; Screen, never End session, with a
    // session running.
    assert(menuOpeningEntry(false) == MENU_SLEEP);
    assert(menuOpeningEntry(true) == MENU_SCREEN);
    assert(menuOpeningEntry(true) != MENU_END_SESSION);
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

  // ---- Batch B: history and export ------------------------------------------

  // D1. Hours to four places, rounded once per row from exact seconds. A
  // 25-minute Pomodoro used to export as 0.42 h, so a hundred of them summed to
  // 42.00 h against 41.67 h worked; at four places the drift over a hundred
  // rows stays under twenty seconds.
  {
    char text[24] = {};
    fixed4Text(1500, 3600, text, sizeof(text));
    assert(strcmp(text, "0.4167") == 0);
    fixed4Text(1500, 60, text, sizeof(text));
    assert(strcmp(text, "25.0000") == 0);
    fixed4Text(0, 3600, text, sizeof(text));
    assert(strcmp(text, "0.0000") == 0);
    fixed4Text(1, 3600, text, sizeof(text));
    assert(strcmp(text, "0.0003") == 0);
    fixed4Text(90061, 3600, text, sizeof(text));
    assert(strcmp(text, "25.0169") == 0);
    fixed4Text(59, 60, text, sizeof(text));
    assert(strcmp(text, "0.9833") == 0);
    double rowSum = 0.0;
    for (int i = 0; i < 100; ++i) {
      fixed4Text(1500, 3600, text, sizeof(text));
      rowSum += atof(text);
    }
    assert(fabs(rowSum - 100.0 * 1500.0 / 3600.0) < 0.01);
    // A zero unit cannot divide.
    fixed4Text(1500, 0, text, sizeof(text));
    assert(strcmp(text, "0.0000") == 0);
  }

  // D3, D4. The words a record carries for what kind of timer it was and how
  // it closed. An extension is its own mode so nothing tallies it as a
  // Pomodoro; owner choices read "ended" and "kept", never "interrupted".
  {
    assert(strcmp(timerModeName(true, true), "extension") == 0);
    assert(strcmp(timerModeName(true, false), "pomodoro") == 0);
    assert(strcmp(timerModeName(false, false), "open") == 0);
    assert(countsAsPomodoro("work", "pomodoro"));
    assert(!countsAsPomodoro("work", "extension"));
    assert(!countsAsPomodoro("break", "pomodoro"));
    assert(strcmp(timerOutcomeName(TimerOutcome::Completed), "completed") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Switched), "switched") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Ended), "ended") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Kept), "kept") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Interrupted), "interrupted") == 0);
    // The reader for lines written before version 3. An open timer the owner
    // ended was written "completed" then; it means "ended" now. Everything
    // else an old line says is kept as written, because nothing on it tells
    // an extension or a kept overtime apart from what it was filed as.
    assert(strcmp(recordStatusName(2, "open", "completed"), "ended") == 0);
    assert(strcmp(recordStatusName(2, "pomodoro", "completed"), "completed") == 0);
    assert(strcmp(recordStatusName(2, "open", "interrupted"), "interrupted") == 0);
    assert(strcmp(recordStatusName(0, "open", "completed"), "ended") == 0);
    assert(strcmp(recordStatusName(3, "open", "completed"), "completed") == 0);
    assert(strcmp(recordStatusName(3, "open", "kept"), "kept") == 0);
  }

  // D8. The offset column, and names that are never cut inside a character.
  {
    char text[12] = {};
    utcOffsetText(60, text, sizeof(text));
    assert(strcmp(text, "+01:00") == 0);
    utcOffsetText(-210, text, sizeof(text));
    assert(strcmp(text, "-03:30") == 0);
    utcOffsetText(345, text, sizeof(text));
    assert(strcmp(text, "+05:45") == 0);
    utcOffsetText(0, text, sizeof(text));
    assert(strcmp(text, "+00:00") == 0);
    // A corrupt record's figure is held to two hour digits, and the most
    // negative int32 neither overflows nor overruns the buffer.
    utcOffsetText(100000, text, sizeof(text));
    assert(strcmp(text, "+99:59") == 0);
    utcOffsetText(INT32_MIN, text, sizeof(text));
    assert(strcmp(text, "-99:59") == 0);
    assert(utcOffsetMinutesFor(1000 + 3600, 1000) == 60);
    assert(utcOffsetMinutesFor(1000 - 12600, 1000) == -210);

    // 23 ASCII bytes and then a two-byte e-acute: the old strlcpy kept the
    // first byte of the pair, leaving an invalid sequence at the end of every
    // export of the name.
    const char* name = "Client Aaaaaaaaaaaaaaaa\xC3\xA9t";
    assert(strlen(name) == 26);
    char copy[25] = {};
    utf8Copy(copy, name, sizeof(copy));
    assert(strlen(copy) == 23);
    assert(strcmp(copy, "Client Aaaaaaaaaaaaaaaa") == 0);
    // A whole character that fits is kept.
    utf8Copy(copy, "Caf\xC3\xA9", sizeof(copy));
    assert(strcmp(copy, "Caf\xC3\xA9") == 0);
    // A four-byte character straddling the limit goes as a whole.
    utf8Copy(copy, "aaaaaaaaaaaaaaaaaaaaaa\xF0\x9F\x8D\x85", sizeof(copy));
    assert(strlen(copy) == 22);
    assert(utf8FitLength("abc", 2) == 2);
    assert(utf8FitLength("", 5) == 0);
  }

  // D11, item 17. A timer's minutes split across local midnight, so work done
  // after midnight counts towards the new day and the streak.
  {
    const int64_t day = 20000;  // An arbitrary local day number.
    const int64_t midnight = day * 86400;
    assert(localDayOf(midnight) == day);
    assert(localDayOf(midnight - 1) == day - 1);
    assert(localDayOf(-1) == -1);
    // 23:40 plus 25 minutes: twenty before midnight, five after.
    struct Share { int32_t day; uint32_t seconds; };
    std::vector<Share> shares;
    forEachLocalDayShare(midnight - 1200, 1500, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 2);
    assert(shares[0].day == day - 1 && shares[0].seconds == 1200);
    assert(shares[1].day == day && shares[1].seconds == 300);
    // Inside one day, one share.
    shares.clear();
    forEachLocalDayShare(midnight + 3600, 1500, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 1 && shares[0].seconds == 1500);
    // A long open timer can span more than one midnight.
    shares.clear();
    forEachLocalDayShare(midnight - 60, 2 * 86400, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 3);
    assert(shares[0].seconds == 60 && shares[1].seconds == 86400 &&
           shares[2].seconds == 86400 - 60);
    // Nothing tracked, nothing shared.
    shares.clear();
    forEachLocalDayShare(midnight, 0, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.empty());
    // The dashboard's today: the part of a timer at or after a moment.
    assert(secondsAtOrAfter(1000, 500, 1200) == 300);
    assert(secondsAtOrAfter(1000, 500, 900) == 500);
    assert(secondsAtOrAfter(1000, 500, 1600) == 0);
  }

  // D12. The export mark is a position in the store rather than the newest
  // start time, so a record written while the clock was unset is behind the
  // mark once it has been exported, instead of "added since" for ever.
  {
    ExportMark mark{};
    assert(parseExportMark("P 3 1200 1767225600", mark));
    assert(mark.positional && mark.segment == 3 && mark.offset == 1200 &&
           mark.takenAt == 1767225600);
    char text[48] = {};
    exportMarkText(mark, text, sizeof(text));
    assert(strcmp(text, "P 3 1200 1767225600") == 0);
    assert(!afterExportMark(mark, 2, 99999));
    assert(!afterExportMark(mark, 3, 1199));
    assert(afterExportMark(mark, 3, 1200));
    assert(afterExportMark(mark, 4, 0));
    // The old mark was a bare start time. Read, never rewritten, until the
    // next export replaces it.
    ExportMark legacy{};
    assert(parseExportMark("1767225600", legacy));
    assert(!legacy.positional && legacy.legacyThrough == 1767225600);
    assert(!parseExportMark("", legacy));
    assert(!parseExportMark("P x", legacy));
  }

  // D9, item 21. A recovered timer that is already the newest record is not
  // written a second time.
  {
    assert(recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 2, 1000, 1500));
    assert(recoveredTimerAlreadyRecorded(7, 2, 1000, 1440, 7, 2, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 8, 2, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 3, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 2, 2000, 1500));
    // The checkpoint ran on past what the record holds: a different, later
    // timer on the same side with the clock unset.
    assert(!recoveredTimerAlreadyRecorded(7, 2, 0, 1600, 7, 2, 0, 1500));
  }

  // Item 4. The per-day, per-activity summary, keyed by name AND side so a
  // renamed side keeps its old client's hours apart.
  {
    struct Row { int32_t day; uint8_t side; std::string name; uint32_t work;
                 uint16_t pomodoros; uint16_t extensions; uint16_t unconfirmed; };
    std::vector<Row> out;
    auto emit = [&](const DaySummaryRow& r) {
      out.push_back({r.day, r.side, r.name, r.workSeconds, r.pomodoros,
                     r.extensions, r.unconfirmed});
    };
    DaySummaryTable<4> table;
    table.add(10, 2, "Client A", 1500, true, false, false, 0, emit);
    table.add(10, 1, "Admin", 600, false, false, false, 0, emit);
    table.add(10, 2, "Client A", 300, false, true, false, 0, emit);
    table.add(10, 2, "Client B", 900, false, false, true, 0, emit);
    table.flushBefore(10, emit);
    assert(out.empty());
    table.add(11, 2, "Client B", 60, false, false, false, 0, emit);
    table.flushBefore(11, emit);
    // Day 10, side order, then the order the names were seen.
    assert(out.size() == 3);
    assert(out[0].side == 1 && out[0].name == "Admin" && out[0].work == 600);
    assert(out[1].name == "Client A" && out[1].work == 1800 &&
           out[1].pomodoros == 1 && out[1].extensions == 1);
    assert(out[2].name == "Client B" && out[2].unconfirmed == 1);
    // A full table makes room by emitting its oldest day rather than dropping.
    table.add(12, 1, "x", 1, false, false, false, 0, emit);
    table.add(12, 3, "y", 1, false, false, false, 0, emit);
    table.add(12, 4, "z", 1, false, false, false, 0, emit);
    table.add(13, 1, "x", 1, false, false, false, 0, emit);
    assert(out.size() == 4 && out[3].day == 11);
    table.flushAll(emit);
    assert(out.size() == 8 && out[7].day == 13);
  }

  // Batch I. A late record joins its day's row rather than starting a second
  // one. The store is replayed: once to find the late days, once to total
  // them, once to stream the rest, so no more than a few days are ever held.
  {
    struct Row { int32_t day; uint8_t side; std::string name; uint32_t work;
                 uint16_t timers; uint16_t pomodoros; uint16_t unconfirmed; };
    struct Share { int32_t day; uint8_t side; const char* name; uint32_t seconds;
                   bool pomodoro; bool unconfirmed; };
    auto run = [](const std::vector<Share>& shares, auto& work,
                  std::vector<Row>& out) {
      out.clear();
      int replays = 0;
      auto replay = [&](auto&& onShare) {
        ++replays;
        for (const Share& s : shares) {
          onShare(DaySummaryShare{s.day, s.side, s.name, s.seconds, s.pomodoro,
                                  false, s.unconfirmed, 0});
        }
      };
      buildDaySummary(work, replay, [&](const DaySummaryRow& r) {
        out.push_back({r.day, r.side, r.name, r.workSeconds, r.timers,
                       r.pomodoros, r.unconfirmed});
      });
      return replays;
    };
    auto sorted = [](const std::vector<Row>& rows) {
      for (size_t i = 1; i < rows.size(); ++i) {
        if (rows[i].day < rows[i - 1].day) return false;
      }
      return true;
    };
    auto unique = [](const std::vector<Row>& rows) {
      for (size_t i = 0; i < rows.size(); ++i) {
        for (size_t j = i + 1; j < rows.size(); ++j) {
          if (rows[i].day == rows[j].day && rows[i].side == rows[j].side &&
              rows[i].name == rows[j].name) {
            return false;
          }
        }
      }
      return true;
    };
    auto total = [](const std::vector<Row>& rows) {
      uint32_t sum = 0;
      for (const Row& r : rows) sum += r.work;
      return sum;
    };
    std::vector<Row> out;

    // In order: two passes, nothing held back.
    {
      DaySummaryWork<4, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 100, true, false}, {11, 1, "A", 200, false, false},
          {12, 2, "B", 300, false, false}};
      assert(run(shares, work, out) == 2);
      assert(out.size() == 3 && sorted(out) && unique(out));
    }
    // Day 10 arrives again after days 11 to 13 were written out.
    {
      DaySummaryWork<4, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 100, true, false}, {11, 1, "A", 200, false, false},
          {12, 1, "A", 300, false, false}, {13, 2, "B", 50, false, false},
          {10, 1, "A", 40, false, true},  {10, 2, "B", 10, false, false},
          {14, 1, "A", 5, false, false}};
      assert(run(shares, work, out) == 3);
      assert(out.size() == 6 && sorted(out) && unique(out));
      assert(out[0].day == 10 && out[0].side == 1 && out[0].work == 140 &&
             out[0].timers == 2 && out[0].pomodoros == 1 &&
             out[0].unconfirmed == 1);
      assert(out[1].day == 10 && out[1].side == 2 && out[1].work == 10);
      assert(out[2].day == 11 && out[5].day == 14);
      assert(total(out) == 705);
    }
    // A full table writes out its oldest day to make room; a later row for
    // that day is late too, and is caught the same way.
    {
      DaySummaryWork<2, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 1, false, false}, {10, 2, "B", 2, false, false},
          {10, 3, "C", 4, false, false}, {10, 1, "A", 8, false, false},
          {11, 1, "A", 16, false, false}};
      run(shares, work, out);
      assert(out.size() == 4 && sorted(out) && unique(out));
      assert(out[0].day == 10 && out[0].name == "A" && out[0].work == 9);
      assert(total(out) == 31);
    }
    // More late rows than can be held: that day repeats as before, and not a
    // second is lost.
    {
      DaySummaryWork<4, 2> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 1, false, false}, {11, 1, "A", 2, false, false},
          {12, 1, "A", 4, false, false}, {13, 1, "A", 8, false, false},
          {10, 2, "B", 16, false, false}, {10, 3, "C", 32, false, false},
          {10, 4, "D", 64, false, false}};
      run(shares, work, out);
      assert(total(out) == 127);
    }
    // More late days than the list can name: the rest repeat, totals hold.
    {
      DaySummaryWork<4, 24> work;
      std::vector<Share> shares;
      for (int32_t day = 100; day < 140; ++day) shares.push_back({day, 1, "A", 1, false, false});
      for (int32_t day = 100; day < 140; ++day) shares.push_back({day, 1, "A", 1, false, false});
      run(shares, work, out);
      assert(total(out) == 80);
    }
  }

  // Batch I. A record's end is shown in the zone the end fell in. Version 4
  // writes "tzEnd" when that differs from the start's; an older zoned line is
  // read through the zone installed now, but only if that zone agrees with
  // the line about the start - otherwise the start's offset is all there is.
  {
    static_assert(HISTORY_RECORD_VERSION >= 4, "tzEnd is version 4");
    // London, a timer across the October change: started in BST, ended in GMT.
    static_assert(endOffsetMinutes(60, 60, 0) == 0, "follows the installed zone");
    // Written in Tokyo, read in London: the installed zone says nothing.
    static_assert(endOffsetMinutes(540, 60, 0) == 540, "keeps the start's");
    // A version 4 line with tzEnd says it outright.
    static_assert(recordEndOffset(4, true, 60, true, 0, 0, 0) == 0, "");
    // A version 4 line without it ended in the start's zone, whatever is
    // installed now.
    static_assert(recordEndOffset(4, true, 60, false, 0, 60, 0) == 60, "");
    // A version 3 line is derived.
    static_assert(recordEndOffset(3, true, 60, false, 0, 60, 0) == 0, "");
    static_assert(recordEndOffset(3, true, 540, false, 0, 60, 0) == 540, "");
    // A line with no zone at all is shown in the zone installed now.
    static_assert(recordEndOffset(2, false, 0, false, 0, 60, 0) == 0, "");
  }

  // D10. Chart series keyed by side and name.
  {
    SeriesKey keys[3] = {};
    uint8_t count = 0;
    assert(seriesSlot(keys, 3, count, 2, "Client A") == 0);
    assert(seriesSlot(keys, 3, count, 2, "Client B") == 1);
    assert(seriesSlot(keys, 3, count, 2, "Client A") == 0);
    assert(seriesSlot(keys, 3, count, 1, "Admin") == 2);
    assert(count == 3);
    // Full: a new name folds into its side's first series, which says so.
    assert(seriesSlot(keys, 3, count, 2, "Client C") == 0);
    assert(keys[0].merged);
    // Full, with nothing on that side: not drawn rather than drawn wrongly.
    assert(seriesSlot(keys, 3, count, 4, "Reading") == SERIES_NONE);
  }

  // Item 12. After a trim the menu says how far back history goes, on the
  // second row; without a date, only that the oldest have gone.
  {
    char value[STAT_TEXT_SIZE] = {};
    char hint[STAT_TEXT_SIZE] = {};
    storageMenuLines(true, 770704, 917504, true, false, "3 Mar", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "Kept from 3 Mar") == 0);
    storageMenuLines(true, 770704, 917504, true, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "Oldest deleted") == 0);
    storageMenuLines(true, 770704, 917504, true, false, nullptr, false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "Oldest deleted") == 0);
    storageMenuLines(true, 770704, 917504, true, false, "3 Mar", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full, oldest deleted") == 0);
    // A date is only offered once something has been deleted.
    storageMenuLines(true, 770704, 917504, false, false, "3 Mar", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "143 KB free") == 0);
  }

  // Time zones (D14, U6). The table is held to the rules its labels claim.
  {
    const ZoneOffsets london = posixZoneOffsets("GMT0BST,M3.5.0/1,M10.5.0");
    assert(london.valid && london.daylight);
    assert(london.standardEast == 0 && london.daylightEast == 60);
    const ZoneOffsets paris = posixZoneOffsets("CET-1CEST,M3.5.0,M10.5.0/3");
    assert(paris.standardEast == 60 && paris.daylightEast == 120);
    const ZoneOffsets india = posixZoneOffsets("IST-5:30");
    assert(india.valid && !india.daylight && india.standardEast == 330);
    const ZoneOffsets bracketed = posixZoneOffsets("<+0545>-5:45");
    assert(bracketed.valid && bracketed.standardEast == 345);
    const ZoneOffsets newYork = posixZoneOffsets("EST5EDT,M3.2.0,M11.1.0");
    assert(newYork.standardEast == -300 && newYork.daylightEast == -240);
    const ZoneOffsets explicitDaylight = posixZoneOffsets("<-01>1<+00>,M3.5.0/0,M10.5.0/1");
    assert(explicitDaylight.valid && explicitDaylight.daylight);
    assert(explicitDaylight.standardEast == -60 && explicitDaylight.daylightEast == 0);
    assert(!posixZoneOffsets("").valid);
    assert(!posixZoneOffsets("X1").valid);
    assert(!posixZoneOffsets("CET").valid);

    // Every entry parses, and every browser zone it claims maps back to it.
    for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
      assert(posixZoneOffsets(TIMEZONE_CHOICES[index].posix).valid);
    }
    assert(ianaListContains("Europe/London Europe/Dublin", "Europe/Dublin"));
    assert(!ianaListContains("Europe/London Europe/Dublin", "Europe/Dubl"));
    assert(!ianaListContains("Europe/London", ""));
    assert(timezoneChoiceForIana("Mars/Olympus_Mons") == -1);
    // The factory zone is one the picker offers, so setup shows it as chosen.
    bool factoryListed = false;
    for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
      if (strcmp(TIMEZONE_CHOICES[index].posix, FACTORY_TIMEZONE) == 0) factoryListed = true;
    }
    assert(factoryListed);

    // Mexico City has kept standard time all year since 2022.
    const int mexico = timezoneChoiceForIana("America/Mexico_City");
    assert(mexico >= 0);
    const ZoneOffsets mexicoOffsets = posixZoneOffsets(TIMEZONE_CHOICES[mexico].posix);
    assert(mexicoOffsets.standardEast == -360 && !mexicoOffsets.daylight);
    // Chicago still changes its clocks.
    const int chicago = timezoneChoiceForIana("America/Chicago");
    assert(chicago >= 0 && posixZoneOffsets(TIMEZONE_CHOICES[chicago].posix).daylight);
    // The Azores keep summer time, an hour ahead; Cape Verde does not.
    const int azores = timezoneChoiceForIana("Atlantic/Azores");
    assert(azores >= 0);
    const ZoneOffsets azoresOffsets = posixZoneOffsets(TIMEZONE_CHOICES[azores].posix);
    assert(azoresOffsets.daylight && azoresOffsets.standardEast == -60 &&
           azoresOffsets.daylightEast == 0);
    const int capeVerde = timezoneChoiceForIana("Atlantic/Cape_Verde");
    assert(capeVerde >= 0 && !posixZoneOffsets(TIMEZONE_CHOICES[capeVerde].posix).daylight);
    // Every offset in use has a row, part-hour ones included (the setup
    // explainer's list), with daylight saving where the zone keeps it.
    {
      const int lordHowe = timezoneChoiceForIana("Australia/Lord_Howe");
      assert(lordHowe >= 0);
      const ZoneOffsets z = posixZoneOffsets(TIMEZONE_CHOICES[lordHowe].posix);
      assert(z.standardEast == 630 && z.daylight && z.daylightEast == 660);
      const int chatham = timezoneChoiceForIana("Pacific/Chatham");
      assert(chatham >= 0);
      const ZoneOffsets c = posixZoneOffsets(TIMEZONE_CHOICES[chatham].posix);
      assert(c.standardEast == 765 && c.daylightEast == 825);
      const int marquesas = timezoneChoiceForIana("Pacific/Marquesas");
      assert(marquesas >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[marquesas].posix).standardEast == -570);
      const int eucla = timezoneChoiceForIana("Australia/Eucla");
      assert(eucla >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[eucla].posix).standardEast == 525);
      const int kiritimati = timezoneChoiceForIana("Pacific/Kiritimati");
      assert(kiritimati >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[kiritimati].posix).standardEast == 840);
      assert(timezoneChoiceForIana("Etc/GMT+12") >= 0);
      assert(timezoneChoiceForIana("Atlantic/South_Georgia") >= 0);
      assert(timezoneChoiceForIana("Pacific/Noumea") >= 0);
      assert(timezoneChoiceForIana("Pacific/Fiji") >= 0);
    }
    // No browser zone is claimed by two entries.
    for (size_t a = 0; a < TIMEZONE_CHOICE_COUNT; ++a) {
      const char* cursor = TIMEZONE_CHOICES[a].iana;
      while (*cursor) {
        while (*cursor == ' ') ++cursor;
        const char* end = cursor;
        while (*end && *end != ' ') ++end;
        const std::string zone(cursor, end);
        assert(timezoneChoiceForIana(zone.c_str()) == static_cast<int>(a));
        cursor = end;
      }
    }

    // Batch I. Cairo, Jerusalem and Santiago change their clocks at hours
    // past 24, or at 24 itself. Espressif's newlib reads the hour as an
    // unsigned short with no range check and adds it to the day, which
    // posixZoneOffsetAt() does too, so the instants here are what the cube
    // will use. A signed hour newlib would wrap, so the model refuses it.
    {
      auto at = [](int32_t y, int32_t m, int32_t d, int32_t h, int32_t min) {
        return static_cast<int64_t>(civilDayNumber(y, m, d)) * 86400 + h * 3600 +
               min * 60;
      };
      auto east = [](const char* iana, int64_t utc) {
        const int index = timezoneChoiceForIana(iana);
        assert(index >= 0);
        int32_t minutes = 9999;
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, utc, minutes));
        return minutes;
      };
      // London, the reference: 01:00 UTC on the last Sundays of March and
      // October.
      assert(east("Europe/London", at(2026, 3, 29, 0, 59)) == 0);
      assert(east("Europe/London", at(2026, 3, 29, 1, 0)) == 60);
      assert(east("Europe/London", at(2026, 10, 25, 0, 59)) == 60);
      assert(east("Europe/London", at(2026, 10, 25, 1, 0)) == 0);
      // Jerusalem: 02:00 on the Friday before the last Sunday of March,
      // written as the fourth Thursday plus 26 hours.
      assert(east("Asia/Jerusalem", at(2026, 3, 26, 23, 59)) == 120);
      assert(east("Asia/Jerusalem", at(2026, 3, 27, 0, 0)) == 180);
      assert(east("Asia/Jerusalem", at(2026, 10, 24, 22, 59)) == 180);
      assert(east("Asia/Jerusalem", at(2026, 10, 24, 23, 0)) == 120);
      // Cairo: 00:00 on the last Friday of April, and the end of the last
      // Thursday of October, written as 24:00.
      assert(east("Africa/Cairo", at(2026, 4, 23, 21, 59)) == 120);
      assert(east("Africa/Cairo", at(2026, 4, 23, 22, 0)) == 180);
      assert(east("Africa/Cairo", at(2026, 10, 29, 20, 59)) == 180);
      assert(east("Africa/Cairo", at(2026, 10, 29, 21, 0)) == 120);
      // Santiago, southern: summer time from the end of the first Saturday
      // of September to the end of the first Saturday of April.
      assert(east("America/Santiago", at(2026, 1, 15, 12, 0)) == -180);
      assert(east("America/Santiago", at(2026, 4, 5, 2, 59)) == -180);
      assert(east("America/Santiago", at(2026, 4, 5, 3, 0)) == -240);
      assert(east("America/Santiago", at(2026, 9, 6, 3, 59)) == -240);
      assert(east("America/Santiago", at(2026, 9, 6, 4, 0)) == -180);
      int32_t minutes = 0;
      assert(!posixZoneOffsetAt("<-03>3<-02>,M3.2.0/-1,M11.1.0", at(2026, 6, 1, 0, 0), minutes));
      assert(!posixZoneOffsetAt("EST5EDT,J60,J300", at(2026, 6, 1, 0, 0), minutes));
      assert(!posixZoneOffsetAt("EST5EDT", at(2026, 6, 1, 0, 0), minutes));
      // Every entry is one the model reads, in January and July alike, and
      // agrees with the offsets its label is built from.
      for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
        const ZoneOffsets z = posixZoneOffsets(TIMEZONE_CHOICES[index].posix);
        int32_t january = 0, july = 0;
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, at(2026, 1, 15, 12, 0), january));
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, at(2026, 7, 15, 12, 0), july));
        assert(january == z.standardEast || january == z.daylightEast);
        assert(july == z.standardEast || july == z.daylightEast);
        assert((january != july) == z.daylight);
      }
    }
  }

  // Who may set the clock (D6).
  {
    const int64_t t = 1800000000;
    assert(browserClockVerdict(ClockSource::None, 0, t) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::None, 0, 5) == BrowserClockVerdict::Implausible);
    assert(browserClockVerdict(ClockSource::Network, t, t + 600) == BrowserClockVerdict::Refused);
    // A browser-set clock is corrected by a later browser that disagrees by two
    // minutes or more, either way, and left alone for anything smaller.
    assert(browserClockVerdict(ClockSource::Browser, t, t + 600) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::Browser, t, t - 120) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::Browser, t, t + 119) == BrowserClockVerdict::Unchanged);
    assert(browserClockVerdict(ClockSource::Browser, t, t - 3) == BrowserClockVerdict::Unchanged);
  }

  // Steps in the wall clock, and starts worked out once it is known (D7).
  {
    const int64_t t = 1800000000;
    // Moving with millis() is not a step, rollover included.
    assert(clockStepSeconds(t, 1000, t + 10, 11000) == 0);
    assert(clockStepSeconds(t, UINT32_MAX - 999U, t + 5, 4000) == 0);
    assert(clockStepSeconds(t, 1000, t + 12, 11000) == 0);
    assert(clockStepSeconds(t, 1000, t + 310, 11000) == 300);
    assert(clockStepSeconds(t, 1000, t - 290, 11000) == -300);
    // The clock arriving is not a step.
    assert(clockStepSeconds(0, 1000, t, 11000) == 0);
    assert(clockStepSeconds(t, 1000, 0, 11000) == 0);

    // A timer started 25 minutes before the clock arrived.
    assert(backfilledStart(0, t, 1500000, 0, 0) == t - 1500);
    assert(backfilledStart(0, t, 500, UINT32_MAX - 999U, 0) == t - 1);
    // Still no clock: nothing to fill.
    assert(backfilledStart(0, 0, 1500000, 0, 0) == 0);
    // A start read off a clock that was then corrected moves with it.
    assert(backfilledStart(t - 600, t, 1500000, 0, 300) == t - 300);
    assert(backfilledStart(t - 600, t, 1500000, 0, 0) == t - 600);
  }

  // Every saved network on every attempt (N3, A13).
  {
    // A stage ends at fifteen seconds, or on a verdict - but not on one that
    // arrives before the network could have answered.
    assert(!stationStageOver(0, false));
    assert(!stationStageOver(STATION_STAGE_MS - 1, false));
    assert(stationStageOver(STATION_STAGE_MS, false));
    assert(stationStageOver(2000, true));
    assert(!stationStageOver(STATION_VERDICT_SETTLE_MS - 1, true));
    assert(stationStageOver(STATION_VERDICT_SETTLE_MS, true));
    assert(!stationVerdictCounts(0));

    uint8_t order[NETWORK_SLOTS] = {};
    const bool all[NETWORK_SLOTS] = {true, true, true, true};
    // By slot: 1, 2, 3, 4 whatever was joined last.
    assert(networkJoinOrder(all, NETWORK_ORDER_BY_SLOT, 3, order) == 4);
    assert(order[0] == 1 && order[1] == 2 && order[2] == 3 && order[3] == 4);
    // Last success first, the rest by slot, none twice.
    assert(networkJoinOrder(all, NETWORK_ORDER_LAST_SUCCESS, 3, order) == 4);
    assert(order[0] == 3 && order[1] == 1 && order[2] == 2 && order[3] == 4);
    // Nothing joined yet: by slot.
    assert(networkJoinOrder(all, NETWORK_ORDER_LAST_SUCCESS, 0, order) == 4);
    assert(order[0] == 1 && order[3] == 4);
    // Gaps are skipped, and a last-joined slot since cleared is not tried.
    const bool gaps[NETWORK_SLOTS] = {true, false, false, true};
    assert(networkJoinOrder(gaps, NETWORK_ORDER_LAST_SUCCESS, 4, order) == 2);
    assert(order[0] == 4 && order[1] == 1);
    assert(networkJoinOrder(gaps, NETWORK_ORDER_LAST_SUCCESS, 2, order) == 2);
    assert(order[0] == 1 && order[1] == 4);
    const bool none[NETWORK_SLOTS] = {false, false, false, false};
    assert(networkJoinOrder(none, NETWORK_ORDER_LAST_SUCCESS, 1, order) == 0);

    // The bounded budget: a stage a network, never under the thirty seconds a
    // single network always had, and every stage inside the back-off attempt.
    assert(stationAttemptMs(1) == 2 * STATION_STAGE_MS);
    assert(stationAttemptMs(2) == 2 * STATION_STAGE_MS);
    assert(stationAttemptMs(4) == 4 * STATION_STAGE_MS);
    for (uint8_t n = 1; n <= NETWORK_SLOTS; ++n) {
      assert(stationAttemptMs(n) <= recoveryAttemptMs(n));
      assert(recoveryAttemptMs(n) < RECOVERY_BACKOFF_MS);
    }

    // Only "not found" from every network means none of them is here.
    assert(noKnownNetworkHere(2, 2));
    assert(!noKnownNetworkHere(1, 2));
    assert(!noKnownNetworkHere(0, 0));

    assert(settledRetryDue(true, true, true, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(true, true, true, SETTLED_RETRY_GAP_MS - 1, false));
    assert(!settledRetryDue(true, true, false, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(true, false, true, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(false, true, true, SETTLED_RETRY_GAP_MS, false));
    // Still, but still travelling: a bus stop is not a new desk.
    assert(!settledRetryDue(true, true, true, UINT32_MAX, true));
  }

  // Travel quiet (A49). Driven at the IMU's 40 ms poll, as the loop drives it.
  {
    struct Run {
      TravelState state;
      uint32_t now;
      bool everTravelled;
    };
    auto drive = [](Run r, uint32_t forMs, bool moving, bool enabled = true,
                    bool sensor = true, bool session = false) {
      for (uint32_t t = 0; t < forMs; t += 40) {
        r.state = travelStep(r.state, enabled, sensor, session, moving, r.now);
        r.everTravelled = r.everTravelled || r.state.travelling;
        r.now += 40;
      }
      return r;
    };
    const Run fresh{TRAVEL_IDLE, 1000, false};

    // A knock: a 40 ms spike, then the desk.
    Run knock = drive(drive(fresh, 40, true), 120000, false);
    assert(!knock.everTravelled && !knock.state.inRun);

    // A desk move: picked up, carried a few seconds, set down. Not travel, and
    // the run it began is forgotten once the gap has passed.
    Run desk = drive(drive(fresh, 4000, true), 120000, false);
    assert(!desk.everTravelled && !desk.state.inRun);

    // Fidgeting on one desk: five seconds in the hand every twenty, for ten
    // minutes. Each rest is a full gap, so no run reaches a minute.
    Run fidget = fresh;
    for (int i = 0; i < 30; ++i) {
      fidget = drive(drive(fidget, 5000, true), 15000, false);
    }
    assert(!fidget.everTravelled);

    // Exactly a minute of movement is not yet more than a minute; past it is.
    Run edge = drive(fresh, TRAVEL_AFTER_MS, true);
    assert(!edge.state.travelling);
    edge = drive(edge, 80, true);
    assert(edge.state.travelling);

    // A commute. A walk to the stop with the gyro's short dead points in it...
    Run commute = fresh;
    for (int i = 0; i < 20; ++i) {
      commute = drive(drive(commute, 8000, true), 2000, false);
    }
    assert(commute.state.travelling);
    // ...a bus that stops for forty seconds at a time...
    for (int i = 0; i < 20; ++i) {
      commute = drive(drive(commute, 20000, true), 40000, false);
      assert(commute.state.travelling);
    }
    // ...a walk from the last stop, and arrival. Fifty-nine seconds on the
    // desk is still the journey; a minute ends it, and with it the hold on the
    // glass and the radio.
    commute = drive(commute, 30000, true);
    commute = drive(commute, 59000, false);
    assert(commute.state.travelling);
    assert(!settledRetryDue(true, true, true, UINT32_MAX,
                            commute.state.travelling));
    commute = drive(commute, 1040, false);
    assert(!commute.state.travelling && !commute.state.inRun);
    assert(settledRetryDue(true, true, true, UINT32_MAX,
                           commute.state.travelling));

    // A session opened mid-journey ends the travel at once; its own movement
    // rules apply from there, and the run does not resume when it closes.
    Run session = drive(fresh, 70000, true);
    assert(session.state.travelling);
    session = drive(session, 40, true, true, true, true);
    assert(!session.state.travelling && !session.state.inRun);
    session = drive(session, 30000, true);
    assert(!session.state.travelling);

    // Off, or no IMU (moving reads true for ever there): never travelling.
    assert(!drive(fresh, 300000, true, false).everTravelled);
    assert(!drive(fresh, 300000, true, true, false).everTravelled);

    // Across the millis() rollover.
    Run wrap{TRAVEL_IDLE, UINT32_MAX - 30000, false};
    wrap = drive(wrap, 70000, true);
    assert(wrap.state.travelling && wrap.now < 60000);
    wrap = drive(wrap, TRAVEL_REST_MS + 40, false);
    assert(!wrap.state.travelling);
  }

  // Why it is offline (N6).
  {
    assert(disconnectCause(0) == DisconnectCause::None);
    assert(disconnectCause(201) == DisconnectCause::NotFound);
    assert(disconnectCause(211) == DisconnectCause::NotFound);
    // A wrong WPA2 passphrase and a weak signal both end in a handshake that
    // never finishes; only AUTH_FAIL is the network saying no.
    assert(disconnectCause(202) == DisconnectCause::Refused);
    for (uint8_t reason : {2, 15, 16, 204}) {
      assert(disconnectCause(reason) == DisconnectCause::NoHandshake);
    }
    assert(disconnectWasRefusal(DisconnectCause::Refused));
    assert(disconnectWasRefusal(DisconnectCause::NoHandshake));
    assert(!disconnectWasRefusal(DisconnectCause::NotFound));
    assert(!disconnectWasRefusal(DisconnectCause::Lost));
    assert(strcmp(disconnectCauseShort(DisconnectCause::Refused), "Password refused") == 0);
    assert(strcmp(disconnectCauseShort(DisconnectCause::NoHandshake),
                  "Password or signal") == 0);
    assert(strstr(disconnectCauseText(DisconnectCause::NoHandshake), "signal"));
    assert(disconnectCause(200) == DisconnectCause::Lost);
    assert(disconnectCause(8) == DisconnectCause::Left);
    assert(disconnectCause(99) == DisconnectCause::Other);
    assert(strlen(disconnectCauseText(DisconnectCause::None)) == 0);
    assert(strlen(disconnectCauseText(DisconnectCause::Refused)) > 0);
    assert(strcmp(disconnectCauseShort(DisconnectCause::NotFound), "Network not found") == 0);
  }

  // The saved networks wait while the setup network is wanted.
  {
    assert(homeRetryAllowed(false, false));
    assert(!homeRetryAllowed(false, true));
    assert(!homeRetryAllowed(true, false));
    assert(!homeRetryAllowed(true, true));
  }

  // Taps counted on WiFi status and About.
  {
    assert(menuEntryCountsTaps(MENU_WIFI_STATUS));
    assert(menuEntryCountsTaps(MENU_ABOUT));
    for (uint8_t entry = 0; entry < MENU_ENTRY_COUNT; ++entry) {
      if (entry == MENU_WIFI_STATUS || entry == MENU_ABOUT) continue;
      assert(!menuEntryCountsTaps(entry));
      assert(menuTapAction(entry, 1) == MenuTapAction::Press);
    }
    assert(menuTapAction(MENU_WIFI_STATUS, 0) == MenuTapAction::None);
    assert(menuTapAction(MENU_WIFI_STATUS, 1) == MenuTapAction::Press);
    // Two quick taps do what two slow ones always did: arm, then confirm.
    assert(menuTapAction(MENU_WIFI_STATUS, 2) == MenuTapAction::PressTwice);
    assert(menuTapAction(MENU_WIFI_STATUS, 3) == MenuTapAction::SetupNetwork);
    assert(menuTapAction(MENU_WIFI_STATUS, 5) == MenuTapAction::SetupNetwork);
    assert(menuTapAction(MENU_ABOUT, 0) == MenuTapAction::None);
    assert(menuTapAction(MENU_ABOUT, 1) == MenuTapAction::InstallerCode);
    assert(menuTapAction(MENU_ABOUT, 2) == MenuTapAction::Restart);
    assert(menuTapAction(MENU_ABOUT, 4) == MenuTapAction::Restart);
    // Answered well before a hold could be, and slower than the hardware's
    // own double tap, so a run at a natural pace is not cut short.
    assert(MENU_TAP_RUN_MS > DOUBLE_TAP_MS && MENU_TAP_RUN_MS < LONG_PRESS_MS);
  }

  // The help page's code (About). Checked module for module against segno
  // 1.6.6's matrix for the same codewords and mask, and all eight masks of
  // five texts across versions 1 to 5 were compared the same way when the
  // encoder was written.
  {
    assert(strlen(POMO_HELP_URL) <= qrCapacityBytes(3));
    const QrCode help = qrEncode(POMO_HELP_URL);
    assert(help.version == 3 && help.size == 29 && help.mask == 2);
    static const char* const rows[29] = {
        "11111110010001001111001111111", "10000010110111111100001000001",
        "10111010011100111010001011101", "10111010110101100100101011101",
        "10111010001010001011001011101", "10000010101001011100101000001",
        "11111110101010101010101111111", "00000000000010101000000000000",
        "11111011111011100101110101010", "00101101010000101111001110001",
        "11101111010110110010110110000", "00001000011100110000001111010",
        "01011010110111111101100001100", "10011100011010001001001110001",
        "01111010000011011000100111100", "00011001110010001010001100010",
        "01101110000001100100100001100", "11110101000100000111011110101",
        "10111110110010111010110110100", "10100101110000101011000010010",
        "10111111110111000100111110111", "00000000111101001001100011111",
        "11111110101001111001101011100", "10000010011000110001100010001",
        "10111010100011000100111110101", "10111010110100001010000001111",
        "10111010100011010111001111110", "10000010100010101011100001010",
        "11111110101111100111010000100"};
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(help.module(x, y) == (rows[y][x] == '1'));
      }
    }
    // Outside the code reads light, which is what the quiet zone draws.
    assert(!help.module(29, 0) && !help.module(0, 29));
    // The smallest version that holds the text, and none past version 5.
    assert(qrEncode("A").version == 1 && qrEncode("A").size == 21);
    assert(qrEncode(std::string(17, 'x').c_str()).version == 1);
    assert(qrEncode(std::string(18, 'x').c_str()).version == 2);
    assert(qrEncode(std::string(106, 'x').c_str()).version == 5);
    assert(qrEncode(std::string(107, 'x').c_str()).version == 0);
    // Every forced mask is the mask written, format bits and all.
    for (int mask = 0; mask < 8; ++mask) {
      assert(qrEncode(POMO_HELP_URL, mask).mask == mask);
    }
    // A short text lifted to a larger version, as the glass draws one size.
    // Raising the floor changes nothing for a text already at or above it.
    assert(qrEncode("A", -1, 3).version == 3 && qrEncode("A", -1, 3).size == 29);
    assert(qrEncode(POMO_HELP_URL, -1, 3).version == 3);
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(qrEncode(POMO_HELP_URL, -1, 3).module(x, y) == help.module(x, y));
      }
    }
    assert(qrEncode(std::string(60, 'x').c_str(), -1, 3).version == 4);
    assert(qrEncode("A", -1, 6).version == 0);
  }

  // Device PIN's code: the web app's address, padded to version 3. The
  // matrix below was read back by a QR decoder (zxing-cpp) as the address,
  // with each of the eight masks, before it was pinned here.
  {
    char url[WEB_APP_URL_SIZE];
    webAppUrl("192.168.100.200", url, sizeof(url));
    assert(strcmp(url, "http://192.168.100.200/") == 0);
    webAppUrl("255.255.255.255", url, sizeof(url));
    assert(strcmp(url, "http://255.255.255.255/") == 0);
    assert(qrEncode(url).version == 2);
    webAppUrl("10.0.0.5", url, sizeof(url));
    assert(strcmp(url, "http://10.0.0.5/") == 0);
    webAppUrl("192.168.100.200", url, sizeof(url));
    const QrCode app = qrEncode(url, -1, 3);
    assert(app.version == 3 && app.size == 29 && app.mask == 0);
    static const char* const rows[29] = {
        "11111110001000100111101111111", "10000010010001000011001000001",
        "10111010100100010000101011101", "10111010010011001101101011101",
        "10111010010011001111101011101", "10000010001110111011001000001",
        "11111110101010101010101111111", "00000000100100010001000000000",
        "11101111100010001000011000100", "00010100110111011100001101001",
        "00110110101110111010111110111", "11111000011011101110011101010",
        "01000111101100110010001101011", "10011100101100110010001101101",
        "10010111001001000100100000011", "01000100000100010000110011010",
        "01010010000010001001101000011", "01011001001111011100011100101",
        "10000110010110111010110001011", "01011101111011101111011101010",
        "10110011010100110010111110000", "00000000101100110010100010111",
        "11111110101001000101101011011", "10000010101100010001100011001",
        "10111010111010001000111111011", "10111010001111011101010011000",
        "10111010101110111010110011101", "10000010100011101110110001010",
        "11111110101100110010111001011"};
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(app.module(x, y) == (rows[y][x] == '1'));
      }
    }
  }

  // A setup network of its own (N5). The web address stays pomocube.local.
  {
    const uint8_t mac[6] = {0x24, 0x58, 0x7C, 0xA1, 0x0B, 0xE2};
    char suffix[CUBE_SUFFIX_SIZE];
    cubeNameSuffix(mac, suffix, sizeof(suffix));
    assert(strcmp(suffix, "0BE2") == 0);
    char ssid[CUBE_SETUP_SSID_SIZE];
    cubeSetupSsid(suffix, ssid, sizeof(ssid));
    assert(strcmp(ssid, "POMO-CUBE-0BE2") == 0);
    char text[MAC_TEXT_SIZE];
    macText(mac, text, sizeof(text));
    assert(strcmp(text, "24:58:7C:A1:0B:E2") == 0);
    cubeNameSuffix(nullptr, suffix, sizeof(suffix));
    assert(suffix[0] == '\0');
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

  // Batch D, item 13: battery honesty.
  {
    // The reseed after a stuck run takes the least-loaded reading of the run,
    // not whichever sample happened to break it.
    assert(batteryReseedMillivolts(3400, 3580) == 3580);
    assert(batteryReseedMillivolts(3700, 3580) == 3700);
    assert(batteryReseedMillivolts(3400, 0) == 3400);
    // A critical reading closes a session only once it has held.
    assert(!batteryCriticalHeld(0));
    assert(!batteryCriticalHeld(BATTERY_CRITICAL_HOLD_MS - 1));
    assert(batteryCriticalHeld(BATTERY_CRITICAL_HOLD_MS));
    // A new session is refused at critical, never on charge.
    assert(!sessionStartAllowed(3400, false));
    assert(sessionStartAllowed(3400, true));
    assert(sessionStartAllowed(3800, false));
    assert(sessionStartAllowed(0, false));  // no reading is not a flat cell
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
    // Schema 17 moves side 1 off mint only when mint is still the old default
    // sitting on side 1. Mint chosen for another side, or any other colour on
    // side 1, is the owner's and stays.
    assert(sideColourForSchema17(0, T_MINT) == T_APRICOT);
    assert(sideColourForSchema17(0, T_CORAL) == T_CORAL);
    assert(sideColourForSchema17(0, 0x0010) == 0x0010);
    assert(sideColourForSchema17(1, T_MINT) == T_MINT);
    assert(sideColourForSchema17(3, T_MINT) == T_MINT);
    assert(sideColourForSchema17(1, T_LILAC) == T_LILAC);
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
    assert(offerCountdownSeconds(3000UL, 0) == 3);
    assert(offerCountdownSeconds(3000UL, 2500) == 1);
    assert(offerCountdownSeconds(3000UL, 3000) == 0);
    assert(offerCountdownSeconds(UINT32_MAX, 5000) == 0);
    assert(!offerSwitchDue(UINT32_MAX, 999999UL));
    assert(offerSwitchDue(3000UL, 3000UL));
    assert(!offerSwitchDue(3000UL, 2999UL));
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

  // /control tells the truth (W5): the verdict is the glass's own answer.
  {
    RemoteGlass glass{};
    glass.timer = RemoteTimer::Running;
    glass.sessionActive = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Accept);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::NotPaused);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Accept);
    // Someone is at the cube: nothing acts behind them.
    glass.menuOpen = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::MenuOpen);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::MenuOpen);
    glass.menuOpen = false;
    // A question about this very timer is the owner's to answer.
    glass.asking = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Asking);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Asking);
    glass.asking = false;
    glass.timer = RemoteTimer::Paused;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::AlreadyPaused);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::Accept);
    glass.timer = RemoteTimer::Moving;
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::Moving);
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::AlreadyPaused);
    glass.timer = RemoteTimer::Starting;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Starting);
    glass.timer = RemoteTimer::Finished;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::NothingRunning);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::NothingRunning);
    // A finished Pomodoro still has a session to close from afar.
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Accept);
    glass.timer = RemoteTimer::None;
    glass.sessionActive = false;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::NothingRunning);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::NoSession);
    // Every refusal has a machine word and a sentence.
    for (uint8_t v = 0; v <= static_cast<uint8_t>(RemoteVerdict::OtherFace); ++v) {
      const RemoteVerdict verdict = static_cast<RemoteVerdict>(v);
      assert(strlen(remoteVerdictCode(verdict)) > 0);
      assert(strlen(remoteVerdictText(verdict)) > 0);
      assert(strchr(remoteVerdictCode(verdict), ' ') == nullptr);
    }
    assert(strcmp(remoteVerdictCode(RemoteVerdict::MenuOpen), "menu-open") == 0);
  }

  // /control start (A01): an established timer on the side the cube rests on,
  // refused with a reason whenever the glass could not start it itself.
  {
    RemoteGlass glass{};
    glass.restingSide = 2;
    glass.enabledSides = 0x0F;
    // Standby on side 2: the one plain yes.
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Accept);
    // Another side is refused, not started under the wrong face.
    assert(remoteVerdict(RemoteVerb::Start, glass, 1) == RemoteVerdict::OtherFace);
    // The finished screens wait on the owner and a start answers them, as a
    // turn would.
    glass.sessionActive = true;
    glass.timer = RemoteTimer::Finished;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Accept);
    // A question on the glass is the owner's, and so is the menu.
    glass.asking = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Asking);
    glass.asking = false;
    glass.menuOpen = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::MenuOpen);
    glass.menuOpen = false;
    // Moving: in the hand with nothing held, and in a movement pause.
    glass.restingSide = 0;
    glass.timer = RemoteTimer::None;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Moving);
    glass.restingSide = 2;
    glass.timer = RemoteTimer::Moving;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Moving);
    // A running or held timer is never switched from afar.
    glass.timer = RemoteTimer::Running;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::TimerRunning);
    glass.timer = RemoteTimer::Paused;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::TimerRunning);
    glass.timer = RemoteTimer::Starting;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Starting);
    glass.timer = RemoteTimer::None;
    // A disabled side, and anything that is not an activity side.
    glass.enabledSides = 0x0D;  // side 2 off
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::SideDisabled);
    glass.enabledSides = 0x0F;
    assert(remoteVerdict(RemoteVerb::Start, glass, 0) == RemoteVerdict::SideDisabled);
    assert(remoteVerdict(RemoteVerb::Start, glass, 5) == RemoteVerdict::SideDisabled);
    // The battery at its cut-off: the guard would close it within the minute.
    glass.batteryCutOff = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::BatteryLow);
    glass.batteryCutOff = false;
    // Setup, calibration or sleep on the glass.
    glass.ready = false;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::NotReady);
    glass.ready = true;
    // The other verbs read none of start's fields.
    glass.restingSide = 0;
    glass.enabledSides = 0;
    glass.batteryCutOff = true;
    glass.timer = RemoteTimer::Running;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Accept);
    assert(strcmp(remoteVerdictCode(RemoteVerdict::OtherFace), "other-face") == 0);
    assert(strcmp(remoteVerdictCode(RemoteVerdict::BatteryLow), "battery-low") == 0);
  }

  // PIN back-off (P1): three free tries, then doubling to a five-minute cap,
  // and forgotten after a day of quiet.
  {
    assert(pinBackoffMs(0) == 0);
    assert(pinBackoffMs(PIN_FREE_TRIES) == 0);
    assert(pinBackoffMs(PIN_FREE_TRIES + 1) == 2000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 2) == 4000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 8) == 256000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 9) == PIN_BACKOFF_CAP_MS);
    assert(pinBackoffMs(60000) == PIN_BACKOFF_CAP_MS);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES, 0) == 0);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES + 1, 500) == 1500);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES + 1, 2000) == 0);
    assert(pinWaitRemainingMs(60000, 1000) == PIN_BACKOFF_CAP_MS - 1000);
    assert(pinFailuresAfterQuiet(9, PIN_FAILURES_FORGOTTEN_MS - 1) == 9);
    assert(pinFailuresAfterQuiet(9, PIN_FAILURES_FORGOTTEN_MS) == 0);
    // The PIN comparison takes the same path for every wrong guess.
    assert(pinEquals("123456", "123456"));
    assert(!pinEquals("123457", "123456"));
    assert(!pinEquals("12345", "123456"));
    assert(!pinEquals("", ""));
    // Seconds as the sign-in page says them: never "0 seconds".
    assert(pinWaitSecondsText(1) == 1);
    assert(pinWaitSecondsText(1500) == 2);
    assert(pinWaitSecondsText(0) == 0);
  }

  // Session ages (stress test 5): no clock at sign-in, a clock stepped back.
  {
    const uint32_t day = 86400UL;
    const uint32_t max = 30UL * day;
    assert(sessionAge(0, 0, max) == SessionAge::Undated);
    assert(sessionAge(1000, 0, max) == SessionAge::Fresh);  // no clock now
    assert(sessionAge(0, 1700000000UL, max) == SessionAge::Undated);
    assert(sessionAge(1700000000UL, 1700000000UL + max, max) == SessionAge::Fresh);
    assert(sessionAge(1700000000UL, 1700000000UL + max + 1, max) == SessionAge::Expired);
    // Stepped backwards: not wrapped into an enormous age.
    assert(sessionAge(1700000000UL, 1600000000UL, max) == SessionAge::Ahead);
    assert(sessionAccepted(SessionAge::Undated));
    assert(sessionAccepted(SessionAge::Ahead));
    assert(sessionAccepted(SessionAge::Fresh));
    assert(!sessionAccepted(SessionAge::Expired));
    // Undated and ahead are re-dated from the clock once there is one.
    assert(sessionRedated(0, 1700000000UL) == 1700000000UL);
    assert(sessionRedated(1800000000UL, 1700000000UL) == 1700000000UL);
    assert(sessionRedated(1600000000UL, 1700000000UL) == 1600000000UL);
    assert(sessionRedated(0, 0) == 0);
  }

  // Login takes a free slot first, then the oldest (stress test 5).
  {
    bool used[4] = {true, false, true, false};
    uint32_t issued[4] = {500, 0, 400, 0};
    assert(chooseSessionSlot(used, issued, 4, 2) == 3);  // free, from next
    assert(chooseSessionSlot(used, issued, 4, 0) == 1);
    bool full[4] = {true, true, true, true};
    uint32_t ages[4] = {500, 300, 400, 600};
    assert(chooseSessionSlot(full, ages, 4, 0) == 1);   // oldest
    uint32_t undated[4] = {500, 300, 0, 600};
    assert(chooseSessionSlot(full, undated, 4, 0) == 2);  // undated is oldest
    uint32_t none[4] = {0, 0, 0, 0};
    assert(chooseSessionSlot(full, none, 4, 3) == 3);   // ties: round robin
  }

  // A browser's name from its user agent, for the signed-in list (P3).
  {
    char label[BROWSER_LABEL_SIZE];
    browserLabel("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Safari/537.36",
                 label, sizeof(label));
    assert(strcmp(label, "Chrome on Windows") == 0);
    browserLabel("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Safari/537.36 Edg/120.0",
                 label, sizeof(label));
    assert(strcmp(label, "Edge on Windows") == 0);
    browserLabel("Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) "
                 "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 "
                 "Mobile/15E148 Safari/604.1",
                 label, sizeof(label));
    assert(strcmp(label, "Safari on iPhone") == 0);
    browserLabel("Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Mobile Safari/537.36",
                 label, sizeof(label));
    assert(strcmp(label, "Chrome on Android") == 0);
    browserLabel("Mozilla/5.0 (Macintosh; Intel Mac OS X 14.1; rv:121.0) "
                 "Gecko/20100101 Firefox/121.0",
                 label, sizeof(label));
    assert(strcmp(label, "Firefox on Mac") == 0);
    browserLabel("curl/8.4.0", label, sizeof(label));
    assert(strcmp(label, "A browser") == 0);
    browserLabel(nullptr, label, sizeof(label));
    assert(strcmp(label, "A browser") == 0);
    // Whatever the header claims, the label is one of the fixed words.
    browserLabel("<script>Firefox</script>", label, sizeof(label));
    assert(strchr(label, '<') == nullptr);
  }

  // The menu lets go (P2, A5) after a minute untouched.
  {
    assert(menuTimeoutAction(0) == MenuTimeout::None);
    assert(menuTimeoutAction(MENU_CLOSE_MS - 1) == MenuTimeout::None);
    assert(menuTimeoutAction(MENU_CLOSE_MS) == MenuTimeout::Close);
  }

  // A reminder stands for the owner's seconds, in whole pulses.
  {
    assert(lifeSupportShowMs(LIFE_SHOW_DEFAULT_SECONDS) == 4 * LIFE_PULSE_MS);
    assert(lifeSupportShowMs(LIFE_SHOW_DEFAULT_SECONDS) >= 9000UL);
    // Every value ends on a pulse boundary, so on the ink frame.
    for (uint32_t s = 0; s <= 120; ++s) {
      const uint32_t ms = lifeSupportShowMs(s);
      assert(ms % LIFE_PULSE_MS == 0);
      assert(ms >= LIFE_PULSE_MS);
      assert(lifePulseStep(ms) == 0);
    }
    // Held to the range rather than trusted.
    assert(lifeSupportShowMs(0) == lifeSupportShowMs(LIFE_SHOW_MIN_SECONDS));
    assert(lifeSupportShowMs(9999) == lifeSupportShowMs(LIFE_SHOW_MAX_SECONDS));
    assert(lifeSupportShowMs(LIFE_SHOW_MAX_SECONDS) <= 61000UL);
  }

  // Schema 19: the release's settings, stored before anything reads them.
  {
    // First boot: every field exactly as the cube behaved without it, but the
    // join order, which B9 turns to the behaviour it was stored for.
    const Schema19Settings fresh = schema19FirstBoot();
    assert(fresh.wifiSsid3[0] == '\0' && fresh.wifiPassword3[0] == '\0');
    assert(fresh.wifiSsid4[0] == '\0' && fresh.wifiPassword4[0] == '\0');
    assert(fresh.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(fresh.lastJoinedNetwork == 0);
    assert(fresh.clockFormat == CLOCK_FORMAT_24H);
    assert(fresh.dateOrder == DATE_ORDER_DAY_MONTH);
    assert(fresh.weekStart == WEEK_START_MONDAY);
    assert(!fresh.quietHoursEnabled);
    assert(fresh.quietStartMinute == 22 * 60);
    assert(fresh.quietEndMinute == 7 * 60);
    assert(!fresh.insistentFinish);
    assert(!fresh.largerText);
    assert(fresh.travelQuiet);
    assert(!fresh.remindOutsideSessions);
    assert(fresh.workdayStartMinute == 9 * 60);
    assert(fresh.workdayEndMinute == 17 * 60 + 30);
    assert(fresh.screenBreakShowSeconds == 10);
    // The defaults are themselves valid: validating them changes nothing.
    Schema19Settings checked = fresh;
    validateSchema19(checked);
    assert(memcmp(&checked, &fresh, sizeof(fresh)) == 0);

    // A new cube's hydration pre-fill is thirty minutes; the table every
    // migration fills from is not moved, so an upgrade keeps the owner's.
    assert(HYDRATION_FIRST_BOOT_MINUTES == 30);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Hydration)] == 60);
    assert(HYDRATION_FIRST_BOOT_MINUTES <= LIFE_SUPPORT_MAX_MINUTES);

    // Migrating a schema-18 configuration: everything the first-boot value,
    // except what the schema-18 record already said.
    const Schema19Settings plain = schema19FromSchema18(false, 10);
    assert(memcmp(&plain, &fresh, sizeof(fresh)) == 0);
    const Schema19Settings large = schema19FromSchema18(true, 10);
    assert(large.largerText);
    assert(large.travelQuiet && !large.quietHoursEnabled &&
           !large.insistentFinish && !large.remindOutsideSessions);
    // The screen break keeps the length every reminder had, held to its range.
    assert(schema19FromSchema18(false, 25).screenBreakShowSeconds == 25);
    assert(schema19FromSchema18(false, 3).screenBreakShowSeconds == 3);
    assert(schema19FromSchema18(false, 60).screenBreakShowSeconds == 60);
    assert(schema19FromSchema18(false, 0).screenBreakShowSeconds == 3);
    assert(schema19FromSchema18(false, 9999).screenBreakShowSeconds == 60);
    // Whatever the bytes past the schema-18 prefix held, the migration step
    // replaces them whole, so a stale or erased tail cannot leak through.
    Schema19Settings stale;
    memset(&stale, 0xFF, sizeof(stale));
    stale = schema19FromSchema18(false, 10);
    assert(memcmp(&stale, &fresh, sizeof(fresh)) == 0);

    // Range checks. A corrupt record - every byte 0xFF, as erased flash reads -
    // comes back with each field on its default and every string terminated.
    Schema19Settings corrupt;
    memset(&corrupt, 0xFF, sizeof(corrupt));
    validateSchema19(corrupt);
    assert(strlen(corrupt.wifiSsid3) == sizeof(corrupt.wifiSsid3) - 1);
    assert(strlen(corrupt.wifiPassword3) == sizeof(corrupt.wifiPassword3) - 1);
    assert(strlen(corrupt.wifiSsid4) == sizeof(corrupt.wifiSsid4) - 1);
    assert(strlen(corrupt.wifiPassword4) == sizeof(corrupt.wifiPassword4) - 1);
    assert(corrupt.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(corrupt.lastJoinedNetwork == 0);
    assert(corrupt.clockFormat == CLOCK_FORMAT_24H);
    assert(corrupt.dateOrder == DATE_ORDER_DAY_MONTH);
    assert(corrupt.weekStart == WEEK_START_MONDAY);
    assert(corrupt.quietStartMinute == 22 * 60);
    assert(corrupt.quietEndMinute == 7 * 60);
    assert(corrupt.workdayStartMinute == 9 * 60);
    assert(corrupt.workdayEndMinute == 17 * 60 + 30);
    assert(corrupt.screenBreakShowSeconds == 60);

    // Every legal value survives.
    Schema19Settings chosen = fresh;
    chosen.networkJoinOrder = NETWORK_ORDER_BY_SLOT;
    chosen.lastJoinedNetwork = 4;
    chosen.clockFormat = CLOCK_FORMAT_12H;
    chosen.dateOrder = DATE_ORDER_MONTH_DAY;
    chosen.weekStart = WEEK_START_SUNDAY;
    chosen.quietStartMinute = 0;
    chosen.quietEndMinute = 23 * 60 + 59;
    chosen.workdayStartMinute = 23 * 60 + 59;
    chosen.workdayEndMinute = 0;
    chosen.screenBreakShowSeconds = 20;
    strcpy(chosen.wifiSsid4, "Office");
    strcpy(chosen.wifiPassword4, "correct horse");
    const Schema19Settings before = chosen;
    validateSchema19(chosen);
    assert(memcmp(&chosen, &before, sizeof(chosen)) == 0);
    // And one past each edge does not.
    chosen.lastJoinedNetwork = NETWORK_SLOTS + 1;
    chosen.networkJoinOrder = 2;
    chosen.quietStartMinute = 24 * 60;
    chosen.workdayEndMinute = 24 * 60;
    chosen.screenBreakShowSeconds = 2;
    validateSchema19(chosen);
    assert(chosen.lastJoinedNetwork == 0);
    assert(chosen.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(chosen.quietStartMinute == 22 * 60);
    assert(chosen.workdayEndMinute == 17 * 60 + 30);
    assert(chosen.screenBreakShowSeconds == 3);
    assert(validMinuteOfDay(0) && validMinuteOfDay(1439));
    assert(!validMinuteOfDay(1440));

    // The idle guard keeps off, and the 15, 30 and 45 minute presets.
    assert(heldIdleGuardMinutes(0) == 0);
    assert(heldIdleGuardMinutes(15) == 15);
    assert(heldIdleGuardMinutes(30) == 30);
    assert(heldIdleGuardMinutes(45) == 45);
    assert(heldIdleGuardMinutes(90) == 90);
    assert(heldIdleGuardMinutes(480) == 480);
    assert(heldIdleGuardMinutes(1) == 15);
    assert(heldIdleGuardMinutes(481) == 480);
  }

  // Moving the cube pauses the timer behind the menu rather than closing it.
  {
    assert(motionKeepsMenu(true));
    assert(!motionKeepsMenu(false));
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

  // The stylesheet key: the published FNV-1a vectors, and one byte moves it.
  {
    assert(fnv1a32("", 0) == 0x811C9DC5UL);
    assert(fnv1a32("a", 1) == 0xE40C292CUL);
    assert(fnv1a32("foobar", 6) == 0xBF9CF968UL);
    assert(fnv1a32("a{}", 3) != fnv1a32("b{}", 3));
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

  // The clock: midnight, noon and the hour after midnight are the three a
  // modulo gets wrong.
  {
    char text[16];
    ClockText c = clockText(0, 0, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:00") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(0, 30, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:30") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(12, 0, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:00") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(12, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:59") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(11, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "11:59") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(13, 5, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "1:05") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(23, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "11:59") == 0 && strcmp(c.suffix, "pm") == 0);
    // The 24-hour clock is padded and carries no suffix.
    c = clockText(0, 0, CLOCK_FORMAT_24H);
    assert(strcmp(c.digits, "00:00") == 0 && c.suffix[0] == '\0');
    c = clockText(9, 5, CLOCK_FORMAT_24H);
    assert(strcmp(c.digits, "09:05") == 0 && c.suffix[0] == '\0');
    // Only digits and colons go to the 24 pt face.
    for (uint8_t h = 0; h < 24; ++h) {
      for (uint8_t f = 0; f < 2; ++f) {
        const ClockText t = clockText(h, 59, f);
        for (const char* p = t.digits; *p; ++p) {
          assert((*p >= '0' && *p <= '9') || *p == ':');
        }
      }
    }
    formatClock(0, 7, CLOCK_FORMAT_12H, text, sizeof(text));
    assert(strcmp(text, "12:07 am") == 0);
    formatClock(13, 5, CLOCK_FORMAT_24H, text, sizeof(text));
    assert(strcmp(text, "13:05") == 0);
    formatClock(13, 5, CLOCK_FORMAT_12H, text, sizeof(text), 9);
    assert(strcmp(text, "1:05:09 pm") == 0);
    formatClock(0, 0, CLOCK_FORMAT_24H, text, sizeof(text), 0);
    assert(strcmp(text, "00:00:00") == 0);
  }

  // Dates in both orders.
  {
    char text[24];
    formatDate(2026, 3, 3, 2, DATE_ORDER_DAY_MONTH, DateStyle::Short, text, sizeof(text));
    assert(strcmp(text, "3 Mar") == 0);
    formatDate(2026, 3, 3, 2, DATE_ORDER_MONTH_DAY, DateStyle::Short, text, sizeof(text));
    assert(strcmp(text, "Mar 3") == 0);
    formatDate(2026, 9, 30, 3, DATE_ORDER_DAY_MONTH, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, "Wed 30 Sep") == 0);
    formatDate(2026, 9, 30, 3, DATE_ORDER_MONTH_DAY, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, "Wed Sep 30") == 0);
    formatDate(2026, 12, 28, 1, DATE_ORDER_DAY_MONTH, DateStyle::Long, text, sizeof(text));
    assert(strcmp(text, "28 Dec 2026") == 0);
    formatDate(2026, 12, 28, 1, DATE_ORDER_MONTH_DAY, DateStyle::Long, text, sizeof(text));
    assert(strcmp(text, "Dec 28, 2026") == 0);
    formatDate(2026, 2, 7, 6, DATE_ORDER_DAY_MONTH, DateStyle::Numeric, text, sizeof(text));
    assert(strcmp(text, "07/02/2026") == 0);
    formatDate(2026, 2, 7, 6, DATE_ORDER_MONTH_DAY, DateStyle::Numeric, text, sizeof(text));
    assert(strcmp(text, "02/07/2026") == 0);
    // Out-of-range parts write nothing they cannot name rather than reading
    // past a table.
    formatDate(2026, 13, 1, 9, DATE_ORDER_DAY_MONTH, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, " 1 ") == 0);
  }

  // Week start, and the weekday of a civil day.
  {
    assert(weekdayOfCivilDay(0) == 4);  // 1 January 1970, a Thursday
    assert(weekdayOfCivilDay(civilDayNumber(2026, 12, 28)) == 1);  // a Monday
    assert(weekdayOfCivilDay(civilDayNumber(2026, 12, 27)) == 0);  // a Sunday
    assert(weekdayOfCivilDay(-1) == 3);
    for (uint8_t w = 0; w < 7; ++w) {
      assert(daysIntoWeek(w, WEEK_START_MONDAY) < 7);
      assert(daysIntoWeek(w, WEEK_START_SUNDAY) == w);
    }
    assert(daysIntoWeek(1, WEEK_START_MONDAY) == 0);
    assert(daysIntoWeek(0, WEEK_START_MONDAY) == 6);
    assert(daysIntoWeek(1, WEEK_START_SUNDAY) == 1);
    // The settings carry through, and a corrupt byte reads as the default.
    Schema19Settings s = schema19FirstBoot();
    TimeLocale l = timeLocaleOf(s);
    assert(l.clockFormat == CLOCK_FORMAT_24H && l.dateOrder == DATE_ORDER_DAY_MONTH &&
           l.weekStart == WEEK_START_MONDAY);
    s.clockFormat = CLOCK_FORMAT_12H;
    s.dateOrder = DATE_ORDER_MONTH_DAY;
    s.weekStart = WEEK_START_SUNDAY;
    l = timeLocaleOf(s);
    assert(l.clockFormat == CLOCK_FORMAT_12H && l.dateOrder == DATE_ORDER_MONTH_DAY &&
           l.weekStart == WEEK_START_SUNDAY);
    s.clockFormat = 7;
    assert(timeLocaleOf(s).clockFormat == CLOCK_FORMAT_24H);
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

  // ---- Marks ------------------------------------------------------------------
  {
    // Ladders ascend, and the names match the art's count.
    for (uint8_t i = 1; i < HOUR_MARK_COUNT; ++i) assert(HOUR_MARK_HOURS[i] > HOUR_MARK_HOURS[i - 1]);
    for (uint8_t i = 1; i < POMODORO_MARK_COUNT; ++i)
      assert(POMODORO_MARK_COUNTS[i] > POMODORO_MARK_COUNTS[i - 1]);
    assert(hourMarksEarned(0) == 0);
    assert(hourMarksEarned(10 * 3600 - 1) == 0);
    assert(hourMarksEarned(10 * 3600) == 1);
    assert(hourMarksEarned(2500ULL * 3600) == HOUR_MARK_COUNT);
    assert(secondsToNextHourMark(9 * 3600) == 3600);
    assert(secondsToNextHourMark(2500ULL * 3600 + 5) == 0);
    assert(pomodoroMarksEarned(9) == 0 && pomodoroMarksEarned(10) == 1);
    assert(pomodoroMarksEarned(2500) == POMODORO_MARK_COUNT);
    assert(pomodorosToNextMark(48) == 2);

    // A crossing is dated by the record that made it.
    MarkTally t;
    t.addWork(9 * 3600, 1000);
    assert(t.hourAt[0] == 0);
    t.addWork(3600, 2000);
    assert(t.hourAt[0] == 2000 && t.hourAt[1] == 0);
    // One long record across two lines dates both.
    t.addWork(40 * 3600, 3000);
    assert(t.hourAt[1] == 3000 && t.hourAt[2] == 3000 && t.hourAt[3] == 0);
    // A record with no clock earns the mark undated.
    MarkTally u;
    u.addWork(10 * 3600, 0);
    assert(hourMarksEarned(u.workSeconds) == 1 && u.hourAt[0] == 0);
    for (int i = 0; i < 9; ++i) u.addPomodoro(100 + i);
    assert(u.pomodoroAt[0] == 0);
    u.addPomodoro(500);
    assert(u.pomodoros == 10 && u.pomodoroAt[0] == 500);

    // Lines are read as the dashboard reads them.
    auto fold = [](const char* line) {
      FoldedRecord r;
      AmendmentIndex none;
      assert(foldHistoryLine(line, strlen(line), 1, 0, none, r));
      return r;
    };
    MarkTally lines;
    const char* pomodoro =
        "{\"v\":5,\"record\":\"activity\",\"start\":100,\"end\":1600,\"duration\":1500,"
        "\"kind\":\"work\",\"mode\":\"pomodoro\",\"status\":\"completed\"}";
    const char* stopped =
        "{\"v\":5,\"record\":\"activity\",\"start\":2000,\"end\":2600,\"duration\":600,"
        "\"kind\":\"work\",\"mode\":\"pomodoro\",\"status\":\"ended\"}";
    const char* rest =
        "{\"v\":5,\"record\":\"activity\",\"start\":2600,\"end\":2900,\"duration\":300,"
        "\"kind\":\"break\",\"mode\":\"pomodoro\",\"status\":\"completed\"}";
    const char* extension =
        "{\"v\":5,\"record\":\"activity\",\"start\":3000,\"end\":3300,\"duration\":300,"
        "\"kind\":\"work\",\"mode\":\"extension\",\"status\":\"completed\"}";
    for (const char* line : {pomodoro, stopped, rest, extension}) {
      tallyMarkLine(lines, line, fold(line));
    }
    assert(lines.workSeconds == 1500 + 600 + 300);  // breaks never count
    assert(lines.pomodoros == 1);                   // nor stopped, nor extensions

    // The longest run anywhere in the window, not only the current one.
    const uint32_t days[] = {60, 0, 60, 60, 60, 0, 60, 60};
    assert(longestStreak(days, 8) == 3);
    assert(longestStreak(days, 0) == 0);

    // The ledger round-trips, and anything damaged reads as no ledger.
    MarkLedger ledger;
    ledger.carried.workSeconds = 123456789ULL;
    ledger.carried.pomodoros = 4321;
    ledger.carried.hourAt[0] = 1700000000;
    ledger.carried.pomodoroAt[6] = 1800000000;
    ledger.bestStreak = 41;
    ledger.throughSegment = 7;
    ledger.partial = true;
    char text[MARK_LEDGER_TEXT_SIZE];
    assert(markLedgerText(ledger, text, sizeof(text)));
    MarkLedger back;
    assert(parseMarkLedger(text, back));
    assert(back.carried.workSeconds == ledger.carried.workSeconds);
    assert(back.carried.pomodoros == 4321 && back.bestStreak == 41 && back.partial);
    assert(back.throughSegment == 7);
    assert(back.carried.hourAt[0] == 1700000000 && back.carried.pomodoroAt[6] == 1800000000);
    std::string damaged(text);
    damaged[3] = damaged[3] == '9' ? '8' : '9';
    assert(!parseMarkLedger(damaged.c_str(), back));
    assert(back.carried.workSeconds == 0 && !back.partial);
    assert(!parseMarkLedger("", back));
    assert(!parseMarkLedger("M1 1 2 3 0 0 #00000000", back));
    // A tally continues from the ledger: a mark crossed in trimmed history
    // keeps its date, the next one is dated by the live record.
    MarkLedger carried;
    carried.carried.addWork(30 * 3600, 111);
    MarkTally live = markTallyFrom(carried);
    live.addWork(20 * 3600, 222);
    assert(live.hourAt[0] == 111 && live.hourAt[1] == 111 && live.hourAt[2] == 222);
    // Every name fits the glass buffers the renderer will copy them into.
    for (const char* name : HOUR_MARK_NAMES) assert(strlen(name) < 16);
    for (const char* name : POMODORO_MARK_NAMES) assert(strlen(name) < 16);
  }

  // ---- Life-support art -------------------------------------------------------
  {
    // The generated icons are in LifeSupportKind order, one each.
    static_assert(LIFE_SUPPORT_ART_COUNT == LIFE_SUPPORT_KINDS,
                  "one icon per reminder");
    const char* order[LIFE_SUPPORT_KINDS] = {"stretch", "hydration", "screen",
                                             "manual"};
    for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
      assert(strcmp(LIFE_SUPPORT_ART[i].name, order[i]) == 0);
    }
    // Each decodes to exactly LIFE_ART_PX rows through the marks' reader, uses
    // only the indices lifeArtColour() knows, leaves its corners bare so the
    // pulse shows round it, and draws its glint (the top level) somewhere.
    for (const LifeArt& art : LIFE_SUPPORT_ART) {
      MarkRunReader reader(art.runs, art.runBytes);
      uint8_t row[LIFE_ART_PX];
      bool glint = false;
      for (uint16_t y = 0; y < LIFE_ART_PX; ++y) {
        assert(reader.nextRow(row, LIFE_ART_PX));
        for (uint16_t x = 0; x < LIFE_ART_PX; ++x) {
          assert(row[x] <= LIFE_ART_EDGE_DARK);
          if (row[x] == LIFE_ART_LEVELS) glint = true;
        }
        if (y == 0 || y == LIFE_ART_PX - 1) {
          assert(row[0] == 0 && row[LIFE_ART_PX - 1] == 0);
        }
      }
      assert(reader.finished());
      assert(glint);
    }

    auto contrast = [](uint16_t a, uint16_t b) {
      const double la = luminanceRgb565(a) + LUMINANCE_FLARE;
      const double lb = luminanceRgb565(b) + LUMINANCE_FLARE;
      return la > lb ? la / lb : lb / la;
    };
    // The ramp climbs: every level at least as light as the one below, the
    // deepest lighter than the ground it is pulled from, paper inside it and
    // white at its top - for the built-in grounds and for any colour an owner
    // can pick, once readableGroundRgb565() has made it a ground.
    for (uint32_t raw = 0; raw <= 0xFFFF; raw += 7) {
      const uint16_t ground =
          readableGroundRgb565(static_cast<uint16_t>(raw), T_INK, T_PAPER);
      uint32_t previous = 0;
      for (uint8_t level = 0; level < LIFE_ART_LEVELS; ++level) {
        const uint32_t l = luminanceRgb565(lifeArtShade(level, ground, T_PAPER));
        assert(l + 64 >= previous);  // a channel's truncation, no more
        previous = l;
      }
      assert(luminanceRgb565(lifeArtShade(0, ground, T_PAPER)) >
             luminanceRgb565(ground));
      assert(lifeArtShade(LIFE_ART_LEVELS - 1, ground, T_PAPER) == 0xFFFF);
    }
    // The lit half of every icon - the levels from the middle up, which carry
    // the silhouette from across a desk - holds the 3:1 WCAG asks of a
    // graphic against every tone of the pulse, on every built-in ground.
    const uint16_t shipped[4] = {T_LIFE_STRETCH, T_LIFE_HYDRATION,
                                 T_LIFE_SCREEN, T_LIFE_MANUAL_DEFAULT};
    double worst = 100.0;
    for (uint16_t ground : shipped) {
      for (uint8_t level = LIFE_ART_LEVELS / 2; level < LIFE_ART_LEVELS; ++level) {
        for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
          const double ratio = contrast(lifeArtShade(level, ground, T_PAPER),
                                        lifePulseTone(T_INK, ground, step));
          if (ratio < worst) worst = ratio;
        }
      }
    }
    assert(worst >= 3.0);
    // Index 0 is the tone itself, and an edge is its shade halved with it.
    const uint16_t tone = lifePulseTone(T_INK, T_LIFE_SCREEN, 2);
    assert(lifeArtColour(0, T_LIFE_SCREEN, tone, T_PAPER) == tone);
    assert(lifeArtColour(1, T_LIFE_SCREEN, tone, T_PAPER) ==
           lifeArtShade(0, T_LIFE_SCREEN, T_PAPER));
    assert(lifeArtColour(LIFE_ART_EDGE_LIGHT, T_LIFE_SCREEN, tone, T_PAPER) ==
           mixRgb565(lifeArtShade(LIFE_ART_EDGE_LIGHT_SHADE, T_LIFE_SCREEN,
                                  T_PAPER),
                     tone, 0.5f));
    assert(lifeArtColour(LIFE_ART_EDGE_DARK, T_LIFE_SCREEN, tone, T_PAPER) ==
           mixRgb565(lifeArtShade(LIFE_ART_EDGE_DARK_SHADE, T_LIFE_SCREEN,
                                  T_PAPER),
                     tone, 0.5f));
    // What one reminder spends of the indexed canvas across a pulse: nine
    // shades and two edges per tone, the ink tone's edges shared by all four.
    std::vector<uint16_t> seen;
    for (uint16_t ground : shipped) {
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        for (uint8_t i = 1; i <= LIFE_ART_EDGE_DARK; ++i) {
          const uint16_t c = lifeArtColour(
              i, ground, lifePulseTone(T_INK, ground, step), T_PAPER);
          bool known = false;
          for (uint16_t s : seen) known = known || s == c;
          if (!known) seen.push_back(c);
        }
      }
    }
    assert(seen.size() <= 64);
  }

  // ---- Mark art ---------------------------------------------------------------
  {
    // The generated art and the ladders agree, name for name.
    assert(sizeof(HOUR_MARK_ART) / sizeof(HOUR_MARK_ART[0]) == HOUR_MARK_COUNT);
    assert(sizeof(POMODORO_MARK_ART) / sizeof(POMODORO_MARK_ART[0]) == POMODORO_MARK_COUNT);
    for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i)
      assert(strcmp(HOUR_MARK_ART[i].name, HOUR_MARK_NAMES[i]) == 0);
    for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i)
      assert(strcmp(POMODORO_MARK_ART[i].name, POMODORO_MARK_NAMES[i]) == 0);
    // Every mark decodes to exactly MARK_ART_PX rows, with nothing left over,
    // its corners are bare ground, and its ground is exactly ink.
    auto check = [](const MarkArt& art) {
      assert(art.palette[0] == T_INK);
      MarkRunReader reader(art.runs, art.runBytes);
      uint8_t row[MARK_ART_PX];
      for (uint16_t y = 0; y < MARK_ART_PX; ++y) {
        assert(reader.nextRow(row, MARK_ART_PX));
        if (y < 3 || y >= MARK_ART_PX - 3) {
          assert(row[0] == 0 && row[MARK_ART_PX - 1] == 0);
        }
      }
      assert(reader.finished());
      assert(!reader.nextRow(row, MARK_ART_PX));
    };
    for (const MarkArt& art : HOUR_MARK_ART) check(art);
    for (const MarkArt& art : POMODORO_MARK_ART) check(art);
    // A run that would cross the end of a row is damage, not a wrap.
    const uint8_t crossing[] = {0xF1, 0xF1};
    MarkRunReader bad(crossing, sizeof(crossing));
    uint8_t row[20];
    assert(!bad.nextRow(row, 20));
    const uint8_t exact[] = {0x92, 0x93};  // 10 of 2, 10 of 3
    MarkRunReader good(exact, sizeof(exact));
    assert(good.nextRow(row, 20) && row[0] == 2 && row[9] == 2 && row[10] == 3 && good.finished());
    // The silhouette keeps the ground, and spends four tones on everything
    // else, lighter colours taking lighter tones.
    assert(markSilhouetteColour(T_INK, T_INK, T_PAPER) == T_INK);
    assert(markSilhouetteTone(0x0000) == 0 && markSilhouetteTone(0xFFFF) == 3);
    const uint16_t dim = markSilhouetteColour(T_PAPER, T_INK, T_PAPER);
    assert(dim != T_PAPER && (dim >> 11) < (T_PAPER >> 11) &&
           (dim >> 11) >= (T_INK >> 11));
    assert(markSilhouetteColour(0x2104, T_INK, T_PAPER) !=
           markSilhouetteColour(0xC618, T_INK, T_PAPER));
    // Every mark's silhouette, together, spends no more than the four tones.
    uint16_t tones[16];
    uint8_t toneCount = 0;
    auto collect = [&](const MarkArt& art) {
      for (uint8_t i = 0; i < 16; ++i) {
        const uint16_t c = markSilhouetteColour(art.palette[i], T_INK, T_PAPER);
        if (c == T_INK) continue;
        bool seen = false;
        for (uint8_t j = 0; j < toneCount; ++j) seen = seen || tones[j] == c;
        if (!seen) tones[toneCount++] = c;
      }
    };
    for (const MarkArt& art : HOUR_MARK_ART) collect(art);
    for (const MarkArt& art : POMODORO_MARK_ART) collect(art);
    assert(toneCount <= MARK_SILHOUETTE_TONES);
  }

  // ---------------------------------------------------------------------
  // The Marks views
  // ---------------------------------------------------------------------
  {
    char line[24];
    // 412,200 s is 114.5 hours; Spinel is at 250, so 135.5 left, read as 136.
    assert(markDistanceText(true, 412200ull, 0, false, line, sizeof(line)) &&
           strcmp(line, "136 hours to go") == 0);
    assert(markDistanceText(true, 412200ull, 0, true, line, sizeof(line)) &&
           strcmp(line, "136 h left") == 0);
    // The last hour is counted in minutes, rounded up, never "0 hours".
    assert(markDistanceText(true, 10ull * 3600u - 61u, 0, false, line,
                            sizeof(line)) &&
           strcmp(line, "2 minutes to go") == 0);
    assert(markDistanceText(false, 0, 231, false, line, sizeof(line)) &&
           strcmp(line, "19 to go") == 0);
    // A finished ladder has no next mark and says nothing.
    assert(!markDistanceText(true, 2500ull * 3600u, 0, false, line,
                             sizeof(line)) &&
           line[0] == '\0');
    assert(!markDistanceText(false, 0, 2500, false, line, sizeof(line)));
    // Every form fits the buffer the glass gives it, at the longest distances
    // the ladders allow.
    assert(markDistanceText(true, 1000ull * 3600u, 0, false, line,
                            sizeof(line)) &&
           strcmp(line, "1500 hours to go") == 0);
    assert(markDistanceText(false, 0, 1000, false, line, sizeof(line)) &&
           strcmp(line, "1500 to go") == 0);
    // Browsing: the entries a ladder shows, walked from the opening entry.
    uint8_t at = markOpeningEntry(3);
    const uint8_t entries = markEntries(3, HOUR_MARK_COUNT);
    assert(!markEntryIsNext(at, 3));
    at = markEntryAfterDrag(at, entries, false);
    assert(markEntryIsNext(at, 3) && at == 3);
    at = markEntryAfterDrag(at, entries, false);
    assert(at == 3);
    for (int i = 0; i < 5; ++i) at = markEntryAfterDrag(at, entries, true);
    assert(at == 0);
    // Nothing earned: the one entry is the first mark's silhouette.
    assert(markEntries(0, POMODORO_MARK_COUNT) == 1 &&
           markEntryIsNext(markOpeningEntry(0), 0));
  }

  // What one record adds, as the completion screens read it.
  {
    MarkTally tally;
    tally.addWork(10u * 3600u - 600u, 1000);  // ten minutes short of Halite
    for (int i = 0; i < 9; ++i) tally.addPomodoro(1000);
    // A completed Pomodoro of 25 minutes crosses both ladders' first marks.
    MarksCrossed crossed =
        tallyMarkRecord(tally, true, true, 1500u, 5000, 6500);
    assert(crossed.hours == 1 && crossed.pomodoros == 1 && crossed.total() == 2);
    assert(tally.hourAt[0] == 6500 && tally.pomodoroAt[0] == 6500);
    // The next crosses nothing.
    crossed = tallyMarkRecord(tally, true, true, 1500u, 7000, 8500);
    assert(crossed.total() == 0);
    // A break adds nothing; an undated record falls back to start + duration.
    crossed = tallyMarkRecord(tally, false, false, 100000u, 0, 0);
    assert(crossed.total() == 0 && tally.workSeconds < 11u * 3600u);
    crossed = tallyMarkRecord(tally, true, false, 15u * 3600u, 9000, 0);
    assert(crossed.hours == 1 && crossed.pomodoros == 0 &&
           tally.hourAt[1] == 9000 + 15 * 3600);
  }

  // The dashboard's ring: the step being climbed, not the whole ladder.
  {
    assert(markProgressPermille(true, 0, 0) == 0);
    assert(markProgressPermille(true, 5u * 3600u, 0) == 500);   // half of 10 h
    assert(markProgressPermille(true, 10u * 3600u, 0) == 0);    // Halite, from 10 to 25
    assert(markProgressPermille(true, 175u * 3600u / 10u, 0) == 500);  // 17.5 h
    assert(markProgressPermille(true, 2500ull * 3600u, 0) == 1000);
    assert(markProgressPermille(true, 9000ull * 3600u, 0) == 1000);
    assert(markProgressPermille(false, 0, 5) == 500);
    assert(markProgressPermille(false, 0, 30) == 500);          // 10 to 50
    assert(markProgressPermille(false, 0, 2499) == 999);
    assert(markProgressPermille(false, 0, 2500) == 1000);
  }

  // The web's grouped counts and distances.
  {
    char t[32];
    groupThousands(0, t, sizeof(t));        assert(strcmp(t, "0") == 0);
    groupThousands(999, t, sizeof(t));      assert(strcmp(t, "999") == 0);
    groupThousands(1000, t, sizeof(t));     assert(strcmp(t, "1,000") == 0);
    groupThousands(2500, t, sizeof(t));     assert(strcmp(t, "2,500") == 0);
    groupThousands(1234567, t, sizeof(t));  assert(strcmp(t, "1,234,567") == 0);
    groupThousands(1234567, t, 6);          assert(strcmp(t, "1,234") == 0);
    assert(markDistanceWebText(true, 1000ull * 3600u - 1u, 0, t, sizeof(t)) &&
           strcmp(t, "1 minute to go") == 0);
    assert(markDistanceWebText(true, 0, 0, t, sizeof(t)) &&
           strcmp(t, "10 hours to go") == 0);
    assert(markDistanceWebText(true, 1000ull * 3600u, 0, t, sizeof(t)) &&
           strcmp(t, "1,500 hours to go") == 0);
    assert(markDistanceWebText(false, 0, 999, t, sizeof(t)) &&
           strcmp(t, "1 Pomodoro to go") == 0);
    assert(markDistanceWebText(false, 0, 1000, t, sizeof(t)) &&
           strcmp(t, "1,500 Pomodoros to go") == 0);
    assert(!markDistanceWebText(false, 0, 2500, t, sizeof(t)));
  }

  // Diagnostics. Crashes and power faults keep the log from before them; an
  // ordinary restart, a wake or a power-on does not count as either.
  assert(resetCauseIsCrash(ResetCause::Panic));
  assert(resetCauseIsCrash(ResetCause::TaskWatchdog));
  assert(resetCauseIsCrash(ResetCause::CpuLockup));
  assert(!resetCauseIsCrash(ResetCause::Software));
  assert(!resetCauseIsCrash(ResetCause::DeepSleep));
  assert(!resetCauseIsCrash(ResetCause::Brownout));
  assert(resetCauseKeepsLog(ResetCause::Brownout));
  assert(!resetCauseKeepsLog(ResetCause::PowerOn));
  assert(strcmp(resetCauseText(200), "unknown") == 0);
  for (uint8_t cause = 0; cause <= ResetCause::CpuLockup; ++cause) {
    assert(resetCauseText(cause)[0] != '\0');
  }

  // Both sensors silent is the only verdict that names another board.
  assert(boardVerdict(true, true) == BoardVerdict::Supported);
  assert(boardVerdict(false, true) == BoardVerdict::NoTouch);
  assert(boardVerdict(true, false) == BoardVerdict::NoMotion);
  assert(boardVerdict(false, false) == BoardVerdict::Unrecognised);

  // The log ring: indexes read back from uninitialised memory are refused,
  // reads come out oldest first, and a wrap keeps only the newest bytes.
  {
    assert(!logRingValid(8, 8, 0));
    assert(!logRingValid(8, 0, 9));
    assert(!logRingValid(0, 0, 0));
    assert(logRingValid(8, 7, 8));
    char ring[8] = {};
    uint16_t head = 0, used = 0;
    logRingAppend(ring, 8, head, used, "abc", 3);
    char out[16] = {};
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 3);
    assert(memcmp(out, "abc", 3) == 0);
    logRingAppend(ring, 8, head, used, "defghij", 7);  // ten bytes into eight
    assert(used == 8);
    memset(out, 0, sizeof(out));
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 8);
    assert(memcmp(out, "cdefghij", 8) == 0);
    // In pieces, from an offset, as the report streams it.
    assert(logRingRead(ring, 8, head, used, 5, out, 2) == 2);
    assert(memcmp(out, "hi", 2) == 0);
    assert(logRingRead(ring, 8, head, used, 8, out, 2) == 0);
    // A single write longer than the ring keeps its own tail.
    logRingAppend(ring, 8, head, used, "0123456789AB", 12);
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 8);
    assert(memcmp(out, "456789AB", 8) == 0);
    // Corrupt indexes read as empty rather than out of bounds.
    assert(logRingRead(ring, 8, 9, 3, 0, out, sizeof(out)) == 0);
  }
  assert(reportSafeChar('a') == 'a');
  assert(reportSafeChar('\n') == '\n');
  assert(reportSafeChar('\x01') == '?');
  assert(reportSafeChar(static_cast<char>(0xC3)) == '?');
  {
    char text[16];
    durationShortText(40, text, sizeof(text));
    assert(strcmp(text, "40s") == 0);
    durationShortText(312, text, sizeof(text));
    assert(strcmp(text, "5m 12s") == 0);
    durationShortText(2 * 3600 + 600, text, sizeof(text));
    assert(strcmp(text, "2h 10m") == 0);
    durationShortText(3 * 86400 + 4 * 3600 + 59, text, sizeof(text));
    assert(strcmp(text, "3d 4h") == 0);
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
    const uint16_t all = allLessonsLearned();
    for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
      assert(lessonLearned(all, static_cast<Lesson>(i)));
      assert(noteLessonUse(all, static_cast<Lesson>(i)) == all);
    }
    assert(all == 0x0AAA);
    assert(initialLessons(false) == 0);
    assert(initialLessons(true) == all);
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

  // The practice marker: forward only, carried past anything skipped, and
  // one frame per strip stage.
  {
    uint8_t stage = 0;
    stage = practiceStageAfter(stage, PracticeEvent::Provisional);
    assert(stage == 1);
    stage = practiceStageAfter(stage, PracticeEvent::Established);
    assert(stage == 2);
    // A second Provisional (the switch starting) does not send it back.
    stage = practiceStageAfter(stage, PracticeEvent::Provisional);
    assert(stage == 2);
    // The base before the lift or the finish: straight on to frame 7.
    stage = practiceStageAfter(stage, PracticeEvent::BreakSide);
    assert(stage == 7);
    stage = practiceStageAfter(stage, PracticeEvent::Lifted);
    assert(stage == 7);
    stage = practiceStageAfter(stage, PracticeEvent::Summary);
    assert(stage == PRACTICE_DONE);
    assert(static_cast<uint8_t>(PracticeEvent::Summary) + 1 == PRACTICE_DONE);
    assert(PRACTICE_KEEPALIVE_MS > 1500 * 10);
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

  // History segments are sealed inside twelve LittleFS blocks, whatever line
  // crosses the threshold. At 48 KB exactly every segment spilled a few
  // hundred bytes into a thirteenth block, which the partition paid for whole.
  {
    const uint32_t capacity = littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS,
                                                   LITTLEFS_BLOCK_BYTES);
    assert(capacity == 49076);
    // The old threshold could not fit: its crossing line always overflowed.
    assert(48u * 1024u > capacity);
    // A sealed segment is threshold - 1 plus one line at the most.
    for (uint32_t line : {139u, 222u, 237u, HISTORY_LINE_MAX_BYTES}) {
      uint32_t size = 0;
      while (size < HISTORY_SEGMENT_BYTES) size += line;
      assert(size <= capacity);
    }
    // The longest note the cube can write, with the store's checksum and both
    // line endings, stays inside the bound the threshold leaves.
    std::string longNote(HISTORY_NOTE_MAX_CHARS, '"');
    HistoryAmendment note;
    note.kind = HistoryRecordKind::Note;
    note.segBack = 65535;
    note.offset = UINT32_MAX;
    note.target = UINT32_MAX;
    note.sessionId = UINT32_MAX;
    char payload[HISTORY_AMENDMENT_PAYLOAD_MAX];
    const size_t length = formatHistoryAmendment(note, longNote.c_str(), payload,
                                                 sizeof(payload));
    assert(length > HISTORY_NOTE_MAX_CHARS);
    assert(length + 17 + 4 <= HISTORY_LINE_MAX_BYTES);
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

  return 0;
}
