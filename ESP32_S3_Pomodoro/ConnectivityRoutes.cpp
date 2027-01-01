// The JSON and control routes - /live, /focus.json, /summary.json, /clock,
// /control, the webhook - and the focus link page at /focus.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "DiagnosticLog.h"
#include "FocusGuide.h"
#include "Theme.h"

#include <HTTPClient.h>
#include <atomic>
#include <string.h>
#include <sys/time.h>
#include <time.h>

// Minimal, and only ever fed strings this device generated or an activity name
// that ConfigStore has already length-bounded. Control characters are dropped
// rather than escaped: none can legitimately appear in a 24-character name.
String Connectivity::jsonEscape(const String& text) {
  String output;
  output.reserve(text.length() + 8);
  for (size_t i = 0; i < text.length(); ++i) {
    const char c = text[i];
    if (c == '"' || c == '\\') {
      output += '\\';
      output += c;
    } else if (static_cast<uint8_t>(c) >= 0x20) {
      output += c;
    }
  }
  return output;
}

// Whether the figure counts down to a target or up from nothing is the
// difference between "12 minutes left" and "12 minutes so far", and a strip
// that got that backwards would be worse than no strip at all.
String Connectivity::liveTimerText(const LiveTimer& live) {
  const uint32_t minutes = live.seconds / 60;
  String figure;
  if (live.seconds < 60) {
    figure = String(live.seconds) + (live.seconds == 1 ? " second" : " seconds");
  } else if (minutes < 60) {
    figure = String(minutes) + (minutes == 1 ? " minute" : " minutes");
  } else {
    figure = String(minutes / 60) + " h " + String(minutes % 60) + " min";
  }
  return figure + (live.countdown ? " left" : " so far");
}

// Deliberately hand-rolled and tiny: this is polled every twenty seconds by
// every open dashboard, and it must not touch LittleFS. Everything in it was
// pushed from AppController on the loop that changed it.
String Connectivity::liveJson() const {
  String json;
  json.reserve(384);
  json = "{\"session\":";
  json += live_.sessionActive ? "true" : "false";
  json += ",\"timing\":";
  json += live_.timing ? "true" : "false";
  json += ",\"paused\":";
  json += live_.paused ? "true" : "false";
  json += ",\"break\":";
  json += live_.onBreak ? "true" : "false";
  json += ",\"countdown\":";
  json += live_.countdown ? "true" : "false";
  json += ",\"pomodoro\":";
  json += live_.pomodoro ? "true" : "false";
  json += ",\"phase\":\"";
  json += live_.phase;
  json += "\",\"seconds\":";
  json += String(live_.seconds);
  // The ring's target and colour, so the browser draws the arc from the same
  // two numbers the panel does rather than guessing a scale from the figure.
  json += ",\"target\":";
  json += String(live_.targetSeconds);
  // What the day's figures under the panel add for the timer and session
  // still open - see liveFigures(). Stepped in the browser between polls.
  json += ",\"tracked\":";
  json += String(live_.trackedSeconds);
  json += ",\"side\":";
  json += String(live_.side);
  json += ",\"wall\":";
  json += String(liveWallSeconds());
  json += ",\"colour\":\"";
  json += colourHex(live_.colour);
  json += "\",\"kind\":\"";
  json += jsonEscape(liveKindLabel());
  json += "\",\"face\":";
  json += liveFaceReady() ? "true" : "false";
  json += ",\"name\":\"";
  json += jsonEscape(live_.activity);
  // Empty unless the glass is asking. The poll's reload key does not include it,
  // so the script repaints the sentence and the hint from this rather than
  // waiting for a page reload that a standing question never triggers.
  json += "\",\"offer\":\"";
  json += jsonEscape(live_.offer);
  // A fixed 24-hour HH:MM whatever the owner's clock format: this is JSON, read
  // by scripts, and a field that changed shape with a setting would break them.
  json += "\",\"clock\":\"";
  if (timeValid()) {
    const time_t now = time(nullptr);
    struct tm local{};
    localtime_r(&now, &local);
    char hhmm[12];
    formatClock(static_cast<uint8_t>(local.tm_hour),
                static_cast<uint8_t>(local.tm_min), CLOCK_FORMAT_24H, hhmm,
                sizeof(hhmm));
    json += hhmm;
  }
  json += '"';
  // The cell, as the glass judges it (batteryLevelFor()), so a script - and
  // the panel's chip - warns when the standby face does and not otherwise.
  // batteryText is the chip's own sentence, empty while the cell is fine.
  const BatteryReading& cell = hardware_->battery();
  const BatteryLevel level = cell.valid
                                 ? batteryLevelFor(cell.millivolts, cell.percent, cell.charging)
                                 : BatteryLevel::Fine;
  char chip[BATTERY_WEB_TEXT_SIZE];
  batteryChipText(level, cell.percent, cell.minutesRemaining, chip, sizeof(chip));
  json += ",\"battery\":\"";
  json += batteryLevelCode(level);
  json += "\",\"batteryPercent\":";
  if (cell.valid) {
    json += static_cast<unsigned>(cell.percent);
  } else {
    json += "null";
  }
  json += ",\"batteryMinutes\":";
  json += static_cast<unsigned>(cell.minutesRemaining);
  json += ",\"batteryCharging\":";
  json += cell.charging ? "true" : "false";
  json += ",\"batteryClosed\":";
  json += live_.batteryClosedAt != 0 ? "true" : "false";
  // How soon the dashboard asks again while a timer runs: sooner on external
  // power (powerProfileFor()), where the radio is awake to answer anyway.
  json += ",\"poll\":";
  json += String(livePollMs_);
  json += ",\"batteryText\":\"";
  json += jsonEscape(String(chip));
  json += "\"}";
  return json;
}

