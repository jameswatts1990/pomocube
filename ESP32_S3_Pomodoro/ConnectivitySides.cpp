// Sides at /sides: names, colours, targets, and the guided calibration.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "DiagnosticLog.h"
#include "Theme.h"

#include <string.h>
#include <time.h>

// The Sides page's live target arithmetic. Progressive: the page is right in
// its first paint from the stored settings, and this only keeps the rings, the
// shares and the step in step with the fields while the owner is deciding.
// Colours come from each card's own --side-accent, so a colour picked a moment
// ago is the colour its slot takes. textContent throughout.
static const char SIDES_TARGET_SCRIPT[] =
    "<script>(function(){"
    "var form=document.querySelector('.side-form');if(!form)return;"
    "var ring=document.getElementById('day-ring'),total=document.getElementById('day-ring-total'),"
    "say=document.getElementById('day-target-say');"
    "function f(n){return form.querySelector('[name='+n+']');}"
    "function span(m){return m<60?m+'m':(m%60?Math.floor(m/60)+'h '+m%60+'m':m/60+'h');}"
    "function mins(n){var v=parseInt(f('target'+n).value,10);return isNaN(v)?0:Math.max(1,Math.min(1440,v));}"
    "function counted(n){var e=f('enabled'+n),o=f('targetOn'+n);return !!(e&&e.checked&&o&&o.checked);}"
    "function step(n){var p=f('pomo'+n),w=parseInt((f('work'+n)||{}).value,10);"
    "return p&&p.checked&&w>0?Math.min(240,w):15;}"
    "function colour(n){var col=f('colour'+n);return col?col.value:'#c9efe1';}"
    "function draw(){var t=0,k=0,n,stops=[],at=0;"
    "for(n=1;n<=4;n++)if(counted(n)){t+=mins(n);k++;}"
    "for(n=1;n<=4;n++){if(!counted(n))continue;var a=Math.floor(at*360/t);at+=mins(n);"
    "stops.push(colour(n)+' '+a+'deg '+Math.floor(at*360/t)+'deg');}"
    "if(ring)ring.style.background=t?'conic-gradient('+stops.join(',')+')':'var(--track)';"
    "if(total)total.textContent=t?span(t):'Off';"
    "if(say)say.textContent=t?span(t)+' a day across '+k+(k==1?' side.':' sides.'):'No side has a daily target switched on.';"
    "for(n=1;n<=4;n++){var box=form.querySelector('.side-target[data-side=\"'+n+'\"]');if(!box)continue;"
    "var c=counted(n),pc=c&&t?Math.round(mins(n)*100/t):0,s=step(n),on=f('targetOn'+n).checked;"
    "var dial=box.querySelector('.share-dial'),pct=box.querySelector('.rhythm-pct');"
    "dial.style.setProperty('--fill',Math.round(pc*3.6));"
    "pct.textContent=c?pc:'-';if(c){var sm=document.createElement('small');sm.textContent='%';pct.appendChild(sm);}"
    "var say=c?pc+\"% of the day's total target\":(f('enabled'+n).checked?'Not counted: target off':'Not counted: side off');"
    "dial.title=say;dial.setAttribute('aria-label',say);"
    "var wk=box.querySelector('.week-target'),wo=f('weeklyOn'+n);if(wk&&wo)wk.classList.toggle('is-off',!wo.checked);"
    "var p=f('pomo'+n);box.classList.toggle('is-pomo',!!(p&&p.checked));box.querySelector('.target-note').textContent=p&&p.checked?'Each step is one Pomodoro, '+s+' min.':'Each step is '+s+' min.';"
    "var bs=box.querySelectorAll('.target-step');for(var i=0;i<bs.length;i++){var d=+bs[i].dataset.dir;"
    "bs[i].disabled=!on;bs[i].title=(d<0?'-':'+')+s+' min';"
    "bs[i].setAttribute('aria-label','Side '+n+' target '+s+' minutes '+(d<0?'less':'more'));}"
    "f('target'+n).disabled=false;box.classList.toggle('is-off',!on);}}"
    "form.addEventListener('click',function(e){var b=e.target.closest('.target-step');if(!b)return;"
    "var n=b.closest('.side-target').dataset.side,field=f('target'+n);"
    "field.value=Math.max(1,Math.min(1440,mins(n)+step(n)*b.dataset.dir));draw();});"
    "form.addEventListener('input',draw);form.addEventListener('change',draw);draw();"
    "})();</script>";

