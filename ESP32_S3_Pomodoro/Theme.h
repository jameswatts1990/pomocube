#pragma once

#include <stdint.h>

// One-way, and it stays that way: CoreLogic.h includes nothing of the project's
// and knows nothing of the palette, while this file needs its colour arithmetic
// and the kinds of reminder a colour is chosen for. The dependency is here
// rather than at each caller so a surface asking for "the hydration ground"
// gets one answer.
#include "CoreLogic.h"

// ---------------------------------------------------------------------------
// The shared design system, as RGB565
// ---------------------------------------------------------------------------
// These are the same tokens the browser installer (web/flash/index.html) and
// the on-device site (Connectivity::page) declare as CSS custom properties,
// converted once here so one palette drives all three surfaces. Conversion is
// ((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3); CoreLogic.h carries the same
// arithmetic as hex24ToRgb565() for values that arrive from the web form.
//
// RGB565 cannot represent every 24-bit value exactly, so each constant is the
// nearest encodable colour rather than the CSS value itself. That is invisible
// at these chroma levels and is why the hex comment is kept beside each entry:
// it names the intent, the constant is what the panel receives.

constexpr uint16_t T_PAPER = 0xF79D;      // #f3f1eb  warm page ground
constexpr uint16_t T_SURFACE = 0xFFDE;    // #fbfaf6  raised card on paper
constexpr uint16_t T_INK = 0x10C2;        // #141916  near-black, faintly green
// Darkened from #6f756f, which measured 3.86:1 on paper and 4.37:1 on the
// lilac metric card - both short of the 4.5:1 normal-text floor, on the one
// colour the product uses for every footnote, unit and caption. #525952 is
// exactly encodable in RGB565 and clears 4.5:1 on paper, on all four accent
// fills and on the #f0efe9 inset, so the same token stays right on the glass
// and in the browser.
constexpr uint16_t T_MUTED = 0x52CA;      // #525952  secondary text on paper
constexpr uint16_t T_MUTED_INK = 0xADB5;  // #aeb6af  secondary text on ink
constexpr uint16_t T_HAIRLINE = 0xDEFB;   // #dedfd8  1 px borders on paper
constexpr uint16_t T_TRACK = 0xE73B;      // #e4e5df  unfilled progress track
constexpr uint16_t T_TRACK_INK = 0x2985;  // #2b322d  the same track on ink
constexpr uint16_t T_LABEL = 0x4AAA;      // #4f5650  form-label ink

constexpr uint16_t T_LIME = 0xDFEE;   // #dfff72
constexpr uint16_t T_LILAC = 0xDE9F;  // #d8d0ff
constexpr uint16_t T_CORAL = 0xFC0D;  // #ff826d
constexpr uint16_t T_MINT = 0xCF7C;   // #c9efe1
// Side 1's default (A8). Mint was both side 1 and the break, so on a default
// cube the break segment and side 1 were one colour and only the hatch told
// them apart. Apricot is the fifth light value: ΔE 40 or more from each of
// the other four and from the break, exactly encodable, and 12:1 under ink.
constexpr uint16_t T_APRICOT = 0xFE72;  // #ffce94

constexpr uint16_t T_DANGER_FILL = 0xFF1B;  // #ffe3df
constexpr uint16_t T_DANGER_INK = 0x8943;   // #8d281e

// Two more values the dark appearance needs, and only it. Both are exactly
// encodable in RGB565, so the panel and the browser receive the same colour
// rather than the nearest one either way.
constexpr uint16_t T_INK_SURFACE = 0x2144;  // #212821  raised card on ink
// A refusal has to be readable on the ground it is refused on. #8d281e is the
// danger register's TEXT-ON-FILL value and measures 1.3:1 against ink, so the
// dark appearance sets a refusal in the light end of the same register - 8.9:1
// on ink - rather than reusing coral, which is a side accent and would say
// "activity" on the one line that means "that did not work".
constexpr uint16_t T_DANGER_INK_LIGHT = 0xFCF1;  // #ff9e8c  refusal, on ink

