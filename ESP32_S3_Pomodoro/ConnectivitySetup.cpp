// First-time setup at /setup: the steps, the Wi-Fi scan and the trial that
// proves a network before believing it, and the previews setup asks the glass for.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "DiagnosticLog.h"

#include <string.h>
#include <time.h>


// Setup's clock, date and week controls: Settings' own, with the browser's
// locale suggested over them as the time zone is. Suggested only while all
// three are still the factory's, so someone returning to step 1 after
// choosing keeps their choice. Silent where the browser cannot say: Firefox
// has no week information, so a short list of the regions whose calendars
// start on Sunday stands in for it, and a region outside both keeps Monday.
static String setupLocaleFields(const DeviceConfig& c) {
  String out;
  out.reserve(1500);
  out += pairSelect("Clock", "clockFormat", c.ext.clockFormat,
                    "24-hour (13:05)", "12-hour (1:05 pm)");
  out += pairSelect("Dates", "dateOrder", c.ext.dateOrder,
                    "Day first (28 Dec)", "Month first (Dec 28)");
  out += pairSelect("Weeks start on", "weekStart", c.ext.weekStart, "Monday",
                    "Sunday");
  const bool factory = c.ext.clockFormat == CLOCK_FORMAT_24H &&
                       c.ext.dateOrder == DATE_ORDER_DAY_MONTH &&
                       c.ext.weekStart == WEEK_START_MONDAY;
  if (!factory) return out;
  out += "<p class='muted' id='locale-hint' hidden></p>"
         "<script>(function(){try{"
         "const f=function(n){return document.querySelector('select[name='+n+']');};"
         "const lang=navigator.language||'en-GB';"
         "const cycle=new Intl.DateTimeFormat(lang,{hour:'numeric'}).resolvedOptions().hourCycle;"
         "const h12=cycle?(cycle==='h11'||cycle==='h12'):"
         "/[ap]m/i.test(new Date(2025,0,1,13).toLocaleTimeString(lang));"
         "const parts=new Intl.DateTimeFormat(lang,{month:'numeric',day:'numeric'}).formatToParts(new Date(2025,8,3));"
         "const types=parts.map(function(p){return p.type;});"
         "const monthFirst=types.indexOf('month')<types.indexOf('day');"
         "let first=0;try{const l=new Intl.Locale(lang);"
         "const w=l.getWeekInfo?l.getWeekInfo():l.weekInfo;if(w)first=w.firstDay;"
         "if(!first){const r=(l.maximize().region||'');"
         "first=' AG AS BD BR BS BT BZ CA CO DM DO ET GT GU HK HN ID IL IN JM JP KE KH KR LA MH MM MO MX MZ NI NP PA PE PH PK PR PT PY SA SG SV TH TT TW UM US VE VI WS YE ZA ZW '"
         ".indexOf(' '+r+' ')>=0?7:1;}}catch(e){}"
         "f('clockFormat').value=h12?'1':'0';"
         "f('dateOrder').value=monthFirst?'1':'0';"
         "if(first===7)f('weekStart').value='1';"
         "const hint=document.getElementById('locale-hint');"
         "hint.textContent='Clock, dates and week chosen from this browser\\u2019s "
         "language ('+lang+'). Change them if you write them another way.';"
         "hint.hidden=false;}catch(e){}})();</script>";
  return out;
}

// The name the time zone list gives a stored zone, for step 1's summary: the
// list's own label, so the summary and the field read the same.
static String timezoneLabel(const char* posix) {
  for (const TimezoneChoice& choice : TIMEZONE_CHOICES) {
    if (strcmp(posix, choice.posix) == 0) return String(choice.label);
  }
  return String("Custom");
}

