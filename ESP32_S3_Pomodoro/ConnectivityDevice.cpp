// Device at /status: Wi-Fi, sensors, power, time, security and the signed-in
// browsers, the diagnostic report, and the routes that restart, reset or
// regenerate.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "DiagnosticLog.h"
#include "FirmwareInfo.h"
#include "LockMark.h"

#include <ESPmDNS.h>
#include <esp_app_desc.h>
#include <esp_system.h>
#include <memory>
#include <new>
#include <string.h>
#include <time.h>

void Connectivity::handleStatus() {
  if (!authenticated()) return requireLogin();
  String body = "<main><div class='page-intro'>"
                "<h1>Cube status.</h1><p class='lede'>Wi-Fi, sensors, power and time, "
                "with the PIN and automation.</p></div>";
  // The button used to redirect to an unchanged page. On an unsynced or offline
  // cube nothing on the page moves, so it read as dead.
  const String sync = server_.arg("sync");
  if (sync == "offline") {
    body += "<p class='error' role='alert'>The cube is not on a network, so it "
            "could not ask for the time. Connect it to Wi-Fi and try again.</p>";
  } else if (sync == "sent") {
    body += "<p class='cal-live ready' role='status'>Time requested. The clock "
            "usually settles within a few seconds — reload to see it.</p>";
  }
  // A cube that has never reached a time server shows "--:--" everywhere and
  // records sessions with no timestamp. That is worth stating plainly rather
  // than leaving as a pair of dashes.
  if (!timeValid()) {
    body += "<p class='cal-live'>The clock has not been set yet. Until it is, the "
            "cube shows no time and sessions are stored without a date.</p>";
  }
  // A crash is otherwise invisible: the cube is simply back on its clock. The
  // owner is the only way its report reaches anyone, so this start says so
  // until the next one - by which time the report has the crash either way.
  if (resetCauseIsCrash(Log.resetCause())) {
    body += "<p class='cal-live'>The cube restarted itself because it ";
    body += Log.resetCause() == ResetCause::TaskWatchdog ? "stopped responding"
                                                         : "ran into an error";
    body += ". Your settings and history are safe. Copying the <a "
            "href='/status?diag=open#diagnostics'>diagnostic report</a> into a "
            "bug report helps get it fixed.</p>";
  }
  body += "<div class='grid'>";
  body += "<article><b>State</b><strong>" + htmlEscape(deviceState_) + "</strong></article>";
  // The address when joined; otherwise why not, which used to be shown only
  // inside first-time setup and left an offline cube saying "offline" and
  // nothing else.
  body += "<article><b>Wi-Fi</b><strong>";
  if (wifiConnected()) {
    body += htmlEscape(stationIp());
    body += "</strong><span class='metric-note'>On ";
    body += htmlEscape(WiFi.SSID());
    body += ".</span></article>";
  } else {
    body += radioOff_ ? "Radio off" : "Not connected";
    body += "</strong><span class='metric-note'>";
    if (radioOff_) {
      body += "Offline mode is on.";
    } else {
      const char* why = disconnectCauseText(disconnectCause());
      body += why[0] ? why : "No attempt has finished yet.";
      if (backoff_) body += " Trying again every 15 minutes, or when the cube is moved and set down.";
      // Read most often from this very network, by the phone that is the
      // reason the saved networks are waiting.
      if (setupOnly_) {
        body += " The setup network is on by itself, from three taps on WiFi "
                "status. Saved networks are tried again once it closes, or "
                "straight away after a tap there.";
      } else if (homeRetriesPaused_) {
        body += " Saved networks wait while a phone or laptop is on the setup "
                "network, and are tried again when it leaves.";
      }
    }
    body += "</span></article>";
  }
  // Conditional on the responder, not hardcoded: asserting the .local address
  // while mDNS is down sends the user to a name that cannot resolve, with no
  // hint that the IP above is the working route.
  body += "<article><b>Local address</b><strong>";
  if (mdnsActive()) {
    body += "http://";
    body += hostname_;
    body += ".local/";
  } else {
    body += "mDNS unavailable - use the IP above";
  }
  body += "</strong>";
  // A cube that is joined and answering can still be out of a laptop's reach:
  // office and campus networks often keep their devices from talking to one
  // another. From here it reads as a broken cube, so it is named where the
  // owner is already looking at the address that will not open.
  body += "<span class='metric-note'>If another device on the same Wi-Fi cannot "
          "open this, the network may keep its devices apart, as many office and "
          "university networks do. <a href='/help#isolation'>What to do</a>.</span>";
  body += "</article>";
  // "Is there an update?" answered by the owner's browser, not the cube: the
  // link is followed from the page, so the device itself makes no outbound
  // call and needs nothing beyond the network it is already on.
  body += "<article><b>Firmware</b><strong><a href='";
  body += POMO_RELEASES_URL;
  body += "' target='_blank' rel='noopener'>v";
  body += POMO_FIRMWARE_VERSION;
  body += "</a> / schema ";
  body += String(POMO_CONFIG_SCHEMA_VERSION);
  body += "</strong><span class='metric-note'>The version links to the list of "
          "releases. The <a href='";
  body += POMO_INSTALLER_URL;
  body += "' target='_blank' rel='noopener'>installer</a> always carries the newest; "
          "your browser opens both, and the cube calls out to neither.</span></article>";
  // Named on the device page whether or not it is a problem yet. The banner on
  // the dashboard only appears once the store is filling, so without this there
  // is nowhere an owner can go to ask the question before then.
  const HistoryStore::StorageUsage storage = history_->usage();
  body += "<article><b>History storage</b><strong>";
  if (!storage.valid) {
    body += "Cannot be read";
  } else {
    body += String(storage.percent) + "% used";
  }
  body += "</strong><span class='metric-note'>";
  if (!storage.valid) {
    body += "The cube could not measure its own storage partition.";
  } else {
    body += String(storage.historyBytes / 1024) + " KB of records in " +
            String(storage.totalBytes / 1024) + " KB. ";
    body += storage.trimmed
                ? "Full — the oldest sessions are being deleted to make room."
                : "Nothing is deleted until it fills.";
    if (storage.dropping) {
      body += " " + String(storage.droppedRecords) + " not saved since boot.";
    }
  }
  body += "</span></article>";
  body += "<article><b>Time</b><strong>";
  body += timeValid() ? timeText() + " <span class='muted'>" + dateText() + "</span>"
                      : String("Not set yet");
  // The sync sits with the clock it corrects. Below the grid it spanned the
  // page on a card of its own, and read as an action on the whole device.
  body += "</strong><form class='card-action' method='post' action='/sync'>"
          "<button class='secondary'>Sync time now</button></form></article>";
  // Volts alone answer nothing for an owner, so the charge estimate leads and
  // the raw reading stays underneath it. One held reading serves the whole card
  // - the percentage and the voltage used to be two separate ADC bursts taken
  // milliseconds apart, so the figure and the number said to justify it could
  // and did disagree.
  const BatteryReading& cell = hardware_->battery();
  const BatteryLevel level =
      cell.valid ? batteryLevelFor(cell.millivolts, cell.percent, cell.charging)
                 : BatteryLevel::Fine;
  // The card leads with time left, as the glass's menu does, beside a ring that
  // is the dashboard's own rhythm dial filled to the charge. Under it, what the
  // figure rests on - a slope measured over so many minutes, or this cube's
  // earlier charges - because an owner can weigh the two differently and
  // should be allowed to; and the last discharge run, the one figure here that
  // is a measurement rather than an extrapolation.
  body += "<article id='battery' class='battery-card";
  if (level != BatteryLevel::Fine) body += " low";
  body += "'><b>Battery</b>";
  if (!cell.valid) {
    body += "<strong>Reading</strong><span class='metric-note'>The first sample "
            "lands a second after boot.</span></article>";
  } else {
    const uint8_t pct = cell.percent > 100 ? 100 : cell.percent;
    body += "<div class='battery-row'><div class='rhythm-dial share-dial' role='img' "
            "aria-label='";
    body += pct;
    body += "% charge' style='--fill:";
    body += static_cast<uint32_t>(pct) * 36U / 10U;
    body += "'><span class='rhythm-pct'>";
    body += pct;
    body += "<small>%</small></span></div><div><strong>";
    char remaining[BATTERY_TEXT_SIZE];
    batteryRemainingText(cell.minutesRemaining, cell.charging, remaining,
                         sizeof(remaining));
    body += remaining;
    if (!cell.charging && cell.minutesRemaining > 0) body += " left";
    body += "</strong><span class='metric-note'>";
    if (cell.charging) {
      // Said plainly rather than left to be inferred from the word above it.
      // The cube has no charge-status line to read, so "charging" is a reading
      // of the voltage's behaviour, and an owner comparing it against a lit
      // charger LED deserves to know which of the two is guessing.
      body += "Inferred from the voltage rising. ";
    } else if (cell.drainCentiPerHour > 0) {
      body += "Draining ";
      body += cell.drainCentiPerHour / 100U;
      body += '.';
      body += (cell.drainCentiPerHour % 100U) / 10U;
      body += "% an hour. ";
    }
    body += String(cell.millivolts / 1000.0f, 2);
    body += " V at the cell.</span>";
    body += "<span class='metric-note'>";
    if (level == BatteryLevel::Critical) {
      body += "<span class='session-flag warn'>Critical</span> ";
    } else if (level == BatteryLevel::Low) {
      body += "<span class='session-flag warn'>Low</span> ";
    }
    if (cell.charging) {
      body += "The estimate starts again once it is unplugged.";
      // The same inference, read as the cable (powerProfileFor()), and its
      // limits beside it: the owner sees the boosts and deserves to know why
      // they start late and stop a minute or so after the cable comes out.
      body += "</span><span class='metric-note'><b>On USB power.</b> ";
      body += (config_->data().buddyFlags & BUDDY_SAME_ON_USB)
                  ? "When plugged in is Same as on battery, so nothing changes. "
                  : "Pip moves more smoothly and the cube answers faster. ";
      body += "The cube cannot see the cable, only the charge, so it notices "
              "power a few minutes after it arrives and its leaving within a "
              "minute or two.";
    } else if (cell.source == BatteryEstimateSource::Measured) {
      body += "Measured over ";
      body += cell.measuredMinutes;
      body += cell.measuredMinutes == 1 ? " minute." : " minutes.";
    } else if (cell.source == BatteryEstimateSource::Learned) {
      body += "From earlier charges, until a new slope is measured.";
    } else {
      body += "Measuring the slope; a first figure takes about ten minutes.";
    }
    body += "</span></div></div>";
    const BatteryRunLog& run = config_->batteryLearning().run;
    body += "<span class='metric-note'>";
    if (run.lastSeconds != 0) {
      char length[BATTERY_RUN_TEXT_SIZE];
      batteryRunLengthText(run.lastSeconds, length, sizeof(length));
      body += "Last charge lasted <b>";
      body += length;
      body += "</b>, ";
      body += run.lastFrom;
      body += "% to ";
      body += run.lastTo;
      body += "%, on ";
      body += run.lastProfile < POWER_PRESET_COUNT ? POWER_PRESETS[run.lastProfile].name
                                                   : "custom screen settings";
      body += ".";
    } else if (run.runStart != 0) {
      body += "Timing this charge from ";
      body += run.runFrom;
      body += "%; its length appears here once it ends.";
    } else {
      body += "Unplug at 90% or more with the clock set, and the next charge's "
              "length appears here.";
    }
    body += "</span></article>";
  }
  body += "<article><b>Touch / motion sensor</b><strong>";
  body += hardware_->touchAvailable() ? "Working" : "Not responding";
  body += " / ";
  body += hardware_->imuAvailable() ? "Working" : "Not responding";
  body += "</strong></article>";
  // The largest block, not just the total, and that is the whole reason this
  // card exists. When the stylesheet was inline, the two biggest pages failed
  // to render on a heap that still had well over a hundred kilobytes free -
  // free, but in pieces, and none of them big enough for the page. A total on
  // its own would have said everything was fine while the owner was looking at
  // a blank Settings page, so the figure that actually predicts the failure is
  // the one printed large.
  const uint32_t freeHeap = ESP.getFreeHeap();
  const uint32_t largestBlock = ESP.getMaxAllocHeap();
  body += "<article><b>Memory</b><strong>" + String(largestBlock / 1024) +
          " KB block</strong><span class='metric-note'>" +
          String(freeHeap / 1024) + " KB free in total";
  if (ESP.getPsramSize() == 0) body += ", no PSRAM detected";
  body += ". The largest single block is what a page has to fit into.";
  body += "</span></article>";
  body += "</div>";
  // The focus link has its own page (/focus). It sat halfway down this one,
  // under the network forms, and owners did not find it; what stays is the
  // way there, above the folds so it is never one of the things put away.
  // Drawn as Today's tip card, so the same way in looks the same on both pages.
  body += "<section id='focus-link' class='tip-card'>" LOCK_MARK_SVG "<div><h2>Focus link</h2>"
          "<p class='muted'>Lets a browser add-on or phone shortcut quiet "
          "distractions while you work.</p></div>"
          "<a class='button' href='/focus'>Set up the focus link &rarr;</a></section>";

  // Wi-Fi, automation, the PIN and the signed-in browsers: errands an owner
  // runs once or rarely, which were four headings and seven forms below the
  // readouts. Folded the way History's export and delete are, each opens on
  // its own when it is carrying the outcome of what the owner just did, or
  // when a link names it (the script at the end).
  const DeviceConfig& c = config_->data();
  const String saved = server_.arg("saved");
  const String wifiCode = server_.arg("wifi");
  const String automation = server_.arg("automation");
  const String browsers = server_.arg("browsers");
  body += "<h2>Network and access</h2>";

  // ---------------------------------------------------------------- Wi-Fi
  {
    uint8_t savedNetworks = 0;
    for (uint8_t slot = 1; slot <= NETWORK_SLOTS; ++slot) {
      if (networkSsid(c, slot)[0] != '\0') ++savedNetworks;
    }
    String state;
    if (radioOff_) {
      state += "Radio off";
    } else if (wifiConnected()) {
      state += "On ";
      state += htmlEscape(WiFi.SSID());
    } else {
      state += "Not connected";
    }
    state += ", ";
    state += String(savedNetworks);
    state += savedNetworks == 1 ? " network saved" : " networks saved";
    foldStart(body, "wifi", "Wi-Fi", state, wifiCode.length() > 0);
  }
  body += wifiChangeNotice(wifiCode);
  // Read from efuse at boot rather than WiFi.macAddress(): the station netif
  // does not exist until the STA-enable edge, and the core's accessor formats a
  // zeroed buffer before then. That window includes the whole setup portal,
  // which is exactly when someone wants this to pin a DHCP reservation - or to
  // register the cube on a campus or office device network (see Help).
  body += "<p class='muted'>On a router's list this cube is <b>";
  body += hostname_;
  body += "</b>, with the MAC address <b>";
  body += macText_;
  body += "</b> - what a device-registration page asks for, and also under "
          "<b>WiFi status</b> in the cube's menu. Its setup network is <b>";
  body += htmlEscape(setupSsid_);
  body += "</b>.</p>";
  // Four networks, each a name and a password, and the field names the
  // handler reads: ssid and password for the first, ssidN and passwordN for
  // the rest. The first is the one setup saved and cannot be left out.
  body += "<form method='post' action='/wifi'><h3>Network 1";
  if (joinedNetwork(1)) body += " <span class='muted'>· joined now</span>";
  body += "</h3><label>SSID<input maxlength='32' name='ssid' value='";
  body += htmlEscape(c.wifiSsid);
  body += "'></label><label>Password (leave blank to keep current)<input type='password' maxlength='64' name='password'></label>";
  // The other three are for a hotspot or a second desk, and most cubes never
  // use them. They fold away until one is saved, and a fold that holds a
  // saved network arrives open, so nothing stored is ever out of sight.
  {
    bool extras = false;
    for (uint8_t slot = 2; slot <= NETWORK_SLOTS; ++slot) {
      if (networkSsid(c, slot)[0] != '\0') extras = true;
    }
    body += extras ? "<details class='advanced' open>" : "<details class='advanced'>";
  }
  body += "<summary>More networks</summary><p class='muted'>Optional - a phone "
          "hotspot, a second office, somewhere you work now and then. Each "
          "attempt to connect tries every saved network in turn, for up to "
          "fifteen seconds each.</p>";
  for (uint8_t slot = 2; slot <= NETWORK_SLOTS; ++slot) {
    const String n = String(slot);
    body += "<h3>Network ";
    body += n;
    if (joinedNetwork(slot)) body += " <span class='muted'>· joined now</span>";
    body += "</h3><label>SSID<input maxlength='32' name='ssid";
    body += n;
    body += "' value='";
    body += htmlEscape(networkSsid(c, slot));
    body += "'></label><label>Password (leave blank to keep current)<input type='password' maxlength='64' name='password";
    body += n;
    body += "'></label>";
  }
  // Last joined first is the default. Network 1 first is for an owner whose
  // first network should win whenever it is in range, at the cost of a stage
  // spent on it at every other desk.
  body += "<input type='hidden' name='orderset' value='1'>"
          "<label><input type='checkbox' name='slotorder' value='1'";
  if (c.ext.networkJoinOrder == NETWORK_ORDER_BY_SLOT) body += " checked";
  body += "> Always try network 1 first</label><p class='muted'>Otherwise the "
          "network the cube joined last is tried first, so a cube carried "
          "between home and work finds the right one sooner.</p></details>"
          "<p class='muted'>A new network is joined before it is saved: if it "
          "will not connect, the old one stays.</p>"
          "<button>Save and reconnect</button></form>";
  if (c.offlineMode) {
    body += "<p class='muted'>Offline mode is on: the radio is off and this page will "
            "stop answering. Switch it back on from the Wi-Fi entry in the cube's menu.</p>";
  }
  body += "</div></details>";

  // ----------------------------------------------------------- Automation
  // The webhook out and the control token in.
  foldStart(body, "automation", "Automation",
            c.webhookUrl[0] != '\0' ? String("Webhook set") : String("No webhook"),
            automation.length() > 0);
  if (automation == "saved") {
    body += "<p class='muted' role='status'>Webhook saved.</p>";
  } else if (automation == "bad") {
    body += "<p class='error' role='alert'>Not saved: the address must start with http:// and be "
            "under 128 characters.</p>";
  } else if (automation == "failed") {
    body += "<p class='error' role='alert'>The cube could not store the webhook. Try again.</p>";
  } else if (automation == "resent") {
    body += "<p class='muted' role='status'>The current phase will be sent again now.</p>";
  }
  body += "<p class='muted'>For things on your own network - a Home Assistant "
          "automation, a lamp, a phone shortcut. Nothing here is needed to use "
          "the cube.</p><h3>Webhook</h3>"
          "<form method='post' action='/automation'>"
          "<label>Webhook address<input name='webhook' maxlength='128' placeholder='http://192.168.1.20:8123/api/webhook/pomo' value='";
  body += htmlEscape(c.webhookUrl);
  // The example is one unbroken token, so it stands in its own block where it
  // may wrap anywhere; inline in the sentence it ran off a phone's screen.
  body += "'></label><p class='muted'>On every change of phase - running, "
          "paused, asking, complete, break over, idle - the cube sends a short "
          "JSON POST here, such as:</p><p class='prompt'><code>"
          "{\"phase\":\"complete\",\"activity\":\"Writing\",\"seconds\":1500,\"target\":1500}"
          "</code></p><p class='muted'>Plain http only, on your own network. For "
          "an https:// service, run the small relay in the user guide and put "
          "its address here. A post that fails is tried again every 30 seconds, "
          "and the phase is sent again when Wi-Fi returns or after a restart. "
          "Leave blank for none.</p><button>Save webhook</button></form>";
  // The last delivery, so a lamp that is wrong can be told from one that was
  // never reached. The result is the far end's HTTP status, or that nothing
  // answered.
  if (c.webhookUrl[0] != '\0') {
    body += "<p class='muted' role='status'>";
    if (webhookAttempted_[0] == '\0') {
      body += "Nothing sent yet";
      body += wifiConnected() ? "." : ": the cube is offline.";
    } else {
      body += "Last sent: <b>";
      body += webhookAttempted_;
      body += "</b>, ";
      const uint32_t minutesAgo = (loopNow_ - webhookAttemptAt_) / 60000UL;
      if (minutesAgo == 0) {
        body += "under a minute ago, ";
      } else {
        body += String(minutesAgo);
        body += " min ago, ";
      }
      if (webhookAwaiting_) {
        body += "waiting for an answer.";
      } else if (webhookLastStatus_ >= 200 && webhookLastStatus_ < 300) {
        body += "delivered (HTTP ";
        body += String(webhookLastStatus_);
        body += ").";
      } else if (webhookLastStatus_ > 0) {
        body += "refused (HTTP ";
        body += String(webhookLastStatus_);
        body += "). Trying again every 30 seconds.";
      } else {
        body += "no answer. Trying again every 30 seconds.";
      }
    }
    body += "</p><form method='post' action='/automation/resend'>"
            "<button>Send now</button></form>";
  }
  body += "<h3>Control</h3><p class='muted'>To start, pause, resume or end from "
          "a phone shortcut or a script, POST to</p><p class='prompt'><code>http://";
  body += hostname_;
  body += ".local/control</code></p><p class='muted'>with "
          "<code>action=start&amp;side=1</code> (2, 3 or 4), <code>action=pause</code>, "
          "<code>action=resume</code> or <code>action=end</code>, and the token "
          "below as <code>token=</code> or an <code>X-Pomo-Token</code> header. "
          "Start works only on the side the cube is resting on, with nothing "
          "running.</p><label>Control token<input readonly value='";
  body += htmlEscape(c.controlToken);
  body += "'></label><p class='muted'>Unlike the focus link it can change what "
          "the cube is doing, so keep it as you would the PIN. Regenerating the "
          "PIN and setup password replaces it; a new PIN alone does not.</p>"
          "</div></details>";

  // ------------------------------------------------------------- Security
  foldStart(body, "security", "Security", String("The PIN and setup password"),
            saved == "nochange");
  if (saved == "nochange") {
    body += "<p class='error' role='alert'>";
    body += saveNotice(saved);
    body += "</p>";
  }
  // The PIN is read from the glass, not from here. A page that showed it would
  // hand it to anyone holding a signed-in browser or its cookie, and the PIN
  // the updater asks for again would then prove nothing.
  body += "<p>The PIN is shown on the cube: long-press the glass and tap "
          "<b>Device PIN</b> on the ring. The setup password is there too, "
          "under <b>WiFi password</b>.</p>"
          // P3. First, because it costs least: the one an owner whose PIN was
          // seen over their shoulder reaches for, and it leaves the focus lock
          // and phone shortcuts working.
          "<form method='post' action='/security/new-pin'><h3>New PIN only</h3>"
          "<p class='muted'>A new six-digit PIN, and every browser signed out including "
          "this one. The setup password, the focus link and the control token stay as "
          "they are, so the focus lock and phone shortcuts keep working. Read the new "
          "PIN from <b>Device PIN</b> in the cube's menu.</p>"
          "<label>Type NEW PIN to confirm<input name='confirm' autocomplete='off' "
          "autocapitalize='off' spellcheck='false' required pattern='NEW PIN' "
          "title='Type NEW PIN in capitals'></label>"
          "<button class='danger'>Issue a new PIN</button></form>"
          // One unconfirmed press used to change the PIN, change the setup
          // network's password, and sign every browser out - including this
          // one, landing on a bare sign-in page with no account of what had
          // happened. It is now gated the way deleting history is, and says
          // what it will do before it does it.
          "<form method='post' action='/security/regenerate'><h3>Regenerate PIN and setup password</h3>"
          "<p class='muted'>This gives the cube a new six-digit PIN and a new password for "
          "<b>";
  body += htmlEscape(setupSsid_);
  body += "</b>, and signs out every browser including this one. "
          "It also replaces the focus link and the control token, so any add-on or "
          "shortcut reading them will need the new ones. "
          // Named entries rather than "under its menu". This page is now the
          // only place the swap happens - the cube's own Regenerate entry is
          // gone - and the press signs this browser out, so the sentence has
          // to leave the reader able to find the new credentials on the glass
          // with no browser to help them.
          "Long-press the cube and read the new pair from <b>Device PIN</b> and "
          "<b>WiFi password</b> in its menu.</p>"
          "<label>Type REGENERATE to confirm<input name='confirm' autocomplete='off' autocapitalize='off' spellcheck='false' required pattern='REGENERATE' title='Type REGENERATE in capitals'></label>"
          "<button class='danger'>Regenerate PIN and AP password</button></form>"
          "</div></details>";

  // ----------------------------------------------------- Signed-in browsers
  // The only way out of a signed-in browser, and now of any other one too. The
  // mobile tab bar has no room for another entry, so it lives on the page that
  // already holds the rest of the device's own housekeeping.
  {
    uint8_t signedIn = 0;
    for (uint8_t i = 0; i < SESSION_SLOTS; ++i) {
      if (sessions_.slots[i].used) ++signedIn;
    }
    String state = String(signedIn);
    state += signedIn == 1 ? " browser signed in" : " browsers signed in";
    foldStart(body, "browsers", "Signed-in browsers", state, browsers.length() > 0);
  }
  if (browsers == "signedout") {
    body += "<p class='cal-live ready' role='status'>That browser is signed out. "
            "It will be asked for the PIN next time it opens a page.</p>";
  } else if (browsers == "self") {
    body += "<p class='error' role='alert'>That is this browser. Use Sign out below.</p>";
  } else if (browsers == "gone") {
    body += "<p class='error' role='alert'>That browser was already signed out.</p>";
  }
  body += "<p class='muted'>Up to four browsers stay signed in for thirty days. A fifth "
          "sign-in replaces the oldest. Names come from what each browser says it is.</p><ul class='browsers'>";
  {
    const int8_t own = matchSession(server_.header("Cookie"));
    for (uint8_t i = 0; i < SESSION_SLOTS; ++i) {
      const StoredSession& slot = sessions_.slots[i];
      if (!slot.used) continue;
      body += "<li><b>";
      // Fixed words only (browserLabel()), but escaped anyway: the table is
      // read back from flash, and flash is not where trust comes from.
      body += sessions_.labels[i][0] ? htmlEscape(String(sessions_.labels[i]))
                                     : String("A browser");
      body += "</b>";
      if (i == own) body += " (this browser)";
      body += "<span class='muted'> Signed in ";
      body += slot.issued ? stampText(static_cast<time_t>(slot.issued))
                          : String("before the clock was set");
      body += ". ";
      if (i == own) {
        body += "In use now.";
      } else if (sessionSeenAt_[i] == 0) {
        body += "Not seen since the cube restarted.";
      } else {
        const uint32_t minutes = (loopNow_ - sessionSeenAt_[i]) / 60000UL;
        if (minutes == 0) {
          body += "Seen under a minute ago.";
        } else if (minutes < 120) {
          body += "Seen ";
          body += String(minutes);
          body += " min ago.";
        } else {
          body += "Seen ";
          body += String(minutes / 60);
          body += " h ago.";
        }
      }
      body += "</span>";
      if (i != own) {
        body += "<form method='post' action='/sessions/revoke'>"
                "<input type='hidden' name='slot' value='";
        body += String(i);
        body += "'><button class='danger'>Sign out</button></form>";
      }
      body += "</li>";
    }
  }
  body += "</ul><p class='muted'>Signing out clears this browser's session. The cube "
          "keeps running, and the PIN lets you back in.</p>"
          "<form method='post' action='/logout'><button>Sign out this browser</button></form>"
          "</div></details>";

  // ---------------------------------------------------------------- Restart
  // Here rather than on the glass: the menu's last segment is Today now. The
  // confirm() is a convenience, not the guard - the restart loses nothing.
  foldStart(body, "restart", "Restart", String("Restart the cube"), false);
  body += "<p class='muted'>Closes and saves any running timer, then restarts. "
          "Settings and history are kept. The board's RESET key, where the case "
          "leaves it reachable, restarts it too, without saving the timer's "
          "last minute.</p>"
          "<form method='post' action='/restart' "
          "onsubmit=\"return confirm('Restart the cube now?')\">"
          "<button>Restart cube</button></form></div></details>";

  // ------------------------------------------------------ Firmware update
  // F1 and F2 (ConnectivityUpdate.cpp): the upload, what the last update
  // did, and the release notice's switch.
  appendUpdateFold(body);

  // --------------------------------------------------------- Settings backup
  // D3. One file of the owner's choices, to take to a reset or a new cube. It
  // never carries a credential or a network (CoreBackup.h), so it is said
  // here as plainly as the diagnostic report says what it leaves out.
  body += "<h2>Keeping your settings</h2>";
  {
    const String backup = server_.arg("backup");
    foldStart(body, "settings-backup", "Settings backup",
              String("Download, or restore from a file"), backup.length() > 0);
    if (backup == "restored") {
      body += "<p class='cal-live ready' role='status'>Settings restored from the "
              "file. Sides, Settings and Today show them now.</p>";
    } else if (backup == "failed") {
      body += "<p class='error' role='alert'>The file was read, but the cube could "
              "not store it. Nothing has changed. Try again.</p>";
    } else if (backup == "schema") {
      body += "<p class='error' role='alert'>Nothing was restored. That file is from "
              "settings version ";
      body += htmlEscape(server_.arg("found").substring(0, 10));
      body += ". This firmware, ";
      body += POMO_FIRMWARE_VERSION;
      body += ", reads backups taken on 2.1.1 or later, up to its own. If the file "
              "came from a cube on newer firmware, update this one first.</p>";
    } else if (backup == "bad") {
      body += "<p class='error' role='alert'>Nothing was restored. The file's <code>";
      body += htmlEscape(server_.arg("field").substring(0, 40));
      body += "</code> is missing or outside what the cube allows. A file edited by "
              "hand has to keep every field, in range.</p>";
    } else if (backup == "notbackup") {
      body += "<p class='error' role='alert'>Nothing was restored. That is not a "
              "Pomocube settings backup. A history export goes in on the History "
              "page instead.</p>";
    } else if (backup == "toolarge") {
      body += "<p class='error' role='alert'>Nothing was restored. That file is "
              "empty or far larger than a settings backup.</p>";
    }
  }
  body += "<p class='muted'>One file of every choice on the cube: the sides, their "
          "names, colours and targets, rest days, breaks, the reminders, the glass "
          "and the clock. It never holds the PIN, the setup password, the focus or "
          "control link, or any Wi-Fi network or password, so it is safe to keep "
          "anywhere.</p>"
          "<p class='actions'><a class='button' href='/settings-backup.json' "
          "download>Download settings</a></p>"
          "<form method='post' action='/settings/restore' enctype='multipart/form-data' "
          "onsubmit=\"return confirm('Replace this cube\\'s settings with the file\\'s?')\">"
          "<label>Restore from a backup file<input type='file' name='backup' "
          "accept='.json,application/json' required></label>"
          "<p class='muted'>Every field is checked as the forms check it. A backup "
          "from 2.1.1 or any later firmware up to this one is read; one from newer "
          "firmware is refused whole. This cube keeps its own Wi-Fi networks, PIN, "
          "links and calibration.</p>"
          "<button class='secondary'>Restore settings</button></form>"
          "</div></details>";

  // ------------------------------------------------------ Diagnostic report
  // For when something is wrong and the owner is asked what the cube says.
  // The report is fetched and copied by the script below rather than written
  // into this page, which is already the largest the cube sends.
  body += "<h2>Reporting a problem</h2>";
  {
    String state = "Last start: ";
    state += resetCauseText(Log.resetCause());
    foldStart(body, "diagnostics", "Diagnostic report", state,
              server_.arg("diag").length() > 0);
  }
  if (server_.arg("diag") == "cleared") {
    body += "<p class='cal-live ready' role='status'>Crash records cleared. The "
            "next report starts from here.</p>";
  }
  body += "<p class='muted'>If the cube misbehaves, this report tells the developer "
          "what it found: the firmware, a check of the board, memory, Wi-Fi, recent "
          "restarts and crashes, and the last few kilobytes of its log. It leaves "
          "out network names, addresses, the MAC address, the PIN, passwords and "
          "activity names, so it is safe to paste into a public issue.</p>"
          "<button type='button' id='diag-copy'>Copy report</button>"
          "<p id='diag-status' class='muted' role='status'></p>"
          "<textarea id='diag-text' class='diag-text' readonly hidden "
          "aria-label='Diagnostic report' spellcheck='false'></textarea>"
          "<p class='muted'>Then paste it into a <a href='";
  body += POMO_ISSUES_URL;
  body += "' target='_blank' rel='noopener'>bug report</a>, or <a "
          "href='/diagnostics.txt' download='pomocube-diagnostics.txt'>download "
          "it as a file</a>.</p>"
          "<form method='post' action='/diagnostics/clear'><p class='muted'>Once a "
          "problem is fixed, clear the restart history, the crash dump and the "
          "kept log so the next report starts clean.</p>"
          "<button class='secondary'>Clear crash records</button></form>"
          "</div></details>";
  // execCommand first: the cube is served over plain http, where the
  // Clipboard API is withheld, and the selection it leaves is the fallback
  // the status line then asks the owner to copy by hand.
  body += "<script>(function(){var b=document.getElementById('diag-copy'),"
          "t=document.getElementById('diag-text'),s=document.getElementById('diag-status');"
          "if(!b)return;var by='Selected below. Press Ctrl+C, or Command-C on a Mac, to copy it.',"
          "done='Copied. Paste it into the bug report.';"
          "b.addEventListener('click',function(){s.textContent='Reading the report\u2026';"
          "fetch('/diagnostics.txt',{cache:'no-store'}).then(function(r){if(!r.ok)throw 0;"
          "return r.text();}).then(function(x){t.value=x;t.hidden=false;t.focus();t.select();"
          "var ok=false;try{ok=document.execCommand('copy');}catch(e){}"
          "if(ok){s.textContent=done;}else if(navigator.clipboard&&window.isSecureContext){"
          "navigator.clipboard.writeText(x).then(function(){s.textContent=done;},"
          "function(){s.textContent=by;});}else{s.textContent=by;}})"
          ".catch(function(){s.textContent='The cube did not send the report. Reload "
          "the page and try again.';});});})();</script>";
  // ---------------------------------------------------------- Factory reset
  // Last on the page, under its own heading, so it is never the next thing
  // below a routine control. The full account of what is lost, the export
  // state and the final button are on the second step, not here: this page is
  // already the largest the cube sends, and the history count reads the file.
  body += "<h2>Starting over</h2>";
  {
    const String reset = server_.arg("reset");
    foldStart(body, "factory-reset", "Factory reset",
              String("Erase everything on the cube"), reset.length() > 0);
    if (reset == "mismatch") {
      body += "<p class='error' role='alert'>Nothing was erased. Tick the box "
              "and type RESET in capitals to continue.</p>";
    } else if (reset == "busy") {
      body += "<p class='error' role='alert'>Nothing was erased. A session is "
              "open on the cube: end it first, so the reset does not cut it "
              "short.</p>";
    } else if (reset == "expired") {
      body += "<p class='error' role='alert'>Nothing was erased. That last check "
              "had run out, or was opened in another browser. Start again "
              "here.</p>";
    }
  }
  body += "<p class='error'>A factory reset erases everything on the cube and "
          "cannot be undone. Only the firmware stays.</p>";
  appendFactoryResetLosses(body);
  body += "<p class='muted'>Afterwards the cube restarts into first-time setup, "
          "as it was out of the box. <a href='/history#export'>Export your "
          "history</a> first if you want to keep it. The next step shows what "
          "this cube would lose and asks once more.</p>";
  if (remoteGlass_.sessionActive) {
    body += "<p class='error'>A session is open on the cube. End it before "
            "resetting.</p>";
  }
  body += "<form method='post' action='/factory-reset/check'>"
          "<label><input type='checkbox' name='understand' "
          "value='yes' required> I understand that everything on the cube will be "
          "erased permanently</label>"
          "<label>Type RESET to confirm<input name='confirm' autocomplete='off' "
          "autocapitalize='off' spellcheck='false' required pattern='RESET' "
          "title='Type RESET in capitals'></label>"
          "<button class='danger'>Continue to the last check</button></form>"
          "</div></details>";
  body += foldFromHashScript();
  body += "</main>";
  // The control link's token is on this page: keep it out of the disk cache.
  server_.sendHeader("Cache-Control", "no-store");
  sendPage(200, "Status", body);
}