// ---------------------------------------------------------------------------
// How the palette is allowed to be used
// ---------------------------------------------------------------------------
// The four accents are FILLS on the website - a card background, an accent bar,
// a chip - and never text on paper. Their luminance sits within a few percent
// of #f3f1eb, so lime or mint text on the paper ground is close to invisible on
// the panel, and no amount of weight rescues it. The rule that keeps the two
// surfaces consistent and the device readable:
//
//   paper screens - an accent may fill a pill, a chip or the ring; text stays
//                   T_INK or T_MUTED
//   ink screens   - an accent may also carry text, because it is now the light
//                   value against a dark ground
//
// Ground assignment follows the website's structure rather than inverting it
// wholesale. The site is a paper page carrying one ink "hero card" for the
// number that matters most; the cube is a paper device whose running timer is
// that hero card.

constexpr uint16_t T_GROUND_FOCUS = T_INK;   // running timer, completion

constexpr uint16_t T_TEXT_ON_INK = T_PAPER;
constexpr uint16_t T_MUTED_ON_INK = T_MUTED_INK;

// ---------------------------------------------------------------------------
// Light and dark
// ---------------------------------------------------------------------------
// The owner picks one of two appearances (DeviceConfig::ext.appearanceMode, and the
// toggle beside it in the browser). The choice moves the CALM ground only: the
// focused screens - the running timer, a paused timer, the completion face -
// are already ink and are left exactly as they are. Dark is therefore not an
// inversion of the product but the rest of the cube arriving at the ground the
// timer has always used, which is why the one screen an owner looks at most is
// the one screen the setting cannot change.
//
// It is also what makes it cheap. Every style that needs to know whether it is
// drawing on ink already asks that of the painted ground rather than of the
// state it is in, so a calm ground of T_INK hands the pills, the ring track and
// the pill borders their ink treatment with nothing further to say.
//
// Only the roles that actually flip are here. T_TEXT_ON_INK, T_MUTED_ON_INK,
// the four accents and the whole danger PILL are the same either way - an
// accent or a danger fill is a light value carrying ink text on both grounds,
// which is the rule §3 of DESIGN.md already states.
struct ThemePalette {
  uint16_t groundCalm;  // standby, menu, boot, selection, calibration
  uint16_t surface;     // the hairline pill's fill on that ground
  uint16_t text;        // primary text on that ground
  uint16_t muted;       // captions, units, footnotes
  uint16_t hairline;    // 1 px rims, unfilled step dots
  uint16_t label;       // the menu's detail line
  uint16_t dangerText;  // a refusal set as text rather than as a pill
  uint16_t brandDisc;   // the mark's disc, which must not sink into the ground
};

inline constexpr ThemePalette T_PALETTE_LIGHT = {
    T_PAPER, T_SURFACE, T_INK, T_MUTED, T_HAIRLINE, T_LABEL, T_DANGER_INK,
    T_INK};

// The muted value doubles as the label ink here. On paper the two differ by one
// step of green (#4f5650 against #525952) and the distinction is invisible at
// any size the cube draws; inventing a second near-identical light grey would
// add a token to every surface for nothing.
inline constexpr ThemePalette T_PALETTE_DARK = {
    T_INK,       T_INK_SURFACE, T_PAPER,             T_MUTED_INK,
    T_TRACK_INK, T_MUTED_INK,   T_DANGER_INK_LIGHT,  T_TRACK_INK};

// Held in a function-local static rather than a file-scope variable so the
// palette stays header-only: this file is included by the sketch and by the
// host tests, and neither should need a Theme.cpp to link against.
inline bool& themeDarkFlag() {
  static bool dark = false;
  return dark;
}
inline void setThemeDark(bool dark) { themeDarkFlag() = dark; }
inline bool themeIsDark() { return themeDarkFlag(); }
inline const ThemePalette& theme() {
  return themeIsDark() ? T_PALETTE_DARK : T_PALETTE_LIGHT;
}

// Break is the site's "recovery" register, which it paints mint.
constexpr uint16_t T_ACCENT_BREAK = T_MINT;

// The default activity colours, matching .activity-card.side-N on the web so a
// side is the same colour on the cube and in the browser.
constexpr uint16_t T_SIDE_DEFAULTS[4] = {T_APRICOT, T_LILAC, T_CORAL, T_LIME};
static_assert(T_SIDE_DEFAULTS[0] != T_ACCENT_BREAK &&
                  T_SIDE_DEFAULTS[1] != T_ACCENT_BREAK &&
                  T_SIDE_DEFAULTS[2] != T_ACCENT_BREAK &&
                  T_SIDE_DEFAULTS[3] != T_ACCENT_BREAK,
              "no side ships the break's colour (A8)");

