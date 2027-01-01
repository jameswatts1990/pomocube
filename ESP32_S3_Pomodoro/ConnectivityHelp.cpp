// Help at /help: the gestures and screens drawn from the firmware's own
// geometry, and the figures setup borrows from it.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "FirmwareInfo.h"
#include "LifeArt.h"
#include "LockMark.h"
#include "Theme.h"

#include <string.h>
#include <time.h>

namespace {

// A delay as the help page says it: "2 minutes", "an hour". The settings keep
// seconds because the form does; the owner reading the page thinks in minutes.
String minutesPhrase(uint32_t seconds) {
  if (seconds >= 3600UL && seconds % 3600UL == 0) {
    const uint32_t hours = seconds / 3600UL;
    if (hours == 1) return String("an hour");
    String out(hours);
    out += " hours";
    return out;
  }
  const uint32_t minutes = (seconds + 30UL) / 60UL;
  if (minutes <= 1) return String("a minute");
  String out(minutes);
  out += " minutes";
  return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// The help page
// ---------------------------------------------------------------------------
// What the cube does, drawn rather than written down. Prose about a gesture
// drifts from the firmware silently - nothing fails, the page simply starts
// describing a device that no longer exists - so every figure here is built
// from the constants the cube itself draws with: the swipe bands from
// SWIPE_BAND_ROWS, the face from the FACE_* geometry, the screens from the pill
// rectangles and text rows the render functions pass. Inline SVG for the reason
// the history charts are: the site may load nothing from anywhere
// (DESIGN.md 18), and nothing but this device can describe this device.

namespace {

// The gesture frame is 260 x 320 rather than the panel's own 240 square,
// because the hand has to come from somewhere. The room below the glass is
// where the owner's hand actually arrives from, and a finger cropped at the rim
// of the screen it is touching reads as a sticker rather than a hand.
constexpr int G_CX = 130;
constexpr int G_CY = 118;
constexpr int G_R = 112;  // standing for the panel's 120
constexpr int G_TOP = G_CY - G_R;
constexpr int G_LEFT = G_CX - G_R;
// A quarter of the drawn glass, because SWIPE_BAND_ROWS is a quarter of the
// real one. Derived rather than typed: a figure claiming a band the firmware
// does not watch would be teaching a gesture that does not work.
constexpr int G_BAND = 2 * G_R * SWIPE_BAND_ROWS / 240;
// The mark's own lime, which every gesture is drawn in. Not a side accent here
// - a gesture belongs to no activity - and the one colour on this page that has
// to read against both the ink glass and the ink card behind it.
constexpr const char* G_LIME = "#dfff72";
constexpr const char* G_TRACK = "#232a24";  // a shade down from T_TRACK_INK

String n(int value) { return String(value); }

// The glass: a bezel, and the panel inside it drawn darker than the card it
// sits on, so the screen reads as a screen rather than as a hole in the page.
String gGlass() {
  return "<circle cx='130' cy='118' r='120' fill='#2b322d'/>"
         "<circle cx='130' cy='118' r='112' fill='#0b0f0d'/>";
}

// One dashed rule where a band ends. Never at the rim: a band's outer edge is
// the edge of the glass, and a dashed line drawn along it would read as part of
// the bezel rather than as the threshold this figure is about.
String gRule(int y) {
  return "<line x1='" + n(G_LEFT) + "' y1='" + n(y) + "' x2='" +
         n(G_LEFT + 2 * G_R) + "' y2='" + n(y) + "' stroke='" + G_LIME +
         "' stroke-width='2' stroke-dasharray='5 7' opacity='.45'/>";
}

// A band the firmware is genuinely watching, clipped to the glass. Depths come
// from G_BAND above - the two rim bands are one deep and the middle is what
// they leave over, exactly as CoreLogic defines them - so these are drawings of
// the thresholds rather than pictures that resemble them.
String gBand(int top, int depth, bool ruleTop, bool ruleBottom) {
  String out = "<g clip-path='url(#ph-clip)'>"
               "<rect x='" + n(G_LEFT) + "' y='" + n(top) + "' width='" +
               n(2 * G_R) + "' height='" + n(depth) + "' fill='" + G_LIME +
               "' opacity='.12'/>";
  if (ruleTop) out += gRule(top);
  if (ruleBottom) out += gRule(top + depth);
  return out + "</g>";
}

// The activity ring, at the radius the panel's own ring lands on once its 120
// is drawn as 112. Three of the eight gestures are offered from a running timer
// and from nowhere else, so the ring is how those cards say which screen they
// are talking about without spending a line of copy on it.
String gRing(const String& accent) {
  return "<circle cx='130' cy='118' r='104' fill='none' stroke='" +
         String(G_TRACK) + "' stroke-width='9'/>"
         "<circle cx='130' cy='118' r='104' fill='none' stroke='" + accent +
         "' stroke-width='9' stroke-linecap='round' stroke-dasharray='404 250'"
         " transform='rotate(-90 130 118)'/>";
}

// renderTimer()'s grabbers (DESIGN.md 21c) at the figure's scale, from the
// firmware's own rows, so a grabber that moves on the glass moves here too.
String gGrabbers() {
  const float k = 2.0f * G_R / 240.0f;
  String out;
  for (const int16_t row : {T_GRABBER_TOP_Y, T_GRABBER_BOTTOM_Y}) {
    out += "<rect x='";
    out += String(G_CX - T_GRABBER_W * k / 2.0f, 1);
    out += "' y='";
    out += String(G_TOP + row * k, 1);
    out += "' width='";
    out += String(T_GRABBER_W * k, 1);
    out += "' height='";
    out += String(T_GRABBER_H * k, 1);
    out += "' rx='";
    out += String(T_GRABBER_H * k / 2.0f, 1);
    out += "' fill='#aeb6af'/>";
  }
  return out;
}

// The hand, placed by its fingertip: one translate to the contact point and one
// rotation about it. That is how a finger meets a screen, and it means a
// gesture is positioned by the only coordinate it has - where the press lands.
// 18 degrees off vertical throughout, which is the lean a hand reaching a cube
// on a desk makes and is enough that the fist clears the trail.
String gHand(int x, int y) {
  return "<use href='#ph-hand' transform='translate(" + n(x) + "," + n(y) +
         ") rotate(18) scale(1.12)'/>";
}

// The travel, drawn UNDER the hand so the finger sits on the line it follows
// rather than beside it. The arrowhead is the whole gesture: the two rim bands
// are mirror images, and a pull that starts at the bottom and continues
// downwards is a finger sliding off the rim, not a request (CoreLogic.h).
String gTrail(int x, int fromY, int toY) {
  const int dir = toY > fromY ? 1 : -1;
  const int base = toY - dir * 21;
  return "<line x1='" + n(x) + "' y1='" + n(fromY) + "' x2='" + n(x) +
         "' y2='" + n(base) + "' stroke='" + G_LIME +
         "' stroke-width='7' stroke-linecap='round'/>"
         "<path d='M" + n(x - 17) + " " + n(base) + " L" + n(x) + " " + n(toY) +
         " L" + n(x + 17) + " " + n(base) + " Z' fill='" + G_LIME + "'/>";
}

// Two heads on one line, because both directions are the gesture: the four views
// wrap at both ends, so either way reaches every one of them.
String gSweep(int y, int left, int right) {
  return "<line x1='" + n(left + 21) + "' y1='" + n(y) + "' x2='" +
         n(right - 21) + "' y2='" + n(y) + "' stroke='" + G_LIME +
         "' stroke-width='7' stroke-linecap='round'/>"
         "<path d='M" + n(left + 21) + " " + n(y - 17) + " L" + n(left) + " " +
         n(y) + " L" + n(left + 21) + " " + n(y + 17) + " Z' fill='" + G_LIME +
         "'/><path d='M" + n(right - 21) + " " + n(y - 17) + " L" + n(right) +
         " " + n(y) + " L" + n(right - 21) + " " + n(y + 17) + " Z' fill='" +
         G_LIME + "'/>";
}

// The same two heads, upright: a Marks view browses its ladder both ways.
String gSweepUpright(int x, int top, int bottom) {
  return "<line x1='" + n(x) + "' y1='" + n(top + 21) + "' x2='" + n(x) +
         "' y2='" + n(bottom - 21) + "' stroke='" + G_LIME +
         "' stroke-width='7' stroke-linecap='round'/>"
         "<path d='M" + n(x - 17) + " " + n(top + 21) + " L" + n(x) + " " +
         n(top) + " L" + n(x + 17) + " " + n(top + 21) + " Z' fill='" + G_LIME +
         "'/><path d='M" + n(x - 17) + " " + n(bottom - 21) + " L" + n(x) +
         " " + n(bottom) + " L" + n(x + 17) + " " + n(bottom - 21) +
         " Z' fill='" + G_LIME + "'/>";
}

// Contact, as rings leaving the point rather than as a star: the mark has to
// survive being drawn under a finger that covers most of it.
//
// Placed, because not every tap this page teaches lands in the middle any more:
// standby answers its Start session button rather than the whole glass, and a
// ripple drawn at the centre would be a picture of the gesture the firmware
// stopped offering. Rings that then run past the rim are cut by the glass, the
// way gBand's are - the alternative, shrinking them to fit, would make the same
// gesture a different weight of mark on different cards.
String gRipple(int cx = G_CX, int cy = G_CY) {
  const String centre = "' cx='" + n(cx) + "' cy='" + n(cy);
  return "<g clip-path='url(#ph-clip)'><circle r='28" + centre +
         "' fill='none' stroke='" + String(G_LIME) + "' stroke-width='7'"
         " opacity='.95'/><circle r='48" + centre + "' fill='none' stroke='" +
         String(G_LIME) + "' stroke-width='5' opacity='.5'/><circle r='68" +
         centre + "' fill='none' stroke='" + String(G_LIME) +
         "' stroke-width='3.5' opacity='.24'/></g>";
}

// The hold, as an arc closing around the contact. The one gesture whose subject
// is time rather than travel, and a filling ring is the mark this device
// already uses for time passing - so it needs no explaining here.
String gHold() {
  return "<circle cx='130' cy='118' r='86' fill='none' stroke='" +
         String(G_TRACK) + "' stroke-width='8'/>"
         "<circle cx='130' cy='118' r='86' fill='none' stroke='" +
         String(G_LIME) + "' stroke-width='8' stroke-linecap='round'"
         " stroke-dasharray='400 141' transform='rotate(-90 130 118)'/>";
}

// The menu ring as the sleep timer: twelve segments on the menu band's own
// radii, scaled from the panel's 120 to this frame's 112, emptied and then
// filled clockwise from the segment centred on twelve to two
// thirds of the way round. Built from T_MENU_* and SLEEP_HOLD_* so a band, a
// parting or a reorder that moves on the glass moves here too.
String gSleepHold() {
  const float scale = static_cast<float>(G_R) / 120.0f;
  const float mid =
      (T_MENU_RING_OUTER + T_MENU_RING_INNER) / 2.0f * scale;
  const float band = (T_MENU_RING_OUTER - T_MENU_RING_INNER) * scale;
  const float arc = 2.0f * 3.14159265f * mid;
  const float seg = arc / static_cast<float>(T_MENU_SEGMENTS);
  const float gap = arc * (2.0f * T_MENU_SEGMENT_GAP_DEGREES) / 360.0f;
  const String rotate =
      String(T_ARC_ZERO_OFFSET_DEGREES - T_MENU_SEGMENT_DEGREES / 2.0f +
                 T_MENU_SEGMENT_GAP_DEGREES, 2) + " 130 118";
  // Eight segments filled: the timer two thirds of the way to sleep.
  String dashes;
  for (uint8_t i = 0; i < 8; ++i) {
    dashes += String(seg - gap, 1);
    dashes += i < 7 ? " " + String(gap, 1) + " " : " ";
  }
  dashes += String(arc, 1);
  String out = "<circle cx='130' cy='118' r='";
  out += String(mid, 1);
  out += "' fill='none' stroke='";
  out += G_TRACK;
  out += "' stroke-width='";
  out += String(band, 1);
  out += "' stroke-dasharray='";
  out += String(seg - gap, 1);
  out += " ";
  out += String(gap, 1);
  out += "' transform='rotate(";
  out += rotate;
  out += ")'/><circle cx='130' cy='118' r='";
  out += String(mid, 1);
  out += "' fill='none' stroke='";
  out += G_LIME;
  out += "' stroke-width='";
  out += String(band, 1);
  out += "' stroke-dasharray='";
  out += dashes;
  out += "' transform='rotate(";
  out += rotate;
  out += ")'/><text x='130' y='134' text-anchor='middle' font-size='46'"
         " font-weight='700' fill='#f3f1eb'>1</text>";
  return out;
}

// Enough of the standby face to be recognised under a finger: the hairline rim,
// the date, and the Start session button.
//
// The button is drawn at renderClock()'s own rectangle - 60,174 by 120x28 -
// carried into this frame's 112-for-120 glass, because it is the target one of
// the cards below asks the owner to hit. A figure that put it anywhere else
// would be teaching the wrong place to press.
String gStandby() {
  return "<circle cx='130' cy='118' r='109' fill='none' stroke='" +
         String(G_TRACK) + "' stroke-width='2'/>"
         // The date row and the button, and deliberately not the clock between
         // them: the hold lands in the middle of the glass, so the arc and the
         // finger would be drawn straight through the one thing on this face
         // worth reading. The rim and these two marks say which screen it is;
         // the sentence beside the figure says the rest.
         "<rect x='106' y='50' width='48' height='9' rx='4.5' fill='#2b322d'/>"
         "<rect x='74' y='168' width='112' height='26' rx='13' fill='#2b322d'/>";
}

// The one gesture with no glass in it, because the one gesture that is not a
// touch. The cube is drawn in the reference pose the numbering is defined from,
// with the owner's own four colours on its walls - so the card that teaches the
// turn is also the card that says what turning it to each side will start.
String gTurn(const String& c1, const String& c2, const String& c3,
             const String& c4) {
  return "<path d='M44 74 Q130 0 216 74' fill='none' stroke='" + String(G_LIME) +
         "' stroke-width='8' stroke-linecap='round'/>"
         "<path d='M230 86 L200 80 L220 58 Z' fill='" + String(G_LIME) + "'/>"
         "<g stroke='#0b0f0d' stroke-width='3' stroke-linejoin='round'>"
         "<path d='M34 96 L34 286 L72 249 L72 133 Z' fill='" + c1 + "'/>"
         "<path d='M34 96 L226 96 L188 133 L72 133 Z' fill='" + c2 + "'/>"
         "<path d='M226 96 L226 286 L188 249 L188 133 Z' fill='" + c3 + "'/>"
         "<path d='M34 286 L226 286 L188 249 L72 249 Z' fill='" + c4 + "'/>"
         "<rect x='72' y='133' width='116' height='116' rx='12' fill='#161c18'/>"
         "</g><circle cx='130' cy='191' r='46' fill='#0b0f0d'/>";
}

// The second gesture that is not a touch: the cube seen side-on, lying on its
// glass. The glass is drawn as the dark strip against the desk rather than
// hidden, because the whole point of the card is which face is down; the turn
// that put it there is the lime arc gTurn() uses, so the two cards read as
// the same kind of move.
String gGlassDown() {
  return "<path d='M52 132 Q130 40 208 132' fill='none' stroke='" +
         String(G_LIME) + "' stroke-width='8' stroke-linecap='round'/>"
         "<path d='M222 144 L192 138 L212 116 Z' fill='" + String(G_LIME) +
         "'/>"
         "<rect x='20' y='278' width='220' height='6' rx='3' fill='#2b322d'/>"
         "<rect x='70' y='158' width='120' height='120' rx='12' fill='#39413a'"
         " stroke='#0b0f0d' stroke-width='3'/>"
         "<rect x='82' y='264' width='96' height='12' rx='6' fill='#0b0f0d'/>"
         "<text x='130' y='226' text-anchor='middle' fill='#f3f1eb'"
         " font-size='26' font-weight='850'>6</text>"
         "<text x='130' y='252' text-anchor='middle' fill='#aeb6af'"
         " font-size='12' font-weight='800'>DOWN</text>";
}

}  // namespace

String Connectivity::helpSprite() {
  return
      "<svg class='sprite' aria-hidden='true' focusable='false'><defs>"
      // The pointing hand: an index finger, a fist, three folded knuckles and a
      // thumb, with the fingertip at the origin pointing up the -y axis. Built
      // from primitives rather than traced as a path for the reason the
      // life-support icons are (AppController.cpp): each shape is legible on
      // its own, and the silhouette can be judged at the size it is drawn at.
      //
      // WHICH finger it is comes from where the fist sits under it, not from
      // the finger: one rising out of the middle of a fist, with knuckles
      // banked either side of it, is a different gesture entirely and an
      // offensive one in much of the world. So the fist is offset to the right
      // of the tip, the thumb sits below the finger on the SAME side, and the
      // three folded fingers fall away from both - the arrangement a real hand
      // makes when it points, and the one that cannot be read the other way.
      //
      // The tip stays at the origin through all of it. Every gesture places
      // this hand by its fingertip and rotates about that point, so moving the
      // origin would move every contact point with it.
      "<g id='ph-hand-shape'>"
      "<rect x='-9' y='0' width='18' height='50' rx='9'/>"
      "<rect x='-12' y='34' width='46' height='54' rx='18'/>"
      // Descending, the way folded fingers actually sit: the middle knuckle
      // stands proudest and the little one barely clears the fist.
      "<circle cx='14' cy='37' r='9.5'/>"
      "<circle cx='26' cy='41' r='8.5'/>"
      "<circle cx='34' cy='49' r='7'/>"
      "<rect x='-28' y='50' width='27' height='18' rx='9'"
      " transform='rotate(-28 -15 59)'/>"
      "</g>"
      // Drawn twice: a fattened ink pass for the silhouette, then the paper
      // fill on top of it. Stroking the shapes themselves would draw every
      // internal seam - the finger against the fist, the thumb against both -
      // and turn a hand into an exploded diagram of one.
      "<g id='ph-hand'>"
      "<use href='#ph-hand-shape' fill='#141916' stroke='#141916'"
      " stroke-width='9' stroke-linejoin='round'/>"
      "<use href='#ph-hand-shape' fill='#f3f1eb'/></g>"
      // The bands are rectangles and the glass is not, so every band is drawn
      // through this. Without it a highlight of the top quarter squares off the
      // shoulders of a circle the hardware would have cut (DESIGN.md 6).
      "<clipPath id='ph-clip'><circle cx='130' cy='118' r='112'/></clipPath>"
      "</defs></svg>";
}

String Connectivity::helpGesture(const char* eyebrow, const char* title,
                                 const String& body, const char* when,
                                 const String& art) {
  // The label carries the eyebrow and the title rather than a description of
  // the drawing: a reader who cannot see the figure is owed what it means, and
  // the sentence beside it already says the rest.
  String out = "<article class='gesture'><svg viewBox='0 0 260 320' role='img'"
               " aria-label='";
  out += htmlEscape(String(eyebrow) + ": " + String(title));
  out += "'>" + art + "</svg><div><p class='eyebrow'>" + String(eyebrow) +
         "</p><h3>" + String(title) + "</h3><p>" + body + "</p>";
  if (when && *when) {
    out += "<p class='gesture-when'>" + String(when) + "</p>";
  }
  return out + "</div></article>";
}

String Connectivity::helpScreen(const char* title, const String& body,
                                const String& art, const char* show) {
  // Accumulated with += rather than returned as one operator+ chain: a failed
  // reallocation inside operator+ empties the whole temporary instead of
  // truncating it, and seven of these make up the screens section.
  String out = "<article class='screen'><svg viewBox='0 0 240 240' role='img'"
               " aria-label='";
  out += htmlEscape(String(title));
  out += "'>";
  out += art;
  out += "</svg><b>";
  out += title;
  out += "</b><p>";
  out += body;
  // Inside the caption rather than after it: the card is a three-row subgrid
  // (title, figure, caption) shared across its row, and a fourth child would
  // fall out of it.
  if (show) {
    out += "<span class='show-on-cube'><button type='button' class='secondary' data-show='";
    out += show;
    out += "'>Show on the cube</button><span aria-live='polite'></span></span>";
  }
  out += "</p></article>";
  return out;
}

namespace {

// The screens section draws at the panel's OWN 240 square, so every coordinate
// below is the one AppController hands the display and the two cannot drift.
// Type is the exception and has to be translated: the device sets five
// generated GFXfont faces at 141 DPI, and what carries across to a browser is
// the cap height rather than the point size. 9 pt is a 17 px em there, 12 pt a
// 23, 18 pt a 35, 24 pt a 47 - measured off the yAdvance in each header, not
// guessed, and the reason a row given as y sits at y plus its cap height here:
// centred() takes y as the TOP of the ink and SVG takes it as the baseline.
constexpr int S_META = 17;   // 9 pt, and the eyebrow face too
constexpr int S_BODY = 23;   // 12 pt
constexpr int S_TITLE = 35;  // 18 pt
constexpr int S_HERO = 47;   // 24 pt, digits only

String sText(const String& text, int y, int size, int cap, const String& fill,
             const char* weight = "800", const char* tracking = "0") {
  return "<text x='120' y='" + n(y + cap) + "' text-anchor='middle' fill='" + fill +
         "' font-size='" + n(size) + "' font-weight='" + String(weight) +
         "' letter-spacing='" + String(tracking) + "'>" + text + "</text>";
}

// The eyebrow: uppercase, tracked .14em. The device applies that per character
// because GFXfont rendering has no tracking control; the browser has one, so it
// gets the same figure as a letter-spacing rather than the same workaround.
String sEyebrow(String text, int y, const String& fill) {
  text.toUpperCase();
  return sText(text, y, S_META, 13, fill, "800", "2.4");
}

String sMeta(const String& text, int y, const String& fill) {
  return sText(text, y, S_META, 13, fill, "400", "0");
}

// The standby clock in the owner's own format (A39), drawn as centredClock()
// draws it: the digits in the hero face and, on a 12-hour clock, "am" or "pm"
// in the 9 pt face T_CLOCK_SUFFIX_GAP after them, the pair centred together.
String sClock(uint8_t hour, uint8_t minute, int y, const String& fill,
              uint8_t clockFormat) {
  const ClockText clock = clockText(hour, minute, clockFormat);
  String out = "<text x='120' y='";
  out += n(y + 34);
  out += "' text-anchor='middle' fill='";
  out += fill;
  out += "' font-size='";
  out += n(S_HERO);
  out += "' font-weight='800' letter-spacing='-1.5'>";
  out += clock.digits;
  if (clock.suffix[0]) {
    out += "<tspan font-size='";
    out += n(S_META);
    out += "' letter-spacing='0' dx='";
    out += n(T_CLOCK_SUFFIX_GAP);
    out += "'>";
    out += clock.suffix;
    out += "</tspan>";
  }
  out += "</text>";
  return out;
}

// The figures' date - a Wednesday, 3 September - in the owner's date order.
String sDateText(uint8_t dateOrder) {
  char text[20];
  formatDate(2025, 9, 3, 3, dateOrder, DateStyle::Weekday, text, sizeof(text));
  return String(text);
}

// A pill, at the rectangle drawPill() paints and with the label centred in it
// the way drawPill() centres one. The corner radius is half the height there,
// so it is half the height here.
String sPill(int x, int y, int w, int h, const String& label, const String& fill,
             const String& ink, const String& border) {
  String out = "<rect x='" + n(x) + "' y='" + n(y) + "' width='" + n(w) +
               "' height='" + n(h) + "' rx='" + n(h / 2) + "' fill='" + fill + "'";
  if (border.length()) out += " stroke='" + border + "' stroke-width='1.5'";
  out += "/><text x='" + n(x + w / 2) + "' y='" + n(y + h / 2 + 6) +
         "' text-anchor='middle' fill='" + ink +
         "' font-size='17' font-weight='800'>" + label + "</text>";
  return out;
}

// The ring, at T_RING_OUTER and T_RING_INNER: a 10 px band centred on 111.
// progress of 1 is the solid ring the completion screen draws, and 0 is the
// bare track the break selector shows.
//
// The track is handed in already resolved rather than chosen here, because the
// rule that chooses it needs colourHex() and the palette - see helpScreens().
// drawDayRim()'s rim: the band between T_DAY_RIM_INNER and T_DAY_RIM_OUTER,
// each counted side's quarter filled in its own colour from the quarter's
// start, drawn in the reference pose: side 2's wall above the glass.
// Built from dayRing() itself, so the figure is the firmware's arithmetic.
String sDayRim(const DayRing& ring, const String colours[4],
               const String& track) {
  const float mid = (T_DAY_RIM_OUTER + T_DAY_RIM_INNER) / 2.0f;
  const float width = T_DAY_RIM_OUTER - T_DAY_RIM_INNER;
  const float circumference = 2.0f * 3.14159265f * mid;
  String out;
  out += "<circle cx='120' cy='120' r='";
  out += String(mid, 0);
  out += "' fill='none' stroke='";
  out += track;
  out += "' stroke-width='";
  out += String(width, 0);
  out += "'/>";
  for (uint8_t i = 0; i < 4; ++i) {
    if (ring.filled[i] <= ring.start[i]) continue;
    const float lit = (ring.filled[i] - ring.start[i]) * circumference;
    out += "<circle cx='120' cy='120' r='";
    out += String(mid, 0);
    out += "' fill='none' stroke='";
    out += colours[i];
    out += "' stroke-width='";
    out += String(width, 0);
    // Turned to the quarter's start rather than dash-offset to it: the quarter
    // at twelve starts before it, and an offset dash would fall off the path's
    // start instead of wrapping.
    out += "' stroke-dasharray='";
    out += String(lit, 1);
    out += ' ';
    out += String(circumference, 1);
    out += "' transform='rotate(";
    out += String(ring.start[i] * 360.0f - 90.0f, 1);
    out += " 120 120)'/>";
  }
  return out;
}

// drawStatusMark()'s Wi-Fi fan, centred on (x, y): a dot and two arcs about a
// point 5 px below y, the arcs 90 degrees wide. Online, the first `bars` of the
// three are lit and the rest are in the track colour; offline (bars 0) both
// arcs are in the track colour and the dot is a small cross in the danger text.
String sWifiMark(int x, int y, uint8_t bars, const String& lit,
                 const String& unlit, const String& off) {
  const int by = y + 5;
  String out;
  const float radii[2] = {5.5f, 9.5f};
  for (uint8_t i = 0; i < 2; ++i) {
    const float d = radii[i] * 0.7071f;
    out += "<path d='M";
    out += String(x - d, 1);
    out += ' ';
    out += String(by - d, 1);
    out += " A";
    out += String(radii[i], 1);
    out += ' ';
    out += String(radii[i], 1);
    out += " 0 0 1 ";
    out += String(x + d, 1);
    out += ' ';
    out += String(by - d, 1);
    out += "' fill='none' stroke-width='2' stroke='";
    out += bars >= i + 2 ? lit : unlit;
    out += "'/>";
  }
  if (bars != 0) {
    out += "<circle cx='";
    out += String(x);
    out += "' cy='";
    out += String(by - 1);
    out += "' r='1.5' fill='";
    out += lit;
    out += "'/>";
    return out;
  }
  out += "<path d='M";
  out += String(x - 2);
  out += ' ';
  out += String(by - 4);
  out += " L";
  out += String(x + 2);
  out += ' ';
  out += String(by);
  out += " M";
  out += String(x + 2);
  out += ' ';
  out += String(by - 4);
  out += " L";
  out += String(x - 2);
  out += ' ';
  out += String(by);
  out += "' stroke-width='2' stroke='";
  out += off;
  out += "'/>";
  return out;
}

String sRing(float progress, const String& accent, const String& track) {
  const float circumference = 2.0f * 3.14159265f * 111.0f;
  const float lit = circumference * progress;
  String out = "<circle cx='120' cy='120' r='111' fill='none' stroke='" + track +
               "' stroke-width='10'/>";
  if (progress > 0.0f) {
    out += "<circle cx='120' cy='120' r='111' fill='none' stroke='" + accent +
           "' stroke-width='10' stroke-linecap='round' stroke-dasharray='" +
           String(lit, 0) + " " + String(circumference - lit, 0) +
           "' transform='rotate(-90 120 120)'/>";
  }
  return out;
}

// drawGrabber(): one bar, at a row from Theme.h.
String sGrabber(int16_t row, const String& fill) {
  String out = "<rect x='";
  out += String(T_CENTRE - T_GRABBER_W / 2);
  out += "' y='";
  out += String(row);
  out += "' width='";
  out += String(T_GRABBER_W);
  out += "' height='";
  out += String(T_GRABBER_H);
  out += "' rx='";
  out += String(T_GRABBER_H / 2);
  out += "' fill='";
  out += fill;
  out += "'/>";
  return out;
}

// drawGrabbers(): a bar in each rim band.
String sGrabbers(const String& fill) {
  String out = sGrabber(T_GRABBER_TOP_Y, fill);
  out += sGrabber(T_GRABBER_BOTTOM_Y, fill);
  return out;
}

// drawViewDots(): four dots on T_VIEW_DOTS_Y_RING inside a timer's ring or
// T_VIEW_DOTS_Y_PLAIN on standby, the view showing filled in the text colour,
// the rest in the track colour, and `lit` - a ladder with a mark not yet seen
// - in apricot, ringed in the text colour on a paper ground as the glass rings
// it. -1 lights none.
String sViewDots(int current, bool standby, const String& text,
                 const String& track, bool paperGround, int lit = -1,
                 const String& litFill = String()) {
  const int y = standby ? T_VIEW_DOTS_Y_PLAIN : T_VIEW_DOTS_Y_RING;
  String out;
  for (int i = 0; i < GLASS_VIEW_COUNT; ++i) {
    const int x = T_CENTRE + (2 * i - (GLASS_VIEW_COUNT - 1)) * T_VIEW_DOT_GAP / 2;
    out += "<circle cx='";
    out += String(x);
    out += "' cy='";
    out += String(y);
    out += "' r='";
    if (i == current) {
      out += String(T_VIEW_DOT_R_CURRENT);
      out += "' fill='";
      out += text;
      out += "'/>";
    } else if (i == lit) {
      out += String(T_VIEW_DOT_R_CURRENT);
      out += "' fill='";
      out += litFill;
      out += paperGround ? "' stroke='" + text + "' stroke-width='1'/>" : "'/>";
    } else {
      out += String(T_VIEW_DOT_R);
      out += "' fill='";
      out += track;
      out += "'/>";
    }
  }
  return out;
}

// A Marks view's art, as a picture rather than the glass's bitmap: spinel's
// octahedron in four lit facets, or a cairn of `stones` alternating slate and
// sandstone, inside the circle the art keeps (45 of 100 of MARK_ART_PX) around
// T_MARK_ART_CY. The bitmaps are 26 KB of flash this page has no business
// copying; the shape is what tells the owner what the view is. A silhouette is
// the same shape in the ground's own dim tones.
String sMarkArt(bool cairn, bool silhouette, int stones = 7) {
  const int cy = T_MARK_ART_CY;
  String out;
  if (cairn) {
    const char* lit[2] = {"#8a959e", "#c9a77f"};
    const char* dim[2] = {"#323933", "#2a312c"};
    int y = cy + 38;
    for (int i = 0; i < stones; ++i) {
      const int rx = 34 - i * 25 / (stones > 1 ? stones - 1 : 1);
      const int ry = 9 - i * 3 / (stones > 1 ? stones - 1 : 1);
      out += "<ellipse cx='120' cy='";
      out += String(y);
      out += "' rx='";
      out += String(rx);
      out += "' ry='";
      out += String(ry);
      out += "' fill='";
      out += silhouette ? dim[i % 2] : lit[i % 2];
      out += "'/>";
      y -= 2 * ry - 2;
    }
    return out;
  }
  const char* faces[4] = {"#ff9aac", "#e8506c", "#a92a46", "#7a1c34"};
  const char* dim[4] = {"#3a413b", "#323933", "#2a312c", "#252b26"};
  const int pts[4][6] = {{120, cy - 46, 76, cy - 2, 112, cy + 8},
                         {120, cy - 46, 112, cy + 8, 162, cy - 4},
                         {76, cy - 2, 112, cy + 8, 120, cy + 46},
                         {112, cy + 8, 162, cy - 4, 120, cy + 46}};
  for (int f = 0; f < 4; ++f) {
    out += "<polygon points='";
    for (int k = 0; k < 6; k += 2) {
      out += String(pts[f][k]);
      out += ",";
      out += String(pts[f][k + 1]);
      out += k < 4 ? " " : "";
    }
    out += "' fill='";
    out += silhouette ? dim[f] : faces[f];
    out += "'/>";
  }
  return out;
}

// drawMarkTrack(): one dot per entry right of the art, newest at the top, the
// entry showing filled and the next mark to earn a ring.
String sMarkTrack(int entry, int entries, int earned, const String& on,
                  const String& muted) {
  String out;
  const int top = T_MARK_ART_CY - (entries - 1) * T_MARK_TRACK_GAP / 2;
  for (int i = 0; i < entries; ++i) {
    const int e = entries - 1 - i;
    out += "<circle cx='";
    out += String(T_MARK_TRACK_X);
    out += "' cy='";
    out += String(top + i * T_MARK_TRACK_GAP);
    if (e == entry) {
      out += "' r='";
      out += String(T_VIEW_DOT_R_CURRENT);
      out += "' fill='";
      out += on;
      out += "'/>";
    } else if (e >= earned) {
      out += "' r='";
      out += String(T_VIEW_DOT_R);
      out += "' fill='none' stroke='";
      out += muted;
      out += "' stroke-width='1'/>";
    } else {
      out += "' r='";
      out += String(T_VIEW_DOT_R);
      out += "' fill='";
      out += muted;
      out += "'/>";
    }
  }
  return out;
}

}  // namespace

String Connectivity::helpCube() const {
  const DeviceConfig& c = config_->data();
  // The four walls as the flared trapezoids a box shows when it is looked at
  // square on. That projection rather than an isometric one because the
  // numbering is DEFINED from this pose - glass forward, interface upright
  // (docs/USER_GUIDE.md, side numbering) - and an isometric cube hides two of the four
  // faces the figure exists to name.
  static const char* WALL[4] = {
      "M14 14 L14 246 L68 192 L68 68 Z",      // 1, the wall on your left
      "M14 14 L246 14 L192 68 L68 68 Z",      // 2, above the glass
      "M246 14 L246 246 L192 192 L192 68 Z",  // 3, on your right
      "M14 246 L246 246 L192 192 L68 192 Z"}; // 4, below it
  // Where each numeral sits: the middle of its own wall.
  static const int NX[4] = {41, 130, 219, 130};
  static const int NY[4] = {139, 50, 139, 228};

  String svg = "<svg viewBox='0 0 260 260' role='img' aria-label='The cube seen "
               "from the front, with side 1 on the left wall, 2 above the glass, "
               "3 on the right, 4 below, and the glass in the middle. The sides "
               "are named in the list beside it.'>";
  svg += "<g stroke='#0b0f0d' stroke-width='3' stroke-linejoin='round'>";
  for (uint8_t i = 0; i < 4; ++i) {
    svg += "<path d='" + String(WALL[i]) + "' fill='" + sideAccent(i + 1) + "'/>";
  }
  svg += "</g>";
  // An accent carries ink text and never paper (DESIGN.md 3), which is what
  // lets the numeral sit directly on the owner's own colour whatever they chose
  // - readableAccentRgb565, applied in ConfigStore::validate(), holds every stored
  // side colour light enough for it.
  for (uint8_t i = 0; i < 4; ++i) {
    svg += "<text x='" + n(NX[i]) + "' y='" + n(NY[i] + 9) +
           "' text-anchor='middle' fill='#141916' font-size='26'"
           " font-weight='850'>" + String(i + 1) + "</text>";
  }
  svg += "<rect x='68' y='68' width='124' height='124' rx='16' fill='#161c18'/>"
         "<circle cx='130' cy='130' r='54' fill='#0b0f0d'/>"
         // Side 6 is named on the figure rather than left out. The glass is a
         // face like the others, and resting on it is how the cube is put to
         // sleep; a diagram that skipped it would leave that face unexplained.
         "<text x='130' y='172' text-anchor='middle' fill='#4a524b'"
         " font-size='15' font-weight='800'>6</text></svg>";

  String list = "<ul class='cube-list'>";
  for (uint8_t i = 0; i < 4; ++i) {
    const ActivityConfig& a = c.activities[i];
    list += "<li><i style='--side-accent:" + sideAccent(i + 1) + "'>" +
            String(i + 1) + "</i><em>" +
            (a.enabled ? htmlEscape(String(a.name)) : String("Switched off")) +
            "</em><small>" + String(sideDescription(i + 1)) + "</small></li>";
  }
  // The break side and the glass complete the six. Neither is configurable, and
  // both are the answer to a question the four cards above cannot settle: what
  // the other two faces do.
  list += "<li><i style='--side-accent:" + colourHex(T_ACCENT_BREAK) +
          "'>5</i><em>Break</em><small>" + String(sideDescription(POMO_BREAK_SIDE)) +
          "</small></li>"
          "<li><i style='--side-accent:#39413a;color:#f3f1eb'>6</i><em>Not a side"
          "</em><small>face down pauses, then sleeps</small></li></ul>";

  return "<section class='cube-card' id='the-cube'><p class='eyebrow'>The cube</p>"
         "<h2>Six faces. Rest one on the desk.</h2>"
         "<p style='margin:0;color:#aeb6af;font-size:.86rem;max-width:62ch'>"
         "Hold the cube with the glass facing you and the interface upright: "
         "that pose fixes every number below, and the printed inserts follow "
         "it. Whichever numbered face is on the desk is the one being timed."
         "</p><div class='cube-wrap'>" + svg + list + "</div></section>";
}

// The turn (E0): with a count, the landing goes straight to the new side's
// count, and a tap on it keeps the old timer, held. The figures quoted are the
// cube's own - the switch wait as offerWaitMs() resolves it.
String Connectivity::handedOverText() const {
  const DeviceConfig& c = config_->data();
  String out = "Turned to another side, ";
  if (c.switchWaitSeconds == SWITCH_WAIT_NEVER) {
    out += "it asks: Start switches, End saves the old timer.";
    return out;
  }
  out += "that side counts in for ";
  out += String(offerWaitMs(c.switchWaitSeconds, c.provisionalSeconds) / 1000UL);
  out += " s. Tap to keep the old timer, paused.";
  return out;
}

String Connectivity::helpScreens() const {
  // The two grounds every screen is painted on. groundCalm follows the
  // appearance setting, so standby, the break selector and the menu are drawn
  // in the appearance the owner is actually in; the timer faces are ink by
  // structure in both (DESIGN.md 2b) and take T_INK whatever the setting says.
  const String calm = colourHex(theme().groundCalm);
  const String calmText = colourHex(theme().text);
  const String calmMuted = colourHex(theme().muted);
  const String calmHair = colourHex(theme().hairline);
  const String calmSurface = colourHex(theme().surface);
  const String calmLabel = colourHex(theme().label);
  const String ink = colourHex(T_INK);
  const String paper = colourHex(T_PAPER);
  const String onInk = colourHex(T_TEXT_ON_INK);
  const String mutedInk = colourHex(T_MUTED_ON_INK);
  const String mint = colourHex(T_MINT);
  // drawPill() decides its hairline treatment from the GROUND it is painting
  // on, not from the appearance setting - and in dark the calm ground IS T_INK,
  // so the same pill takes the ink treatment there and the paper one in light.
  // Asked the way drawPill() asks it, rather than inferred from the setting, which
  // would be a second rule to keep in step with the first.
  const bool calmIsInk = theme().groundCalm == T_INK;
  // drawRing() chooses its track from the ROLE a screen cleared to rather than
  // the tone it is painted in: the life-support pulse drifts towards its
  // colour and still counts as ink. So there are two tracks and not
  // one per screen, and getting it wrong puts an ink track on paper - a black
  // ring around a light screen.
  const String trackInk = colourHex(T_TRACK_INK);
  const String trackCalm = colourHex(calmIsInk ? T_TRACK_INK : T_TRACK);
  const String hairFill = calmIsInk ? calm : calmSurface;
  const String hairInk = calmIsInk ? paper : ink;
  const String hairLine = calmIsInk ? mutedInk : calmHair;
  // The same question asked of the primary style, which inverts against the
  // ground rather than carrying a fill of its own: standby's Start session
  // button is ink on paper in light and paper on ink in dark.
  const String primFill = calmIsInk ? paper : ink;
  const String primInk = calmIsInk ? ink : paper;
  // Side 1's colour, whatever the owner set it to, so the timer screens below
  // are drawn in a colour they will actually see (DESIGN.md 4).
  const String accent = sideAccent(1);
  const String name = htmlEscape(String(config_->data().activities[0].name));
  const String disc = "<circle cx='120' cy='120' r='120' fill='";
  // The clock and the date on these faces follow the owner's settings, as the
  // glass does, so the figure is the screen they will actually see.
  const TimeLocale locale = timeLocale();
  const String figureDate = sDateText(locale.dateOrder);

  String out = "<div class='screen-grid'>";

  // Clock standby. The rows are renderClock()'s: the day ring from 114 to 118,
  // the Wi-Fi mark at 26, the date at 40, the day's figures at 70 and 150,
  // the clock at 101 and the start button at 174.
  // The Wi-Fi mark is drawStatusMark()'s: the fan in the text colour on the
  // network, all three parts lit here; off it, the arcs in the track colour
  // and a cross in the danger text for the dot (A1).
  //
  // The day ring is drawn from the owner's own targets and colours, with an
  // example day's work against them: most of the first counted side, a little
  // of the second, none of the rest. Without a counted target it is the
  // hairline the glass draws instead.
  {
    const DeviceConfig& cfg = config_->data();
    uint16_t targets[4];
    uint32_t worked[4] = {0, 0, 0, 0};
    String colours[4];
    uint8_t counted = 0;
    uint8_t example = 0;
    for (uint8_t i = 0; i < 4; ++i) {
      targets[i] = cfg.activities[i].dailyTargetMinutes;
      colours[i] = colourHex(cfg.activities[i].colour);
      if (!dailyTargetCounted(cfg.activities[i].enabled, cfg.dailyTargetOffMask,
                              i + 1)) {
        continue;
      }
      counted |= static_cast<uint8_t>(1U << i);
      if (example == 0) worked[i] = targets[i] * 60UL;
      if (example == 1) worked[i] = targets[i] * 60UL / 3UL;
      ++example;
    }
    const DayRing ring = dayRing(worked, targets, counted);
    String standby = disc;
    standby += calm;
    standby += "'/>";
    if (ring.counted) {
      standby += sDayRim(ring, colours, trackCalm);
    } else {
      standby += "<circle cx='120' cy='120' r='117' fill='none' stroke='";
      standby += calmHair;
      standby += "' stroke-width='1.5'/>";
    }
    standby += sWifiMark(120, 26, 3, calmText, trackCalm,
                         colourHex(theme().dangerText));
    standby += sEyebrow(figureDate, 40, calmMuted);
    standby += sMeta("2h 15m focused today", 70, calmMuted);
    standby += sClock(9, 24, 101, calmText, locale.clockFormat);
    standby += sMeta("3 day streak", 150, calmMuted);
    standby += sPill(57, 174, 126, 28, "Start session", primFill, primInk, "");
    standby += sViewDots(0, true, calmText, trackCalm, !calmIsInk, 2,
                         colourHex(T_APRICOT));
    out += helpScreen(
        "Clock standby",
        "The time, the date, the day's work, a Wi-Fi mark whose lit arcs show "
        "the signal, and one button. "
        "The rim is the day's target: each side fills the quarter beside its "
        "own wall in its colour, and a closed quarter means that side's "
        "target is met.",
        standby);
  }

  // Standby on a rest day (C1): drawDayRim() with nothing counted, so the
  // hairline the glass draws with no target, and the streak's row going on
  // past the rest days. Built with += (CLAUDE.md).
  {
    String rest = disc;
    rest += calm;
    rest += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
    rest += calmHair;
    rest += "' stroke-width='1.5'/>";
    rest += sWifiMark(120, 26, 3, calmText, trackCalm, colourHex(theme().dangerText));
    rest += sEyebrow(figureDate, 40, calmMuted);
    rest += sMeta("No focus yet today", 70, calmMuted);
    rest += sClock(10, 5, 101, calmText, locale.clockFormat);
    rest += sMeta("5 day streak", 150, calmMuted);
    rest += sPill(57, 174, 126, 28, "Start session", primFill, primInk, "");
    rest += sViewDots(0, true, calmText, trackCalm, !calmIsInk, 2, colourHex(T_APRICOT));
    out += helpScreen(
        "Clock standby, on a rest day",
        "On a day you have made a rest day on the Sides page, the rim is a plain "
        "line: there is no target to fill. A rest day with nothing done does not "
        "break your streak, and anything you do on one still counts towards it.",
        rest);
  }

  // Standby somewhere no saved network reaches (A51): the same rows, with the
  // open status mark in the danger text and renderClock()'s line in the
  // streak's row at 150. Built with += - see CLAUDE.md on operator+.
  {
    const String danger = colourHex(theme().dangerText);
    String away = disc;
    away += calm;
    away += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
    away += calmHair;
    away += "' stroke-width='1.5'/>";
    away += sWifiMark(120, 26, 0, calmText, trackCalm, danger);
    away += sEyebrow("Wed 3 Sep", 40, calmMuted);
    away += sMeta("2h 15m focused today", 70, calmMuted);
    away += sText("09:24", 101, S_HERO, 34, calmText, "800", "-1.5");
    away += sMeta("No known network here", 150, calmMuted);
    away += sPill(57, 174, 126, 28, "Start session", primFill, primInk, "");
    away += sViewDots(0, true, calmText, trackCalm, !calmIsInk);
    out += helpScreen(
        "No known network here",
        "None of the saved networks answered, so the setup network is up for "
        "ten minutes. WiFi status in the menu names it. Timers carry on.",
        away);
  }

  // The screen off: render() draws nothing for it, so the figure is the dark
  // glass with no rim. Built with += - see CLAUDE.md on operator+.
  {
    String dark = disc;
    dark += "#000000'/>";
    out += helpScreen(
        "Screen off",
        "Left alone, the glass dims and then switches off. A touch brings it "
        "back. A running timer never switches off.",
        dark);
  }

  // A running Pomodoro: renderTimer()'s ring, the name at 58 in the activity
  // colour, the digits at 88, the kind at 136 and the two instruction rows at
  // 156 and 172 - a row higher than they were, to keep 12 px from the ring.
  // Built with += (CLAUDE.md), not the operator+ chain it used to be.
  String running = disc;
  running += ink;
  running += "'/>";
  running += sRing(0.62f, accent, trackInk);
  running += sEyebrow(name, 58, accent);
  running += sText("18:42", 88, S_HERO, 34, onInk, "800", "-1.5");
  running += sEyebrow("Pomodoro", 136, mutedInk);
  running += sMeta("Tap to pause", 156, mutedInk);
  running += sMeta("hold for menu", 172, mutedInk);
  running += sViewDots(0, false, onInk, trackInk, false);
  running += sGrabbers(mutedInk);
  out += helpScreen("A running timer",
                    "The ring fills towards the target. Tap to pause.",
                    running);

  // Larger text: the same face as renderTimer() draws it with the setting on -
  // the name in the body face at 54, fitted to 130 px, "Tap to pause" in the
  // 12 pt face at 156, and "hold for menu" given up. Drawn whatever the
  // setting, since this page is where an owner who needs it finds it.
  {
    String larger = disc;
    larger += ink;
    larger += "'/>";
    larger += sRing(0.62f, accent, trackInk);
    larger += sText(name, 54, S_BODY, 17, accent);
    larger += sText("18:42", 88, S_HERO, 34, onInk, "800", "-1.5");
    larger += sEyebrow("Pomodoro", 136, mutedInk);
    larger += sText("Tap to pause", 156, S_BODY, 17, mutedInk);
    larger += sViewDots(0, false, onInk, trackInk, false);
    larger += sGrabbers(mutedInk);
    out += helpScreen(
        "Larger text",
        config_->data().ext.largerText
            ? "Your setting. Notes and buttons on the glass use the larger "
              "face, the name sits above the time, and where a screen has no "
              "room for a second line it leaves it out. A hold still opens "
              "the menu."
            : "Turn on Larger text in Settings to set notes and buttons in "
              "the larger face, with the name above the time. Where a screen "
              "has no room for a second line it leaves it out.",
        larger);
  }

  // Standby with the cell below 20%: drawBatteryMark() beside the status mark
  // in the row at 26, the pair centred together - the Wi-Fi mark steps to 109,
  // shown with two arcs lit, and the battery sits at 131. The outline is
  // the two 1 px rectangles the device draws, as one 2 px stroke.
  {
    const String low = colourHex(theme().dangerText);
    String battery = disc;
    battery += calm;
    battery += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
    battery += calmHair;
    battery += "' stroke-width='1.5'/>";
    battery += sWifiMark(109, 26, 2, calmText, trackCalm, low);
    battery += "<rect x='124' y='22' width='12' height='8' fill='none' stroke='";
    battery += low;
    battery += "' stroke-width='2'/><rect x='137' y='24' width='2' height='4' fill='";
    battery += low;
    battery += "'/><rect x='126' y='24' width='2' height='4' fill='";
    battery += low;
    battery += "'/>";
    battery += sEyebrow("Wed 3 Sep", 40, calmMuted);
    battery += sMeta("2h 15m focused today", 70, calmMuted);
    battery += sText("16:40", 101, S_HERO, 34, calmText, "800", "-1.5");
    battery += sMeta("3 day streak", 150, calmMuted);
    battery += sPill(57, 174, 126, 28, "Start session", primFill, primInk, "");
    battery += sViewDots(0, true, calmText, trackCalm, !calmIsInk);
    out += helpScreen(
        "Battery low",
        "Below 20%, a small battery joins the Wi-Fi mark at the top. The "
        "menu's Battery entry says how long is left.",
        battery);
  }

  // Standby after the battery closed a session: the reason in the streak's
  // row at 150 and "Charge to start" at 180 in place of the button, both in
  // the danger text renderClock() uses. The offline Wi-Fi mark is drawn
  // too, since a cube this flat has usually lost the network as well.
  const String danger = colourHex(theme().dangerText);
  String flat = disc;
  flat += calm;
  flat += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
  flat += calmHair;
  flat += "' stroke-width='1.5'/>";
  flat += sWifiMark(120, 26, 0, calmText, trackCalm, danger);
  flat += sEyebrow(figureDate, 40, calmMuted);
  flat += sClock(21, 7, 101, calmText, locale.clockFormat);
  flat += sMeta("Session closed: battery", 150, danger);
  flat += sMeta("Charge to start", 180, danger);
  flat += sViewDots(0, true, calmText, trackCalm, !calmIsInk);
  out += helpScreen(
      "Closed by the battery",
      "The cell ran down, so the session was saved and closed. Charge it to "
      "start another.",
      flat);

  // What Start leads to: renderChoosingSide()'s rows - the eyebrow at 62, Pick
  // a side at 88, the instruction at 130 - and its Cancel pill at 80, 152.
  String choosing = disc;
  choosing += calm;
  choosing += "'/>";
  choosing += sEyebrow("Session open", 62, calmMuted);
  choosing += sText("Pick a side", 88, S_BODY, 17, calmText, "800", "0");
  choosing += sMeta("Set it down to begin", 130, calmMuted);
  choosing += sPill(80, 152, 80, 36, "Cancel", hairFill, hairInk, hairLine);
  {
    String text = "After Start. Set the cube down on a side and hold it there for ";
    text += String(SIDE_PICK_SETTLE_MS / 100UL / 10.0f, 1);
    text += " s, and that side begins. Cancel takes Start back and saves nothing.";
    out += helpScreen("Pick a side", text, choosing);
  }

  // The count before a timer establishes: renderProvisional()'s rows - the
  // name at 62, Starting at 92, the seconds at 138 - and Tap to cancel at 170,
  // which is how the owner learns that a tap there takes it back.
  String starting = disc;
  starting += ink;
  starting += "'/>";
  starting += sRing(0.34f, accent, trackInk);
  starting += sEyebrow(name, 62, accent);
  starting += sText("Starting", 92, S_TITLE, 25, onInk, "800", "-1");
  starting += sText("in 2", 138, S_BODY, 17, mutedInk, "800", "0");
  starting += sMeta("Tap to cancel", 170, mutedInk);
  out += helpScreen("Starting",
                    "A few seconds before a timer counts. Tap anywhere to cancel.",
                    starting);

  // Pip. FACE_* verbatim, drawn as drawPip() draws a working Pip at rest -
  // faceShapeFor(Working)'s eyes, lids and mouth, the pupils centred - with
  // the finish renderFace() uses: faint glow steps, the shade and a lifted
  // core on ink; an ink outline, the shade and an ink mouth on paper. The glow
  // steps are the same mixes, since an SVG has room for them too.
  // Not const: the day cameos below draw Pip again in their own poses.
  FaceShape pip = faceShapeFor(FaceMood::Working);
  const uint16_t pipFill = config_->data().activities[0].colour;
  const String pipShade = colourHex(mixRgb565(pipFill, T_INK, FACE_SHADE_MIX));
  // The eye pair, grown by g and shrunk by the insets, and the mouth with it.
  auto pipPass = [&](String& into, int g, int insetW, int insetH, int lift,
                     const String& fill, bool eyes, bool mouth) {
    if (eyes) {
      const int w = pip.eyeW + 2 * g - insetW;
      const int h = pip.eyeH + 2 * g - insetH;
      for (int side = -1; side <= 1; side += 2) {
        into += "<rect x='";
        into += n(T_CENTRE + side * (FACE_EYE_GAP / 2) - w / 2);
        into += "' y='";
        into += n(FACE_EYE_CY - h / 2 - lift);
        into += "' width='";
        into += n(w);
        into += "' height='";
        into += n(h);
        into += "' rx='";
        into += n(w / 2);
        into += "' fill='";
        into += fill;
        into += "'/>";
      }
    }
    if (mouth) {
      const int my = FACE_MOUTH_CY - lift / 2;
      into += "<path d='M";
      into += n(T_CENTRE - pip.mouthHalf);
      into += ' ';
      into += n(my);
      into += " Q";
      into += n(T_CENTRE);
      into += ' ';
      into += n(my + 2 * pip.mouthSag);
      into += ' ';
      into += n(T_CENTRE + pip.mouthHalf);
      into += ' ';
      into += n(my);
      into += "' fill='none' stroke='";
      into += fill;
      into += "' stroke-width='";
      into += n(FACE_MOUTH_THICK + 2 * g - insetW / 2);
      into += "' stroke-linecap='round'/>";
    }
  };
  // Pip on the glass in the pose `pip` holds, framed by side 1's ring and
  // name as a cameo over a timer is.
  auto pipFigure = [&]() {
    String face = disc;
    face += calm;
    face += "'/>";
    face += sRing(0.62f, accent, trackCalm);
    face += sEyebrow(name, 58, calmIsInk ? accent : calmMuted);
    if (calmIsInk) {
      for (uint8_t i = 0; i < FACE_GLOW_RINGS; ++i) {
        pipPass(face, FACE_GLOW_REACH - i * FACE_GLOW_STEP, 0, 0, 0,
                colourHex(mixRgb565(T_INK, pipFill, FACE_GLOW_MIX[i])), true, true);
      }
      pipPass(face, 0, 0, 0, 0, pipShade, true, true);
      pipPass(face, 0, FACE_SHADE_INSET_W, FACE_SHADE_INSET_H, FACE_SHADE_LIFT,
              accent, true, true);
    } else {
      pipPass(face, FACE_OUTLINE, 0, 0, 0, ink, true, false);
      pipPass(face, 0, 0, 0, 0, pipShade, true, false);
      pipPass(face, 0, FACE_SHADE_INSET_W, FACE_SHADE_INSET_H, FACE_SHADE_LIFT,
              accent, true, false);
      pipPass(face, 0, 0, 0, 0, ink, false, true);
    }
    // The pupils: the soft edge, the ink, the two glints.
    const String pupilEdge = colourHex(mixRgb565(pipFill, T_INK, FACE_PUPIL_EDGE_MIX));
    auto pipDot = [&](int cx, int cy, int r, const String& fill) {
      face += "<circle cx='";
      face += n(cx);
      face += "' cy='";
      face += n(cy);
      face += "' r='";
      face += n(r);
      face += "' fill='";
      face += fill;
      face += "'/>";
    };
    for (int side = -1; side <= 1; side += 2) {
      const int px = T_CENTRE + side * (FACE_EYE_GAP / 2);
      pipDot(px, FACE_EYE_CY, FACE_PUPIL_R + FACE_PUPIL_EDGE, pupilEdge);
      pipDot(px, FACE_EYE_CY, FACE_PUPIL_R, ink);
      pipDot(px - FACE_PUPIL_R * 36 / 100, FACE_EYE_CY - FACE_PUPIL_R * 38 / 100,
            FACE_GLINT_R, paper);
      pipDot(px + FACE_PUPIL_R * 40 / 100, FACE_EYE_CY + FACE_PUPIL_R * 36 / 100,
            FACE_GLINT_SMALL_R, paper);
    }
    // The working lid: a band of the ground across the top of each eye, wide
    // enough to take the glow or the outline above it too.
    const int lidPad = (calmIsInk ? FACE_GLOW_REACH : FACE_OUTLINE) + 1;
    for (int side = -1; side <= 1; side += 2) {
      const int cx = T_CENTRE + side * (FACE_EYE_GAP / 2);
      const int top = FACE_EYE_CY - pip.eyeH / 2;
      face += "<rect x='";
      face += n(cx - pip.eyeW / 2 - lidPad);
      face += "' y='";
      face += n(top - lidPad);
      face += "' width='";
      face += n(pip.eyeW + 2 * lidPad);
      face += "' height='";
      face += n(lidPad + pip.lidPct * pip.eyeH / 100);
      face += "' fill='";
      face += calm;
      face += "'/>";
      if (!calmIsInk) {
        // The cut's ink edge, stopped where the capsule's outline meets it.
        const int cut = top + pip.lidPct * pip.eyeH / 100;
        const int r = pip.eyeW / 2;
        const int off = (FACE_EYE_CY - cut) - (pip.eyeH / 2 - r);
        const int half = off <= 0 ? r
                         : off >= r ? 0
                                    : static_cast<int>(sqrtf(static_cast<float>(r * r - off * off)));
        face += "<rect x='";
        face += n(cx - half);
        face += "' y='";
        face += n(cut);
        face += "' width='";
        face += n(2 * half);
        face += "' height='";
        face += n(FACE_OUTLINE);
        face += "' fill='";
        face += ink;
        face += "'/>";
      }
    }
    return face;
  };
  String face = pipFigure();
  face += sViewDots(1, false, calmIsInk ? onInk : calmText, trackCalm, !calmIsInk);
  out += helpScreen("Pip",
                    "The same timer, showing the time put in. Pip looks about, "
                    "blinks and breathes, smiles on a break, settles in on a "
                    "long timer and grows drowsy on a quiet standby. Tap Pip and it "
                    "looks at you and hops; keep tapping and it giggles - but "
                    "not too many. Tilt the cube and its eyes lean towards the "
                    "low side. Move the cube for most of a second and Pip "
                    "starts. Pip also steps in for a moment when "
                    "something happens, then hands back; a tap skips it, and "
                    "Settings, Appearance turns it off. On USB power Pip moves "
                    "more smoothly, and squints contentedly as the power "
                    "arrives.",
                    face);

  // The day cameos (E1), each drawn at its peak from faceCameoPose() - the
  // pose the glass shows half way through - so a change to the cameo moves
  // the drawing with it. Pip's eyes and mouth only: the motion is the cameo.
  pip = faceShapeOfPose(faceCameoPose(Cameo::TargetMet,
                                      cameoPeakMs(Cameo::TargetMet),
                                      FaceMood::Working));
  out += helpScreen("Target met",
                    "When a side's daily target is reached, Pip looks up at "
                    "the ring and nods - once a day for each side. Settings, "
                    "Appearance, Pip notices the day turns it off.",
                    pipFigure());
  pip = faceShapeOfPose(faceCameoPose(Cameo::MarkEarned,
                                      cameoPeakMs(Cameo::MarkEarned),
                                      FaceMood::Working));
  out += helpScreen("A mark earned",
                    "When a timer you have just saved earns a mark, Pip hops. "
                    "On Pomodoro complete it celebrates instead.",
                    pipFigure());
  pip = faceShapeFor(FaceMood::Working);

  // The two Marks views, from renderMarks()'s rows: the art in its box from
  // T_MARK_ART_Y, the name at 142, the line at 166, the track beside the art
  // and the dots at the foot. An earned mark on the hour ladder, and the next
  // mark on the Pomodoro ladder as the dimmed silhouette it is drawn as.
  {
    String earned = disc;
    earned += ink;
    earned += "'/>";
    earned += sRing(0.62f, accent, trackInk);
    earned += sMarkArt(false, false);
    earned += sMarkTrack(4, 6, 5, onInk, mutedInk);
    earned += sText("Spinel", 142, S_BODY, 17, onInk);
    earned += sMeta(locale.dateOrder == DATE_ORDER_MONTH_DAY ? "Oct 12, 2026"
                                                             : "12 Oct 2026",
                    166, mutedInk);
    earned += sViewDots(2, false, onInk, trackInk, false, 3,
                          colourHex(T_APRICOT));
    out += helpScreen(
        "Hour marks",
        "A mark for every milestone of tracked work, with the day you earned "
        "it. Drag up for older marks. A lit dot is a mark you have not seen.",
        earned);
    String next = disc;
    next += ink;
    next += "'/>";
    next += sRing(0.62f, accent, trackInk);
    next += sMarkArt(true, true);
    next += sMarkTrack(4, 5, 4, onInk, mutedInk);
    next += sText("Cairn of seven", 142, S_BODY, 17, mutedInk);
    next += sMeta("19 to go", 166, mutedInk);
    next += sViewDots(3, false, onInk, trackInk, false);
    out += helpScreen(
        "The next mark",
        "Drag down past your latest mark to see the next one, dimmed, and how "
        "many more Pomodoros it needs.",
        next);
  }

  // The hand-over (E0). With a count it is renderProvisional() for the side
  // turned to, in that side's name and colour: Starting at 92, the seconds at
  // 138, Tap to cancel at 170 - the one screen a turn shows. With "Only when I
  // press Start" it is the paused timer's own face asking, at 134 and 152.
  // The owner's own words, so escaped - and so is the first side's name above,
  // which went into the page raw.
  const String switchName =
      config_->data().activities[1].name[0]
          ? htmlEscape(String(config_->data().activities[1].name))
          : String("Reading");
  {
    const DeviceConfig& hc = config_->data();
    String handed = disc;
    handed += ink;
    handed += "'/>";
    if (hc.switchWaitSeconds == SWITCH_WAIT_NEVER) {
      handed += sRing(0.34f, accent, trackInk);
      handed += sEyebrow(name, 58, accent);
      handed += sText("07:12", 88, S_HERO, 34, onInk, "800", "-1.5");
      String ask = "Start ";
      ask += switchName;
      ask += "?";
      handed += sMeta(ask, 134, onInk);
      handed += sPill(56, 152, 64, 32, "Start", paper, ink, "");
      handed += sPill(128, 152, 56, 32, "End", colourHex(T_DANGER_FILL),
                      colourHex(T_DANGER_INK), "");
    } else {
      const String second = sideAccent(2);
      handed += sRing(0.34f, second, trackInk);
      handed += sEyebrow(switchName, 62, second);
      handed += sText("Starting", 92, S_TITLE, 25, onInk, "800", "-1");
      String in = "in ";
      in += String(offerWaitMs(hc.switchWaitSeconds, hc.provisionalSeconds) / 1000UL);
      handed += sText(in, 138, S_BODY, 17, mutedInk);
      handed += sMeta("Tap to cancel", 170, mutedInk);
    }
    out += helpScreen("Handed over", handedOverText(), handed);
  }

  // Pomodoro complete: the ring solid on a still ink ground, and the cycle
  // dots in the eyebrow's row at renderCompletion()'s own geometry - two of
  // the owner's cycle done, so filled and outlined both show. With long breaks
  // off the device keeps the eyebrow, and so does this.
  String complete = disc;
  complete += ink;
  complete += "'/>";
  complete += sRing(1.0f, accent, trackInk);
  {
    const uint8_t every = config_->data().longBreakEvery;
    if (every > 0) {
      const uint8_t count = every < CYCLE_DOTS_MAX ? every : CYCLE_DOTS_MAX;
      const int x0 = 120 - (count - 1) * CYCLE_DOT_PITCH / 2;
      for (uint8_t i = 0; i < count; ++i) {
        complete += "<circle cx='";
        complete += n(x0 + i * CYCLE_DOT_PITCH);
        complete += "' cy='";
        complete += n(CYCLE_DOT_Y);
        if (i < 2) {
          complete += "' r='";
          complete += n(CYCLE_DOT_R);
          complete += "' fill='";
          complete += accent;
          complete += "'/>";
        } else {
          complete += "' r='4.5' fill='none' stroke-width='2' stroke='";
          complete += accent;
          complete += "'/>";
        }
      }
    } else {
      complete += sEyebrow("Pomodoro", 50, accent);
    }
  }
  // The short look shares the ring and the dots, and draws its rows where
  // renderCompletion() puts them before anyone has come to the cube.
  String shortLook = complete;
  shortLook += sText("Complete", 78, S_TITLE, 25, onInk, "800", "-1");
  shortLook += sText(name, 114, S_BODY, 17, accent);
  shortLook += sMeta("Tap or lift for choices", 140, mutedInk);
  complete += sText("Complete", 68, S_TITLE, 25, onInk, "800", "-1");
  // Gentle start's face shares everything above the pills.
  String gentle = complete;
  complete += sPill(61, 106, 118, 32, "Start break", paper, ink, "");
  complete += sPill(38, 144, 44, 30, "+5", ink, paper, mutedInk);
  complete += sPill(88, 144, 114, 30, "Keep +1m", ink, paper, mutedInk);
  // The earned-mark line under the pills, at renderCompletion()'s row and in
  // its apricot - drawn here as though this Pomodoro crossed one.
  complete += sMeta("New mark", 180, colourHex(T_APRICOT));
  gentle += sPill(57, 106, 126, 32, "+10 minutes", paper, ink, "");
  gentle += sPill(61, 144, 118, 30, "Start break", ink, paper, mutedInk);
  out += helpScreen(
      "Finished, from across the room",
      "A finished Pomodoro first says only that it is done, and what was "
      "done, large enough to read from your chair. Pick the cube up or tap "
      "it - either works - and the choices appear. That first tap only "
      "brings them up; it never starts anything.",
      shortLook, nullptr);
  out += helpScreen(
      "Pomodoro complete",
      "It waits, and the glass flashes dark to light, quickly, for five "
      "seconds - work done. A finished break flashes twice, slowly, so you "
      "can tell them apart across the room. The dots count towards a long "
      "break. Take the break, or add five more minutes. A break started here "
      "stays on the side you were working on: set the cube back down there "
      "and the break carries on. If the Pomodoro earned a mark, a line "
      "underneath says so; the Marks views show which.",
      complete, "finish");

  // Gentle start's finished face: +10 minutes leads, the break steps down to
  // the quieter row, at the rectangles renderCompletion() gives them.
  out += helpScreen(
      "Gentle start",
      "The first Pomodoro runs ten minutes, then offers ten more up to its "
      "full length.",
      gentle);

  // Still on?: renderIdleGuard()'s rows - eyebrow at 52, the name at 84, the
  // last-seen line at 124 - and its two pills at 152, Yes in the hairline
  // style and End in the danger one, on the calm ground.
  String stillOn = disc;
  stillOn += calm;
  stillOn += "'/>";
  stillOn += sEyebrow("Still on", 52, calmMuted);
  stillOn += sText(name, 84, S_TITLE, 25, calmText, "800", "-1");
  {
    char seen[12];
    formatClock(12, 4, locale.clockFormat, seen, sizeof(seen));
    String line = "Last seen ";
    line += seen;
    stillOn += sMeta(line, 124, calmMuted);
  }
  stillOn += sPill(36, 152, 80, 36, "Yes", hairFill, hairInk, hairLine);
  stillOn += sPill(124, 152, 80, 36, "End", colourHex(T_DANGER_FILL),
                   colourHex(T_DANGER_INK), "");
  out += helpScreen(
      "Still on?",
      "A timer with no end, left untouched. Yes keeps it all; End keeps it to "
      "when you were last seen.",
      stillOn);

  // The break selector, at renderBreakSelection()'s four preset rectangles and
  // the custom pill under them, carrying the owner's own preset minutes.
  const DeviceConfig& c = config_->data();
  String breaks = disc + calm + "'/>" + sRing(0.0f, mint, trackCalm) +
                  sEyebrow("Minutes", 54, calmMuted);
  static const int PX[4] = {38, 124, 38, 124};
  static const int PY[4] = {70, 70, 114, 114};
  for (uint8_t i = 0; i < 4; ++i) {
    breaks += sPill(PX[i], PY[i], 78, 38, String(c.breakPresets[i]), mint,
                    ink, "");
  }
  breaks += sPill(76, 160, 88, 38, "Custom", hairFill, hairInk, hairLine);
  out += helpScreen("Break selector", "Rest the cube on its base. Four presets, or your own. Swipe up to end the session.", breaks, "breaks");

  // The same selector with a long break owed: the long break first, in the
  // primary style, and the presets after it without repeating it
  // (breakChoices() in CoreLogic.h decides the order for both).
  if (c.longBreakEvery > 0) {
    uint16_t owed[4];
    breakChoices(c.breakPresets, true, c.longBreakMinutes, owed);
    String longBreaks = disc + calm + "'/>" + sRing(0.0f, mint, trackCalm) +
                        sEyebrow("Long break", 54, calmMuted);
    longBreaks += sPill(PX[0], PY[0], 78, 38, String(owed[0]), primFill, primInk, "");
    for (uint8_t i = 1; i < 4; ++i) {
      longBreaks += sPill(PX[i], PY[i], 78, 38, String(owed[i]), mint, ink, "");
    }
    longBreaks += sPill(76, 160, 88, 38, "Custom", hairFill, hairInk, hairLine);
    out += helpScreen("Long break due",
                      "After the Pomodoros that earn one, the long break comes "
                      "first.",
                      longBreaks);
  }

  {
    // renderSessionSummary()'s rows: the eyebrow at 52, the focused figure in
    // the title face at 76, "focused" at 116, the wall-time line at 142 and
    // the tap line at 172, on the calm ground and with no ring.
    String summary = disc;
    summary += calm;
    summary += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
    summary += calmHair;
    summary += "' stroke-width='1.5'/>";
    summary += sEyebrow("Session ended", 52, calmMuted);
    summary += sText("1h 42m", 76, S_TITLE, 25, calmText, "800", "-1");
    summary += sText("focused", 116, S_BODY, 17, calmText);
    summary += sMeta("in a 2h 5m session", 142, calmMuted);
    summary += sMeta("Tap for the clock", 172, calmMuted);
    out += helpScreen(
        "Session ended",
        "What you focused, out of how long the session was open. The clock "
        "returns after 15 seconds, or at a tap.",
        summary, "summary");
  }

  // The menu: the ring drawMenuRing() paints, from the same constants it
  // paints it with, so a band that moves or a segment count that changes takes
  // this drawing with it. One stroked circle on the band's mid-line carries all
  // fourteen segments as a dash pattern - a dash per entry, a gap per parting -
  // and a second one over it draws the selected segment alone.
  //
  // Screen is the entry shown, and it is drawn where Screen actually sits
  // (MENU_SCREEN in CoreLogic.h) rather than rotated up to twelve: the dial
  // does not turn, the fill moves round it. That is what dashoffset says here,
  // so a reorder of the ring moves this figure's fill with it.
  const float menuMid = static_cast<float>(T_MENU_ICON_R);
  const float menuArc = 2.0f * 3.14159265f * menuMid;
  const float menuSeg = menuArc / static_cast<float>(T_MENU_SEGMENTS);
  const float menuGap = menuArc * (2.0f * T_MENU_SEGMENT_GAP_DEGREES) / 360.0f;
  const float menuDash = menuSeg - menuGap;
  const int menuBand = T_MENU_RING_OUTER - T_MENU_RING_INNER;
  // Twelve, less half a segment: entry zero is CENTRED on twelve, which is the
  // same -101.26 degrees the firmware's first fillArc starts at.
  const String menuRotate =
      String(T_ARC_ZERO_OFFSET_DEGREES - T_MENU_SEGMENT_DEGREES / 2.0f +
                 T_MENU_SEGMENT_GAP_DEGREES, 2) + " 120 120";
  const String menuRingSvg =
      "<circle cx='120' cy='120' r='" + n(static_cast<int>(menuMid)) +
      "' fill='none' stroke='" + trackCalm + "' stroke-width='" + n(menuBand) +
      "' stroke-dasharray='" + String(menuDash, 1) + " " +
      String(menuGap, 1) + "' transform='rotate(" + menuRotate + ")'/>"
      "<circle cx='120' cy='120' r='" + n(static_cast<int>(menuMid)) +
      "' fill='none' stroke='" + calmText + "' stroke-width='" + n(menuBand) +
      "' stroke-dasharray='" + String(menuDash, 1) + " " +
      String(menuArc, 1) + "' stroke-dashoffset='" +
      String(-menuSeg * static_cast<float>(MENU_SCREEN), 1) +
      "' transform='rotate(" + menuRotate + ")'/>";
  // The brightness mark, at the centre of its own segment: a disc with one half
  // filled, which is what drawMenuIcon() paints there. The ground shows through
  // the filled half because the segment under it is filled, so the mark is set
  // in the calm ground rather than in ink - the one icon on this page that has
  // to know what it is standing on.
  const float screenAngle =
      static_cast<float>(MENU_SCREEN) * T_MENU_SEGMENT_DEGREES * DEG_TO_RAD;
  const int brightX = 120 + static_cast<int>(menuMid * sinf(screenAngle));
  const int brightY = 120 - static_cast<int>(menuMid * cosf(screenAngle));
  out += helpScreen(
      "The device menu",
      // The count comes from the constant the ring is drawn from, so an entry
      // that arrives or leaves cannot leave this sentence behind.
      String(T_MENU_SEGMENTS) +
          " entries around the rim, End session at the top and Sleep now "
          "beside it. Tap to select, "
          "press the middle to act. Sleep now and End session take "
          "two presses: the first turns the entry red, the second acts.",
      disc + calm + "'/>" + menuRingSvg +
          "<circle cx='" + n(brightX) + "' cy='" + n(brightY) +
          "' r='7' fill='none' stroke='" + calm + "' stroke-width='2'/>"
          "<path d='M" + n(brightX) + " " + n(brightY - 7) + " A7 7 0 0 1 " +
          n(brightX) + " " + n(brightY + 7) + " Z' fill='" + calm + "'/>" +
          sText(menuLabel(MENU_SCREEN), T_MENU_NAME_Y, S_BODY, 17, calmText) +
          sMeta("Balanced 60/255", T_MENU_VALUE_Y, calmLabel) +
          sMeta("Tap to change", T_MENU_HINT_Y, calmMuted) +
          sPill(88, T_MENU_CLOSE_Y, 64, 28, "Close", hairFill, hairInk,
                hairLine));

  // Today, the last segment: renderMenu()'s rows - the value, the met line and
  // the hint on the T_MENU_* rows, Close above the name - and drawMenuIcon()'s
  // mark - a thin ring with its first quarter thickened and a dot at the
  // centre - in its own segment. Built with += (CLAUDE.md, operator+).
  {
    const float todayAngle =
        static_cast<float>(MENU_TODAY) * T_MENU_SEGMENT_DEGREES * DEG_TO_RAD;
    const int tx = 120 + static_cast<int>(menuMid * sinf(todayAngle));
    const int ty = 120 - static_cast<int>(menuMid * cosf(todayAngle));
    String today = disc;
    today += calm;
    today += "'/><circle cx='120' cy='120' r='";
    today += n(static_cast<int>(menuMid));
    today += "' fill='none' stroke='";
    today += trackCalm;
    today += "' stroke-width='";
    today += n(menuBand);
    today += "' stroke-dasharray='";
    today += String(menuDash, 1);
    today += ' ';
    today += String(menuGap, 1);
    today += "' transform='rotate(";
    today += menuRotate;
    today += ")'/><circle cx='120' cy='120' r='";
    today += n(static_cast<int>(menuMid));
    today += "' fill='none' stroke='";
    today += calmText;
    today += "' stroke-width='";
    today += n(menuBand);
    today += "' stroke-dasharray='";
    today += String(menuDash, 1);
    today += ' ';
    today += String(menuArc, 1);
    today += "' stroke-dashoffset='";
    today += String(-menuSeg * static_cast<float>(MENU_TODAY), 1);
    today += "' transform='rotate(";
    today += menuRotate;
    today += ")'/><circle cx='";
    today += n(tx);
    today += "' cy='";
    today += n(ty);
    today += "' r='7.5' fill='none' stroke='";
    today += calm;
    today += "' stroke-width='1'/><path d='M";
    today += n(tx);
    today += ' ';
    today += n(ty - 7);
    today += " A7 7 0 0 1 ";
    today += n(tx + 7);
    today += ' ';
    today += n(ty);
    today += "' fill='none' stroke='";
    today += calm;
    today += "' stroke-width='4'/><circle cx='";
    today += n(tx);
    today += "' cy='";
    today += n(ty);
    today += "' r='2' fill='";
    today += calm;
    today += "'/>";
    today += sText(menuLabel(MENU_TODAY), T_MENU_NAME_Y, S_BODY, 17, calmText);
    today += sMeta("3h 10m of 5h 30m", T_MENU_VALUE_Y, calmLabel);
    today += sMeta("2 of 3 targets met", T_MENU_SECOND_Y, calmMuted);
    today += sMeta("Tap for each side", T_MENU_HINT_Y, calmMuted);
    today += sPill(88, T_MENU_CLOSE_Y, 64, 28, "Close", hairFill, hairInk,
                   hairLine);
    out += helpScreen(
        "Today, in the menu",
        "The day ring in words: today's work on the sides with a target, "
        "against their total, and how many targets are met. Tap the middle to "
        "step through the sides one at a time, each against its own target, "
        "and back to the day. Set the targets on the Sides page. On a rest "
        "day it gives the day's work and says Rest day, with no target.",
        today);
  }

  // The rim for the next two figures: renderMenu()'s track with one segment
  // filled, as the Today figure above draws it. Built with += (CLAUDE.md).
  auto menuRimFor = [&](uint8_t entry) {
    String rim = disc;
    rim += calm;
    rim += "'/><circle cx='120' cy='120' r='";
    rim += n(static_cast<int>(menuMid));
    rim += "' fill='none' stroke='";
    rim += trackCalm;
    rim += "' stroke-width='";
    rim += n(menuBand);
    rim += "' stroke-dasharray='";
    rim += String(menuDash, 1);
    rim += ' ';
    rim += String(menuGap, 1);
    rim += "' transform='rotate(";
    rim += menuRotate;
    rim += ")'/><circle cx='120' cy='120' r='";
    rim += n(static_cast<int>(menuMid));
    rim += "' fill='none' stroke='";
    rim += calmText;
    rim += "' stroke-width='";
    rim += n(menuBand);
    rim += "' stroke-dasharray='";
    rim += String(menuDash, 1);
    rim += ' ';
    rim += String(menuArc, 1);
    rim += "' stroke-dashoffset='";
    rim += String(-menuSeg * static_cast<float>(entry), 1);
    rim += "' transform='rotate(";
    rim += menuRotate;
    rim += ")'/>";
    return rim;
  };

  // Three taps on WiFi status: renderMenu()'s wifiSetupOnlyNow rows, the
  // reason, the setup network's name and the hint on the T_MENU_* rows.
  {
    String alone = menuRimFor(MENU_WIFI_STATUS);
    alone += sText(menuLabel(MENU_WIFI_STATUS), T_MENU_NAME_Y, S_BODY, 17, calmText);
    alone += sMeta("Setup network only", T_MENU_VALUE_Y, calmLabel);
    alone += sMeta(setupSsid_, T_MENU_SECOND_Y, calmText);
    alone += sMeta("Tap to try now", T_MENU_HINT_Y, calmMuted);
    alone += sPill(88, T_MENU_CLOSE_Y, 64, 28, "Close", hairFill, hairInk,
                   hairLine);
    String text = "Three quick taps on <b>WiFi status</b> put up the setup "
                  "network by itself, with the saved networks paused so a "
                  "phone can find it. It stays ";
    text += String(RECOVERY_WINDOW_MS / 60000UL);
    text += " minutes, longer while a phone is on it, and the standby face "
            "reads <b>Setup network on</b>. One tap ends it.";
    out += helpScreen("Setup network on its own", text, alone);
  }

  // The menu's two codes: renderMenuCode(), from the same encoder and the same
  // geometry (Theme.h), so each is the code the glass shows and it scans.
  // Built with += (CLAUDE.md, operator+).
  auto codeArt = [&](const QrCode& code, const String& caption) {
    // The whole glass paper, in both appearances, as drawCode() paints it.
    String art = disc;
    art += colourHex(T_PAPER);
    art += "'/><path fill='";
    art += colourHex(T_INK);
    art += "' d='";
    // One run of dark modules per subpath, so the figure is a few kilobytes
    // rather than a rectangle for every module.
    const int left = T_QR_LEFT;
    const int top = T_QR_TOP;
    for (uint8_t y = 0; y < code.size; ++y) {
      for (uint8_t x = 0; x < code.size;) {
        if (!code.module(x, y)) {
          ++x;
          continue;
        }
        uint8_t end = x;
        while (end < code.size && code.module(end, y)) ++end;
        art += 'M';
        art += n(left + x * T_QR_MODULE_PX);
        art += ' ';
        art += n(top + y * T_QR_MODULE_PX);
        art += 'h';
        art += n((end - x) * T_QR_MODULE_PX);
        art += 'v';
        art += n(T_QR_MODULE_PX);
        art += 'h';
        art += n(-(end - x) * T_QR_MODULE_PX);
        art += 'z';
        x = end;
      }
    }
    art += "'/>";
    art += sMeta(caption, T_QR_CAPTION_Y, colourHex(T_PALETTE_LIGHT.muted));
    return art;
  };

  // Device PIN's code, and the hand-over's on the first standby, which is the
  // same face (AppController::renderHandOver()). For this cube's own address,
  // so the figure scans as the glass's does; pomocube.local when the cube has
  // no address of its own to give, which is the name the README sends owners
  // to. The PIN is not
  // printed: this page can be on a shared screen, and the glass is where the
  // PIN is read.
  {
    char url[WEB_APP_URL_SIZE] = {};
    const String address = wifiConnected() ? stationIp() : String("pomocube.local");
    webAppUrl(address.c_str(), url, sizeof(url));
    out += helpScreen(
        "Web app code",
        "One tap on <b>Device PIN</b> shows a code for this app's address, "
        "with the PIN under it, so a phone on the same network can open the "
        "app without typing the address. Tap again to put it away. It needs "
        "the cube on a network: offline, the tap says so instead. After setup "
        "the clock wears this code until the app has been opened from home "
        "Wi-Fi; a tap puts it away there too.",
        codeArt(qrEncode(url, -1, T_QR_VERSION), "PIN &#8226;&#8226;&#8226;&#8226;&#8226;&#8226;"));
  }

  out += helpScreen(
      "Help code",
      "One tap on <b>About</b> shows a code for the installer site's help, "
      "for when this app cannot be reached. Tap again to put it away. Two "
      "quick taps on About restart the cube.",
      codeArt(qrEncode(POMO_HELP_URL, -1, T_QR_VERSION), "Scan for help"));

  out += "</div>";
  // Show on the cube: the cards that carry a button post its screen to /show
  // and print the cube's one-sentence answer beside it. The answer is set as
  // textContent, and the request names a screen from a fixed list the device
  // checks again; nothing on the page reaches the glass but that word.
  out += "<script>(function(){"
         "document.addEventListener('click',function(ev){"
         "var b=ev.target.closest&&ev.target.closest('[data-show]');if(!b)return;"
         "var note=b.nextElementSibling;var x=new XMLHttpRequest();"
         "x.open('POST','/show');"
         "x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');"
         "x.onload=function(){var m='';try{m=JSON.parse(x.responseText).message||'';}catch(e){}"
         "if(note)note.textContent=m||'The cube did not answer.';};"
         "x.onerror=function(){if(note)note.textContent='The cube did not answer.';};"
         "x.send('screen='+encodeURIComponent(b.dataset.show));});"
         "})();</script>";
  return out;
}

namespace {

constexpr const char* LIFE_WHAT[LIFE_SUPPORT_KINDS] = {
    "Stand up and stretch.", "Drink some water.",
    // The 20-20-20 rule in the units an owner here uses: twenty feet is about
    // six metres, and the seconds are the part people cut short.
    "Look at something about six metres away for twenty seconds.",
    "Whatever you asked to be reminded of."};

}  // namespace

String Connectivity::setupTimerKinds() const {
  // Both figures carry side 1's name and colour on purpose: the difference is
  // a setting on a side, not a different side, and two names would suggest
  // otherwise. Rows and sizes are renderTimer()'s, as in helpScreens().
  const String ink = colourHex(T_INK);
  const String onInk = colourHex(T_TEXT_ON_INK);
  const String track = colourHex(T_TRACK_INK);
  const String accent = sideAccent(1);
  const String name = htmlEscape(String(config_->data().activities[0].name));
  const String disc = "<circle cx='120' cy='120' r='120' fill='" + ink + "'/>";

  // The pip as drawOrbitPip() paints it: T_ORBIT_PIP_DEGREES of the ring band,
  // square-ended because the firmware fills it with radial lines, starting at
  // orbitPhase() of the figure shown - 17 seconds past the minute for 42:17.
  const float circumference = 2.0f * 3.14159265f * 111.0f;
  const float pip = circumference * T_ORBIT_PIP_DEGREES / 360.0f;
  const float start = orbitPhase(17000UL) * 360.0f - 90.0f;
  String orbit = "<circle cx='120' cy='120' r='111' fill='none' stroke='";
  orbit += track;
  orbit += "' stroke-width='10'/><circle cx='120' cy='120' r='111' fill='none' stroke='";
  orbit += accent;
  orbit += "' stroke-width='10' stroke-dasharray='";
  orbit += String(pip, 1);
  orbit += " ";
  orbit += String(circumference - pip, 1);
  orbit += "' transform='rotate(";
  orbit += String(start, 1);
  orbit += " 120 120)' id='kind-pip'/>";

  // The ids are for the script below; what they wrap is the still picture a
  // browser asking for reduced motion keeps.
  String pomodoro = disc;
  pomodoro += "<g id='kind-ring'>";
  pomodoro += sRing(0.62f, accent, track);
  pomodoro += "</g>";
  pomodoro += sEyebrow(name, 58, accent);
  pomodoro += "<g id='kind-down'>";
  pomodoro += sText("18:42", 88, S_HERO, 34, onInk, "800", "-1.5");
  pomodoro += "</g>";
  String timer = disc;
  timer += orbit;
  timer += sEyebrow(name, 58, accent);
  timer += "<g id='kind-up'>";
  timer += sText("42:17", 88, S_HERO, 34, onInk, "800", "-1.5");
  timer += "</g>";

  String out = "<div class='screen-grid kinds'>";
  out += helpScreen("Pomodoro",
                    "Counts down from the work minutes, then offers a break.",
                    pomodoro);
  out += helpScreen("Timer",
                    "Counts up while the side is down. No target, no break.",
                    timer);
  out += "</div>";
  // Both run fast so the difference shows in a few seconds: a Pomodoro of the
  // owner's own work minutes fills in ten, holds full for two as the cube
  // does when it finishes, and starts again; a timer gains a minute - one turn
  // of the pip, ORBIT_PERIOD_MS - every four, and never ends.
  out += "<script>(function(){"
         "if(matchMedia('(prefers-reduced-motion: reduce)').matches)return;"
         "const ring=document.querySelector('#kind-ring circle:last-child');"
         "const down=document.querySelector('#kind-down text');"
         "const up=document.querySelector('#kind-up text');"
         "const pip=document.getElementById('kind-pip');"
         "if(!ring||!down||!up||!pip)return;"
         "const C=";
  out += String(circumference, 2);
  out += ",WORK=";
  out += String(static_cast<uint32_t>(config_->data().activities[0].workMinutes) * 60UL);
  out += ";"
         "function mmss(s){s=Math.floor(s);const m=Math.floor(s/60)%100;"
         "return String(m).padStart(2,'0')+':'+String(s%60).padStart(2,'0');}"
         "const t0=performance.now();"
         "function frame(now){const t=(now-t0)/1000;"
         "const p=Math.min((t%12)/10,1);const lit=C*p;"
         "ring.setAttribute('stroke-dasharray',lit.toFixed(1)+' '+(C-lit).toFixed(1));"
         "ring.style.opacity=lit<1?0:1;"
         "down.textContent=mmss(WORK*(1-p));"
         "const s=t*15;"
         "pip.setAttribute('transform','rotate('+((s%60)*6-90).toFixed(1)+' 120 120)');"
         "up.textContent=mmss(s);"
         "requestAnimationFrame(frame);}"
         "requestAnimationFrame(frame);})();</script>";
  return out;
}

String Connectivity::sessionStrip(int8_t current) const {
  // The help page drew every screen and no way between them, and the one idea
  // the rest hangs on - a session holds the timers, and the face on the desk
  // decides which one runs - was a sentence inside a folded question. This is
  // that sentence drawn: the screens in the order a session meets them, each
  // with what the owner does to reach the next.
  //
  // The frames are helpScreens()'s, at the same rows and rectangles, in side
  // 1's name and colour and the appearance the glass is in - smaller, because
  // the strip is read for its order rather than for any one screen's detail.
  // Everything is built with +=: CLAUDE.md, on operator+.
  const DeviceConfig& c = config_->data();
  const String calm = colourHex(theme().groundCalm);
  const String calmText = colourHex(theme().text);
  const String calmMuted = colourHex(theme().muted);
  const String calmHair = colourHex(theme().hairline);
  const String ink = colourHex(T_INK);
  const String paper = colourHex(T_PAPER);
  const String onInk = colourHex(T_TEXT_ON_INK);
  const String mutedInk = colourHex(T_MUTED_ON_INK);
  const String mint = colourHex(T_MINT);
  const String trackInk = colourHex(T_TRACK_INK);
  const bool calmIsInk = theme().groundCalm == T_INK;
  const String trackCalm = colourHex(calmIsInk ? T_TRACK_INK : T_TRACK);
  const String primFill = calmIsInk ? paper : ink;
  const String primInk = calmIsInk ? ink : paper;
  const String hairFill = calmIsInk ? calm : colourHex(theme().surface);
  const String hairInk = calmIsInk ? paper : ink;
  const String hairLine = calmIsInk ? mutedInk : calmHair;
  const String accent = sideAccent(1);
  const String name = htmlEscape(String(c.activities[0].name));
  const String other = c.activities[1].name[0]
                           ? htmlEscape(String(c.activities[1].name))
                           : String("Side 2");
  const bool pomodoro = c.activities[0].pomodoro;
  const String settle = String(c.provisionalSeconds) + " s";
  const String resume = String(c.resumeWindowSeconds / 60) + " min";

  String calmDisc = "<circle cx='120' cy='120' r='120' fill='";
  calmDisc += calm;
  calmDisc += "'/><circle cx='120' cy='120' r='117' fill='none' stroke='";
  calmDisc += calmHair;
  calmDisc += "' stroke-width='1.5'/>";
  String inkDisc = "<circle cx='120' cy='120' r='120' fill='";
  inkDisc += ink;
  inkDisc += "'/>";

  // The running timer's ring as the kind of side 1 draws it: filling for a
  // Pomodoro, a short pip orbiting for a timer with no target.
  auto runRing = [&](float progress) {
    if (pomodoro) return sRing(progress, accent, trackInk);
    String pip = "<circle cx='120' cy='120' r='111' fill='none' stroke='";
    pip += trackInk;
    pip += "' stroke-width='10'/><circle cx='120' cy='120' r='111' fill='none' stroke='";
    pip += accent;
    pip += "' stroke-width='10' stroke-dasharray='40 657' transform='rotate(10 120 120)'/>";
    return pip;
  };
  const char* figure = pomodoro ? "18:42" : "42:17";

  struct Frame {
    String art;
    const char* title;
    String text;
  };
  Frame frames[SESSION_STRIP_STAGES];

  // 0. Standby, renderClock()'s rows.
  frames[0].art = calmDisc;
  frames[0].art += sWifiMark(120, 26, 3, calmText, trackCalm,
                             colourHex(theme().dangerText));
  frames[0].art += sText("09:24", 101, S_HERO, 34, calmText, "800", "-1.5");
  frames[0].art += sPill(57, 174, 126, 28, "Start session", primFill, primInk, "");
  frames[0].title = "Start";
  frames[0].text = "Press <b>Start session</b>, then set a side down.";

  // 1. renderProvisional(): the ring filling towards the threshold.
  frames[1].art = inkDisc;
  frames[1].art += sRing(0.35f, accent, trackInk);
  frames[1].art += sEyebrow(name, 62, accent);
  frames[1].art += sText("Starting", 92, S_TITLE, 25, onInk, "800", "-1");
  frames[1].art += sText("in 2", 138, S_BODY, 17, mutedInk);
  frames[1].title = "Hold still";
  frames[1].text = "It starts after ";
  frames[1].text += settle;
  frames[1].text += " on the desk. Lift it sooner and nothing is kept.";

  // 2. renderTimer().
  frames[2].art = inkDisc;
  frames[2].art += runRing(0.62f);
  frames[2].art += sEyebrow(name, 58, accent);
  frames[2].art += sText(figure, 88, S_HERO, 34, onInk, "800", "-1.5");
  frames[2].art += sEyebrow(pomodoro ? "Pomodoro" : "Open timer", 136, mutedInk);
  frames[2].art += sMeta("Tap to pause", 156, mutedInk);
  frames[2].title = "It counts";
  frames[2].text = "Every second from the moment it settled. Tap to pause.";

  // 3. The movement pause: the frozen face, Paused at 134, Keep and End.
  frames[3].art = inkDisc;
  frames[3].art += runRing(0.62f);
  frames[3].art += sEyebrow(name, 58, accent);
  frames[3].art += sText(figure, 88, S_HERO, 34, onInk, "800", "-1.5");
  frames[3].art += sEyebrow("Paused", 134, colourHex(T_CORAL));
  frames[3].art += sPill(56, 152, 64, 32, "Keep", paper, ink, "");
  frames[3].art += sPill(128, 152, 56, 32, "End", colourHex(T_DANGER_FILL),
                         colourHex(T_DANGER_INK), "");
  frames[3].title = "Lift to pause";
  frames[3].text = "Held for ";
  frames[3].text += String(TURN_GRACE_MS / 1000.0f, 1);
  frames[3].text += " s, it says so, and stays paused while it is in your hand. "
                    "Set it back down on the same side within ";
  frames[3].text += resume;
  frames[3].text += " and it carries on.";

  // 4. The hand-over, as helpScreens() draws it.
  const bool asks = c.switchWaitSeconds == SWITCH_WAIT_NEVER;
  const String wait =
      String(offerWaitMs(c.switchWaitSeconds, c.provisionalSeconds) / 1000UL);
  // With a count, the turn shows one screen: the new side's own count,
  // renderProvisional() in side 2's name and colour (E0).
  frames[4].art = inkDisc;
  if (!asks) {
    const String second = sideAccent(2);
    frames[4].art += sRing(0.34f, second, trackInk);
    frames[4].art += sEyebrow(other, 62, second);
    frames[4].art += sText("Starting", 92, S_TITLE, 25, onInk, "800", "-1");
    String in = "in ";
    in += wait;
    frames[4].art += sText(in, 138, S_BODY, 17, mutedInk);
    frames[4].art += sMeta("Tap to cancel", 170, mutedInk);
  } else {
    frames[4].art += runRing(0.34f);
    frames[4].art += sEyebrow(name, 58, accent);
    frames[4].art += sText("07:12", 88, S_HERO, 34, onInk, "800", "-1.5");
  }
  if (asks) {
    String ask = "Start ";
    ask += other;
    ask += "?";
    frames[4].art += sMeta(ask, 134, onInk);
    frames[4].art += sPill(56, 152, 64, 32, "Start", paper, ink, "");
    frames[4].art += sPill(128, 152, 56, 32, "End", colourHex(T_DANGER_FILL),
                           colourHex(T_DANGER_INK), "");
  }
  frames[4].title = "Turn to switch";
  if (asks) {
    frames[4].text = "Another side asks before it takes over. The first timer is saved.";
  } else {
    frames[4].text = "Another side counts in for ";
    frames[4].text += wait;
    frames[4].text += " s, then the first timer is saved. A tap keeps it, paused.";
  }

  // 5. The finish: Pomodoro complete for a countdown side, Saved for a timer.
  if (pomodoro) {
    frames[5].art = inkDisc;
    frames[5].art += sRing(1.0f, accent, trackInk);
    frames[5].art += sEyebrow("Pomodoro", 50, accent);
    frames[5].art += sText("Complete", 68, S_TITLE, 25, onInk, "800", "-1");
    frames[5].art += sPill(61, 106, 118, 32, "Start break", paper, ink, "");
    frames[5].art += sPill(38, 144, 44, 30, "+5", ink, paper, mutedInk);
    frames[5].title = "It finishes";
    frames[5].text = "Saved the moment it ends. It waits, pulsing, until you answer.";
  } else {
    frames[5].art = calmDisc;
    frames[5].art += sRing(1.0f, mint, trackCalm);
    frames[5].art += sEyebrow("Saved", 52, calmMuted);
    frames[5].art += sText(name, 70, S_BODY, 17, calmText);
    frames[5].art += sText("42:17", 104, S_HERO, 34, calmText, "800", "-1.5");
    frames[5].art += sMeta("Turn to another side", 150, calmMuted);
    frames[5].title = "End a timer";
    frames[5].text = "Tap to pause, then <b>End</b>. The timer is saved; the session stays open.";
  }

  // 6. The break selector.
  frames[6].art = calmDisc;
  frames[6].art += sRing(0.0f, mint, trackCalm);
  frames[6].art += sEyebrow("Minutes", 54, calmMuted);
  {
    static const int PX[4] = {38, 124, 38, 124};
    static const int PY[4] = {70, 70, 114, 114};
    for (uint8_t i = 0; i < 4; ++i) {
      frames[6].art += sPill(PX[i], PY[i], 78, 38, String(c.breakPresets[i]),
                             mint, ink, "");
    }
  }
  frames[6].art += sPill(76, 160, 88, 38, "Custom", hairFill, hairInk, hairLine);
  frames[6].title = "Rest on the base";
  frames[6].text = "Side 5 is a break. Breaks never count as work.";

  // 7. renderEndConfirmation().
  frames[7].art = calmDisc;
  frames[7].art += sGrabber(T_GRABBER_TOP_Y, calmMuted);
  frames[7].art += sText("End this", 56, S_TITLE, 25, calmText, "800", "-1");
  frames[7].art += sText("session?", 88, S_TITLE, 25, calmText, "800", "-1");
  frames[7].art += sMeta("1:12:40 will be saved", 134, calmMuted);
  frames[7].art += sPill(31, 152, 96, 36, "Continue", hairFill, hairInk, hairLine);
  frames[7].art += sPill(135, 152, 74, 36, "End", colourHex(T_DANGER_FILL),
                         colourHex(T_DANGER_INK), "");
  frames[7].title = "Push up to end";
  frames[7].text = "Swipe up from the bottom edge. It asks first.";

  // 8. renderSessionSummary(): the session, added up.
  frames[8].art = calmDisc;
  frames[8].art += sEyebrow("Session ended", 52, calmMuted);
  frames[8].art += sText("1h 42m", 76, S_TITLE, 25, calmText, "800", "-1");
  frames[8].art += sText("focused", 116, S_BODY, 17, calmText);
  frames[8].art += sMeta("in a 2h 5m session", 142, calmMuted);
  frames[8].title = "Added up";
  frames[8].text = "What you focused, out of the time the session was open. Then the clock.";

  String out = "<ol class='strip' aria-label='A session, start to finish'>";
  for (uint8_t i = 0; i < SESSION_STRIP_STAGES; ++i) {
    out += "<li data-stage='";
    out += String(i);
    out += "'";
    if (current >= 0 && i < current) out += " class='done'";
    if (current >= 0 && i == current) out += " class='now' aria-current='step'";
    out += "><svg viewBox='0 0 240 240' aria-hidden='true'>";
    out += frames[i].art;
    out += "</svg><b><i>";
    out += String(i + 1);
    out += "</i>";
    out += frames[i].title;
    out += "</b><p>";
    out += frames[i].text;
    out += "</p></li>";
  }
  out += "</ol>";
  return out;
}

// Setup's sixth step: one real session on the cube, recorded nowhere, in five
// beats. The glass says what to do next (practiceCue() in CoreTimer.h) and
// this page is the map: the five beats, the one the cube says the owner is on
// marked, and a line on each saying what it teaches. Reading and doing are on
// one surface - the cube - and the phone can be put down. Everything is in the
// page from the start, as text, and the script only marks the beats: the name
// in them is the owner's, escaped once here, and never becomes script.
String Connectivity::practiceStep() const {
  const DeviceConfig& c = config_->data();
  const String name = htmlEscape(String(c.activities[0].name));
  const String settle = String(c.provisionalSeconds);
  const String resume = String(c.resumeWindowSeconds / 60);

  String out;
  out.reserve(6144);
  out += "<div class='page-intro'><h1>Try a session.</h1><p class='lede'>"
         "Follow the cube: its screen says what to do next, and this list "
         "keeps up. One real session, start to finish, with nothing saved."
         "</p></div>"
         // Practice is the last step, so skipping it finishes setup: the same
         // post as the button at the foot of the page.
         "<form class='practice-skip' method='post' action='/setup/complete'>"
         "<button class='link-button'>Skip, I&rsquo;ll learn as I go</button>"
         " <span class='muted'>and finish setup</span></form>";
  struct Beat {
    const char* title;
    String text;
  };
  Beat beats[PRACTICE_BEATS];
  beats[0].title = "Start";
  beats[0].text = "Press <b>Start session</b>, then turn side 1, <b>";
  beats[0].text += name;
  beats[0].text += "</b>, face down. It starts after ";
  beats[0].text += settle;
  beats[0].text += " s still.";
  beats[1].title = "Pause by lifting";
  beats[1].text = "Pick the cube up, then set it back on the same side within ";
  beats[1].text += resume;
  beats[1].text += " min.";
  beats[2].title = "Glance";
  beats[2].text = "Pull down from the top edge to see the clock. Push up, or "
                  "tap, to go back.";
  beats[3].title = "Break";
  beats[3].text = "Rest the cube on break, side 5, and choose the minutes. "
                  "Breaks never count as work.";
  beats[4].title = "End";
  beats[4].text = "Push up from the bottom edge, then press <b>End</b>. "
                  "<b>Continue</b> carries on instead.";
  out += "<ol class='practice-beats' aria-label='The practice, beat by beat'>";
  for (uint8_t i = 0; i < PRACTICE_BEATS; ++i) {
    out += "<li data-beat='";
    out += String(i);
    out += "'";
    if (i == 0) out += " class='now' aria-current='step'";
    out += "><b>";
    out += beats[i].title;
    out += "</b><span class='muted'>";
    out += beats[i].text;
    out += "</span></li>";
  }
  out += "</ol>";
  // The end, and the one finish practice cannot reach: a Pomodoro takes its
  // whole length, so it is offered here once the session is over and the
  // glass is back on its clock, where a screen may be shown.
  out += "<div class='practice-done' hidden aria-live='polite'>"
         "<p><b>That was practice. Nothing was saved.</b> From now on, every "
         "session is.</p>"
         "<p class='practice-extra'><button type='button' class='secondary' "
         "id='practice-finish'>See a Pomodoro finish</button> "
         "<span class='muted'>On the cube for ten seconds, once it is showing "
         "the clock.</span></p></div>"
         "<form class='actions' method='post' action='/setup/complete'>"
         "<button id='practice-next'>Finish setup &rarr;</button></form>";
  // A failed poll changes nothing on the page; the device keeps the stage
  // for PRACTICE_KEEPALIVE_MS, so a phone that dropped off the setup network
  // and comes back carries on from where it was. Twice a second, so the list
  // keeps up with the hand: the glass already said it, and a map that lagged
  // a beat behind would read as the cube not having seen it.
  out += "<script>(function(){"
         "var items=document.querySelectorAll('.practice-beats li');"
         "var done=document.querySelector('.practice-done');"
         "function show(stage){"
         "for(var i=0;i<items.length;i++){var li=items[i];"
         "li.classList.toggle('done',i<stage);li.classList.toggle('now',i===stage);"
         "if(i===stage){li.setAttribute('aria-current','step');}else{li.removeAttribute('aria-current');}}"
         "if(done)done.hidden=stage<items.length;}"
         "var last=0;"
         "function ask(extra){var x=new XMLHttpRequest();"
         "x.open('POST','/setup/practice');"
         "x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');"
         "x.onload=function(){if(x.status!==200)return;"
         "try{var s=JSON.parse(x.responseText).stage;}catch(e){return;}"
         "if(typeof s==='number'&&s>=0&&s!==last){last=s;show(s);}};"
         "x.send(extra||'');}"
         "ask();setInterval(function(){ask();},500);"
         "var b=document.getElementById('practice-finish');"
         "if(b)b.addEventListener('click',function(){ask('show=finish');});"
         "})();</script>";
  return out;
}

String Connectivity::setupWelcome() const {
  const DeviceConfig& c = config_->data();
  // helpCube()'s walls, in the same pose and numbering, so the first figure
  // the owner sees is the one the help page uses to name the sides.
  static const char* WALL[4] = {
      "M14 14 L14 246 L68 192 L68 68 Z", "M14 14 L246 14 L192 68 L68 68 Z",
      "M246 14 L246 246 L192 192 L192 68 Z", "M14 246 L246 246 L192 192 L68 192 Z"};
  static const int NX[4] = {41, 130, 219, 130};
  static const int NY[4] = {139, 50, 139, 228};
  String svg = "<div class='welcome' aria-hidden='true'><svg viewBox='0 0 260 260'>";
  // Lit in turn by the sheet (.wl, .wg): one wall bright, the others dimmed,
  // and the glass showing what that side times. A browser asking for reduced
  // motion gets all four walls and side 1's name, still.
  for (uint8_t i = 0; i < 4; ++i) {
    svg += "<g class='wl wl";
    svg += String(i);
    svg += "'><path d='";
    svg += WALL[i];
    svg += "' fill='";
    svg += sideAccent(i + 1);
    svg += "' stroke='#0b0f0d' stroke-width='3' stroke-linejoin='round'/><text x='";
    svg += n(NX[i]);
    svg += "' y='";
    svg += n(NY[i] + 9);
    svg += "' text-anchor='middle' fill='#141916' font-size='26' font-weight='850'>";
    svg += String(i + 1);
    svg += "</text></g>";
  }
  svg += "<rect x='68' y='68' width='124' height='124' rx='16' fill='#161c18'/>"
         "<circle cx='130' cy='130' r='54' fill='#0b0f0d'/>";
  const float arc = 2.0f * 3.14159265f * 46.0f;
  for (uint8_t i = 0; i < 4; ++i) {
    const String accent = sideAccent(i + 1);
    const String name = htmlEscape(String(c.activities[i].name));
    svg += "<g class='wg wg";
    svg += String(i);
    svg += "'><circle cx='130' cy='130' r='46' fill='none' stroke='#2b322d' stroke-width='5'/>"
           "<circle cx='130' cy='130' r='46' fill='none' stroke='";
    svg += accent;
    svg += "' stroke-width='5' stroke-linecap='round' stroke-dasharray='";
    svg += String(arc * 0.62f, 1);
    svg += " ";
    svg += String(arc, 1);
    svg += "' transform='rotate(-90 130 130)'/><text x='130' y='126' text-anchor='middle' fill='";
    svg += accent;
    svg += "' font-size='10' font-weight='800' letter-spacing='1.4'";
    // Names run to 24 characters and the glass holds about eleven at this
    // size, so a long one is squeezed to the width rather than cut.
    if (strlen(c.activities[i].name) > 11) svg += " textLength='72' lengthAdjust='spacingAndGlyphs'";
    svg += ">";
    String upper = name;
    upper.toUpperCase();
    svg += upper;
    svg += "</text><text x='130' y='148' text-anchor='middle' fill='#f3f1eb' font-size='20' font-weight='800'>";
    if (c.activities[i].pomodoro) {
      if (c.activities[i].workMinutes < 10) svg += "0";
      svg += String(c.activities[i].workMinutes);
      svg += ":00";
    } else {
      svg += "00:00";
    }
    svg += "</text></g>";
  }
  svg += "</svg></div>";
  return svg;
}

String Connectivity::setupReminders() const {
  const DeviceConfig& c = config_->data();
  const String ink = colourHex(T_INK);
  const String onInk = colourHex(T_TEXT_ON_INK);
  const String track = colourHex(T_TRACK_INK);
  const String accent = sideAccent(1);
  const String name = htmlEscape(String(c.activities[0].name));

  // One glass: a running timer, and each reminder taking it over in turn the
  // way renderLifeSupport() does - its ground, the icon at row 88, the name at
  // 152 - before the timer comes back, still counting. The pulse is a fade
  // here; on the glass it is lifePulseTone()'s steps.
  String art = "<circle cx='120' cy='120' r='120' fill='";
  art += ink;
  art += "'/>";
  art += sRing(0.62f, accent, track);
  art += sEyebrow(name, 58, accent);
  art += "<g id='rem-time'>";
  art += sText("18:42", 88, S_HERO, 34, onInk, "800", "-1.5");
  art += "</g>";
  for (uint8_t i = 0; i < LIFE_SUPPORT_FIXED_KINDS; ++i) {
    const LifeSupportKind kind = static_cast<LifeSupportKind>(i);
    const String ground = colourHex(lifeSupportColour(kind, c.manualLifeSupportColour));
    art += "<g id='rem-";
    art += String(i);
    art += "' opacity='0'><circle cx='120' cy='120' r='120' fill='";
    art += ground;
    // The icon's box as renderLifeSupport() places it: LIFE_ART_PX square,
    // centred on row LIFE_ICON_Y.
    art += "'/><g transform='translate(";
    art += String(T_CENTRE - LIFE_ART_PX / 2);
    art += " ";
    art += String(LIFE_ICON_Y - LIFE_ART_PX / 2);
    art += ") scale(";
    art += String(LIFE_ART_PX / 100.0f, 2);
    art += ")'>";
    appendLifeArt(art, i, lifeSupportColour(kind, c.manualLifeSupportColour), 'g');
    art += "</g>";
    art += sText(lifeSupportName(kind), 152, 26, 19, onInk, "800", "-.5");
    art += "</g>";
  }
  // The glass and the sentence that explains it, side by side in one card -
  // one figure needs no grid, and its caption reads better beside it.
  String out = "<article class='rem-intro'><svg viewBox='0 0 240 240' role='img' "
               "aria-label='A reminder over a running timer'>";
  out += art;
  out += "</svg><p>A reminder takes over the screen for a couple of seconds, "
         "then hands it back. Your timer keeps counting.</p></article>";
  out += "<script>(function(){"
         "if(matchMedia('(prefers-reduced-motion: reduce)').matches)return;"
         "const time=document.querySelector('#rem-time text');"
         "const notes=[0,1,2].map(function(i){return document.getElementById('rem-'+i);});"
         "if(!time||notes.some(function(n){return !n;}))return;"
         "const t0=performance.now();"
         "function mmss(s){s=Math.max(0,Math.floor(s));"
         "return String(Math.floor(s/60)).padStart(2,'0')+':'+String(s%60).padStart(2,'0');}"
         // 4.5 s a slot: two of timer, then a reminder for two and a half -
         // about the length of the pulse on the glass.
         "function frame(now){const t=(now-t0)/1000;"
         "time.textContent=mmss(1122-t);"
         "const slot=Math.floor(t/4.5)%3,at=t%4.5;"
         "notes.forEach(function(n,i){let o=0;"
         "if(i===slot&&at>2){o=Math.min(1,(at-2)/.25,(4.5-at)/.25);}"
         "n.setAttribute('opacity',o.toFixed(2));});"
         "requestAnimationFrame(frame);}"
         "requestAnimationFrame(frame);})();</script>";

  // The three product reminders. The manual one needs a name and a colour and
  // waits for Settings. Each card carries its colour as the side cards do, in
  // the stripe along the top, and stands upright so the three sit in a row on
  // a wide screen and stack on a phone.
  out += "<div class='reminders'>";
  for (uint8_t i = 0; i < LIFE_SUPPORT_FIXED_KINDS; ++i) {
    const LifeSupportKind kind = static_cast<LifeSupportKind>(i);
    const String ground = colourHex(lifeSupportColour(kind, c.manualLifeSupportColour));
    const String idx = String(i);
    out += "<section class='reminder-card' style='--side-accent:";
    out += ground;
    out += "'><div class='rem-top'><svg class='rem-icon' viewBox='0 0 56 62' aria-hidden='true'>"
           "<rect width='56' height='62' rx='18' fill='";
    out += ground;
    // 44 units of art centred in the 56 by 62 card.
    out += "'/><g transform='translate(6 9) scale(.44)'>";
    appendLifeArt(out, i, lifeSupportColour(kind, c.manualLifeSupportColour), 'c');
    out += "</g></svg><label class='ap-row side-switch'><input type='checkbox' role='switch' name='life";
    out += idx;
    out += "' aria-label='";
    out += lifeSupportName(kind);
    out += "'";
    if (c.lifeSupportEnabled && c.lifeSupport[i].enabled) out += " checked";
    out += "><span class='ap-track' aria-hidden='true'><span class='ap-knob'></span></span></label></div><h2>";
    out += lifeSupportName(kind);
    out += "</h2><p class='muted'>";
    out += LIFE_WHAT[i];
    out += "</p><label class='every'>Every<input type='number' inputmode='numeric' min='1' max='";
    out += String(LIFE_SUPPORT_MAX_MINUTES);
    out += "' name='lifeMin";
    out += idx;
    out += "' value='";
    out += String(c.lifeSupport[i].intervalMinutes ? c.lifeSupport[i].intervalMinutes
                                                   : LIFE_SUPPORT_DEFAULT_MINUTES[i]);
    out += "'>min of work</label></section>";
  }
  out += "</div>";
  return out;
}

String Connectivity::helpLifeSupport() const {
  const DeviceConfig& c = config_->data();
  String out = "<div class='life-row'>";
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    const LifeSupportKind kind = static_cast<LifeSupportKind>(i);
    const bool manual = kind == LifeSupportKind::Manual;
    const uint16_t ground = lifeSupportColour(kind, c.manualLifeSupportColour);
    const String title = manual ? String(c.manualLifeSupportName)
                                : String(lifeSupportName(kind));
    // The icon at the size the glass draws it against the name, LIFE_ART_PX
    // to the 240 px face: 56 units of art, centred in the 56 by 62 tile.
    out += "<article class='life-item'><svg viewBox='0 0 56 62' aria-hidden='true'>"
           "<rect width='56' height='62' rx='15' fill='";
    out += colourHex(ground);
    out += "'/><g transform='translate(0 3) scale(.56)'>";
    appendLifeArt(out, i, ground, 'h');
    out += "</g></svg><div><b>";
    out += htmlEscape(title);
    out += "</b><span>";
    out += LIFE_WHAT[i];
    out += "</span></div></article>";
  }
  out += "</div>";
  return out;
}

void Connectivity::handleHelp() {
  if (!authenticated()) return requireLogin();
  const DeviceConfig& c = config_->data();
  const String accent = sideAccent(1);
  // Two turns of the cube, named rather than defaulted: both are configurable,
  // and a page that printed the shipped figure would be teaching a threshold
  // this cube may no longer have (PRODUCT_GUIDELINES, orientation rules).
  const String settle = String(c.provisionalSeconds) + "s";
  const String resume = String(c.resumeWindowSeconds / 60) + " min";

  // The opening, sent as a piece of its own: the strip is the first thing an
  // owner new to the cube needs and the largest new figure on the page, and
  // giving it its own String keeps the contiguous allocation each piece needs
  // where it was rather than growing the body by the strip's size.
  String opening;
  opening.reserve(10240);
  opening = "<main><div class='page-intro'>"
            "<h1>The cube, end to end.</h1><p class='lede'>Its sides, its gestures "
            "and every screen it shows.</p></div>"
            // D4. The jump list is plain links to the page's own headings, so it
            // works with no script; the search above it is script's, and stays
            // hidden until the script below shows it.
            "<nav class='help-find' aria-label='On this page'>"
            "<div class='help-search' role='search' hidden><label>Search help"
            "<input type='search' id='help-q' autocomplete='off' spellcheck='false' "
            "placeholder='Pause, battery, Wi-Fi&hellip;' aria-describedby='help-count'>"
            "</label><p id='help-count' class='muted' role='status' aria-live='polite'></p></div>"
            "<ul class='jump-list'>"
            "<li><a href='#session'>A session</a></li>"
            "<li><a href='#the-cube'>The cube</a></li>"
            "<li><a href='#gestures'>Gestures</a></li>"
            "<li><a href='#screens'>Screens</a></li>"
            "<li><a href='#worth-knowing'>Worth knowing</a></li>"
            "<li><a href='#life-support'>Reminders</a></li>"
            "<li><a href='#focus'>Focus link</a></li>"
            "<li><a href='#this-app'>This app</a></li></ul></nav>"
            "<h2 id='session'>A session, start to finish</h2><p class='muted'>A session runs "
            "from Start to End. Inside it, whichever numbered side is on the desk "
            "runs its own timer, and each timer is saved as it finishes. Only "
            "the time a timer was counting goes into your totals.</p>";
  opening += sessionStrip(-1);

  String body;
  // Measured against the finished page rather than guessed. The figures are
  // most of it, and String growth on a device with a few hundred kilobytes of
  // heap is not free - the same reason page() reserves for the stylesheet.
  // Raised by 7 KB for the marks: the view dots on seven screens, the two
  // Marks screens and the browse card. An estimate, not a measurement.
  body.reserve(35840);
  body = helpSprite();
  body += helpCube();

  // ----------------------------------------------------------------- gestures
  body += "<h2 id='gestures'>Gestures</h2><p class='muted'>A tap acts when your finger "
          "lifts, so a hold or a swipe never presses anything on the way. A "
          "swipe that means nothing on a screen does nothing.</p>";
  body += "<div class='help-grid'>";

  body += helpGesture(
      "Tap", "Start a session",
      "The button below the time asks <b>Ready to start?</b> Confirm, and the "
      "cube asks you to <b>Pick a side</b>: set it down on one and that side "
      "begins. A tap elsewhere on standby does nothing.",
      "Clock standby",
      gGlass() + gStandby() + gRipple(130, 181) + gHand(130, 181));

  body += helpGesture(
      "Tap", "Pause the timer",
      "The figure and ring freeze where they stopped, and only <b>Resume</b> "
      "starts them again - a knock on the desk will not. Turn the cube to "
      "another side and it asks before starting that one. Once the timer has "
      "dimmed, the first tap only brightens it, so it never pauses by "
      "accident.",
      "Any running timer",
      gGlass() + gRing(accent) + gRipple() + gHand(G_CX, G_CY));
  // A dimmed timer's wake (DESIGN.md 10a) is said here rather than given a
  // card: it is the same tap on the same face, answered with the backlight
  // instead of the pause.

  body += helpGesture(
      "Hold", "Open the menu",
      "About two thirds of a second, anywhere. Sleep, End session, Screen, "
      "Appearance, Reminders, WiFi, battery, storage, PIN, About and "
      "Today. Hold again or tap <b>Close</b> to leave. Moving the cube does "
      "not close it.",
      "",
      gGlass() + gStandby() + gHold() +
          "<circle cx='130' cy='118' r='28' fill='none' stroke='#dfff72'"
          " stroke-width='7' opacity='.95'/>" +
          gHand(G_CX, G_CY));

  // The hold carried on. Its figure and its numbers come from the firmware's
  // own constants, so a grace or a sweep that changes takes this card with it.
  {
    String sleepText = "Keep holding once the menu opens. After ";
    sleepText += String(SLEEP_HOLD_GRACE_MS / 100UL / 10.0f, 1);
    sleepText += " s the ring empties and fills again from the top, over ";
    sleepText += String(SLEEP_HOLD_SWEEP_MS / 1000UL);
    sleepText += " seconds. Let go once it is full and the cube sleeps - a "
                 "running session is ended and saved first. Let go sooner, or "
                 "slide your finger off, and the menu stays as it was.";
    body += helpGesture("Keep holding", "Put the cube to sleep", sleepText,
                        "Sleep turned on in Settings",
                        gGlass() + gSleepHold() + gHand(G_CX, G_CY + 40));
  }

  body += helpGesture(
      "Swipe down", "Look at the clock",
      "From the top quarter, where the short bar is. The clock slides down "
      "with your finger; let go before it is halfway and it slides back up, "
      "so a slow pull is a peek. Past halfway it stays, with the timer's "
      "digits in a chip; nothing stops. Tap, or push up from the bar at the "
      "bottom, to go back. Until you have used "
      "both pulls, a new timer bounces once each way to show you.",
      "Running and paused timers",
      gGlass() + gRing(accent) + gGrabbers() +
          gBand(G_TOP, G_BAND, false, true) +
          gTrail(178, 46, 198) + gHand(104, 42));

  body += helpGesture(
      "Swipe up", "End the session",
      "From the bottom quarter, where the other bar is. The question rises "
      "with your finger and falls back if you let go before halfway. Past "
      "that it asks first and says what would be saved; the timer runs on "
      "behind the question. Continue, or pull down from the bar at the top, "
      "to go back to it. The break selector takes it too, presets or your "
      "own, so a session left on the base can be ended without turning the "
      "cube.",
      "Running and paused timers, the break selector",
      gGlass() + gRing(accent) + gGrabbers() +
          gBand(G_TOP + 2 * G_R - G_BAND, G_BAND, true, false) +
          gTrail(178, 190, 44) + gHand(118, 196));

  body += helpGesture(
      "Drag across", "Change the view",
      "Across the middle. Four views in a line: the timer or the clock, the "
      "face, your hour marks and your Pomodoro marks. Drag left for the next, "
      "right for the one before; each slides in with your finger and slides "
      "back if you let go before halfway. The dots at the foot say where you "
      "are. Double tap for the face, or from further along straight back. A "
      "tap on the face is for Pip, who notices you; it never pauses the timer. "
      "On standby a tap on a marks view brings the clock back. Each screen "
      "opens on the timer or Pip, whichever you left it on.",
      "Running timers and standby",
      gGlass() + gRing(accent) +
          gBand(G_TOP + G_BAND, 2 * G_R - 2 * G_BAND, true, true) +
          gSweep(G_CY, 38, 222) + gHand(104, G_CY));

  // Upright in the same band. The rim bands keep their own gestures on a
  // timer, so the travel is drawn inside the middle band it has to start in.
  body += helpGesture(
      "Drag up or down", "Browse your marks",
      "From the middle of a marks view. Up for older marks, down for newer "
      "ones and then the next to earn, dimmed, with how far there is to go.",
      "Hour and Pomodoro marks",
      gGlass() + gRing(accent) +
          gBand(G_TOP + G_BAND, 2 * G_R - 2 * G_BAND, true, true) +
          gSweepUpright(G_CX, G_TOP + G_BAND + 6, G_TOP + 2 * G_R - G_BAND - 6) +
          gHand(G_CX + 6, G_CY + 20));

  body += helpGesture(
      "Turn it over", "Choose an activity",
      "Rest a numbered face on the desk for " + settle +
          ". Lift the cube and the timer pauses; set it back down within " + resume +
          " to carry on. Turn it to a different face and that face counts in at "
          "once; a tap on the count keeps the first timer, paused.",
      "Any time in a session",
      gTurn(sideAccent(1), sideAccent(2), sideAccent(3), sideAccent(4)));

  // Side 6 on the desk. The wait quoted is the one the cube actually keeps:
  // the orientation settle the owner set, then GLASS_DOWN_SLEEP_MS on top.
  {
    String downText = "Rest the cube on its glass for about ";
    downText += String((c.stableOrientationMs + GLASS_DOWN_SLEEP_MS + 500UL) /
                       1000UL);
    downText += " seconds. ";
    if (c.deepSleepEnabled) {
      downText += "With no session open it goes to sleep, as <b>Sleep now</b>"
                  " does; turn it back over and tap the glass to wake it.";
    } else {
      downText += "With no session open the glass goes dark and the cube "
                  "stays on the network, because <b>Deep sleep when idle</b> "
                  "is off in <a href='/config#screen'>Settings</a>.";
    }
    downText += " With a session open the timer pauses and the glass goes "
                "dark instead; pick the cube up to carry on.";
    body += helpGesture("Lay it face down", "Put the cube to sleep", downText,
                        "Any time outside setup", gGlassDown());
  }

  body += "</div>";

  // ------------------------------------------------------------------ screens
  body += "<h2 id='screens'>The screens</h2><p class='muted'>As the cube draws them, in "
          "your appearance and side colours.</p>";
  body += helpScreens();

  // ------------------------------------------------------------- worth knowing
  // The rules that are neither a gesture nor a screen, and so have nowhere else
  // on this page to be. Each is a fact an owner discovers late and is annoyed to
  // have discovered late - including, now, the two menu entries that are not on
  // the cube's rim and the gap inside it that answers nothing.
  // The second half, for the same reason /config has one - this was the other
  // page that arrived as a bare footer timestamp. See sendSplitPage().
  String tail;
  // Grown by the finish figure and the reminder lines beside it (B8), and
  // the readable-timer answer (B12), the lessons on the glass, and what the
  // marks are.
  tail.reserve(15360);
  // A question per row, the answer one tap down. These were eleven, then six,
  // then nine cards of equal height in three grids, and the longest answer set
  // the height of its whole row: the page was mostly gaps, and an owner looking
  // for one fact had to read headlines written as slogans to find it. Native
  // <details>, so it needs no script, keeps its keyboard and screen-reader
  // behaviour, and still opens to a link with the matching id.
  auto faq = [&tail](const char* id, const String& question) {
    tail += "<details class='faq'";
    if (id && *id) {
      tail += " id='";
      tail += id;
      tail += "'";
    }
    tail += "><summary>";
    tail += question;
    tail += "</summary><p>";
  };
  auto faqEnd = [&tail]() { tail += "</p></details>"; };
  auto onOff = [](bool on) { return String(on ? " - on" : " - off"); };

  tail += "<h2 id='worth-knowing'>Worth knowing</h2><div class='faq-groups'>";

  // ------------------------------------------------------------ timing
  tail += "<section class='faq-group'><h3>Sessions and timers</h3>";
  faq("", "How do sessions and timers fit together?");
  tail += "A session is the stretch between <b>Start</b> and <b>End</b>; "
          "<a href='#session'>the strip at the top</a> draws one. Each side you rest "
          "the cube on runs its own timer inside it - a Pomodoro, an open timer "
          "or a break - and each is saved to history as it finishes. Ending the "
          "session saves the timer still running and adds the session up.";
  faqEnd();
  faq("", "What counts towards my totals?");
  tail += "Only tracked time. Moving the cube, pauses and time spent at a prompt "
          "count for nothing. A session's wall time may include them; your totals "
          "never do.";
  faqEnd();
  faq("rest-days", "What do rest days and weekly targets do?");
  tail += "Tap your rest days in the row of weekdays under the daily target on the "
          "<a href='/sides'>Sides</a> page; a rest day fills in mint. A rest day has no target: the cube's rim is a plain line and "
          "<b>Today</b> says <b>Rest day</b>. If you do nothing on a rest day, your "
          "streak carries on past it, and it is left out of the days the clock face "
          "counts. Anything you do on one still counts, towards your totals and your "
          "streak. A weekly target, beside each side's daily one, is for work that "
          "does not happen every day. It is shown as a ring on Today's week figure "
          "and in History's weekly table; the cube's rim keeps to the day.";
  faqEnd();
  faq("year", "What are the year, the patterns and the weekly review?");
  tail += "History shows the last twelve months as a square a day, shaded by the "
          "day's work against its targets in the colour of the side that did the "
          "most, with rest days ringed. Choose a day to list its sessions. "
          "<b>Patterns</b> beneath it reads the last four weeks: the hours you focus "
          "most, how long a stretch on each side lasts, the Pomodoros stopped early, "
          "and each side this week against an average week. It appears once there are "
          "two weeks of history. On the first day of your week, Today opens with last "
          "week in one card; <b>Done</b> puts it away in that browser until next week.";
  faqEnd();
  // The ladders from CoreLogic.h's own tables, so a mark that moves takes its
  // answer with it.
  faq("marks", "What are marks?");
  tail += "Milestones you keep. Hours of tracked work earn crystals: ";
  for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
    tail += HOUR_MARK_NAMES[i];
    tail += " at ";
    char hoursText[12];
    groupThousands(HOUR_MARK_HOURS[i], hoursText, sizeof(hoursText));
    tail += hoursText;
    tail += i + 1 < HOUR_MARK_COUNT ? ", " : " hours. ";
  }
  tail += "Completed Pomodoros build a cairn a stone at a time, from ";
  tail += String(POMODORO_MARK_COUNTS[0]);
  tail += " Pomodoros to ";
  {
    char lastText[12];
    groupThousands(POMODORO_MARK_COUNTS[POMODORO_MARK_COUNT - 1], lastText,
                   sizeof(lastText));
    tail += lastText;
  }
  tail += ". When a Pomodoro or a timer earns one, the screen it finishes on "
          "says <b>New mark</b>, and the Marks views' dot lights until you have "
          "looked. Drag across the glass past the face to see them; <b>Today</b> shows "
          "the next of each, and <a href='/history?marks=open#marks'>History</a> the whole "
          "shelf. They count what "
          "your totals count, so a timer you remove from History is taken out "
          "of them too.";
  faqEnd();
  faq("", "What is the difference between a Pomodoro and a timer?");
  tail += "A Pomodoro counts down its work minutes, fills its ring and offers a "
          "break. A timer counts up with no target and no break; a dot circles the "
          "rim once a minute. Setup asked which you wanted for all four sides; "
          "the <b>Pomodoro</b> switch on each side's card on "
          "<a href='/sides'>Sides</a> changes one.";
  faqEnd();
  faq("", "Why is a break always mint?");
  tail += "So a break never looks like work. No side ships in mint, and if you "
          "choose it for one on <a href='/sides'>Sides</a>, the charts still hatch "
          "the break.";
  faqEnd();
  // The whole of an unanswered finish, in one answer. It had a section of
  // its own with a minute-by-minute figure of three curves, which was more
  // than anyone needs to know to live with a cube that flashes until you
  // answer it; the two settings that bend it are named where they live.
  faq("", "What happens when a timer finishes?");
  tail += "The glass flashes between dark and light for five seconds and waits for you. "
          "Touching or lifting the cube stops the flashing. ";
  tail += c.ext.insistentFinish
              ? "It flashes again every minute until you answer."
              : "It breathes for two minutes, then flashes once a minute until "
                "you answer.";
  if (c.ext.quietHoursEnabled) {
    const uint8_t fmt = timeLocaleOf(c.ext).clockFormat;
    char from[12];
    char until[12];
    formatClock(c.ext.quietStartMinute / 60, c.ext.quietStartMinute % 60, fmt,
                from, sizeof(from));
    formatClock(c.ext.quietEndMinute / 60, c.ext.quietEndMinute % 60, fmt,
                until, sizeof(until));
    tail += " Between ";
    tail += from;
    tail += " and ";
    tail += until;
    tail += ", your quiet hours, it only brightens and dims, without the "
            "light flashes, and then waits dim.";
  }
  tail += " Both are under <b>Timers</b> in <a href='/config#timers'>Settings</a>.";
  faqEnd();
  // The longer explanations from the screen cards live here, where there is
  // room: a caption there is held to three lines (DESIGN.md 21).
  faq("", "What can I do when a Pomodoro finishes?");
  tail += "Take the break, or add five more minutes. Still working a minute later? "
          "<b>Keep +1m</b> joins <b>+5</b> beside it, and a press files the whole "
          "minutes since the bell. The session waits up to 99 minutes for an "
          "answer. Pick the cube up to read or press it: the screen stays until "
          "the cube is set down on another side.";
  faqEnd();
  faq("", "What does a gentle start do?");
  tail += "A side set to start gently runs its first Pomodoro for ten minutes, "
          "then offers ten more until you reach its full length.";
  faqEnd();
  faq("", "How do I start a timer?");
  tail += "Press <b>Start session</b> on the standby clock, then set the cube on "
          "a side. Setting it down with no session open starts nothing. While "
          "the glass counts <i>Starting in 3</i>, a tap cancels; the next timer "
          "can start a few seconds later, once the cube is moved.";
  faqEnd();
  {
    String q = "Long breaks";
    if (c.longBreakEvery == 0) {
      q += " - off";
    } else {
      q += " - every ";
      q += String(c.longBreakEvery);
      q += " Pomodoros";
    }
    faq("", q);
    tail += "Dots on the finished-Pomodoro face count the cycle. On the last one "
            "the break button reads <b>Long break</b> and runs ";
    tail += String(c.longBreakMinutes);
    tail += " minutes. Any break that long starts the count again, and so does "
            "ending the session.";
    faqEnd();
  }
  {
    String q = "Still on it?";
    if (c.idleGuardMinutes == 0) {
      q += " - off";
    } else {
      q += " - after ";
      q += String(c.idleGuardMinutes);
      q += " quiet minutes";
    }
    faq("", q);
    tail += "A timer with no end asks <b>Still on</b> when nobody has touched or "
            "moved the cube for a while. <b>Yes</b> keeps the whole stretch. "
            "<b>End</b>, or ten minutes without an answer, saves the timer as it "
            "stood when you were last seen; unanswered, it is marked <b>not "
            "confirmed</b> in history.";
    faqEnd();
  }
  {
    String q = "Step away?";
    if (c.hyperfocusMinutes == 0) {
      q += " - off";
    } else {
      q += " - after ";
      q += String(c.hyperfocusMinutes);
      q += " minutes";
    }
    faq("", q);
    tail += "One notice per timer, over a timer with no end that has run this "
            "long without a pause. It works with reminders switched off.";
    faqEnd();
  }
  // History editing (B11). The one place the owner learns that the history
  // can be corrected at all: nothing on the glass says so.
  faq("forgot", "I forgot to stop the timer");
  tail += "On <a href='/history'>History</a>, choose <b>Show sessions</b> under the "
          "day, then <b>Edit</b> on the timer. Change its <b>Start</b> or <b>End</b> "
          "to when you really began or stopped and choose <b>Save</b>; a timer can "
          "only be shortened, never stretched past what the cube recorded, and "
          "<b>Restore recorded times</b> puts it back. To leave the timer out "
          "altogether, choose <b>Remove</b>: it stays listed, struck through, with "
          "<b>Undo</b> beside it. Neither changes what was recorded, so both can "
          "be undone, and both travel with a JSON export. <b>Add note</b> on the "
          "session says why.";
  faqEnd();
  tail += "</section>";