namespace {
// A plain-text response written through Print in pieces of a few hundred
// bytes, so the report is never held whole: it runs to several kilobytes and
// is asked for on exactly the cubes whose heap may be the problem.
class ChunkedText : public Print {
 public:
  explicit ChunkedText(WebServer& server) : server_(server) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t size) override {
    for (size_t i = 0; i < size; ++i) {
      buffer_[used_++] = static_cast<char>(data[i]);
      if (used_ == sizeof(buffer_)) flush();
    }
    return size;
  }
  using Print::write;
  void flush() override {
    if (used_) server_.sendContent(buffer_, used_);
    used_ = 0;
  }

 private:
  WebServer& server_;
  char buffer_[384];
  size_t used_ = 0;
};

const char* yesNo(bool value) { return value ? "yes" : "no"; }
}  // namespace

// The diagnostic report: what a developer needs to diagnose a fault, as plain
// text an owner can paste into an issue. It names no network, address, MAC,
// PIN, password or activity - the kept log has those hidden at the source
// (DiagnosticLog::hide()) - because the place it is pasted is public.
void Connectivity::handleDiagnostics() {
  if (!authenticated()) return requireLogin();
  server_.sendHeader("Cache-Control", "no-store");
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.send(200, "text/plain; charset=utf-8", "");
  ChunkedText out(server_);

  out.println("Pomocube diagnostic report");
  out.println("Leaves out network names, addresses, the MAC address, the PIN, "
              "passwords and activity names.");
  if (timeValid()) {
    out.print("Written: ");
    out.print(dateText());
    out.print(" ");
    out.println(timeText());
  } else {
    out.println("Written: clock not set");
  }

  char build[16] = "";
  esp_app_get_elf_sha256(build, sizeof(build));
  out.println("\n== Firmware ==");
  out.printf("Pomocube v%s, settings schema %lu, build %s\n", POMO_FIRMWARE_VERSION,
             static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION), build);
  out.printf("Arduino core %s, ESP-IDF %s\n", ESP_ARDUINO_VERSION_STR,
             esp_get_idf_version());

  out.println("\n== Board ==");
  out.printf("Chip: %s revision %u, %u MHz now\n", ESP.getChipModel(),
             static_cast<unsigned>(ESP.getChipRevision()),
             static_cast<unsigned>(getCpuFrequencyMhz()));
  out.printf("Flash: %lu MB, PSRAM: %lu KB\n",
             static_cast<unsigned long>(ESP.getFlashChipSize() / (1024UL * 1024UL)),
             static_cast<unsigned long>(ESP.getPsramSize() / 1024UL));
  out.print("Board check: ");
  out.println(boardVerdictText(hardware_->boardCheck()));
  const uint8_t* chip = hardware_->touchChipInfo();
  if (chip[0] || chip[1] || chip[2]) {
    out.printf("Touch controller: answered, chip 0x%02X project 0x%02X firmware 0x%02X; "
               "working now: %s\n", chip[0], chip[1], chip[2],
               yesNo(hardware_->touchAvailable()));
  } else {
    out.println("Touch controller: has not answered since this start");
  }
  if (hardware_->imuAvailable()) {
    out.printf("Motion sensor: answered at 0x%02X\n", hardware_->imuAddress());
  } else {
    out.println("Motion sensor: not found");
  }
  out.print("Display buffer: ");
  out.println(yesNo(hardware_->buffered()));
  if (hardware_->buffered()) {
    static const char* const DEPTH[] = {"16-bit", "12-bit", "7-bit"};
    const uint8_t level = hardware_->paletteLevel();
    out.printf("Display palette: %u colours held, %s%s\n",
               static_cast<unsigned>(hardware_->paletteUsed()),
               DEPTH[level < 3 ? level : 2],
               level ? " (coarsened since this start)" : "");
  }

  out.println("\n== Memory ==");
  out.printf("Free now: %lu KB, largest block %lu KB\n",
             static_cast<unsigned long>(ESP.getFreeHeap() / 1024UL),
             static_cast<unsigned long>(ESP.getMaxAllocHeap() / 1024UL));
  out.printf("Lowest since this start: %lu KB free, %lu KB largest block\n",
             static_cast<unsigned long>(Log.lowestFreeHeap() / 1024UL),
             static_cast<unsigned long>(Log.lowestLargestBlock() / 1024UL));

  out.println("\n== Storage ==");
  const HistoryStore::StorageUsage storage = history_->usage();
  if (!storage.valid) {
    out.println("History partition: cannot be read");
  } else {
    out.printf("History: %u%% used, %lu KB of records in %lu KB; trimmed: %s; "
               "not saved since start: %lu\n",
               static_cast<unsigned>(storage.percent),
               static_cast<unsigned long>(storage.historyBytes / 1024UL),
               static_cast<unsigned long>(storage.totalBytes / 1024UL),
               yesNo(storage.trimmed),
               static_cast<unsigned long>(storage.droppedRecords));
  }

  out.println("\n== State ==");
  out.print("Device: ");
  out.println(deviceState_);
  out.print("Setup complete: ");
  out.println(yesNo(config_->isSetupComplete()));
  out.print("Clock set: ");
  out.println(yesNo(timeValid()));

  out.println("\n== Wi-Fi ==");
  uint8_t savedNetworks = 0;
  for (uint8_t slot = 1; slot <= NETWORK_SLOTS; ++slot) {
    if (networkSsid(config_->data(), slot)[0] != '\0') ++savedNetworks;
  }
  if (radioOff_) {
    out.println("Radio: off (offline mode)");
  } else if (wifiConnected()) {
    out.printf("Joined: yes, signal %d dBm, channel %u\n",
               static_cast<int>(WiFi.RSSI()), static_cast<unsigned>(WiFi.channel()));
  } else {
    const char* why = disconnectCauseText(disconnectCause());
    out.print("Joined: no. ");
    out.println(why[0] ? why : "No attempt has finished yet.");
    out.print("Retrying every 15 minutes: ");
    out.println(yesNo(backoff_));
  }
  out.printf("Saved networks: %u\n", static_cast<unsigned>(savedNetworks));
  out.print("Local address (mDNS): ");
  out.println(mdnsActive() ? "working" : "unavailable");
  out.print("Setup network broadcasting: ");
  out.println(yesNo(accessPointLive()));

  out.println("\n== Power ==");
  const BatteryReading& cell = hardware_->battery();
  if (cell.valid) {
    out.printf("Battery: %u%%, %u mV, charging (inferred from the voltage): %s\n",
               static_cast<unsigned>(cell.percent),
               static_cast<unsigned>(cell.millivolts), yesNo(cell.charging));
    static const char* const SOURCES[] = {"none", "learned", "measured"};
    out.printf("Estimate: %u min, drain %u (1/100 %%/h), source %s, measured over %u min\n",
               static_cast<unsigned>(cell.minutesRemaining),
               static_cast<unsigned>(cell.drainCentiPerHour),
               SOURCES[static_cast<uint8_t>(cell.source) % 3],
               static_cast<unsigned>(cell.measuredMinutes));
  } else {
    out.println("Battery: no reading yet");
  }
  // What the cube has learned about its cell, so a report on a bad estimate
  // carries the prior it was blended with and the last run it rests on.
  const BatteryLearning& learning = config_->batteryLearning();
  out.printf("Learned drain (1/100 %%/h): longest %u, balanced %u, brightest %u, custom %u\n",
             static_cast<unsigned>(learning.drain[0]), static_cast<unsigned>(learning.drain[1]),
             static_cast<unsigned>(learning.drain[2]), static_cast<unsigned>(learning.drain[3]));
  out.printf("Last run: %lu s, %u%% to %u%%, profile %u; open run: %s\n",
             static_cast<unsigned long>(learning.run.lastSeconds),
             static_cast<unsigned>(learning.run.lastFrom),
             static_cast<unsigned>(learning.run.lastTo),
             static_cast<unsigned>(learning.run.lastProfile),
             learning.run.runStart != 0 ? "yes" : "no");

  Log.writeReport(out);
  out.flush();
  server_.sendContent("");
}