// The shipped accents already clear the floor ConfigStore::validate() holds
// every side colour to (A4), so no owner on the defaults sees one repainted.
static_assert(readableAccentRgb565(T_APRICOT, T_INK, T_PAPER) == T_APRICOT &&
                  readableAccentRgb565(T_MINT, T_INK, T_PAPER) == T_MINT &&
                  readableAccentRgb565(T_LILAC, T_INK, T_PAPER) == T_LILAC &&
                  readableAccentRgb565(T_CORAL, T_INK, T_PAPER) == T_CORAL &&
                  readableAccentRgb565(T_LIME, T_INK, T_PAPER) == T_LIME,
              "a shipped side colour must already read on ink");

// ---------------------------------------------------------------------------
// The life-support register
// ---------------------------------------------------------------------------
// Four deep, saturated GROUNDS, and the only part of the palette that is one.
// The four accents above are light values that fill a pill or a ring; these
// fill the whole glass, at the top of a pulse, carrying the icon and name in
// paper - so they are chosen the other way round from an accent. Each one is
// dark enough that paper text on it clears 4.5:1 (DESIGN.md 1) and light enough
// that the step from ink reads as a flash from across the desk, which puts all
// four within a few percent of the same luminance.
//
// Exactly encodable in RGB565, so the browser's swatch and the panel's ground
// are the same colour rather than the nearest one either way, and never moved
// by the appearance setting: this face is ink by structure, like the running
// timer, so there is no light version of it to define.
constexpr uint16_t T_LIFE_STRETCH = 0xB220;    // #b54500  burnt orange
constexpr uint16_t T_LIFE_HYDRATION = 0x02BF;  // #0055ff  water blue
constexpr uint16_t T_LIFE_SCREEN = 0x03C8;     // #007942  jade
// What the manual reminder starts on, and the only one of the four an owner can
// change. A deep violet because it is the one hue the register does not already
// use and the one the four accents do not either, so a reminder left on the
// default is not mistaken for a side.
constexpr uint16_t T_LIFE_MANUAL_DEFAULT = 0x901F;  // #9400ff  violet

// A reminder's ground. The manual one's arrives from the configuration, already
// darkened into legibility by readableGroundRgb565() on the way into storage;
// the other three are the constants above. Asked here rather than at the two
// call sites so the glass and the browser cannot disagree about which colour a
// reminder is.
constexpr uint16_t lifeSupportColour(LifeSupportKind kind,
                                     uint16_t manualColour) {
  return kind == LifeSupportKind::Stretch     ? T_LIFE_STRETCH
         : kind == LifeSupportKind::Hydration ? T_LIFE_HYDRATION
         : kind == LifeSupportKind::Screen    ? T_LIFE_SCREEN
                                              : manualColour;
}

// The three shipped grounds must not need darkening: readableGroundRgb565()
// exists for a colour the owner picked, and a constant of ours that tripped it
// would be shipping a colour the product then quietly repaints.
static_assert(readableGroundRgb565(T_LIFE_STRETCH, T_INK, T_PAPER) ==
                      T_LIFE_STRETCH &&
                  readableGroundRgb565(T_LIFE_HYDRATION, T_INK, T_PAPER) ==
                      T_LIFE_HYDRATION &&
                  readableGroundRgb565(T_LIFE_SCREEN, T_INK, T_PAPER) ==
                      T_LIFE_SCREEN &&
                  readableGroundRgb565(T_LIFE_MANUAL_DEFAULT, T_INK, T_PAPER) ==
                      T_LIFE_MANUAL_DEFAULT,
              "a shipped life-support ground must already carry paper text");

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------
// The panel is a 240x240 square of which only the inscribed circle is visible,
// so every bound below is a radius, not an edge. Screens that draw the progress
// ring must keep their content inside it, not merely inside the glass.