uint32_t Connectivity::liveWallSeconds() const {
  if (!live_.sessionActive || live_.sessionStart <= 0 || !timeValid()) return 0;
  const time_t now = time(nullptr);
  return now > live_.sessionStart ? static_cast<uint32_t>(now - live_.sessionStart) : 0;
}

// The machine-facing cousin of liveJson(): the smallest set of facts a focus
// enforcer needs, and nothing it does not. "focus" is the single boolean most
// consumers act on - derived by focusEnforcementActive() so the cube and every
// add-on read it the same way - and the raw flags are alongside it so a consumer
// with its own policy (block through breaks, say) can decide for itself. Built
// entirely from the pushed snapshot: no LittleFS, no history scan, cheap to
// serve on every poll.
String Connectivity::focusJson() const {
  const bool focus =
      focusEnforcementActive(live_.timing, live_.paused, live_.onBreak);
  // Defined for countdowns only - an open-ended timer has no end to name, and
  // reporting 0 there is read as "no deadline" rather than "already over".
  const uint32_t endsInSec = live_.countdown ? live_.seconds : 0;
  const char* kind =
      live_.onBreak ? "break" : (live_.pomodoro ? "pomodoro" : "open");
  String json = "{\"focus\":";
  json += focus ? "true" : "false";
  json += ",\"active\":";
  json += live_.sessionActive ? "true" : "false";
  json += ",\"timing\":";
  json += live_.timing ? "true" : "false";
  json += ",\"paused\":";
  json += live_.paused ? "true" : "false";
  json += ",\"break\":";
  json += live_.onBreak ? "true" : "false";
  json += ",\"kind\":\"";
  json += kind;
  json += "\",\"phase\":\"";
  json += live_.phase;
  json += "\",\"endsInSec\":";
  json += String(endsInSec);
  json += ",\"activity\":\"";
  json += jsonEscape(live_.activity);
  // The side the timer belongs to (1 to 4, 5 for a break, 0 with none), so the
  // focus lock can hold each side to its own list (D5), and the timer's colour,
  // so its badge counts a break down in the break colour the glass uses (D7).
  // Both are added fields: a consumer that does not read them is unchanged.
  json += "\",\"side\":";
  json += String(live_.timing || live_.paused ? live_.side : 0);
  json += ",\"colour\":\"";
  json += live_.onBreak ? colourHex(T_ACCENT_BREAK) : colourHex(live_.colour);
  json += "\"}";
  return json;
}

void Connectivity::handleLive() {
  // The one authenticated route that does not defer deep sleep - see
  // authenticated(). A dashboard left open must not outrank the sleep setting.
  if (!authenticated(false)) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(401, "application/json", "{\"signedOut\":true}");
    return;
  }
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json", liveJson());
}