// Clears the start history, the kept crash log and the core dump, so the next
// report shows only what happens from here - for after a fault has been fixed.
void Connectivity::handleClearDiagnostics() {
  if (!authenticated()) return requireLogin();
  Log.clearRecords();
  server_.sendHeader("Location", "/status?diag=cleared#diagnostics");
  server_.send(303);
}

void Connectivity::handleRegenerateSecurity() {
  if (!authenticated()) return requireLogin();
  // Checked on the device as well as in the browser: the pattern attribute is
  // the convenience, this is the guard.
  if (server_.arg("confirm") != "REGENERATE") {
    server_.sendHeader("Location", "/status?saved=nochange#security");
    server_.send(303);
    return;
  }
  const String pin = String(config_->data().devicePin);
  regenerateSecurity();
  server_.sendHeader("Set-Cookie", "sid=; Max-Age=0; Path=/");
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  // Redirecting to "/" dropped the owner on an unexplained sign-in page holding
  // a PIN that had just stopped working. The new one is only on the cube, so
  // the page that signs them out is the page that has to say where to find it.
  const String body =
      "<main class='login'><h1>New PIN issued.</h1>"
      "<p class='lede'>Every browser has been signed out, and the setup network's "
      "password has changed too.</p>"
      "<p>Your new six-digit PIN is on the cube: long-press the glass and tap "
      "<b>Device PIN</b> on the ring. The old PIN " + htmlEscape(pin) + " no longer works.</p>"
      "<p class='actions'><a class='button' href='/login'>Sign in again &rarr;</a></p></main>";
  sendPage(200, "New PIN issued", body);
}