  // ------------------------------------------------------------ the cube
  tail += "<section class='faq-group'><h3>The menu and touch</h3>";
  faq("", "How does the device menu work?");
  tail += "Tap an entry on the rim to select it and press the middle to act; an "
          "entry that acts says so under its value. The PIN and the setup "
          "password show as you reach them. Tap <b>Close</b> at the top, or "
          "hold, to leave; a minute untouched closes the menu.";
  faqEnd();
  faq("", "Does moving the cube close the menu?");
  tail += "No. The menu stays on the glass. If a timer is running it pauses "
          "behind the menu, and resumes when you set the cube back down.";
  faqEnd();
  faq("", "Where are New PIN and Sync time?");
  tail += "On <a href='/status#security'>Device</a>, which also lists each "
          "signed-in browser with a sign-out. After three wrong PINs the cube "
          "waits longer before each try.";
  faqEnd();
  faq("", "Why does a button respond outside its edge?");
  tail += "Every button answers up to about 9 mm beyond its outline, and a press "
          "between two goes to the nearer. A menu entry reaches inward past the "
          "segment you see, so a tap that falls short still picks it. A button "
          "changes shade as your finger lands and acts when you lift.";
  faqEnd();
  // The lines the glass teaches a new owner (Lesson, CoreLogic.h). Named
  // here, each with whether it is still showing, so an owner who wonders
  // where one went - or why a friend's cube says something theirs does not -
  // has the answer. A line nothing on the cube explains is a line that reads
  // as a fault the day it disappears.
  faq("lessons", "Why did a line on the glass go away?");
  {
    struct Taught { Lesson lesson; const char* line; const char* where; };
    static const Taught TAUGHT[] = {
        // TurnToStart and LiftToCancel are still counted, but neither line
        // retires any more: turn to start is retired, and the settle count
        // always says Tap to cancel.
        {Lesson::SetBack, "Set it back to resume", "on a timer you pick up"},
        {Lesson::SessionOpen, "Session still open", "on Saved and Break over"},
        {Lesson::Glance, "Pull down for clock", "on a running timer"},
        {Lesson::EndSwipe, "Push up to end", "on a running timer"},
    };
    tail += "While you are new to the cube, a few screens say one thing more. "
            "Each line goes for good once you have done what it says twice, "
            "and a restart does not bring it back.</p><ul class='lesson-list'>";
    for (const Taught& t : TAUGHT) {
      tail += "<li><b>";
      tail += t.line;
      tail += "</b> ";
      tail += t.where;
      tail += config_->lessonLearned(t.lesson) ? " - learned" : " - still showing";
      tail += "</li>";
    }
    tail += "</ul><p>Until both pulls are learned, a running timer also "
            "bounces once each way a moment after it appears - down to show "
            "the clock above it, up to show the question below - at most "
            "every two minutes. The short bars at the top and bottom of a "
            "timer stay for good: they mark where the pulls start.";
  }
  faqEnd();
  faq("", "Why did a quick double tap do nothing?");
  tail += "A press in the first quarter second of a new screen is ignored, so a "
          "nervous double tap cannot land on the screen that came next.";
  faqEnd();
  tail += "</section>";

