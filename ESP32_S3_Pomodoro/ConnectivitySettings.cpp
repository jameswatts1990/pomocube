// Settings at /config, and the saves behind it and behind the Wi-Fi card.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "Theme.h"

#include <string.h>
#include <time.h>

void Connectivity::handleConfig() {
  if (!authenticated()) return requireLogin();
  const DeviceConfig& c = config_->data();
  String body = "<main><div class='page-intro'>"
                "<h1>How the cube behaves.</h1><p class='lede'>Each group says how "
                "it is set now. Open one to change it; one Save keeps them all. "
                "Sides are on <a href='/sides'>Sides</a>, Wi-Fi and the PIN on "
                "<a href='/status'>Device</a>.</p></div>";
  // Saving used to redirect here with nothing to show for it, so a form that
  // reached the cube and a form that did not looked identical.
  const String saved = server_.arg("saved");
  if (saved == "fail") {
    body += "<p class='error' role='alert'>";
    body += saveNotice(saved);
    body += "</p>";
  } else if (saved == "1") {
    body += "<p class='cal-live ready' role='status'>Settings saved to the cube.</p>";
  } else if (saved == "nointerval") {
    // Saved, with one thing that will not do what the form appeared to promise.
    // The success register rather than the danger one: nothing was refused.
    body += "<p class='cal-live ready' role='status'>";
    body += saveNotice(saved);
    body += "</p>";
  }
  // Five folded groups rather than four long sections. The page carried some
  // thirty controls, each with a paragraph under it, and read as one wall: an
  // owner looking for the dark switch scrolled past the idle guard to find it.
  // Each group is now one row that says how it is set, in the order owners
  // come looking - how the glass looks first - and opens onto its controls.
  // A closed <details> still submits what is inside it, so one form and one
  // Save hold the lot, exactly as before.
  //
  // The form holds the page's cards rather than being one: framed, it drew a
  // card round every fold.
  body += "<form class='side-form' method='post' action='/save'>";

  // -------------------------------------------------------------------------
  // Appearance
  // -------------------------------------------------------------------------
  // How the glass and this app read in the room they are in: the appearance,
  // the size of the type, and what the clock looks like. Larger text moved
  // here from Screen and power, which is about light and battery, not words.
  {
    String state = c.ext.appearanceMode == APPEARANCE_FOLLOW_TIME
                       ? "Follows the time"
                   : appearanceDark(c) ? "Dark"
                                       : "Light";
    state += c.ext.clockFormat == CLOCK_FORMAT_12H ? ", 12-hour clock"
                                                   : ", 24-hour clock";
    if (c.ext.largerText) state += ", larger text";
    foldStart(body, "appearance", "Appearance", state, false);
  }
  // Light, Dark or Follow the time (1.9, E2), with the hour each starts. A
  // select rather than the sun-and-moon switch this used to be: a switch has
  // two ends, and the third answer is the one most owners want. The hours only
  // mean anything under Follow the time, and are kept while they do not.
  static const uint16_t APPEARANCE_VALUES[] = {APPEARANCE_LIGHT, APPEARANCE_DARK,
                                               APPEARANCE_FOLLOW_TIME};
  static const char* const APPEARANCE_NAMES[] = {"Light", "Dark",
                                                 "Follow the time"};
  body += durationSelect("Appearance", "appearance", c.ext.appearanceMode,
                         APPEARANCE_VALUES, APPEARANCE_NAMES, 3, "");
  body += timeField("Light from", "lightFrom", c.ext.lightFromMinute);
  body += timeField("Dark from", "darkFrom", c.ext.darkFromMinute);
  body += "<p class='muted'>For the cube's calm screens and this app. A running "
          "timer is always dark. Follow the time changes at those hours, and "
          "stays dark until the cube knows the time.</p>";
  // Larger text (A52), which Large names folded into. One switch for every
  // screen rather than one per screen: an owner who needs the larger face on
  // the timer needs it on the menu and the questions too.
  body += "<label><input type='checkbox' name='largerText'";
  if (c.ext.largerText) body += " checked";
  body += "> Larger text on the glass</label>"
          "<p class='muted'>Notes and buttons in the larger face, and the "
          "activity name above the time. Where a screen has no room for a "
          "second line it leaves it out; Help shows which.</p>";
  // Pip's moments outside its own view (PRODUCT_GUIDELINES.md, Cameos). Here
  // rather than on Screen and power: it is about what the glass shows, and it
  // costs no battery worth a setting of its own.
  body += "<label><input type='checkbox' name='buddyCameos'";
  if (!(c.buddyFlags & BUDDY_NO_CAMEOS)) body += " checked";
  body += "> Buddy cameos</label>"
          "<p class='muted'>Pip steps in for a moment when something happens - "
          "a Pomodoro finished, the cube held up, a break over - "
          "then hands back to the screen. Never longer than a second and a "
          "half; a tap skips it.</p>";
  // The day cameos (1.9, E1): the schema 22 bit beneath Buddy cameos, so the
  // owner can keep the moments of the cube and lose the moments of the day.
  body += "<label><input type='checkbox' name='dayCameos'";
  if (!(c.buddyFlags & BUDDY_NO_DAY_CAMEOS)) body += " checked";
  body += "> Pip notices the day</label>"
          "<p class='muted'>With Buddy cameos on, Pip also looks up when a "
          "side's daily target is met - once a day for each side - and hops "
          "when you earn a mark.</p>";
  // How a time and a date are written, here and on the glass (A39), and which
  // day a week starts on (A40). Beside the time zone because all four answer
  // the same question: what the cube's clock should look like where it lives.
  body += "<h3>Clock and calendar</h3>";
  body += timezoneField("Time zone", c.timezone);
  body += pairSelect("Clock", "clockFormat", c.ext.clockFormat,
                     "24-hour (13:05)", "12-hour (1:05 pm)");
  body += pairSelect("Dates", "dateOrder", c.ext.dateOrder,
                     "Day first (28 Dec)", "Month first (Dec 28)");
  body += pairSelect("Weeks start on", "weekStart", c.ext.weekStart, "Monday",
                     "Sunday");
  body += "<p class='muted'>For the glass, the history, the dashboard and the "
          "exports. The week start also sets the weekly chart and this week's "
          "figure.</p></div></details>";

  // -------------------------------------------------------------------------
  // Screen and battery
  // -------------------------------------------------------------------------
  const uint8_t power = matchPowerPreset(powerSettingsOf(c));
  {
    String state = power == PRESET_CUSTOM ? String("Custom")
                                          : String(POWER_PRESETS[power].name);
    state += c.deepSleepEnabled ? ", deep sleep on" : ", deep sleep off";
    foldStart(body, "screen", "Screen and battery", state, false);
  }
  ChoiceOption powerOptions[POWER_PRESET_COUNT];
  for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
    powerOptions[index] = {POWER_PRESETS[index].name,
                           POWER_PRESETS[index].effect};
  }
  // No runtime figure anywhere in this group, and that is not modesty. The
  // backlight is a small share of a budget the radio dominates (docs/HARDWARE_NOTES.md), and
  // the cube's own estimate is a measured slope that takes the better part of
  // half an hour to notice a change - so an hours figure printed beside a
  // choice would be quoting the load it had just replaced.
  body += choiceGroup("Brightness and dimming", "power", power, powerOptions,
                      POWER_PRESET_COUNT,
                      "Sets brightness, dimming and screen-off together. A "
                      "touch, a lift or a turn wakes the glass.");
  static const uint16_t LEVEL_VALUES[] = {TIMER_LEVEL_DIM, TIMER_LEVEL_QUARTER,
                                          TIMER_LEVEL_HALF, TIMER_LEVEL_FULL};
  static const char* const LEVEL_NAMES[] = {"Dims to the timer level",
                                            "Dims to a quarter", "Dims to half",
                                            "Stays at full brightness"};
  body += durationSelect("A running timer, once untouched", "timerLevel",
                         c.timerLevel, LEVEL_VALUES, LEVEL_NAMES, 4, "");
  // What each choice comes to on this cube's own figures (A53), since a
  // quarter or half of the active level never falls below the timer level:
  // on Balanced the first three are the same 30, and saying so is kinder than
  // letting the owner try each and see no change. 30 is the level the owner's
  // bench read at a glance across a desk (HARDWARE_TEST_PLAN.md 5.8).
  body += "<p class='muted'>On these settings they come to ";
  for (uint8_t level = TIMER_LEVEL_DIM; level <= TIMER_LEVEL_FULL; ++level) {
    body += String(timerDimTarget(level, c.activeBrightness, c.timerBrightness));
    body += level == TIMER_LEVEL_HALF ? " and "
            : level == TIMER_LEVEL_FULL ? ""
                                        : ", ";
  }
  body += " of 255. 30 reads at a glance across a desk. Brighter costs "
          "battery.</p>";
  body += "<label><input type='checkbox' name='deepSleep'";
  if (c.deepSleepEnabled) body += " checked";
  body += "> Deep sleep when idle</label>"
          "<p class='muted'>With no session open, the cube later goes off the "
          "network and this app stops answering until someone taps the glass. "
          "Never while a timer runs.</p>";
  // PRODUCT_GUIDELINES.md, On external power. Two answers rather than a box,
  // because "off" would read as the cube refusing the cable's power.
  static const uint16_t PLUGGED_VALUES[] = {0, 1};
  static const char* const PLUGGED_NAMES[] = {"Livelier", "Same as on battery"};
  body += durationSelect("When plugged in", "plugged",
                         (c.buddyFlags & BUDDY_SAME_ON_USB) ? 1 : 0,
                         PLUGGED_VALUES, PLUGGED_NAMES, 2, "");
  body += "<p class='muted'>On USB power Pip moves more smoothly, a running "
          "timer stays bright, the dashboard updates every two seconds and the "
          "cube never deep sleeps. The screen still goes off as set.</p>";
  // On by default, and only ever darkens a screen nobody is reading; the box
  // exists for the owner whose cube rides on a moving desk or a lap.
  body += "<label><input type='checkbox' name='travelQuiet'";
  if (c.ext.travelQuiet) body += " checked";
  body += "> Stay dark while carried</label>"
          "<p class='muted'>After a minute of movement with no session open, the "
          "glass stays off until the cube has rested a minute. A touch still "
          "wakes it.</p>";
  // Dimmer at night (1.9, E3). The board has no light sensor, so this is a
  // schedule: every level the cube sets is scaled inside the hours, a finish's
  // flashes too. Off on a new cube. nightScaledLevel() in CoreSettings.h.
  body += "<label><input type='checkbox' name='nightDim'";
  if (c.ext.nightBrightnessEnabled) body += " checked";
  body += "> Dimmer at night</label>";
  body += timeField("Night from", "nightStart", c.ext.nightStartMinute);
  body += timeField("Night until", "nightEnd", c.ext.nightEndMinute);
  static const uint16_t NIGHT_VALUES[] = {25, 50, 75};
  static const char* const NIGHT_NAMES[] = {"A quarter", "Half",
                                            "Three quarters"};
  body += durationSelect("At night, brightness is", "nightScale",
                         c.ext.nightScalePercent, NIGHT_VALUES, NIGHT_NAMES, 3,
                         "per cent");
  body += "<p class='muted'>Every level, and a finish flashes more softly. "
          "Needs the cube's clock.</p>";
  // The second half. See sendSplitPage(): this page is one of the two the heap
  // once could not find a single block for, and two halves never need one.
  String tail;
  tail += power == PRESET_CUSTOM
              ? "<details class='advanced' open><summary>Advanced</summary>"
              : "<details class='advanced'><summary>Advanced</summary>";
  // A labelled number field, one += at a time: see sendPage() and CLAUDE.md.
  auto numberField = [&tail](const char* label, const char* name, long min,
                             long max, long value) {
    tail += "<label>";
    tail += label;
    tail += "<input name='";
    tail += name;
    tail += "' type='number' min='";
    tail += String(min);
    tail += "' max='";
    tail += String(max);
    tail += "' step='1' value='";
    tail += String(value);
    tail += "'></label>";
  };
  numberField("Active brightness (10-255)", "activeBrightness", 10, 255,
              c.activeBrightness);
  tail += "<p class='muted'>While in use. The two below never exceed it.</p>";
  numberField("Standby brightness (1-50)", "standbyBrightness", 1, 50,
              c.standbyBrightness);
  tail += "<p class='muted'>The idle clock, once dimmed.</p>";
  numberField("Timer brightness (1-50)", "timerBrightness", 1, 50,
              c.timerBrightness);
  tail += "<p class='muted'>A timer left untouched, running, paused or finished.</p>";
  numberField("Dim the timer after (seconds)", "timerDimAfter", 15, 900,
              c.timerDimAfterSeconds);
  tail += "<p class='muted'>15 to 900.</p>";
  numberField("Dim after (seconds)", "dimAfter", 60, 86400, c.dimAfterSeconds);
  tail += "<p class='muted'>The idle clock. 60 to 86400.</p>";
  numberField("Switch the screen off after (seconds)", "screenOffAfter", 0,
              86400, c.screenOffAfterSeconds);
  tail += "<p class='muted'>0 never. Never sooner than <b>Dim after</b>; a running "
          "timer never switches off.</p>";
  numberField("Deep sleep after (seconds)", "sleepAfter",
              max(c.dimAfterSeconds, c.screenOffAfterSeconds), 604800,
              c.deepSleepAfterSeconds);
  // The server floor for this field is whatever "Dim after" and the off delay
  // were in the SAME submission, so a lowered value silently became one of
  // them. Stating the rule, and pinning min to the stored delays, makes the
  // clamp visible.
  tail += "<p class='muted'>Never sooner than the screen goes off. Up to 604800 "
          "(seven days).</p></details></div></details>";

  // -------------------------------------------------------------------------
  // Timers
  // -------------------------------------------------------------------------
  // How a timer starts, how a Pomodoro cycle runs, and how a finish asks for
  // an answer: the rhythm of a working session, on its own.
  {
    String state;
    if (c.longBreakEvery > 0) {
      state = "Long break every ";
      state += String(c.longBreakEvery);
    } else {
      state = "No long breaks";
    }
    foldStart(tail, "timers", "Timers", state, false);
  }
  static const uint16_t CYCLE_VALUES[] = {0, 2, 3, 4, 5, 6};
  static const char* const CYCLE_NAMES[] = {"Never", "Every 2 Pomodoros",
                                            "Every 3 Pomodoros", "Every 4 Pomodoros",
                                            "Every 5 Pomodoros", "Every 6 Pomodoros"};
  tail += durationSelect("Offer a long break", "longEvery", c.longBreakEvery,
                         CYCLE_VALUES, CYCLE_NAMES, 6, "Pomodoros");
  tail += "<label>Long break length (minutes)<input name='longMinutes' type='number' min='5' max='60' step='1' value='";
  tail += String(c.longBreakMinutes);
  tail += "'></label><p class='muted'>On that Pomodoro the finished face offers "
          "<b>Long break</b>; dots on the glass count the cycle.</p>";
  static const uint16_t HYPER_VALUES[] = {0, 60, 90, 120, 180};
  static const char* const HYPER_NAMES[] = {"Never", "1 hour", "90 minutes",
                                            "2 hours", "3 hours"};
  tail += durationSelect("Suggest stepping away after one unbroken timer of",
                         "hyperfocus", c.hyperfocusMinutes, HYPER_VALUES,
                         HYPER_NAMES, 5, "minutes");
  tail += "<p class='muted'>Once per timer, for timers with no end. Works with "
          "reminders off.</p>";
  // How an unanswered finish asks (A19, A43). Both bend the one curve in
  // finishCue(); one sentence each says what they change about it.
  tail += "<h3>When a timer finishes</h3><p class='muted'>The glass flashes, "
          "breathes for two minutes, then flashes once a minute until you "
          "answer it.</p><label><input type='checkbox' name='insistent'";
  if (c.ext.insistentFinish) tail += " checked";
  tail += "> Flash every minute from the start</label>"
          "<label><input type='checkbox' name='quietHours'";
  if (c.ext.quietHoursEnabled) tail += " checked";
  tail += "> Quiet hours</label>";
  tail += timeField("Quiet from", "quietStart", c.ext.quietStartMinute);
  tail += timeField("Quiet until", "quietEnd", c.ext.quietEndMinute);
  tail += "<p class='muted'>In quiet hours a finish flashes once, then waits "
          "dim. Needs the cube's clock.</p></div></details>";

  // -------------------------------------------------------------------------
  // Pausing and walking away
  // -------------------------------------------------------------------------
  // Every question the cube asks about a timer nobody is attending to, and
  // how readily it believes a turn: the fine-tuning of the rhythm above, which
  // most owners never need to open.
  {
    String state = "Resume within ";
    const uint16_t resume = c.resumeWindowSeconds;
    if (resume < 60) {
      state += String(resume);
      state += " seconds";
    } else {
      state += String(resume / 60);
      state += resume < 120 ? " minute" : " minutes";
    }
    foldStart(tail, "pausing", "Pausing and walking away", state, false);
  }
  static const uint16_t RESUME_VALUES[] = {60, 120, 300, 600, 1800};
  static const char* const RESUME_NAMES[] = {"1 minute", "2 minutes",
                                             "5 minutes", "10 minutes",
                                             "30 minutes"};
  tail += durationSelect("Pick a paused timer back up within", "resume",
                         c.resumeWindowSeconds, RESUME_VALUES, RESUME_NAMES, 5,
                         "seconds");
  tail += "<p class='muted'>Set back on the same side in this time, the timer "
          "carries on. Later, the cube asks first.</p>";
  static const uint16_t SWITCH_VALUES[] = {0, 10, 30, SWITCH_WAIT_NEVER};
  static const char* const SWITCH_NAMES[] = {"After the usual few seconds",
                                             "After 10 seconds", "After 30 seconds",
                                             "Only when I press Start"};
  tail += durationSelect("When a running timer is turned to another side, switch",
                         "switchWait", c.switchWaitSeconds, SWITCH_VALUES,
                         SWITCH_NAMES, 4, "seconds");
  tail += "<p class='muted'>That side counts in on the glass; a tap keeps the "
          "first timer, paused.</p>";
  // 30 and 45 for anyone who walks away often (A22); both sit inside
  // heldIdleGuardMinutes(), so the save path keeps them as chosen.
  static const uint16_t GUARD_VALUES[] = {0, 30, 45, 60, 90, 120, 240};
  static const char* const GUARD_NAMES[] = {"Never", "30 minutes", "45 minutes",
                                            "1 hour", "90 minutes", "2 hours",
                                            "4 hours"};
  tail += durationSelect("Ask whether an open timer is still in use after",
                         "idleGuard", c.idleGuardMinutes, GUARD_VALUES,
                         GUARD_NAMES, 7, "minutes");
  tail += "<p class='muted'>For timers with no end, after no touch or movement, "
          "so time you were away is not counted. <b>Yes</b> keeps it all; "
          "<b>End</b>, or no answer in ten minutes, keeps it up to when you were "
          "last seen.</p>";
  static const uint16_t IDLE_VALUES[] = {15, 30, 60, 120, 480};
  static const char* const IDLE_NAMES[] = {"15 minutes", "30 minutes", "1 hour",
                                           "2 hours", "8 hours"};
  tail += durationSelect("End an inactive session after", "sessionTimeout",
                         c.sessionInactivityMinutes, IDLE_VALUES, IDLE_NAMES, 5,
                         "minutes");
  tail += "<p class='muted'>Counts only while no timer is running. A running "
          "timer never ends on its own.</p>";
  // The two obscurest controls the page ever carried - one of them labelled in
  // milliseconds - are a named pair, and only the name is at this level.
  // Anyone who wants the numbers can still have them.
  const uint8_t desk = matchDeskPreset(deskSettingsOf(c));
  ChoiceOption deskOptions[DESK_PRESET_COUNT];
  for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
    deskOptions[index] = {DESK_PRESETS[index].name, DESK_PRESETS[index].effect};
  }
  tail += choiceGroup("How the cube reads the desk", "desk", desk, deskOptions,
                      DESK_PRESET_COUNT,
                      "How long the cube waits after it lands, and how still it "
                      "has to be, before a side counts as chosen.");
  tail += desk == PRESET_CUSTOM
              ? "<details class='advanced' open><summary>Advanced</summary>"
              : "<details class='advanced'><summary>Advanced</summary>";
  tail += "<label>Wait before a new side starts timing (seconds)<input name='provisional' type='number' min='2' max='60' step='1' value='";
  tail += String(c.provisionalSeconds);
  tail += "'></label><p class='muted'>2 to 60. So a face turned past does not "
          "start.</p><label>Hold still this long before a side counts as chosen "
          "(ms)<input name='stable' type='number' min='300' max='5000' step='50' value='";
  tail += String(c.stableOrientationMs);
  tail += "'></label><p class='muted'>300 to 5000. Raise it if a knock changes "
          "sides; lower it if turns feel slow.</p></details></div></details>";

  // -------------------------------------------------------------------------
  // Life support breaks
  // -------------------------------------------------------------------------
  // Open when the save just reported a reminder with no interval: the account
  // is about something inside it.
  appendLifeSupportFold(tail, saved == "nointerval");

  tail += "<button>Save settings</button></form>";
  tail += foldFromHashScript();
  tail += "</main>";
  sendSplitPage(200, "Settings", body, tail);
}