void Connectivity::handleSetup() {
  if (!authenticated()) return requireLogin();
  if (config_->isSetupComplete()) {
    server_.sendHeader("Location", "/");
    server_.send(302);
    return;
  }

  const uint8_t step = boundedArg(server_, "step", 1, 1, SETUP_STEPS);
  // Practice belongs to its own step: Back, Skip and Continue all end it at
  // once rather than leaving the glass in practice for PRACTICE_KEEPALIVE_MS.
  if (step != SETUP_PRACTICE_STEP) practiceAsked_ = false;
  // The glass names the step the browser is on (renderBoot()), and drops a
  // preview sent from another step.
  setupStep_ = step;
  // The calibration prompt now outlives a lapsed poll by CALIBRATION_PROMPT_MS,
  // so a page that has left calibration ends it here: the practice waits for
  // the glass to leave calibration, and must not wait out the prompt.
  if (step != SETUP_CALIBRATION_STEP) noteCalibrationPrompt(0);
  // The checking and result screens replace the form, and a channel-hopping
  // scan while the radio is mid-association would only slow the verdict down.
  const bool checkingCredentials =
      step == SETUP_WIFI_STEP && server_.arg("checking") == "1" &&
      (trial_ == WifiTrial::Running || trial_ == WifiTrial::Passed);
  const bool shouldStartWifiScan = step == SETUP_WIFI_STEP && !checkingCredentials;
  const DeviceConfig& c = config_->data();
  String body = "<main class='setup'><p class='eyebrow'>First-time setup &nbsp;·&nbsp; Step ";
  body += String(step);
  body += " of ";
  body += String(SETUP_STEPS);
  body += "</p><div class='setup-progress' aria-label='Setup progress'>";
  for (uint8_t marker = 1; marker <= SETUP_STEPS; ++marker) {
    body += marker <= step ? "<span class='done'></span>" : "<span></span>";
  }
  body += "</div>";
  if (step > 1) {
    body += "<a class='back-link' href='/setup?step=" + String(step - 1) + "'>&larr; Back</a>";
  }
  if (checkingCredentials && trial_ == WifiTrial::Passed) {
    body += "<div class='page-intro'>"
            "<h1>The cube joined your Wi-Fi.</h1><p class='lede'>It switches to <b>" +
            htmlEscape(c.wifiSsid) +
            "</b> when setup finishes. Until then it stays on its setup "
            "network so you can carry on here.</p></div>"
            "<a class='button' href='/setup?step=2'>Continue &rarr;</a>";
  } else if (checkingCredentials) {
    body += "<div class='page-intro'>"
            "<h1>Trying your Wi-Fi.</h1><p class='lede'>The cube is joining <b>" +
            htmlEscape(c.wifiSsid) +
            "</b> to check the password.</p></div>"
            "<p class='cal-live' id='trial-live' role='status' aria-live='polite'>"
            "Connecting…</p>"
            // The soft-AP may follow the router's channel while this runs and
            // drop the phone watching it - see beginWifiTrial(). The verdict is
            // stored, so saying how to come back to it is enough.
            "<p class='muted'>This takes a few seconds. If your phone drops off <b>" +
            htmlEscape(setupSsid_) + "</b>, rejoin it and reload this page.</p>"
            "<p class='actions'><a class='button' href='/setup?step=1'>Enter different details</a></p>"
            "<script>(function(){const live=document.getElementById('trial-live');"
            "async function tick(){try{"
            "const r=await fetch('/setup/network-check',{cache:'no-store'});"
            "if(!r.ok)throw 0;const state=(await r.text()).trim();"
            "if(state==='ok'){location.href='/setup?step=2';return;}"
            "if(state==='failed'||state==='idle'){location.href='/setup?step=1';return;}"
            "}catch(e){live.textContent='Lost contact with the cube. Rejoin the setup network and reload this page.';return;}"
            "setTimeout(tick,1500);}setTimeout(tick,1500);})();</script>";
  } else if (step == SETUP_WIFI_STEP) {
    body += "<div class='page-intro'><h1>Connect to Wi-Fi.</h1><p class='lede'>Wi-Fi sets the clock and lets you open the dashboard from any device at home.</p></div>";
    // Rendering the form is what consumes a failed trial: the reason is shown
    // once, above the field it is about, and a later reload is a clean form
    // rather than a stale complaint.
    const String trialNotice = wifiTrialNotice(trial_);
    if (trialNotice.length()) {
      body += "<p class='error' role='alert'>" + trialNotice + "</p>";
      trial_ = WifiTrial::Idle;
    }
    body += "<form method='post' action='/setup/network'><label>Nearby Wi-Fi"
            "<select id='wifi-network' name='ssid' required>";
    if (c.wifiSsid[0] != '\0') {
      body += "<option value='" + htmlEscape(c.wifiSsid) + "' selected>" +
              htmlEscape(c.wifiSsid) + " · saved network</option>";
    } else {
      body += "<option value='' disabled selected>Detecting nearby networks…</option>";
    }
    body += "<option value='" + String(MANUAL_SSID_VALUE) +
            "'>Hidden or other network…</option></select></label>"
            "<div id='manual-network' hidden><label>Hidden network name<input id='manual-ssid' maxlength='32' name='manualSsid' autocomplete='off'></label></div>"
            "<label>Wi-Fi password<input type='password' maxlength='64' name='password'></label>";
    // Suggested from the browser only while setup has not finished: someone
    // returning to this step after choosing keeps their choice. The factory
    // zone is London, which was right for few owners and silently wrong for
    // the rest.
    // The four time and date settings, folded behind a summary that names each
    // one and shows what it looks like. They are filled in from the browser,
    // so most owners only need to check them, and four fields under a password
    // made the step read as six questions. A <details>, so the fold needs no
    // script and the fields inside still post while it is closed. The script
    // after it keeps the summary in step with the fields, including after the
    // browser's suggestions above have changed them, and opens the fold for a
    // custom zone, whose required input could not be reached while closed.
    body += "<details class='setup-locale' id='setup-locale'><summary>"
            "<span class='setup-locale-head'><b>Time and date</b>"
            "<span class='muted'>";
    // Said only when the browser is asked: the same factory conditions under
    // which timezoneField() and setupLocaleFields() suggest from it.
    const bool suggested = strcmp(c.timezone, FACTORY_TIMEZONE) == 0 ||
                           (c.ext.clockFormat == CLOCK_FORMAT_24H &&
                            c.ext.dateOrder == DATE_ORDER_DAY_MONTH &&
                            c.ext.weekStart == WEEK_START_MONDAY);
    body += suggested ? "Filled in from this browser. Check they look right."
                      : "As you chose them.";
    body += "</span></span><span class='setup-locale-rows'>";
    // Filled here from what is stored, so the summary reads before any script
    // runs; the script below then follows the fields.
    const char* const localeRow[4][2] = {
        {"Time zone", "timezone"},
        {"Clock", "clockFormat"},
        {"Dates", "dateOrder"},
        {"Weeks start on", "weekStart"}};
    const String localeNow[4] = {
        timezoneLabel(c.timezone),
        c.ext.clockFormat == CLOCK_FORMAT_24H ? "24-hour (13:05)" : "12-hour (1:05 pm)",
        c.ext.dateOrder == DATE_ORDER_DAY_MONTH ? "Day first (28 Dec)" : "Month first (Dec 28)",
        c.ext.weekStart == WEEK_START_MONDAY ? "Monday" : "Sunday"};
    for (uint8_t i = 0; i < 4; ++i) {
      body += "<span class='setup-locale-key'>";
      body += localeRow[i][0];
      body += "</span><span data-of='";
      body += localeRow[i][1];
      body += "'>";
      body += htmlEscape(localeNow[i]);
      body += "</span>";
    }
    body += "</span><span class='setup-locale-change'>Change any of these</span>"
            "</summary>";
    body += timezoneField("Time zone", c.timezone,
                          strcmp(c.timezone, FACTORY_TIMEZONE) == 0);
    body += setupLocaleFields(c);
    body += "</details>"
            "<script>(function(){const box=document.getElementById('setup-locale');"
            "if(!box)return;"
            "function fill(){box.querySelectorAll('[data-of]').forEach(function(v){"
            "const s=box.querySelector('select[name='+v.dataset.of+']');"
            "if(s&&s.selectedIndex>=0)v.textContent=s.options[s.selectedIndex].text;});"
            "const tz=box.querySelector('select[name=timezone]');"
            "if(tz&&tz.value==='";
    body += CUSTOM_TIMEZONE_VALUE;
    body += "')box.open=true;}"
            "box.addEventListener('change',fill);fill();})();</script>"
            // The recovery story - ten minutes of setup network, then a radio
            // that wakes every fifteen - used to be told here, under the
            // password field, before the owner had any reason to need it. It
            // is on Setup saved now, beside the address it is about, and in
            // Help.
            "<p class='muted'>If home Wi-Fi goes away later, the cube tells you "
            "how to fix it.</p>"
            "<button>Save and continue &rarr;</button></form>"
            "<script>(function(){const list=document.getElementById('wifi-network');"
            "const wrap=document.getElementById('manual-network');const manual=document.getElementById('manual-ssid');"
            "function sync(){const isManual=list.value==='" + String(MANUAL_SSID_VALUE) +
            "';wrap.hidden=!isManual;manual.required=isManual;}"
            // The scan lands two to four seconds after the page does, and it
            // used to replace every option in one assignment. Someone who did
            // not wait - picked "Hidden or other network" and started typing
            // their SSID - had the selection destroyed under them, sync() hid
            // the half-typed field, and the form then posted whichever
            // neighbour's network the browser had auto-selected. A control the
            // owner has already touched is left alone; otherwise the previous
            // selection is restored across the swap.
            "let touched=false;"
            "list.addEventListener('change',function(){touched=true;sync();});sync();"
            "async function poll(){try{const response=await fetch('/wifi-scan',{cache:'no-store'});"
            "if(response.status===200){"
            "if(!touched){const keep=list.value;list.innerHTML=await response.text();"
            "if(keep){const match=Array.from(list.options).find(function(o){return o.value===keep;});"
            "if(match)list.value=keep;}sync();}"
            "return;}}catch(error){}"
            "setTimeout(poll,1200);}poll();})();</script>";
  } else if (step == SETUP_HABITS_STEP) {
    // The cube's habits, met once here rather than found later on a settings
    // page nobody visits until something is wrong. Before the sides, because
    // the first answer is what the four side cards then show: an owner who
    // bills by the hour should meet the word Pomodoro only if they choose it.
    //
    // One step asking four things, against the rule that a step asks one. The
    // four are a single question - how should the cube behave while I work -
    // and each is answered with a glance at a row that is already right for
    // most people. Split across four pages, the wizard would be nine steps on a
    // phone that may drop off the setup network between any two of them.
    // PRODUCT_GUIDELINES "Local Configuration Website" records this.
    // "How the cube works", not "keeps time": the page asks how sides count,
    // whether the timer stays readable, screen against battery and which
    // reminders run, and only the first of those is timekeeping.
    body += "<div class='page-intro'><h1>How the cube works.</h1>"
            "<p class='lede'>Three questions about its habits, then the reminders "
            "you want. Each can be changed later.</p></div>"
            "<form method='post' action='/setup/preferences'>";
    // A11. Applied to all four sides on save, and each side's switch on the
    // next step can still change one. A mix - the factory sides are one - is
    // left unanswered rather than guessed, so the question is actually asked;
    // its third row keeps whatever the sides already say.
    uint8_t pomodoroSides = 0;
    for (uint8_t i = 0; i < 4; ++i) pomodoroSides += c.activities[i].pomodoro ? 1 : 0;
    const int8_t timing = pomodoroSides == 4 ? 0 : pomodoroSides == 0 ? 1 : -1;
    static const char* const TIMING_NAME[3] = {
        "Count down in Pomodoros", "Count up until I stop", "Some of each"};
    static const char* const TIMING_EFFECT[3] = {
        "A set length of work, then a break. The left figure.",
        "No target and no break: the time a side is down is the time it "
        "gets. Suits hours you bill or log. The right figure.",
        "Choose with the switch on each side, on the next step."};
    body += "<fieldset class='choice'><legend>Count down in Pomodoros, or count "
            "up until you stop?</legend>";
    body += setupTimerKinds();
    for (uint8_t index = 0; index < 3; ++index) {
      body += "<label><input type='radio' name='timing' value='";
      body += String(index);
      body += "' required";
      if (timing == static_cast<int8_t>(index)) body += " checked";
      body += "><b>";
      body += TIMING_NAME[index];
      body += "</b><span>";
      body += TIMING_EFFECT[index];
      body += "</span></label>";
    }
    body += "<p class='muted'>For all four sides. Each one can be changed on its "
            "own, on the next step or later on Sides.</p></fieldset>";
    // A20. The running-timer level, as a question rather than a select under
    // Settings: the owners who need it are the ones a dimmed timer reads as
    // off to, and they would not have gone looking. Yes is the full level;
    // the quarter and half levels stay a Settings refinement, and a cube
    // already on one of them is told so rather than shown a wrong answer.
    body += "<fieldset class='choice'><legend>Keep the timer readable across the "
            "room?</legend>"
            "<label><input type='radio' name='readable' value='1'";
    if (c.timerLevel == TIMER_LEVEL_FULL) body += " checked";
    body += "><b>Yes, keep it bright</b><span>A running timer stays at the "
            "screen&rsquo;s full brightness instead of dimming, so a glance "
            "from across the room finds it. Costs battery while it runs.</span>"
            "</label><label><input type='radio' name='readable' value='0'";
    if (c.timerLevel == TIMER_LEVEL_DIM) body += " checked";
    body += "><b>No, let it dim</b><span>Once untouched, the timer dims to the "
            "glow the screen choice below describes. Read it close up, or "
            "touch the cube to brighten it.</span></label>";
    if (c.timerLevel != TIMER_LEVEL_FULL && c.timerLevel != TIMER_LEVEL_DIM) {
      body += "<p class='muted'><b>Now:</b> dims to ";
      body += c.timerLevel == TIMER_LEVEL_HALF ? "half" : "a quarter";
      body += ", as set in Settings. Choosing either replaces it.</p>";
    }
    body += "</fieldset>";
    // A53. The same three presets Settings offers: setup asks for a
    // direction, and each row says what the glass looks like before what it
    // costs. The sentences are POWER_PRESETS', so Settings reads the same.
    const uint8_t setupPower = matchPowerPreset(powerSettingsOf(c));
    ChoiceOption setupPowerOptions[POWER_PRESET_COUNT];
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      setupPowerOptions[index] = {POWER_PRESETS[index].name,
                                  POWER_PRESETS[index].effect};
    }
    body += choiceGroup("Screen and battery", "power", setupPower,
                        setupPowerOptions, POWER_PRESET_COUNT,
                        "A timer kept readable above stays bright whichever "
                        "you choose; the rest still applies.");
    body += "<h2 class='setup-h2'>Reminders</h2><p class='muted'>Switch one on "
            "and the cube shows it, as it will look over your timer.</p>";
    body += setupReminders();
    body += "<button>Save and continue &rarr;</button></form>";
    // The glass shows the answer as it is chosen (handleSetupPreview()):
    // side 1, counting the way the row just picked says. Fire and forget - a
    // phone that has dropped off the setup network loses only the preview.
    // A reminder switched on pulses once on the glass. Only on, never off -
    // switching one off is not something to see - and a quarter second after
    // the last switch, as the sides step waits after the last keystroke, so a run of
    // quick toggles shows one pulse rather than a queue of them.
    body += "<script>(function(){"
            "function post(o){fetch('/setup/preview',{method:'POST',body:new URLSearchParams(o)})"
            ".catch(function(){});}"
            "document.querySelectorAll('input[name=timing]').forEach(function(r){"
            "r.addEventListener('change',function(){post({step:'2',side:'1',timing:r.value});});});"
            "let timer=0;"
            "document.querySelectorAll('input[type=checkbox][name^=life]').forEach(function(c){"
            "const m=/^life(\\d)$/.exec(c.name);if(!m)return;"
            "c.addEventListener('change',function(){clearTimeout(timer);if(!c.checked)return;"
            "timer=setTimeout(function(){post({step:'2',reminder:m[1]});},250);});});"
            "})();</script>";
  } else if (step == SETUP_SIDES_STEP) {
    body += "<div class='page-intro'><h1>Choose what each side times.</h1><p class='lede'>Name up to four activities. Colours, goals and timing can all be changed later on Sides.</p></div>"
            "<p class='muted kinds-intro'>Each side starts as you answered on the last step. The switch on its card changes that side on its own. The cube shows the side you are editing.</p>";
    // An example to start from (SIDE_PERSONAS in CoreLogic.h). With script the
    // choice fills the cards in place, leaving minutes and anything else typed
    // alone; without it the button asks for this step again with the persona,
    // and the cards below are drawn from it. Either way nothing is saved until
    // the form below is, and side 5 stays the break whichever is chosen.
    const long personaArg = server_.hasArg("persona")
        ? boundedArg(server_, "persona", 0, 0, SIDE_PERSONA_COUNT) : 0;
    const SidePersona* persona =
        personaArg > 0 ? &SIDE_PERSONAS[personaArg - 1] : nullptr;
    // Back to this step, not the next: the persona fills the cards below.
    body += "<form class='setup-persona' method='get' action='/setup'>"
            "<input type='hidden' name='step' value='";
    body += String(SETUP_SIDES_STEP);
    body += "'>"
            "<label>Start from a template<select name='persona'>"
            "<option value='0'>Choose who the cube is for</option>";
    for (uint8_t p = 0; p < SIDE_PERSONA_COUNT; ++p) {
      body += "<option value='";
      body += String(p + 1);
      body += "' data-sides='";
      for (uint8_t i = 0; i < POMO_ACTIVITY_SIDES; ++i) {
        if (i) body += "|";
        body += SIDE_PERSONAS[p].sides[i];
      }
      body += "' data-pomo='";
      for (uint8_t i = 0; i < POMO_ACTIVITY_SIDES; ++i) {
        body += personaSideIsPomodoro(SIDE_PERSONAS[p], i) ? "1" : "0";
      }
      body += "'";
      if (persona == &SIDE_PERSONAS[p]) body += " selected";
      body += ">";
      body += SIDE_PERSONAS[p].name;
      body += ": ";
      body += SIDE_PERSONAS[p].sides[0];
      for (uint8_t i = 1; i < POMO_ACTIVITY_SIDES; ++i) {
        body += i + 1 == POMO_ACTIVITY_SIDES ? " and " : ", ";
        body += SIDE_PERSONAS[p].sides[i];
      }
      body += "</option>";
    }
    body += "</select></label><button class='secondary persona-use'>Use these names</button>"
            "<p class='muted'>Fills the four names below, each as a Pomodoro or a "
            "timer that counts up. Side 5 stays your break. Change any of them "
            "before you save.</p></form>";
    body += "<form class='setup-sides' method='post' action='/setup/activities'>";
    for (uint8_t i = 0; i < 4; ++i) {
      const ActivityConfig& a = c.activities[i];
      const String n = String(i + 1);
      const char* const sideName = persona ? persona->sides[i] : a.name;
      const bool sidePomodoro = persona ? personaSideIsPomodoro(*persona, i) : a.pomodoro;
      // The Pomodoro switch sits in the card's header because it decides what
      // the rest of the card means. It is the appearance switch's markup - a
      // real checkbox, so it posts pomoN as it always did and needs no script.
      body += "<section class='activity-card side-" + n + "' style='--side-accent:" +
              colourHex(a.colour) + "'><div class='side-head'><span class='side-chip'>" + n +
              "</span><div class='side-title'><h2>Side " + n + "</h2><span class='muted'>" +
              sideDescription(i + 1) + "</span></div>"
              "<label class='ap-row side-switch'>Pomodoro<input type='checkbox' role='switch' name='pomo" + n + "'" +
              (sidePomodoro ? " checked" : "") +
              "><span class='ap-track' aria-hidden='true'><span class='ap-knob'></span></span></label></div>"
              "<label>Activity name<input maxlength='24' name='name" + n + "' value='" + htmlEscape(sideName) + "'></label>"
              // Hidden rather than disabled for a timer: a disabled field is
              // not submitted, and the side would lose its minutes if it were
              // made a Pomodoro again.
              "<div class='pomo-only minutes-row'><label>Work minutes<input type='number' inputmode='numeric' min='1' max='240' name='work" + n + "' value='" + String(a.workMinutes) + "'></label>"
              "<label>Break minutes<input type='number' inputmode='numeric' min='1' max='120' name='break" + n + "' value='" + String(a.breakMinutes) + "'></label></div>"
              "<p class='muted pomo-off'>Counts up, with no target or break.</p></section>";
    }
    body += "<button>Save and continue &rarr;</button></form>";
    // The side being edited, on the glass, in its own colour and as it would
    // count: the card the owner is typing into is the side they see running.
    // Sent a quarter second after the last keystroke rather than on each.
    body += "<script>(function(){const form=document.querySelector('.setup-sides');"
            "if(!form)return;let timer=0;"
            "function send(n){const v=function(k){const e=form.elements[k+n];return e?e:null;};"
            "const name=v('name'),pomo=v('pomo'),work=v('work');"
            "const body=new URLSearchParams({step:'3',side:n,timing:'3',"
            "name:name?name.value:'',pomo:pomo&&pomo.checked?'1':'0',work:work?work.value:''});"
            "fetch('/setup/preview',{method:'POST',body:body}).catch(function(){});}"
            "function later(e){const m=/(\\d)$/.exec(e.target.name||'');if(!m)return;"
            "clearTimeout(timer);timer=setTimeout(function(){send(m[1]);},250);}"
            "form.addEventListener('input',later);form.addEventListener('change',later);"
            "form.addEventListener('focusin',later);"
            // The persona picker, filled in place: the names and Pomodoro
            // switches change, the minutes and the page do not, and the glass previews
            // side 1 as it now reads.
            "const pick=document.querySelector('.setup-persona select');"
            "const use=document.querySelector('.persona-use');"
            "if(pick&&use){use.style.display='none';pick.addEventListener('change',function(){"
            "const o=pick.options[pick.selectedIndex];const sides=(o.dataset.sides||'').split('|');"
            "const kinds=o.dataset.pomo||'';"
            "if(sides.length!==4||kinds.length!==4)return;sides.forEach(function(name,i){"
            "const n=form.elements['name'+(i+1)],p=form.elements['pomo'+(i+1)];"
            "if(n)n.value=name;if(p)p.checked=kinds[i]==='1';});send('1');});}"
            "})();</script>";
  } else if (step == SETUP_CALIBRATION_STEP) {
    body += "<div class='page-intro'><h1>Show the cube which side is which.</h1><p class='lede'>Put each numbered side on the desk when asked. There are five.</p></div>";
    noteCalibrationPrompt(nextCalibrationSide(config_->calibrationMask()));
    const bool allCaptured = (config_->calibrationMask() & 0x1F) == 0x1F;
    // The way out sits above the captures, not after them: someone who cannot
    // teach the cube now - no desk, no time, an enclosure that already matches
    // the reference mounting - should find that out before reading five steps
    // rather than after. It was a full-width danger button, which made a
    // warning the first thing on a step that had not yet been explained. It is
    // a line now, and the line carries the consequence in words - the factory
    // map is an assumption, and every side may read wrong until they come back
    // and capture them - which is what the danger fill was standing in for.
    if (!allCaptured) {
      body += "<form class='cal-skip' method='post' action='/calibrate'>"
              "<input type='hidden' name='setup' value='1'>"
              "<input type='hidden' name='defaults' value='1'>"
              "Can&rsquo;t do this now? <button class='link-button'>Skip and use "
              "the standard layout</button>. The sides may read wrong until you "
              "capture them on Sides.</form>";
    }
    body += calibrationPanel(true, calibrationNotice(server_.arg("cal")));
    if (allCaptured) {
      body += "<a class='button' href='/setup?step=5'>Continue &rarr;</a>";
    } else {
      body += "<p class='muted'>Continue appears after all five.</p>";
    }
  } else {
    // SETUP_PRACTICE_STEP, the last: a link past it is bounded here.
    body += practiceStep();
  }
  body += "</main>";
  sendPage(200, "First-time setup", body);
  // Start after send(): initiating the channel-hopping scan before the HTTP
  // response is written makes the first setup page feel unnecessarily slow.
  if (shouldStartWifiScan) beginWifiScan();
}