  // ------------------------------------------------------------ power
  tail += "<section class='faq-group'><h3>Power and battery</h3>";
  {
    const uint8_t preset = matchPowerPreset(powerSettingsOf(c));
    const uint8_t timerPercent = static_cast<uint8_t>(
        (timerDimTarget(c.timerLevel, c.activeBrightness, c.timerBrightness) *
             100U + 127U) / 255U);
    String q = "When does the glass dim? - ";
    q += preset == PRESET_CUSTOM ? "Custom" : POWER_PRESETS[preset].name;
    faq("", q);
    tail += "A running timer fades to ";
    tail += String(timerPercent);
    tail += "% after ";
    tail += String(c.timerDimAfterSeconds);
    tail += " seconds untouched and never goes dark. With no timer, the clock "
            "dims to ";
    tail += String((c.standbyBrightness * 100U + 127U) / 255U);
    tail += "% after ";
    tail += minutesPhrase(c.dimAfterSeconds);
    if (c.screenOffAfterSeconds == 0) {
      tail += " and stays there.";
    } else {
      tail += " and switches off after ";
      tail += minutesPhrase(c.screenOffAfterSeconds);
      tail += ".";
    }
    tail += " While the glass is off the cube is still awake and on the network. "
            "A touch, a lift or a turn brings back the screen it was showing; the "
            "waking touch does nothing else.";
    faqEnd();
  }
  // Deep sleep is on for a new cube, and it is the one dark that takes this
  // app away, so the owner who finds the page not answering is told why here.
  {
    String q = "Why does this app stop answering? Deep sleep";
    q += onOff(c.deepSleepEnabled);
    faq("", q);
  }
  if (c.deepSleepEnabled) {
    tail += "With no session open, the cube goes into deep sleep ";
    tail += minutesPhrase(c.deepSleepAfterSeconds);
    tail += " after the last touch: off the network, drawing almost nothing. "
            "Tap the glass and it restarts to the standby clock in a few "
            "seconds, then rejoins the network. It never sleeps while a timer "
            "runs. If a tap ever fails to wake it, press RESET on the board. "
            "Switch it off under <b>Deep sleep when idle</b> in "
            "<a href='/config#screen'>Settings</a>.";
  } else {
    tail += "It should not: <b>Deep sleep when idle</b> is off in "
            "<a href='/config#screen'>Settings</a>, so the cube stays on the network "
            "with the glass dark. If the page still will not open, see "
            "<a href='#isolation'>The cube is online but my laptop can't "
            "reach it</a> below.";
  }
  faqEnd();
  // Setup's second question (A20), answered again here with the owner's
  // current level, since this is where someone squinting at a dimmed timer
  // comes looking.
  {
    String q = "Can the timer stay readable across the room?";
    q += onOff(c.timerLevel == TIMER_LEVEL_FULL);
    faq("", q);
  }
  tail += "Setup asked. To change the answer, set <b>A running timer, once "
          "untouched</b> in <a href='/config#screen'>Settings</a> to <b>Stays at full "
          "brightness</b>, or to half or a quarter for something between. "
          "Brighter costs battery while a timer runs; the clock on standby "
          "dims as before.";
  faqEnd();
  // Travel quiet (A49): the thresholds are TRAVEL_AFTER_MS and TRAVEL_REST_MS,
  // both a minute, and the answer names the owner's current choice.
  faq("", "What does the cube do in a bag?");
  if (c.ext.travelQuiet) {
    tail += "After a minute of movement with no session open it counts as "
            "carried: the glass goes dark and stays dark, turning it starts "
            "nothing, and it stops looking for its network. All three come back "
            "once it has rested a minute. A touch still wakes the glass. Switch "
            "it off under <b>Stay dark while carried</b> in "
            "<a href='/config#screen'>Settings</a>.";
  } else {
    tail += "<b>Stay dark while carried</b> is off in "
            "<a href='/config#screen'>Settings</a>, so every lift lights the glass and "
            "every set-down can start a turn or a network retry, as on a desk.";
  }
  tail += " For a day on the move, tap <b>WiFi status</b> in the menu twice to "
          "switch the radio off.";
  faqEnd();
  faq("", "What does the battery mark mean?");
  tail += "Below 20% a small battery appears beside the Wi-Fi mark at the "
          "top of the standby face, and a running timer reads <b>Battery "
          "low</b>. The menu's <b>Battery</b> entry leads with the time left "
          "once the cube has an estimate. Near empty, the cube saves and ends "
          "the session itself, and will not start another until it is "
          "charging. The browser says the same: a coral battery under the "
          "live timer, a note at the top of <b>Today</b>, and a red one when "
          "the cell is nearly flat or the battery has closed a session.";
  faqEnd();
  faq("", "How does the cube know how long the battery will last?");
  tail += "It watches the charge fall, a minute at a time, and compares like "
          "with like, so picking the cube up does not look like the battery "
          "emptying. A first figure comes after about ten minutes. Before "
          "that it uses how fast it drained on the same screen setting "
          "before, which it remembers through restarts and sleep. The "
          "<b>Battery</b> card on <a href='/status#battery'>Device</a> says "
          "which of the two it is quoting, and how long your last full charge "
          "lasted.";
  faqEnd();
  faq("", "What happens to a timer if the cube restarts?");
  tail += "It is saved as stopped early at its last note. The cube notes a running "
          "timer once a minute, so at most a minute goes missing.";
  faqEnd();
  tail += "</section>";