// P3: "someone saw my PIN" used to cost four credentials - the setup
// password, both tokens, every browser - so the focus lock and any phone
// shortcut broke with it. This replaces the PIN and nothing else.
void Connectivity::handleRegeneratePin() {
  if (!authenticated()) return requireLogin();
  if (server_.arg("confirm") != "NEW PIN") {
    server_.sendHeader("Location", "/status?saved=nochange#security");
    server_.send(303);
    return;
  }
  const String pin = String(config_->data().devicePin);
  config_->regeneratePin();
  config_->save();
  signOutEveryBrowser();
  server_.sendHeader("Set-Cookie", "sid=; Max-Age=0; Path=/");
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  String body;
  body.reserve(640);
  body += "<main class='login'><h1>New PIN issued.</h1>"
          "<p class='lede'>Every browser has been signed out. The setup network's "
          "password, the focus link and the control token are unchanged.</p>"
          "<p>Your new six-digit PIN is on the cube: long-press the glass and tap "
          "<b>Device PIN</b> on the ring. The old PIN ";
  body += htmlEscape(pin);
  body += " no longer works.</p>"
          "<p class='actions'><a class='button' href='/login'>Sign in again &rarr;</a></p></main>";
  sendPage(200, "New PIN issued", body);
}

// The cube's restart, which used to be the last entry on its menu ring until
// that segment became Today. Nothing is lost by it - a running timer is closed
// and written first - so one press with the browser's own confirmation is
// enough; the press is the decision, and the page says what happens next.
void Connectivity::handleRestart() {
  if (!authenticated()) return requireLogin();
  restartRequested_ = true;
  restartRequestedAt_ = millis();
  String body;
  body.reserve(400);
  body += "<main class='login'><h1>Restarting.</h1>"
          "<p class='lede'>Any running timer was saved first. The cube is back "
          "on its clock in a few seconds.</p>"
          "<p class='actions'><a class='button' href='/status'>Back to device "
          "&rarr;</a></p></main>";
  sendPage(200, "Restarting", body);
}