void Connectivity::handleWifiScan() {
  if (!authenticated()) return requireLogin();
  const int result = WiFi.scanComplete();
  if (result == WIFI_SCAN_RUNNING) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(202, "text/plain", "Scanning");
    return;
  }
  if (result == WIFI_SCAN_FAILED) {
    beginWifiScan();
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(202, "text/plain", "Scanning");
    return;
  }

  const String options = wifiScanOptions();
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "text/html", options);
  Log.printf("[network] Wi-Fi scan returned %d result(s)\n", result);
  WiFi.scanDelete();
}

// A refusal inside first-time setup used to be answered with a bare text/plain
// body: no styling, no navigation, and no way back into a sequence the owner
// was halfway through. Every one of them now comes back as the page they were
// on, with the reason above the step and the step still reachable.
String Connectivity::setupFailurePage(const String& heading, const String& detail,
                                      const String& backHref,
                                      const String& backLabel) {
  return "<main><div class='page-intro'><h1>" +
         htmlEscape(heading) + "</h1></div><p class='error' role='alert'>" +
         htmlEscape(detail) + "</p><p class='actions'><a class='button' href='" +
         backHref + "'>" + htmlEscape(backLabel) + "</a></p></main>";
}

// ---------------------------------------------------------------------------
// Trying the credentials before believing them
// ---------------------------------------------------------------------------
// Setup used to write the network and password to NVS, walk the owner through
// three more steps, and then assert on the final page that the cube "will
// connect" - having never once attempted it. A mistyped password surfaced
// minutes later as a cube that simply never appeared on the network, with the
// phone already moved back to home Wi-Fi and nothing to correct it from.
//
// HARDWARE NOTE, and it is why this tears the station down again the moment it
// has a verdict: an ESP32 soft-AP cannot hold a channel independently of a
// connected station, so raising STA can move the setup AP onto the router's
// channel and drop the phone that is watching this page. The verdict is
// therefore STORED rather than only streamed - reloading the checking page
// after a reconnect shows the answer - and the station is dropped as soon as it
// has been read, so steps 3 to 5 run on the access point exactly as before.
// This needs confirming on a physical board.
void Connectivity::beginWifiTrial() {
  if (config_->data().wifiSsid[0] == '\0') return;
  trial_ = WifiTrial::Running;
  trialStartedAt_ = loopNow_;
  trialDisconnected_ = false;
  trialDisconnectReason_ = 0;
  Log.print("[network] trialling credentials for ");
  Log.hide(config_->data().wifiSsid, "<network>");
  Log.println();
  connectStation();
}