  // ------------------------------------------------------------ network
  tail += "<section class='faq-group'><h3>Wi-Fi and time</h3>";
  faq("", "What is the cube's address?");
  tail += "<b>";
  tail += hostname_;
  tail += ".local</b>. Its setup network is <b>";
  tail += htmlEscape(setupSsid_);
  tail += "</b>. With two cubes on one network, reach the second by the IP on "
          "<a href='/status'>Device</a>.";
  faqEnd();
  faq("", "What does the mark at the top of the clock mean?");
  tail += "A dot means the cube is on the network. An open ring with a stroke "
          "through it means it is not.";
  faqEnd();
  faq("", "What happens when Wi-Fi drops?");
  tail += "The setup network comes up for ten minutes so a phone can fix things. "
          "Then the radio rests and the cube retries every fifteen minutes, and "
          "at once when it is moved and set down - after a journey, once it "
          "has rested a minute. Tap <b>WiFi status</b> in the menu "
          "to try now. While a phone or laptop is on the setup network the "
          "cube stops trying its saved networks, so the setup network keeps "
          "still for it, and starts again when it leaves.";
  faqEnd();
  faq("", "Can I save more than one network?");
  tail += "Up to four, on <a href='/status#wifi'>Device</a>. Each attempt tries "
          "them in turn, for up to fifteen seconds each and less when one is not "
          "there, starting with the one the cube joined last. A new network is "
          "joined before it is saved, so a wrong password keeps the old one.";
  faqEnd();
  // A51: the glass says this, so Help says what it means and what to do.
  faq("elsewhere", "The cube says \u201cNo known network here\u201d");
  tail += "None of its saved networks answered, so it has put up its own setup "
          "network, <b>";
  tail += htmlEscape(setupSsid_);
  tail += "</b>, for ten minutes. To add the network where it is now, join that "
          "network from a phone with the password under <b>WiFi password</b> "
          "in the cube's menu, open <b>http://192.168.4.1/</b>, sign in with "
          "the PIN, and save the new network on <a href='/status#wifi'>Device</a>. "
          "Opening that page also gives the cube your phone's clock. Leave it "
          "alone and the cube carries on offline, trying again every fifteen "
          "minutes and whenever it is moved.";
  faqEnd();
  faq("setup-network", "My phone can't see the setup network");
  tail += "Tap <b>WiFi status</b> in the cube's menu three times, quickly. The "
          "setup network, <b>";
  tail += htmlEscape(setupSsid_);
  tail += "</b>, comes up by itself and the cube stops trying its saved "
          "networks, which otherwise take the radio away from it every half "
          "minute. The standby face reads <b>Setup network on</b>. It works "
          "from offline mode too, and from a cube that is on a network. It "
          "stays ten minutes, longer while a phone is joined, and one tap on "
          "WiFi status ends it. The phone must be able to use 2.4 GHz.";
  faqEnd();
  faq("refused", "WiFi status says \u201cPassword or signal\u201d");
  tail += "The network answered but never finished checking the password. A "
          "wrong password is the usual reason, but a weak signal ends the same "
          "way, so try the cube nearer the router before you type the password "
          "again. <b>Password refused</b> is the network saying no outright: "
          "the password is wrong, or the network wants a username.";
  faqEnd();
  faq("restart", "How do I restart the cube?");
  tail += "Two quick taps on <b>About</b> in the menu, or <b>Restart</b> on "
          "<a href='/status'>Device</a>, or the board's RESET button. A running "
          "timer is saved first. One tap on About shows a code for the "
          "installer site's help instead.";
  faqEnd();
  faq("", "How do I switch the radio off?");
  tail += "Tap <b>WiFi status</b> in the cube's menu twice. One tap brings it "
          "back. Timers and history carry on; this app is unreachable meanwhile.";
  faqEnd();
  faq("campus", "Will it join campus or office Wi-Fi?");
  tail += "Not networks that ask for a username and password, such as eduroam. "
          "Look for your IT service's device or IoT registration, register this "
          "MAC address, <b>";
  tail += macText_;
  tail += "</b>, and use that network. It must be 2.4 GHz.";
  faqEnd();
  // Client isolation: the router lets every device reach the internet and none
  // reach each other. Nothing on the cube can tell this from the inside, so it
  // is a fixed answer rather than a detector; the two remedies are the ones
  // that work without asking IT to change the network itself.
  faq("isolation", "The cube is online but my laptop can't reach it");
  tail += "Many office and university networks keep their devices from talking to "
          "each other, so the cube joins and gets an address that nothing else "
          "can open. The cube's menu points here, under <b>WiFi status</b>, because "
          "it cannot tell this from the inside. Either save a phone hotspot as a "
          "network on <a "
          "href='/status#wifi'>Device</a>, in place of that network if it is "
          "saved, and join your laptop to the same hotspot; or ask IT for their "
          "device network, where devices can usually reach each other.";
  faqEnd();
  faq("clock", "How does it know the time without Wi-Fi?");
  tail += "Opening any page of this app gives it your device's clock until a time "
          "server answers - on your network, or on the cube's own setup network "
          "after a flat battery, where the sign-in page is enough. A clock a time "
          "server has set is never moved by a browser. The time zone comes from "
          "your browser at setup and is kept offline; change it under "
          "Appearance in <a href='/config#appearance'>Settings</a>.";
  faqEnd();
  // The clock format, date order and week start (A39, A40). The standby and
  // battery pictures above already draw the owner's own choice; this says
  // where it is changed and what else it reaches.
  faq("clock", "Can it show a 12-hour clock, or the month first?");
  tail += "Yes. <a href='/config#appearance'>Settings</a>, under Appearance, has the clock "
          "(24-hour or 12-hour), the date order (28 Dec or Dec 28) and the day "
          "a week starts. The cube, these pages and the CSV's local times all "
          "follow them; on the glass, am or pm sits small beside the digits. "
          "Week start sets the weekly chart, This week on the dashboard and the "
          "week column of the daily summary.";
  faqEnd();
  // Appearance by the time of day and dimmer at night (1.9, E2 and E3). The
  // hours quoted are the owner's own, so the answer is what the cube will do.
  {
    const DeviceConfig& hc = config_->data();
    const uint8_t hfmt = timeLocaleOf(hc.ext).clockFormat;
    char from[12];
    char until[12];
    faq("clock", "Can it change between light and dark by itself?");
    formatClock(hc.ext.lightFromMinute / 60, hc.ext.lightFromMinute % 60, hfmt,
                from, sizeof(from));
    formatClock(hc.ext.darkFromMinute / 60, hc.ext.darkFromMinute % 60, hfmt,
                until, sizeof(until));
    tail += "Yes. Under Appearance in <a href='/config#appearance'>Settings</a>, "
            "choose <b>Follow the time</b>: light from ";
    tail += from;
    tail += " and dark from ";
    tail += until;
    tail += ", or the hours you set. The glass changes with a brief dip and "
            "these pages follow it. Until the cube knows the time it stays "
            "dark. The menu's Appearance entry reads <i>By time</i>.";
    faqEnd();
    faq("clock", "Can it be dimmer at night?");
    formatClock(hc.ext.nightStartMinute / 60, hc.ext.nightStartMinute % 60, hfmt,
                from, sizeof(from));
    formatClock(hc.ext.nightEndMinute / 60, hc.ext.nightEndMinute % 60, hfmt,
                until, sizeof(until));
    tail += "Yes. <b>Dimmer at night</b>, under Screen and battery in <a "
            "href='/config#screen'>Settings</a>, scales every brightness to a "
            "quarter, half or three quarters from ";
    tail += from;
    tail += " to ";
    tail += until;
    tail += ", and a finished Pomodoro flashes more softly. The cube has no "
            "light sensor, so it follows the clock; without the time it does "
            "nothing.";
    tail += hc.ext.nightBrightnessEnabled ? " It is on." : " It is off.";
    faqEnd();
  }
  faq("", "Can other things react to the cube?");
  tail += "Yes. A webhook hears each change of phase, and a control token lets a "
          "shortcut start, pause, resume or end. Both are on <a "
          "href='/status#automation'>Device</a>. The <a href='/focus'>focus "
          "link</a> blocks distractions, and its token also reads your totals "
          "from <b>summary.json</b> - today, this week, each side and your "
          "streak - for a status bar or a Home Assistant sensor.";
  faqEnd();
  // A01: the one remote verb with conditions an owner cannot guess, said where
  // they will look when a shortcut is refused.
  faq("remote-start", "Why won't my shortcut start a timer?");
  tail += "A start from a shortcut does what setting the cube down would, and no "
          "more. It starts the side the cube is resting on, so turn the cube to the "
          "side you want first, or send that side's number. The cube says no while it "
          "is moving or carried, while a timer is already running or paused, while "
          "its menu or a question is on the glass, on a switched-off side, and when "
          "the battery is too low to finish a session. The answer names the reason, "
          "and the side the cube is on. A timer started this way runs at once, with "
          "no three-second wait, and lifting the cube pauses it as usual.";
  faqEnd();
  tail += "</section>";