// The day's total target, at the top of the Sides page: one ring, a slot per
// counted side in that side's colour and in proportion to its target, in side
// order from twelve. This is the plan, so it shows the shares; the standby rim
// on the glass is the day against it, and gives each side the quarter beside
// its own wall instead (dayRing() in CoreLogic.h). Drawn here
// from the stored settings, so it is right with no script at all; the script
// below redraws it from the fields as the owner types, before anything is
// saved.
//
// Built with += throughout (CLAUDE.md, operator+).
String Connectivity::dayTargetPanel() const {
  const DeviceConfig& c = config_->data();
  uint32_t total = 0;
  uint8_t counted = 0;
  for (uint8_t side = 1; side <= 4; ++side) {
    if (dailyTargetCounted(c.activities[side - 1].enabled, c.dailyTargetOffMask,
                           side)) {
      total += c.activities[side - 1].dailyTargetMinutes;
      ++counted;
    }
  }
  String gradient;
  if (total == 0) {
    gradient = "var(--track)";
  } else {
    gradient = "conic-gradient(";
    uint32_t before = 0;
    bool first = true;
    for (uint8_t side = 1; side <= 4; ++side) {
      const ActivityConfig& a = c.activities[side - 1];
      if (!dailyTargetCounted(a.enabled, c.dailyTargetOffMask, side)) continue;
      const uint32_t from = before * 360UL / total;
      before += a.dailyTargetMinutes;
      const uint32_t to = before * 360UL / total;
      if (!first) gradient += ',';
      first = false;
      gradient += colourHex(a.colour);
      gradient += ' ';
      gradient += String(from);
      gradient += "deg ";
      gradient += String(to);
      gradient += "deg";
    }
    gradient += ')';
  }
  char span[12] = {};
  minutesSpanText(total, span, sizeof(span));
  String out;
  out.reserve(900);
  out += "<section class='day-target' aria-labelledby='day-target-title'>"
         "<div class='day-ring' id='day-ring' style='background:";
  out += gradient;
  out += "'><span><b id='day-ring-total'>";
  out += total ? String(span) : String("Off");
  out += "</b><small>a day</small></span></div><div><h2 id='day-target-title'>"
         "Daily target</h2><p id='day-target-say' aria-live='polite'>";
  if (total == 0) {
    out += "No side has a daily target switched on.";
  } else {
    out += span;
    out += " a day across ";
    out += String(counted);
    out += counted == 1 ? " side." : " sides.";
  }
  out += "</p><p class='muted'>The cube's clock face fills this ring through "
         "the day, each side in its own colour. Turn a side's target off to "
         "leave it out.</p></div></section>";
  return out;
}

// One side's daily target: the minutes as free text between a Pomodoro less
// and a Pomodoro more, the switch, and the side's share of the day's total.
// The step is the side's own work minutes while it runs Pomodoros, and 15
// minutes while it is open-ended. A Pomodoro side's buttons carry the brand
// mark's ring rather than a word; an open-ended side's say -15 and +15. Both
// are in the markup and the card's is-pomo class picks one, so the script
// can swap them as the Pomodoro box is ticked. The buttons say the step in
// their names and in the line below.
// The buttons are the script's - type='button', so with no script they are
// inert and the field still takes a number.
String Connectivity::sideTargetBlock(uint8_t side, uint32_t dayTotal) const {
  const DeviceConfig& c = config_->data();
  const ActivityConfig& a = c.activities[side - 1];
  const String n = String(side);
  const bool on = !sideFlag(static_cast<uint8_t>(c.dailyTargetOffMask), side);
  const bool counted = dailyTargetCounted(a.enabled, c.dailyTargetOffMask, side);
  const uint16_t step = a.pomodoro ? a.workMinutes : 15;
  const uint8_t share =
      counted ? targetSharePercent(a.dailyTargetMinutes, dayTotal) : 0;
  String out;
  out.reserve(1500);
  out += "<div class='side-target";
  if (a.pomodoro) out += " is-pomo";
  out += "' data-side='";
  out += n;
  out += "'><input type='hidden' name='targetShown";
  out += n;
  out += "' value='1'><div class='target-head'><span class='target-title' id='target-title-";
  out += n;
  out += "'>Daily target</span><label class='target-switch'><input type='checkbox' "
         "class='target-on' name='targetOn";
  out += n;
  out += "'";
  if (on) out += " checked";
  out += " aria-label='Side ";
  out += n;
  out += " daily target on'> On</label></div><div class='target-row'>";
  // The side's share of the day's total, at the head of the row it is set
  // in. The ring and its figure are the reading; what the figure is a share
  // of is in its name, for a pointer and a screen reader alike.
  String shareSay;
  if (counted) {
    shareSay = String(share);
    shareSay += "% of the day&#39;s total target";
  } else {
    shareSay = a.enabled ? "Not counted: target off" : "Not counted: side off";
  }
  out += "<div class='rhythm-dial share-dial' role='img' style='--fill:";
  out += String(static_cast<uint32_t>(share) * 36UL / 10UL);
  out += "' title='";
  out += shareSay;
  out += "' aria-label='";
  out += shareSay;
  out += "'><span class='rhythm-pct' aria-hidden='true'>";
  out += counted ? String(share) : String("-");
  out += counted ? "<small>%</small>" : "";
  out += "</span></div>"
         "<button type='button' class='target-step' data-dir='-1' aria-label='Side ";
  out += n;
  out += " target ";
  out += String(step);
  out += " minutes less' title='-";
  out += String(step);
  out += " min'><span class='step-ring' aria-hidden='true'></span>"
         "<span class='step-word' aria-hidden='true'>&minus;15</span></button>"
         "<label class='target-field'><input type='number' min='1' max='1440' "
         "step='1' inputmode='numeric' name='target";
  out += n;
  out += "' aria-label='Side ";
  out += n;
  out += " daily target minutes' aria-describedby='target-step-";
  out += n;
  out += "' value='";
  out += String(a.dailyTargetMinutes);
  out += "'><span aria-hidden='true'>min</span></label>"
         "<button type='button' class='target-step' data-dir='1' aria-label='Side ";
  out += n;
  out += " target ";
  out += String(step);
  out += " minutes more' title='+";
  out += String(step);
  out += " min'><span class='step-ring' aria-hidden='true'></span>"
         "<span class='step-word' aria-hidden='true'>+15</span></button></div>"
         "<p class='muted target-note' id='target-step-";
  out += n;
  out += "'>";
  if (a.pomodoro) {
    out += "Each step is one Pomodoro, ";
    out += String(step);
    out += " min.";
  } else {
    out += "Each step is 15 min.";
  }
  out += "</p>";
  // The weekly target (C2), beside the daily one: for work that does not
  // happen every day. Its minutes are kept while it is off, as schema 22 keeps
  // them, so switching it back on finds the figure it had. No step buttons:
  // a week is set once, in hours, and the field takes them as minutes.
  // While it is off the field is folded away: the switch is all an owner who
  // does not use weekly targets needs to see. Folded, not removed, so the
  // kept minutes still post with the form.
  const bool weeklyOn = sideFlag(c.ext.weeklyTargetOnMask, side);
  out += "<input type='hidden' name='weeklyShown";
  out += n;
  out += "' value='1'><div class='week-target";
  if (!weeklyOn) out += " is-off";
  out += "'><div class='target-head week-target-head'><span class='target-title' "
         "title='For work that is not every day. Shown as a ring on Today and History; "
         "the cube keeps to the day.'>Weekly target</span><label class='target-switch'>"
         "<input type='checkbox' class='target-on' name='weeklyOn";
  out += n;
  out += "'";
  if (weeklyOn) out += " checked";
  out += " aria-label='Side ";
  out += n;
  out += " weekly target on'> On</label></div><label class='target-field week-field'>"
         "<input type='number' min='";
  out += String(WEEKLY_TARGET_MIN_MINUTES);
  out += "' max='";
  out += String(WEEKLY_TARGET_MAX_MINUTES);
  out += "' step='1' inputmode='numeric' name='weekly";
  out += n;
  out += "' aria-label='Side ";
  out += n;
  out += " weekly target minutes' value='";
  out += String(c.ext.weeklyTargetMinutes[side - 1]);
  out += "'><span aria-hidden='true'>min</span></label></div></div>";
  return out;
}