// A network changed from the Device page, tried before it is believed. The old
// network stays saved - and is rejoined - unless the new one is actually
// joined, so a mistyped password no longer strands a cube that was working.
void Connectivity::beginChangeTrial(const NetworkCandidate& candidate) {
  changeTrial_ = candidate;
  trial_ = WifiTrial::Running;
  trialStartedAt_ = loopNow_;
  trialDisconnected_ = false;
  trialDisconnectReason_ = 0;
  Log.print("[network] trying ");
  Log.hide(candidate.ssid, "<network>");
  Log.printf(" as network %u before saving it\n",
             static_cast<unsigned>(candidate.slot));
  WiFi.disconnect();
  const wifi_mode_t currentMode = WiFi.getMode();
  const wifi_mode_t requiredMode =
      static_cast<wifi_mode_t>(currentMode | WIFI_MODE_STA);
  if (currentMode != requiredMode) WiFi.mode(requiredMode);
  connectStationTo(candidate.ssid, candidate.password);
}

void Connectivity::finishWifiTrial(WifiTrial result) {
  trial_ = result;
  if (result == WifiTrial::Passed) trialIp_ = WiFi.localIP().toString();
  if (changeTrial_.slot != 0) {
    const NetworkCandidate tried = changeTrial_;
    changeTrial_ = NetworkCandidate{};
    lastChange_ = tried;
    lastChange_.password[0] = '\0';
    lastChangeResult_ = result;
    bool stayOnIt = false;
    if (result == WifiTrial::Passed && tried.slot >= 1 && tried.slot <= NETWORK_SLOTS) {
      DeviceConfig& c = config_->data();
      strlcpy(networkSsid(c, tried.slot), tried.ssid, SSID_SIZE);
      strlcpy(networkPassword(c, tried.slot), tried.password, WIFI_PASSWORD_SIZE);
      // The cube stays on the network it has just joined when that is the one
      // its order would ask first anyway: network 1 by slot, or any network
      // when the last one joined leads. Otherwise it goes back to the top.
      stayOnIt = tried.slot == 1 ||
                 c.ext.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS;
      if (stayOnIt) c.ext.lastJoinedNetwork = tried.slot;
      if (!config_->save()) {
        // Joined, but not stored: it works until the next restart. Said on
        // the Device page rather than hidden behind "saved".
        lastChangeResult_ = WifiTrial::Failed;
        Log.println("[network] new network joined but could not be stored");
      }
    }
    Log.print("[network] change trial of ");
    Log.hide(tried.ssid, "<network>");
    Log.printf(" -> %d\n", static_cast<int>(result));
    // The trial owned the radio; the lifecycle takes it back from here.
    trial_ = WifiTrial::Idle;
    if (queuedCount_ > 0) {
      const NetworkCandidate next = queuedTrials_[0];
      for (uint8_t i = 1; i < queuedCount_; ++i) queuedTrials_[i - 1] = queuedTrials_[i];
      --queuedCount_;
      queuedTrials_[queuedCount_] = NetworkCandidate{};
      beginChangeTrial(next);
      return;
    }
    if (result == WifiTrial::Passed) {
      // A network that works has been saved, so the setup network has done
      // its job; the saved networks are tried from here, with that one among
      // them. While the phone stays joined an ordinary window still holds
      // them back, for the reason homeRetryAllowed() gives.
      setupOnly_ = false;
      homeRetriesPaused_ = false;
      WiFi.setAutoReconnect(true);
    }
    if (!stayOnIt && result != WifiTrial::Passed &&
        (setupOnly_ || homeRetriesPaused_)) {
      // A failed try from the setup network's own pages: the phone is still
      // there to try another, so the station goes back to being held.
      holdStation();
    } else if (!stayOnIt) {
      WiFi.disconnect();
      beginStationAttempt(loopNow_);
    } else {
      // Already joined, on the network the order now leads with: the attempt
      // is recorded as begun here rather than started again, which would drop
      // the association the trial has just made.
      loadJoinOrder();
      attemptStartedAt_ = loopNow_;
      stageStartedAt_ = loopNow_;
      stageIndex_ = 0;
      stagesNotFound_ = 0;
      attemptNetwork_ = tried.slot;
    }
    return;
  }
  // Stop the attempt and take the station bit away again. The core retries a
  // failed association on its own, so without this a wrong password would keep
  // the radio cycling underneath the rest of setup.
  WiFi.disconnect();
  if (!config_->isSetupComplete()) {
    WiFi.mode(WIFI_AP);
  }
  applyRadioPowerPolicy();
  // Put the lifecycle back exactly where it was before the trial, so the
  // "onboarding finished without a browser callback" path in
  // updateNetworkLifecycle() still recognises that no attempt has been made.
  lastWifiAttempt_ = 0;
  Log.printf("[network] credential trial -> %d\n", static_cast<int>(result));
}