  // ------------------------------------------------------------ updates
  // F1 and F2 (ConnectivityUpdate.cpp). Nothing on the glass offers an
  // update, so this and the Device fold are where the owner learns it exists.
  tail += "<section class='faq-group'><h3>Updates</h3>";
  faq("update", "How do I update the cube?");
  tail += "From a <a href='";
  tail += POMO_RELEASES_URL;
  tail += "'>release's page</a>, download the file ending <b>-app.bin</b>. Open "
          "<a href='/status#update'>Device</a>, open <b>Firmware update</b>, "
          "choose the file, type the PIN and press <b>Install update</b>. The "
          "glass holds still while the file arrives; then the cube checks the "
          "whole image, restarts into it and the page reloads. Settings, "
          "history, Wi-Fi and sign-ins are kept. It will not start while a "
          "session is open, on battery below ";
  tail += String(UPDATE_MIN_BATTERY_PERCENT);
  tail += "%, or while the last update is still confirming itself. The file "
          "ending <b>-full.bin</b> is for the browser installer, and is refused "
          "here.";
  faqEnd();
  faq("update-back", "The update went back by itself");
  tail += "A new firmware keeps itself only once it has started, read its "
          "settings and reached a network, the home one or the cube's setup "
          "network. If it restarts or stops answering before then, or reaches "
          "no network in five minutes, the cube starts the firmware it had "
          "before and Device says so. Settings and history are as they were. "
          "Download the file again and retry; if it goes back twice, report it "
          "with the diagnostic report. Unplugging the cube in its first minute "
          "after an update sends it back too. One exception: a release that "
          "moves your settings to a new format keeps itself at once, because "
          "the older firmware could not read them.";
  faqEnd();
  faq("update-notice", "How do I know a new release is out?");
  tail += "With <b>Release notice</b> on, under Firmware update on Device, that "
          "page asks GitHub from your browser which release is newest and says "
          "when it is newer than the cube's. The cube itself never asks. Turn it "
          "off and nothing is asked.";
  faqEnd();
  tail += "</section>";