constexpr int16_t T_CENTRE = 120;
constexpr int16_t T_RING_OUTER = 116;
constexpr int16_t T_RING_INNER = 106;  // 10 px, echoing the site's 9 px bar
constexpr int16_t T_SAFE_R_PLAIN = 112;  // 4 px inside the glass edge
constexpr int16_t T_SAFE_R_RING = 100;   // 6 px inside the ring
// The standby face's day ring: a 4 px band in the margin between
// T_SAFE_R_PLAIN and the glass edge, where the 1 px hairline used to sit. Kept
// out there so the calm face keeps T_SAFE_R_PLAIN for its text - a ring any
// deeper would cost it T_SAFE_R_RING, and the date and the day's figure their
// widths (DESIGN.md 19). Inner edge 2 px clear of the text budget, outer edge
// 2 px inside the glass.
constexpr int16_t T_DAY_RIM_OUTER = 118;
constexpr int16_t T_DAY_RIM_INNER = 114;
static_assert(T_DAY_RIM_INNER > T_SAFE_R_PLAIN + 1 && T_DAY_RIM_OUTER < 120,
              "the day ring sits between the text budget and the glass edge");

// The menu's codes (renderMenuCode()): About's for the help page and Device
// PIN's for the web app, both encoded at version 3. A version 3 code is
// 29 modules; at 5 px each it is 145 px, about 20 mm on this glass. It was
// 4 px, about 16 mm, in a paper square on the calm ground, and an iPhone would
// not take it: a code that small has to be read from closer than the main
// camera focuses, and the hand-over to the macro lens is where it gave up.
//
// There is no room for a paper square round a 145 px code and a caption under
// it inside the circle, so the whole glass turns paper instead and is the
// quiet zone. The code is set high enough to leave the caption a wide row;
// its own corners stay inside the text budget, and where those corners come
// nearest the rim the glass still runs on at least T_QR_QUIET_MIN_MODULES
// modules of paper, horizontally and vertically, before it ends.
constexpr uint8_t T_QR_VERSION = 3;
constexpr int16_t T_QR_MODULES = 17 + 4 * T_QR_VERSION;
constexpr int16_t T_QR_MODULE_PX = 5;
constexpr int16_t T_QR_SIZE = T_QR_MODULES * T_QR_MODULE_PX;
constexpr int16_t T_QR_LEFT = T_CENTRE - T_QR_SIZE / 2;
constexpr int16_t T_QR_TOP = 35;
constexpr int16_t T_QR_CAPTION_Y = T_QR_TOP + T_QR_SIZE + 10;
constexpr int16_t T_QR_QUIET_MIN_MODULES = 2;
static_assert((T_CENTRE - T_QR_LEFT) * (T_CENTRE - T_QR_LEFT) +
                      (T_CENTRE - T_QR_TOP) * (T_CENTRE - T_QR_TOP) <=
                  T_SAFE_R_PLAIN * T_SAFE_R_PLAIN,
              "the code's top corners must stay inside the glass");
static_assert((T_QR_LEFT + T_QR_SIZE - T_CENTRE) *
                          (T_QR_LEFT + T_QR_SIZE - T_CENTRE) +
                      (T_QR_TOP + T_QR_SIZE - T_CENTRE) *
                          (T_QR_TOP + T_QR_SIZE - T_CENTRE) <=
                  T_SAFE_R_PLAIN * T_SAFE_R_PLAIN,
              "the code's bottom corners must stay inside the glass");
// The top corners are the nearer pair to the rim (the code sits high).
static_assert((T_CENTRE - T_QR_LEFT + T_QR_QUIET_MIN_MODULES * T_QR_MODULE_PX) *
                          (T_CENTRE - T_QR_LEFT +
                           T_QR_QUIET_MIN_MODULES * T_QR_MODULE_PX) +
                      (T_CENTRE - T_QR_TOP) * (T_CENTRE - T_QR_TOP) <=
                  120 * 120,
              "the paper must run on beside the code's top corners");
static_assert((T_CENTRE - T_QR_LEFT) * (T_CENTRE - T_QR_LEFT) +
                      (T_CENTRE - T_QR_TOP +
                       T_QR_QUIET_MIN_MODULES * T_QR_MODULE_PX) *
                          (T_CENTRE - T_QR_TOP +
                           T_QR_QUIET_MIN_MODULES * T_QR_MODULE_PX) <=
                  120 * 120,
              "the paper must run on above the code's top corners");