// The rest days (C1), under the day's target: the weekdays with no target at
// all. Seven days in the owner's week order, named by struct tm's weekday so
// the post needs no week start to be read. The marker says the form carried
// them, so a post from a page without them leaves the days as they were.
//
// Each is still a checkbox, posted as before; the sheet hides the box and
// draws the day as a circle that fills in mint when ticked (DESIGN.md 21d).
// The name is split after two letters so a phone, where seven circles share
// about 250 px, can drop the third and read Mo Tu We; the full name is what
// a screen reader says either way.
String Connectivity::restDaysPanel() const {
  const DeviceConfig& c = config_->data();
  String out;
  out.reserve(1792);
  out += "<fieldset class='rest-days'><legend>Rest days</legend>"
         "<input type='hidden' name='restShown' value='1'><div class='rest-day-row'>";
  const uint8_t first = c.ext.weekStart == WEEK_START_SUNDAY ? 0 : 1;
  for (uint8_t i = 0; i < 7; ++i) {
    const uint8_t weekday = static_cast<uint8_t>((first + i) % 7);
    out += "<label class='rest-day'><input type='checkbox' name='rest";
    out += String(weekday);
    out += "'";
    if (restDayOn(c.ext.restDayMask, weekday)) out += " checked";
    out += " aria-label='";
    out += weekdayName(weekday);
    out += " is a rest day'><span aria-hidden='true'>";
    // strnlen rather than two fixed indexes: weekdayAbbrev() answers "" out
    // of range, and the split must not read past it if that ever arrives.
    const char* abbrev = weekdayAbbrev(weekday);
    const size_t head = strnlen(abbrev, 2);
    for (size_t k = 0; k < head; ++k) out += abbrev[k];
    out += "<span class='day-tail'>";
    out += abbrev + head;
    out += "</span></span></label>";
  }
  out += "</div><p class='muted'>A rest day has no target. If you do nothing on "
         "one, your streak carries on past it, and it is left out of the days the "
         "cube's clock face counts. Anything you do on a rest day still counts, "
         "towards your totals and your streak.</p></fieldset>";
  return out;
}