  // ------------------------------------------------------------ problems
  // The diagnostic report and the board check (Device page, boot screen): how
  // an owner gets what the cube knows to the person who can fix it.
  tail += "<section class='faq-group'><h3>Problems</h3>";
  faq("report", "Something is wrong. How do I report it?");
  tail += "Open <a href='/status#diagnostics'>Device</a>, open <b>Diagnostic "
          "report</b> and press <b>Copy report</b>, then paste it into a "
          "<a href='";
  tail += POMO_ISSUES_URL;
  tail += "' target='_blank' rel='noopener'>bug report</a> with what you were "
          "doing. The report lists the firmware, a check of the board, memory, "
          "Wi-Fi, recent restarts and crashes, and the end of the cube's log, "
          "including the log from before the last crash. It leaves out network "
          "names, addresses, the MAC address, the PIN, passwords and activity names.";
  faqEnd();
  faq("board", "The glass says \u201cUnknown board\u201d");
  tail += "Neither the touch controller nor the motion sensor answered, so this is "
          "probably not a Waveshare ESP32-S3-Touch-LCD-1.28, the only board Pomocube "
          "runs on. A similar board without touch, or with a different screen, "
          "will not work. If it is the right board, reconnect it and press RESET; "
          "the installer's <b>Logs &amp; Console</b> shows what it found.";
  faqEnd();
  // Nothing on the glass offers it, and the README's "flash it again" answer
  // costs a computer and a cable, so the one place it lives is named here.
  faq("factory-reset", "How do I start over, or pass the cube on?");
  tail += "Open <a href='/status#factory-reset'>Device</a> and use <b>Factory "
          "reset</b> at the bottom. It erases everything - history, settings, "
          "Wi-Fi networks, the PIN and every sign-in - and keeps only the "
          "firmware, then restarts into first-time setup. It asks twice, and "
          "will not start while a session is open. <a href='/history#export'>Export "
          "your history</a> first if you want to keep it.";
  faqEnd();
  tail += "</section></div>";