// The four views' dots (drawViewDots()), and the Marks views (renderMarks()).
//
// The dots sit at the foot of every view. On a timer that is inside the ring,
// below the face's elapsed line; standby has no ring, and its own foot holds
// the storage mark at 212, so its dots sit lower, nearer the rim. Swiping never
// moves them: a timer's four views share one row and standby's four another.
constexpr int16_t T_VIEW_DOT_R = 2;          // the views not showing
constexpr int16_t T_VIEW_DOT_R_CURRENT = 3;  // the one showing, and a lit one
constexpr int16_t T_VIEW_DOT_GAP = 10;       // centre to centre
constexpr int16_t T_VIEW_DOTS_Y_RING = 212;
// 224 rather than 226 (1.2.1): at 226 the larger dots came within 5 px of the
// day rim's inner edge at 234 and read as resting on it; 224 gives them 7.
// The storage mark above shrank to make the room - see T_STORAGE_MARK_Y.
constexpr int16_t T_VIEW_DOTS_Y_PLAIN = 224;
// The rim grabbers (DESIGN.md 21c): a short bar in each rim band of a timer that
// can be pulled, as the Watch marks an edge that pulls. The bottom one sits
// above the view dots rather than below them - below, the ring leaves 4 px -
// and the top one mirrors it about the centre, so the pair reads as one rule
// rather than two placements.
constexpr int16_t T_GRABBER_W = 28;
constexpr int16_t T_GRABBER_H = 4;
constexpr int16_t T_GRABBER_BOTTOM_Y = 198;
constexpr int16_t T_GRABBER_TOP_Y = 2 * T_CENTRE - T_GRABBER_BOTTOM_Y - T_GRABBER_H;
static_assert(T_GRABBER_BOTTOM_Y + T_GRABBER_H + 6 <=
                  T_VIEW_DOTS_Y_RING - T_VIEW_DOT_R_CURRENT,
              "the bottom grabber keeps clear of the view dots");
static_assert(T_GRABBER_TOP_Y >= T_CENTRE - T_RING_INNER + 12,
              "the top grabber keeps the text gap from the ring");
// The outer dots' farthest corners, which must clear the ring on a timer and
// the glass edge on standby.
constexpr int16_t T_VIEW_DOTS_HALF =
    (GLASS_VIEW_COUNT - 1) * T_VIEW_DOT_GAP / 2 + T_VIEW_DOT_R_CURRENT;
static_assert(T_VIEW_DOTS_HALF <=
                  safeHalfWidth(T_VIEW_DOTS_Y_RING + T_VIEW_DOT_R_CURRENT -
                                    T_CENTRE,
                                T_SAFE_R_RING),
              "a timer's view dots stay inside the ring");
static_assert(T_VIEW_DOTS_HALF <=
                  safeHalfWidth(T_VIEW_DOTS_Y_PLAIN + T_VIEW_DOT_R_CURRENT -
                                    T_CENTRE,
                                T_SAFE_R_PLAIN),
              "standby's view dots stay on the glass");

// Standby's storage mark: a triangle centred here, T_STORAGE_MARK_RISE tall.
// It sits between the start button's last row (201) and the view dots, and
// keeps one clear row from each.
constexpr int16_t T_STORAGE_MARK_Y = 211;
constexpr int16_t T_STORAGE_MARK_RISE = 16;
static_assert(T_STORAGE_MARK_Y - T_STORAGE_MARK_RISE / 2 > 174 + 28,
              "the storage mark clears the start button");
static_assert(T_STORAGE_MARK_Y + T_STORAGE_MARK_RISE / 2 <
                  T_VIEW_DOTS_Y_PLAIN - T_VIEW_DOT_R_CURRENT - 1,
              "the storage mark clears standby's view dots");
static_assert(T_VIEW_DOTS_Y_PLAIN + T_VIEW_DOT_R_CURRENT + 6 <
                  T_CENTRE + T_DAY_RIM_INNER,
              "standby's view dots keep clear glass above the day rim");

// The two faces a rim pull brings in carry a grabber on the edge that sends
// them back (DESIGN.md 21c): the end question the top one, at the timer's own
// row, and the clock glance a bottom one. The glance's button row holds the
// timer's chip down to 201 and the face draws no view dots, so its grabber
// takes the dots' row - below the storage mark, above the day rim.
constexpr int16_t T_GRABBER_GLANCE_Y = T_VIEW_DOTS_Y_PLAIN - T_GRABBER_H / 2;
static_assert(T_GRABBER_GLANCE_Y > T_STORAGE_MARK_Y + T_STORAGE_MARK_RISE / 2 + 1,
              "the glance's grabber clears the storage mark");
static_assert(T_GRABBER_GLANCE_Y + T_GRABBER_H + 6 <= T_CENTRE + T_DAY_RIM_INNER,
              "the glance's grabber keeps clear glass above the day rim");