// The five sides of the cube, and the calibration that tells it which is which.
//
// These were the top half of the configuration form. That put the settings an
// owner returns to - a renamed activity, a target that turned out to be wrong -
// under the same Save button as the ones they set once and never touch, and it
// pushed orientation calibration below a screenful of brightness and sleep
// delays. Six cards, two across: the sides are read against each other, so they
// are laid out to be compared rather than scrolled through.
void Connectivity::handleSides() {
  if (!authenticated()) return requireLogin();
  const DeviceConfig& c = config_->data();
  String body = "<main><div class='page-intro'>"
                "<h1>Six sides, six jobs.</h1><p class='lede'>Name each face, give it a "
                "colour and its targets, choose your rest days, and tell the cube which "
                "way up it is.</p></div>";
  const String saved = server_.arg("saved");
  if (saved == "fail") {
    body += "<p class='error' role='alert'>" + saveNotice(saved) + "</p>";
  } else if (saved == "1") {
    body += "<p class='cal-live ready' role='status'>Sides saved to the cube.</p>";
  }

  body += "<form class='side-form' method='post' action='/sides/save'>";
  body += dayTargetPanel();
  body += restDaysPanel();
  body += "<div class='side-grid'>";
  uint32_t dayTotal = 0;
  for (uint8_t side = 1; side <= 4; ++side) {
    if (dailyTargetCounted(c.activities[side - 1].enabled, c.dailyTargetOffMask,
                           side)) {
      dayTotal += c.activities[side - 1].dailyTargetMinutes;
    }
  }
  for (uint8_t i = 0; i < 4; ++i) {
    const ActivityConfig& a = c.activities[i];
    const String n = String(i + 1);
    // Every control on this page exists four times over. Without a per-side
    // accessible name a screen reader's forms list reads "Name, Colour, Work
    // minutes" four times with nothing to tell the sides apart. The visible
    // word is kept inside the spoken name so the two still match.
    const String aria = " aria-label='Side " + n + " ";
    body += "<section class='activity-card side-" + n + "' role='group' aria-labelledby='side" + n +
            "-title' style='--side-accent:" +
            colourHex(a.colour) + "'><div class='side-head'><span class='side-chip' aria-hidden='true'>" + n +
            "</span><div class='side-title'><h2 id='side" + n + "-title'>Side " + n + "</h2><span class='muted'>" +
            sideDescription(i + 1) + "</span></div></div>";
    body += "<label>Name<input maxlength='24' class='side-name' data-side='";
    body += n;
    body += "' aria-describedby='rename-";
    body += n;
    body += "' name='name";
    body += n;
    body += "'";
    body += aria;
    body += "name' value='";
    body += htmlEscape(a.name);
    body += "'></label>";
    // History is keyed by the name a timer ran under, so a rename splits a
    // side's record in two. That is right - the old client's hours should stay
    // the old client's - but it should be said before Save, not discovered in
    // History afterwards. Empty and filled in by the script below, which reads
    // the stored name from the field's own default value.
    body += "<p class='muted' id='rename-";
    body += n;
    body += "' aria-live='polite' hidden></p>";
    // A colour well rather than four hex digits. The value posts back as
    // #rrggbb and is narrowed to RGB565 on save, which is lossy by definition -
    // the panel has 5/6/5 bits - so the next page load shows the colour the
    // cube will actually paint rather than the one that was picked.
    body += "<label>Colour<input type='color' name='colour" + n + "'" + aria + "colour' value='" +
            colourHex(a.colour) + "'></label>"
            "<p class='muted'>The cube's screen mixes colour in 16 bits, so the "
            "swatch may settle on the nearest shade it can paint. A colour too dark "
            "to read on the running timer is lightened until it does.</p>";
    body += "<label><input type='checkbox' name='enabled" + n + "'" + (a.enabled ? " checked" : "") + aria + "enabled'> Enabled</label>";
    // The checkbox owns the two fields below it, so it carries the wiring that
    // shows and hides them. aria-controls names what it governs for a reader
    // who cannot see the fields appear.
    body += "<label><input type='checkbox' class='pomo-toggle' data-side='" + n +
            "' aria-controls='pomo-fields-" + n + "' name='pomo" + n + "'" +
            (a.pomodoro ? " checked" : "") + aria + "Pomodoro countdown'> Pomodoro countdown</label>";
    // Work and break minutes are read only by the countdown and by the break it
    // offers when the countdown finishes. With Pomodoro off this side runs an
    // open-ended timer that never completes, so neither is ever consulted - and
    // two live-looking fields that nothing reads are worse than no fields, so
    // they leave rather than being explained away in a paragraph underneath.
    //
    // Hidden from the STORED setting, server-side, so the page is right in its
    // first paint and stays right with no script at all; the script below only
    // makes it answer the checkbox before the form is saved.
    body += "<div class='pomo-fields' id='pomo-fields-" + n + "'" +
            (a.pomodoro ? "" : " hidden") + ">";
    body += "<label>Work minutes<input type='number' min='1' max='240' step='1' name='work" + n + "'" + aria + "work minutes' value='" + String(a.workMinutes) + "'></label>";
    body += "<label>Break minutes<input type='number' min='1' max='120' step='1' name='break" + n + "'" + aria + "break minutes' value='" + String(a.breakMinutes) + "'></label>";
    // Inside the Pomodoro fields: an open timer has no length to ease into.
    body += "<label><input type='checkbox' name='gentle" + n + "'";
    if (sideFlag(c.gentleStartMask, i + 1)) body += " checked";
    body += aria + "gentle start'> Gentle start</label>"
            "<p class='muted'>The first Pomodoro of a session on this side runs 10 "
            "minutes, and the finished face offers <b>+10 minutes</b> before the break "
            "until you reach the full length.</p></div>";
    body += sideTargetBlock(i + 1, dayTotal);
    body += "</section>";
  }

  // The fifth card. Side 5 has no activity of its own - it is the break base -
  // so it carries the four durations the break menu offers instead.
  body += "<section class='activity-card side-5' role='group' aria-labelledby='side5-title'"
          " style='--side-accent:";
  body += colourHex(T_ACCENT_BREAK);
  body += "'><div class='side-head'><span class='side-chip' aria-hidden='true'>5</span>"
          "<div class='side-title'><h2 id='side5-title'>Side 5 (Breaks)</h2><span class='muted'>";
  body += sideDescription(5);
  body += "</span></div></div><p class='side-note'>Rest the cube on its base to take a break, "
          "with the screen facing the ceiling. These are the lengths the break menu offers, "
          "each 1 to 240 minutes.</p>"
          "<div class='preset-row'>";
  for (uint8_t i = 0; i < 4; ++i) {
    body += "<label>Preset " + String(i + 1) + " (minutes)<input name='preset" +
            String(i + 1) + "' type='number' min='1' max='240' step='1' aria-label='Break preset " +
            String(i + 1) + " minutes' value='" + String(c.breakPresets[i]) + "'></label>";
  }
  body += "</div></section></div><button>Save sides</button></form>";

  // The sixth card, and it belongs here rather than three screens down a
  // settings page: calibration is the one thing on this page that decides what
  // "side 3" even means.
  noteCalibrationPrompt(nextCalibrationSide(config_->calibrationMask()));
  // Anchored so a capture returns to the panel rather than to the top of the
  // page: every capture used to scroll the owner away from the step they were
  // on, taking the outcome message with it.
  body += "<section id='calibration'><h2>Orientation calibration</h2>" +
          calibrationPanel(false, calibrationNotice(server_.arg("cal"))) + "</section>";

  // Progressive, and deliberately so: the fields are already in the right state
  // when the page arrives, and this only keeps them right while the owner is
  // still deciding. With no script the two fields stay as they were stored and
  // settle on the next save, which is a slower version of the same behaviour
  // rather than a broken one.
  body += "<script>(function(){"
          "var boxes=document.querySelectorAll('.pomo-toggle');"
          "for(var i=0;i<boxes.length;i++){(function(box){"
          "var fields=document.getElementById('pomo-fields-'+box.dataset.side);"
          "if(!fields)return;"
          "box.addEventListener('change',function(){fields.hidden=!box.checked;});"
          "})(boxes[i]);}"
          // textContent throughout: both names are the owner's own text, and
          // neither may become markup on the way back into the page. A blank
          // field keeps the stored name on save, so it says nothing either.
          "var names=document.querySelectorAll('.side-name');"
          "for(var j=0;j<names.length;j++){(function(field){"
          "var note=document.getElementById('rename-'+field.dataset.side);"
          "if(!note)return;"
          "var update=function(){"
          "var was=field.defaultValue.trim(),now=field.value.trim();"
          "if(!now||now===was){note.hidden=true;note.textContent='';return;}"
          "note.textContent='';"
          "var b1=document.createElement('b'),b2=document.createElement('b');"
          "b1.textContent=was;b2.textContent=now;"
          "note.appendChild(document.createTextNode('Hours so far stay under '));"
          "note.appendChild(b1);"
          "note.appendChild(document.createTextNode('. New time is tracked as '));"
          "note.appendChild(b2);"
          "note.appendChild(document.createTextNode('.'));"
          "note.hidden=false;};"
          "field.addEventListener('input',update);update();"
          "})(names[j]);}"
          "})();</script>";
  body += SIDES_TARGET_SCRIPT;
  body += "</main>";
  sendPage(200, "Sides", body);
}