// ---------------------------------------------------------------------------
// Factory reset
// ---------------------------------------------------------------------------
// Everything the cube holds goes - settings, history, sign-ins, the networks
// it knows, the kept log - and only the firmware stays, so it comes back as it
// left the box with the version it is running now. Two confirmations, because
// unlike deleting history there is no export of the rest to fall back on: the
// Device page's form (a ticked box and a typed word, both checked here, not
// only in the browser) reaches this page, and this page's one button spends a
// token that only the browser which asked can spend, once, for five minutes.

void Connectivity::handleFactoryResetCheck() {
  if (!authenticated()) return requireLogin();
  const char* refusal = nullptr;
  if (server_.arg("confirm") != "RESET" || server_.arg("understand") != "yes") {
    refusal = "mismatch";
  } else if (remoteGlass_.sessionActive) {
    refusal = "busy";
  }
  if (refusal) {
    server_.sendHeader("Location", String("/status?reset=") + refusal + "#factory-reset");
    server_.send(303);
    return;
  }
  for (uint8_t i = 0; i < 2; ++i) {
    snprintf(resetToken_ + i * 8, 9, "%08lX", static_cast<unsigned long>(esp_random()));
  }
  resetTokenAt_ = millis();
  resetTokenSlot_ = matchSession(server_.header("Cookie"));

  String body;
  body.reserve(2200);
  body += "<main class='login'><h1>Last check.</h1>"
          "<p class='lede'>Erasing cannot be undone. Nothing on the cube can be "
          "recovered afterwards, by you or by anyone else.</p>";
  // The one loss an owner can still prevent from here, stated for their cube
  // rather than in general - the History page's delete form does the same.
  if (history_->isEmpty()) {
    body += "<p class='muted'>There is no history on the cube to lose.</p>";
  } else {
    const ExportMark mark = history_->exportMark();
    const bool everExported = mark.positional;
    const uint32_t unexported = everExported ? history_->recordsAfterMark(mark) : 0;
    if (!everExported) {
      body += "<p class='error'>This cube's history has never been exported. "
              "Erasing now loses every session on it.</p>";
    } else if (unexported > 0) {
      body += "<p class='error'>";
      body += String(unexported);
      body += unexported == 1 ? " record has" : " records have";
      body += " been added since your last export. Erasing now loses them.</p>";
    } else {
      body += "<p class='muted'>Everything in the history was in your last "
              "export, so the file you have keeps it.</p>";
    }
    if (!everExported || unexported > 0) {
      body += "<p><a href='/history#export'>Export the history first</a>, then "
              "start the reset again from the Device page.</p>";
    }
  }
  body += "<p>This erases:</p>";
  appendFactoryResetLosses(body);
  body += "<p>The firmware stays, at v";
  body += POMO_FIRMWARE_VERSION;
  body += ". The cube restarts into first-time setup with a new PIN and setup "
          "password, shown on its glass, and leaves your Wi-Fi, so this page will "
          "stop answering.</p>"
          "<p class='muted'>This check lasts five minutes.</p>"
          "<form method='post' action='/factory-reset'>"
          "<input type='hidden' name='token' value='";
  body += resetToken_;
  body += "'><p class='actions'><a class='button secondary' href='/status'>Keep "
          "everything</a> <button class='danger'>Erase everything and restart"
          "</button></p></form></main>";
  sendPage(200, "Factory reset", body);
}