  // ------------------------------------------------------------ life support
  tail += "<h2 id='life-support'>Reminders</h2><p class='muted'>Reminders over "
          "a running timer are a pulse of colour for ";
  tail += String(c.lifeSupportShowSeconds);
  tail += " seconds, then the timer again. They never pause or end it and are not "
          "recorded. A touch clears one early. Switch them on in <a "
          "href='/config#reminders'>Settings</a>.</p>";
  tail += helpLifeSupport();
  {
    // The two settings beside the shared display time, said where an owner
    // reading about reminders will look for them.
    tail += "<p class='muted'>The screen break stands for its own ";
    tail += String(c.ext.screenBreakShowSeconds);
    tail += " seconds; 20 suits the 20-20-20 rule, looking about six metres "
            "away for twenty seconds. The three are staggered so two never "
            "arrive together.</p>";
    // In the owner's clock format (B7); the form's own fields stay 24-hour.
    const uint8_t fmt = timeLocaleOf(c.ext).clockFormat;
    char from[12];
    char until[12];
    formatClock(c.ext.workdayStartMinute / 60, c.ext.workdayStartMinute % 60,
                fmt, from, sizeof(from));
    formatClock(c.ext.workdayEndMinute / 60, c.ext.workdayEndMinute % 60, fmt,
                until, sizeof(until));
    tail += "<p class='muted'><b>Outside sessions";
    tail += onOff(c.ext.remindOutsideSessions);
    tail += ".</b> When on, the same reminders come on the standby clock between ";
    tail += from;
    tail += " and ";
    tail += until;
    tail += ", counting the wall clock instead of tracked work - even with the "
            "glass dimmed or dark, which they light for their display time, and "
            "the cube stays out of deep sleep in those hours so they keep coming. "
            "A session started meanwhile starts their count again.</p>";
  }