void Connectivity::handleSaveSides() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  for (uint8_t i = 0; i < 4; ++i) {
    const String n = String(i + 1);
    String name = server_.arg("name" + n);
    name.trim();
    // Cut on a character boundary, never inside one (D8).
    if (name.length()) utf8Copy(c.activities[i].name, name.c_str(), sizeof(c.activities[i].name));
    if (server_.hasArg("colour" + n)) {
      String value = server_.arg("colour" + n);
      value.trim();
      // <input type=color> posts #rrggbb. A bare four-digit value is still
      // accepted so a bookmarked form, or a script written against the previous
      // field, keeps working.
      const bool css = value.startsWith("#") && value.length() == 7;
      if (css) value.remove(0, 1);
      char* end = nullptr;
      const unsigned long parsed = strtoul(value.c_str(), &end, 16);
      if (end && *end == 0) {
        if (css) {
          c.activities[i].colour = hex24ToRgb565(static_cast<uint32_t>(parsed));
        } else if (parsed <= 0xFFFF) {
          c.activities[i].colour = static_cast<uint16_t>(parsed);
        }
      }
    }
    c.activities[i].enabled = server_.hasArg("enabled" + n);
    c.activities[i].pomodoro = server_.hasArg("pomo" + n);
    // Kept even while the fields are hidden. A hidden input is still submitted,
    // so the stored durations survive a trip through the form with Pomodoro
    // switched off - and are there unchanged when it is switched back on.
    c.activities[i].workMinutes = boundedArg(server_, "work" + n, c.activities[i].workMinutes, 1, 240);
    c.activities[i].breakMinutes = boundedArg(server_, "break" + n, c.activities[i].breakMinutes, 1, 120);
    c.activities[i].dailyTargetMinutes = boundedArg(server_, "target" + n, c.activities[i].dailyTargetMinutes, 1, 1440);
    // An unticked box is not posted, so "off" is its absence. The marker field
    // says the form carried the switch at all: a post from a page that predates
    // it (a bookmarked form, a script) leaves the switch as it was.
    if (server_.hasArg("targetShown" + n)) {
      const uint32_t targetBit = 1UL << i;
      if (server_.hasArg("targetOn" + n)) {
        c.dailyTargetOffMask &= ~targetBit;
      } else {
        c.dailyTargetOffMask |= targetBit;
      }
    }
    // The weekly target (C2), held to schema 22's range on the device whatever
    // the form allowed. The minutes are kept while the switch is off.
    c.ext.weeklyTargetMinutes[i] =
        boundedArg(server_, "weekly" + n, c.ext.weeklyTargetMinutes[i],
                   WEEKLY_TARGET_MIN_MINUTES, WEEKLY_TARGET_MAX_MINUTES);
    if (server_.hasArg("weeklyShown" + n)) {
      const uint8_t weeklyBit = static_cast<uint8_t>(1U << i);
      if (server_.hasArg("weeklyOn" + n)) {
        c.ext.weeklyTargetOnMask |= weeklyBit;
      } else {
        c.ext.weeklyTargetOnMask &= static_cast<uint8_t>(~weeklyBit);
      }
    }
    // Hidden with the Pomodoro fields but still posted, like the durations.
    const uint8_t bit = static_cast<uint8_t>(1U << i);
    if (server_.hasArg("gentle" + n)) {
      c.gentleStartMask |= bit;
    } else {
      c.gentleStartMask &= static_cast<uint8_t>(~bit);
    }
  }
  for (uint8_t i = 0; i < 4; ++i) {
    c.breakPresets[i] = boundedArg(server_, "preset" + String(i + 1),
                                   c.breakPresets[i], 1, 240);
  }
  // The rest days (C1): an unticked box is not posted, so a day is a rest day
  // only while its box comes back ticked.
  if (server_.hasArg("restShown")) {
    uint8_t rest = 0;
    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
      if (server_.hasArg("rest" + String(weekday))) {
        rest = static_cast<uint8_t>(rest | (1U << weekday));
      }
    }
    c.ext.restDayMask = rest;
  }
  // The result was previously discarded on the combined form, so a save that
  // reached RAM but never reached NVS redirected to a page rendering the
  // in-RAM struct - showing the owner exactly what they typed, and losing all
  // of it on the next boot.
  const bool stored = config_->save();
  server_.sendHeader("Location", stored ? "/sides?saved=1" : "/sides?saved=fail");
  server_.send(303);
}