// The reminders, as a short list inside their fold, each with a dot of the
// colour the glass pulses in. Three of the four are the product's own; only
// the manual one has a name and a colour to choose. They were four cards with
// an accent bar, which inside a folded card would be a card inside a card.
void Connectivity::appendLifeSupportFold(String& out, bool open) const {
  const DeviceConfig& c = config_->data();
  // What each reminder is for, and what the cube will actually show - so the
  // owner recognises the face when it arrives rather than wondering what the
  // orange screen was.
  static const char* WHAT[LIFE_SUPPORT_KINDS] = {
      "Stand up and stretch.",
      "Drink some water.",
      "Look twenty feet away for twenty seconds.",
      "Your own words, in your own colour."};
  const uint8_t cadence = matchReminderCadenceOf(c);
  {
    String state;
    if (!c.lifeSupportEnabled) {
      state = "Off";
    } else {
      uint8_t armed = 0;
      for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
        if (c.lifeSupport[i].enabled && c.lifeSupport[i].intervalMinutes > 0) {
          ++armed;
        }
      }
      if (armed == 0) {
        state = "On, with no reminder ticked";
      } else {
        state = "On, ";
        state += String(armed);
        state += armed == 1 ? " reminder" : " reminders";
        state += ", ";
        state += cadence == PRESET_CUSTOM ? "own intervals"
                                          : REMINDER_CADENCES[cadence].name;
      }
    }
    foldStart(out, "reminders", "Reminders", state, open);
  }
  out += "<p class='muted'>A pulse of colour with an icon and a name over a "
         "running timer. They never pause or end it, and are not recorded. "
         "Intervals count tracked work, not the wall clock.</p>"
         "<label><input type='checkbox' name='lifeSupport'";
  if (c.lifeSupportEnabled) out += " checked";
  out += "> Enable reminders</label><p class='muted'>Also on the cube: "
         "hold the glass, then <b>Reminders</b>. Off keeps your intervals for "
         "next time.</p>";

  // The three product reminders as one rhythm. Their intervals were three
  // spinners an owner had to set against each other to get a day that made
  // sense; the manual one is not here because it is theirs, and a cadence that
  // wrote over the interval they chose for it would be taking something away.
  ChoiceOption cadenceOptions[REMINDER_CADENCE_COUNT];
  for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
    cadenceOptions[index] = {REMINDER_CADENCES[index].name,
                             REMINDER_CADENCES[index].effect};
  }
  out += choiceGroup("How often the first three arrive", "cadence", cadence,
                     cadenceOptions, REMINDER_CADENCE_COUNT,
                     "Sets their three intervals together. Your own reminder "
                     "keeps its own.");
  out += "<div class='reminders'>";
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    const LifeSupportKind kind = static_cast<LifeSupportKind>(i);
    const bool manual = kind == LifeSupportKind::Manual;
    const String n = String(i);
    const String title = manual ? String(c.manualLifeSupportName)
                                : String(lifeSupportName(kind));
    // Every control here exists four times over, so each carries the reminder
    // in its accessible name - the same reason the side cards do (DESIGN.md
    // 17). The visible word stays inside the spoken name so the two match.
    String aria = " aria-label='";
    aria += htmlEscape(title);
    aria += " ";
    const uint16_t ground = lifeSupportColour(kind, c.manualLifeSupportColour);
    out += "<div class='reminder' role='group' aria-labelledby='life";
    out += n;
    out += "-title' style='--side-accent:";
    out += colourHex(ground);
    // The reminder's own icon on its ground, where a side card has its dot:
    // the same art the glass and the setup cards draw, so the reminder looks
    // the same wherever it is named. Drawn from the saved colour, as the
    // glass will draw it - the swatch below shows a new pick before it is.
    out += "'><h3 id='life";
    out += n;
    out += "-title'><svg class='rem-mini' viewBox='0 0 56 62' aria-hidden='true'>"
           "<rect width='56' height='62' rx='15' fill='";
    out += colourHex(ground);
    out += "'/><g transform='translate(0 3) scale(.56)'>";
    appendLifeArt(out, i, ground, 's');
    out += "</g></svg>";
    out += htmlEscape(title);
    out += "</h3><p class='muted'>";
    out += WHAT[i];
    out += "</p><label><input type='checkbox' name='life";
    out += n;
    out += "'";
    if (c.lifeSupport[i].enabled) out += " checked";
    out += aria;
    out += "on'> On</label>";
    // The three product intervals are what the cadence above sets, so they sit
    // one disclosure down. The manual one is not in a cadence and ships at zero
    // - the single number in this group that must be set by hand - so it stays
    // where it can be seen.
    if (!manual) {
      out += cadence == PRESET_CUSTOM
                 ? "<details class='advanced' open><summary>Advanced</summary>"
                 : "<details class='advanced'><summary>Advanced</summary>";
    }
    out += "<label>Every (minutes of tracked work)<input type='number' min='";
    out += manual ? "0" : "1";
    out += "' max='";
    out += String(LIFE_SUPPORT_MAX_MINUTES);
    out += "' step='1' name='lifeMin";
    out += n;
    out += "'";
    out += aria;
    out += "interval in minutes' value='";
    out += String(c.lifeSupport[i].intervalMinutes);
    out += "'></label>";
    if (manual) {
      out += "<p class='muted'>0 to ";
      out += String(LIFE_SUPPORT_MAX_MINUTES);
      out += ". At 0 it stays quiet.</p><details class='advanced'>"
             "<summary>Name and colour</summary><label>Name<input maxlength='";
      out += String(LIFE_SUPPORT_NAME_SIZE - 1);
      out += "' name='manualName'";
      out += aria;
      out += "name' value='";
      out += htmlEscape(c.manualLifeSupportName);
      out += "'></label><p class='muted'>Up to ";
      out += String(LIFE_SUPPORT_NAME_SIZE - 1);
      out += " characters.</p><label>Colour<input type='color' name='manualColour'";
      out += aria;
      out += "colour' value='";
      out += colourHex(c.manualLifeSupportColour);
      out += "'></label><p class='muted'>A pale colour is darkened so the name "
             "stays readable; the swatch shows the result.</p></details>";
    } else {
      out += "<p class='muted'>1 to ";
      out += String(LIFE_SUPPORT_MAX_MINUTES);
      out += ".</p>";
      if (kind == LifeSupportKind::Screen) {
        out += "<label>Show for (seconds)<input type='number' min='";
        out += String(LIFE_SHOW_MIN_SECONDS);
        out += "' max='";
        out += String(LIFE_SHOW_MAX_SECONDS);
        out += "' step='1' name='screenShow'";
        out += aria;
        out += "display time in seconds' value='";
        out += String(c.ext.screenBreakShowSeconds);
        out += "'></label><p class='muted'>20 suits the 20-20-20 rule.</p>";
      }
      out += "</details>";
    }
    out += "</div>";
  }
  out += "</div>";

  // How long each stands, and the one mode that counts the wall clock. Both
  // are set once if ever, so they sit under one disclosure at the end rather
  // than between the switch and the reminders it governs.
  out += "<details class='advanced'><summary>More options</summary>"
         "<label>Show each reminder for (seconds)<input name='lifeShow' "
         "type='number' min='";
  out += String(LIFE_SHOW_MIN_SECONDS);
  out += "' max='";
  out += String(LIFE_SHOW_MAX_SECONDS);
  out += "' step='1' value='";
  out += String(c.lifeSupportShowSeconds);
  out += "'></label><p class='muted'>";
  out += String(LIFE_SHOW_MIN_SECONDS);
  out += " to ";
  out += String(LIFE_SHOW_MAX_SECONDS);
  out += ". A touch clears one early. The screen break has its own.</p>";
  // A63: opt-in, and bounded by the owner's working hours, which need the
  // cube's clock to mean anything.
  out += "<label><input type='checkbox' name='remindOutside'";
  if (c.ext.remindOutsideSessions) out += " checked";
  out += "> Remind me outside sessions too</label>";
  out += timeField("Working hours from", "workStart", c.ext.workdayStartMinute);
  out += timeField("Working hours until", "workEnd", c.ext.workdayEndMinute);
  out += "<p class='muted'>On the standby clock, in these hours, counting the "
         "wall clock rather than tracked work, even with the glass dark. Every "
         "day; needs the cube's clock. It keeps the cube out of deep sleep in "
         "these hours.</p></details></div></details>";
}