// The read-only focus flag a browser add-on or a phone shortcut polls to lock
// itself down while the cube is working. Gated on the focus token rather than
// the dashboard cookie - a machine consumer has no browser session - and, like
// /live, it never defers deep sleep: a script polling every few seconds must
// not outrank the sleep setting, and authenticated() is not touched here at all.
//
// The token check is the whole of the access control. It exposes only focus
// state and the activity name, never history, settings or Wi-Fi, so the cost of
// a leaked token is that someone on the LAN learns the owner is heads-down on
// "Deep Work" - which is the opposite of what the endpoint is trying to help
// them hide from, and no worse than the strip a signed-in dashboard already shows.
// Unauthenticated, because the sign-in page and the setup pages are exactly
// where a cube without a clock is first opened. It can never move a clock a
// time server has set, and moves a browser-set clock only when it is two
// minutes or more out, so an unauthenticated caller can at worst replace one
// browser's guess with another's - bounded to 2026-2100, and corrected the
// moment NTP answers.
void Connectivity::handleClock() {
  server_.sendHeader("Cache-Control", "no-store");
  const int64_t offered = atoll(server_.arg("t").c_str());
  const int64_t current = timeValid() ? static_cast<int64_t>(time(nullptr)) : 0;
  // A clock with no source can be set; one only browsers have set can be
  // corrected by a browser that disagrees by two minutes or more; one a time
  // server has answered for is left alone. See browserClockVerdict().
  // A clock that is already valid with no recorded source survived a software
  // restart in the RTC - it may well be NTP's - so it is only corrected, never
  // simply replaced.
  const ClockSource source = (clockSource_ == ClockSource::None && current > 0)
                                 ? ClockSource::Browser
                                 : clockSource_;
  switch (browserClockVerdict(source, current, offered)) {
    case BrowserClockVerdict::Implausible:
      server_.send(400, "text/plain", "That is not a plausible time.");
      return;
    case BrowserClockVerdict::Refused:
      server_.send(409, "text/plain", "The clock is set by a time server.");
      return;
    case BrowserClockVerdict::Unchanged:
      server_.send(200, "text/plain", "The clock already agrees.");
      return;
    case BrowserClockVerdict::Accept:
      break;
  }
  struct timeval tv {};
  tv.tv_sec = static_cast<time_t>(offered);
  settimeofday(&tv, nullptr);
  installTimezone();
  Log.printf("[time] clock %s from a browser; NTP will correct it when reachable\n",
                clockSource_ == ClockSource::None ? "set" : "corrected");
  clockSource_ = ClockSource::Browser;
  server_.send(204);
}

// Start, pause, resume or end from a phone shortcut, a script or a smart button. It is
// the one write the cube accepts without a browser session, so it has its own
// token rather than the read-only focus token: a blocklist extension that can
// read the timer has no business ending it.
void Connectivity::handleSaveAutomation() {
  if (!authenticated()) return requireLogin();
  DeviceConfig& c = config_->data();
  String url = server_.arg("webhook");
  url.trim();
  // validate() refuses anything but http:// as well; checking here lets the
  // page say so instead of silently saving a blank.
  if (url.length() && (!url.startsWith("http://") || url.length() >= sizeof(c.webhookUrl))) {
    server_.sendHeader("Location", "/status?automation=bad#automation");
    server_.send(303);
    return;
  }
  strlcpy(c.webhookUrl, url.c_str(), sizeof(c.webhookUrl));
  // A new address has been told nothing yet.
  webhookDelivered_[0] = '\0';
  webhookAttempted_[0] = '\0';
  const bool saved = config_->save();
  server_.sendHeader("Location", saved ? "/status?automation=saved#automation"
                                       : "/status?automation=failed#automation");
  server_.send(303);
}

void Connectivity::handleControl() {
  server_.sendHeader("Cache-Control", "no-store");
  String provided = server_.arg("token");
  if (!provided.length() && server_.hasHeader("X-Pomo-Token")) {
    provided = server_.header("X-Pomo-Token");
  }
  if (!focusTokenEquals(provided.c_str(), config_->data().controlToken)) {
    server_.send(401, "application/json", "{\"error\":\"bad token\"}");
    return;
  }
  answerRemoteCommand(server_.arg("action"), false);
}