void Connectivity::handleFactoryReset() {
  if (!authenticated()) return requireLogin();
  const uint32_t now = millis();
  const String token = server_.arg("token");
  const bool issued = resetToken_[0] != '\0';
  const bool fresh = issued && !elapsedMs(now, resetTokenAt_, RESET_TOKEN_MS);
  const bool matches = issued && token.length() == strlen(resetToken_) &&
                       token == resetToken_ &&
                       matchSession(server_.header("Cookie")) == resetTokenSlot_;
  const char* refusal = nullptr;
  if (!matches || !fresh) {
    refusal = "expired";
  } else if (remoteGlass_.sessionActive) {
    refusal = "busy";
  }
  // Spent whatever the outcome: a refused press starts again from the Device
  // page, so a token never outlives the one answer it was issued for.
  resetToken_[0] = '\0';
  resetTokenSlot_ = -1;
  if (refusal) {
    server_.sendHeader("Location", String("/status?reset=") + refusal + "#factory-reset");
    server_.send(303);
    return;
  }
  Log.println("[reset] factory reset confirmed from the browser");
  factoryResetRequested_ = true;
  factoryResetRequestedAt_ = now;
  server_.sendHeader("Set-Cookie", "sid=; Max-Age=0; Path=/");
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  String body;
  body.reserve(700);
  body += "<main class='login'><h1>Erasing the cube.</h1>"
          "<p class='lede'>Everything on it is being erased. It restarts by "
          "itself in a few seconds.</p>"
          "<p>It comes back in first-time setup, as it was out of the box. To set "
          "it up again, join the network shown on its glass with the password "
          "shown under it, and the setup page opens.</p>"
          "<p class='muted'>Until then this page, and any bookmark to the cube, "
          "will not answer.</p></main>";
  sendPage(200, "Erasing the cube", body);
}

