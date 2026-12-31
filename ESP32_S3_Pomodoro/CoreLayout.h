#pragma once

// Layout, touch and text fit: the circular safe area, the menu ring, panel
// rotation, swipes, the slide and the swing, touch targets, and the four views.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
         : entry == MENU_LIFE_SUPPORT  ? "Reminders"
         : entry == MENU_WIFI_STATUS   ? "WiFi status"
         : entry == MENU_WIFI_PASSWORD ? "WiFi password"
         : entry == MENU_BATTERY       ? "Battery status"
         : entry == MENU_STORAGE       ? "Storage"
         : entry == MENU_DEVICE_PIN    ? "Device PIN"
         : entry == MENU_ABOUT         ? "About"
         : entry == MENU_TODAY         ? "Today"
                                       : "";
}

// The setup wizard: Wi-Fi, how the cube works, sides, orientation, practice.
// Practice asks for nothing and can be skipped, and it is the last step: its
// Finish setup is where setup ends, rather than a page of credentials after
// it. Setup saved still gives the PIN and address. There is no welcome step:
// the sign-in page the owner meets first carries the welcome, so the first
// step asks something.
constexpr uint8_t SETUP_WIFI_STEP = 1;
constexpr uint8_t SETUP_HABITS_STEP = 2;
constexpr uint8_t SETUP_SIDES_STEP = 3;
constexpr uint8_t SETUP_CALIBRATION_STEP = 4;
constexpr uint8_t SETUP_PRACTICE_STEP = 5;
constexpr uint8_t SETUP_STEPS = SETUP_PRACTICE_STEP;

// What the glass says the browser is doing, once a browser is signed in: the
// step's name in the 12 pt face and a line under it, above the PIN. Short on
// purpose - the page says it in full, and the glass only has to show that the
// cube knows where the owner is. Step 0 is a browser signed in that has not
// opened a setup page yet. check_layout.py measures every string here.
constexpr const char* setupStepTitle(uint8_t step) {
  return step == SETUP_WIFI_STEP          ? "Wi-Fi"
         : step == SETUP_HABITS_STEP      ? "How it works"
         : step == SETUP_SIDES_STEP       ? "Your sides"
         : step == SETUP_CALIBRATION_STEP ? "Calibration"
         : step == SETUP_PRACTICE_STEP    ? "Practice"
                                          : "Setup continues";
}
constexpr const char* setupStepLine(uint8_t step) {
  return step == SETUP_WIFI_STEP          ? "Choose your network"
         : step == SETUP_HABITS_STEP      ? "Timing, screen, reminders"
         : step == SETUP_SIDES_STEP       ? "Name what each times"
         : step == SETUP_CALIBRATION_STEP ? "Each side in turn"
         : step == SETUP_PRACTICE_STEP    ? "Follow your phone"
                                          : "in your browser";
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
// maxBelow caps the reach downwards alone, for a control that sits over text a
// finger may aim at for some other reason: the menu's Close pill, over the
// entry's name, which is part of the middle and presses it.
constexpr bool inTarget(int16_t px, int16_t py, int16_t x, int16_t y,
                        int16_t width, int16_t height,
                        int16_t maxBelow = MIN_TARGET_PX) {
  return px >= x - targetSlop(width) && px < x + width + targetSlop(width) &&
         py >= y - targetSlop(height) &&
         py < y + height + (targetSlop(height) < maxBelow ? targetSlop(height)
                                                          : maxBelow);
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

// The device menu lets go of the glass (P2, and A5's timeout): after a minute
// untouched it closes, back to the screen it opened over. Device PIN and Wi-Fi
// password are read as the ring reaches them, so this is also what takes a
// credential off a cube left on the desk with the menu open.
constexpr uint32_t MENU_CLOSE_MS = 60000UL;

enum class MenuTimeout : uint8_t { None, Close };

inline MenuTimeout menuTimeoutAction(uint32_t sinceTouchMs) {
  return sinceTouchMs >= MENU_CLOSE_MS ? MenuTimeout::Close : MenuTimeout::None;
}

// Whether a face standing over a running timer survives the cube being moved.
// Every other face is an answer the timer is owed, and picking the cube up is
// the answer, so they collapse and the pause lands on the timer. The menu is
// not about the timer at all: an owner reading the address or stepping the
// brightness with the cube in their hand lost the menu to the first movement. It
// stays, and the timer pauses behind it - movement still counts nothing.
constexpr bool motionKeepsMenu(bool menuOpen) { return menuOpen; }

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

// A new cube opens standby on Pip and the timers on the digits.
constexpr uint8_t viewMemoryDefault() {
  return static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) | VIEW_MEMORY_STANDBY_FACE);
}

constexpr uint8_t viewMemoryLoaded(uint8_t stored, bool present) {
  return present && (stored >> 6) == VIEW_MEMORY_VERSION && (stored & 0x3C) == 0
             ? stored
             : viewMemoryDefault();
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