// D1: Pause, Resume and End session on Today. The same verbs, judged by the
// same remoteVerdict() and answered in the same words as /control, but signed
// in by the browser's own session instead of the control token: the dashboard
// must never hold that token, which is the one credential a script is given.
// The session cookie is HttpOnly and SameSite=Lax, so another site can neither
// read it nor send it with a post - the protection every other write on the
// site rests on, /show among them. Start is not offered: a side starts when it
// is set down, and the dashboard has no way to know which face is on the desk
// that the glass does not already show better.
//
// The script asks for JSON (reply=json) and shows the cube's sentence beside
// the buttons. A form posted with no script is answered with a redirect back
// to Today carrying the verdict's code, so the page can say the same sentence;
// neither form of the page ever assumes the command worked.
void Connectivity::handleLiveControl() {
  server_.sendHeader("Cache-Control", "no-store");
  const bool script = server_.arg("reply") == "json";
  if (!authenticated()) {
    if (!script) return requireLogin();
    server_.send(401, "application/json", "{\"error\":\"signed out\"}");
    return;
  }
  const String action = server_.arg("action");
  if (action != "pause" && action != "resume" && action != "end") {
    server_.send(400, "application/json",
                 "{\"error\":\"action must be pause, resume or end\"}");
    return;
  }
  answerRemoteCommand(action, !script);
}

void Connectivity::answerRemoteCommand(const String& action, bool redirect) {
  RemoteCommand command = RemoteCommand::None;
  if (action == "pause") command = RemoteCommand::Pause;
  else if (action == "resume") command = RemoteCommand::Resume;
  else if (action == "end") command = RemoteCommand::End;
  else if (action == "start") command = RemoteCommand::Start;
  if (command == RemoteCommand::None) {
    server_.send(400, "application/json",
                 "{\"error\":\"action must be start, pause, resume or end\"}");
    return;
  }
  // Start names an activity side, 1 to 4. The break side is not offered: a
  // break is chosen on the glass, from presets the script cannot see.
  uint8_t side = 0;
  if (command == RemoteCommand::Start) {
    const String arg = server_.arg("side");
    if (arg.length() == 1 && arg[0] >= '1' && arg[0] <= '4') {
      side = static_cast<uint8_t>(arg[0] - '0');
    } else {
      server_.send(400, "application/json",
                   "{\"error\":\"start needs side=1, 2, 3 or 4\"}");
      return;
    }
  }
  // W5: judged against the glass as AppController last described it, so a
  // command the glass would ignore is refused here, with the reason, instead
  // of being accepted and then quietly dropped. applyRemoteCommand() judges it
  // again on the next pass, which drops anything the glass has stopped being
  // able to do in between - nothing waits in the slot for a later timer.
  RemoteVerdict verdict = remoteVerdict(command, remoteGlass_, side);
  if (verdict == RemoteVerdict::Accept && remoteCommand_ != RemoteCommand::None) {
    verdict = RemoteVerdict::Busy;
  }
  if (verdict == RemoteVerdict::Accept) {
    remoteCommand_ = command;
    remoteCommandSide_ = side;
  }
  if (redirect) {
    String location;
    location.reserve(64);
    location += "/?control=";
    location += remoteVerdictCode(verdict);
    location += "&did=";
    location += action;
    server_.sendHeader("Location", location);
    server_.send(303);
    return;
  }
  String body;
  body.reserve(160);
  if (verdict != RemoteVerdict::Accept) {
    body += "{\"refused\":\"";
    body += action;
    body += "\",\"reason\":\"";
    body += remoteVerdictCode(verdict);
    body += "\",\"message\":\"";
    body += remoteVerdictText(verdict);
    body += '"';
    // Which face the cube is on, so a script refused other-face can say so or
    // ask for that side instead. 0 while it moves.
    if (command == RemoteCommand::Start) {
      body += ",\"resting\":";
      body += remoteGlass_.restingSide;
    }
    body += '}';
    server_.send(409, "application/json", body);
    return;
  }
  body += "{\"accepted\":\"";
  body += action;
  body += '"';
  if (side) {
    body += ",\"side\":";
    body += side;
  }
  // The sentence as well, so a phone shortcut that shows "message" has
  // something to show for a yes as it does for a no.
  body += ",\"message\":\"";
  body += remoteVerdictText(RemoteVerdict::Accept);
  body += "\"}";
  server_.send(202, "application/json", body);
}