// Called from the loop, after the page above has had its moment to reach the
// browser. The order matters: the server and the radio first, so neither a
// request nor the Wi-Fi driver writes into NVS after it has been erased.
void Connectivity::performFactoryReset() {
  server_.stop();
  MDNS.end();
  WiFi.disconnect(true, true);
  WiFi.mode(WIFI_OFF);
  config_->eraseEverything();
  history_->formatStorage();
  Log.forgetEverything();
}

// Signs one browser out from another: the phone left on a shared desk, from
// the laptop. Signing out this browser is /logout's job, which also clears the
// cookie, so this refuses the caller's own slot rather than leave it holding a
// cookie that no longer opens anything.
void Connectivity::handleRevokeSession() {
  if (!authenticated()) return requireLogin();
  const long requested = server_.arg("slot").toInt();
  const int8_t own = matchSession(server_.header("Cookie"));
  const char* result = "signedout";
  if (!server_.hasArg("slot") || requested < 0 || requested >= SESSION_SLOTS ||
      !sessions_.slots[requested].used) {
    result = "gone";
  } else if (requested == own) {
    result = "self";
  } else {
    sessions_.slots[requested] = StoredSession{};
    sessions_.labels[requested][0] = '\0';
    sessionSeenAt_[requested] = 0;
    saveSessions();
  }
  server_.sendHeader("Location", String("/status?browsers=") + result + "#browsers");
  server_.send(303);
}