// A Marks view: the art high, its name and one line under it, and the track
// beside it. The art is MARK_ART_PX square with its drawing inside radius 45 of
// 100, so the box's corners are empty ground and only that circle has to clear
// the ring. There is no eyebrow naming the ladder: inside the ring the row above
// the art holds 98 px, and POMODOROS in tracked capitals needs 134.
constexpr int16_t T_MARK_ART_Y = 28;  // top of the box; x centres it
constexpr int16_t T_MARK_ART_CY = T_MARK_ART_Y + 56;
// The track: one dot per entry, newest at the top, in a column right of the
// art. Seven pixels apart, so eight entries span 49 px about the art's centre.
constexpr int16_t T_MARK_TRACK_X = 196;
constexpr int16_t T_MARK_TRACK_GAP = 7;
// The top dot of the longest track clears the ring by its own radius and more.
static_assert((T_MARK_TRACK_X - T_CENTRE) * (T_MARK_TRACK_X - T_CENTRE) +
                      (T_MARK_ART_CY - 7 * T_MARK_TRACK_GAP / 2 -
                       T_VIEW_DOT_R_CURRENT - T_CENTRE) *
                          (T_MARK_ART_CY - 7 * T_MARK_TRACK_GAP / 2 -
                           T_VIEW_DOT_R_CURRENT - T_CENTRE) <=
                  T_SAFE_R_RING * T_SAFE_R_RING,
              "the mark track stays inside the ring");
// And the drawing itself: its circle, 45 of 100 of the box, around the box's
// centre, inside the ring.
static_assert((T_CENTRE - T_MARK_ART_CY) + 51 <= T_SAFE_R_RING,
              "the mark's drawing stays inside the ring");

// The life-support notice (renderLifeSupport()). Rows are the top of the text
// box, as centred() takes them; 25 px is the 18 pt face's cap-to-baseline box.
// One row under the icon where the name fits, two rows with the icon lifted
// 12 px where it does not. The budgets are the chord at the row furthest from
// the centre, so a name that passes them is inside the glass by construction.
constexpr int16_t LIFE_ICON_Y = 88;
constexpr int16_t LIFE_NAME_Y = 152;
constexpr int16_t LIFE_ICON_Y_TWO_ROWS = 76;
constexpr int16_t LIFE_ROW_1_Y = 128;
constexpr int16_t LIFE_ROW_2_Y = 158;
constexpr int16_t LIFE_TITLE_BOX = 25;
constexpr int16_t LIFE_ONE_ROW_BUDGET =
    safeWidthForRows(LIFE_NAME_Y, LIFE_TITLE_BOX, T_SAFE_R_PLAIN);
constexpr int16_t LIFE_TWO_ROW_BUDGET =
    safeWidthForRows(LIFE_ROW_2_Y, LIFE_TITLE_BOX, T_SAFE_R_PLAIN);
static_assert(LIFE_ICON_Y_TWO_ROWS + 32 < LIFE_ROW_1_Y,
              "the lifted icon (32 px below its centre at most) must clear "
              "the first row of a two-row name");
static_assert(LIFE_ROW_1_Y + LIFE_TITLE_BOX < LIFE_ROW_2_Y,
              "the two rows of a wrapped name must not touch");

// The arc an open-ended timer orbits instead of filling. Short enough that it
// can never be mistaken for a ring approaching full, long enough to read as a
// deliberate mark rather than a stray pixel at arm's length.
constexpr float T_ORBIT_PIP_DEGREES = 26.0f;
constexpr int16_t T_PILL_RADIUS = 999;   // clamped to height/2, as border-radius:999px

// The spacing scale (DESIGN.md 1a): the browser's --space-1 to --space-7, in
// panel pixels. The glass is 240 px across rather than a page, so only the
// lower steps fit between a pill's edge and its label or between two rows, but
// they are the same steps, so a gap that looks deliberate in the browser is
// spelled the same way here. Declared ahead of the drawing code that moves onto
// them; a gap that is not one of these is a value someone has to justify.
constexpr int16_t T_SPACE_1 = 4;
constexpr int16_t T_SPACE_2 = 8;
constexpr int16_t T_SPACE_3 = 12;
constexpr int16_t T_SPACE_4 = 16;
constexpr int16_t T_SPACE_5 = 24;
constexpr int16_t T_SPACE_6 = 32;
constexpr int16_t T_SPACE_7 = 48;

