#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Hardware-independent logic shared by the firmware and desktop tests.
//
// It is split by topic across the Core*.h headers below, each including the
// ones it uses, and this header includes them all in that order, so the
// sketch and the host tests include this one file as they always have.

#include "CoreSides.h"
#include "CoreColour.h"
#include "CoreTimer.h"
#include "CoreReminders.h"
#include "CoreSettings.h"
#include "CoreTime.h"
#include "CoreNetwork.h"
#include "CoreLayout.h"
#include "CoreBattery.h"
#include "CorePip.h"
#include "CorePower.h"
#include "CoreDiagnostics.h"
#include "CoreHistory.h"
#include "CoreMarks.h"
#include "CoreQr.h"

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
