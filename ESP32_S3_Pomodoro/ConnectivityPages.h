#pragma once

// What more than one of the Connectivity*.cpp files uses and is not a member of
// Connectivity: a few fixed values, the six drawn navigation marks, and the
// form fragments Setup, Settings and Device all build from. Inline, so each
// is one definition however many pages include it.

#include "Connectivity.h"

constexpr char MANUAL_SSID_VALUE[] = "__POMO_MANUAL__";
constexpr char CUSTOM_TIMEZONE_VALUE[] = "__POMO_TZ_CUSTOM__";
// Followed by the owner's browser from the Device page, never fetched by the
// cube. The installer (POMO_INSTALLER_URL, FirmwareInfo.h) is the page
// README.md sends owners to; the release list is where the workflow attaches
// each tagged build.
constexpr char POMO_RELEASES_URL[] = "https://github.com/jameswatts1990/pomocube/releases";
// The bug report form, which asks for the diagnostic report (Device page). The
// browser follows it, not the cube.
constexpr char POMO_ISSUES_URL[] =
    "https://github.com/jameswatts1990/pomocube/issues/new?template=bug-report.yml";

// The time zone table lives in CoreLogic.h (TIMEZONE_CHOICES), where the host
// tests hold it to the daylight-saving rules its labels claim.

// The six tabs' marks, one drawn set (DESIGN.md 2e). The tab bar and Help's
// "This app" list both use them, so the legend shows the icons the owner will
// actually tap.
//
// They were typed glyphs and two SVGs - a hollow circle, a boxed square, a dot,
// a bare question mark - each with its own font's weight and baseline, so the
// bar read as six unrelated symbols. A typed glyph can also be promoted to an
// emoji: phones drew U+2699 as a shaded, coloured cog. Drawn outlines in
// currentColor cannot be promoted, and they take the tab's ink.
//
// One grid and one pen: a 24-unit box, a 2.25-unit stroke, round caps and
// joins. The pen lives in the stylesheet's .glyph rule rather than on every
// <svg>, so these carry only their geometry; outside the tab bar and the
// legend a mark needs that rule too. Each mark has a closed outline - ring,
// frame, cube, chip, gear, circle - and keeps a part back at .45 (a track, a
// frame, the pins) so it has depth while staying one colour.
//
// Today is the glass's ring with a run under way. History is a chart, because
// the page leads with one. Sides is the cube with its top face lit. Device is
// the board inside it. Settings is a gear. Help is a question, not a place.
inline const char NAV_TODAY[] =
    "<svg class='glyph' viewBox='0 0 24 24'>"
    "<circle cx='12' cy='12' r='8.5' opacity='.45'/>"
    "<path d='M12 3.5a8.5 8.5 0 1 1-8.5 8.5M12 12h.01'/></svg>";

inline const char NAV_CHART[] =
    "<svg class='glyph' viewBox='0 0 24 24'>"
    "<rect x='3.5' y='3.5' width='17' height='17' rx='4.5' opacity='.45'/>"
    "<path d='M8 16.5v-3M12 16.5v-9M16 16.5V11'/></svg>";

// An isometric cube, the top face filled at .4 and the right at .15 so it reads
// as a solid in light rather than a wireframe.
inline const char NAV_SIDES[] =
    "<svg class='glyph' viewBox='0 0 24 24'>"
    "<path d='M12 2.75 20.25 7.5 12 12.25 3.75 7.5Z' fill='currentColor' "
    "fill-opacity='.4' stroke='none'/>"
    "<path d='M12 12.25 20.25 7.5v9L12 21.25Z' fill='currentColor' "
    "fill-opacity='.15' stroke='none'/>"
    "<path d='M12 2.75 20.25 7.5v9L12 21.25 3.75 16.5v-9ZM3.75 7.5 12 12.25l8.25-4.75M12 12.25v9'/></svg>";

// A chip, not the cube front-on. A rounded square holding a round glass is the
// device's true face, but in a tab bar it reads as a camera icon.
inline const char NAV_DEVICE[] =
    "<svg class='glyph' viewBox='0 0 24 24'>"
    "<rect x='6' y='6' width='12' height='12' rx='2.5'/>"
    "<rect x='9.5' y='9.5' width='5' height='5' rx='1' fill='currentColor' "
    "fill-opacity='.4' stroke='none'/>"
    "<path d='M9.5 2.5V6M14.5 2.5V6M9.5 18v3.5M14.5 18v3.5M2.5 9.5H6M2.5 14.5H6M18 9.5h3.5M18 14.5h3.5' "
    "opacity='.45'/></svg>";