void Connectivity::handleSaveConfig() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();

  // Which control did the owner actually move?
  //
  // A collapsed <details> still submits the fields inside it, so the advanced
  // numbers always arrive whether or not anyone looked at them. Expanding a
  // preset and then reading those fields would mean a form where ONLY the
  // choice row changed was overruled by the values the row was meant to
  // replace - the choice would appear to do nothing.
  //
  // So the page renders the preset it resolved into a hidden <field>Was. A
  // posted value that differs from it is the owner moving the row, and the row
  // wins; when the two agree the row was not touched and the numbers underneath
  // are the intent. Deterministic, and right with script blocked - which the
  // disabled-when-closed alternative is not, since nothing would re-enable the
  // fields for someone who opened the block with no script to help them.
  const long powerWas = boundedArg(server_, "powerWas", PRESET_CUSTOM, 0, 255);
  const long power = boundedArg(server_, "power", PRESET_CUSTOM, 0, 255);
  const bool powerChosen = presetChosen(power, powerWas, POWER_PRESET_COUNT);
  if (powerChosen) applyPowerPreset(c, POWER_PRESETS[power]);

  const long deskWas = boundedArg(server_, "deskWas", PRESET_CUSTOM, 0, 255);
  const long desk = boundedArg(server_, "desk", PRESET_CUSTOM, 0, 255);
  const bool deskChosen = presetChosen(desk, deskWas, DESK_PRESET_COUNT);
  if (deskChosen) applyDeskPreset(c, DESK_PRESETS[desk]);

  const long cadenceWas =
      boundedArg(server_, "cadenceWas", PRESET_CUSTOM, 0, 255);
  const long cadence = boundedArg(server_, "cadence", PRESET_CUSTOM, 0, 255);
  const bool cadenceChosen =
      presetChosen(cadence, cadenceWas, REMINDER_CADENCE_COUNT);
  if (cadenceChosen) applyReminderCadence(c, REMINDER_CADENCES[cadence]);

  if (!deskChosen) {
    c.provisionalSeconds = boundedArg(server_, "provisional", c.provisionalSeconds, 2, 60);
    c.stableOrientationMs = boundedArg(server_, "stable", c.stableOrientationMs, 300, 5000);
  }
  c.resumeWindowSeconds = boundedArg(server_, "resume", c.resumeWindowSeconds, 30, 1800);
  c.sessionInactivityMinutes = boundedArg(
      server_, "sessionTimeout", c.sessionInactivityMinutes, 5, 1440);
  if (!powerChosen) {
    c.activeBrightness = boundedArg(server_, "activeBrightness", c.activeBrightness, 10, 255);
    c.standbyBrightness = boundedArg(server_, "standbyBrightness", c.standbyBrightness, 1, 50);
    c.timerBrightness = boundedArg(server_, "timerBrightness", c.timerBrightness, 1, 50);
    c.timerDimAfterSeconds = boundedArg(server_, "timerDimAfter", c.timerDimAfterSeconds, 15, 900);
    c.dimAfterSeconds = boundedArg(server_, "dimAfter", c.dimAfterSeconds, 60, 86400);
    // Zero is never; anything else is held to the dim delay just read, as
    // ConfigStore::validate() would hold it anyway.
    c.screenOffAfterSeconds = boundedArg(server_, "screenOffAfter",
                                         c.screenOffAfterSeconds, 0, 86400);
    if (c.screenOffAfterSeconds != 0 &&
        c.screenOffAfterSeconds < c.dimAfterSeconds) {
      c.screenOffAfterSeconds = c.dimAfterSeconds;
    }
    c.deepSleepAfterSeconds = boundedArg(
        server_, "sleepAfter", c.deepSleepAfterSeconds,
        max(c.dimAfterSeconds, c.screenOffAfterSeconds), 604800);
  }
  c.deepSleepEnabled = server_.hasArg("deepSleep");
  if (boundedArg(server_, "plugged", (c.buddyFlags & BUDDY_SAME_ON_USB) ? 1 : 0, 0, 1)) {
    c.buddyFlags |= BUDDY_SAME_ON_USB;
  } else {
    c.buddyFlags &= ~BUDDY_SAME_ON_USB;
  }
  c.ext.travelQuiet = server_.hasArg("travelQuiet");
  c.ext.nightBrightnessEnabled = server_.hasArg("nightDim");
  c.ext.nightStartMinute = parseMinuteOfDay(server_.arg("nightStart").c_str(),
                                            c.ext.nightStartMinute);
  c.ext.nightEndMinute = parseMinuteOfDay(server_.arg("nightEnd").c_str(),
                                          c.ext.nightEndMinute);
  c.ext.nightScalePercent = static_cast<uint8_t>(
      boundedArg(server_, "nightScale", c.ext.nightScalePercent,
                 NIGHT_SCALE_MIN_PERCENT, NIGHT_SCALE_MAX_PERCENT));
  c.timerLevel = boundedArg(server_, "timerLevel", c.timerLevel, TIMER_LEVEL_DIM,
                            TIMER_LEVEL_FULL);
  c.ext.largerText = server_.hasArg("largerText");
  if (server_.hasArg("buddyCameos")) {
    c.buddyFlags &= ~BUDDY_NO_CAMEOS;
  } else {
    c.buddyFlags |= BUDDY_NO_CAMEOS;
  }
  if (server_.hasArg("dayCameos")) {
    c.buddyFlags &= ~BUDDY_NO_DAY_CAMEOS;
  } else {
    c.buddyFlags |= BUDDY_NO_DAY_CAMEOS;
  }
  c.switchWaitSeconds = boundedArg(server_, "switchWait", c.switchWaitSeconds, 0,
                                   SWITCH_WAIT_NEVER);
  // ConfigStore::validate() has the final word on all four; these bounds only
  // keep an out-of-range post from reaching it.
  c.longBreakEvery = boundedArg(server_, "longEvery", c.longBreakEvery, 0, 8);
  c.longBreakMinutes = boundedArg(server_, "longMinutes", c.longBreakMinutes, 5, 60);
  c.idleGuardMinutes = boundedArg(server_, "idleGuard", c.idleGuardMinutes, 0, 480);
  c.hyperfocusMinutes = boundedArg(server_, "hyperfocus", c.hyperfocusMinutes, 0, 480);
  // An unchecked box posts nothing at all, so absence is the false value here -
  // the same reading the other checkboxes on this form get.
  // Absent keeps the stored choice, as for the clock below; validate() has
  // the last word on the mode and on both hours.
  c.ext.appearanceMode = static_cast<uint8_t>(
      boundedArg(server_, "appearance", c.ext.appearanceMode, APPEARANCE_LIGHT,
                 APPEARANCE_FOLLOW_TIME));
  c.ext.lightFromMinute = parseMinuteOfDay(server_.arg("lightFrom").c_str(),
                                           c.ext.lightFromMinute);
  c.ext.darkFromMinute = parseMinuteOfDay(server_.arg("darkFrom").c_str(),
                                          c.ext.darkFromMinute);
  // Absent keeps the stored choice: an older page posting without these
  // fields does not reset them. ConfigStore's validation is the final word.
  c.ext.clockFormat = static_cast<uint8_t>(
      boundedArg(server_, "clockFormat", c.ext.clockFormat, CLOCK_FORMAT_24H,
                 CLOCK_FORMAT_12H));
  c.ext.dateOrder = static_cast<uint8_t>(
      boundedArg(server_, "dateOrder", c.ext.dateOrder, DATE_ORDER_DAY_MONTH,
                 DATE_ORDER_MONTH_DAY));
  c.ext.weekStart = static_cast<uint8_t>(
      boundedArg(server_, "weekStart", c.ext.weekStart, WEEK_START_MONDAY,
                 WEEK_START_SUNDAY));
  c.lifeSupportEnabled = server_.hasArg("lifeSupport");
  c.lifeSupportShowSeconds =
      boundedArg(server_, "lifeShow", c.lifeSupportShowSeconds,
                 LIFE_SHOW_MIN_SECONDS, LIFE_SHOW_MAX_SECONDS);
  c.ext.screenBreakShowSeconds = static_cast<uint16_t>(
      boundedArg(server_, "screenShow", c.ext.screenBreakShowSeconds,
                 LIFE_SHOW_MIN_SECONDS, LIFE_SHOW_MAX_SECONDS));
  // The schema-19 finish and reminder settings. A malformed time leaves the
  // stored one where it was; validateExtendedSettings() has the last word on save.
  c.ext.insistentFinish = server_.hasArg("insistent");
  c.ext.quietHoursEnabled = server_.hasArg("quietHours");
  c.ext.quietStartMinute = parseMinuteOfDay(server_.arg("quietStart").c_str(),
                                            c.ext.quietStartMinute);
  c.ext.quietEndMinute = parseMinuteOfDay(server_.arg("quietEnd").c_str(),
                                          c.ext.quietEndMinute);
  c.ext.remindOutsideSessions = server_.hasArg("remindOutside");
  c.ext.workdayStartMinute = parseMinuteOfDay(server_.arg("workStart").c_str(),
                                              c.ext.workdayStartMinute);
  c.ext.workdayEndMinute = parseMinuteOfDay(server_.arg("workEnd").c_str(),
                                            c.ext.workdayEndMinute);
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    const String n = String(i);
    c.lifeSupport[i].enabled = server_.hasArg("life" + n);
    // The manual reminder's floor is zero, which is its "no interval yet"; the
    // three fixed ones cannot be unset that way, because their own checkbox is
    // how they are switched off and two ways to say it would be one too many.
    const long floor = static_cast<LifeSupportKind>(i) ==
                               LifeSupportKind::Manual
                           ? 0
                           : 1;
    // A chosen cadence has just written the three product intervals, so their
    // advanced fields are the stale ones this time. The manual reminder is
    // never in a cadence and is always read from its own field.
    const bool ownedByCadence =
        cadenceChosen && i < LIFE_SUPPORT_FIXED_KINDS;
    if (!ownedByCadence) {
      c.lifeSupport[i].intervalMinutes =
          boundedArg(server_, "lifeMin" + n, c.lifeSupport[i].intervalMinutes,
                     floor, LIFE_SUPPORT_MAX_MINUTES);
    }
  }
  String manualName = server_.arg("manualName");
  manualName.trim();
  if (manualName.length()) {
    strlcpy(c.manualLifeSupportName, manualName.c_str(),
            sizeof(c.manualLifeSupportName));
  }
  if (server_.hasArg("manualColour")) {
    // <input type=color> posts #rrggbb, read the same way the side colours are.
    // What is stored is then narrowed twice over - once to RGB565, once by
    // validate() darkening it until the icon and name can be read on it - and
    // the form shows back the result rather than the request.
    String value = server_.arg("manualColour");
    value.trim();
    const bool css = value.startsWith("#") && value.length() == 7;
    if (css) value.remove(0, 1);
    char* end = nullptr;
    const unsigned long parsed = strtoul(value.c_str(), &end, 16);
    if (end && *end == 0) {
      if (css) {
        c.manualLifeSupportColour =
            hex24ToRgb565(static_cast<uint32_t>(parsed));
      } else if (parsed <= 0xFFFF) {
        c.manualLifeSupportColour = static_cast<uint16_t>(parsed);
      }
    }
  }
  // A reminder ticked with no interval never fires, and a form that accepted
  // that in silence would look exactly like one that had switched it on
  // (DESIGN.md 16). Reported after the save rather than instead of it: the rest
  // of the form is valid and the tick itself is kept, so what is owed is an
  // account, not a refusal.
  const bool manualUnset =
      c.lifeSupport[lifeSupportIndex(LifeSupportKind::Manual)].enabled &&
      c.lifeSupport[lifeSupportIndex(LifeSupportKind::Manual)]
              .intervalMinutes == 0;
  const String timezone = timezoneFromForm(server_);
  if (timezone.length() > 0 && timezone.length() < sizeof(c.timezone)) {
    strlcpy(c.timezone, timezone.c_str(), sizeof(c.timezone));
    // Installed now rather than at the next NTP answer, which an offline cube
    // may never get.
    installTimezone();
  }
  // The result was previously discarded, so a form that reached RAM but never
  // reached NVS redirected to a page rendering the in-RAM struct - showing the
  // owner exactly what they typed, and losing all of it on the next boot. The
  // form is long enough that silently losing it is expensive.
  const bool stored = config_->save();
  hardware_->setBrightness(c.activeBrightness);
  ntpStarted_ = false;
  // A failed write outranks the note about the manual reminder: one of them
  // says the settings are not on the cube at all.
  const char* outcome = !stored ? "/config?saved=fail"
                        : manualUnset ? "/config?saved=nointerval"
                                      : "/config?saved=1";
  server_.sendHeader("Location", outcome);
  server_.send(303);
}