void Connectivity::updateWifiTrial(uint32_t now) {
  if (changeTrialStartAt_ != 0 &&
      static_cast<int32_t>(now - changeTrialStartAt_) >= 0) {
    changeTrialStartAt_ = 0;
    beginChangeTrial(changeTrial_);
    return;
  }
  if (trial_ != WifiTrial::Running) return;
  // Joined to the network being tried, not still holding the one it left: the
  // driver can report the old association for a pass after the disconnect.
  const char* expected =
      changeTrial_.slot != 0 ? changeTrial_.ssid : config_->data().wifiSsid;
  if (wifiConnected() && WiFi.SSID() == expected) {
    finishWifiTrial(WifiTrial::Passed);
    return;
  }
  if (trialDisconnected_) {
    trialDisconnected_ = false;
    switch (trialDisconnectReason_) {
      case WIFI_REASON_NO_AP_FOUND:
        finishWifiTrial(WifiTrial::NotFound);
        return;
      // A network that answered and said no.
      case WIFI_REASON_AUTH_FAIL:
        finishWifiTrial(WifiTrial::AuthFailed);
        return;
      // A network that answered and never finished. A wrong WPA2 passphrase
      // is what usually produces a 4-way handshake timeout, but a weak signal
      // produces it too - see disconnectCause() in CoreLogic.h.
      case WIFI_REASON_AUTH_EXPIRE:
      case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
      case WIFI_REASON_HANDSHAKE_TIMEOUT:
        finishWifiTrial(WifiTrial::NoHandshake);
        return;
      default:
        // Everything else is transient enough to be worth the timeout rather
        // than a verdict - the core retries these itself.
        break;
    }
  }
  if (elapsedMs(now, trialStartedAt_, WIFI_TRIAL_TIMEOUT_MS)) {
    finishWifiTrial(WifiTrial::Failed);
  }
}