String Connectivity::calibrationNotice(const String& code) {
  if (code == "wall") {
    return "That is the base or the glass on the desk, not one of the four "
           "walls. Turn the cube so the numeral asked for is face down.";
  }
  if (code == "base") {
    return "That is a wall on the desk. Side 5 (Breaks) is the base behind the glass, "
           "so the screen should end up facing the ceiling.";
  }
  if (code == "inuse") {
    return "An earlier side was already captured in this position. Check the "
           "numeral facing the desk, or start the sequence again.";
  }
  if (code == "steady") {
    return "The cube was still moving. Set it down, let it settle for two "
           "seconds, then capture again.";
  }
  if (code == "save") {
    return "The position was measured but could not be stored. Capture that "
           "side again.";
  }
  return String();
}

// One side at a time, in a fixed order, naming only the numeral the owner has
// to put on the desk. The cube is in their hands with the numerals printed on
// it, so the page does not re-explain which wall is which: it asks for a
// numeral, says whether the cube is steady enough to read, and moves on. The
// full map only appears at the end, where there is something to check it
// against.
String Connectivity::calibrationPanel(bool duringSetup, const String& notice) const {
  const DeviceConfig& c = config_->data();
  const int8_t base = config_->baseAxis();
  const int8_t live = hardware_->currentDominantAxis();
  const uint8_t mask = config_->calibrationMask();
  const uint8_t captured = calibrationCaptured(mask);
  const uint8_t next = nextCalibrationSide(mask);
  String body;
  if (notice.length()) body += "<p class='error'>" + notice + "</p>";

  // The track is the whole explanation of where the owner is: numerals in the
  // order they will be asked for, the current one ringed. Only while there is
  // a next side - five filled discs say nothing the done line does not.
  if (next != 0) {
    body += "<ol class='cal-track'>";
    for (uint8_t position = 0; position < POMO_SIDES; ++position) {
      const uint8_t side = calibrationOrder(position);
      // The track carries its state in colour alone. The numeral is meaningless
      // to a screen reader without it, and to anyone who cannot separate the
      // filled disc from the ringed one.
      const bool done = config_->sideCalibrated(side);
      body += "<li class='";
      body += done ? "done" : (side == next ? "now" : "todo");
      body += "' aria-label='Side " + String(side) + ", ";
      body += done ? "captured" : (side == next ? "capturing now" : "not captured yet");
      body += "'>" + String(side) + "</li>";
    }
    body += "</ol>";
  }

  if (next != 0) {
    body += "<div class='cal-step'><p class='eyebrow'>Capture " +
            String(captured + 1) + " of " + String(POMO_SIDES) + "</p><h3>";
    if (captured == 0) {
      body += "Place side 4 on the desk, so the screen faces you.";
    } else if (next == POMO_BREAK_SIDE) {
      body += "Now place side 5 (Breaks) on the desk. The screen ends up facing the ceiling.";
    } else {
      body += "Now place side " + String(next) + " on the desk.";
    }
    body += "</h3>";
    // Rendered from the reading taken as the page was built, then kept current
    // by the script below. Without a live line the owner has to guess when the
    // cube has settled, and those guesses are what the refusals are made of.
    // The script rewrites this line about once a second. Without a live region
    // the one piece of feedback that says whether the cube is readable is
    // silent to a screen reader; polite so it waits for a pause rather than
    // interrupting every 900 ms.
    body += "<p id='cal-live' role='status' aria-live='polite' class='cal-live";
    body += hardware_->currentAxisStable()
                ? " ready'>Steady - the cube reads <b>" +
                      String(restingFaceText(live, base)) + "</b> against the desk."
                : String(" muted'>Set the cube down and let it settle.");
    // No button to press: the cube captures by itself once the face has been
    // still for a moment (updateCalibrationHold()), so the owner's hands can
    // stay on it. The form stays as a quiet way to capture at once, for a
    // cube whose reading is steady but which the owner would rather not wait
    // on; the server applies the same checks to both.
    body += "</p><p class='muted cal-mirror'>The cube captures each side by itself once "
            "it has been still for a moment, and its screen shows the same. You "
            "can put the phone down.</p>"
            "<form class='cal-now' method='post' action='/calibrate'>";
    if (duringSetup) body += "<input type='hidden' name='setup' value='1'>";
    body += "<input type='hidden' name='side' value='" + String(next) +
            "'><button class='link-button'>Capture side " + String(next) +
            " now</button></form></div>";
    // Only the kind of face is checked here, wall against base: which numeral
    // sits where is exactly what calibration is measuring, so the page must not
    // pretend to know it in advance. The server re-checks everything anyway.
    body += "<script>(function(){const live=document.getElementById('cal-live');"
            "if(!live)return;const walls=['above','below','left','right'];"
            "const wantsWall=" + String(next <= POMO_ACTIVITY_SIDES ? "true" : "false") +
            ";const side='" + String(next) + "';const captured=" + String(captured) + ";"
            // Where the panel lives, without any refusal code in the address:
            // the cube moved on by itself, so the last refusal is history. The
            // count rides in the Sides address so a fragment-only change cannot
            // leave the page where it was.
            "const home=" + String(duringSetup ? "function(n){return '/setup?step=4';}"
                                              : "function(n){return '/sides?at='+n+'#calibration';}") + ";"
            "function show(text,ready){live.textContent=text;live.className='cal-live '+(ready?'ready':'muted');}"
            "async function tick(){let reading=null;"
            "try{const response=await fetch('/orientation?side='+side,{cache:'no-store'});"
            "if(response.ok)reading=await response.text();}catch(error){}"
            "if(reading===null){setTimeout(tick,1500);return;}"
            "const parts=reading.split(' ');"
            // A reply that is not a reading means the session went away: leave
            // the last message standing rather than polling a login page.
            "if(parts[0]!=='steady'&&parts[0]!=='moving')return;"
            // The cube captured a side by itself: show the next one.
            "if(parts[2]!==undefined&&Number(parts[2])!==captured){location.replace(home(parts[2]));return;}"
            "const face=parts[1]||'--';const isWall=walls.includes(face);"
            "if(parts[0]!=='steady'){show('Set the cube down and let it settle.',false);}"
            "else if(wantsWall&&!isWall){show('The base or the glass is on the desk - turn side '+side+' face down.',false);}"
            "else if(!wantsWall&&isWall){show('A wall is on the desk - side 5 is the base, so the screen faces the ceiling.',false);}"
            "else if(parts[3]==='taken'){show('That face is captured already - turn side '+side+' face down.',false);}"
            "else{show('Steady - hold it there and side '+side+' is captured.',true);}"
            "setTimeout(tick,500);}tick();})();</script>";
    if (captured > 0) {
      body += "<form class='cal-restart' method='post' action='/calibrate'>";
      if (duringSetup) body += "<input type='hidden' name='setup' value='1'>";
      body += "<input type='hidden' name='reset' value='1'>Wrong side? "
              "<button class='link-button'>Start again</button></form>";
    }
  } else {
    // Done is one line and one button. The map of where each side rests was
    // printed here too, five cards restating what the owner had just done, and
    // it pushed the only thing anyone comes back for - starting again - below
    // a screenful. A side resting somewhere other than its numeral implies is
    // the one fact worth keeping, so it alone survives, as a sentence.
    String odd;
    for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
      if (axisMatchesNumbering(side, c.sideAxis[side - 1])) continue;
      if (odd.length()) odd += ", ";
      odd += String(side);
    }
    body += "<p class='cal-live ready'>All five sides captured. Resting the cube "
            "screen-down pauses tracking.</p>";
    if (odd.length()) {
      body += "<p class='muted'>Side " + odd + (odd.length() > 1 ? " rest" : " rests") +
              " somewhere other than its numeral implies. That works, but if the "
              "labels on your cube match the numbers, recalibrate.</p>";
    }
    body += "<form class='cal-redo' method='post' action='/calibrate'>";
    if (duringSetup) body += "<input type='hidden' name='setup' value='1'>";
    body += "<input type='hidden' name='reset' value='1'>"
            "<button class='secondary'>Recalibrate</button></form>";
  }
  return body;
}