// The glass's eyebrow is tracked .14em, which is what the site's .eyebrow was
// on its old 0.72rem face. The site's labels grew to 13 px and came down to
// .08em; this one is still a 9 pt face, so it keeps the wider tracking. GFXfont
// rendering has no tracking control, so it is applied per character.
constexpr int16_t T_EYEBROW_TRACKING = 2;

// The gap between a 12-hour clock's digits and its "am" or "pm". The marker is
// set in the 9 pt bold face on the digits' baseline (DESIGN.md 8), and the pair
// is centred as one group, so this is part of the width check_layout.py
// measures against the chord.
constexpr int16_t T_CLOCK_SUFFIX_GAP = 4;

// ---------------------------------------------------------------------------
// The appearance marks
// ---------------------------------------------------------------------------
// A sun and a moon, the convention every other app uses for this setting, on
// the menu entry that carries it and on the browser's switch. The panel has no
// icon font - the generated faces are latin and digits - so on the glass they
// are geometry, and these are the numbers.
//
// Chosen at the panel's real pixel grid rather than by proportion, because the
// panel does not anti-alias and the arithmetic does not predict what survives
// that. At r=9 the rays close up against the core and the mark reads as a fuzzy
// disc; with four rays instead of eight it reads as a dot with nubs. The
// browser's SVG is scaled to the same shape so the two surfaces show one mark:
// eight rays off a small core, and a crescent bitten out of the upper right.
constexpr int16_t T_MARK_RADIUS = 11;
constexpr int16_t T_MARK_GAP = 6;  // between a mark and the word beside it
constexpr int16_t T_SUN_CORE_R = 4;
constexpr int16_t T_SUN_RAY_INNER = 6;  // rays run from here to T_MARK_RADIUS
constexpr int16_t T_SUN_RAY_THICKNESS = 2;
// The bite that makes the crescent, offset up and to the right of the disc.
constexpr int16_t T_MOON_BITE_OFFSET = 5;
constexpr int16_t T_MOON_BITE_R = 10;

// ---------------------------------------------------------------------------
// The menu ring
// ---------------------------------------------------------------------------
// The menu carries all fourteen entries at once, as segments of the outer band
// with the selected one filled. Its outer edge is T_RING_OUTER, so the menu
// occupies exactly the annulus a running timer's progress ring does: the two
// faces then keep one boundary between "the rim" and "the card", and a screen
// that already stays clear of the ring needs nothing new to avoid. The menu has
// no progress to show, which is what frees the band to be 22 px rather than 10
// and leaves room for an icon inside it.
//
// Here rather than in AppController.cpp because Connectivity's help page draws
// this ring too, and a figure drawn by eye is one that a moved threshold
// silently leaves behind.
//
// Twelve, not the fourteen the list started with. Regenerating the PIN and
// asking for a time sync both left the glass for the browser, which already
// carried them - and the two entries were worth more as width than as
// shortcuts: at twelve, a segment is 30 degrees and 55 px of arc at the icon's
// radius rather than 25.7 and 47.
constexpr uint8_t T_MENU_SEGMENTS = 12;
constexpr int16_t T_MENU_RING_OUTER = T_RING_OUTER;
constexpr int16_t T_MENU_RING_INNER = 94;
constexpr int16_t T_MENU_ICON_R = 105;   // the band's mid-line
constexpr int16_t T_MENU_ICON_BOX = 20;  // every icon is built to fit this box
// How far inward a segment's touch area reaches, past the band it is drawn in.
// The drawn ring and the touched ring are deliberately not the same: each entry
// answers a wedge that runs from T_MENU_RING_OUTER all the way in to here, in
// line with the segment the owner can see, and the middle begins exactly where
// those wedges stop.
//
// So the touched ring is 44 px deep against the drawn ring's 22 - one band
// depth of extra reach, which is the error it has to absorb: a finger aiming at
// a band 3 mm deep can fall 3 mm short of it. An undershoot that used to change
// a setting now selects the entry the finger was aiming at.
//
// This replaced a dead ring in the same place, and is better than one in the
// way that matters: a near miss does the RIGHT thing rather than nothing. The
// dead ring only ever protected against acting by accident, and it did that by
// throwing the tap away. Two errors remain, and the asymmetry between them is
// the whole design:
//
//   short of a segment  -> that segment is selected. Harmless, and usually what
//                          was meant.
//   past the middle     -> the selection changes rather than the press landing.
//                          Also harmless: selecting never acts, and the name in
//                          the middle changes where the owner is already
//                          looking.
//
// Neither of those can change a setting the owner did not choose, and that is
// the error the whole arrangement exists to prevent. To reach the middle from a
// segment now takes a deliberate 3 mm move inwards.
//
// The middle keeps 144 px - 19 mm of a 32 mm panel - so "press the middle" has
// lost nothing by this. What it does cost: the ends of the longest entry names
// are drawn out at r 89, inside the wedges, so a tap on the last few pixels of
// "WiFi password" selects a neighbour rather than pressing. The name is a
// label and not a button, and the middle of it - 136 px of it - still presses.
constexpr int16_t T_MENU_TOUCH_INNER =
    T_MENU_RING_INNER - (T_MENU_RING_OUTER - T_MENU_RING_INNER);