// The outcome of a change made from the Device page, above the form it came
// from. The code travels in the query string; the details come from the last
// change the cube actually tried.
String Connectivity::wifiChangeNotice(const String& code) const {
  if (code.length() == 0) return String();
  String out;
  if (code == "ok") {
    out = "<p class='cal-live ready' role='status'>Joined <b>";
    out += htmlEscape(lastChange_.ssid);
    if (lastChange_.slot > 1) {
      out += "</b> and saved it as network ";
      out += String(lastChange_.slot);
      out += ".";
    } else {
      out += "</b> and saved it.";
    }
    out += "</p>";
  } else if (code == "failed") {
    out = "<p class='error' role='alert'><b>";
    out += htmlEscape(lastChange_.ssid);
    out += "</b> was not saved. ";
    const String reason = wifiTrialNotice(lastChangeResult_);
    out += reason.length() ? reason : String("The cube could not store it.");
    out += " The networks saved before are unchanged.</p>";
  } else if (code == "same" || code == "idle") {
    out = "<p class='muted' role='status'>Nothing changed: those are the details already saved.</p>";
  } else if (code == "cleared") {
    out = "<p class='muted' role='status'>Network removed.</p>";
  } else if (code == "order") {
    out = "<p class='muted' role='status'>Saved. The next attempt to connect "
          "uses the new order.</p>";
  } else if (code == "busy") {
    out = "<p class='error' role='alert'>A network is already being tried. Wait a "
          "few seconds for its answer, then save again.</p>";
  } else if (code == "long") {
    out = "<p class='error' role='alert'>Not saved: a network name is at most 32 "
          "characters and a password at most 64.</p>";
  } else if (code == "notsaved") {
    out = "<p class='error' role='alert'>The cube could not store that change. Try again.</p>";
  }
  return out;
}

String Connectivity::wifiTrialNotice(WifiTrial trial) {
  switch (trial) {
    case WifiTrial::NotFound:
      return "The cube couldn't find that network. It can only join 2.4 GHz "
             "Wi-Fi, so if your router uses one name for both bands, it may "
             "need a separate 2.4 GHz name.";
    case WifiTrial::AuthFailed:
      return "That password didn't work. The network name is right, so check "
             "the password and try again.";
    case WifiTrial::NoHandshake:
      return "The network didn't finish checking the password. Usually the "
             "password is wrong, but a weak signal ends the same way, so try "
             "with the cube nearer the router before typing it again.";
    case WifiTrial::Failed:
      return "The cube couldn't join in time. Check the password, and that "
             "the network is 2.4 GHz and in range.";
    default:
      return String();
  }
}

void Connectivity::handleNetworkCheck() {
  if (!authenticated(false)) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(401, "text/plain", "signedout");
    return;
  }
  server_.sendHeader("Cache-Control", "no-store");
  // After setup the question is about a network changed from the Device page.
  if (config_->isSetupComplete()) {
    if (changeTrial_.slot != 0 || queuedCount_ > 0) {
      server_.send(200, "text/plain", "checking");
    } else if (lastChangeResult_ == WifiTrial::Passed) {
      server_.send(200, "text/plain", "ok");
    } else if (lastChangeResult_ == WifiTrial::Idle) {
      server_.send(200, "text/plain", "idle");
    } else {
      server_.send(200, "text/plain", "failed");
    }
    return;
  }
  switch (trial_) {
    case WifiTrial::Running: server_.send(200, "text/plain", "checking"); break;
    case WifiTrial::Passed: server_.send(200, "text/plain", "ok"); break;
    case WifiTrial::Idle: server_.send(200, "text/plain", "idle"); break;
    default: server_.send(200, "text/plain", "failed"); break;
  }
}