void Connectivity::handleCalibration() {
  if (!authenticated()) return requireLogin();
  const bool duringSetup = server_.arg("setup") == "1";
  // Every outcome returns to the panel the owner was working in, carrying any
  // refusal as a code the panel renders above the step it failed on. A bare
  // error page would drop them out of a sequence they are halfway through.
  const String panel = duringSetup ? String("/setup?step=4") : String("/sides");
  const String noticeParam = duringSetup ? String("&cal=") : String("?cal=");
  // The sides page carries six cards above the panel, so returning to its top
  // loses the panel and the refusal message with it. The setup step is a page
  // of its own and needs no anchor.
  const String anchor = duringSetup ? String() : String("#calibration");
  if (server_.arg("defaults") == "1") {
    if (!config_->useDefaultCalibration()) {
      sendPage(500, "Orientation", setupFailurePage(
                            "The factory positions did not save.",
                            "The cube could not store its default orientation map. "
                            "Nothing was changed - try again.",
                            duringSetup ? "/setup?step=4" : "/sides#calibration",
                            duringSetup ? "Back to orientation" : "Back to sides"));
      return;
    }
    server_.sendHeader("Location", duringSetup ? "/setup?step=5" : "/sides");
    server_.send(303);
    return;
  }
  if (server_.arg("reset") == "1") {
    config_->clearCalibration();
    server_.sendHeader("Location", panel + anchor);
    server_.send(303);
    return;
  }
  const uint8_t side = boundedArg(server_, "side", 0, 1, POMO_SIDES);
  const int8_t axis = hardware_->currentDominantAxis();
  if (side == 0 || !hardware_->currentAxisStable()) {
    server_.sendHeader("Location", panel + noticeParam + "steady" + anchor);
    server_.send(303);
    return;
  }
  // Each refusal names the part of the numbering it contradicts, because "that
  // did not work" is useless when the whole point is agreeing on which face is
  // which.
  const char* refusal = nullptr;
  switch (config_->captureSideCalibration(side, axis)) {
    case SideCapture::Saved: break;
    case SideCapture::WantsWall: refusal = "wall"; break;
    case SideCapture::WantsBase: refusal = "base"; break;
    case SideCapture::AxisInUse: refusal = "inuse"; break;
    default: refusal = "save"; break;
  }
  // The cube is in the owner's hands and the browser is on the desk, so the
  // outcome is announced on the glass too. Held briefly: the redirected page
  // reload republishes the prompt, and the next side takes the screen back.
  calibrationResultSide_ = side;
  calibrationResultSaved_ = refusal == nullptr;
  calibrationResultAt_ = loopNow_;
  server_.sendHeader("Location",
                     refusal ? panel + noticeParam + refusal + anchor
                             : panel + anchor);
  server_.send(303);
}

