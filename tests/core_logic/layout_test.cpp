// Host tests for CoreLayout.h, one of the topic headers CoreLogic.h includes.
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

void testLayout() {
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

    // The menu's Close, 64 x 28 at (88, T_MENU_CLOSE_Y), over the entry's
    // name: it reaches only the ordinary slop downwards, stopping short of the
    // name, and the full growth upwards.
    {
      const int16_t top = T_MENU_CLOSE_Y;
      const int16_t below = top + 28;
      assert(inTarget(120, below + HIT_SLOP_PX - 1, 88, top, 64, 28,
                      HIT_SLOP_PX));
      assert(!inTarget(120, below + HIT_SLOP_PX, 88, top, 64, 28,
                       HIT_SLOP_PX));
      assert(below + HIT_SLOP_PX <= T_MENU_NAME_Y);
      assert(inTarget(120, top - 20, 88, top, 64, 28, HIT_SLOP_PX));
      assert(!inTarget(120, top - 21, 88, top, 64, 28, HIT_SLOP_PX));
      // A cap larger than the growth changes nothing.
      assert(inTarget(120, below + 19, 88, top, 64, 28, 40) &&
             !inTarget(120, below + 20, 88, top, 64, 28, 40));
    }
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
        "Reminders",     "WiFi status",    "WiFi password", "Battery status",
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

  // The setup glass names every step the browser can be on, each differently,
  // and says something for a browser that has opened none yet. The practice
  // is the last step.
  {
    assert(SETUP_PRACTICE_STEP == SETUP_STEPS);
    for (uint8_t step = 0; step <= SETUP_STEPS; ++step) {
      assert(strlen(setupStepTitle(step)) > 0);
      assert(strlen(setupStepLine(step)) > 0);
      for (uint8_t other = 0; other < step; ++other) {
        assert(strcmp(setupStepTitle(step), setupStepTitle(other)) != 0);
      }
    }
    assert(strcmp(setupStepTitle(SETUP_PRACTICE_STEP), "Practice") == 0);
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

  // The menu lets go (P2, A5) after a minute untouched.
  {
    assert(menuTimeoutAction(0) == MenuTimeout::None);
    assert(menuTimeoutAction(MENU_CLOSE_MS - 1) == MenuTimeout::None);
    assert(menuTimeoutAction(MENU_CLOSE_MS) == MenuTimeout::Close);
  }

  // Moving the cube pauses the timer behind the menu rather than closing it.
  {
    assert(motionKeepsMenu(true));
    assert(!motionKeepsMenu(false));
  }
}