// Eight teeth, a 9.6-unit tip radius and a 7.2-unit root, as one outline with
// the set's round joins. The single dashed circle it replaced was a third the
// bytes but gave square teeth, and drew a heavier cog than the marks beside it.
inline const char NAV_GEAR[] =
    "<svg class='glyph' viewBox='0 0 24 24'><path d='"
    "M10 5.1L10.5 2.5A9.6 9.6 0 0 1 13.5 2.5L14 5.1A7.2 7.2 0 0 1 15.5 5.7"
    "L17.6 4.2A9.6 9.6 0 0 1 19.8 6.4L18.3 8.5A7.2 7.2 0 0 1 18.9 10"
    "L21.5 10.5A9.6 9.6 0 0 1 21.5 13.5L18.9 14A7.2 7.2 0 0 1 18.3 15.5"
    "L19.8 17.6A9.6 9.6 0 0 1 17.6 19.8L15.5 18.3A7.2 7.2 0 0 1 14 18.9"
    "L13.5 21.5A9.6 9.6 0 0 1 10.5 21.5L10 18.9A7.2 7.2 0 0 1 8.5 18.3"
    "L6.4 19.8A9.6 9.6 0 0 1 4.2 17.6L5.7 15.5A7.2 7.2 0 0 1 5.1 14"
    "L2.5 13.5A9.6 9.6 0 0 1 2.5 10.5L5.1 10A7.2 7.2 0 0 1 5.7 8.5"
    "L4.2 6.4A9.6 9.6 0 0 1 6.4 4.2L8.5 5.7A7.2 7.2 0 0 1 10 5.1Z'/>"
    "<circle cx='12' cy='12' r='2.75'/></svg>";

inline const char NAV_HELP[] =
    "<svg class='glyph' viewBox='0 0 24 24'>"
    "<circle cx='12' cy='12' r='8.75' opacity='.45'/>"
    "<path d='M9.4 9.3a2.7 2.7 0 0 1 5.25.9c0 1.8-2.65 2.3-2.65 3.8M12 17.25h.01'/></svg>";

// The head of a folded card (details.fold): the title, and under it what the
// group is set to now, so a page of closed folds still answers "how is this
// set?" without opening any of them. The caller writes the body and closes it
// with </div></details>. Appended piece by piece, like every page fragment.
inline void foldStart(String& out, const char* id, const char* title,
                      const String& state, bool open) {
  out += "<details class='fold'";
  if (id) {
    out += " id='";
    out += id;
    out += "'";
  }
  if (open) out += " open";
  out += "><summary><span>";
  out += title;
  if (state.length()) {
    out += "<span class='fold-state'>";
    out += state;
    out += "</span>";
  }
  out += "</span></summary><div class='fold-body'>";
}

// A link that names a fold - Help's /status#security - opens it rather than
// landing on its closed summary. Without script the summary is still where
// the link lands, one press from open.
inline String foldFromHashScript() {
  return "<script>(function(){function o(){var h=location.hash.slice(1),"
         "d=h&&document.getElementById(h);if(d&&d.tagName==='DETAILS')d.open=true;}"
         "o();addEventListener('hashchange',o);})();</script>";
}

// What goes, said the same way on both steps so the second is not a softer
// version of the first.
inline void appendFactoryResetLosses(String& out) {
  out += "<ul>"
         "<li>Every session in the history, with its notes, edits and marks.</li>"
         "<li>Your activities, sides, targets, reminders and every other setting.</li>"
         "<li>The Wi-Fi networks the cube knows, its PIN, its setup password, the "
         "focus link and the control token.</li>"
         "<li>Side calibration, and the hints the cube has stopped showing you.</li>"
         "<li>Every signed-in browser, this one included.</li>"
         "<li>The diagnostic report's restart history, crash records and kept log.</li>"
         "</ul>";
}

// One row of a named-choice group. Kept as a plain pair so the three groups -
// which store different things and live in different structs - render through
// one piece of markup rather than three that can drift apart.
struct ChoiceOption {
  const char* name;
  const char* effect;
};