// The capture without a button: while the panel is asking for a side, a face
// that side could be, held steady for CALIBRATION_HOLD_MS, is captured here
// (calibrationHoldStep() in CoreSides.h, host-tested). Only a capture that
// would be accepted is held for, so this never stores a refusal; the face a
// different side already took is reported instead, for the glass and the
// panel to say so. The outcome is announced as a button press's is, and the
// prompt moves to the next side at once, so the glass names it before the
// page has reloaded.
void Connectivity::updateCalibrationHold(uint32_t now) {
  const uint8_t side =
      calibrationSide_ != 0 && !elapsedMs(now, calibrationSeenAt_, CALIBRATION_PROMPT_MS)
          ? calibrationSide_
          : 0;
  const bool steady = hardware_->currentAxisStable();
  const int8_t axis = hardware_->currentDominantAxis();
  calibrationTaken_ = side != 0 && steady && sideAxisPlausible(side, axis) &&
                      config_->axisTakenByOther(side, axis);
  const bool acceptable = side != 0 && sideAxisPlausible(side, axis) && !calibrationTaken_;
  if (!calibrationHoldStep(calibrationHold_, side, steady, axis, acceptable, now)) return;
  const SideCapture outcome = config_->captureSideCalibration(side, axis);
  calibrationResultSide_ = side;
  calibrationResultSaved_ = outcome == SideCapture::Saved;
  calibrationResultAt_ = now;
  Log.printf("[calibration] side %u held on axis %d: %s\n", static_cast<unsigned>(side),
             static_cast<int>(axis), calibrationResultSaved_ ? "saved" : "not saved");
  if (calibrationResultSaved_) {
    noteCalibrationPrompt(nextCalibrationSide(config_->calibrationMask()));
  }
}

// Side 0 clears the prompt rather than refreshing it, which is what a finished
// sequence or a page that has moved on sends: the screen leaves calibration on
// the same pass instead of waiting out the timeout.
void Connectivity::noteCalibrationPrompt(uint8_t side) {
  calibrationSide_ = side;
  calibrationSeenAt_ = loopNow_;
}

CalibrationPrompt Connectivity::calibrationPrompt(uint32_t now) const {
  CalibrationPrompt prompt;
  if (calibrationSide_ != 0 &&
      !elapsedMs(now, calibrationSeenAt_, CALIBRATION_PROMPT_MS)) {
    prompt.side = calibrationSide_;
  }
  if (calibrationResultSide_ != 0 &&
      !elapsedMs(now, calibrationResultAt_, CALIBRATION_RESULT_MS)) {
    prompt.resultSide = calibrationResultSide_;
    prompt.resultSaved = calibrationResultSaved_;
  }
  if (prompt.side != 0 && calibrationHold_.side == prompt.side) {
    prompt.held = calibrationHoldFill(calibrationHold_, now);
  }
  prompt.taken = prompt.side != 0 && calibrationTaken_;
  return prompt;
}

// The guided panel polls this so its status line tracks the cube in the hand
// rather than the reading taken when the page was built. Deliberately plain
// text: "steady|moving" plus the same resting-face word the panel prints, so
// the page and the firmware cannot describe a face differently.
void Connectivity::handleOrientation() {
  if (!authenticated()) return requireLogin();
  // The side rides along on the poll so the screen keeps naming the face the
  // page is asking for, without a second timer to keep the two in step.
  noteCalibrationPrompt(boundedArg(server_, "side", 0, 1, POMO_SIDES));
  // Then how many sides are captured, so a page can see that the cube
  // captured one by itself and reload onto the next, and what the hold is
  // doing: holding, taken (another side has this face), or waiting.
  String reply = hardware_->currentAxisStable() ? "steady " : "moving ";
  reply += restingFaceText(hardware_->currentDominantAxis(), config_->baseAxis());
  reply += " ";
  reply += String(calibrationCaptured(config_->calibrationMask()));
  reply += calibrationTaken_ ? " taken"
           : calibrationHold_.side != 0 ? " holding"
                                        : " waiting";
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "text/plain", reply);
}