void Connectivity::handleSetupNetwork() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  String ssid = server_.arg("ssid");
  if (ssid == MANUAL_SSID_VALUE) ssid = server_.arg("manualSsid");
  ssid.trim();
  if (ssid.length() <= 32) strlcpy(c.wifiSsid, ssid.c_str(), sizeof(c.wifiSsid));
  String password = server_.arg("password");
  if (password.length() > 0 && password.length() <= 64) {
    strlcpy(c.wifiPassword, password.c_str(), sizeof(c.wifiPassword));
  }
  const String timezone = timezoneFromForm(server_);
  if (timezone.length() > 0 && timezone.length() < sizeof(c.timezone)) {
    strlcpy(c.timezone, timezone.c_str(), sizeof(c.timezone));
    installTimezone();
  }
  // Absent keeps the stored choice, as on Settings; ConfigStore's validation
  // is the final word.
  c.ext.clockFormat = static_cast<uint8_t>(
      boundedArg(server_, "clockFormat", c.ext.clockFormat, CLOCK_FORMAT_24H,
                 CLOCK_FORMAT_12H));
  c.ext.dateOrder = static_cast<uint8_t>(
      boundedArg(server_, "dateOrder", c.ext.dateOrder, DATE_ORDER_DAY_MONTH,
                 DATE_ORDER_MONTH_DAY));
  c.ext.weekStart = static_cast<uint8_t>(
      boundedArg(server_, "weekStart", c.ext.weekStart, WEEK_START_MONDAY,
                 WEEK_START_SUNDAY));
  if (!config_->save()) {
    sendPage(500, "Setup", setupFailurePage(
                          "Those network details did not save.",
                          "The cube could not store the network, time zone and "
                          "clock you entered. Nothing was lost - go back and save them again.",
                          "/setup?step=1", "Back to step 1"));
    return;
  }
  // An empty name is the "skip Wi-Fi for now" answer, and there is nothing to
  // try; everything else is tried before the owner is walked any further.
  if (c.wifiSsid[0] == '\0') {
    server_.sendHeader("Location", "/setup?step=2");
    server_.send(303);
    return;
  }
  beginWifiTrial();
  server_.sendHeader("Location", "/setup?step=1&checking=1");
  server_.send(303);
}

void Connectivity::handleSetupActivities() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  for (uint8_t i = 0; i < 4; ++i) {
    const String n = String(i + 1);
    String name = server_.arg("name" + n);
    name.trim();
    // Cut on a character boundary, never inside one (D8).
    if (name.length()) utf8Copy(c.activities[i].name, name.c_str(), sizeof(c.activities[i].name));
    c.activities[i].pomodoro = server_.hasArg("pomo" + n);
    c.activities[i].workMinutes = boundedArg(server_, "work" + n, c.activities[i].workMinutes, 1, 240);
    c.activities[i].breakMinutes = boundedArg(server_, "break" + n, c.activities[i].breakMinutes, 1, 120);
  }
  if (!config_->save()) {
    sendPage(500, "Setup", setupFailurePage(
                          "Those sides did not save.",
                          "The cube could not store the activities you set up. "
                          "Nothing was lost - go back and save them again.",
                          "/setup?step=3", "Back to step 3"));
    return;
  }
  server_.sendHeader("Location", "/setup?step=4");
  server_.send(303);
}

void Connectivity::handleSetupPreferences() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  // The same rule the settings form uses, for the same reason - see
  // presetChosen(). There is no Advanced block on this step, so a row left
  // alone simply leaves the shipped values in place.
  const long power = boundedArg(server_, "power", PRESET_CUSTOM, 0, 255);
  const long powerWas = boundedArg(server_, "powerWas", PRESET_CUSTOM, 0, 255);
  if (presetChosen(power, powerWas, POWER_PRESET_COUNT)) {
    applyPowerPreset(c, POWER_PRESETS[power]);
  }
  // A11: one answer for all four sides. "Some of each", and a form posted
  // without the field, leave the sides as they are; their minutes are kept
  // either way, so a side made a Pomodoro again has the length it had.
  const long timing = boundedArg(server_, "timing", 2, 0, 2);
  if (timing != 2) {
    for (uint8_t i = 0; i < 4; ++i) c.activities[i].pomodoro = timing == 0;
  }
  // A20: yes is the full level, no is the dim level. Neither posted leaves a
  // quarter or half chosen in Settings alone.
  if (server_.hasArg("readable")) {
    c.timerLevel = server_.arg("readable") == "1" ? TIMER_LEVEL_FULL
                                                  : TIMER_LEVEL_DIM;
  }
  // The three product reminders, each with its own switch and interval. The
  // master switch follows them: on if any reminder is, so a reminder switched
  // on here is one that runs. The manual reminder is left as it was.
  bool anyReminder = false;
  for (uint8_t i = 0; i < LIFE_SUPPORT_FIXED_KINDS; ++i) {
    const String n = String(i);
    c.lifeSupport[i].enabled = server_.hasArg("life" + n);
    c.lifeSupport[i].intervalMinutes =
        boundedArg(server_, "lifeMin" + n, c.lifeSupport[i].intervalMinutes, 1,
                   LIFE_SUPPORT_MAX_MINUTES);
    anyReminder = anyReminder || c.lifeSupport[i].enabled;
  }
  const uint8_t manual = lifeSupportIndex(LifeSupportKind::Manual);
  c.lifeSupportEnabled = anyReminder || c.lifeSupport[manual].enabled;
  if (!config_->save()) {
    sendPage(500, "Setup", setupFailurePage(
                          "Those choices did not save.",
                          "The cube could not store the timing, screen and "
                          "reminder choices you made. Nothing was lost - go back "
                          "and save them again.",
                          "/setup?step=2", "Back to step 2"));
    return;
  }
  server_.sendHeader("Location", "/setup?step=3");
  server_.send(303);
}

void Connectivity::handleSetupComplete() {
  if (!authenticated()) return requireLogin();
  // Practice ends here whatever the page did, so nothing practised is still
  // on the glass when the cube starts recording.
  practiceAsked_ = false;
  if (!config_->markSetupComplete()) {
    sendPage(409, "Setup", setupFailurePage(
                          "Five sides still need capturing.",
                          "Setup finishes once the cube knows all five of its "
                          "resting positions. Go back to the orientation step to "
                          "capture the ones still outstanding, or choose "
                          "Skip and use the standard layout there.",
                          "/setup?step=4", "Back to orientation"));
    return;
  }
  if (config_->data().wifiSsid[0] != '\0') {
    // Everything the owner needs once this page is gone, because the phone is
    // about to lose the cube: its address, the address it was given when the
    // password was tried, the PIN, and fair warning that the browser will ask
    // for it again - the new address is a different site to the browser, so
    // the sign-in on this one does not carry over.
    //
    // The address the owner will use every day stands on a line of its own,
    // with the bookmark said outright: inside a sentence among the others it
    // was read once, on a page that is gone a minute later.
    String body = "<main class='login'><h1>Setup saved</h1>"
                  "<p>The cube will leave its setup network in a moment and connect to <b>";
    body += htmlEscape(config_->data().wifiSsid);
    body += "</b>. Reconnect this phone to that network too.</p>"
            "<p class='setup-address'>From now on your cube is at<br><b>http://";
    body += hostname_;
    body += ".local/</b><span class='muted'>Bookmark it once you have signed in.</span></p>";
    if (trialIp_.length() && trialIp_ != "0.0.0.0") {
      body += "<p class='muted'>If your phone cannot open that, use <b>http://";
      body += htmlEscape(trialIp_);
      body += "/</b>: the address your router gave the cube a minute ago, which "
              "is usually the one it gets again.</p>";
    }
    // The hand-over (AppController::renderHandOver()): the same address by
    // number, for the phone that cannot resolve the name, said here so the
    // code on the glass is expected rather than found.
    body += "<p>Or scan the code on the cube&rsquo;s glass once this phone is "
            "back on your Wi-Fi. It stays there until the dashboard has been "
            "opened.</p>";
    body += "<p>You will be asked for the PIN once more there: <b>";
    body += String(config_->data().devicePin);
    body += "</b>. Your browser treats the new address as a different site.</p>"
            // Moved here from the Wi-Fi step, where it was read before it
            // could matter.
            // Said as it is: recovery has a ten-minute window and a
            // fifteen-minute back-off, and an owner who believed "it returns
            // whenever Wi-Fi is unavailable" waited for a network that had
            // already gone quiet.
            "<p class='muted'>If home Wi-Fi goes away later, the setup network "
            "comes back for ten minutes so you can fix it from a phone. After that "
            "the cube switches its radio off and tries home Wi-Fi every fifteen "
            "minutes, and at once when it is moved and set down. While it waits, "
            "a tap on <b>WiFi status</b> in its menu tries again straight away "
            "and brings the setup network back for another ten minutes.</p>"
            "<p class='muted'>If neither address opens, long-press the glass to "
            "open the cube's menu: <b>WiFi status</b> shows its address. Read it "
            "without pressing - a press there switches the radio off after a "
            "second tap.</p></main>";
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("Connection", "close");
    sendPage(200, "Setup saved", body);
    scheduleStationTransition(2500);
  } else {
    server_.sendHeader("Location", "/");
    server_.send(303);
  }
}