  // --------------------------------------------------------------- focus link
  // Nothing on the cube advertises it, so Help names it - and sends the owner
  // to the one page that sets it up rather than explaining it twice. The
  // heading wears the lock's mark, the one the add-on shows in the toolbar.
  tail += "<h2 id='focus'>" LOCK_MARK_SVG "Focus link</h2><p class='muted'>While a work timer runs, your "
          "computer can block distracting sites and your iPhone can turn on a "
          "Focus. <a href='/focus'>Set up the focus link</a> has a guide for each, "
          "and for a one-tap NFC tag.</p><p class='muted'>The browser lock, for "
          "Chrome, Edge or Firefox, holds one shared list of sites, or a list of "
          "its own for any side: it follows the side the cube reports. On a break "
          "every site opens, and its badge counts the break down in the break "
          "colour.</p>";

  // ------------------------------------------------------------------ the app
  // Settings teaches itself through named choices, so this names them and
  // where the numbers went.
  const uint8_t helpPower = matchPowerPreset(powerSettingsOf(c));
  const uint8_t helpDesk = matchDeskPreset(deskSettingsOf(c));
  const uint8_t helpCadence = matchReminderCadenceOf(c);
  // The tab bar's own marks, so the legend matches what the owner will tap.
  tail += "<h2 id='this-app'>This app</h2><ul class='help-tabs'><li><i aria-hidden='true'>";
  tail += NAV_TODAY;
  tail += "</i><b>Today</b><span>the live timer with Pause, "
          "Resume and End session, today's focus, your targets and, once a "
          "week, last week's review</span></li><li><i aria-hidden='true'>";
  tail += NAV_CHART;
  tail += "</i><b>History</b><span>past sessions, charts, the year, "
          "patterns, and JSON or CSV export</span></li><li><i aria-hidden='true'>";
  tail += NAV_SIDES;
  tail += "</i><b>Sides</b><span>names, colours, durations, "
          "targets, rest days and calibration</span></li><li><i aria-hidden='true'>";
  tail += NAV_DEVICE;
  tail += "</i><b>Device</b><span>Wi-Fi, sensors, power, time, "
          "the PIN, automation, firmware updates, a backup of your settings "
          "and factory reset</span></li><li><i aria-hidden='true'>";
  tail += NAV_GEAR;
  tail += "</i><b>Settings</b><span>appearance, screen and battery, timers, "
          "pauses and reminders</span></li><li><i aria-hidden='true'>";
  tail += NAV_HELP;
  tail += "</i><b>Help</b><span>this page</span></li></ul>";
  tail += "<p class='muted'>Settings is five folded groups, each saying how it "
          "is set before you open it. Three things are named choices rather than "
          "numbers - <b>Brightness and dimming</b> (";
  tail += helpPower == PRESET_CUSTOM ? "Custom" : POWER_PRESETS[helpPower].name;
  tail += "), <b>How the cube reads the desk</b> (";
  tail += helpDesk == PRESET_CUSTOM ? "Custom" : DESK_PRESETS[helpDesk].name;
  tail += ") and how often the reminders arrive (";
  tail += helpCadence == PRESET_CUSTOM ? "Custom"
                                       : REMINDER_CADENCES[helpCadence].name;
  tail += "). Every exact value is under <b>Advanced</b>; changing one makes the "
          "choice read Custom.</p>";
  // D1, D2 and D3: three things the web app does that nothing on the glass
  // points to.
  tail += "<p class='muted'><b>Pause</b>, <b>Resume</b> and <b>End session</b> on "
          "Today do what the cube's own controls do, by the same rules, and the "
          "page shows the cube's answer - why it could not, too - rather than "
          "assuming. <b>Download settings</b> on Device keeps your sides, targets, "
          "reminders and the rest in one file, never the PIN, passwords or "
          "tokens; <b>Restore settings</b> checks every value before it changes "
          "anything. To keep this app on a phone's home screen, use Safari's "
          "<b>Share</b>, then <b>Add to Home Screen</b>, or Chrome's menu on "
          "Android.</p>";
  // D4. Narrows the page as the owner types. The units are the cards and the
  // answers - a gesture, a screen, a reminder, the cube, a question - and a
  // heading stays only while something under it still matches; a section with
  // no cards (Focus link, This app) is matched as a whole. Every word typed
  // must appear, in any order, so "battery low" finds the answer that says
  // both. A question that matches in its answer is opened to show it, and
  // closed again when the search is cleared. Nothing is fetched: it reads the
  // page it is on.
  tail += "<script>(function(){var box=document.querySelector('.help-search'),"
          "q=document.getElementById('help-q'),out=document.getElementById('help-count');"
          "if(!box||!q)return;box.hidden=false;"
          "var UNITS='article.gesture,article.screen,details.faq,section.reminder-card,section.cube-card';"
          "var main=document.querySelector('main'),groups=[],g=null;"
          "Array.prototype.forEach.call(main.children,function(n){"
          "if(n.tagName==='H2'){g={els:[n],units:[]};groups.push(g);}else if(g){g.els.push(n);}});"
          "groups.forEach(function(gr){gr.els.forEach(function(n){"
          "if(n.matches(UNITS))gr.units.push(n);"
          "Array.prototype.push.apply(gr.units,n.querySelectorAll(UNITS));});});"
          "var faqGroups=main.querySelectorAll('.faq-group');"
          "function norm(t){return (t||'').toLowerCase().replace(/\\s+/g,' ');}"
          "function has(n,words){var t=norm(n.textContent);"
          "return words.every(function(w){return t.indexOf(w)>=0;});}"
          "function show(n,on){n.classList.toggle('help-off',!on);}"
          "function run(){var words=norm(q.value).trim().split(' ').filter(Boolean),found=0;"
          "groups.forEach(function(gr){var any=false;"
          "if(!words.length){gr.els.concat(gr.units).forEach(function(n){show(n,true);});"
          "gr.units.forEach(function(u){if(u.dataset.opened){u.open=false;delete u.dataset.opened;}});return;}"
          "if(gr.units.length){gr.units.forEach(function(u){var hit=has(u,words);show(u,hit);"
          "if(hit){any=true;found++;if(u.tagName==='DETAILS'&&!u.open){u.open=true;u.dataset.opened='1';}}});}"
          "else{any=gr.els.some(function(n){return has(n,words);});if(any)found++;}"
          "gr.els.forEach(function(n){if(gr.units.indexOf(n)<0)show(n,any);});});"
          "Array.prototype.forEach.call(faqGroups,function(f){"
          "show(f,!words.length||!!f.querySelector('details.faq:not(.help-off)'));});"
          "out.textContent=!words.length?'':found?(found+(found===1?' match':' matches')):"
          "'Nothing matches. Try another word, or use the links below.';}"
          "q.addEventListener('input',run);"
          "q.addEventListener('keydown',function(e){if(e.key==='Escape'){q.value='';run();}});"
          "})();</script>";
  tail += "</main>";
  sendSplitPage(200, "Help", opening, body, tail);
}