namespace {
// One request in flight at a time, on its own task, so a slow or dead endpoint
// costs the main loop nothing. A phase change that arrives while one is still
// going waits for it: updateWebhook() sends whatever is current once the task
// has reported, so nothing is dropped. The task hands back only an int; the
// phase bookkeeping stays on the loop.
std::atomic<bool> webhookBusy{false};
std::atomic<int> webhookStatus{0};
struct WebhookJob {
  char url[129];
  char body[200];
};
WebhookJob webhookJob;

void webhookTask(void*) {
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(3000);
  int status = -1;
  if (http.begin(webhookJob.url)) {
    http.addHeader("Content-Type", "application/json");
    status = http.POST(reinterpret_cast<uint8_t*>(webhookJob.body),
                       strlen(webhookJob.body));
    // The body names the activity and its times: console only.
    Log.print("[webhook] ");
    Log.hide(webhookJob.body, "<body>");
    Log.printf(" -> %d\n", status);
    http.end();
  }
  webhookStatus.store(status);
  webhookBusy.store(false);
  vTaskDelete(nullptr);
}
}  // namespace

void Connectivity::setLiveTimer(const LiveTimer& live) {
  live_ = live;
}

// Called every loop pass. First collects the answer to the last post, then
// sends the current phase if it has not been delivered: at once when it is
// new, every WEBHOOK_RETRY_MS while it keeps failing. A phase that changes
// twice while the radio is off is sent once, as whatever it is by then - a
// lamp wants the present, not the history.
void Connectivity::updateWebhook(uint32_t now) {
  if (webhookAwaiting_) {
    if (webhookBusy.load()) return;
    webhookAwaiting_ = false;
    webhookLastStatus_ = webhookStatus.load();
    if (webhookLastStatus_ >= 200 && webhookLastStatus_ < 300) {
      strlcpy(webhookDelivered_, webhookAttempted_, sizeof(webhookDelivered_));
    }
  }
  if (config_->data().webhookUrl[0] == '\0' || !wifiConnected()) return;
  if (!webhookPostDue(live_.phase, webhookDelivered_, webhookAttempted_,
                      now - webhookAttemptAt_)) {
    return;
  }
  postWebhook(live_);
  strlcpy(webhookAttempted_, live_.phase, sizeof(webhookAttempted_));
  webhookAttemptAt_ = now;
}

void Connectivity::postWebhook(const LiveTimer& live) {
  const DeviceConfig& c = config_->data();
  bool expected = false;
  if (!webhookBusy.compare_exchange_strong(expected, true)) return;
  webhookStatus.store(-1);
  strlcpy(webhookJob.url, c.webhookUrl, sizeof(webhookJob.url));
  // The activity name is the owner's own text: escaped, and fitted to the
  // buffer by snprintf rather than trusted to fit.
  String name = jsonEscape(live.activity);
  snprintf(webhookJob.body, sizeof(webhookJob.body),
           "{\"phase\":\"%s\",\"activity\":\"%s\",\"seconds\":%lu,\"target\":%lu}",
           live.phase, name.c_str(), static_cast<unsigned long>(live.seconds),
           static_cast<unsigned long>(live.targetSeconds));
  webhookAwaiting_ = true;
  if (xTaskCreate(webhookTask, "webhook", 6144, nullptr, 1, nullptr) != pdPASS) {
    webhookBusy.store(false);
    Log.println("[webhook] could not start the request task");
  }
}

// Forgets what was delivered, so the next loop pass sends the current phase
// again. For the owner testing a lamp, or one whose automation lost its state.
void Connectivity::handleResendWebhook() {
  if (!authenticated()) return requireLogin();
  webhookDelivered_[0] = '\0';
  webhookAttempted_[0] = '\0';
  server_.sendHeader("Location", "/status?automation=resent#automation");
  server_.send(303);
}

void Connectivity::handleFocusJson() {
  server_.sendHeader("Cache-Control", "no-store");
  if (!focusTokenEquals(server_.arg("token").c_str(),
                        config_->data().focusToken)) {
    server_.send(401, "application/json", "{\"error\":\"bad token\"}");
    return;
  }
  config_->markFocusLinkUsed();
  server_.send(200, "application/json", focusJson());
}