// Text inside the ring is bounded by the band, not by the glass, and this is
// the radius scripts/check_layout.py measures the menu's rows against. Two
// pixels inside T_MENU_RING_INNER: a row that touches the fills reads as
// crowding them, and the exit row is the one that would.
constexpr int16_t T_SAFE_R_MENU = 92;

// The menu's value row: the widest a line may be and how far apart two lines
// sit, in each text size. Larger text's line is narrower because the 12 pt
// second line lands lower, where the ring leaves less. A value that will not
// go whole into the larger pair keeps the standard pair and the 9 pt face, so
// both are named here for scripts/check_layout.py to measure that rule.
constexpr int16_t T_MENU_VALUE_BUDGET = 168;
constexpr int16_t T_MENU_VALUE_LINE = 18;
constexpr int16_t T_MENU_VALUE_BUDGET_LARGER = 158;
constexpr int16_t T_MENU_VALUE_LINE_LARGER = 24;

// The menu's rows, as the tops of their capitals, and the Close pill's top.
// Named here because the help page draws the same screen from them.
//
// The name cannot rise above 92: "WiFi password" needs 174 px, and the ring
// leaves that only from y 90 down. So the text stack has to sit below centre,
// and the space above the name is the one part of the middle with nothing in
// it - which is where Close goes. Under the hint it had 2 px; there was no
// spacing of four rows and a 28 px pill between 92 and the rim that gave it
// more than 5.
//
// Below the name every line box (capital top to descender bottom) is 5 px
// from the next: the name's ends at 112, the value's at 133, the second line's
// at 154. Before, the rows were tuned one at a time and the gaps ran 7, 2, 4
// and 2. A wrapped value keeps its own tighter pitch (T_MENU_VALUE_LINE),
// because its two lines are one value. The rows are fixed: an entry without a
// second line leaves that row empty, so the name and the hint never move as
// the selection goes round.
//
// Close sits 18 px below the ring's inner edge and 19 px above the name, so it
// reads as a control of its own and not as a line of the entry.
constexpr int16_t T_MENU_NAME_Y = 92;
constexpr int16_t T_MENU_VALUE_Y = 118;
constexpr int16_t T_MENU_SECOND_Y = 139;
constexpr int16_t T_MENU_HINT_Y = 160;
constexpr int16_t T_MENU_CLOSE_Y = 45;

constexpr float T_MENU_SEGMENT_DEGREES = 360.0f / T_MENU_SEGMENTS;
// The parting between neighbours: 1.6 degrees is 3.2 px at the outer edge and
// 2.6 at the inner one, which reads as a deliberate gap at arm's length
// without eating into the icon's box.
constexpr float T_MENU_SEGMENT_GAP_DEGREES = 1.6f;

// Where the GFX library puts zero degrees, which the rest of this project's
// radial arithmetic deliberately does not assume: drawRing() uses fillArc for
// the full 360 degree track precisely so a partial sweep never depends on it.
// The menu's segments do depend on it, so it is named once, here. Measured
// against the library's own scan-fill rather than guessed - fillArc puts zero
// at three o'clock and counts clockwise, so a mark placed the way every other
// radial mark on this panel is placed (clockwise from twelve) reaches the same
// pixels once this offset is added.
constexpr float T_ARC_ZERO_OFFSET_DEGREES = -90.0f;