// Steps 3 and 4 tell the glass what is being chosen, so the owner sees the
// side run as it will before saving it. Nothing here is stored: the preview
// lives in RAM for SETUP_PREVIEW_MS and the step's own form is still what
// saves. Every value is bounded as the real save bounds it, and the name goes
// through the same character-boundary copy, because it is the owner's input
// and the glass is about to draw it.
void Connectivity::handleSetupPreview() {
  if (!authenticated()) return requireLogin();
  if (config_->isSetupComplete()) {
    server_.send(409, "text/plain", "setup is finished");
    return;
  }
  // A reminder switched on: one pulse, and the timer preview under it is left
  // as it was, so the glass goes back to it afterwards. Only the three a new
  // owner is offered; the manual one waits for Settings.
  if (server_.hasArg("reminder")) {
    setupReminder_ = boundedArg(server_, "reminder", 0, 0, LIFE_SUPPORT_FIXED_KINDS - 1);
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(204);
    return;
  }
  const DeviceConfig& c = config_->data();
  SetupPreview next;
  next.side = boundedArg(server_, "side", 1, 1, 4);
  const ActivityConfig& a = c.activities[next.side - 1];
  // The habits step's question sends only the kind: 0 counts down, 1 counts up, and
  // 2, "Some of each", shows side 1 as its own switch has it.
  const uint8_t timing = boundedArg(server_, "timing", 3, 0, 3);
  next.pomodoro = timing == 0 ? true
                  : timing == 1 ? false
                  : server_.hasArg("pomo") ? server_.arg("pomo") == "1"
                                           : a.pomodoro;
  next.workMinutes = boundedArg(server_, "work", a.workMinutes, 1, 240);
  next.colour = a.colour;
  // The habits step sends a kind and the sides step a card, and each names
  // its step.
  next.step = boundedArg(server_, "step",
                         timing < 3 ? SETUP_HABITS_STEP : SETUP_SIDES_STEP,
                         SETUP_HABITS_STEP, SETUP_SIDES_STEP);
  String name = server_.arg("name");
  name.trim();
  utf8Copy(next.name, name.length() ? name.c_str() : a.name, sizeof(next.name));
  next.startedAt = preview_.side == next.side && preview_.pomodoro == next.pomodoro &&
                           previewSeenAt_ != 0 &&
                           !elapsedMs(loopNow_, previewSeenAt_, SETUP_PREVIEW_MS)
                       ? preview_.startedAt
                       : loopNow_;
  preview_ = next;
  previewSeenAt_ = loopNow_;
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(204);
}

SetupPreview Connectivity::setupPreview(uint32_t now) const {
  if (preview_.side == 0 || previewSeenAt_ == 0 || config_->isSetupComplete() ||
      preview_.step != setupStep_ ||
      elapsedMs(now, previewSeenAt_, SETUP_PREVIEW_MS)) {
    return SetupPreview{};
  }
  return preview_;
}

bool Connectivity::practiceLive(uint32_t now) const {
  return practiceAsked_ && !config_->isSetupComplete() &&
         !elapsedMs(now, practiceSeenAt_, PRACTICE_KEEPALIVE_MS);
}

// Setup's practice step polls this every second and a half: the poll is what
// keeps the glass in practice, and the answer is the strip frame the cube has
// seen the owner reach, so the page moves on only when the cube did. A POST,
// because it changes what the glass shows. Refused once setup is finished, and
// before the sides are known: a practice on an unmapped cube would teach the
// wrong faces.
void Connectivity::handleSetupPractice() {
  if (!authenticated()) return requireLogin();
  if (config_->isSetupComplete()) {
    server_.send(409, "text/plain", "setup is finished");
    return;
  }
  if (!calibrationComplete(config_->calibrationMask())) {
    server_.send(409, "text/plain", "the sides are not captured yet");
    return;
  }
  practiceAsked_ = true;
  practiceSeenAt_ = loopNow_;
  // The finish cannot be reached in a practice - a Pomodoro takes its whole
  // length - so the page can ask to see it instead. AppController shows it
  // only over the clock, never over a timer the owner is running.
  if (server_.arg("show") == "finish") previewRequest_ = PreviewScreen::Finish;
  String out = "{\"stage\":";
  out += String(live_.practiceStage);
  out += "}";
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json", out);
}

// A help card's Show on the cube: the screen it draws, on the glass for
// SCREEN_PREVIEW_MS. Signed in like every other write - the session cookie is
// SameSite=Lax, so another site cannot post it - and judged by previewVerdict()
// against the glass as AppController last described it, so a refusal says why
// instead of being accepted and quietly dropped. Only the fixed screens in
// PreviewScreen can be named; nothing the browser sends is drawn.
void Connectivity::handleShowOnCube() {
  if (!authenticated()) return requireLogin();
  const String asked = server_.arg("screen");
  PreviewScreen screen = PreviewScreen::None;
  if (asked == "finish") screen = PreviewScreen::Finish;
  else if (asked == "breaks") screen = PreviewScreen::Breaks;
  else if (asked == "summary") screen = PreviewScreen::Summary;
  server_.sendHeader("Cache-Control", "no-store");
  if (screen == PreviewScreen::None) {
    server_.send(400, "application/json", "{\"error\":\"unknown screen\"}");
    return;
  }
  const PreviewVerdict verdict = previewVerdict(previewGlass_);
  String body = "{\"shown\":";
  body += verdict == PreviewVerdict::Accept ? "true" : "false";
  body += ",\"message\":\"";
  body += previewVerdictText(verdict);
  body += "\"}";
  if (verdict != PreviewVerdict::Accept) {
    server_.send(409, "application/json", body);
    return;
  }
  previewRequest_ = screen;
  server_.send(202, "application/json", body);
}