// A named-choice group: the question, the rows, and the hidden field carrying
// the preset the page resolved.
//
// That hidden field is the whole mechanism. A collapsed <details> still submits
// the inputs inside it, so the advanced numbers always arrive - and a form where
// only this row moved would otherwise be overruled by the very values it was
// meant to replace. handleSaveConfig() compares the two and knows which control
// the owner actually touched. No script, and right with script blocked.
// values, when given, is the preset index each row posts - setup offers a
// subset of a preset list, and the save path indexes the full one.
inline String choiceGroup(const char* legend, const char* field, uint8_t chosen,
                          const ChoiceOption* options, uint8_t count,
                          const char* note, const uint8_t* values = nullptr) {
  String out = "<fieldset class='choice'><legend>";
  out += legend;
  out += "</legend><input type='hidden' name='";
  out += field;
  out += "Was' value='";
  out += String(chosen);
  out += "'>";
  for (uint8_t index = 0; index < count; ++index) {
    out += "<label><input type='radio' name='";
    out += field;
    const uint8_t value = values ? values[index] : index;
    out += "' value='";
    out += String(value);
    out += "'";
    if (chosen == value) out += " checked";
    out += "><b>";
    out += options[index].name;
    out += "</b><span>";
    out += options[index].effect;
    out += "</span></label>";
  }
  // Custom is reported, never offered. It is the state an owner reaches by
  // moving a number under Advanced, and DESIGN.md 14 keeps readouts out of the
  // things you can press - a row that did nothing when chosen would be exactly
  // the control that rule exists to refuse. With no row checked, picking any of
  // the above differs from the hidden field and takes effect.
  if (chosen == PRESET_CUSTOM) {
    out += "<p class='muted'><b>Custom.</b> Your own values, set under Advanced. "
           "Choosing one of the above replaces them.</p>";
  }
  if (note && *note) {
    out += "<p class='muted'>";
    out += note;
    out += "</p>";
  }
  out += "</fieldset>";
  return out;
}

// A duration offered as the answers people actually give. The stored value is
// carried as its own option whenever it is not one of them, so a number set by
// hand, or by a firmware that offered a different list, is shown and kept
// rather than quietly rounded to the nearest thing on offer.
inline String durationSelect(const char* label, const char* field,
                             uint16_t value, const uint16_t* values,
                             const char* const* names, uint8_t count,
                             const char* unit) {
  String out = "<label>";
  out += label;
  out += "<select name='";
  out += field;
  out += "'>";
  bool listed = false;
  for (uint8_t index = 0; index < count; ++index) {
    if (values[index] == value) listed = true;
  }
  if (!listed) {
    out += "<option value='" + String(value) + "' selected>" + String(value) +
           " " + unit + "</option>";
  }
  for (uint8_t index = 0; index < count; ++index) {
    out += "<option value='" + String(values[index]) + "'";
    if (values[index] == value) out += " selected";
    out += ">";
    out += names[index];
    out += "</option>";
  }
  out += "</select></label>";
  return out;
}

// A time of day, as the browser's own time picker. Its value is always
// 24-hour "HH:MM" whatever the picker shows, so parseMinuteOfDay() reads it
// back without knowing the owner's clock format.
inline String timeField(const char* label, const char* field,
                        uint16_t minute) {
  char hhmm[6];
  formatMinuteOfDay(minute, hhmm, sizeof(hhmm));
  String out = "<label>";
  out += label;
  out += "<input type='time' step='60' name='";
  out += field;
  out += "' value='";
  out += hhmm;
  out += "'></label>";
  return out;
}

// A two-way choice stored as 0 or 1. Each option names itself by example -
// "1:05 pm", "Dec 28" - because the example is what the owner is choosing
// between; the words alone leave them to work out which one they write.
inline String pairSelect(const char* label, const char* field, uint8_t value,
                         const char* first, const char* second) {
  String out = "<label>";
  out += label;
  out += "<select name='";
  out += field;
  out += "'><option value='0'";
  if (value == 0) out += " selected";
  out += ">";
  out += first;
  out += "</option><option value='1'";
  if (value == 1) out += " selected";
  out += ">";
  out += second;
  out += "</option></select></label>";
  return out;
}