// The marks (see "Marks" in CoreLogic.h): lifetime totals, the best streak,
// and each ladder's earned marks with the moment each was crossed - 0 where
// the record had no clock or the mark was crossed in trimmed history before
// totals were carried. partial says the totals start at the oldest record the
// cube still holds. Every value is a number or one of the fixed names, so
// nothing here needs escaping.
static void appendLadderJson(String& json, const char* key, uint8_t earned, uint8_t count,
                             const char* const* names, const int64_t* at, uint32_t toNext,
                             const char* toNextKey) {
  json += ",\"";
  json += key;
  json += "\":{\"earned\":[";
  for (uint8_t i = 0; i < earned; ++i) {
    if (i) json += ',';
    json += "{\"name\":\"";
    json += names[i];
    json += "\",\"at\":";
    char when[24];
    snprintf(when, sizeof(when), "%lld", static_cast<long long>(at[i]));
    json += when;
    json += '}';
  }
  json += "],\"next\":";
  if (earned < count) {
    json += '"';
    json += names[earned];
    json += '"';
  } else {
    json += "null";
  }
  json += ",\"";
  json += toNextKey;
  json += "\":";
  json += toNext;
  json += '}';
}

static void appendMarksJson(String& json, const HistoryStore::FocusSummary& summary) {
  const MarkTally& m = summary.marks;
  json += ",\"lifetimeWorkSeconds\":";
  char work[24];
  snprintf(work, sizeof(work), "%llu", static_cast<unsigned long long>(m.workSeconds));
  json += work;
  json += ",\"completedPomodoros\":";
  json += m.pomodoros;
  json += ",\"bestStreakDays\":";
  json += summary.bestStreakDays;
  json += ",\"marks\":{\"partial\":";
  json += summary.marksPartial ? "true" : "false";
  appendLadderJson(json, "hours", hourMarksEarned(m.workSeconds), HOUR_MARK_COUNT,
                   HOUR_MARK_NAMES, m.hourAt, secondsToNextHourMark(m.workSeconds),
                   "secondsToNext");
  appendLadderJson(json, "pomodoros", pomodoroMarksEarned(m.pomodoros), POMODORO_MARK_COUNT,
                   POMODORO_MARK_NAMES, m.pomodoroAt, pomodorosToNextMark(m.pomodoros),
                   "pomodorosToNext");
  json += '}';
}

// Totals for a status bar, a Home Assistant sensor or a script (A05): today's
// tracked work, this week's from the owner's week start, each side's share of
// both and its targets, the streak, and whether today is a rest day. Behind the read-only focus token, because it says no
// more than the dashboard's tiles and changes nothing; the history itself -
// rows, notes, times of day - stays behind the PIN.
//
// Every figure comes out of focusSummary(), the pass the standby glass reads:
// amendments applied, so an excluded timer is in none of them and a trimmed
// one counts to its new end, and each timer's minutes shared across the local
// days they fell on. Without a clock there is no today, so the figures are
// zero and valid says why, rather than counting from 1970.
void Connectivity::handleSummaryJson() {
  server_.sendHeader("Cache-Control", "no-store");
  const DeviceConfig& c = config_->data();
  if (!focusTokenEquals(server_.arg("token").c_str(), c.focusToken)) {
    server_.send(401, "application/json", "{\"error\":\"bad token\"}");
    return;
  }
  config_->markFocusLinkUsed();
  const uint8_t weekStart = timeLocale().weekStart;
  const HistoryStore::FocusSummary summary =
      history_->focusSummary(epochNow(), weekStart, c.ext.restDayMask);
  String json;
  json.reserve(1400);
  json += "{\"valid\":";
  json += summary.valid ? "true" : "false";
  json += ",\"todaySeconds\":";
  json += summary.todaySeconds;
  json += ",\"todayMinutes\":";
  json += summary.todaySeconds / 60;
  json += ",\"weekSeconds\":";
  json += summary.weekSeconds;
  json += ",\"weekMinutes\":";
  json += summary.weekSeconds / 60;
  json += ",\"weekStart\":\"";
  json += weekStart == WEEK_START_SUNDAY ? "sunday" : "monday";
  json += "\",\"streakDays\":";
  json += summary.streakDays;
  json += ",\"focusDaysLast7\":";
  json += summary.weekDays;
  // 1.7 (C1): of those seven, the days that count at all - every one but a rest
  // day with no work in it - and whether today is a rest day, with no target.
  json += ",\"countedDaysLast7\":";
  json += summary.weekWindow;
  json += ",\"restDay\":";
  json += summary.restToday ? "true" : "false";
  json += ",\"sides\":[";
  for (uint8_t side = 1; side <= 4; ++side) {
    const ActivityConfig& activity = c.activities[side - 1];
    if (side > 1) json += ',';
    json += "{\"side\":";
    json += side;
    json += ",\"name\":\"";
    json += jsonEscape(activity.name);
    json += "\",\"enabled\":";
    json += activity.enabled ? "true" : "false";
    json += ",\"todaySeconds\":";
    json += summary.sides.today[side - 1];
    json += ",\"weekSeconds\":";
    json += summary.sides.week[side - 1];
    json += ",\"dailyTargetMinutes\":";
    json += activity.dailyTargetMinutes;
    // The minutes are kept while a target is off, so a reader
    // needs this to know whether they count.
    json += ",\"dailyTargetOn\":";
    json += sideFlag(static_cast<uint8_t>(c.dailyTargetOffMask), side)
                ? "false"
                : "true";
    // 1.7 (C2): the weekly target, kept while off like the daily one.
    json += ",\"weeklyTargetMinutes\":";
    json += c.ext.weeklyTargetMinutes[side - 1];
    json += ",\"weeklyTargetOn\":";
    json += sideFlag(c.ext.weeklyTargetOnMask, side) ? "true" : "false";
    json += '}';
  }
  json += ']';
  appendMarksJson(json, summary);
  json += '}';
  server_.send(200, "application/json", json);
}