// D3. Streamed: writeSettingsBackup() hands out a field at a time and they go
// in chunks of half a kilobyte, so the file is never held whole.
void Connectivity::handleSettingsBackup() {
  if (!authenticated()) return requireLogin();
  // Dated, so a backup taken before a change does not overwrite the one after.
  char name[40] = "pomocube-settings.json";
  const time_t now = timeValid() ? time(nullptr) : 0;
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    strftime(name, sizeof(name), "pomocube-settings-%Y-%m-%d.json", &local);
  }
  String disposition = "attachment; filename=";
  disposition += name;
  server_.sendHeader("Cache-Control", "no-store");
  server_.sendHeader("Content-Disposition", disposition);
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.send(200, "application/json", "");
  String chunk;
  chunk.reserve(640);
  writeSettingsBackup(config_->data(), POMO_CONFIG_SCHEMA_VERSION, POMO_FIRMWARE_VERSION,
                      static_cast<int64_t>(now), [&](const char* piece) {
                        chunk += piece;
                        if (chunk.length() >= 512) {
                          server_.sendContent(chunk);
                          chunk = "";
                        }
                      });
  if (chunk.length()) server_.sendContent(chunk);
}

// Runs for every chunk before handleSettingsRestoreDone(), so it checks the
// session itself, as the history import does. The file is held whole because
// the reader needs all of it, and dropped the moment it passes the bound.
void Connectivity::handleSettingsRestoreUpload() {
  HTTPUpload& upload = server_.upload();
  if (upload.status == UPLOAD_FILE_START) {
    restoreAuthorised_ = authenticated(false);
    restoreTooLarge_ = false;
    restoreBuffer_ = String();
    if (restoreAuthorised_) restoreBuffer_.reserve(4096);
    return;
  }
  if (!restoreAuthorised_ || restoreTooLarge_) return;
  if (upload.status == UPLOAD_FILE_WRITE) {
    if (restoreBuffer_.length() + upload.currentSize > SETTINGS_BACKUP_MAX_BYTES) {
      restoreTooLarge_ = true;
      restoreBuffer_ = String();
      return;
    }
    restoreBuffer_.concat(reinterpret_cast<const char*>(upload.buf), upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    restoreBuffer_ = String();
  }
}

void Connectivity::handleSettingsRestoreDone() {
  if (!authenticated()) return requireLogin();
  String location = "/status?backup=";
  // On the heap rather than the stack: readSettingsBackup() already holds a
  // candidate copy of the settings there, and this handler runs deep inside
  // the server's own frames.
  std::unique_ptr<DeviceConfig> restored(new (std::nothrow) DeviceConfig());
  char failed[40] = "";
  BackupResult result = BackupResult::TooLarge;
  if (!restoreTooLarge_ && restored) {
    result = readSettingsBackup(restoreBuffer_.c_str(), restoreBuffer_.length(),
                                POMO_CONFIG_SCHEMA_VERSION, config_->data(), *restored,
                                failed, sizeof(failed));
  }
  restoreBuffer_ = String();
  switch (result) {
    case BackupResult::Restored: {
      DeviceConfig& c = config_->data();
      const bool sameHook = strcmp(c.webhookUrl, restored->webhookUrl) == 0;
      c = *restored;
      const bool stored = config_->save();
      // What a saved Settings form puts into effect at once, put into effect
      // here: the glass's level, the zone, and a new address told afresh.
      hardware_->setBrightness(c.activeBrightness);
      installTimezone();
      ntpStarted_ = false;
      if (!sameHook) {
        webhookDelivered_[0] = '\0';
        webhookAttempted_[0] = '\0';
      }
      location += stored ? "restored" : "failed";
      Log.printf("[config] settings restored from a backup%s\n", stored ? "" : ", not stored");
      break;
    }
    case BackupResult::WrongSchema:
      location += "schema&found=";
      location += failed;
      break;
    case BackupResult::BadField:
      location += "bad&field=";
      location += failed;
      break;
    case BackupResult::NotBackup:
      location += "notbackup";
      break;
    case BackupResult::TooLarge:
      location += "toolarge";
      break;
  }
  location += "#settings-backup";
  server_.sendHeader("Location", location);
  server_.send(303);
}