void Connectivity::handleSaveWifi() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  if (trial_ == WifiTrial::Running || changeTrialStartAt_ != 0) {
    server_.sendHeader("Location", "/status?wifi=busy#wifi");
    server_.send(303);
    return;
  }
  String ssid = server_.arg("ssid");
  ssid.trim();
  String password = server_.arg("password");
  // "Leave blank to keep current" is only safe while the network is the same
  // one. Moving to a different SSID on the old network's password produces a
  // cube that cannot associate, after a page that promised it would - so the
  // one combination that cannot work is refused instead of saved.
  const bool changingNetwork = ssid.length() && ssid != String(c.wifiSsid);
  if (changingNetwork && password.length() == 0) {
    String body =
        "<main><div class='page-intro'><h1>That network needs its password.</h1>"
        "<p class='lede'>Leaving the password blank keeps the one already "
        "stored, which belongs to <b>" + htmlEscape(c.wifiSsid) +
        "</b>. Enter the password for <b>" + htmlEscape(ssid) +
        "</b> and save again.</p></div>"
        "<p class='actions'><a class='button' href='/status'>Back to device</a></p></main>";
    server_.sendHeader("Cache-Control", "no-store");
    sendPage(200, "Wi-Fi not saved", body);
    return;
  }
  if (ssid.length() > 32 || password.length() > 64) {
    server_.sendHeader("Location", "/status?wifi=long#wifi");
    server_.send(303);
    return;
  }

  // Clearing the first network is the one change with nothing to try: the
  // cube goes back to its setup network, as it always has.
  if (ssid.length() == 0) {
    c.wifiSsid[0] = '\0';
    c.wifiPassword[0] = '\0';
    if (!config_->save()) {
      server_.sendHeader("Location", "/status?wifi=notsaved#wifi");
      server_.send(303);
      return;
    }
    // The setup AP is WPA2-PSK, so "rejoin the setup network" without its
    // password was a dead end: the only other place that password appears is
    // the cube's own menu, which this page never mentioned. The reader is
    // already signed in, so printing it here costs nothing they do not have.
    String body = "<main class='login'><h1>Wi-Fi cleared</h1>"
                  "<p>Normal Wi-Fi was cleared. Rejoin <b>" + htmlEscape(setupSsid_) +
                  "</b> using the password <b>" + htmlEscape(setupPassword()) +
                  "</b>, then open <b>http://192.168.4.1/</b>.</p>"
                  "<p class='muted'>The cube shows the same password under "
                  "<b>WiFi password</b> in its own menu — long-press the glass.</p></main>";
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("Connection", "close");
    sendPage(200, "Wi-Fi cleared", body);
    scheduleStationTransition(2500);
    return;
  }

  // What needs trying. A network whose name and password are both unchanged
  // needs nothing; anything new is joined before it replaces what is saved.
  NetworkCandidate tries[NETWORK_SLOTS];
  uint8_t tryCount = 0;
  if (changingNetwork || password.length() > 0) {
    NetworkCandidate& first = tries[tryCount++];
    first.slot = 1;
    strlcpy(first.ssid, ssid.c_str(), sizeof(first.ssid));
    strlcpy(first.password, password.length() ? password.c_str() : c.wifiPassword,
            sizeof(first.password));
  }
  bool removed = false;
  bool tooLong = false;
  for (uint8_t slot = 2; slot <= NETWORK_SLOTS; ++slot) {
    const String n = String(slot);
    if (!server_.hasArg("ssid" + n)) continue;
    String other = server_.arg("ssid" + n);
    other.trim();
    const String otherPassword = server_.arg("password" + n);
    char* savedSsid = networkSsid(c, slot);
    char* savedPassword = networkPassword(c, slot);
    const bool changing = other != String(savedSsid);
    if (other.length() == 0) {
      // Removing a network needs no trial.
      if (savedSsid[0] != '\0') removed = true;
      savedSsid[0] = '\0';
      savedPassword[0] = '\0';
    } else if (other.length() > 32 || otherPassword.length() > 64) {
      tooLong = true;
    } else if (changing || otherPassword.length() > 0) {
      NetworkCandidate& next = tries[tryCount++];
      next.slot = slot;
      strlcpy(next.ssid, other.c_str(), sizeof(next.ssid));
      // A different SSID on the old password cannot work, so a changed name
      // with no password is tried as an open network rather than on the
      // stored one.
      strlcpy(next.password,
              otherPassword.length() ? otherPassword.c_str()
                                     : (changing ? "" : savedPassword),
              sizeof(next.password));
    }
  }
  // The order is a preference, not a network: saved at once, nothing to try.
  bool reordered = false;
  if (server_.hasArg("orderset")) {
    const uint8_t order = server_.hasArg("slotorder") ? NETWORK_ORDER_BY_SLOT
                                                      : NETWORK_ORDER_LAST_SUCCESS;
    reordered = order != c.ext.networkJoinOrder;
    c.ext.networkJoinOrder = order;
  }
  if ((removed || reordered) && !config_->save()) {
    server_.sendHeader("Location", "/status?wifi=notsaved#wifi");
    server_.send(303);
    return;
  }
  if (tryCount == 0) {
    const char* code = tooLong     ? "/status?wifi=long#wifi"
                       : removed   ? "/status?wifi=cleared#wifi"
                       : reordered ? "/status?wifi=order#wifi"
                                   : "/status?wifi=same#wifi";
    server_.sendHeader("Location", code);
    server_.send(303);
    return;
  }

  const NetworkCandidate& lead = tries[0];
  queuedCount_ = 0;
  for (uint8_t i = 1; i < tryCount; ++i) queuedTrials_[queuedCount_++] = tries[i];
  lastChangeResult_ = WifiTrial::Idle;
  // The page goes out before the radio moves: the trial drops the network this
  // browser is on, and nothing could be sent after it.
  String body = "<main><div class='page-intro'>"
                "<h1>Trying <b>";
  body += htmlEscape(lead.ssid);
  body += "</b>.</h1><p class='lede'>The cube is joining it to make sure the "
          "password works. ";
  if (c.wifiSsid[0] != '\0') {
    body += "Until it does, <b>";
    body += htmlEscape(c.wifiSsid);
    body += "</b> stays saved, and the cube goes back to it if this one "
            "will not have it.";
  }
  body += "</p></div><p class='cal-live' id='trial-live' role='status' "
          "aria-live='polite'>Connecting…</p><p class='muted'>This page may "
          "lose the cube for up to half a minute for each network it tries. If the new "
          "network is a different one from this browser's, the cube stays on "
          "it once joined: move this device there and open <b>http://";
  body += hostname_;
  body += ".local/</b>, or the address under <b>WiFi status</b> in the cube's "
          "menu.</p><p class='actions'><a class='button' href='/status#wifi'>"
          "Back to device</a></p>"
          "<script>(function(){const live=document.getElementById('trial-live');"
          "let misses=0;async function tick(){try{"
          "const r=await fetch('/setup/network-check',{cache:'no-store'});"
          "if(!r.ok)throw 0;misses=0;const state=(await r.text()).trim();"
          "if(state==='ok'||state==='failed'||state==='idle'){location.href='/status?wifi='+state+'#wifi';return;}"
          "}catch(e){misses++;live.textContent=misses>20?"
          "'Lost contact with the cube. If it joined the new network, find it there; otherwise reload this page in a moment.'"
          ":'The cube is away trying the network. Waiting for it to come back…';}"
          "setTimeout(tick,1500);}setTimeout(tick,1500);})();</script></main>";
  server_.sendHeader("Cache-Control", "no-store");
  server_.sendHeader("Connection", "close");
  sendPage(200, "Trying Wi-Fi", body);
  // Started from the loop a moment later rather than here: dropping the
  // station inside the handler can cut the page off mid-send.
  changeTrial_ = lead;
  changeTrialStartAt_ = (loopNow_ + 1500) | 1;
}

String Connectivity::saveNotice(const String& code) {
  if (code == "nointerval") {
    // The save worked; what did not happen is the thing the tick appeared to
    // ask for. Both halves are said, in that order.
    return "Settings saved to the cube. The manual reminder is switched on but "
           "has no interval, so it will not run until you give it one.";
  }
  if (code == "nochange") {
    return "Nothing was changed. The confirmation has to be the word REGENERATE "
           "in capitals, on its own.";
  }
  if (code == "fail") {
    return "Those settings could not be stored on the cube. They are in use now "
           "but will be lost at the next restart, so try saving again.";
  }
  return String();
}