// ---------------------------------------------------------------------------
// The focus link page
// ---------------------------------------------------------------------------
// One page that does the whole job: the link to copy, a button that proves it
// answers, and a guide for each thing that can read it. It replaced a card on
// Device that explained the idea and stopped there, and a Help section that
// explained it again and sent the owner back to Device.
//
// Only the card holding the owner's link is built here. The guides, figures and
// script are fixed, so they stream from flash (FocusGuide.h) - the page grew
// fourfold without its heap cost growing at all.
void Connectivity::handleFocus() {
  if (!authenticated()) return requireLogin();
  const DeviceConfig& c = config_->data();
  const String token = htmlEscape(c.focusToken);
  String body;
  body.reserve(2300);
  // The lock's mark heads the page: it is what the add-on wears in the
  // toolbar, so the owner meets it here before they install it.
  body += "<main><div class='page-intro'>" LOCK_MARK_SVG
          "<h1>Quiet the distractions.</h1><p class='lede'>While a work timer "
          "runs, your computer and phone hold back distracting sites and "
          "notifications. Breaks and pauses let them back. On a computer, the "
          "focus lock also tells you when a Pomodoro is complete or a break "
          "is over.</p></div>";
  body += "<section class='focus-setup'><h2>1. Copy your link</h2>"
          "<label>Focus link<input id='focus-url' readonly value='http://";
  body += hostname_;
  body += ".local/focus.json?token=";
  body += token;
  body += "'></label><p class='actions'><button type='button' data-copy='focus-url'>"
          "Copy link</button><button type='button' id='focus-test' "
          "class='secondary'>Test it</button></p>"
          "<p class='muted' id='focus-result' role='status' aria-live='polite'>";
  body += config_->focusLinkUsed()
              ? "Something has read this link before, so it is set up."
              : "Nothing has read this link yet.";
  body += "</p>";
  if (wifiConnected()) {
    // A .local name does not resolve on every device - Android in particular,
    // and some Windows networks - and the numeric address always does. It
    // moves with the router's lease, so it is offered as today's value rather
    // than promised.
    body += "<p class='muted'>If <b>";
    body += hostname_;
    body += ".local</b> does not open on a device, use <b>http://";
    body += htmlEscape(stationIp());
    body += "/focus.json?token=";
    body += token;
    body += "</b> instead. It can change if your router gives the cube a new address.</p>";
  }
  body += "<p class='muted'>The same token also reads your totals: put "
          "<b>summary.json</b> in place of focus.json for today's and this "
          "week's focused minutes, each side's share and your streak, for a "
          "status bar or a Home Assistant sensor.</p>"
          "<p class='muted'>The link shows whether you are working, on what, "
          "and those totals - never your history itself. Keep it private. "
          "Regenerating the PIN and setup password on "
          "<a href='/status#security'>Device</a> replaces it.</p></section>";
  // <main> stays open: the flash half carries on inside it and closes it.
  // The focus link's token is on this page: keep it out of the disk cache.
  server_.sendHeader("Cache-Control", "no-store");
  sendFlashTailPage(200, "Focus link", body, FOCUS_GUIDE_HTML);
}
