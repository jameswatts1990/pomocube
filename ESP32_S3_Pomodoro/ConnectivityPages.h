#pragma once

// What more than one of the Connectivity*.cpp files uses and is not a member of
// Connectivity: a few fixed values, the two drawn navigation icons, and the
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

// The gear is drawn rather than typed. U+2699 has an emoji presentation, and
// phones took it: a shaded, coloured cog among five flat glyphs. An outline
// in currentColor cannot be promoted, and takes the tab's ink like the rest.
// The teeth are one dashed stroke, eight dashes round a 34.6-unit circle.
inline const char NAV_GEAR[] =
    "<svg viewBox='0 0 16 16' fill='none' stroke='currentColor'>"
    "<circle cx='8' cy='8' r='5.5' stroke-width='3' stroke-dasharray='2.16 2.16'/>"
    "<circle cx='8' cy='8' r='4.2' stroke-width='1.5'/>"
    "<circle cx='8' cy='8' r='1.6' stroke-width='1.5'/></svg>";

// History's mark is a bar chart, because what the page leads with is a chart.
// The arrow it replaced read as "open elsewhere", which History is not. Drawn
// in currentColor for the gear's reason: no glyph to be promoted to an emoji.
inline const char NAV_CHART[] =
    "<svg viewBox='0 0 16 16' fill='currentColor'>"
    "<rect x='2' y='8' width='3' height='6' rx='1'/>"
    "<rect x='6.5' y='3' width='3' height='11' rx='1'/>"
    "<rect x='11' y='6' width='3' height='8' rx='1'/></svg>";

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
