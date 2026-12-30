#include "Connectivity.h"
#include "DiagnosticLog.h"
#include "FirmwareInfo.h"
#include "FocusGuide.h"
#include "LifeArt.h"
#include "MarkSprite.h"
#include "Theme.h"

#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <mbedtls/sha256.h>
#include <atomic>
#include <esp_app_desc.h>
#include <esp_mac.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

namespace {
constexpr time_t VALID_TIME = 1700000000;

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
constexpr uint8_t SETUP_AP_CHANNEL = 1;
constexpr uint8_t SETUP_AP_CLIENTS = 4;
// Established empirically on the reference board with a standalone sketch that
// swept one access-point factor at a time, and it is the reason
// POMO-CUBE-SETUP was invisible to every client: at the 19.5 dBm ceiling no
// client can demodulate the beacon, while receive continues to work perfectly.
// The sweep's 11 dBm profile was visible where an otherwise byte-identical
// 19.5 dBm profile was not - same channel, same 802.11 b/g/n, same open
// security, same zeroed configuration struct, differing only in this value.
//
// That asymmetry - receive fine, high-power transmit corrupt - is the
// signature of a 3V3 rail that sags under the power amplifier's transmit
// bursts. Requesting less power keeps the burst within what the rail can hold.
// 11 dBm is far more than enough for a setup network a phone is held beside.
//
// Units are quarter-dBm, matching esp_wifi_set_max_tx_power(). This is a
// RADIO-WIDE ceiling, not per-interface, so it applies to station mode too.
constexpr int8_t MAX_TX_POWER_QUARTER_DBM = 44;  // 11.0 dBm
constexpr uint32_t AP_RETRY_MS = 5000;
constexpr uint8_t WIFI_SCAN_RESULT_LIMIT = 12;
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

// Set from the SNTP task when a time server has answered, and read on the loop.
// The callback may do nothing more than this store: it runs on lwIP's thread.
std::atomic<bool> ntpAnswered{false};
void noteNtpAnswer(struct timeval*) { ntpAnswered.store(true); }

// WebServer discards every request header it was not told to keep, so a header
// the firmware means to read has to be named here first. If-None-Match is what
// lets a browser re-validate the stylesheet in 304 bytes instead of 29 KB.
// Accept separates a browser navigating from a program fetching - see the note
// in requireLogin(), which is the only thing that reads it.
// User-Agent names a browser in the Device page's signed-in list, through
// browserLabel(), which keeps only fixed words from it.
const char* KEPT_HEADERS[] = {"Cookie", "If-None-Match", "Accept", "X-Pomo-Token",
                              "User-Agent"};

// jsonEscape() covers the JSON grammar, which is all handleLive() needs: its
// body is served as application/json and never parsed as markup. Seeding the
// same object into a <script> element is a different context - an activity name
// containing </script> would close the block and run whatever followed it, and
// activity names are typed by the owner. An escaped u003C is legal JSON that
// parses back to '<', so it neutralises </script>, <script and <!-- at once
// without changing the value the browser ends up with.
String scriptJson(const String& json) {
  String output;
  output.reserve(json.length() + 16);
  // Built from code points because the escape written literally in this file
  // would be a universal character name, and the compiler would fold it back
  // into the very '<' this exists to remove.
  const char ESCAPED_LT[] = {0x5C, 'u', '0', '0', '3', 'C', 0};
  for (size_t i = 0; i < json.length(); ++i) {
    if (json[i] == '<') {
      output += ESCAPED_LT;
    } else {
      output += json[i];
    }
  }
  return output;
}

// The same digits the glass is showing, formatted from CoreLogic rather than
// from a second copy of the rule - see timerDigitsText().
String liveDigits(uint32_t seconds) {
  char output[TIMER_DIGITS_SIZE];
  timerDigitsText(seconds, output, sizeof(output));
  return String(output);
}

}

void Connectivity::begin(ConfigStore& config, HistoryStore& history,
                         BoardHardware& hardware) {
  config_ = &config;
  history_ = &history;
  hardware_ = &hardware;
  loadSessions();

  // The setup network carries a suffix of its own - the last two bytes of the
  // station MAC, read from efuse because the station interface does not exist
  // yet (see cubeNameSuffix() in CoreLogic.h) - so two cubes being set up in
  // one room can be told apart. The web address stays pomocube.local on every
  // cube: the owner chose one name to remember over a name per board, so two
  // cubes on one network still contend for it (friction log N5).
  uint8_t mac[6] = {0};
  const bool macRead = esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK;
  char suffix[CUBE_SUFFIX_SIZE];
  cubeNameSuffix(macRead ? mac : nullptr, suffix, sizeof(suffix));
  char name[CUBE_SETUP_SSID_SIZE];
  cubeSetupSsid(suffix, name, sizeof(name));
  setupSsid_ = macRead ? String(name) : String("POMO-CUBE-SETUP");
  hostname_ = POMO_MDNS_HOSTNAME;
  char macBuffer[MAC_TEXT_SIZE] = "unavailable";
  if (macRead) macText(mac, macBuffer, sizeof(macBuffer));
  macText_ = macBuffer;
  // The setup network's suffix and the MAC identify one cube, and the report
  // the log feeds may be posted publicly: both go to the console only.
  Log.print("[network] this cube is ");
  Log.hide(setupSsid_.c_str(), "<setup network>");
  Log.printf(" / %s.local (MAC ", hostname_.c_str());
  Log.hide(macText_.c_str(), "<hidden>");
  Log.println(")");

  // The zone goes in before anything reads the clock. It used to be installed
  // only by NTP or by a browser offering the time, so a cube restarted offline
  // stamped and bucketed everything in UTC.
  installTimezone();
  sntp_set_time_sync_notification_cb(noteNtpAnswer);

  const bool hasStationCredentials = config_->data().wifiSsid[0] != '\0';
  const bool provisioning = !config_->isSetupComplete() || !hasStationCredentials;
  // Must precede every other Wi-Fi call: it is only read inside the core's
  // wifiLowLevelInit(), which runs on the first WiFi.mode(). Left at the
  // default the core keeps WIFI_STORAGE_FLASH, so every AP configuration is
  // committed to the nvs partition and reloaded by the next boot.
  //
  // Note the limit: this stops new writes, it cannot clean a profile already
  // stored. esp_wifi_init() loads the stored record before esp_wifi_set_storage()
  // is reached, and WiFi.mode(WIFI_AP) below starts the AP from it - so for the
  // ~150 ms until startSetupAccessPoint() applies the real configuration, the
  // device briefly beacons whatever SSID was last persisted. Harmless, but it
  // is why an existing bad record needs an explicit erase, not just this call.
  WiFi.persistent(false);
  registerWifiEvents();

  // Must precede the first WiFi.mode() that raises STA. WiFiGeneric::mode()
  // applies the stored hostname to the station netif only on the edge where
  // STA is newly enabled, so this same call placed later - next to
  // WiFi.begin(), say - is a silent no-op for the rest of the session.
  //
  // This is the DHCP client hostname, a different namespace from the mDNS name
  // MDNS.begin() claims below. Sharing one string gives a router-published
  // name reachable over ordinary unicast DNS, which still resolves on the
  // networks where multicast .local does not: a separate IoT VLAN, a Windows
  // connection classified Public, or Android Private DNS pinned to DoT.
  WiFi.setHostname(hostname_.c_str());

  WiFi.mode(provisioning ? WIFI_AP : WIFI_STA);
  applyRadioPowerPolicy();
  // Transmit power is deliberately not set here. WiFi.setTxPower() returns
  // false unless STA_STARTED_BIT or AP_STARTED_BIT is already set, and its
  // warning is compiled out at Core Debug Level = None, so a call this early
  // is a silent no-op. It is applied, and checked, once the AP is running.
  delay(150);  // Allow the S3 radio to settle before starting its beacon.
  if (provisioning) {
    startSetupAccessPoint();
  } else {
    beginStationAttempt(millis());
  }

  // Off, because loop() now calls handleClient() several times per pass and
  // each idle call would otherwise sleep a millisecond inside the server. The
  // sketch's own loop already yields; this one is pure cost on a device that is
  // driving a display between requests.
  server_.enableDelay(false);
  server_.collectHeaders(KEPT_HEADERS, sizeof(KEPT_HEADERS) / sizeof(KEPT_HEADERS[0]));
  configureRoutes();
  server_.begin();
}

void Connectivity::registerWifiEvents() {
  if (wifiEventsRegistered_) return;
  wifiEventsRegistered_ = true;
  // Liveness is NOT tracked here. WiFi.AP.started() reads ESP_NETIF_STARTED_BIT,
  // which the core maintains synchronously in the system event task, so it is
  // both simpler and more timely than anything this handler could latch from
  // the user event queue. This handler exists only to count probe requests.
  WiFi.onEvent(
      [this](arduino_event_id_t event, arduino_event_info_t info) {
        (void)info;
        // Counted only. Never log per event: the user event queue is bounded
        // and its producer blocks, so printing here would stall the system
        // event loop under a burst of scanning phones.
        if (event == ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED) probeRequests_ = probeRequests_ + 1;
      },
      ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED);
  // The reason a station attempt failed is only available here, and it is the
  // whole difference between "that password was not accepted" and "that network
  // was not found" - which is the difference between a useful setup step and
  // one that shrugs. Two stores and nothing else, for the same reason as above.
  WiFi.onEvent(
      [this](arduino_event_id_t event, arduino_event_info_t info) {
        (void)event;
        const uint8_t reason = info.wifi_sta_disconnected.reason;
        if (quietLeave_ && ::disconnectCause(reason) == DisconnectCause::Left) {
          quietLeave_ = false;
          return;
        }
        trialDisconnectReason_ = reason;
        trialDisconnected_ = true;
        lastDisconnectReason_ = reason;
        const DisconnectCause cause = ::disconnectCause(reason);
        if (cause == DisconnectCause::NotFound || disconnectWasRefusal(cause)) {
          attemptRefused_ = true;
        }
        if (cause == DisconnectCause::NotFound) stageNotFound_ = true;
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
}

bool Connectivity::startSetupAccessPoint() {
  lastApAttempt_ = millis();

  auto step = [](const char* call, esp_err_t err) -> bool {
    if (err != ESP_OK) {
      Log.printf("[network] %-30s -> %s (%d)\n", call,
                    esp_err_to_name(err), static_cast<int>(err));
    }
    return err == ESP_OK;
  };

  // WiFi.softAPdisconnect() is deliberately never called. In this core it is
  // APClass::clear(), which calls begin() first - starting the very AP it was
  // asked to stop - and then writes an all-zero wifi_config_t with channel 1,
  // i.e. a nameless BSS (AP.cpp: clear()).
  //
  // Keep the station bit if a station connection is already up, so the
  // recovery path gets AP+STA rather than dropping the station.
  const wifi_mode_t currentMode = WiFi.getMode();
  const wifi_mode_t targetMode =
      (currentMode & WIFI_MODE_STA) ? WIFI_AP_STA : WIFI_AP;
  if (currentMode != targetMode && !WiFi.mode(targetMode)) {
    Log.println("[network] setup AP failed: could not enter AP mode");
    apReady_ = false;
    return false;
  }

  const IPAddress address(192, 168, 4, 1);
  const IPAddress subnet(255, 255, 255, 0);
  const bool configured = WiFi.softAPConfig(address, address, subnet);

  // Built by hand rather than via WiFi.softAP(). The core DOES memset its
  // wifi_config_t, so that is not the reason. The reason is that softAP()
  // compares the requested configuration against the current one and skips
  // esp_wifi_set_config() entirely when they match - and that comparison
  // examines neither ssid_len nor beacon_interval, so it can decide "no change
  // needed" while those two fields are in fact wrong. Writing the struct
  // directly always applies it.
  wifi_config_t conf;
  memset(&conf, 0, sizeof(conf));
  const char* password = config_->data().setupPassword;
  const size_t ssidLength = strnlen(setupSsid_.c_str(), sizeof(conf.ap.ssid));
  memcpy(conf.ap.ssid, setupSsid_.c_str(), ssidLength);
  conf.ap.ssid_len = static_cast<uint8_t>(ssidLength);
  conf.ap.channel = SETUP_AP_CHANNEL;
  conf.ap.ssid_hidden = 0;
  conf.ap.max_connection = SETUP_AP_CLIENTS;
  conf.ap.beacon_interval = 100;
  conf.ap.ftm_responder = false;
  if (password != nullptr && strlen(password) >= 8) {
    strncpy(reinterpret_cast<char*>(conf.ap.password), password,
            sizeof(conf.ap.password) - 1);
    conf.ap.authmode = WIFI_AUTH_WPA2_PSK;
    conf.ap.pairwise_cipher = WIFI_CIPHER_TYPE_CCMP;
  } else {
    conf.ap.authmode = WIFI_AUTH_OPEN;
    // pairwise_cipher is left at 0. WIFI_CIPHER_TYPE_NONE is not a legal value
    // here - the driver treats anything below TKIP as invalid and substitutes
    // its own default - and it is unused for an open network anyway.
  }
  // Every remaining field stays zero on purpose. Those are exactly the fields
  // the core's own APClass::create() leaves zero, and WiFi.softAP() works, so
  // the driver is substituting its documented defaults. Do not "fix" them.
  const bool configWritten =
      step("esp_wifi_set_config(AP)", esp_wifi_set_config(WIFI_IF_AP, &conf));

  // Protocol and bandwidth after the configuration, never before it.
  step("esp_wifi_set_protocol(AP)",
       esp_wifi_set_protocol(WIFI_IF_AP, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
                                             WIFI_PROTOCOL_11N));
  step("esp_wifi_set_bandwidth(AP)",
       esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW_HT20));
  // Restated through the policy rather than set here, so the AP and the
  // station cannot end up under two different owners of the same register.
  applyRadioPowerPolicy();
  step("esp_wifi_set_max_tx_power",
       esp_wifi_set_max_tx_power(MAX_TX_POWER_QUARTER_DBM));
  // Deliver AP_PROBEREQRECVED, which IDF masks by default. A rising probe
  // count proves clients are finding the channel and we hear them.
  step("esp_wifi_set_event_mask", esp_wifi_set_event_mask(WIFI_EVENT_MASK_NONE));

  // Readiness is deliberately NOT a conjunction of readback assertions. The
  // driver is documented to normalise several of these fields - it overwrites
  // the AP channel outright in AP+STA mode, and treats ssid_len as an optional
  // input - so asserting them would declare a perfectly good, beaconing AP
  // "failed", withhold the captive portal, and retry forever. Mismatches are
  // reported as warnings; only a failed write or a stopped interface is fatal.
  apReady_ = configured && configWritten && WiFi.AP.started();

  wifi_config_t actual;
  memset(&actual, 0, sizeof(actual));
  if (esp_wifi_get_config(WIFI_IF_AP, &actual) == ESP_OK) {
    if (actual.ap.ssid_hidden != 0) {
      Log.println("[network] WARNING: driver reports the AP as hidden");
    }
    if (actual.ap.ssid_len != ssidLength ||
        memcmp(actual.ap.ssid, setupSsid_.c_str(), ssidLength) != 0) {
      Log.printf("[network] WARNING: driver SSID readback differs "
                    "(len %u vs %u)\n",
                    static_cast<unsigned>(actual.ap.ssid_len),
                    static_cast<unsigned>(ssidLength));
    }
    if (actual.ap.channel != SETUP_AP_CHANNEL) {
      Log.printf("[network] note: driver moved the AP to channel %u "
                    "(expected in AP+STA mode)\n",
                    static_cast<unsigned>(actual.ap.channel));
    }
  }

  uint8_t protocols = 0;
  if (esp_wifi_get_protocol(WIFI_IF_AP, &protocols) == ESP_OK) {
    Log.printf("[network] radio protocol 0x%02X bandwidth HT20 tx %d.%02d "
                  "dBm\n",
                  protocols, MAX_TX_POWER_QUARTER_DBM / 4,
                  (MAX_TX_POWER_QUARTER_DBM % 4) * 25);
  }

  if (apReady_) {
    // The portal follows the AP being up, not the readback matching.
    dns_.stop();
    dns_.start(53, "*", WiFi.softAPIP());
    Log.print("[network] visible setup AP ");
    Log.hide(setupSsid_.c_str(), "<setup network>");
    Log.printf(" at %s (clients %u)\n", WiFi.softAPIP().toString().c_str(),
               SETUP_AP_CLIENTS);
  } else {
    Log.printf("[network] setup AP failed (ip=%d cfg=%d started=%d); "
                  "retrying\n",
                  configured, configWritten, WiFi.AP.started() ? 1 : 0);
  }
  return apReady_;
}

// Whether the radio may doze between beacons, and the one place that decides
// it. Continuous receive costs the better part of 100 mA - more than every
// other part of the cube put together - and the whole of that was being spent
// to shave a beacon interval off the latency of a settings page.
//
// Modem sleep is refused in exactly the cases where someone is waiting on the
// radio and would feel it:
//
//   - the setup access point, where a phone is being provisioned and every
//     pause reads as the cube having failed to come up;
//   - a scan in flight, which is slower and less reliable when the receiver is
//     not listening continuously;
//   - a station that has not associated yet, where sleep would slow the very
//     handshake being waited on;
//   - external power with When plugged in at Livelier (powerProfileFor()),
//     where the battery is not paying for the 100 mA.
//
// Everywhere else - which is the steady state, and so nearly all of the cube's
// life - the cost is up to one DTIM interval of inbound latency, some hundreds
// of milliseconds against a dashboard that polls every five seconds.
void Connectivity::applyRadioPowerPolicy() {
  // Nothing to apply to a radio offline mode has switched off.
  if (radioOff_) return;
  const wifi_mode_t mode = WiFi.getMode();
  const bool accessPointUp = (mode & WIFI_MODE_AP) != 0;
  const bool stationUp = (mode & WIFI_MODE_STA) != 0;
  const bool scanning = WiFi.scanComplete() == WIFI_SCAN_RUNNING;
  const bool mayDoze = stationUp && !accessPointUp && !scanning &&
                       WiFi.isConnected() && !radioAwakeOnPower_;
  const wifi_ps_type_t wanted = mayDoze ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE;
  if (radioPowerSaveApplied_ && wanted == radioPowerSave_) return;

  // WiFi.setSleep() rather than esp_wifi_set_ps() alone: the core caches the
  // setting and reapplies it across mode changes, so going behind it would
  // leave the two disagreeing about what the radio is doing.
  WiFi.setSleep(wanted);
  radioPowerSave_ = wanted;
  radioPowerSaveApplied_ = true;
  Log.printf("[network] radio power save -> %s\n",
                mayDoze ? "modem sleep" : "continuous");
}

void Connectivity::connectStation(uint8_t slot) {
  const DeviceConfig& c = config_->data();
  if (c.wifiSsid[0] == '\0') return;
  // Network 1 stands in for any slot that is empty or out of range: it is the
  // one the owner set the cube up on, and is never empty once setup is done.
  if (slot < 1 || slot > NETWORK_SLOTS || networkSsid(c, slot)[0] == '\0') slot = 1;
  attemptNetwork_ = slot;
  connectStationTo(networkSsid(c, slot), networkPassword(c, slot));
}

void Connectivity::connectStationTo(const char* ssid, const char* password) {
  // Add the station bit; never clear the AP bit. Deriving the mode from
  // apReady_ used to destroy the recovery access point one statement after
  // startSetupAccessPoint() had raised it, because that path calls this
  // function immediately afterwards and apReady_ can still be false.
  const wifi_mode_t currentMode = WiFi.getMode();
  const wifi_mode_t requiredMode =
      static_cast<wifi_mode_t>(currentMode | WIFI_MODE_STA);
  if (currentMode != requiredMode) {
    WiFi.mode(requiredMode);
  }
  applyRadioPowerPolicy();
  WiFi.begin(ssid, password);
  // Reassert the ceiling: it is reset when the radio restarts, and the rail
  // that cannot sustain a full-power beacon cannot sustain full-power station
  // traffic either.
  const esp_err_t powerResult =
      esp_wifi_set_max_tx_power(MAX_TX_POWER_QUARTER_DBM);
  if (powerResult != ESP_OK) {
    Log.printf("[network] esp_wifi_set_max_tx_power -> %s (%d)\n",
                  esp_err_to_name(powerResult), static_cast<int>(powerResult));
  }
  lastWifiAttempt_ = millis();
  ntpStarted_ = false;
  joinNoted_ = false;
  Log.print("[network] connecting to ");
  Log.hide(ssid, "<network>");
  Log.println();
}

void Connectivity::beginWifiScan() {
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;

  // Scanning requires the station interface. Add it without clearing AP mode,
  // otherwise the phone loading setup would be disconnected before results
  // arrive. The scan itself is asynchronous and uses a shorter per-channel
  // dwell to minimise pauses in captive-portal traffic.
  const wifi_mode_t currentMode = WiFi.getMode();
  if (!(currentMode & WIFI_MODE_STA)) {
    const wifi_mode_t scanMode =
        static_cast<wifi_mode_t>(currentMode | WIFI_MODE_STA);
    if (!WiFi.mode(scanMode)) {
      Log.println("[network] Wi-Fi scan could not enable station mode");
      return;
    }
    applyRadioPowerPolicy();
    esp_wifi_set_max_tx_power(MAX_TX_POWER_QUARTER_DBM);
  }

  WiFi.scanDelete();
  const int result = WiFi.scanNetworks(true, true, false, 120);
  Log.printf("[network] nearby Wi-Fi scan %s\n",
                result == WIFI_SCAN_RUNNING ? "started" : "failed to start");
}

String Connectivity::wifiScanOptions() const {
  const int count = WiFi.scanComplete();
  String options;
  options.reserve(1400);
  bool currentSeen = false;
  uint8_t shown = 0;

  for (int i = 0; i < count && shown < WIFI_SCAN_RESULT_LIMIT; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;  // Hidden networks use the manual option.

    bool duplicate = false;
    for (int previous = 0; previous < i; ++previous) {
      if (WiFi.SSID(previous) == ssid) {
        duplicate = true;
        break;
      }
    }
    if (duplicate) continue;

    const bool selected =
        ssid == String(config_->data().wifiSsid);
    currentSeen = currentSeen || selected;
    options += "<option value='" + htmlEscape(ssid) + "'";
    if (selected) options += " selected";
    // Name only. Signal strength, channel and encryption told nobody picking
    // their own home network anything they did not already know, and on a
    // phone they pushed the name itself off the end of the option.
    options += ">" + htmlEscape(ssid) + "</option>";
    ++shown;
  }

  const String current = config_->data().wifiSsid;
  if (current.length() && !currentSeen) {
    options = "<option value='" + htmlEscape(current) +
              "' selected>" + htmlEscape(current) +
              " · saved network</option>" + options;
  }
  options += "<option value='" + String(MANUAL_SSID_VALUE) + "'>";
  options += shown ? "Hidden or other network…" : "No networks found — enter manually";
  options += "</option>";
  return options;
}

void Connectivity::loop(uint32_t now) {
  // Must be set before handleClient() dispatches: request handlers stamp
  // lastRequestAt_ from this, so that both it and AppController's idle timers
  // are measured against the same value of now.
  loopNow_ = now;
  if (apReady_) dns_.processNextRequest();
  // handleClient() advances one step of one connection per call - accept, then
  // parse and answer, then close - and it accepts a single connection at a
  // time. Called once per pass it spread each request across three turns of a
  // loop that is also rendering to the glass, and a browser opens several
  // connections for one page. Four passes recovers most of that latency.
  //
  // Budgeted rather than fixed, because handleClient() is not always cheap:
  // the pass that answers a request runs the whole handler inside it. Two
  // milliseconds is the ceiling, so a slow client can never hold the display.
  const uint32_t serviceStart = millis();
  for (uint8_t pass = 0; pass < 4; ++pass) {
    server_.handleClient();
    if (elapsedMs(millis(), serviceStart, 2)) break;
  }
  updateWifiTrial(now);
  updateNetworkLifecycle(now);
  // Sampled rather than event-driven. Association is the transition that
  // matters here and it changes no Wi-Fi mode, so none of the call sites above
  // would ever see it; a once-a-second check costs two cached reads and cannot
  // miss an edge the way a handler registered on the wrong event would.
  if (elapsedMs(now, lastRadioPolicyAt_, 1000)) {
    lastRadioPolicyAt_ = now;
    applyRadioPowerPolicy();
  }
  if (elapsedMs(now, sessionsDatedAt_, 1000)) {
    sessionsDatedAt_ = now;
    dateSessions();
  }
  // Every three seconds, and at once when the link comes or goes so the mark
  // never shows arcs over a dropped network. A sample is one cached read from
  // the driver; the pace is for the glass, which repaints when the level
  // changes and should not do it at the rate RSSI wanders.
  {
    const bool connected = wifiConnected();
    if (connected != (signalBars_ != 0) ||
        elapsedMs(now, lastSignalAt_, 3000)) {
      lastSignalAt_ = now;
      signalBars_ = wifiSignalBars(
          connected, connected ? static_cast<int32_t>(WiFi.RSSI()) : 0,
          signalBars_);
    }
  }
  updateMdns();
  if (wifiConnected() && !ntpStarted_) syncTimeNow();
  if (ntpAnswered.exchange(false)) {
    if (clockSource_ != ClockSource::Network) {
      Log.println("[time] clock set by a time server");
    }
    clockSource_ = ClockSource::Network;
  }
  updateWebhook(now);
  // The second history pass that used to run here is gone with the age limit.
  // It existed because a prune needs to know the date, so it could not be done
  // at boot before NTP had answered; a repair only needs the checksums, and
  // HistoryStore::begin() has already done it.
}

void Connectivity::stopSetupAccessPoint() {
  if (!apReady_ && !WiFi.AP.started()) return;
  dns_.stop();
  // Re-mask probe requests: they are wanted only while provisioning.
  esp_wifi_set_event_mask(WIFI_EVENT_MASK_AP_PROBEREQRECVED);
  // WiFi.AP.end() stops just the soft-AP interface. Neither
  // WiFi.softAPdisconnect() (which starts the AP and writes a nameless
  // channel-1 profile) nor clearing the AP bit from the mode is right: on an
  // AP-only device the latter computes WIFI_MODE_NULL, which de-initialises
  // the entire Wi-Fi stack rather than one interface.
  WiFi.AP.end();
  apReady_ = false;
  Log.println("[network] setup AP stopped");
}

void Connectivity::scheduleStationTransition(uint32_t delayMs) {
  stationTransitionAt_ = millis() + delayMs;
  Log.printf("[network] station transition scheduled in %lu ms\n",
                static_cast<unsigned long>(delayMs));
}

void Connectivity::updateNetworkLifecycle(uint32_t now) {
  const bool hasCredentials = config_->data().wifiSsid[0] != '\0';
  const bool provisioning = !config_->isSetupComplete() || !hasCredentials;

  if (stationTransitionAt_ != 0 &&
      static_cast<int32_t>(now - stationTransitionAt_) >= 0) {
    stationTransitionAt_ = 0;
    stopSetupAccessPoint();
    WiFi.disconnect();
    if (hasCredentials) {
      WiFi.mode(WIFI_STA);
      beginStationAttempt(now);
    } else {
      // startSetupAccessPoint() selects and applies the mode itself. A
      // WiFi.mode() call here risks an extra deinit/init cycle of the radio.
      startSetupAccessPoint();
    }
    return;
  }

  // A network being tried owns the radio until it has a verdict.
  if (trial_ == WifiTrial::Running || changeTrialStartAt_ != 0) return;

  // Offline mode applies whenever setup is finished, with or without a saved
  // network. It used to wait for one, so a cube set up without Wi-Fi kept its
  // setup network beaconing while the menu said "Radio off". First-time setup
  // itself is never interrupted - the menu that sets this is not reachable
  // until setup is done.
  if (config_->isSetupComplete() && config_->data().offlineMode) {
    if (!radioOff_) {
      backoff_ = false;
      backoffRadioIdle_ = false;
      recoveryStarted_ = false;
      stopSetupAccessPoint();
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      radioOff_ = true;
      ntpStarted_ = false;
      Log.println("[network] offline mode: radio off");
    }
    return;
  }
  if (radioOff_) {
    radioOff_ = false;
    // The driver restarts with its own power-save default, so the cached
    // policy no longer describes it.
    radioPowerSaveApplied_ = false;
    if (provisioning) {
      // Nowhere to connect: the setup network comes back instead.
      startSetupAccessPoint();
      Log.println("[network] offline mode off: setup network back");
    } else {
      WiFi.mode(WIFI_STA);
      beginStationAttempt(now);
      Log.println("[network] offline mode off: reconnecting");
    }
    return;
  }

  if (provisioning) {
    // apReady_ alone is not liveness: it only records that configuration was
    // accepted. Require the driver's own AP_START, still unrevoked by AP_STOP.
    if (!accessPointLive() && elapsedMs(now, lastApAttempt_, AP_RETRY_MS)) {
      startSetupAccessPoint();
    } else if (accessPointLive() && elapsedMs(now, lastProbeReport_, 15000)) {
      lastProbeReport_ = now;
      const uint32_t probes = probeRequests_;
      if (probes != reportedProbeRequests_) {
        reportedProbeRequests_ = probes;
        Log.printf("[network] setup AP probe requests seen: %lu\n",
                      static_cast<unsigned long>(probes));
      }
    }
    return;
  }

  // On-device onboarding can complete without a browser callback. If Wi-Fi
  // credentials were entered earlier, make the same delayed clean transition.
  if (apReady_ && lastWifiAttempt_ == 0 && stationTransitionAt_ == 0) {
    scheduleStationTransition();
    return;
  }

  if (setupOnly_) {
    if (!wifiConnected()) {
      updateSetupOnly(now);
      return;
    }
    // A network saved from the setup network's own pages was tried and
    // joined: the reason to hold the station back has gone with it.
    setupOnly_ = false;
    Log.println("[network] setup network only: ended, a network was joined");
  }

  if (wifiConnected()) {
    homeRetriesPaused_ = false;
    WiFi.setAutoReconnect(true);
    if (apReady_) {
      stopSetupAccessPoint();
      WiFi.mode(WIFI_STA);
    }
    noteJoined();
    noKnownNetwork_ = false;
    lastDisconnectReason_ = 0;
    if (recoveryStarted_) Log.println("[network] home network back");
    recoveryStarted_ = false;
    backoff_ = false;
    backoffRadioIdle_ = false;
    return;
  }

  if (!recoveryStarted_) {
    recoveryStarted_ = true;
    recoveryWindowAt_ = now;
  }

  if (backoff_) {
    if (backoffRadioIdle_) {
      const bool settledRetry =
          settledRetryDue(true, carriedSinceAttempt_, settled_,
                          now - backoffAttemptAt_, travelling_);
      if (recoveryRetryDue(now - backoffAttemptAt_) || settledRetry) {
        backoffRadioIdle_ = false;
        backoffAttemptAt_ = now;
        carriedSinceAttempt_ = false;
        radioPowerSaveApplied_ = false;
        WiFi.mode(WIFI_STA);
        beginStationAttempt(now);
        Log.println(settledRetry ? "[network] set down after moving: retrying now"
                                    : "[network] back-off retry");
      }
    } else if (!recoveryAttemptRunning(now - backoffAttemptAt_, joinCount_)) {
      enterBackoffIdle();
    } else {
      stepStationAttempt(now);
    }
    return;
  }

  // A phone on the setup network renews the window: someone is mid-repair.
  if (setupClientJoined()) recoveryWindowAt_ = now;
  if (recoveryWindowOver(now - recoveryWindowAt_, setupClientJoined())) {
    backoff_ = true;
    backoffAttemptAt_ = now;
    stopSetupAccessPoint();
    enterBackoffIdle();
    Log.println("[network] recovery window over: radio off, retrying every 15 min");
    return;
  }

  // Someone is on the setup network, most likely to repair the cube: keep
  // the radio on its channel for them (homeRetryAllowed() in CoreLogic.h).
  if (!homeRetryAllowed(false, setupClientJoined())) {
    if (!homeRetriesPaused_) {
      homeRetriesPaused_ = true;
      holdStation();
      Log.println("[network] phone on the setup network: saved networks paused");
    }
    return;
  }
  if (homeRetriesPaused_) {
    homeRetriesPaused_ = false;
    WiFi.setAutoReconnect(true);
    beginStationAttempt(now);
    Log.println("[network] setup network empty again: saved networks resumed");
    return;
  }

  // A stage for each saved network, and at least thirty seconds an attempt.
  if (elapsedMs(now, attemptStartedAt_, stationAttemptMs(joinCount_))) {
    // The verdict on the attempt just ended, read before the setup network
    // comes up so the glass can say why it has.
    endStage();
    noKnownNetwork_ = ::noKnownNetworkHere(stagesNotFound_, joinCount_);
    // Recovery only: make the setup AP available while station retries continue.
    if (!accessPointLive()) {
      // startSetupAccessPoint() preserves the station bit, giving AP+STA here.
      startSetupAccessPoint();
    }
    beginStationAttempt(now);
  } else {
    stepStationAttempt(now);
  }
}

// The order is worked out afresh for every attempt, so a network saved, cleared
// or joined since the last one is in its right place without anything having
// to tell the loop.
void Connectivity::beginStationAttempt(uint32_t now) {
  loadJoinOrder();
  attemptStartedAt_ = now;
  stageIndex_ = 0;
  stagesNotFound_ = 0;
  startStage(now);
}

void Connectivity::loadJoinOrder() {
  const DeviceConfig& c = config_->data();
  bool saved[NETWORK_SLOTS];
  for (uint8_t slot = 1; slot <= NETWORK_SLOTS; ++slot) {
    saved[slot - 1] = networkSsid(c, slot)[0] != '\0';
  }
  joinCount_ = networkJoinOrder(saved, c.s19.networkJoinOrder,
                                c.s19.lastJoinedNetwork, joinOrder_);
  if (joinCount_ == 0) {
    joinOrder_[0] = 1;
    joinCount_ = 1;
  }
}

void Connectivity::startStage(uint32_t now) {
  stageStartedAt_ = now;
  attemptRefused_ = false;
  stageNotFound_ = false;
  connectStation(joinOrder_[stageIndex_]);
}

void Connectivity::endStage() {
  if (stageNotFound_) ++stagesNotFound_;
  stageNotFound_ = false;
}

// Moves an attempt on to the next network once this one has had its stage or
// given a verdict. Nothing to do once connected, or on the last network: it
// keeps the radio until the attempt ends.
void Connectivity::stepStationAttempt(uint32_t now) {
  if (wifiConnected()) return;
  const uint32_t sinceStage = now - stageStartedAt_;
  // A verdict this early belongs to the network let go a moment ago - on the
  // last stage too, where it would otherwise count towards "No known network".
  if (!stationVerdictCounts(sinceStage)) {
    attemptRefused_ = false;
    stageNotFound_ = false;
    return;
  }
  if (stageIndex_ + 1 >= joinCount_) return;
  if (stationStageOver(sinceStage, attemptRefused_)) {
    endStage();
    ++stageIndex_;
    WiFi.disconnect();
    startStage(now);
  }
}

// Remembers which network answered, so the next attempt asks it first. Written
// only when it changes: a cube that lives on one network writes it once.
void Connectivity::noteJoined() {
  if (joinNoted_) return;
  joinNoted_ = true;
  DeviceConfig& c = config_->data();
  const String joined = WiFi.SSID();
  uint8_t slot = 0;
  if (attemptNetwork_ >= 1 && attemptNetwork_ <= NETWORK_SLOTS &&
      joined == networkSsid(c, attemptNetwork_)) {
    slot = attemptNetwork_;
  } else {
    for (uint8_t candidate = 1; candidate <= NETWORK_SLOTS && slot == 0; ++candidate) {
      if (networkSsid(c, candidate)[0] != '\0' && joined == networkSsid(c, candidate)) {
        slot = candidate;
      }
    }
  }
  if (slot == 0 || slot == c.s19.lastJoinedNetwork) return;
  c.s19.lastJoinedNetwork = slot;
  if (!config_->save()) {
    Log.println("[network] could not store the network last joined");
  }
  Log.printf("[network] joined network %u\n", static_cast<unsigned>(slot));
}

void Connectivity::noteMotion(bool moving, bool travelling, uint32_t now) {
  (void)now;
  if (moving && backoffRadioIdle_) carriedSinceAttempt_ = true;
  settled_ = !moving;
  travelling_ = travelling;
}

void Connectivity::enterBackoffIdle() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  backoffRadioIdle_ = true;
  ntpStarted_ = false;
}

void Connectivity::retryNetworkNow() {
  if (radioOff_) return;
  const bool wasIdle = backoffRadioIdle_;
  // From the setup network alone too: the tap that ends it asks for the
  // saved networks, and the setup network stays up beside them as usual.
  setupOnly_ = false;
  homeRetriesPaused_ = false;
  WiFi.setAutoReconnect(true);
  backoff_ = false;
  backoffRadioIdle_ = false;
  recoveryStarted_ = true;
  recoveryWindowAt_ = millis();
  // Last window's verdict; this attempt gives its own.
  noKnownNetwork_ = false;
  if (wasIdle) {
    radioPowerSaveApplied_ = false;
    WiFi.mode(WIFI_STA);
  }
  // startSetupAccessPoint() preserves the station bit, giving AP+STA here.
  if (!accessPointLive()) startSetupAccessPoint();
  beginStationAttempt(loopNow_);
  Log.println("[network] recovery window restarted from the menu");
}

// The station let go and kept still. Without autoReconnect off the core would
// start the next attempt by itself from the disconnect it is told about, and
// the scan that begins is exactly what takes the setup network off its
// channel. Restored wherever the station is given back an attempt.
void Connectivity::holdStation() {
  WiFi.setAutoReconnect(false);
  if (WiFi.getMode() & WIFI_MODE_STA) {
    quietLeave_ = true;
    WiFi.disconnect();
  }
}

bool Connectivity::forceSetupNetwork(uint32_t now) {
  if (trial_ == WifiTrial::Running || changeTrialStartAt_ != 0) return false;
  // A cube finished without a network has nothing to pause: its setup network
  // is the provisioning one, which stands for as long as there is no network,
  // and the lifecycle brings it back from offline mode by itself.
  if (config_->data().wifiSsid[0] == '\0') return true;
  // Straight from offline mode as well: the controller has already cleared
  // the setting, and the radio comes back here rather than by reconnecting.
  if (radioOff_) {
    radioOff_ = false;
    radioPowerSaveApplied_ = false;
  }
  backoff_ = false;
  backoffRadioIdle_ = false;
  recoveryStarted_ = true;
  recoveryWindowAt_ = now;
  noKnownNetwork_ = false;
  homeRetriesPaused_ = false;
  setupOnly_ = true;
  // Off the home network too, if it was on one: asked for on purpose, and it
  // is the way to move a working cube to another network.
  holdStation();
  // The access point alone, as on first setup, which is the mode that path
  // has always run in. A page that scans for networks adds the station back
  // for the length of the scan (beginWifiScan()); nothing else will.
  WiFi.mode(WIFI_AP);
  radioPowerSaveApplied_ = false;
  startSetupAccessPoint();
  Log.println("[network] setup network only, from the menu");
  return true;
}

void Connectivity::updateSetupOnly(uint32_t now) {
  if (!accessPointLive() && elapsedMs(now, lastApAttempt_, AP_RETRY_MS)) {
    startSetupAccessPoint();
  }
  if (setupClientJoined()) recoveryWindowAt_ = now;
  if (!recoveryWindowOver(now - recoveryWindowAt_, setupClientJoined())) return;
  // Nobody came. Back to the saved networks from a fresh start: the setup
  // network returns beside them if they still fail, for a window of its own.
  setupOnly_ = false;
  stopSetupAccessPoint();
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);
  recoveryStarted_ = false;
  beginStationAttempt(now);
  Log.println("[network] setup network only: window over, saved networks again");
}

void Connectivity::updateMdns() {
  if (wifiConnected() && !mdnsStarted_) {
    mdnsStarted_ = MDNS.begin(hostname_.c_str());
    if (mdnsStarted_) {
      MDNS.addService("http", "tcp", 80);
      MDNS.addServiceTxt("http", "tcp", "version", POMO_FIRMWARE_VERSION);
      Log.printf("[network] dashboard http://%s.local/\n", hostname_.c_str());
    } else {
      Log.println("[network] mDNS start failed; dashboard remains available by IP");
    }
  } else if (!wifiConnected() && mdnsStarted_) {
    MDNS.end();
    mdnsStarted_ = false;
  }
}

bool Connectivity::timeValid() const { return time(nullptr) >= VALID_TIME; }

void Connectivity::installTimezone() {
  setenv("TZ", config_->data().timezone, 1);
  tzset();
}

// Returns whether the request could even be made. It cannot be: the answer
// arrives from the network some seconds later, so "did the clock change" is not
// knowable here - but "there is no network to ask" is, and that was the case
// the button used to swallow in silence.
bool Connectivity::syncTimeNow() {
  if (!wifiConnected()) return false;
  configTzTime(config_->data().timezone, "pool.ntp.org", "time.cloudflare.com");
  ntpStarted_ = true;
  Log.println("[time] NTP synchronisation requested");
  return true;
}

TimeLocale Connectivity::timeLocale() const {
  return config_ ? timeLocaleOf(config_->data().s19) : TimeLocale{};
}

// The time now in the owner's clock format, split for the glass: the digits
// go to the 24 pt face and the suffix to the 9 pt face beside them.
ClockText Connectivity::clockNow() const {
  if (!timeValid()) {
    ClockText none;
    memset(&none, 0, sizeof(none));
    memcpy(none.digits, "--:--", 6);
    return none;
  }
  const time_t now = time(nullptr);
  return clockAt(now);
}

ClockText Connectivity::clockAt(time_t when) const {
  struct tm local{};
  localtime_r(&when, &local);
  return clockText(static_cast<uint8_t>(local.tm_hour),
                   static_cast<uint8_t>(local.tm_min), timeLocale().clockFormat);
}

String Connectivity::timeText() const {
  if (!timeValid()) return "--:--";
  return clockTextAt(time(nullptr));
}

String Connectivity::clockTextAt(time_t when) const {
  struct tm local{};
  localtime_r(&when, &local);
  char output[12];
  formatClock(static_cast<uint8_t>(local.tm_hour),
              static_cast<uint8_t>(local.tm_min), timeLocale().clockFormat,
              output, sizeof(output));
  return String(output);
}

String Connectivity::dateTextAt(time_t when, DateStyle style) const {
  struct tm local{};
  localtime_r(&when, &local);
  char output[24];
  formatDate(local.tm_year + 1900, static_cast<uint8_t>(local.tm_mon + 1),
             static_cast<uint8_t>(local.tm_mday),
             static_cast<uint8_t>(local.tm_wday), timeLocale().dateOrder, style,
             output, sizeof(output));
  return String(output);
}

// A past moment written out in full, which the two above are not: they describe
// now, for a glass that has no room for the year. This one dates an export the
// owner may have taken months ago, so it says which day it was and not just
// which weekday.
String Connectivity::stampText(time_t when) const {
  if (when <= 0) return "an unknown time";
  String output = dateTextAt(when, DateStyle::Long);
  output += " at ";
  output += clockTextAt(when);
  return output;
}

String Connectivity::dateText() const {
  if (!timeValid()) return "SYNC REQUIRED";
  return dateTextAt(time(nullptr), DateStyle::Weekday);
}

String Connectivity::stationIp() const {
  return wifiConnected() ? WiFi.localIP().toString() : "offline";
}

String Connectivity::setupPassword() const {
  return config_ ? String(config_->data().setupPassword) : String();
}

String Connectivity::randomToken() const {
  char token[33];
  for (uint8_t i = 0; i < 4; ++i) {
    snprintf(token + i * 8, 9, "%08lX", static_cast<unsigned long>(esp_random()));
  }
  token[32] = '\0';
  return String(token);
}

namespace {
constexpr char SESSION_NAMESPACE[] = "pomosess";
constexpr char SESSION_KEY[] = "table";
constexpr uint8_t SESSION_TABLE_VERSION = 2;
}  // namespace

void Connectivity::computePinTag(uint8_t out[8]) const {
  // Not a secret: the PIN itself sits in the config namespace beside this. A
  // tag only says which PIN the table was written under.
  mbedtls_sha256_context context;
  mbedtls_sha256_init(&context);
  mbedtls_sha256_starts(&context, 0);
  static const char prefix[] = "pomosess:";
  mbedtls_sha256_update(&context, reinterpret_cast<const unsigned char*>(prefix),
                        sizeof(prefix) - 1);
  const char* pin = config_ ? config_->data().devicePin : "";
  mbedtls_sha256_update(&context, reinterpret_cast<const unsigned char*>(pin),
                        strlen(pin));
  uint8_t digest[32];
  mbedtls_sha256_finish(&context, digest);
  mbedtls_sha256_free(&context);
  memcpy(out, digest, 8);
}

void Connectivity::loadSessions() {
  sessions_ = SessionTable{};
  Preferences prefs;
  if (!prefs.begin(SESSION_NAMESPACE, true)) return;
  const size_t length = prefs.getBytesLength(SESSION_KEY);
  bool loaded = false;
  if (length == sizeof(SessionTable)) {
    SessionTable stored{};
    prefs.getBytes(SESSION_KEY, &stored, sizeof(stored));
    uint8_t tag[8];
    computePinTag(tag);
    // Written under another PIN - a factory reset, a repaired PIN - so no
    // cookie can match it. Dropped, and it no longer claims a browser.
    if (stored.version == SESSION_TABLE_VERSION &&
        memcmp(stored.pinTag, tag, sizeof(tag)) == 0) {
      sessions_ = stored;
      loaded = true;
    }
  } else if (length == sizeof(SessionTableV1)) {
    // An upgrading cube keeps its browsers. Layout 1 has no PIN tag, so it is
    // trusted only on a cube whose setup is complete: the factory reset that
    // left a dead table behind always reopens setup.
    SessionTableV1 old{};
    prefs.getBytes(SESSION_KEY, &old, sizeof(old));
    if (old.version == 1 && config_ && config_->isSetupComplete()) {
      sessions_.next = old.next;
      memcpy(sessions_.slots, old.slots, sizeof(old.slots));
      loaded = true;
    }
  }
  prefs.end();
  // Anything else is discarded rather than migrated: the cost of losing it is
  // one PIN entry per browser.
  if (!loaded) {
    sessions_ = SessionTable{};
    return;
  }
  sessions_.next %= SESSION_SLOTS;
  for (uint8_t i = 0; i < SESSION_SLOTS; ++i) {
    sessions_.labels[i][BROWSER_LABEL_SIZE - 1] = '\0';
    if (sessions_.slots[i].used) {
      // Someone signed in before the restart; onboarding should not wait for
      // a PIN prompt that a remembered browser will never be shown.
      browserSignedIn_ = true;
    }
  }
}

void Connectivity::saveSessions() {
  sessions_.version = SESSION_TABLE_VERSION;
  computePinTag(sessions_.pinTag);
  Preferences prefs;
  if (!prefs.begin(SESSION_NAMESPACE, false)) return;
  if (prefs.putBytes(SESSION_KEY, &sessions_, sizeof(sessions_)) !=
      sizeof(sessions_)) {
    Log.println("[security] browser sessions not saved");
  }
  prefs.end();
}

void Connectivity::hashSession(const String& token, uint8_t out[32]) const {
  mbedtls_sha256_context context;
  mbedtls_sha256_init(&context);
  mbedtls_sha256_starts(&context, 0);
  mbedtls_sha256_update(&context,
                        reinterpret_cast<const unsigned char*>(token.c_str()),
                        token.length());
  const char* pin = config_ ? config_->data().devicePin : "";
  mbedtls_sha256_update(&context, reinterpret_cast<const unsigned char*>(":"), 1);
  mbedtls_sha256_update(&context, reinterpret_cast<const unsigned char*>(pin),
                        strlen(pin));
  mbedtls_sha256_finish(&context, out);
  mbedtls_sha256_free(&context);
}

int8_t Connectivity::matchSession(const String& cookie) const {
  const uint32_t now = timeValid() ? static_cast<uint32_t>(time(nullptr)) : 0;
  // Parse the sid value out rather than substring-matching the whole header:
  // a bare indexOf("sid=" + token) also matches a cookie named xsid, and any
  // other cookie whose value happens to contain the token.
  for (int at = cookie.indexOf("sid="); at >= 0;
       at = cookie.indexOf("sid=", at + 4)) {
    if (at > 0) {
      const char previous = cookie.charAt(at - 1);
      if (previous != ' ' && previous != ';') continue;
    }
    int end = cookie.indexOf(';', at);
    if (end < 0) end = cookie.length();
    String value = cookie.substring(at + 4, end);
    value.trim();
    if (value.length() == 0 || value.length() > 64) continue;
    uint8_t hash[32];
    hashSession(value, hash);
    for (uint8_t slot = 0; slot < SESSION_SLOTS; ++slot) {
      const StoredSession& stored = sessions_.slots[slot];
      if (!stored.used) continue;
      // Every byte compared, whatever the first difference: the time taken
      // says nothing about how close a guess came.
      uint8_t difference = 0;
      for (uint8_t i = 0; i < sizeof(hash); ++i) {
        difference |= hash[i] ^ stored.hash[i];
      }
      if (difference != 0) continue;
      if (!sessionAccepted(sessionAge(stored.issued, now, SESSION_MAX_AGE_SECONDS))) {
        continue;
      }
      return static_cast<int8_t>(slot);
    }
  }
  return -1;
}

void Connectivity::dateSessions() {
  if (!timeValid()) return;
  const uint32_t now = static_cast<uint32_t>(time(nullptr));
  bool changed = false;
  for (StoredSession& slot : sessions_.slots) {
    if (!slot.used) continue;
    const uint32_t dated = sessionRedated(slot.issued, now);
    if (dated != slot.issued) {
      slot.issued = dated;
      changed = true;
    }
  }
  if (changed) saveSessions();
}

bool Connectivity::authenticated(bool countsAsActivity) {
  if (!server_.hasHeader("Cookie")) return false;
  const int8_t slot = matchSession(server_.header("Cookie"));
  if (slot < 0) return false;
  // Never 0, which the list reads as "not since the restart".
  sessionSeenAt_[slot] = loopNow_ ? loopNow_ : 1;
  // Only authenticated traffic defers deep sleep, so an unauthenticated
  // scanner on the LAN cannot hold the cube awake - and the dashboard's own
  // background poll opts out, or an open tab would do exactly that.
  if (countsAsActivity) lastRequestAt_ = loopNow_;
  return true;
}

void Connectivity::requireLogin(bool invalidPin, uint32_t waitMs) {
  // Latched only when a document was asked for, and latched before the page is
  // built rather than after it is sent: sendPage() streams, so "the browser is
  // being asked for the PIN" is true from here on whatever the socket then does
  // with it. Onboarding waits on this - see the note on browserReachedPin().
  //
  // The Accept test is the whole difference between waiting for the owner and
  // waiting for their phone. The captive DNS answers every name with the cube's
  // own address, so association is immediately followed by whatever background
  // traffic the phone had queued - a push poll, a clock sync, an app checking
  // in - and all of it lands here, on the catch-all, and is answered with the
  // sign-in page. Latching on that would advance the glass off the password
  // exactly as association used to, only less predictably. A browser opening a
  // page asks for text/html; probe and API traffic asks for */* or JSON.
  if (server_.header("Accept").indexOf("text/html") >= 0) {
    pinPromptServed_ = true;
  }
  String body = "<main class='login'><div class='login-mark' aria-hidden='true'><span></span></div>"
                "<p class='eyebrow'>Pomocube</p><h1>Your focus, in view.</h1>"
                "<p class='lede'>Enter the six-digit PIN shown on your cube to open your private dashboard.</p>"
                "<form method='post' action='/login'>";
  // Above the field and announced. It used to sit below the input, after the
  // autofocus had already moved past it, so a screen-reader owner heard the
  // form again with no word of why they were back on it. aria-describedby ties
  // it to the field, so it is read as part of the field it is about.
  // The wait is said in whole seconds and as a fact about the cube, not the
  // owner: it is just as likely someone else's guessing that started it.
  if (waitMs > 0) {
    const uint32_t seconds = pinWaitSecondsText(waitMs);
    body += "<p class='error' id='pin-error' role='alert'>";
    body += invalidPin ? "That PIN did not match. " : "";
    body += "After several wrong PINs the cube waits before it checks another. Try again in ";
    if (seconds >= 120) {
      body += String((seconds + 59) / 60);
      body += " minutes.</p>";
    } else {
      body += String(seconds);
      body += seconds == 1 ? " second.</p>" : " seconds.</p>";
    }
  } else if (invalidPin) {
    body += "<p class='error' id='pin-error' role='alert'>That PIN did not match. Try again.</p>";
  }
  body += "<label>Device PIN<input name='pin' inputmode='numeric' pattern='[0-9]{6}' "
          "maxlength='6' autocomplete='off' required autofocus";
  if (invalidPin || waitMs > 0) body += " aria-invalid='true' aria-describedby='pin-error'";
  body += "></label>"
          "<button>Open dashboard <span aria-hidden='true'>&rarr;</span></button></form>"
          // The PIN is only ever on the cube, and someone reaching this page
          // after a regeneration has no way to know that.
          "<p class='privacy-note'>The PIN is shown on the cube itself: long-press "
          "the glass, turn to <b>Device PIN</b> and read it. Your focus data stays on this device.</p></main>";
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  // Captive assistants frequently suppress or retry a 401 response. This is
  // application-level PIN authentication, so a normal HTML 200 is appropriate.
  sendPage(200, "Sign in", body);
}

void Connectivity::handleLogin() {
  // P1: six digits are a million guesses, and nothing used to slow a script
  // walking them. While the back-off runs a PIN is not checked at all, right
  // or wrong, so the wait cannot be used to test guesses either.
  pinFailures_ = pinFailuresAfterQuiet(pinFailures_, loopNow_ - pinLastFailureAt_);
  const uint32_t waiting =
      pinWaitRemainingMs(pinFailures_, loopNow_ - pinLastFailureAt_);
  if (waiting > 0) {
    server_.sendHeader("Retry-After", String(pinWaitSecondsText(waiting)));
    requireLogin(false, waiting);
    return;
  }
  const String provided = server_.arg("pin");
  if (provided.length() > 16 ||
      !pinEquals(provided.c_str(), config_->data().devicePin)) {
    if (pinFailures_ < UINT16_MAX) ++pinFailures_;
    pinLastFailureAt_ = loopNow_;
    Log.printf("[security] wrong PIN (%u in a row)\n",
                  static_cast<unsigned>(pinFailures_));
    requireLogin(true, pinBackoffMs(pinFailures_));
    return;
  }
  pinFailures_ = 0;
  const String token = randomToken();
  browserSignedIn_ = true;
  bool used[SESSION_SLOTS];
  uint32_t issued[SESSION_SLOTS];
  for (uint8_t i = 0; i < SESSION_SLOTS; ++i) {
    used[i] = sessions_.slots[i].used != 0;
    issued[i] = sessions_.slots[i].issued;
  }
  const uint8_t index =
      chooseSessionSlot(used, issued, SESSION_SLOTS, sessions_.next);
  StoredSession& slot = sessions_.slots[index];
  hashSession(token, slot.hash);
  slot.issued = timeValid() ? static_cast<uint32_t>(time(nullptr)) : 0;
  slot.used = 1;
  browserLabel(server_.header("User-Agent").c_str(), sessions_.labels[index],
               sizeof(sessions_.labels[index]));
  sessionSeenAt_[index] = loopNow_ ? loopNow_ : 1;
  sessions_.next = (index + 1) % SESSION_SLOTS;
  saveSessions();
  lastRequestAt_ = loopNow_;
  // Max-Age keeps the session across a browser restart; without it this is a
  // session cookie and the PIN has to be re-entered every time the browser is
  // closed, which is the opposite of a dashboard you leave bookmarked.
  // SameSite=Lax rather than Strict so following a link into the dashboard
  // from another app still arrives signed in.
  server_.sendHeader("Set-Cookie",
                     "sid=" + token + "; Path=/; Max-Age=" +
                         String(SESSION_MAX_AGE_SECONDS) +
                         "; HttpOnly; SameSite=Lax");
  server_.sendHeader("Location", config_->isSetupComplete() ? "/" : "/setup");
  server_.send(303);
}

void Connectivity::handleCaptiveProbe() {
  if (config_->isSetupComplete() && wifiConnected()) {
    server_.send(204);
    return;
  }
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server_.sendHeader("Location", "http://192.168.4.1/", true);
  server_.send(302, "text/plain", "Open Pomocube setup");
}

// The gear is drawn rather than typed. U+2699 has an emoji presentation, and
// phones took it: a shaded, coloured cog among five flat glyphs. An outline
// in currentColor cannot be promoted, and takes the tab's ink like the rest.
// The teeth are one dashed stroke, eight dashes round a 34.6-unit circle.
static const char NAV_GEAR[] =
    "<svg viewBox='0 0 16 16' fill='none' stroke='currentColor'>"
    "<circle cx='8' cy='8' r='5.5' stroke-width='3' stroke-dasharray='2.16 2.16'/>"
    "<circle cx='8' cy='8' r='4.2' stroke-width='1.5'/>"
    "<circle cx='8' cy='8' r='1.6' stroke-width='1.5'/></svg>";

// History's mark is a bar chart, because what the page leads with is a chart.
// The arrow it replaced read as "open elsewhere", which History is not. Drawn
// in currentColor for the gear's reason: no glyph to be promoted to an emoji.
static const char NAV_CHART[] =
    "<svg viewBox='0 0 16 16' fill='currentColor'>"
    "<rect x='2' y='8' width='3' height='6' rx='1'/>"
    "<rect x='6.5' y='3' width='3' height='11' rx='1'/>"
    "<rect x='11' y='6' width='3' height='8' rx='1'/></svg>";

String Connectivity::navigation(const String& path) {
  struct Tab {
    const char* href;
    const char* icon;
    const char* label;
  };
  static const Tab TABS[] = {{"/", "&#9675;", "Today"},
                             {"/history", NAV_CHART, "History"},
                             {"/sides", "&#9635;", "Sides"},
                             {"/status", "&#9679;", "Device"},
                             {"/config", NAV_GEAR, "Settings"},
                             // Last, and a question mark rather than a shape:
                             // the other five name a place in the app and this
                             // one names a question about the cube, so it reads
                             // as the odd tab out on purpose.
                             {"/help", "?", "Help"}};
  String nav = "<header class='topbar'><a class='brand' href='/' aria-label='Pomocube home'>"
               "<span class='brand-mark' aria-hidden='true'></span><span>Pomocube</span></a>"
               "<nav aria-label='Primary'>";
  for (const Tab& tab : TABS) {
    // Exact match only. "/" is a prefix of every path, and /config carries a
    // ?cal= notice, so a startsWith test would light two tabs at once.
    const bool current = path == tab.href;
    nav += "<a href='";
    nav += tab.href;
    nav += "'";
    if (current) nav += " aria-current='page'";
    // The glyphs are ornament beside the word they sit next to. Left exposed a
    // screen reader read the tab bar as "white circle Today, north east arrow
    // History, black circle Device, gear Settings".
    nav += "><span class='nav-icon' aria-hidden='true'>";
    nav += tab.icon;
    nav += "</span>";
    nav += tab.label;
    nav += "</a>";
  }
  return nav + "</nav></header>";
}

// ---------------------------------------------------------------------------
// The stylesheet
// ---------------------------------------------------------------------------
// Served from /style.css rather than inlined in every page, and that is a
// memory decision before it is a bandwidth one.
//
// Inlined, a page was one String holding the whole ~29 KB sheet plus its own
// body, and assembling it needed a contiguous block of about 45 KB while the
// body, a full copy of the body, and the old buffer were all still live. This
// board reports no PSRAM (docs/DEVELOPMENT.md), so that block comes out of internal SRAM
// with 57,600 B already gone to the canvas. Settings and Help were the two
// bodies large enough to lose that bet.
//
// They lost it silently, which is the part worth remembering. Arduino's String
// operator+ invalidates the entire accumulated temporary when a reallocation
// fails, so `body + "<footer>..."` did not truncate - it became empty, taking
// the body and the first half of the footer with it, and the owner was served a
// page reading only "Read at 14:32". Nothing was logged. The shell below is
// assembled with += for that reason: a failure there drops one fragment rather
// than the document.
//
// Out of the page, the sheet is also cacheable, which is the speed half. It was
// re-sent in full on every request to a server that accepts one connection at a
// time.
static const char STYLESHEET[] =
         // --------------------------------------------------------------
         // The palette, declared once for both appearances
         // --------------------------------------------------------------
         // Light is the base and dark is a token override, so a colour added
         // here has to be given a value on both grounds or it is visibly
         // missing on one of them - which is the check the previous single
         // block could not perform.
         //
         // Three groups. The first four - paper, ink, surface, muted - SWAP:
         // --ink is "text on the current ground" and --paper is that ground,
         // so anything already written in terms of them inverts for free.
         // --ink-ground and --veil never move, because the hero card, the live
         // panel and the dimming veil are dark by structure rather than by
         // preference (DESIGN.md 2) and a light hero card is not this product.
         // --on-invert is the text on anything filled with --ink, which is the
         // one pairing that cannot be expressed by the swap alone.
         ":root{color-scheme:light;--paper:#f3f1eb;--surface:#fbfaf6;--ink:#141916;--muted:#525952;"
         "--line:#dedfd8;--lime:#dfff72;--lilac:#d8d0ff;--coral:#ff826d;--mint:#c9efe1;--apricot:#ffce94;"
         "--ink-ground:#141916;--veil:#141916;--on-invert:#fff;--brand-disc:#141916;"
         "--card-bg:rgba(251,250,246,.86);--card-line:rgba(20,25,22,.07);"
         "--card-lift:rgba(255,255,255,.7);--bloom-1:rgba(216,208,255,.5);"
         "--bloom-2:rgba(201,239,225,.65);--field-bg:#fff;--field-line:#d5d8d1;"
         "--hover-bg:#fff;--label:#4f5650;--inset:#f0efe9;--track:#e4e5df;"
         "--step-track:#dcddd7;--dash:#cdd0c8;--chip-bg:#e7e9e3;--chip-ink:#4e554f;"
         "--halo:rgba(20,25,22,.08);--navbar:rgba(20,25,22,.94);"
         "--shadow:0 18px 48px rgba(26,34,29,.08);--muted-ink:#aeb6af}"
         // One scale for space and type (DESIGN.md 1a). Space steps by 4 px
         // up to 16 and widens after it, so neighbouring steps stay far
         // enough apart to read as different on purpose. Type is in rem, so the
         // reader's browser text size still reaches it; 13 px is the floor,
         // because the tracked uppercase labels stopped being words below it.
         // --stack is the one spacing token that predates the scale and keeps
         // its name as an alias, so nothing that uses it moves.
         ":root{--space-1:4px;--space-2:8px;--space-3:12px;--space-4:16px;"
         "--space-5:24px;--space-6:32px;--space-7:48px;--stack:var(--space-4);"
         "--text-xs:.8125rem;--text-sm:.875rem;--text-base:.9375rem;"
         "--text-lg:1.0625rem;--text-xl:1.25rem;--text-2xl:1.5rem;"
         "--text-3xl:2rem;--text-4xl:3rem;"
         "--radius-sm:8px;--radius-field:14px;--radius:24px;--radius-pill:999px;"
         // One inset for every boxed surface (DESIGN.md 1a): two cards side by
         // side start their text on the same line, whichever kind they are.
         "--card-pad:var(--space-5)}"
         "@media(max-width:719px){:root{--card-pad:20px}}"
         // The dark ground is T_INK - the same value the cube's timer has
         // always used - so the two surfaces agree on what "dark" is, and the
         // blooms and card lifts come right down: at their paper strengths a
         // pale disc on near-black reads as a light leak rather than as depth.
         "html[data-theme=dark]{color-scheme:dark;--paper:#141916;--surface:#212821;"
         "--ink:#f3f1eb;--muted:#aeb6af;--line:#2b322d;--on-invert:#141916;"
         "--brand-disc:#2b322d;--card-bg:rgba(33,40,33,.66);"
         "--card-line:rgba(255,255,255,.07);--card-lift:rgba(255,255,255,.03);"
         "--bloom-1:rgba(216,208,255,.13);--bloom-2:rgba(201,239,225,.11);"
         "--field-bg:#212821;--field-line:#39413a;--hover-bg:#212821;--label:#aeb6af;"
         "--inset:#1b211d;--track:#2b322d;--step-track:#2b322d;--dash:#39413a;"
         "--chip-bg:#262d27;--chip-ink:#aeb6af;"
         "--halo:rgba(243,241,235,.12);--navbar:rgba(33,40,33,.95);"
         "--shadow:0 18px 48px rgba(0,0,0,.5)}"
         "*{box-sizing:border-box}html{background:var(--paper);scroll-behavior:smooth}"
         // With the page drawn to the edges (viewport-fit=cover), a phone on its
         // side would put the first letters of every line under the notch. The
         // insets are zero everywhere else.
         "body{padding:0 env(safe-area-inset-right) 0 env(safe-area-inset-left);margin:0;background:var(--paper);color:var(--ink);font:var(--text-base)/1.5 ui-rounded,'SF Pro Rounded','Avenir Next',Avenir,system-ui,sans-serif;-webkit-font-smoothing:antialiased}"
         "body:before{content:'';position:fixed;z-index:-1;inset:-20vh -20vw auto;height:55vh;background:radial-gradient(circle at 80% 20%,var(--bloom-1),transparent 45%),radial-gradient(circle at 15% 10%,var(--bloom-2),transparent 40%)}"
         "h1,h2,h3,p{margin-top:0}h1{font-size:clamp(2rem,9vw,4rem);line-height:.98;letter-spacing:-.055em;margin-bottom:var(--space-4)}"
         "h2{font-size:var(--text-xl);letter-spacing:-.03em;margin:var(--space-6) 0 var(--space-4)}h3{font-size:var(--text-lg);margin:var(--space-5) 0 var(--space-3)}"
         "a{color:inherit;text-underline-offset:3px}.lede{font-size:var(--text-lg);color:var(--muted);max-width:35rem}"
         // Code samples are single unbroken tokens - a JSON body, an address -
         // and a browser will not break one, so on a phone they ran off the
         // card. Allowed to break anywhere, as the prompt block already is.
         "code{overflow-wrap:anywhere}"
         // The diagnostic report, shown when it is copied (Device page). Fixed
         // width and unwrapped so its columns stay columns.
         ".diag-text{display:block;width:100%;min-height:240px;margin-top:var(--space-3);"
         "padding:var(--space-3);border:1px solid var(--field-line);border-radius:14px;"
         "background:var(--field-bg);color:var(--ink);font-family:ui-monospace,Menlo,Consolas,monospace;"
         "font-size:var(--text-xs);line-height:1.4;white-space:pre;overflow:auto;resize:vertical}"
         // The small tracked labels - eyebrows, table heads, pills, the split
         // labels and the tab names - sit on the type scale's floor rather
         // than at 10-11 px, where uppercase loses the word shapes it is read
         // by. Tracking comes down from .14em to .08em as they grow, so the
         // line is no wider than it was and the letters read as a word.
         ".eyebrow{margin-bottom:var(--space-3);color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".topbar{height:76px;display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);max-width:1320px;margin:auto;padding:var(--space-3) var(--space-5)}"
         ".brand{display:flex;align-items:center;gap:var(--space-3);font-size:var(--text-lg);font-weight:800;text-decoration:none;letter-spacing:-.03em}"
         ".brand-mark{display:grid;place-items:center;width:26px;height:26px;border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 3px rgba(223,255,114,.5)}"
         ".brand-mark:after{content:\"\";width:10px;height:10px;border:3px solid var(--lime);border-radius:50%;border-top-color:transparent}"
         // One bar on every width: the phone's floating tab bar, carried up to
         // the desktop topbar rather than a row of loose pills beside it. The
         // bar is always ink, in both themes, so its colours are fixed values
         // rather than theme variables - a themed current tab drew dark ink on
         // the dark bar in the light theme and vanished.
         //
         // Concentric corners: a tab's radius is the bar's less its padding
         // and border (20 - 4 - 1), so the selected tab is a rounded
         // rectangle nested in the bar rather than a circle that meets its edge.
         "nav{display:flex;gap:var(--space-1);padding:var(--space-1);border:1px solid rgba(255,255,255,.1);border-radius:20px;background:var(--navbar);box-shadow:0 10px 30px rgba(20,25,22,.14)}"
         "nav a{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) var(--space-3);border-radius:15px;color:#aeb5af;font-size:var(--text-xs);font-weight:700;text-decoration:none}nav a:hover{background:#29302b;color:#fff}"
         ".nav-icon{display:inline-grid;place-items:center;width:1.15em;height:1.15em;font-size:.9em;line-height:1}.nav-icon svg{width:100%;height:100%}"
         // The tab you are on, marked by fill rather than by colour alone so it
         // survives a greyscale render and a colour-blind reader.
         "nav a[aria-current=page]{background:#f3f1eb;color:#141916}"
         // 1320 rather than the 1040 it was: at 1040 a desktop browser showed the
         // app as a column down the middle half of the window. Width goes to
         // the grids, which reflow to more columns. Prose standing on the page
         // keeps its own measure, so a wide window never means a long line;
         // prose inside a card fills the card. Held to 75ch there, a note under
         // a full-width field stopped halfway across and left the right half of
         // every wide card empty.
         "main{width:min(100%,1320px);margin:auto;padding:var(--space-6) var(--space-4) var(--space-6)}main>p:not(.actions):not(.chart-empty),.page-intro p{max-width:75ch}main.setup{width:min(100%,860px)}.page-intro{margin-bottom:var(--space-5)}.page-intro h1{margin-bottom:var(--space-3)}"
         // When the live panel leads the dashboard it is the page's subject, so
         // it sits up under the nav rather than below the 62 px every other
         // page opens with, and the title keeps --space-6 from it. The largest
         // gap on the page had been above the panel and the smallest between
         // it and the title, which said the title belonged to the panel. The
         // rule: the space above a heading is at least twice the space below.
         ".live-focus main{padding-top:var(--space-4)}"
         ".grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         "article,section,form{border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg);box-shadow:0 1px 0 var(--card-lift);padding:var(--card-pad);margin:var(--space-3) 0}"
         ".grid article{margin:0;min-width:0}.grid article>b,article>b{display:block;color:var(--muted);font-size:var(--text-xs);letter-spacing:.08em;text-transform:uppercase}"
         "strong{display:block;margin-top:var(--space-2);font-size:var(--text-2xl);line-height:1.1;letter-spacing:-.04em;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}"
         // ------------------------------------------------------------------
         // The bottom of a card is the card's own padding
         // ------------------------------------------------------------------
         // Nothing inside a card adds to it. Between siblings a bottom margin
         // is doing work and collapses to the larger of the pair, so removing
         // it at the TAIL costs nothing: there is no sibling below to be
         // separated from, only the padding, which the margin then pushes the
         // card open past.
         //
         // Left alone it is whatever the last element happened to carry, and
         // that is a different number in every card: the browser's own 1em
         // under a <p>, `label`'s 7 px, the 12 px on a nested form, 14 px on
         // .side-grid, 18 px on .cal-step, 6 px on .cal-restart. The cards
         // that ended that way showed bottoms of 26, 27, 32, 34, 35 and 38 px
         // against a top of 20 - the side cards' target note and their break
         // presets, the setup side cards' Pomodoro tick, the life-support
         // panel and each reminder's interval note, the focus link, the time
         // zone, the Security section's regenerate form and the sign-out one,
         // and the calibration panel, which moved between three of those
         // values as the capture progressed. Measured in a browser, because
         // which margin survives to the tail is not readable from the sheet.
         //
         // Stated once here rather than fixed per card, so a card that ends in
         // a paragraph tomorrow cannot reintroduce it.
         "article>:last-child,section>:last-child,form>:last-child,"
         // A page's own <script> is display:none and still the last child, so
         // the element the owner sees at the bottom of the card is the one
         // before it. Two cards end that way - the focus link and the time
         // zone - and both kept their paragraph margin under :last-child
         // alone. A browser without :has() gets the old, slightly deeper
         // bottom on those two rather than a broken rule.
         "article>:has(+script:last-child),section>:has(+script:last-child),"
         "form>:has(+script:last-child){margin-bottom:0}"
         // And the top, for the same reason. A section opening on its <h2> kept
         // the heading's 32 px margin above it inside the padding, so every
         // Settings card started with a band of nothing taller than a field.
         "article>:first-child,section>:first-child,form>:first-child{margin-top:0}"
         // Not a tail that collapses: on a wide screen .preset-row is a
         // four-column grid, so each label's bottom margin sits inside its own
         // cell and the row is as tall as all four of them. Zeroing the last
         // child alone would leave the other three holding the card open.
         ".preset-row label{margin-bottom:0}"
         // The panels that are ink by structure rather than by appearance
         // restate the caption colour for their own ground. Without it a shared
         // class such as .metric-note brought light --muted (#525952) onto ink
         // at 2.5:1, which is how the line under "Focused today" went faint in
         // the light theme only. Dark already resolved to this value.
         ".hero-card,.live-panel,.chart-card,.gesture,.cube-card{--muted:var(--muted-ink)}"
         ".hero-card{position:relative;isolation:isolate;overflow:hidden;display:grid;grid-template-columns:1fr auto;align-items:center;gap:var(--space-4);margin:var(--space-2) 0 var(--space-4);padding:var(--card-pad);background:var(--ink-ground);color:#fff;border:0;box-shadow:var(--shadow)}"
         ".hero-card:after{content:'';position:absolute;width:180px;height:180px;border-radius:50%;right:-70px;top:-90px;background:var(--lilac);filter:blur(2px);opacity:.9}"
         ".hero-card .eyebrow{color:#aeb6af}.hero-value{position:relative;z-index:1;font-size:clamp(3.6rem,17vw,6.5rem);letter-spacing:-.08em;margin:var(--space-2) 0}.hero-value small{font-size:.17em;letter-spacing:0;color:#b6beb8;margin-left:var(--space-2)}"
         // The hero's ring is a rhythm dial on ink: the live face's track and
         // the card's own ground inside it, so it is the same mark as the four
         // below rather than a cut-out of the paper page.
         ".hero-card .rhythm-dial{margin:0;z-index:1}"
         ".hero-card .rhythm-dial:before{background:#2b322d;background:conic-gradient(var(--side-accent,var(--mint)) 0 calc(var(--fill,0) * 1deg),#2b322d 0)}"
         ".hero-card .rhythm-dial:after{background:var(--ink-ground)}"
         // ------------------------------------------------------------------
         // The live panel
         // ------------------------------------------------------------------
         // The site's ink hero card carrying the cube's own timer face, because
         // a running timer is the one thing on this page that is true only for
         // as long as you are looking at it. It takes the hero card's structure
         // - ink ground, words on the left, a circle on the right - at a size
         // that makes it the page rather than a line above it.
         //
         // --face is the diameter, and every measurement inside is a fraction
         // of it, so the face holds its proportions from 240 px down to a
         // phone. At 240 it IS the panel: the same circle, at the same size.
         // In rem rather than px, so the figures inside it follow a browser's
         // own text size as the rest of the page does (WCAG 1.4.4); at the
         // default 16 px, 15rem is the panel's 240.
         ".live-panel{--face:clamp(9.375rem,42vw,15rem);position:relative;z-index:31;overflow:hidden;display:grid;grid-template-columns:1fr auto;align-items:center;gap:var(--space-5);margin:0 0 var(--space-6);padding:var(--card-pad);border:0;border-radius:var(--radius);background:var(--ink-ground);color:#fff;box-shadow:0 0 0 1px rgba(255,255,255,.05),0 0 110px -34px var(--live-accent,var(--lilac)),0 34px 84px rgba(20,25,22,.5)}"
         // The hero card's lilac bloom, taken in the running side's colour -
         // one colour per side, everywhere. Blurred far harder than the hero
         // card blurs its own: at 2 px this disc is two and a half times the
         // size and reads as a circle clipped by the corner rather than as
         // light coming off the side that is running.
         ".live-panel:after{content:'';position:absolute;width:230px;height:230px;border-radius:50%;right:-84px;top:-108px;background:var(--live-accent,var(--lilac));filter:blur(34px);opacity:.55}"
         ".live-panel .eyebrow{color:#aeb6af}.live-say{position:relative;z-index:1;min-width:0}"
         ".live-lead{margin:0;font-size:clamp(1.7rem,6vw,2.85rem);line-height:1.03;letter-spacing:-.05em;font-weight:800;overflow-wrap:anywhere}"
         ".live-figure{margin:var(--space-4) 0 0;color:var(--live-accent,var(--mint));font-size:clamp(1.02rem,3.2vw,1.3rem);font-weight:800;letter-spacing:-.02em;font-variant-numeric:tabular-nums}"
         ".live-hint{margin:var(--space-4) 0 0;color:#aeb6af;font-size:var(--text-xs);font-weight:700}"
         // Two stacked discs rather than one masked ring: a browser without
         // mask-image would otherwise paint a filled circle over the digits.
         // The outer disc is inset to T_RING_OUTER of the radius and the inner
         // one to T_RING_INNER, which leaves the ring exactly the 10 px the
         // panel draws. The solid track is declared before the conic gradient,
         // so a browser without conic-gradient gets the track and no arc rather
         // than no ring at all.
         ".live-face{position:relative;z-index:1;flex:none;width:var(--face);height:var(--face);border-radius:50%;background:var(--ink-ground);display:grid;place-items:center;box-shadow:0 0 0 1px rgba(255,255,255,.05),0 20px 44px rgba(0,0,0,.34)}"
         ".live-face:before,.live-face:after{content:'';position:absolute;border-radius:50%}"
         ".live-face:before{inset:1.667%;background:#2b322d;background:conic-gradient(var(--live-accent,var(--mint)) 0 calc(var(--live-sweep,0) * 1deg),#2b322d 0);transform:rotate(calc(var(--live-spin,0) * 1deg))}"
         ".live-face:after{inset:5.833%;background:var(--ink-ground)}"
         ".live-face-stack{position:relative;z-index:1;display:grid;justify-items:center;gap:calc(var(--face) * .022);width:76%;text-align:center}"
         // The face's own eyebrow tracking is the glass's: .13em, close to the
         // .14em T_EYEBROW_TRACKING gives a 9 pt label per character. The
         // site's labels came down to .08em when they grew to 13 px; the face
         // quotes the cube, whose label did not grow.
         ".live-name{margin:0;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--live-accent,var(--mint));font-size:calc(var(--face) * .062);font-weight:800;letter-spacing:.13em;text-transform:uppercase}"
         // MM:SS on the glass is 4 digits at 28 px and a colon at 12 px on a
         // 240 px face - 52% of the diameter. This ratio puts the browser's
         // rounded numerals at about the same width. Past an hour the string
         // gains a pair and steps down a face, as it does on the cube.
         ".live-clock{margin:0;font-size:calc(var(--face) * .21);line-height:1.04;letter-spacing:-.05em;font-weight:800;font-variant-numeric:tabular-nums}"
         ".live-clock.long{font-size:calc(var(--face) * .155)}"
         ".live-kind{margin:0;color:#aeb6af;font-size:calc(var(--face) * .054);font-weight:800;letter-spacing:.13em;text-transform:uppercase}"
         ".live-kind.paused{color:var(--coral)}"
         // Contact lost. The face is greyed rather than hidden, because the
         // last figure it held is still worth reading - it just is not now.
         // The opacity eases, so losing the cube reads as a connection going
         // away rather than a repaint gone wrong; the desaturation stays a
         // step, because animating a filter is what stalls a phone. A literal
         // opacity, not one fed through var(), so the transition actually runs
         // (see the veil above for the case where it does not).
         ".live-face{transition:opacity .6s ease}"
         ".live-panel.stale .live-face{opacity:.42;filter:saturate(.35)}"
         // A poll that finds the cube on another side swaps the panel whole;
         // it arrives over 200 ms instead of appearing. The panel alone, never
         // #dash-top: that also holds the veil, and fading an ancestor of a
         // backdrop filter both breaks the blur and costs a full repaint.
         "@keyframes arrive{from{opacity:0}}.live-panel.arrive{animation:arrive .2s ease-out}"
         "@media(prefers-reduced-motion:reduce){.live-face{transition:none}.live-panel.arrive{animation:none}}"
         ".live-panel.stale .live-hint{color:var(--coral)}"
         // "The screen dims": while a timer is running, one veil is drawn across
         // the whole window and the panel is lifted through it, so the running
         // clock is the only thing at full strength and the day's history is
         // behind glass.
         //
         // A veil over the page, rather than opacity on the page. Fading a
         // section that holds an ink card on a paper ground drags the two
         // towards each other until the card is a flat grey slab and the page
         // looks broken; a veil darkens both and leaves the relation between
         // them intact. It is also much the kinder of the two to contrast -
         // opacity pulls text towards its own background, while a veil moves
         // text and ground the same way.
         //
         // The veil darkens AND blurs, because darkening alone still leaves the
         // history legible enough to read past. Behind glass, the figures are
         // plainly there and plainly not the subject, which is the whole point
         // of the state.
         //
         // The blur is what carries most of it, and that is deliberate: the
         // darkness has a ceiling this design cannot pass. The panel's ground
         // is T_INK, the darkest value in the palette, and it is a hero card
         // only because the page around it is paper (DESIGN.md 2). Take the
         // page far enough down and it arrives at the panel's own value - both
         // dark, nothing lifted. At .66 on its own the panel had already
         // stopped winning. Blur has no such ceiling, because the panel is not
         // blurred at all, so depth comes from there.
         //
         // .46 over 7 px still left the history close enough to read past -
         // owners asked for the page to go further down. It now sits at .6
         // over 12 px, and what keeps the panel winning so near the ceiling is
         // its edge rather than its ground: while the page is dimmed the panel
         // carries a brighter hairline and a wider glow in the running side's
         // colour (body.live-focus .live-panel below), so it reads as lit from
         // within rather than as one more dark shape on a dark page.
         //
         // Hover is deliberately not a way out. It was, and it was wrong: the
         // pointer sits somewhere on the page almost all of the time, so the
         // effect this state exists to produce was off almost all of the time,
         // and moving the mouse across the window flickered the entire page.
         // What replaces it is intent - scrolling, or tabbing in. Both say the
         // owner has turned to the history; neither fires by accident.
         //
         // So the ways out are: scroll (see the script, which ramps the veil
         // away as the panel leaves), keyboard focus, and a contrast or
         // reduced-transparency preference, which clears it before it is ever
         // drawn. Nothing is ever behind it unreachably - pointer-events keeps
         // it from swallowing a click on what it covers, so a link under the
         // veil is still a link.
         //
         // --dim-fade is the scroll ramp's one input, and both the darkness and
         // the blur are scaled by it so they leave together. The magnitudes
         // stay here rather than in the script: the script says how far the
         // page has been scrolled, this says what that looks like.
         //
         // The topbar is lifted with the panel, because you still have to
         // navigate, and on a phone the nav is a fixed bar that would otherwise
         // sit under the veil it is meant to float above.
         //
         // 30 and 31, rather than 1 and 2, and the gap is the point. The veil
         // has to out-rank every layer on the page it is covering, and several
         // of those layers are z-index:1 - .hero-value and the hero's day ring
         // lift over the hero card's own blurred disc, .rhythm-pct
         // lifts a percentage over its dial. At z-index:1 the veil merely tied
         // with them, and a tie is settled by document order: the veil is the
         // first child of main, so it lost to every one of them and the biggest
         // number on the page stayed lit while everything around it dimmed.
         //
         // Numbering the veil above the content rather than renumbering the
         // content is what stops that returning. Nothing on this page needs to
         // sit between the history and the veil, so anything a later card
         // introduces at z-index:1 is under it by construction. The panel and
         // the topbar are the two deliberate exceptions and say so.
         // No transition, and that is not an omission.
         //
         // Chrome will not update a transitioned property whose value is
         // computed through var() on an unregistered custom property: declare
         // `transition:opacity` here and the ramp below moves --dim-fade all
         // the way from 1 to 0 while the computed opacity stays at .46 for the
         // whole scroll. Measured, not assumed - and it took the veil with it
         // in both directions, since adding backdrop-filter to the same
         // transition froze the blur too. Registering --dim-fade with @property
         // did not help either.
         //
         // Nothing is lost. The ramp is driven by scroll position, which is
         // direct manipulation: it wants to track the finger, not ease behind
         // it. The eighths below are what keep it from reading as a switch.
         ".screen-dim{position:fixed;z-index:30;inset:0;background:var(--veil);opacity:calc(.6 * var(--dim-fade,1));-webkit-backdrop-filter:blur(calc(12px * var(--dim-fade,1))) saturate(.25);backdrop-filter:blur(calc(12px * var(--dim-fade,1))) saturate(.25);pointer-events:none}"
         "main:focus-within .screen-dim,.topbar:focus-within ~ main .screen-dim{opacity:0;-webkit-backdrop-filter:none;backdrop-filter:none}"
         "body.live-focus .topbar{position:relative;z-index:31}"
         "body.live-focus:before{opacity:.4}"
         "body.live-focus .live-panel{box-shadow:0 0 0 1px rgba(255,255,255,.14),0 0 150px -28px var(--live-accent,var(--lilac)),0 34px 84px rgba(0,0,0,.55)}"
         // No reduced-motion rule for the veil: there is nothing to suppress.
         // It has no transition and no animation - it tracks scroll position,
         // which the owner is moving themselves.
         "@media(prefers-contrast:more){.screen-dim{display:none}}"
         "@media(prefers-reduced-transparency:reduce){.screen-dim{display:none}}"
         ".metrics{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}.metric-card{min-height:126px}.metric-card:nth-child(2){background:var(--lilac)}.metric-card:nth-child(3){background:var(--mint)}.metric-card:nth-child(4){background:#ffe0d9}"
         // An accent fill is a light value on either ground (DESIGN.md 3),
         // so these three cards do not follow the appearance - and cannot
         // inherit text from a page that does. Both values are the paper
         // palette's, restated: identical in light, and the reason lilac
         // and mint do not end up carrying near-white captions in dark.
         ".metric-card:nth-child(2),.metric-card:nth-child(3),.metric-card:nth-child(4){color:#141916;--muted:#525952}"
         ".metric-card .metric-value{font-size:var(--text-2xl)}.metric-note{display:block;margin-top:var(--space-2);color:var(--muted);font-size:var(--text-xs)}"
         ".target-card{padding:var(--card-pad)}.side-dot{display:inline-block;width:10px;height:10px;margin-right:var(--space-2);border-radius:50%;background:var(--side-accent,var(--mint));vertical-align:baseline}.target-row{display:flex;align-items:flex-end;justify-content:space-between;gap:var(--space-3)}.target-row strong{font-size:var(--text-lg);text-align:right}.target-card progress{width:100%;height:9px;margin-top:var(--space-4);border:0;border-radius:99px;overflow:hidden;background:var(--track)}.target-card progress::-webkit-progress-bar{background:var(--track)}.target-card progress::-webkit-progress-value{background:var(--ink);border-radius:99px}.target-card progress::-moz-progress-bar{background:var(--ink);border-radius:99px}"
         "label{display:block;margin:var(--space-4) 0 var(--space-2);color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         "input,select{appearance:none;width:100%;min-height:50px;margin-top:var(--space-2);padding:var(--space-3) var(--space-4);border:1px solid var(--field-line);border-radius:14px;outline:0;background:var(--field-bg);color:var(--ink);font-family:inherit;font-size:var(--text-lg);font-weight:600;line-height:1.2;transition:border-color .18s,box-shadow .18s}"
         "input:focus,select:focus{border-color:#7769ef;box-shadow:0 0 0 4px rgba(119,105,239,.12)}input[type=color]{width:100%;height:50px;padding:var(--space-1);cursor:pointer}input[type=checkbox]{appearance:auto;width:20px;min-height:20px;margin:0 var(--space-2) 0 0;vertical-align:middle;accent-color:var(--ink)}"
         "input[type=radio]{appearance:auto;width:20px;min-height:20px;margin:0;vertical-align:middle;accent-color:var(--ink)}"
         ".choice{margin:var(--space-4) 0 0;padding:0;border:0}"
         ".choice legend{padding:0;color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         ".choice label{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-1) var(--space-3);margin:var(--space-2) 0 0;padding:var(--space-3) var(--space-4);border:1px solid var(--field-line);border-radius:14px;background:var(--field-bg);color:var(--ink);font-size:var(--text-base);font-weight:700;letter-spacing:0;cursor:pointer}"
         ".choice label input{grid-area:1/1;align-self:center;margin:0}"
         ".choice label b{grid-area:1/2;font-weight:800}"
         ".choice label span{grid-area:2/2;color:var(--muted);font-size:var(--text-xs);font-weight:600}"
         ".choice label:has(:checked){border-color:var(--ink);background:var(--inset)}"
         // A folded card: History's export, import and delete. The summary is
         // the card's heading, so a closed fold is one row with a chevron and
         // an open one is the card it always was. A form inside it drops its
         // own frame - a card inside a card reads as a mistake.
         "details.fold{margin:0 0 var(--space-3);border:1px solid var(--card-line);border-radius:var(--radius);background:var(--card-bg);box-shadow:0 1px 0 var(--card-lift)}"
         "details.fold>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);padding:var(--card-pad);font-size:var(--text-lg);font-weight:800;cursor:pointer;list-style:none}"
         "details.fold>summary::-webkit-details-marker{display:none}"
         "details.fold>summary:after{content:'';flex:none;width:8px;height:8px;border-right:2px solid var(--muted);border-bottom:2px solid var(--muted);transform:translateY(-2px) rotate(45deg)}"
         "details.fold[open]>summary:after{transform:translateY(2px) rotate(-135deg)}"
         // Under the title, what the group is set to now (foldStart()). A line
         // of its own rather than beside the title, so a long readout wraps
         // under it at 320 px instead of pushing the chevron off the card.
         "details.fold>summary>span{min-width:0}"
         ".fold-state{display:block;margin-top:var(--space-1);color:var(--muted);font-size:var(--text-sm);font-weight:700}"
         // Settings' reminders, inside their fold: rows ruled apart rather than
         // four cards with an accent bar, which inside a fold would be a card
         // inside a card. The dot carries the colour the glass pulses in.
         ".reminders{display:grid;gap:0 var(--space-6);margin-top:var(--space-4)}"
         ".reminder{min-width:0;padding:var(--space-4) 0;border-top:1px solid var(--line)}"
         ".reminder h3{display:flex;align-items:center;gap:var(--space-2);margin:0 0 var(--space-1)}.reminder h3 .side-dot{margin:0}.reminder h3 .rem-mini{flex:none;width:28px;height:auto}"
         ".fold-body{padding:0 var(--card-pad) var(--card-pad)}.fold-body h3{margin:var(--space-4) 0 var(--space-2)}"
         ".fold-body form{margin:0;padding:0;border:0;background:none;box-shadow:none}"
         "details.advanced{margin:var(--space-4) 0 0}"
         "details.advanced>summary{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) 0;color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase;cursor:pointer;list-style:none}"
         "details.advanced>summary::-webkit-details-marker{display:none}"
         "details.advanced>summary:hover{color:var(--ink)}"
         "details.advanced>summary:after{content:'';width:7px;height:7px;border-right:2px solid currentColor;border-bottom:2px solid currentColor;transform:translateY(-2px) rotate(45deg)}"
         "details.advanced[open]>summary:after{transform:translateY(1px) rotate(-135deg)}"
         // ------------------------------------------------------------------
         // The appearance switch
         // ------------------------------------------------------------------
         // A real checkbox restyled, rather than a div wearing a role. It keeps
         // the native semantics a screen reader and a keyboard already
         // understand, the form posts the same darkMode field it always did,
         // and it needs no script - which matters on a page the cube serves
         // itself with nothing to fall back on.
         //
         // The row overrides the shared `label` rule deliberately: this is a
         // control with a name beside it rather than a caption above a field,
         // so it takes the body ink at reading size instead of the small
         // uppercase-ish label grey.
         ".ap-row{display:flex;align-items:center;gap:var(--space-3);margin:var(--space-4) 0 var(--space-2);color:var(--ink);font-size:var(--text-base);font-weight:750;letter-spacing:0;cursor:pointer}"
         // Kept in the layout at 1 px rather than display:none, which would
         // take the input out of the tab order and leave the switch reachable
         // only by pointer.
         ".ap-row input[type=checkbox]{position:absolute;width:1px;height:1px;min-height:0;margin:0;padding:0;border:0;opacity:0}"
         ".ap-row input[type=checkbox]:focus-visible{outline:0}"
         ".ap-track{position:relative;flex:none;width:58px;height:32px;border:1px solid var(--field-line);border-radius:999px;background:var(--track)}"
         // The ring the input can no longer show for itself, moved to the part
         // that is actually visible.
         ".ap-row input[type=checkbox]:focus-visible+.ap-track{outline:3px solid #7769ef;outline-offset:2px}"
         ".ap-knob{position:absolute;top:2px;left:2px;display:grid;place-items:center;width:26px;height:26px;border-radius:50%;background:var(--ink);color:var(--on-invert)}"
         // The track keeps one value in both states. The site marks a chosen
         // thing by FILL - the current tab, a finished setup step - and the
         // knob already is that fill, so tinting the groove as well would be
         // the same statement made twice in a second colour.
         ".ap-row input[type=checkbox]:checked+.ap-track .ap-knob{transform:translateX(26px)}"
         // The exception: the Pomodoro switch on setup's side cards. There the
         // choice is the brand's own idea - a side that is a Pomodoro - so on
         // it takes the lime fill. Lime as a FILL with ink on it, never as
         // text on paper (DESIGN.md 3), so it holds in both themes.
         ".setup-sides .side-switch input:checked+.ap-track{border-color:var(--lime);background:var(--lime)}"
         ".setup-sides .side-switch input:checked+.ap-track .ap-knob{background:#141916}"
         ".ap-knob{transition:transform .2s ease}"
         "@media(prefers-reduced-motion:reduce){.ap-knob{transition:none}}"
         // One mark at a time, and it is the one the cube is in rather than the
         // one a press would move it to: the knob's position and its mark say
         // the same thing, so neither has to be read against the other.
         ".ap-knob .ap-moon,.ap-row input[type=checkbox]:checked+.ap-track .ap-sun{display:none}"
         ".ap-row input[type=checkbox]:checked+.ap-track .ap-moon{display:block}"
         "button,.button{display:inline-flex;align-items:center;justify-content:center;gap:var(--space-2);min-height:50px;border:0;border-radius:999px;padding:var(--space-3) var(--space-5);background:var(--ink);color:var(--on-invert);font-family:inherit;font-size:var(--text-base);font-weight:800;line-height:1;text-decoration:none;cursor:pointer;box-shadow:0 8px 20px rgba(20,25,22,.14)}button:hover,.button:hover{transform:translateY(-1px)}"
         // The lift eases rather than snapping, and a press sinks a pixel, so
         // the page answers the finger before the cube's reply arrives - the
         // pressed pill on the glass in the browser's own terms. Transform and
         // shadow only, which the compositor handles without a repaint.
         "button,.button{transition:transform .12s ease,box-shadow .12s ease}button:active,.button:active{transform:translateY(1px)}"
         "@media(prefers-reduced-motion:reduce){button,.button{transition:none}button:hover,.button:hover,button:active,.button:active{transform:none}}"
         // The lift is for a button standing on its own. In a row of actions,
         // a table or a fold, a button that rises nudges against its
         // neighbours and the row looks loose under the pointer.
         ".actions :is(button,.button):hover,table :is(button,.button):hover,details.fold :is(button,.button):hover{transform:none}"
         // input:focus above sets outline:0 and replaces the ring with a
         // box-shadow, which is invisible in forced-colours mode and was never
         // extended to buttons, links or the twelve checkboxes - so tabbing
         // through the configuration form showed nothing at all. One real
         // outline, on everything focusable, keyboard focus only.
         "a:focus-visible,button:focus-visible,.button:focus-visible,input:focus-visible,select:focus-visible,summary:focus-visible{outline:3px solid #7769ef;outline-offset:2px}"
         "form>button,form>.button{margin-top:var(--space-2)}.danger{background:#ffe3df;color:#8d281e;box-shadow:none}.muted{color:var(--muted)}.error{padding:var(--space-3) var(--space-3);border-radius:12px;background:#ffe3df;color:#8d281e;font-weight:700}"
         // Setup's head, on the scale. The back link is a fixed 24 px row, and
         // step 1 - which has none - pads its title down by the row and its gap,
         // so all seven steps start their title on the same line and the page does
         // not jump when Back appears. Padding rather than margin: a margin would
         // collapse into the bar's and leave step 1 short by that much.
         ".setup-progress{display:flex;align-items:center;gap:var(--space-2);margin:0 0 var(--space-4)}.setup-progress span{height:5px;flex:1;border-radius:var(--radius-pill);background:var(--step-track)}.setup-progress .done{background:var(--ink)}"
         ".back-link{display:block;width:fit-content;margin-bottom:var(--space-5);color:var(--muted);font-weight:700;line-height:var(--space-5);text-decoration:none}"
         ".setup-progress+.page-intro{padding-top:var(--space-7)}"
         ".activity-card{position:relative;padding-top:var(--space-6);overflow:hidden}.activity-card:before{content:'';position:absolute;left:0;right:0;top:0;height:7px;background:var(--side-accent,var(--apricot))}.activity-card.side-2:before{background:var(--side-accent,var(--lilac))}.activity-card.side-3:before{background:var(--side-accent,var(--coral))}.activity-card.side-4:before{background:var(--side-accent,var(--lime))}.side-chip{flex:none;display:grid;place-items:center;width:28px;height:28px;border-radius:50%;background:var(--ink);color:var(--on-invert);font-size:var(--text-xs);font-weight:850}"
         // The chip used to float in the top corner over 54 px of padding held
         // open for it, which left every side card starting with an empty band
         // the height of a heading. It now leads the card's header row, the
         // number, the name and where the face sits read as one line, and the
         // card starts with what it is about.
         // Every form in the calibration panel is a control inside a card, not a
         // card of its own. Only Recalibrate had been flattened, so on Sides the
         // Capture button and "Wrong side? Start again" each sat in a second
         // box inside the calibration card. In setup, .setup form flattens them
         // anyway, and the one gap that mattered was missing: Recalibrate is a
         // form with no margin, Continue a link with none, and the two pills
         // touched.
         ".cal-redo,.cal-skip,.cal-step form,.cal-restart{padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".cal-redo,.cal-step form{margin:0}.cal-step form>button,.cal-redo>button{margin-top:0}.cal-redo+.button{margin-top:var(--space-3)}"
         ".cal-track{display:flex;gap:var(--space-2);margin:0 0 var(--space-4);padding:0;list-style:none}.cal-track li{display:grid;place-items:center;width:34px;height:34px;border-radius:50%;border:1px solid var(--line);background:var(--surface);color:var(--muted);font-size:var(--text-xs);font-weight:850}.cal-track .done{border-color:var(--ink);background:var(--ink);color:var(--on-invert)}.cal-track .now{border-color:var(--ink);color:var(--ink);box-shadow:0 0 0 4px var(--halo)}"
         ".cal-step{margin:0 0 var(--space-4)}.cal-step h3{margin:var(--space-2) 0 var(--space-3);font-size:var(--text-2xl);letter-spacing:-.03em}.cal-live{margin:0 0 var(--space-4);padding:var(--space-3) var(--space-3);border-radius:12px;background:var(--inset);font-weight:700}.cal-live.ready{background:#e2f0e4;color:#1f5130}.cal-live.muted{color:var(--muted)}"
         // Every action says what it did (DESIGN.md 16), and the sentence that
         // says so arrives rather than appears: a drop of a few pixels over
         // 180 ms draws the eye to it on a page that otherwise reloaded looking
         // the same. The history card it describes is already the redirect's
         // #session- fragment and already open; on a success it also carries
         // the sentence's own green for a moment, so the eye joins the two -
         // mixed into the card's surface, so it is a tint on paper and on ink.
         // :has() rather than a server flag - a browser without it simply
         // shows no tint, which is the page as it was.
         "@keyframes said{from{opacity:0;transform:translateY(-6px)}}.cal-live.ready[role=status]{animation:said .18s ease-out}"
         "@keyframes changed{0%,25%{background-color:color-mix(in srgb,#1f5130 18%,var(--surface))}}main:has(.cal-live.ready[role=status]) .session-card:target{animation:changed 1.6s ease-out}"
         "@media(prefers-reduced-motion:reduce){.cal-live.ready[role=status]{animation:none}main:has(.cal-live.ready[role=status]) .session-card:target{animation:none;outline:2px solid #1f5130;outline-offset:2px}}"
         ".cal-skip{margin:0 0 var(--space-5)}.cal-skip button{margin-top:0}.cal-mirror{margin:calc(var(--space-2) * -1) 0 var(--space-4);font-size:var(--text-xs)}.cal-restart{margin:0 0 var(--space-2);color:var(--muted);font-size:var(--text-xs);font-weight:700}.link-button{width:auto;min-height:0;margin:0;padding:0;background:none;color:var(--muted);font-size:var(--text-xs);font-weight:800;text-decoration:underline;box-shadow:none}.link-button:hover{color:var(--ink);transform:none}"
         ".login{max-width:440px;padding-top:9vh;text-align:center}.login h1{font-size:clamp(2.8rem,13vw,4.2rem)}.login .lede{margin:0 auto var(--space-5)}.login form{text-align:left;box-shadow:var(--shadow)}.login button{width:100%}.login-mark{display:grid;place-items:center;width:76px;height:76px;margin:0 auto var(--space-6);border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 10px rgba(223,255,114,.5)}.login-mark span{width:28px;height:28px;border:7px solid var(--lime);border-radius:50%;border-top-color:transparent}.privacy-note{margin-top:var(--space-4);color:var(--muted);font-size:var(--text-xs)}"
         ".table-wrap{width:100%;overflow-x:auto;border:1px solid var(--line);border-radius:20px;background:var(--surface)}table{width:100%;border-collapse:collapse;font-size:var(--text-sm)}th,td{text-align:left;padding:var(--space-3) var(--space-4);border-bottom:1px solid var(--line)}th{color:var(--muted);font-size:var(--text-xs);letter-spacing:.08em;text-transform:uppercase}tr:last-child td{border-bottom:0}"
         ".session-list{display:grid}.session-card{margin:0;overflow:hidden;border:0;border-top:1px solid var(--line);border-radius:0;background:none;box-shadow:none}.session-list>.session-card:first-child{border-top:0}.session-head{display:flex;align-items:flex-start;justify-content:space-between;gap:var(--space-4)}.session-head :is(h3,h4){margin:0;font-size:var(--text-lg);font-variant-numeric:tabular-nums}.session-sides{display:flex;flex-wrap:wrap;gap:var(--space-1) var(--space-3);margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-sm)}.session-sides span{display:inline-flex;align-items:center}.session-lead{flex:none;margin:0;text-align:right}.session-lead strong{display:block;font-size:var(--text-2xl);line-height:1.1;font-variant-numeric:tabular-nums}.session-lead span{color:var(--muted);font-size:var(--text-xs)}.session-outcomes{margin:var(--space-3) 0 0;color:var(--muted);font-size:var(--text-xs)}.session-outcomes b{color:var(--ink)}.legacy-session{padding:var(--space-4) 0}"
         ".empty{padding:var(--space-6);text-align:center;color:var(--muted);border:1px dashed var(--dash);border-radius:20px}.actions{display:flex;flex-wrap:wrap;gap:var(--space-2)}.actions .button{box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line)}"
         // The footer alone clears the phone's fixed nav. Main used to as well, so
         // a phone page ended in two nav-heights of nothing. The clearance is
         // the bar (68 px with its 13 px labels) and its 10 px offset, then
         // --space-4 of air, plus the home indicator's inset - the bar sits
         // above that inset too, so without it the last line of the page was
         // under the bar on exactly the phones that have one.
         "footer{max-width:1320px;margin:auto;padding:0 var(--space-4) calc(var(--space-7) + var(--space-6) + var(--space-4) + env(safe-area-inset-bottom));color:var(--muted);font-size:var(--text-xs)}"
         // ------------------------------------------------------------------
         // One gap below every box
         // ------------------------------------------------------------------
         // Cards carry their own margin; the boxes that are not cards - an
         // empty state, a table, a list of sessions, a grid of tiles - carried
         // none, so whatever came next sat flush against them. "View all
         // history" touched the empty Today box above it. Rather than a margin
         // on each button that happened to follow one, every such box keeps
         // the same --stack under it, and an action row keeps it above, so a
         // button is spaced from anything it follows.
         // The card eyebrow is the article's own first <b> - a child, never any
         // bold inside it. As a descendant rule it caught every <b> in a card's
         // prose too, and Help printed BALANCED and BATTERY LOW on lines of
         // their own in the middle of a sentence.
         // Help's questions: grouped cards of rows, each a native disclosure. Two
         // columns once there is room, aligned to the top so a group that is
         // opened does not stretch its neighbour.
         ".faq-groups{display:grid;gap:var(--space-3);margin-bottom:var(--stack)}"
         // The group's top is the card inset like any card's; its bottom is
         // shorter by the last row's own padding, which already stands there.
         ".faq-group{margin:0;padding:var(--card-pad) var(--card-pad) var(--space-3)}.faq-group>h3:first-child{margin-top:0}"
         // Two columns that pack rather than a grid of rows. The groups run from
         // three questions to nine, and in a grid each short group sat beside a
         // long one with a gap the height of the difference under it.
         // break-inside keeps a group whole; the margin stands in for the gap
         // a column layout does not have between items.
         ".faq-group h3{margin:var(--space-4) 0 var(--space-1);color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".faq{border-top:1px solid var(--line)}.faq-group h3+.faq{border-top:0}"
         ".faq>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-4);padding:var(--space-3) 0;font-weight:750;cursor:pointer;list-style:none}.faq>summary::-webkit-details-marker{display:none}"
         ".faq>summary:after{content:'+';flex:none;display:grid;place-items:center;width:24px;height:24px;border-radius:50%;background:var(--inset);color:var(--muted);font-weight:800;line-height:1}.faq[open]>summary:after{content:'\\2212'}"
         ".faq>p{margin:0 0 var(--space-4);color:var(--muted);font-size:var(--text-sm);line-height:1.55}"
         "@media(min-width:960px){.faq-groups{display:block;columns:2;column-gap:var(--space-3)}.faq-groups>.faq-group{break-inside:avoid;margin:0 0 var(--space-3)}}"
         ".help-tabs i svg{width:1em;height:1em}"
         ".tip-card{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:var(--space-4) var(--space-5);border-left:6px solid var(--lime)}.tip-card h2{margin:0 0 var(--space-1);font-size:var(--text-lg)}.tip-card p{margin:0}"
         // The battery, low (DESIGN.md 13a): the tip card in coral rather than
         // lime, a chip under the live timer, and the Device card's ring. The
         // danger register stays with critical and closed, which use .error.
         ".battery-tip{border-left-color:var(--coral)}"
         ".battery-row{display:flex;align-items:center;gap:var(--space-4);margin-top:var(--space-2)}"
         ".battery-row strong{display:block}"
         // The card carries a sentence, not a figure, so on a phone's two-up
         // grid it takes the whole row rather than wrapping a word a line.
         "@media(max-width:719px){.grid .battery-card{grid-column:1/-1}}"
         ".battery-card .rhythm-dial{--side-accent:var(--mint)}.battery-card.low .rhythm-dial{--side-accent:var(--coral)}"
         ".session-flag.warn{background:#ffe3df;color:#8d281e}"
         ".live-battery{position:relative;z-index:1;display:inline-flex;align-items:center;gap:var(--space-2);margin:var(--space-3) 0 0;padding:var(--space-1) var(--space-3);border-radius:var(--radius-pill);background:rgba(255,158,140,.14);box-shadow:inset 0 0 0 1px rgba(255,158,140,.35);color:#ff9e8c;font-size:var(--text-xs);font-weight:800}"
         ".live-battery[hidden]{display:none}"
         ".battery-glyph{position:relative;flex:none;width:20px;height:11px;border:2px solid currentColor;border-radius:3px}"
         ".battery-glyph:after{content:'';position:absolute;right:-5px;top:2px;width:2px;height:3px;background:currentColor}"
         ".battery-glyph i{position:absolute;left:1px;top:1px;bottom:1px;max-width:calc(100% - 2px);background:currentColor}"
         "@media(prefers-reduced-motion:no-preference){.live-battery.critical .battery-glyph i{animation:battery-pulse 2.4s ease-in-out infinite}}"
         "@keyframes battery-pulse{50%{opacity:.25}}"
         // The dashboard before its first record: the session strip, carded.
         ".first-run{border-left:6px solid var(--lime)}.first-run h2{margin:0 0 var(--space-1);font-size:var(--text-lg)}.first-run>p{margin:0}"
         ".lesson-list{margin:var(--space-2) 0 0;padding-left:var(--space-5)}.lesson-list li{margin:0 0 var(--space-1)}"
         ".secondary{box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line)}"
         ".card-action{margin:var(--space-4) 0 0;padding:0;border:0;background:none;box-shadow:none}.card-action button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         // The focus guides: steps beside their figure, the figure dropping
         // under the steps on a phone. A phone figure is held to phone width
         // and the browser one allowed wider, so neither is a thumbnail.
         ".focus-nav{display:flex;flex-wrap:wrap;gap:var(--space-2);margin:0 0 var(--stack)}.focus-nav a{padding:var(--space-2) var(--space-4);border-radius:999px;background:var(--chip-bg);color:var(--chip-ink);font-size:var(--text-sm);font-weight:700;text-decoration:none}.focus-nav a:hover{color:var(--ink)}"
         ".focus-guides section{scroll-margin-top:16px}.focus-guides section>h2,.focus-guides .guide h2{margin-top:0}.guide{display:grid;gap:var(--space-5);align-items:start}.guide+.guide{margin-top:var(--space-5);padding-top:var(--space-5);border-top:1px solid var(--line)}"
         ".guide ol{margin:0 0 var(--space-3);padding-left:var(--space-5)}.guide li{margin:0 0 var(--space-2)}.guide figure{margin:0;text-align:center}.guide img{display:block;width:100%;max-width:240px;height:auto;margin:auto}.guide figure.wide img{max-width:420px}.guide figcaption{margin-top:var(--space-2);color:var(--muted);font-size:var(--text-xs)}"
         ".prompt{margin:var(--space-3) 0;padding:var(--space-4) var(--space-4);border-radius:14px;background:var(--inset);font-size:var(--text-sm);overflow-wrap:anywhere}"
         "@media(min-width:720px){.guide{grid-template-columns:minmax(0,1fr) 240px}.guide:has(figure.wide){grid-template-columns:minmax(0,1fr) 380px}}"
         ".empty,.table-wrap,.session-list,.grid,.side-grid,.help-grid,.reminders,.chart-scroll{margin-bottom:var(--stack)}"
         ".actions{margin-top:var(--stack)}.actions:first-child{margin-top:0}"
         // ------------------------------------------------------------------
         // Daily rhythm
         // ------------------------------------------------------------------
         // The day's targets, told the way the cube tells them. These were
         // <progress> bars, which is the browser's idiom for the thing and
         // nobody else's on this product: the glass says progress with a ring,
         // the live face above borrows that ring, and then the four figures
         // directly underneath it reverted to bars. One mark, so they are rings
         // too - and the ring already carries the rule (DESIGN.md 6) that a
         // filling ring is progress towards a target and a solid one is the
         // target met, which is exactly what a daily target needs to say.
         //
         // Two stacked discs rather than one masked ring, for the same reason
         // .live-face stacks them: a browser without mask-image would paint a
         // filled circle straight over the percentage in the middle. The solid
         // track is declared before the conic gradient so a browser without
         // conic-gradient still gets a track rather than nothing at all.
         //
         // 9 px of ring on a 96 px dial rather than the cube's 10-on-240. Held
         // to the cube's proportion it would come out at 4 px, which at this
         // size reads as a hairline rather than as the ring it is quoting; 9 px
         // is the site's own progress-bar weight, which is where the cube got
         // its 10 from in the first place (Theme.h, T_RING_INNER).
         ".rhythm{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         ".rhythm-card{display:grid;justify-items:center;margin:0;padding:var(--card-pad);text-align:center;background:var(--surface)}"
         ".rhythm-dial{--dial:6rem;position:relative;isolation:isolate;display:grid;place-items:center;width:var(--dial);height:var(--dial);margin-bottom:var(--space-4)}"
         ".rhythm-dial:before,.rhythm-dial:after{content:'';position:absolute;border-radius:50%}"
         ".rhythm-dial:before{inset:0;background:var(--track);background:conic-gradient(var(--side-accent,var(--mint)) 0 calc(var(--fill,0) * 1deg),var(--track) 0)}"
         ".rhythm-dial:after{inset:9px;background:var(--surface)}"
         ".rhythm-pct{position:relative;z-index:1;font-size:var(--text-xl);font-weight:800;letter-spacing:-.04em;font-variant-numeric:tabular-nums}"
         ".rhythm-pct small{font-size:.55em;letter-spacing:0;color:var(--muted);margin-left:0}"
         ".rhythm-card b{margin-bottom:var(--space-2)}"
         ".rhythm-name{display:block;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em}"
         ".rhythm-figure{display:block;margin-top:var(--space-1);color:var(--muted);font-size:var(--text-xs);font-weight:700;font-variant-numeric:tabular-nums}"
         // ------------------------------------------------------------------
         // Sessions, and the timers inside them
         // ------------------------------------------------------------------
         // A session is an article inside its day's "Show sessions": its
         // overview, then its timers, read whole. The day is the disclosure.
         ".session-card{padding:var(--space-4) 0}"
         ".session-kicker{margin:0;color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".session-shape{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-1) var(--space-3);margin:var(--space-3) 0 0;color:var(--muted);font-size:var(--text-xs);font-weight:750}"
         ".session-flag{padding:0 var(--space-2);border-radius:var(--radius-pill);background:var(--chip-bg);color:var(--ink);font-weight:800}"
         // The session's span, each timer where it ran in its side's colour and
         // the time between them as hatched track: idle time seen as an absence
         // rather than read as a number. A strip, not a ring - a ring is a
         // target filling (DESIGN.md 6), and a session has none. The pieces are
         // square and the strip rounds the whole, so timers that follow on meet
         // seamlessly; a timer of a few seconds still shows as a sliver.
         ".session-strip{position:relative;height:var(--space-3);margin:var(--space-3) 0 0;overflow:hidden;border-radius:var(--radius-pill);background:repeating-linear-gradient(135deg,var(--track) 0 4px,var(--inset) 4px 6px)}"
         ".session-strip i{position:absolute;top:0;bottom:0;left:var(--a,0);width:max(3px,var(--w,0))}"
         ".session-timers{margin:var(--space-4) 0 var(--space-2)}"
         // A session with under a minute of work keeps its place, slimmer.
         ".session-card.is-short{padding:var(--space-3) 0}.is-short .session-head :is(h3,h4){font-size:var(--text-base)}.is-short .session-lead strong{font-size:var(--text-lg)}.is-short .session-strip{height:var(--space-1);margin-top:var(--space-2)}.is-short .session-shape{margin-top:var(--space-2)}"
         // A day of the history list: one card, its heading the day's ring and
         // its words, then the day's figures, then its sessions behind one
         // disclosure. The ring is the glass's rim, slot for slot (DESIGN.md 13).
         ".day-head{display:flex;align-items:center;gap:var(--space-4);padding:0 0 var(--space-4)}"
         ".day-head h3{margin:0;font-size:var(--text-xl)}.day-head p{margin:0;color:var(--muted);font-size:var(--text-sm)}.day-head b{color:var(--ink)}"
         ".day-head-ring{flex:none;width:56px;height:56px}.day-head-ring circle{fill:none;stroke:var(--track);stroke-width:8;transform:rotate(-90deg);transform-origin:28px 28px}"
         ".day-head-ring .day-head-ring-1{stroke:var(--s1)}.day-head-ring .day-head-ring-2{stroke:var(--s2)}.day-head-ring .day-head-ring-3{stroke:var(--s3)}.day-head-ring .day-head-ring-4{stroke:var(--s4)}"
         // The day's figures: a term over a number, the dashboard's metric in
         // miniature, on the inset ground so they read as one row of facts.
         ".day-figures{display:grid;grid-template-columns:repeat(auto-fit,minmax(9rem,1fr));gap:var(--space-2);margin:0}"
         ".day-figures div{padding:var(--space-3) var(--space-4);border-radius:var(--radius-field);background:var(--inset)}"
         ".day-figures dt{color:var(--muted);font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".day-figures dd{margin:var(--space-1) 0 0;font-size:var(--text-xl);font-weight:800;font-variant-numeric:tabular-nums}"
         ".day-acts-title{margin:var(--space-4) 0 var(--space-2)}"
         ".day-acts{display:grid;grid-template-columns:repeat(auto-fit,minmax(14rem,1fr));gap:0 var(--space-5);margin:0;padding:0;list-style:none}"
         ".day-acts li{display:flex;align-items:center;gap:var(--space-2);padding:var(--space-2) 0;border-top:1px solid var(--line);font-size:var(--text-sm)}"
         ".day-acts span{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.day-acts .side-dot{margin-right:0;flex:none}"
         ".day-acts b{font-variant-numeric:tabular-nums}.day-acts small{color:var(--muted);font-size:var(--text-xs)}"
         // The one disclosure: a full-width bar rather than a small link, as it
         // is the way into everything below it. list-style:none in both dialects
         // removes the native triangle, which arrives at a different size and
         // side in every browser; the chevron is drawn instead.
         ".day-sessions{margin-top:var(--space-4)}"
         ".day-sessions>summary{display:flex;align-items:center;justify-content:space-between;gap:var(--space-3);min-height:50px;padding:var(--space-3) var(--space-4);border:1px solid var(--line);border-radius:var(--radius-field);background:var(--inset);font-weight:800;cursor:pointer;list-style:none}"
         ".day-sessions>summary::-webkit-details-marker{display:none}"
         ".day-sessions>summary:after{content:'';flex:none;width:8px;height:8px;border-right:2px solid var(--muted);border-bottom:2px solid var(--muted);transform:translateY(-2px) rotate(45deg)}"
         ".day-sessions[open]>summary:after{transform:translateY(2px) rotate(-135deg)}"
         ".day-sessions-hide,.day-sessions[open] .day-sessions-show{display:none}.day-sessions[open] .day-sessions-hide{display:inline}"
         ".day-sessions>.session-list{margin-top:var(--space-2)}.day-sessions .session-card:last-child{padding-bottom:0}"
         ".timer-list{margin:0;padding:0;list-style:none}"
         // Four columns, because the four things a row answers are a fixed set:
         // when, what, what KIND of timer, and how long. The name is the only
         // one that flexes, and it is the only one that can be long.
         ".timer-row{display:grid;grid-template-columns:auto minmax(0,1fr) auto auto auto;align-items:center;gap:var(--space-2) var(--space-3);padding:var(--space-2) 0;border-top:1px solid var(--line);font-size:var(--text-sm)}"
         // Edit and Remove sit at the row's end on a wide screen and take a
         // line of their own on a phone, where five columns would squeeze the
         // name to nothing.
         ".timer-actions{display:flex;align-items:center;justify-content:flex-end;gap:var(--space-2)}"
         ".timer-actions form{margin:0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         ".timer-actions :is(button,.button){width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         ".timer-removed{color:var(--muted);font-size:var(--text-xs);font-weight:750}"
         "@media(max-width:719px){.timer-row{grid-template-columns:auto minmax(0,1fr) auto auto}.timer-actions{grid-column:1/-1}}"
         // The time between two timers, as a row in their list: quieter than a
         // timer, because it is the absence of one.
         ".timer-gap{display:flex;flex-wrap:wrap;gap:var(--space-1) var(--space-3);padding:var(--space-2) 0;border-top:1px solid var(--line);color:var(--muted);font-size:var(--text-xs);font-style:italic}"
         ".timer-when{color:var(--muted);font-weight:750;font-variant-numeric:tabular-nums}"
         ".timer-what{display:flex;align-items:center;gap:var(--space-2);min-width:0;font-weight:750}"
         ".timer-what,.timer-row b{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
         ".timer-row b{font-variant-numeric:tabular-nums}"
         // The badge is the row's answer to "what kind of timer was this", and
         // a duration alone cannot give it: a Pomodoro that ran its course and
         // one stopped at the same minute are the same number of minutes. Each
         // register keeps the colour it has everywhere else - mint recovery,
         // the danger fill for a timer cut short, lilac for an open timer.
         ".timer-badge{padding:var(--space-1) var(--space-2);border-radius:999px;background:var(--chip-bg);color:var(--chip-ink);font-size:var(--text-xs);font-weight:800;white-space:nowrap}"
         ".timer-badge.is-break{background:var(--mint);color:#1f5130}"
         ".timer-badge.is-open{background:var(--lilac);color:#302a5e}"
         ".timer-badge.is-cut{background:#ffe3df;color:#8d281e}"
         ".timer-overflow{margin:var(--space-3) 0 0;padding:0;font-size:var(--text-xs)}"
         // One colour per side, everywhere (DESIGN.md 4) - including a row in a
         // list the history store renders without ever seeing the configuration.
         // page() declares the four as custom properties so the store can name a
         // side and let the palette resolve it.
         ".side-dot-1{background:var(--s1)}.side-dot-2{background:var(--s2)}.side-dot-3{background:var(--s3)}.side-dot-4{background:var(--s4)}.side-dot-break{background:var(--mint)}"
         ".timer-what .side-dot{margin-right:0;flex:none}"
         // History editing (B11). The amend forms sit inside a timer row and a
         // card, so they shed the card look every bare form is given; the row's
         // own rule above is their frame. A button keeps a 44 px target (§7).
         ".timer-amend,.session-note-form{margin:0;padding:0;border:0;border-radius:0;background:none;box-shadow:none}"
         // Edit's form is the row's own target: hidden until its link is
         // followed, then across the whole row under it. No script, and the
         // Edit link stays where it was pressed.
         ".timer-amend{grid-column:1/-1;display:none;flex-wrap:wrap;align-items:flex-end;gap:var(--space-2);padding:var(--space-3) var(--space-4);border-radius:var(--radius-field);background:var(--inset)}"
         ".timer-amend:target{display:flex}"
         ".timer-amend .button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm);box-shadow:none}"
         ".timer-hint{flex-basis:100%;margin:0;color:var(--muted);font-size:var(--text-xs)}"
         ".timer-amend label{display:grid;gap:var(--space-1);margin:0;font-size:var(--text-xs)}"
         ".timer-amend input{width:auto;min-height:44px;margin-top:0;padding:var(--space-2) var(--space-3)}"
         ".timer-amend button,.session-note-form button{width:auto;min-height:44px;margin:0;padding:var(--space-2) var(--space-4);font-size:var(--text-sm)}"
         ".timer-row.is-excluded .timer-what,.timer-row.is-excluded b{color:var(--muted);text-decoration:line-through}"
         ".session-note{margin:var(--space-2) 0 0;font-size:var(--text-sm);overflow-wrap:anywhere}"
         ".session-note-form{margin-top:var(--space-4)}.session-note-form label{margin-top:0}"
         // ------------------------------------------------------------------
         // The history charts
         // ------------------------------------------------------------------
         // On ink, and that is a legibility requirement rather than a flourish.
         // The four side accents sit within a few percent of paper's luminance
         // (DESIGN.md 3) - lime measures 1.0:1 against it - so a bar of lime on
         // the paper ground has no edge at all. On ink every accent clears 3:1,
         // which is the floor a chart mark has to meet to be a mark. It is the
         // same move the hero card and the live panel already make, for the
         // same reason: the accent is a light value, so it needs a dark ground.
         ".chart-card{overflow:hidden;padding:var(--card-pad);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".chart-card .eyebrow{color:#aeb6af;margin-bottom:var(--space-1)}"
         // The marks' shelf, an ink card for the art's sake (DESIGN.md "Marks"),
         // with a faint light from the upper right - the art's own light, so the
         // card reads as a case the marks are lit in rather than a flat panel.
         // Closed, the summary is the card's introduction with the latest mark
         // on each ladder beside it, each on a disc ringed the way Today rings
         // progress; open, each ladder is a heading with its total, then a grid
         // of places that wraps at any width - a ladder to a row on a desktop,
         // three places to a row on a phone. The next mark is the earned drawing
         // dimmed, as the glass dims it, so it costs no second image, and it
         // wears Today's ring filling towards it; a later mark is the same again
         // at half strength, so the next stands out from the climb beyond it
         // without a word saying so.
         ".marks-card{background:radial-gradient(90% 140% at 100% 0,rgba(255,255,255,.07),transparent 60%),var(--ink-ground);box-shadow:inset 0 1px 0 rgba(255,255,255,.07),var(--shadow)}"
         ".marks-case>summary{display:grid;gap:var(--space-5);cursor:pointer;list-style:none}"
         ".marks-case>summary::-webkit-details-marker{display:none}"
         ".marks-case>summary:focus-visible{outline:2px solid #fff;outline-offset:var(--space-2);border-radius:var(--radius)}"
         "@media(min-width:900px){.marks-case>summary{grid-template-columns:minmax(0,1fr) auto;align-items:center}}"
         ".marks-latest{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-4) var(--space-5)}"
         ".medal{display:flex;align-items:center;gap:var(--space-3);min-width:0}"
         // Two stacked discs rather than a masked ring, as .rhythm-dial, so a
         // browser without mask-image still draws a ring rather than a blot.
         ".medal-disc,.shelf-art{position:relative;isolation:isolate;display:grid;place-items:center;border-radius:50%}"
         ".medal-disc{flex:none;width:72px;height:72px;transition:transform .4s cubic-bezier(.2,.8,.2,1),box-shadow .4s}"
         ".medal-disc:before,.medal-disc:after,.shelf-next .shelf-art:before,.shelf-next .shelf-art:after{content:'';position:absolute;z-index:-1;border-radius:50%}"
         ".medal-disc:before,.shelf-next .shelf-art:before{inset:0;background:rgba(255,255,255,.12);background:conic-gradient(rgba(255,255,255,.85) 0 calc(var(--fill,0) * 1deg),rgba(255,255,255,.12) 0)}"
         ".medal-disc:after{inset:3px;background:radial-gradient(circle at 35% 30%,#2b332d,var(--ink-ground) 72%)}"
         ".shelf-next .shelf-art:after{inset:2px;background:var(--ink-ground)}"
         ".medal:not(.medal-next) .medal-disc{box-shadow:0 0 32px -8px rgba(255,255,255,.4)}"
         ".medal-disc .mark-art{width:56px;height:56px}"
         ".medal-text{display:grid;min-width:0}"
         ".medal-text small,.medal-text span{color:var(--muted);font-size:var(--text-xs);font-weight:700}"
         ".marks-toggle{display:grid;place-items:center;flex:none;width:40px;height:40px;margin-left:auto;border:1px solid rgba(255,255,255,.18);border-radius:50%;transition:background-color .2s,border-color .2s,transform .4s cubic-bezier(.2,.8,.2,1)}"
         ".marks-toggle:after{content:'';width:8px;height:8px;border-right:2px solid #fff;border-bottom:2px solid #fff;transform:translateY(-2px) rotate(45deg)}"
         ".marks-case[open] .marks-toggle{transform:rotate(180deg)}"
         ".marks-case>summary:hover .marks-toggle{background-color:rgba(255,255,255,.08);border-color:rgba(255,255,255,.36)}"
         ".marks-case>summary:hover .medal-disc{transform:translateY(-2px) scale(1.05)}"
         ".marks-case>summary:hover .medal:not(.medal-next) .medal-disc{box-shadow:0 0 40px -6px rgba(255,255,255,.5)}"
         ".marks-body{margin-top:var(--space-2)}"
         ".shelf-title{display:flex;justify-content:space-between;align-items:baseline;gap:var(--space-4);margin:var(--space-5) 0 0;font-size:var(--text-base)}"
         ".shelf-title b{color:var(--muted);font-variant-numeric:tabular-nums}"
         ".shelf{display:grid;grid-template-columns:repeat(auto-fill,minmax(88px,1fr));gap:var(--space-2);margin:var(--space-3) 0 0;padding:0;list-style:none}"
         // Each place lifts under the pointer into a pool of light, the art
         // drawing forward inside it; an earned mark catches a glint across it,
         // blended so it lights the mineral and leaves the ink ground alone.
         ".shelf li{position:relative;isolation:isolate;display:grid;justify-items:center;align-content:start;min-width:0;padding:var(--space-3) var(--space-1);border-radius:var(--radius);text-align:center;transition:transform .4s cubic-bezier(.2,.8,.2,1)}"
         ".shelf li:before{content:'';position:absolute;inset:0;z-index:-1;border-radius:inherit;background:radial-gradient(60% 50% at 50% 35%,rgba(255,255,255,.1),transparent 70%);opacity:0;transition:opacity .3s}"
         ".shelf li:hover{transform:translateY(-4px)}.shelf li:hover:before{opacity:1}"
         ".shelf-art{width:min(96px,100%);aspect-ratio:1;margin-bottom:var(--space-2)}"
         ".shelf .mark-art{display:block;width:100%;height:auto;aspect-ratio:1;transition:transform .5s cubic-bezier(.2,.8,.2,1),filter .4s,opacity .3s}"
         ".shelf li:hover .mark-art{transform:scale(1.08)}"
         ".shelf-earned .mark-art{filter:drop-shadow(0 6px 12px rgba(0,0,0,.45))}"
         ".shelf-earned:hover .mark-art{filter:drop-shadow(0 0 16px rgba(255,255,255,.25))}"
         ".shelf-earned .shelf-art:after{content:'';position:absolute;inset:0;border-radius:50%;background:linear-gradient(115deg,transparent 40%,rgba(255,255,255,.7) 50%,transparent 60%) 150% 0/250% 100% no-repeat;mix-blend-mode:overlay;opacity:0;pointer-events:none}"
         ".shelf-earned:hover .shelf-art:after{animation:glint .9s ease-out}"
         "@keyframes glint{from{opacity:1;background-position:150% 0}to{opacity:1;background-position:-50% 0}}"
         ".shelf-next .mark-art{width:84%}"
         ".shelf b{font-size:var(--text-sm)}.shelf span{color:var(--muted);font-size:var(--text-xs)}"
         ".shelf-next b,.shelf-later b{color:var(--muted)}"
         ".shelf-later .mark-art{opacity:.5}.shelf-later:hover .mark-art{opacity:.8}"
         // Opening lays the places out left to right, each a beat after the last.
         "@keyframes placed{from{opacity:0;transform:translateY(8px)}}"
         ".marks-case[open] .shelf li{animation:placed .5s cubic-bezier(.2,.8,.2,1) backwards;animation-delay:calc(var(--i,0) * 40ms)}"
         ".marks-case[open] .shelf-title{animation:placed .4s ease-out backwards}"
         "@media(prefers-reduced-motion:reduce){.marks-case *{animation:none!important;transition:none!important}.shelf li:hover,.shelf li:hover .mark-art,.marks-case>summary:hover .medal-disc{transform:none}}"
         ".mark-next{filter:grayscale(1) brightness(.45) contrast(.7)}"
         // Today's next marks: the day's-target card and ring, with the ring in
         // the text colour - an accent would read as a fifth side - round the
         // mark on its own small ink disc, since the art needs the dark ground.
         ".mark-dial{--side-accent:var(--ink)}"
         ".mark-dial .mark-art{position:relative;z-index:1;width:64px;height:64px;border-radius:50%;background:var(--ink-ground)}"
         "@media(min-width:720px){.rhythm.marks-next{grid-template-columns:repeat(2,minmax(0,1fr))}}"
         ".chart-head{display:flex;flex-wrap:wrap;align-items:flex-start;justify-content:space-between;gap:var(--space-4)}"
         ".chart-head h2,.marks-intro h2{margin:0;font-size:var(--text-xl);letter-spacing:-.035em}"
         ".chart-sub{margin:var(--space-2) 0 0;color:#aeb6af;font-size:var(--text-xs);max-width:34rem}"
         ".chart-svg{display:block;width:100%;height:auto;margin-top:var(--space-5)}"
         // A 720-unit drawing scaled into a 290-px phone shrinks its axis type to
         // about five pixels and its bars to hairlines - the chart is still
         // there and can no longer be read. So below the breakpoint it holds
         // its size and scrolls, the way the site's wide tables already do.
         ".chart-scroll{margin-top:var(--space-5)}.chart-scroll .chart-svg{margin-top:0}"
         ".donut-wrap{display:grid;gap:var(--space-5);align-items:center;margin-top:var(--space-4)}"
         ".donut-wrap .chart-svg{width:100%;max-width:270px;margin:0 auto}"
         ".donut-wrap .chart-legend{margin:0}"
         ".chart-legend{display:flex;flex-wrap:wrap;gap:var(--space-2) var(--space-4);margin:var(--space-4) 0 0;padding:0;list-style:none}"
         ".chart-legend li{display:flex;align-items:center;gap:var(--space-2);font-size:var(--text-xs);font-weight:750;color:#e7e9e3}"
         // The swatch is the identity channel; the text beside it never wears
         // the data colour, because these four as TEXT on ink are a pastel on
         // near-black at weights the panel cannot hold.
         ".chart-legend i{flex:none;width:13px;height:13px;border-radius:5px;background:var(--side-accent,var(--mint))}"
         ".chart-legend b{color:#aeb6af;font-weight:750;font-variant-numeric:tabular-nums}"
         // Week or month. Links rather than a control, so the choice survives a
         // reload and can be bookmarked, and so the page needs no script to
         // change what it is showing.
         ".seg{display:inline-flex;flex:none;gap:var(--space-1);padding:var(--space-1);border-radius:999px;background:#2b322d}"
         ".seg a{padding:var(--space-2) var(--space-4);border-radius:999px;color:#aeb6af;font-size:var(--text-xs);font-weight:800;text-decoration:none}"
         ".seg a:hover{color:#fff}.seg a[aria-current=true]{background:#f3f1eb;color:#141916}"
         // Every figure the chart draws, in a table. Not a courtesy: the accents
         // are owner-configurable, so two sides CAN be set to colours no reader
         // can tell apart, and the marks carry a per-bar tooltip that a keyboard
         // or a printout never sees. The numbers are the channel that always
         // works, which is why they are one disclosure away rather than absent.
         ".chart-table{margin-top:var(--space-4)}.chart-table>summary{cursor:pointer;color:#aeb6af;font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         ".chart-table table{margin-top:var(--space-4);font-size:var(--text-xs)}.chart-table th,.chart-table td{padding:var(--space-2) var(--space-3);border-bottom:1px solid #2b322d}"
         ".chart-table th{color:#aeb6af}.chart-table td{font-variant-numeric:tabular-nums}"
         ".chart-empty{margin:var(--space-5) 0 0;padding:var(--space-5);border:1px dashed #39413a;border-radius:18px;color:#aeb6af;text-align:center}"
         // ------------------------------------------------------------------
         // The sides page
         // ------------------------------------------------------------------
         // Two across, three down. As one column these six cards ran to several
         // screens of scrolling for what is a set of six comparable things, and
         // the comparison is the point: the sides are read against each other.
         // Sides' and Settings' forms: each wraps a page of cards, so neither
         // draws a frame of its own.
         ".side-form{margin:0;padding:0;border:0;background:none;box-shadow:none}"
         ".side-grid{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-4);margin:var(--space-4) 0}"
         ".side-grid>section{margin:0;min-width:0}"
".side-grid .side-5{grid-column:1/-1}"
         ".side-note{margin:var(--space-4) 0 0;color:var(--muted);font-size:var(--text-xs)}"
         // The daily target (schema 20): the day's ring above the cards, and
         // each card's minutes between two steps. On a Pomodoro side the steps
         // wear the brand mark - the ink disc and the lime ring - because a
         // step is one Pomodoro, and that ring is the product's own drawing of
         // one. On an open-ended side a step is just 15 minutes, so it says so
         // in words instead. The ring's sign is drawn as bars, not a glyph: a
         // font's minus and plus sit on its baseline, not in the ring's middle.
         ".day-target{display:grid;grid-template-columns:auto minmax(0,1fr);gap:var(--space-5);align-items:center;margin:var(--space-4) 0}"
         ".day-target h2{margin:0 0 var(--space-1)}.day-target p{margin:0}.day-target p+p{margin-top:var(--space-2);font-size:var(--text-xs)}"
         ".day-ring{position:relative;isolation:isolate;display:grid;place-items:center;width:7rem;height:7rem;border-radius:50%;background:var(--track)}"
         ".day-ring:after{content:'';position:absolute;inset:12px;z-index:-1;border-radius:50%;background:var(--surface)}"
         ".day-ring span{display:grid;justify-items:center;line-height:1.1}.day-ring b{font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em;font-variant-numeric:tabular-nums}.day-ring small{color:var(--muted);font-size:var(--text-xs);font-weight:700}"
         ".side-target{margin-top:var(--space-5);padding-top:var(--space-4);border-top:1px solid var(--card-line)}"
         ".target-head{display:flex;align-items:center;justify-content:space-between;gap:var(--space-3)}"
         ".target-title{color:var(--label);font-size:var(--text-xs);font-weight:750;letter-spacing:.02em}"
         ".side-form .target-switch{display:flex;align-items:center;margin:0;color:var(--ink);font-size:var(--text-sm);font-weight:700}"
         ".target-row{display:grid;grid-template-columns:auto minmax(0,1fr) auto;gap:var(--space-3);align-items:center;margin-top:var(--space-2)}"
         ".side-form .target-step{display:grid;place-items:center;min-width:56px;height:48px;min-height:48px;padding:0 var(--space-3);border-radius:var(--radius-pill);box-shadow:none;background:var(--field-bg);color:var(--ink);border:1px solid var(--line);font-size:var(--text-sm);font-weight:800;font-variant-numeric:tabular-nums}"
         ".target-step .step-ring{display:none;position:relative;width:30px;height:30px;border:3px solid var(--lime);border-radius:50%}"
         ".target-step .step-ring:before,.target-step[data-dir='1'] .step-ring:after{content:'';position:absolute;left:50%;top:50%;width:12px;height:3px;border-radius:2px;background:var(--lime);transform:translate(-50%,-50%)}"
         ".target-step[data-dir='1'] .step-ring:after{width:3px;height:12px}"
         ".side-form .is-pomo .target-step{width:48px;min-width:48px;padding:0;border:0;border-radius:50%;background:var(--brand-disc);box-shadow:0 0 0 3px rgba(223,255,114,.5)}"
         ".is-pomo .target-step .step-ring{display:block}.is-pomo .target-step .step-word{display:none}"
         ".side-form .target-step:disabled{opacity:.4;cursor:default;transform:none;box-shadow:none}"
         ".target-field{position:relative;margin:0}.target-field input{margin:0;padding-right:var(--space-7);text-align:center;font-variant-numeric:tabular-nums}"
         ".target-field span{position:absolute;right:var(--space-4);top:50%;transform:translateY(-50%);color:var(--muted);font-size:var(--text-sm);font-weight:700}"
         ".target-note{margin:var(--space-2) 0 0;font-size:var(--text-xs)}"
         ".target-share{display:flex;align-items:center;gap:var(--space-3);margin-top:var(--space-3)}"
         ".rhythm-dial.share-dial{--dial:3.5rem;margin:0;flex:none}.share-dial:after{inset:6px}.share-dial .rhythm-pct{font-size:var(--text-sm)}"
         ".target-share-say{margin:0;color:var(--muted);font-size:var(--text-xs);font-weight:700}"
         ".side-target.is-off .target-row,.side-target.is-off .target-note{opacity:.55}"
         // ------------------------------------------------------------------
         // The help page
         // ------------------------------------------------------------------
         // Every figure on it is an ink card, for the reason the charts are
         // (DESIGN.md 4b) and one more: the glass being drawn IS ink, so a
         // diagram of it on paper would be a picture of a device the owner does
         // not own. The screens section is the exception and takes the page's
         // own cards, because each screen paints its own ground and two of them
         // follow the appearance setting.
         //
         // The art carries no width of its own - the column sizes it - so the
         // one number that decides how big a gesture reads lives in the grid
         // template rather than in seven inline attributes.
         ".sprite{position:absolute;width:0;height:0;overflow:hidden}"
         ".help-grid{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-3);margin:var(--space-4) 0 0}"
         ".gesture{display:grid;grid-template-columns:104px minmax(0,1fr);align-items:center;gap:var(--space-4);margin:0;padding:var(--space-4) var(--space-4) var(--space-4) var(--space-3);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".gesture svg{width:104px;height:auto;display:block;font-family:inherit}"
         ".gesture .eyebrow{margin-bottom:var(--space-1);color:var(--lime)}"
         ".gesture h3{margin:0 0 var(--space-1);font-size:var(--text-lg);letter-spacing:-.035em}"
         ".gesture p{margin:0;color:#aeb6af;font-size:var(--text-xs);line-height:1.45}"
         // The condition, not decoration: three of these gestures exist only on
         // a running timer, and a card that taught one without saying so would
         // send the owner to press a screen that cannot answer.
         ".gesture-when{display:inline-block;margin:var(--space-2) 0 0;padding:var(--space-1) var(--space-3);border-radius:999px;background:#262d27;color:#c8cec8;font-size:var(--text-xs);font-weight:800;letter-spacing:.08em;text-transform:uppercase}"
         // The cube, in the reference pose the numbering is defined from.
         ".cube-card{padding:var(--card-pad);border:0;background:var(--ink-ground);color:#fff;box-shadow:var(--shadow)}"
         ".cube-card .eyebrow{color:#aeb6af;margin-bottom:var(--space-1)}"
         ".cube-wrap{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-5);align-items:center;margin-top:var(--space-5)}"
         ".cube-wrap svg{width:100%;max-width:250px;height:auto;margin:0 auto;display:block;font-family:inherit}"
         ".cube-list{display:grid;gap:var(--space-2);margin:0;padding:0;list-style:none}"
         ".cube-list li{display:flex;align-items:center;gap:var(--space-3);padding:var(--space-3) var(--space-3);border-radius:15px;background:#1d231f;font-size:var(--text-sm);font-weight:750}"
         ".cube-list i{flex:none;display:grid;place-items:center;width:25px;height:25px;border-radius:9px;background:var(--side-accent,var(--mint));color:#141916;font-size:var(--text-xs);font-weight:850;font-style:normal}"
         ".cube-list em{min-width:0;font-style:normal;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
         ".cube-list small{margin-left:auto;min-width:0;color:#aeb6af;font-size:var(--text-xs);font-weight:750;text-align:right}"
         // The Device page's signed-in browsers, one card each.
         ".browsers{display:grid;gap:var(--space-3);margin:0 0 var(--space-4);padding:0;list-style:none}.browsers li{padding:var(--space-3) var(--space-4);border:1px solid var(--line);border-radius:14px}.browsers span{display:block;font-size:var(--text-sm)}"
         // The screens, at the panel's own 240 square. A disc rather than a
         // rounded rectangle, because the corners of that square are the part
         // the hardware drops without a word (DESIGN.md 6) - drawing them would
         // promise a picture the cube cannot paint.
         // Each card is three rows of the grid's - figure, title, caption - as
         // a subgrid, so in any row of cards the titles share a line and so do
         // the captions, however many lines the title above one takes. The
         // caption is left-aligned body text under a centred figure and title,
         // and held to three lines in the copy: the longer explanations are the
         // FAQ's (DESIGN.md 21). A browser without subgrid gets each card on
         // its own rows, which is how they were before.
         ".screen-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3);margin:var(--space-3) 0 0}"
         ".screen{display:grid;grid-row:span 3;grid-template-rows:subgrid;row-gap:0;align-content:start;margin:0;padding:var(--space-4) var(--space-3);text-align:center}"
         ".screen svg{width:100%;max-width:158px;height:auto;margin:0 auto var(--space-3);display:block;border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}"
         ".screen b{display:block;align-self:start;color:var(--ink);font-size:var(--text-base);font-weight:800;letter-spacing:-.025em;text-transform:none}"
         ".screen p{align-self:start;margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-xs);line-height:1.4;text-align:left}"
         // A session, start to finish: sessionStrip()'s screens in order. A
         // numbered list, so a screen reader hears the order the eye follows.
         // On a phone it scrolls sideways one screen at a time rather than
         // stacking nine figures down the page; from 720 px it wraps into
         // rows of three. In setup's practice the stage reached is lit and the
         // ones behind it are ticked off.
         ".strip{display:grid;grid-auto-flow:column;grid-auto-columns:minmax(150px,44%);gap:var(--space-3);margin:var(--space-4) 0 0;padding:0 0 var(--space-2);list-style:none;overflow-x:auto;scroll-snap-type:x mandatory}"
         ".strip li{scroll-snap-align:start;margin:0;padding:var(--space-3);border:1px solid var(--card-line);border-radius:18px;background:var(--surface);transition:border-color .2s,opacity .2s}"
         ".strip svg{display:block;width:88px;height:88px;margin:0 auto var(--space-3);border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}"
         ".strip li>b{display:flex;align-items:center;gap:var(--space-2);color:var(--ink);font-size:var(--text-sm);font-weight:800}"
         ".strip i{flex:none;display:grid;place-items:center;width:22px;height:22px;border-radius:50%;background:var(--inset);color:var(--muted);font-size:var(--text-xs);font-style:normal}"
         ".strip p{margin:var(--space-1) 0 0;color:var(--muted);font-size:var(--text-xs);line-height:1.4}"
         ".strip .now{border-color:var(--ink);box-shadow:0 0 0 2px var(--lime)}.strip .now i{background:var(--lime);color:#141916}"
         ".strip .done i{background:var(--ink);color:var(--paper)}.strip .done{opacity:.7}"
         "@media(min-width:720px){.strip{grid-auto-flow:row;grid-template-columns:repeat(3,minmax(0,1fr));overflow:visible}}"
         "@media(prefers-reduced-motion:reduce){.strip li{transition:none}}"
         // Setup's practice: the next thing to do, above the strip it walks.
         ".practice-now{margin:var(--space-4) 0 0;padding:var(--space-3) var(--space-4);border-left:6px solid var(--lime);border-radius:12px;background:var(--surface);font-size:var(--text-lg)}"
         ".practice-now p{margin:0}"
         ".show-on-cube{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-2);margin:var(--space-2) 0 0}.show-on-cube button{min-height:0;padding:var(--space-1) var(--space-3);font-size:var(--text-xs)}"
         ".practice-extra{display:flex;flex-wrap:wrap;align-items:center;gap:var(--space-2) var(--space-3);margin:var(--space-4) 0 0}"
         // Setup's two kinds of side. Two columns at every width, so the pair
         // reads as a comparison rather than as the first two of help's four.
         ".kinds-intro{margin:0}.screen-grid.kinds{grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3);max-width:480px;margin:var(--space-3) 0 var(--space-5)}.kinds .screen{padding:var(--space-3) var(--space-3) var(--space-4)}"
         // Setup's forms carry no card of their own. Their contents already
         // have one - side cards, choice rows, fields - and on a phone the
         // extra frame cost 40 px of every row, or boxed a lone button.
         // Scoped to setup: Settings keeps its cards and the corner chip.
         ".setup form{padding:0;border:0;background:none;box-shadow:none}.setup-sides .activity-card{padding:var(--space-6) var(--card-pad) var(--card-pad)}"
         ".side-head{display:flex;align-items:center;gap:var(--space-3);margin-bottom:var(--space-1)}"
         ".side-title{flex:1;min-width:0}.side-title h2{margin:0;font-size:var(--text-lg)}.side-title span{display:block;font-size:var(--text-xs);line-height:1.3}"
         ".side-switch{flex:none;margin:0;gap:var(--space-3);font-size:var(--text-sm)}"
         ".minutes-row{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:var(--space-3)}"
         // A timer has no minutes to set, so they give way to a line saying so.
         ".pomo-off{display:none;margin:var(--space-4) 0 0;font-size:var(--text-sm)}.activity-card:has(input[name^=pomo]:not(:checked)) .pomo-only{display:none}.activity-card:has(input[name^=pomo]:not(:checked)) .pomo-off{display:block}"
         // Setup's spacing, set once. Notes under a field or a group, the gap
         // above the step's button, and the boxes the steps stack, so no line
         // of text sits hard against the edge of the box above it.
         ".setup form p.muted,.setup .choice p.muted{margin:var(--space-3) 0 0}.setup form>button{margin-top:var(--space-6)}.setup form>button.link-button,.setup .cal-skip button,.setup .cal-step button,.setup .cal-redo button{margin-top:0}.setup .error{margin:0 0 var(--space-4)}"
         ".setup .grid{margin:var(--space-4) 0}.setup .actions{margin:var(--space-5) 0 0}.setup .cal-live{margin:0 0 var(--space-3)}.setup .cal-mirror{margin:var(--space-3) 0 var(--space-4)}"
         ".setup-h2{margin:var(--space-6) 0 var(--space-1);font-size:var(--text-lg)}.setup .choice{margin:var(--space-6) 0 0}.setup .choice legend{margin-bottom:var(--space-1);color:var(--ink);font-size:var(--text-lg);font-weight:800;letter-spacing:-.03em}"
         // Step 3's reminders. The figure and its caption share one card; the
         // reminders are the side cards' kin - a colour stripe, the switch top
         // right - standing upright, three across from 720 px. Switched off,
         // a card greys its icon and quietens its interval.
         ".rem-intro{display:grid;grid-template-columns:112px minmax(0,1fr);gap:var(--space-4);align-items:center;margin:var(--space-3) 0;padding:var(--card-pad)}"
         ".rem-intro svg{display:block;width:100%;height:auto;border-radius:50%;box-shadow:0 0 0 1px var(--line);font-family:inherit}.rem-intro p{margin:0;color:var(--muted);font-size:var(--text-sm);line-height:1.45}"
         ".reminders{display:grid;gap:var(--space-3)}.reminder-card{position:relative;margin:0;padding:var(--space-6) var(--card-pad) var(--card-pad);overflow:hidden}"
         ".reminder-card:before{content:'';position:absolute;left:0;right:0;top:0;height:7px;background:var(--side-accent,var(--mint))}"
         ".rem-icon{flex:none;width:38px;height:auto;transition:filter .2s,opacity .2s}"
         // A phone gets the side card's row - icon, name, switch - with the
         // interval under it; .rem-top dissolves into the grid to allow it.
         ".reminder-card{display:grid;grid-template-columns:38px minmax(0,1fr) auto;column-gap:var(--space-3);align-items:center}.rem-top{display:contents}"
         ".rem-icon{grid-column:1;grid-row:1/3}.reminder-card .side-switch{grid-column:3;grid-row:1/3}"
         ".reminder-card h2{grid-column:2;grid-row:1;align-self:end;margin:0 0 var(--space-1);font-size:var(--text-lg)}"
         ".setup form .reminder-card>p.muted{grid-column:2;grid-row:2;align-self:start;margin:0;font-size:var(--text-xs);line-height:1.35}"
         ".every{grid-column:1/-1;grid-row:3;display:flex;align-items:center;gap:var(--space-2);margin:0;padding-top:var(--space-4);color:var(--muted);font-size:var(--text-sm);font-weight:700;letter-spacing:0}.every input{flex:none;width:68px;min-height:42px;padding:var(--space-2);text-align:center;font-weight:800}"
         ".reminder-card:has(input[role=switch]:not(:checked)) .rem-icon{filter:grayscale(1);opacity:.45}.reminder-card:has(input[role=switch]:not(:checked)) .every{opacity:.55}"
         "@media(min-width:720px){.reminders{grid-template-columns:repeat(3,minmax(0,1fr))}.rem-intro{max-width:520px}"
         ".reminder-card{display:flex;flex-direction:column;align-items:stretch}.rem-top{display:flex;align-items:center;justify-content:space-between}"
         ".reminder-card h2{margin:var(--space-4) 0 var(--space-1)}.reminder-card h2,.setup form .reminder-card>p.muted{align-self:auto}.every{margin-top:auto;padding-top:var(--space-4)}}"
         "@media(prefers-reduced-motion:reduce){.rem-icon{transition:none}}.setup .cal-restart{margin:var(--space-4) 0 var(--space-2)}"
         // Step 1's cube: each wall lit in turn for two of eight seconds, the
         // glass naming its activity while it is. Negative delays start the
         // later walls mid-cycle, so the first frame already has one lit.
         ".welcome{max-width:230px;margin:var(--space-1) auto var(--space-6)}.welcome svg{display:block;width:100%;height:auto;font-family:inherit}"
         "@keyframes wl{0%,22%{opacity:1}28%,94%{opacity:.25}100%{opacity:1}}@keyframes wg{0%,22%{opacity:1}26%,96%{opacity:0}100%{opacity:1}}"
         ".wl{animation:wl 8s ease-in-out infinite both}.wg{opacity:0;animation:wg 8s ease-in-out infinite both}"
         ".wl1,.wg1{animation-delay:-6s}.wl2,.wg2{animation-delay:-4s}.wl3,.wg3{animation-delay:-2s}"
         "@media(prefers-reduced-motion:reduce){.wl,.wg{animation:none}.wg0{opacity:1}}"
         // Every setup step ends in one action, and on a phone it is the width
         // of the thumb's reach rather than of its label.
         "@media(max-width:719px){.setup form>button:not(.link-button),.setup .button{width:100%}.setup-keep{grid-template-columns:1fr}}"
         // The four reminders, each on its own ground carrying its own icon -
         // the same pairing the glass shows, so the orange screen that arrives
         // mid-timer is one the owner has already seen here.
         ".life-row{display:grid;grid-template-columns:minmax(0,1fr);gap:var(--space-3);margin:var(--space-4) 0 0}"
         ".life-item{display:flex;align-items:center;gap:var(--space-4);margin:0;padding:var(--space-4) var(--space-4)}"
         ".life-item svg{flex:none;width:48px;height:auto}"
         ".life-item b{display:block;color:var(--ink);font-size:var(--text-base);font-weight:800;letter-spacing:-.02em;text-transform:none}"
         ".life-item span{color:var(--muted);font-size:var(--text-xs)}"
         ".help-tabs{display:grid;gap:var(--space-2);margin:var(--space-4) 0 0;padding:0;list-style:none}"
         ".help-tabs li{display:flex;align-items:center;gap:var(--space-3);padding:var(--space-3) var(--space-4);border:1px solid var(--card-line);border-radius:16px;background:var(--surface);font-size:var(--text-sm)}"
         ".help-tabs i{flex:none;display:grid;place-items:center;width:29px;height:29px;border-radius:50%;background:var(--inset);color:var(--muted);font-size:var(--text-sm);font-style:normal}"
         ".help-tabs b{flex:none;width:76px}"
         ".help-tabs span{color:var(--muted)}"
         // Work and break minutes are read only by the countdown. With Pomodoro
         // off they are inert, and two live-looking fields that nothing consults
         // are worse than no fields - so they leave rather than being explained
         // away. Hidden server-side from the stored setting, so the page is
         // right in its first paint and stays right with no script at all.
         "[hidden]{display:none!important}"
         // On a phone two screens across left 130 px for a caption, which no
         // three-line sentence fits. Each card becomes a row instead - the
         // figure beside its title and caption, as a gesture card is laid out.
         // Setup's pair of kinds keeps its side-by-side comparison.
         "@media(max-width:719px){.screen-grid:not(.kinds){grid-template-columns:minmax(0,1fr)}"
         ".screen-grid:not(.kinds) .screen{grid-row:auto;grid-template-rows:auto auto;grid-template-columns:96px minmax(0,1fr);column-gap:var(--space-4);align-items:center;text-align:left}"
         ".screen-grid:not(.kinds) .screen svg{grid-row:1/3;margin:0}"
         ".screen-grid:not(.kinds) .screen b{align-self:end}}"
         "@media(min-width:720px){main{padding:var(--space-7) var(--space-5) var(--space-7)}.live-focus main{padding-top:var(--space-5)}.grid{grid-template-columns:repeat(auto-fit,minmax(190px,1fr))}.metrics{grid-template-columns:repeat(4,minmax(0,1fr))}.hero-card .rhythm-dial{--dial:112px}.live-panel{--face:240px;gap:var(--space-6);min-height:322px}.donut-wrap{grid-template-columns:270px minmax(0,1fr);gap:var(--space-6)}.donut-wrap .chart-legend{display:grid;gap:var(--space-3)}.rhythm{grid-template-columns:repeat(4,minmax(0,1fr))}.side-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.help-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.gesture{grid-template-columns:118px minmax(0,1fr);padding:var(--space-4) var(--space-5) var(--space-4) var(--space-4);gap:var(--space-4)}.gesture svg{width:118px}.cube-wrap{grid-template-columns:250px minmax(0,1fr);gap:var(--space-6)}.life-row,.help-tabs,.reminders{grid-template-columns:repeat(2,minmax(0,1fr))}.side-grid .side-5 .preset-row{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:var(--space-4)}.side-grid .side-5 .preset-row label{margin-top:0}footer{padding:0 var(--space-5) var(--space-6)}}"
         // The side grid stays two across however wide the window. Four cards
         // in three columns left side 4 alone on a row of its own with side 5
         // spanning beneath it, so the four sides read as three plus a stray.
         // Four screens across only once a card is wide enough to hold its
         // caption in three lines; between 720 and 1100 they are two across.
         "@media(min-width:1100px){.screen-grid{grid-template-columns:repeat(4,minmax(0,1fr))}.help-grid{grid-template-columns:repeat(3,minmax(0,1fr))}}"
         // Between the phone bar and a window wide enough for six labelled
         // tabs beside the brand, the tabs tighten rather than wrap.
         "@media(min-width:720px) and (max-width:900px){nav a{padding:var(--space-2) var(--space-2);gap:var(--space-1)}}"
         // At 320 px, the width WCAG 1.4.10 reflows to, two tiles across leave
         // each 137 px: the labels take three lines and "155 / 15 m" puts its
         // unit on a line of its own. One across reads as a list instead.
         "@media(max-width:359px){.metrics{grid-template-columns:1fr}}"
         "@media(max-width:719px){.live-panel{--face:min(15rem,64vw);grid-template-columns:1fr;justify-items:center;gap:var(--space-5);text-align:center}.live-panel .live-say{order:2}.live-panel .live-face{order:1}.live-panel:after{right:-104px;top:-124px}.topbar{height:56px;padding:var(--space-3) var(--space-4)}.topbar nav{position:fixed;z-index:20;left:10px;right:10px;bottom:calc(10px + env(safe-area-inset-bottom));display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:var(--space-1);padding:var(--space-1);border-radius:20px;box-shadow:0 18px 50px rgba(0,0,0,.28);backdrop-filter:blur(14px)}.topbar nav a{min-width:0;flex-direction:column;gap:var(--space-1);padding:var(--space-2) 0;border-radius:15px;letter-spacing:-.01em;text-align:center;overflow-wrap:anywhere}.nav-icon{font-size:var(--text-lg)}.hero-card{min-height:190px}.hero-card .rhythm-dial{align-self:start}.table-wrap{border:0;background:transparent;overflow:visible}table,tbody{display:block}thead,th{display:none}tr{display:grid;margin:0 0 var(--space-3);padding:var(--space-4);border:1px solid var(--card-line);border-radius:18px;background:var(--surface)}td{display:flex;justify-content:space-between;gap:var(--space-4);padding:var(--space-2) 0;border:0;text-align:right;font-weight:700}td:before{content:attr(data-label);color:var(--muted);font-size:var(--text-xs);font-weight:700;letter-spacing:.08em;text-transform:uppercase;text-align:left}.chart-head{flex-direction:column}.chart-scroll{overflow-x:auto;-webkit-overflow-scrolling:touch}.chart-scroll .chart-svg{min-width:580px}.rhythm-dial{--dial:min(5.5rem,28vw)}.timer-row{grid-template-columns:auto minmax(0,1fr) auto;row-gap:var(--space-1)}.timer-when{grid-area:1/1}.timer-what{grid-area:1/2}.timer-row b{grid-area:1/3}.timer-badge{grid-area:2/2/auto/4;justify-self:start;white-space:normal}.chart-table table{display:table;width:100%}.chart-table tbody{display:table-row-group}.chart-table tfoot{display:table-footer-group}.chart-table thead{display:table-header-group}.chart-table tr{display:table-row;margin:0;padding:0;border:0;border-radius:0;background:transparent}.chart-table th,.chart-table td{display:table-cell;padding:var(--space-2) var(--space-2);text-align:right;border-bottom:1px solid #2b322d;font-weight:750}.chart-table td:before{content:none}.chart-table th:first-child,.chart-table td:first-child{text-align:left}.actions .button{flex:1}form button{width:100%}h2{margin:var(--space-6) 0 var(--space-3)}}"
         // Paper (A16). Whatever page is printed loses the bar, the footer and
         // its buttons; the printable week is built to need nothing else. A
         // card holding only a table turns to paper with a rule round it,
         // rather than a block of solid black. A chart stays an ink card on
         // paper too, for DESIGN.md 4b's reason - lime and mint bars have no
         // edge on white - so colours print as drawn, and no card is split
         // across a page.
         "@media print{.topbar,footer,.no-print,.screen-dim{display:none!important}"
         "html,body{background:#fff}main{padding:0;max-width:none}"
         ".chart-card{break-inside:avoid;box-shadow:none}"
         // Scoped under body so check_theme.py, which reads rules without
         // their media query, does not pair these with the screen's ink fill.
         "body .paper-table{background:#fff;color:#141916;border:1px solid #c9ccc5}"
         "body .paper-table th{color:inherit}body .paper-table td{border-bottom-color:#d9dbd5}"
         ".chart-table>div,.chart-table[style]{overflow:visible!important}"
         "*{-webkit-print-color-adjust:exact;print-color-adjust:exact}}"
    ;

// ---------------------------------------------------------------------------
// The page shell
// ---------------------------------------------------------------------------
// Split into a head and a foot so sendPage() can put the body on the wire
// between them without ever holding the finished document in memory.
String Connectivity::pageHead(const String& title, const String& bodyClass) {
  String html;
  // Without the stylesheet the shell is a little over a kilobyte. Reserved with
  // room for a long title and the nav, so the assembly below does not realloc.
  html.reserve(2048);
  // lang is not decoration: without it a screen reader pronounces this British
  // English copy with whatever voice the reader defaults to, which turns
  // "Pomodoro", "minutes" and the activity names into noise.
  // The appearance is a stored setting, not a browser preference, so the page
  // arrives already in it: the attribute is on the element and the palette is
  // resolved before first paint. Nothing flashes and no script is needed.
  // Except the printable week (A16), which is drawn for paper.
  const bool dark = config_ && config_->data().darkMode && bodyClass != "paper";
  html = "<!doctype html><html lang='en'";
  if (dark) html += " data-theme='dark'";
  html += "><head><meta charset='utf-8'>"
          // viewport-fit=cover, so the safe-area insets the sheet clears the
          // phone's tab bar by are real numbers rather than zero: a home-screen
          // app otherwise draws its fixed bar over the home indicator.
          "<meta name='viewport' content='width=device-width,initial-scale=1,viewport-fit=cover'>"
          "<meta name='theme-color' content='";
  // The browser's own chrome around the page - the address bar on a phone, the
  // tab strip on a desktop - reads this. Left at paper it framed a dark page in
  // a light band.
  html += dark ? "#141916" : "#f3f1eb";
  html += "'><title>";
  html += htmlEscape(title);
  html += " · Pomocube</title>";
  // The sheet's own hash is in the URL, so a firmware whose sheet has changed
  // asks for a different file and no browser can pair a new page with an old stylesheet.
  // Nothing else has to expire it, which is what lets the response be immutable
  // rather than revalidated - a revalidation is still a request, and requests
  // are the scarce thing on a server that accepts one connection at a time.
  html += "<link rel='stylesheet' href='/style.css?v=";
  html += stylesheetKey();
  html += "'>";
  // The mark, and the manifest that lets a phone keep the dashboard on its home
  // screen as an app rather than a blank tile. Both are fixed and in flash.
  html += "<link rel='icon' href='/icon.svg' type='image/svg+xml'>"
          "<link rel='manifest' href='/app.webmanifest'>";
  // One colour per side, everywhere (DESIGN.md 4) - declared here rather than
  // inlined at each use because HistoryStore renders the session rows and timer
  // lists without ever seeing the configuration. It names a side; the palette
  // the page carries resolves what that side is.
  //
  // These four stay on the page rather than moving into the sheet with the rest
  // of the palette: they are the owner's settings, they change without the
  // firmware changing, and an immutable file is precisely the wrong place for
  // anything that can move under it.
  // A cube that has never reached NTP - no home Wi-Fi yet, a campus network it
  // cannot join, a phone hotspot that was off - has no date, so it hides the
  // day's figures and stamps history with zero. Any browser that opens a page
  // has a clock, so it offers it once; the cube accepts only while it has none
  // of its own, and the page reloads into the figures it can now show.
  //
  // Offered again on every page while only browsers have set the clock, so a
  // later browser can correct the first one; the cube ignores a difference
  // under two minutes, and stops asking once a time server has answered.
  if (clockSource_ != ClockSource::Network) {
    html += "<script>fetch('/clock',{method:'POST',body:new URLSearchParams("
            "{t:Math.floor(Date.now()/1000)})}).then(function(r){"
            "if(r.status===204)location.reload();}).catch(function(){});</script>";
  }
  html += "<style>:root{--s1:";
  html += colourHex(config_->data().activities[0].colour);
  html += ";--s2:";
  html += colourHex(config_->data().activities[1].colour);
  html += ";--s3:";
  html += colourHex(config_->data().activities[2].colour);
  html += ";--s4:";
  html += colourHex(config_->data().activities[3].colour);
  html += "}</style></head><body";
  // Declared on the element rather than added by script, so a page that dims
  // itself is dimmed in its first paint rather than flashing at full strength.
  if (bodyClass.length()) {
    html += " class='";
    html += bodyClass;
    html += "'";
  }
  html += ">";
  if (authenticated() && config_->isSetupComplete()) html += navigation(server_.uri());
  return html;
}

String Connectivity::pageFoot() {
  String html;
  html.reserve(96);
  // The name and the version, and nothing else. It used to carry a privacy
  // line and a "read at" stamp; the first said on every page what setup
  // already says once, and the second was a timestamp in a footer nobody
  // reads - the live panel and the history's own dates are where staleness
  // shows.
  html = "<footer>Pomocube &nbsp;·&nbsp; v";
  html += POMO_FIRMWARE_VERSION;
  html += "</footer></body></html>";
  return html;
}

// Head, body and foot go out as three writes with the length declared up front,
// so the largest allocation a page makes is whatever its body already was. The
// export handlers have streamed this way from the start; this is the same
// method applied to the pages, which needed it more.
void Connectivity::sendPage(int code, const String& title, const String& body,
                            const String& bodyClass) {
  const String head = pageHead(title, bodyClass);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + body.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(body);
  server_.sendContent(foot);
}

void Connectivity::sendSplitPage(int code, const String& title,
                                 const String& headBody,
                                 const String& tailBody) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + headBody.length() +
                           tailBody.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(headBody);
  server_.sendContent(tailBody);
  server_.sendContent(foot);
}

void Connectivity::sendSplitPage(int code, const String& title,
                                 const String& first, const String& second,
                                 const String& third) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + first.length() + second.length() +
                           third.length() + foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(first);
  server_.sendContent(second);
  server_.sendContent(third);
  server_.sendContent(foot);
}

void Connectivity::sendFlashTailPage(int code, const String& title,
                                     const String& body, PGM_P flashTail) {
  const String head = pageHead(title);
  const String foot = pageFoot();
  server_.setContentLength(head.length() + body.length() + strlen_P(flashTail) +
                           foot.length());
  server_.send(code, "text/html", "");
  server_.sendContent(head);
  server_.sendContent(body);
  server_.sendContent_P(flashTail);
  server_.sendContent(foot);
}

// The one mark (DESIGN.md: an ink disc carrying a lime ring open at the top,
// haloed in translucent lime), drawn rather than loaded.
static const char ICON_SVG[] PROGMEM =
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'>"
    "<circle cx='32' cy='32' r='31' fill='#dfff72' fill-opacity='.35'/>"
    "<circle cx='32' cy='32' r='27' fill='#141916'/>"
    "<path d='M24.5 14.6A19 19 0 1 0 39.5 14.6' fill='none' stroke='#dfff72' "
    "stroke-width='6' stroke-linecap='round'/></svg>";

static const char WEB_MANIFEST[] PROGMEM =
    "{\"name\":\"Pomocube\",\"short_name\":\"Pomocube\",\"start_url\":\"/\","
    "\"display\":\"standalone\",\"background_color\":\"#f3f1eb\","
    "\"theme_color\":\"#141916\",\"icons\":[{\"src\":\"/icon.svg\","
    "\"sizes\":\"any\",\"type\":\"image/svg+xml\",\"purpose\":\"any\"}]}";

// Both unauthenticated for the stylesheet's reason: they carry no owner data,
// and the sign-in page asks for them before there is a session.
void Connectivity::handleIcon() {
  server_.sendHeader("Cache-Control", "public, max-age=604800");
  server_.send_P(200, "image/svg+xml", ICON_SVG);
}

// A day rather than the icon's week: a figure redrawn in a new firmware should
// reach the owner soon, and these URLs carry no version to break the cache.
void Connectivity::sendFlashSvg(PGM_P svg) {
  server_.sendHeader("Cache-Control", "public, max-age=86400");
  server_.send_P(200, "image/svg+xml", svg);
}

void Connectivity::handleWebManifest() {
  server_.sendHeader("Cache-Control", "public, max-age=604800");
  server_.send_P(200, "application/manifest+json", WEB_MANIFEST);
}

// The sheet's key, from its own bytes rather than the firmware version: see
// fnv1a32(). Hashed once, on the first page, and kept - the sheet is in flash
// and cannot change under a running firmware.
const char* Connectivity::stylesheetKey() {
  static char key[9] = "";
  if (key[0] == 0) {
    snprintf(key, sizeof(key), "%08lx",
             static_cast<unsigned long>(fnv1a32(STYLESHEET, sizeof(STYLESHEET) - 1)));
  }
  return key;
}

void Connectivity::handleStylesheet() {
  // Deliberately unauthenticated. It carries no owner data - the side colours
  // are on the page, not in here - and the sign-in screen needs it before there
  // is a session to check.
  const String tag = String("\"") + stylesheetKey() + "\"";
  if (server_.header("If-None-Match") == tag) {
    server_.send(304, "text/css", "");
    return;
  }
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.sendHeader("ETag", tag);
  server_.setContentLength(sizeof(STYLESHEET) - 1);
  server_.send(200, "text/css", "");
  // By pointer, out of flash. sendContent(const String&) would copy the whole
  // sheet onto the heap in order to send it, which is the allocation this
  // change exists to remove.
  server_.sendContent(STYLESHEET, sizeof(STYLESHEET) - 1);
}

// The marks' sprite, sent exactly as MarkSprite.h stores it: gzipped, with the
// encoding declared, so the cube never inflates 250 KB of SVG to send it and
// the browser does the work. Every browser this site supports accepts gzip, so
// Accept-Encoding is not consulted; an <img> that somehow could not would show
// the alt text, and every mark has its name beside it. Unauthenticated for the
// stylesheet's reason - fixed art, no owner data - and immutable for the same
// reason too: the key in the URL is the bytes' own hash, so a firmware with new
// drawings asks for a new file.
void Connectivity::handleMarkSprite() {
  const String tag = String("\"") + MARK_SPRITE_KEY + "\"";
  if (server_.header("If-None-Match") == tag) {
    server_.send(304, "image/svg+xml", "");
    return;
  }
  server_.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  server_.sendHeader("ETag", tag);
  server_.sendHeader("Content-Encoding", "gzip");
  server_.setContentLength(sizeof(MARK_SPRITE_GZ));
  server_.send(200, "image/svg+xml", "");
  // By pointer, out of flash, as the stylesheet is: no heap copy of 45 KB.
  server_.sendContent(reinterpret_cast<const char*>(MARK_SPRITE_GZ),
                      sizeof(MARK_SPRITE_GZ));
}

// One mark from the sprite, by its SVG <view>. Every <img> on a page names the
// same URL, so the sprite is fetched once however many marks are shown. alt is
// empty because the name is always written beside it (DESIGN.md "Marks": art
// never carries meaning alone). The next mark is the same drawing dimmed, as on
// the glass, by the class rather than a second image.
String Connectivity::markImage(uint8_t spriteIndex, bool next, uint16_t px) {
  String html;
  html.reserve(96);
  html += "<img class='mark-art";
  if (next) html += " mark-next";
  html += "' src='/marks.svg?v=";
  html += MARK_SPRITE_KEY;
  html += '#';
  html += MARK_SPRITE_IDS[spriteIndex < MARK_SPRITE_COUNT ? spriteIndex : 0];
  html += "' width='";
  html += px;
  html += "' height='";
  html += px;
  html += "' alt='' decoding='async'>";
  return html;
}

// What is left to the next mark, in words the web has room for
// (markDistanceWebText): the count grouped, and the Pomodoros given the noun
// the glass has to leave off. Empty once a ladder is complete.
String Connectivity::markDistance(bool hours, const MarkTally& marks) const {
  char text[40];
  if (!markDistanceWebText(hours, marks.workSeconds, marks.pomodoros, text,
                           sizeof(text))) {
    return String();
  }
  return String(text);
}

// The shelf: both ladders in full, on an ink card because the art is lit on
// dark (DESIGN.md 4b and "Marks"). Earned marks in colour with the day each was
// crossed; the next mark dimmed, with what is left; the marks after it dimmed
// further, with their names and thresholds, so the whole climb is in view. The
// glass stops at the next mark because it shows one at a time; a shelf is for
// seeing the ladder, and the owner chose to see all of it.
//
// It is a <details>, closed unless asked for (?marks=open, which Today's and
// Help's links carry), because the shelf is taller than every chart above it
// and most visits to History are for the charts. Closed, the summary still
// answers the question a glance asks - where each ladder stands - with the
// latest mark on each, or the next where none is earned yet. No script: the
// browser opens and closes it.
String Connectivity::marksShelfHtml(const HistoryStore::FocusSummary& summary,
                                    bool open) const {
  const MarkTally& m = summary.marks;
  String html;
  html.reserve(7168);
  html += "<section class='chart-card marks-card' id='marks'><details class='marks-case'";
  if (open) html += " open";
  html += "><summary><div class='marks-intro'>"
          "<p class='eyebrow'>What the hours have built</p><h2>Marks</h2>"
          "<p class='chart-sub'>Tracked work earns a crystal at each milestone, and "
          "completed Pomodoros build a cairn a stone at a time. They are read from "
          "your history, so a timer you remove is taken out of them too.</p>"
          "</div><div class='marks-latest'>";
  // Where each ladder stands. An earned mark wears a solid ring - the target
  // met, DESIGN.md 6 - and a ladder with nothing earned shows its first mark
  // dimmed inside a ring filling towards it, as Today does.
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    const bool any = earned > 0;
    const uint8_t index = any ? static_cast<uint8_t>(earned - 1) : 0;
    const uint16_t fill =
        any ? 360u : markProgressPermille(hours, m.workSeconds, m.pomodoros) * 360u / 1000u;
    html += "<div class='medal";
    if (!any) html += " medal-next";
    html += "' style='--fill:";
    html += fill;
    html += "'><span class='medal-disc'>";
    html += markImage(static_cast<uint8_t>(hours ? index : HOUR_MARK_COUNT + index),
                      !any, 56);
    html += "</span><span class='medal-text'><small>";
    html += hours ? (any ? "Latest crystal" : "First crystal")
                  : (any ? "Latest cairn" : "First cairn");
    html += "</small><b>";
    html += hours ? HOUR_MARK_NAMES[index] : POMODORO_MARK_NAMES[index];
    html += "</b><span>";
    if (any) {
      const int64_t when = hours ? m.hourAt[index] : m.pomodoroAt[index];
      html += when > 0 ? dateTextAt(static_cast<time_t>(when), DateStyle::Long)
                       : String("Date unknown");
    } else {
      html += markDistance(hours, m);
    }
    html += "</span></span></div>";
  }
  html += "<span class='marks-toggle' aria-hidden='true'></span></div></summary>"
          "<div class='marks-body'>";
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t count = hours ? HOUR_MARK_COUNT : POMODORO_MARK_COUNT;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    html += "<h3 class='shelf-title'>";
    html += hours ? "Hours of tracked work" : "Completed Pomodoros";
    html += "<b>";
    char total[24];
    groupThousands(hours ? m.workSeconds / 3600u : m.pomodoros, total, sizeof(total));
    html += total;
    if (hours) html += " h";
    html += "</b></h3><ol class='shelf'>";
    for (uint8_t i = 0; i < count; ++i) {
      const uint32_t threshold = hours ? HOUR_MARK_HOURS[i] : POMODORO_MARK_COUNTS[i];
      char grouped[16];
      groupThousands(threshold, grouped, sizeof(grouped));
      String at = grouped;
      at += hours ? " hours" : " Pomodoros";
      const uint8_t sprite = static_cast<uint8_t>(hours ? i : HOUR_MARK_COUNT + i);
      const char* name = hours ? HOUR_MARK_NAMES[i] : POMODORO_MARK_NAMES[i];
      // --i staggers the places in as the case opens, left to right.
      html += "<li style='--i:";
      html += i;
      if (i == earned) {
        html += ";--fill:";
        html += markProgressPermille(hours, m.workSeconds, m.pomodoros) * 360u / 1000u;
      }
      html += "'";
      if (i == earned) html += " class='shelf-next'";
      else if (i > earned) html += " class='shelf-later'";
      else html += " class='shelf-earned'";
      html += "><span class='shelf-art'>";
      html += markImage(sprite, i >= earned, 96);
      html += "</span><b>";
      html += name;
      html += "</b><span>";
      html += at;
      html += "</span>";
      if (i < earned) {
        const int64_t when = hours ? m.hourAt[i] : m.pomodoroAt[i];
        html += "<span>";
        // An undated mark was crossed before the clock was ever set, or in
        // history trimmed before totals were carried: earned, with no day to
        // name rather than an invented one - the glass's wording.
        html += when > 0 ? dateTextAt(static_cast<time_t>(when), DateStyle::Long)
                         : String("Date unknown");
        html += "</span>";
      } else if (i == earned) {
        html += "<span>";
        html += markDistance(hours, m);
        html += "</span>";
      }
      html += "</li>";
    }
    html += "</ol>";
  }
  if (summary.marksPartial) {
    html += "<p class='chart-sub'>The cube trimmed its oldest records before it "
            "began carrying totals forward, so these count from the oldest record "
            "it still holds.</p>";
  }
  html += "</div></details></section>";
  return html;
}

// Today's view of the marks: the next one on each ladder, inside a ring that
// fills across the step being climbed (markProgressPermille) - the ring the
// day's targets beside it already use for progress towards a target. In the
// text colour rather than an accent, because an accent there would read as a
// fifth side. A complete ladder shows its last mark in colour, full.
String Connectivity::marksNextHtml(const HistoryStore::FocusSummary& summary) const {
  const MarkTally& m = summary.marks;
  String html;
  html.reserve(1792);
  html += "<h2>Next marks</h2><div class='rhythm marks-next'>";
  for (uint8_t ladder = 0; ladder < 2; ++ladder) {
    const bool hours = ladder == 0;
    const uint8_t count = hours ? HOUR_MARK_COUNT : POMODORO_MARK_COUNT;
    const uint8_t earned =
        hours ? hourMarksEarned(m.workSeconds) : pomodoroMarksEarned(m.pomodoros);
    const bool complete = earned >= count;
    const uint8_t index = complete ? static_cast<uint8_t>(count - 1) : earned;
    const uint16_t permille = markProgressPermille(hours, m.workSeconds, m.pomodoros);
    const uint32_t percent = permille / 10u;
    const char* name = hours ? HOUR_MARK_NAMES[index] : POMODORO_MARK_NAMES[index];
    html += "<article class='rhythm-card'><div class='rhythm-dial mark-dial' style='--fill:";
    html += permille * 360u / 1000u;
    html += "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='";
    html += percent;
    html += "' aria-label='";
    html += hours ? "Towards the next hour mark" : "Towards the next Pomodoro mark";
    html += "'>";
    html += markImage(static_cast<uint8_t>(hours ? index : HOUR_MARK_COUNT + index),
                      !complete, 64);
    html += "</div><b>";
    html += hours ? "Hours" : "Pomodoros";
    html += "</b><span class='rhythm-name'>";
    html += name;
    html += "</span><span class='rhythm-figure'>";
    if (complete) {
      html += hours ? "Every hour mark earned" : "Every Pomodoro mark earned";
    } else {
      html += markDistance(hours, m);
    }
    html += "</span></article>";
  }
  html += "</div><p class='muted'><a href='/history?marks=open#marks'>All your marks &rarr;</a></p>";
  return html;
}

// The stored RGB565 as the 24-bit hex CSS and <input type=color> both expect.
// CoreLogic owns the conversion so the cube and the browser cannot disagree
// about what a colour is, and so the round trip is covered by the host tests.
String Connectivity::colourHex(uint16_t colour) {
  char output[8];
  snprintf(output, sizeof(output), "#%06lX",
           static_cast<unsigned long>(rgb565ToHex24(colour)));
  return String(output);
}

// A reminder's icon for the web: the scene the glass draws (LifeArt.h, from
// scripts/lifeart.py), as defs and shapes for a 100-unit box that the caller
// sets in its own <svg> at whatever transform it needs. The template's colours
// are shade-level tokens, filled through lifeArtShade() from the reminder's
// ground exactly as the glass fills them, so the browser shows the colours the
// glass shows - the owner's colour for the manual reminder included - and its
// ids carry an @ replaced by tag and the kind, so several icons on one page
// keep their gradients apart.
//
// Streamed into out a run at a time, the way pages are built (CLAUDE.md): the
// template sits in flash and only the finished fragment is ever in the heap.
void Connectivity::appendLifeArt(String& out, uint8_t kind, uint16_t ground,
                                 char tag) {
  if (kind >= LIFE_SUPPORT_ART_COUNT) return;
  char prefix[5] = {'l', tag, static_cast<char>('0' + kind), '-', '\0'};
  char run[65];
  size_t used = 0;
  auto flush = [&]() {
    run[used] = '\0';
    out += run;
    used = 0;
  };
  for (const char* s = LIFE_SUPPORT_ART[kind].svg;; ++s) {
    const char ch = static_cast<char>(pgm_read_byte(s));
    if (ch == '\0') break;
    if (ch == '~') {
      flush();
      const char level = static_cast<char>(pgm_read_byte(s + 1));
      if (level == '\0') break;
      ++s;
      out += colourHex(level == 'g' ? ground
                                    : lifeArtShade(static_cast<uint8_t>(level - '0'),
                                                   ground, T_PAPER));
    } else if (ch == '@') {
      flush();
      out += prefix;
    } else {
      run[used++] = ch;
      if (used == sizeof(run) - 1) flush();
    }
  }
  flush();
}

String Connectivity::htmlEscape(const String& text) {
  String output;
  output.reserve(text.length() + 8);
  for (size_t i = 0; i < text.length(); ++i) {
    switch (text[i]) {
      case '&': output += "&amp;"; break;
      case '<': output += "&lt;"; break;
      case '>': output += "&gt;"; break;
      case '"': output += "&quot;"; break;
      case '\'': output += "&#39;"; break;
      default: output += text[i];
    }
  }
  return output;
}

String Connectivity::timezoneField(const String& label, const char* current,
                                   bool suggest) {
  const String saved = current ? current : "";
  bool matched = false;
  String options;
  options.reserve(suggest ? 6400 : 3600);
  for (const TimezoneChoice& choice : TIMEZONE_CHOICES) {
    const bool selected = saved == choice.posix;
    matched = matched || selected;
    options += "<option value='";
    options += htmlEscape(choice.posix);
    options += "'";
    if (selected) options += " selected";
    // What the setup script matches the browser against: its zone name, and
    // failing that its January and July offsets against this entry's two.
    if (suggest) {
      const ZoneOffsets offsets = posixZoneOffsets(choice.posix);
      options += " data-iana='";
      options += choice.iana;
      options += "' data-o='";
      options += String(offsets.standardEast);
      options += ",";
      options += String(offsets.daylightEast);
      options += "'";
    }
    options += ">";
    options += htmlEscape(choice.label);
    options += "</option>";
  }
  options += "<option value='";
  options += CUSTOM_TIMEZONE_VALUE;
  options += "'";
  if (!matched) options += " selected";
  options += ">Custom POSIX time zone…</option>";

  // The custom input keeps whatever is stored, so a hand-written rule survives
  // a round trip through the form untouched.
  String field = "<label>";
  field += htmlEscape(label);
  field += "<select id='timezone-choice' name='timezone'>";
  field += options;
  field += "</select></label>";
  if (suggest) field += "<p class='muted' id='timezone-hint' hidden></p>";
  field += "<div id='timezone-custom'";
  if (matched) field += " hidden";
  field += "><label>POSIX time zone string<input id='timezone-posix' "
           "maxlength='64' name='customTimezone' autocomplete='off' value='";
  field += htmlEscape(saved);
  field += "'></label></div>"
           "<p class='muted'>The clock changes for daylight saving on its "
           "own.</p>"
           "<script>(function(){const list=document.getElementById('timezone-choice');"
           "const wrap=document.getElementById('timezone-custom');"
           "const posix=document.getElementById('timezone-posix');"
           "function sync(){const isCustom=list.value==='";
  field += CUSTOM_TIMEZONE_VALUE;
  field += "';wrap.hidden=!isCustom;posix.required=isCustom;}"
           "list.addEventListener('change',sync);";
  if (suggest) {
    // The cube cannot know where it is; the browser beside it usually can.
    // Its zone name first, then its offsets in January and July, since a zone
    // the table does not name may still keep the same clock as one it does.
    // Silent if neither matches: the factory choice stands and the hint says
    // nothing it cannot back up.
    field += "try{const zone=Intl.DateTimeFormat().resolvedOptions().timeZone||'';"
             "const y=new Date().getFullYear();"
             "const a=-new Date(y,0,1).getTimezoneOffset(),b=-new Date(y,6,1).getTimezoneOffset();"
             "const lo=Math.min(a,b),hi=Math.max(a,b);"
             "const opts=Array.from(list.options);"
             "let pick=opts.find(function(o){return o.dataset.iana&&o.dataset.iana.split(' ').indexOf(zone)>=0;});"
             "let how='this browser\u2019s time zone ('+zone+')';"
             "if(!pick){pick=opts.find(function(o){if(!o.dataset.o)return false;"
             "const p=o.dataset.o.split(',').map(Number);"
             "return Math.min(p[0],p[1])===lo&&Math.max(p[0],p[1])===hi;});"
             "how='this browser\u2019s clock';}"
             "if(pick){list.value=pick.value;const hint=document.getElementById('timezone-hint');"
             "hint.textContent='Chosen from '+how+'. Change it if the cube lives somewhere else.';"
             "hint.hidden=false;}}catch(e){}";
  }
  field += "sync();})();</script>";
  return field;
}

String Connectivity::timezoneFromForm(WebServer& server) {
  String timezone = server.arg("timezone");
  if (timezone == CUSTOM_TIMEZONE_VALUE) timezone = server.arg("customTimezone");
  timezone.trim();
  return timezone;
}

long Connectivity::boundedArg(WebServer& server, const String& name,
                              long fallback, long minimum, long maximum) {
  if (!server.hasArg(name)) return fallback;
  const String value = server.arg(name);
  if (value.length() == 0) return fallback;
  char* end = nullptr;
  const long parsed = strtol(value.c_str(), &end, 10);
  if (!end || *end != '\0') return fallback;
  return constrain(parsed, minimum, maximum);
}

void Connectivity::handleDashboard() {
  if (!authenticated()) return requireLogin();
  if (!config_->isSetupComplete()) {
    server_.sendHeader("Location", "/setup");
    server_.send(302);
    return;
  }
  const time_t now = timeValid() ? time(nullptr) : 0;
  // Computed once and shared: the "Today" tile used to derive its own day
  // boundary from UTC (now - now % 86400) while the target bars below used
  // local midnight, so the two figures on the same page disagreed by the UTC
  // offset - an hour apart all summer under the default Europe/London zone.
  time_t localMidnight = 0;
  time_t weekMidnight = 0;
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    local.tm_hour = local.tm_min = local.tm_sec = 0;
    // Let mktime resolve DST for midnight itself rather than inheriting the
    // flag for the current time, which is wrong on the two transition days.
    local.tm_isdst = -1;
    struct tm week = local;
    localMidnight = mktime(&local);
    // The week's first midnight, stepped on the field for the same reason
    // focusBuckets() steps its weeks that way: across a clock change, seven
    // times 86400 seconds back is an hour off a midnight.
    week.tm_mday -= daysIntoWeek(static_cast<uint8_t>(week.tm_wday),
                                 timeLocale().weekStart);
    weekMidnight = mktime(&week);
  }
  // The one live element on the page. Everything else is history - closed
  // records, with the timer still open stepped onto them by the script - so
  // this is what tells the owner the tab is still true, and the script below
  // refreshes the page when it stops being so.
  //
  // It takes two forms. A timer with digits on it gets the full panel: the
  // cube's own face at the top of the page, with the rest of the page dimmed
  // behind it, because for as long as a timer is running that is the only thing
  // here that is not yesterday's news. An idle cube keeps the one-line strip -
  // there is nothing to enlarge, and a page that dimmed itself around "The cube
  // is idle." would be shouting about nothing.
  const bool liveFace = liveFaceReady();
  // Three regions the dashboard script swaps in place when the timer changes
  // phase (A9): the live panel, the strip that stands in for it, and the
  // figures. Each is always present, empty when it has nothing to show, so
  // the swap never has to work out where a region should go.
  String body = "<main><div id='dash-top'>";
  if (liveFace) {
    body += "<div class='screen-dim' aria-hidden='true'></div>";
    body += livePanel();
  }
  body += "</div>";
  body += "<div class='page-intro'>"
          "<h1>Today, at a glance.</h1><p class='lede'>Where your focus went today, side by side with your targets.</p></div>";
  body += "<div id='dash-strip'>";
  if (!liveFace) {
    body += "<p class='cal-live' id='live-strip' role='status' aria-live='polite'>" +
            liveStrip() + "</p>";
  }
  body += "</div><div id='dash-figures'>";
  // Above the tiles, not below them: the tiles are what the page is for, and a
  // warning printed under them is read after the reader has decided they are
  // done. Below the intro, though - the banner is not the page's subject.
  body += batteryBanner();
  body += storageBanner();
  // Before the first record, the page has nothing of the owner's to show, and
  // the tiles below read as zeros on a cube that has not been used. So it
  // shows how one is used instead, and goes for good with the first timer
  // saved: the same lifetime as the focus link's card, keyed on the history
  // itself so there is nothing extra to store.
  if (history_->isEmpty() && !live_.sessionActive) {
    body += "<section class='first-run'><h2>Your first session</h2><p class='muted'>"
            "Rest a numbered side on the desk. These are the screens you will "
            "meet, in order. <a href='/help'>Help</a> has every gesture.</p>";
    body += sessionStrip(-1);
    body += "</section>";
  }

  // The day's total target: the counted sides only, as the glass's day ring
  // counts them - enabled, and with their daily target switched on.
  uint32_t targetMinutes = 0;
  for (uint8_t side = 1; side <= 4; ++side) {
    const ActivityConfig& activity = config_->data().activities[side - 1];
    if (dailyTargetCounted(activity.enabled, config_->data().dailyTargetOffMask,
                           side)) {
      targetMinutes += activity.dailyTargetMinutes;
    }
  }
  // The timer and session still open, cut to what each figure adds. A timer
  // is not stamped with when today's part of it began, so its share of today
  // is its tracked time up to the seconds since midnight - exact unless it
  // was paused across midnight, which is minutes on one night at most.
  HistoryStore::LiveFigures open;
  const uint32_t sinceMidnight =
      localMidnight > 0 && now > localMidnight ? static_cast<uint32_t>(now - localMidnight) : 0;
  const uint32_t timerToday = min(live_.trackedSeconds, sinceMidnight);
  if (live_.onBreak) open.breakToday = timerToday;
  else open.workToday = timerToday;
  open.sessionOpen = live_.sessionActive;
  open.wall = liveWallSeconds();
  open.sessionToday = live_.sessionStart > 0 && live_.sessionStart >= localMidnight;
  open.sessionThisWeek = live_.sessionStart > 0 && live_.sessionStart >= weekMidnight;
  body += history_->dashboardHtml(now, localMidnight, weekMidnight, targetMinutes, open);
  // Offered until something has read the focus link once, then gone for good.
  // The feature is worth having and nothing on the cube points to it, so the
  // one page every owner opens carries the way in.
  if (!config_->focusLinkUsed()) {
    body += "<section class='tip-card'><div><h2>Quiet distractions while you work</h2>"
            "<p class='muted'>Your browser or phone can set distracting sites aside "
            "whenever a work timer runs.</p></div>"
            "<a class='button' href='/focus'>Set up the focus link &rarr;</a></section>";
  }
  if (now > 0) {
    // Disabled sides are skipped rather than drawn at nought. A side the owner
    // switched off can never accrue a minute, so its bar was a target that
    // could not move and read as a day gone wrong.
    uint8_t shown = 0;
    String cards;
    // One scan of the store for all four rings, taken before the loop rather
    // than inside it. Asking per side read the whole history four times over to
    // draw one row.
    uint32_t sideSeconds[4] = {0, 0, 0, 0};
    history_->secondsForSidesSince(localMidnight, sideSeconds);
    uint8_t enabledSides = 0;
    for (uint8_t side = 1; side <= 4; ++side) {
      const ActivityConfig& activity = config_->data().activities[side - 1];
      if (!activity.enabled) continue;
      ++enabledSides;
      // A side whose target is switched off has asked to be left out of the
      // day, and a ring with nothing to fill towards would draw it at nought.
      if (sideFlag(static_cast<uint8_t>(config_->data().dailyTargetOffMask),
                   side)) {
        continue;
      }
      ++shown;
      // The running timer's side counts it now, the same as the tiles above.
      const uint32_t closedSeconds = sideSeconds[side - 1];
      const uint32_t liveSeconds =
          !live_.onBreak && live_.side == side ? open.workToday : 0;
      const uint32_t minutes = (closedSeconds + liveSeconds) / 60;
      const uint32_t percent = min(100UL, minutes * 100UL / activity.dailyTargetMinutes);
      // The ring is the product's mark for progress towards a target, on the
      // glass and on the live face above - so the day's targets use it too
      // rather than the browser's own bar. 3.6 degrees a percent, held as
      // integers because a fractional degree is invisible and the arithmetic
      // is cheaper.
      const uint32_t sweep = percent * 36 / 10;
      // data-side, data-target and data-base let the script step the ring,
      // its percentage and its figure as the running timer counts.
      cards += "<article class='rhythm-card' data-ring='side' data-side='" + String(side) +
               "' data-target='" + String(activity.dailyTargetMinutes) +
               "' data-base='" + String(closedSeconds) + "' style='--side-accent:" +
               colourHex(activity.colour) + "'><div class='rhythm-dial' style='--fill:" +
               String(sweep) +
               // Four rings sharing one label read identically to a screen
               // reader. The name is what tells them apart, and valuetext is
               // what stops the percentage being read without its minutes.
               "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='" +
               String(percent) + "' aria-valuetext='" + String(minutes) + " of " +
               String(activity.dailyTargetMinutes) + " minutes' aria-label='" +
               htmlEscape(activity.name) + ", today against a daily target of " +
               String(activity.dailyTargetMinutes) + " minutes'><span class='rhythm-pct'>" +
               String(percent) + "<small>%</small></span></div>"
               "<b><span class='side-dot' aria-hidden='true'></span>Side " + String(side) +
               "</b><span class='rhythm-name'>" + htmlEscape(activity.name) +
               "</span><span class='rhythm-figure'>" + String(minutes) + " / " +
               String(activity.dailyTargetMinutes) + "m</span></article>";
    }
    body += "<h2>Daily rhythm</h2>";
    if (shown) {
      body += "<div class='rhythm'>" + cards + "</div>";
    } else if (enabledSides) {
      body += "<div class='empty'>No side has a daily target switched on. Set "
              "one in <a href='/sides'>Sides</a>.</div>";
    } else {
      body += "<div class='empty'>Every side is switched off, so nothing is being "
              "tracked. Turn one back on in <a href='/sides'>Sides</a>.</div>";
    }
  } else {
    // Previously the whole section simply vanished, alongside a hero reading
    // nought - a clock that has never been set looked exactly like a day with
    // no work in it.
    body += "<h2>Daily rhythm</h2><div class='empty'>The cube's clock has not been "
            "set yet, so it cannot tell which minutes belong to today. Connect it "
            "to Wi-Fi, or use <b>Sync time now</b> on the Device page.</div>";
  }
  // Today's, rather than the last eight whenever they happened. The page is
  // "Today, at a glance" from its heading down, and a list that quietly reached
  // back into last week was the one thing on it that was not about today.
  //
  // Each session card lists the timers inside it. A session is the unit an
  // owner recognises - "this morning" - and which timers made it up is the
  // question they ask second; on Today the sessions arrive shown, since they
  // are what the owner came to read.
  // Between the day's targets and its sessions: the other thing the day's work
  // is climbing towards. One more pass over the store, on a page that is
  // fetched when a timer starts or stops and not on a schedule.
  {
    const HistoryStore::FocusSummary marks =
        history_->focusSummary(now, timeLocale().weekStart);
    body += marksNextHtml(marks);
  }
  body += "<h2>Today's sessions</h2>";
  if (now > 0) {
    body += history_->sessionsHtml(localMidnight, 8, true, timeLocale());
  } else {
    body += "<div class='empty'>The cube's clock has not been set yet, so it cannot "
            "tell which sessions belong to today.</div>";
  }
  // The focus link stays reachable from here after the tip above has gone. The
  // tip retires once the link has been read, but an owner setting up a second
  // browser, or a phone, still starts from Today - and had nothing to follow.
  body += "<p class='actions'><a class='button' href='/history'>View history &rarr;</a>"
          "<a class='button secondary' href='/focus'>Set up focus &rarr;</a></p></div>";
  // /live touches no storage - see handleLive() - so the poll is cheap, and the
  // PAGE is reloaded only when a timer starts or stops, because that is the
  // only moment the closed records under the figures change - the open timer
  // is added to them in the browser (figures()). Not reloaded, in fact:
  // the page is fetched and its three regions swapped in place, so the
  // reader's scroll position, an open session card and the keyboard focus
  // outside them survive a pause or a finished Pomodoro (A9). Only a failed
  // fetch falls back to a reload. Reloading on a schedule
  // instead would scan the history file on a timer for as long as any tab
  // stayed open.
  //
  // Two cadences. The digits are stepped locally once a second, the way the
  // glass steps its own, so the panel is a clock rather than a figure that
  // lurches every poll. The poll itself only has to catch drift and state
  // changes: five seconds while a timer runs, because a panel this large still
  // counting after the timer has ended is the one failure worth spending a
  // request on, and the original twenty when there is nothing counting.
  //
  // Neither cadence runs while the tab is hidden. Every request holds the cube
  // at 160 MHz for twelve seconds (HARDWARE_NOTES), so a pinned tab polling
  // all day keeps it at its high clock all day for a page nobody is reading.
  // Hiding the tab stops the schedule and the local count; showing it polls at
  // once, and until that poll answers the face is marked stale, because the
  // figure it holds is however old the hiding made it. The tab's title goes
  // back to the page's own while hidden for the same reason: a countdown in
  // the title that nothing reconciles would miss a pause or a finish.
  body += "<script>(function(){"
          "const el=function(id){return document.getElementById(id);};"
          // Bound again after a swap, which replaces the nodes they name.
          "let panel,strip,lead,figEl,hint,nameEl,clockEl,kindEl,battEl,battText;"
          "function bind(){panel=el('live-panel');strip=el('live-strip');"
          "lead=el('live-lead');figEl=el('live-figure');hint=el('live-hint');"
          "nameEl=el('live-name');clockEl=el('live-clock');kindEl=el('live-kind');"
          "battEl=el('live-battery');battText=el('live-battery-text');}"
          "bind();if(!panel&&!strip)return;"
          // Seeded with the object the panel above was built from, so the clock
          // is already ticking rather than holding its first value until the
          // first poll lands.
          "let state=" + scriptJson(liveJson()) + ",last=null,stale=false,timer=0,busy=false;"
          "const ORBIT=" + String(static_cast<uint32_t>(T_ORBIT_PIP_DEGREES)) + ";"
          "function pad(n){return (n<10?'0':'')+n;}"
          // timerDigitsText(), in the browser. The one place that rule is
          // written twice, and unavoidably: nothing else can format the local
          // ticks between polls.
          "function digits(s){const h=Math.floor(s/3600);"
          "return (h?pad(h)+':':'')+pad(Math.floor(s/60)%60)+':'+pad(s%60);}"
          "function figure(s){const m=Math.floor(s.seconds/60);let f;"
          "if(s.seconds<60){f=s.seconds+(s.seconds===1?' second':' seconds');}"
          "else if(m<60){f=m+(m===1?' minute':' minutes');}"
          "else{f=Math.floor(m/60)+' h '+(m%60)+' min';}"
          "return f+(s.countdown?' left':' so far');}"
          "function sentence(s){if(!s.session)return 'The cube is idle.';"
          "if(s.timing){const what=s['break']?'On a break':('Working on '+s.name);"
          "return what+' '+String.fromCharCode(183)+' '+figure(s);}"
          "if(s.paused&&s.offer)return 'Timer paused, waiting on whether to start '+s.offer+'.';"
          "if(s.paused)return 'Session running, timer paused.';"
          "return 'Session running, no timer.';}"
          // Written only when it actually changes, so the live region announces
          // at the granularity of the words - about once a minute - rather than
          // once for every second the digits step.
          "function set(node,text){if(node&&node.textContent!==text)node.textContent=text;}"
          // The tab carries the timer too, so a dashboard in a tab beside the
          // one being read still says how long is left - and says Done when a
          // Pomodoro finishes, which is the moment the glass is easiest to
          // miss. A page served over plain http is not a secure context, so the
          // browser offers it no notifications; the title is what it has. A
          // hidden tab gives it up, along with the polls that kept it true.
          "const base=document.title;"
          "function title(s){let t=base;"
          "if(s.phase==='complete')t='Done \\u00b7 '+s.name;"
          "else if(s.phase==='breakOver')t='Break over \\u00b7 Pomo';"
          "else if(s.phase==='asking')t='Still on? \\u00b7 Pomo';"
          "else if(s.timing)t=digits(s.seconds)+' \\u00b7 '+(s['break']?'Break':s.name);"
          "if(document.title!==t)document.title=t;}"
          // The day's figures under the panel: each span's closed records
          // (data-base) plus what is still open, so they count with the clock
          // rather than holding still until the timer closes. A today-bound
          // figure adds no more of the timer than has passed since midnight,
          // the same cut the server made when it rendered the span.
          "function since(){const m=new Date();m.setHours(0,0,0,0);"
          "return Math.max(0,Math.floor((Date.now()-m.getTime())/1000));}"
          "function figures(s){const brk=!!s['break'],tr=s.tracked||0,wall=s.session?(s.wall||0):0,"
          "day=Math.min(tr,since());"
          "document.querySelectorAll('[data-live]').forEach(function(n){const k=n.dataset.live;"
          "const t=n.dataset.day?day:tr;"
          "const v=(+n.dataset.base||0)+(k==='wall'?wall:(k==='break')===brk?t:0);"
          "set(n,n.dataset.unit==='h'?(v/3600).toFixed(1):String(Math.floor(v/60)));});"
          // A ring is a side's (data-side) or the day's, which any work fills.
          "document.querySelectorAll('[data-ring]').forEach(function(c){"
          "const mine=!brk&&(c.dataset.ring==='work'||s.side===+c.dataset.side);"
          "const tg=+c.dataset.target||1,v=(+c.dataset.base||0)+(mine?day:0);"
          "const m=Math.floor(v/60),p=Math.min(100,Math.floor(m*100/tg));"
          "const d=c.classList.contains('rhythm-dial')?c:c.querySelector('.rhythm-dial'),pc=c.querySelector('.rhythm-pct');"
          "if(d){d.style.setProperty('--fill',Math.floor(p*36/10));"
          "if(d.getAttribute('aria-valuenow')!==String(p))d.setAttribute('aria-valuenow',p);"
          "const vt=m+' of '+tg+' minutes';if(d.getAttribute('aria-valuetext')!==vt)d.setAttribute('aria-valuetext',vt);}"
          "if(pc&&pc.firstChild)set(pc.firstChild,String(p));"
          "set(c.querySelector('.rhythm-figure'),m+' / '+tg+'m');});}"
          "function paint(){if(!state)return;const s=state;title(s);figures(s);"
          "if(strip){set(strip,sentence(s));"
          "strip.className='cal-live'+(s.timing?' ready':'');return;}"
          "const d=digits(s.seconds);set(clockEl,d);"
          "clockEl.className='live-clock'+(d.length>5?' long':'');"
          "set(nameEl,s.name);set(kindEl,s.paused?'Paused':s.kind);"
          "kindEl.className='live-kind'+(s.paused?' paused':'');"
          "panel.style.setProperty('--live-accent',s.colour);"
          "if(s.target>0){"
          "const done=Math.min(1,Math.max(0,(s.target-s.seconds)/s.target));"
          "panel.style.setProperty('--live-sweep',Math.round(done*360));"
          "panel.style.setProperty('--live-spin',0);}"
          // Six degrees a second is one turn a minute, which is ORBIT_PERIOD_MS
          // - so the browser's pip sits where the glass's pip sits.
          "else{panel.style.setProperty('--live-sweep',ORBIT);"
          "panel.style.setProperty('--live-spin',(s.seconds%60)*6);}"
          // The battery chip: shown only below the glass's low line, and its
          // glyph filled to the figure. Hidden is an attribute, not a class,
          // so a reader skips it with the chip.
          "if(battEl){const low=s.battery&&s.battery!=='fine';battEl.hidden=!low;"
          "battEl.className='live-battery'+(s.battery==='critical'?' critical':'');"
          "set(battText,s.batteryText||'');const g=battEl.querySelector('i');"
          "if(g)g.style.width=Math.min(100,s.batteryPercent||0)+'%';}"
          "set(lead,s['break']?'On a break.':('Working on '+s.name+'.'));"
          "set(figEl,(s.paused?'Paused '+String.fromCharCode(183)+' ':'')+figure(s));"
          "set(hint,s.phase==='asking'"
          "?('The cube is asking whether you are still on '+s.name+'. Answer it there, or it ends the timer at when you were last seen.')"
          ":s.paused&&s.offer"
          "?('The cube is asking whether to start '+s.offer+'. Answer it there.')"
          ":(s.paused?'Tap Resume on the cube, or end the timer there.'"
          ":'Tap the cube to pause, or hold it for the menu.'));}"
          // A clock that keeps counting after the cube stops answering is
          // exactly the lie the live element exists to prevent, so lost contact
          // stops the tick and says so on the panel itself.
          "function halt(text){stale=true;"
          "if(strip){strip.textContent=text;strip.className='cal-live';return;}"
          "panel.classList.add('stale');set(hint,text);}"
          // The swap. The figures always; the panel and strip only when the
          // panel itself appears or leaves, since paint() keeps a standing one
          // current on its own.
          "async function refresh(face){try{"
          "const r=await fetch(location.pathname,{cache:'no-store'});if(!r.ok)throw 0;"
          "const doc=new DOMParser().parseFromString(await r.text(),'text/html');"
          "const ids=face?['dash-top','dash-strip','dash-figures']:['dash-figures'];"
          "ids.forEach(function(id){const a=el(id),b=doc.getElementById(id);"
          "if(a&&b)a.innerHTML=b.innerHTML;});"
          "if(face){document.body.classList.toggle('live-focus',!!el('live-panel'));"
          "const lp=el('live-panel');if(lp)lp.classList.add('arrive');"
          "bind();faded=-1;shade();}"
          "}catch(e){location.reload();}}"
          // Session wall time runs through pauses, tracked time only while the
          // timer counts - the same split the store records them under. A
          // timer still inside its provisional window reports nothing tracked
          // and is left at nothing until a poll says it has been kept.
          "function advance(){if(stale||!state)return;"
          "if(state.session&&state.wall>0)state.wall++;"
          "if(!state.timing){figures(state);return;}"
          "if(state.tracked>0)state.tracked++;"
          "state.seconds=state.target>0?Math.max(0,state.seconds-1):state.seconds+1;"
          "paint();}"
          "function hidden(){return document.visibilityState==='hidden';}"
          // The only way a poll is scheduled, so a hidden tab schedules none.
          "function later(ms){clearTimeout(timer);timer=hidden()?0:setTimeout(poll,ms);}"
          // Stale without the lost-contact complaint: nothing has failed, the
          // figure is only old. Cleared by the next poll that answers.
          "function rest(){stale=true;if(document.title!==base)document.title=base;"
          "if(strip){set(strip,'Catching up with the cube.');strip.className='cal-live';return;}"
          "panel.classList.add('stale');set(hint,'Catching up with the cube.');}"
          "async function poll(){busy=true;try{const r=await fetch('/live',{cache:'no-store'});"
          // A lapsed session must not be reported as an idle cube.
          "if(r.status===401){busy=false;halt('Signed out. Reload to sign in again.');return;}"
          "if(!r.ok)throw 0;const s=await r.json();"
          // face is in the key because the two forms of this element are chosen
          // server-side: the panel appearing or leaving is a different page.
          // The battery's level and closed notice are in it too, so the banner
          // above the figures comes and goes with them without a reload.
          "const key=s.session+'|'+s.timing+'|'+s.face+'|'+s.name+'|'+s.battery+'|'+s.batteryClosed;"
          "const swap=last!==null&&last!==key,faceSwap=swap&&state&&state.face!==s.face;"
          "last=key;state=s;"
          "if(swap)await refresh(faceSwap);"
          // An answer that lands after the tab was hidden is already old by the
          // time anyone sees it, so it leaves the face stale for the next one.
          "if(hidden())rest();"
          "else{stale=false;if(panel)panel.classList.remove('stale');paint();}"
          "}catch(e){halt('Lost contact with the cube. Reload to try again.');}"
          // Every second through a countdown's last minute, so the tab says Done
          // when the glass does rather than up to five seconds after it; the
          // cube names the rest of the cadence, two seconds on external power.
          "busy=false;"
          "later(state&&state.timing?(state.countdown&&state.seconds<=60?1000:(state.poll||5000)):20000);}"
          // A poll still in flight when the tab returns schedules the next one
          // itself, so returning starts one only when none is running.
          "document.addEventListener('visibilitychange',function(){"
          "if(hidden()){clearTimeout(timer);timer=0;rest();}"
          "else if(!busy){clearTimeout(timer);poll();}});"
          // Scrolling is the way out of the dim, and now the main one: hover is
          // not, deliberately, so this is what has to carry it. Turning to the
          // history means scrolling to it, and by the time the panel has left
          // the top of the window the veil is only in the way of the figures
          // the owner scrolled down to read. It ramps rather than switches, so
          // the lights come up as the panel leaves, and it is a position rather
          // than a one-way trip - scrolling back to the panel dims again.
          //
          // Quantised rather than continuous:
          // the veil is blurring the whole viewport behind it, and re-rasterising
          // that on every scroll frame is the one thing on this page that could
          // actually stutter. Eighths across the ramp is a step roughly every
          // 32 px of scroll - under a pixel of blur at a time, which is below
          // what the eye separates - for a fraction of the repaints.
          //
          // Only the ramp lives here. What a ramp of 1 or 0 looks like is in
          // the CSS, which scales both the darkness and the blur by it.
          "let faded=-1;"
          "function shade(){const dim=document.querySelector('.screen-dim');if(!dim)return;"
          "const ramp=Math.max(0,1-window.scrollY/260);"
          "const step=Math.round(ramp*8)/8;"
          "if(step!==faded){faded=step;dim.style.setProperty('--dim-fade',step);}}"
          "addEventListener('scroll',shade,{passive:true});shade();"
          "setInterval(advance,1000);paint();"
          "if(hidden())rest();else later(panel?5000:20000);})();</script></main>";
  sendPage(200, "Dashboard", body,
                                      liveFace ? String("live-focus") : String());
}

// The head of a folded card (details.fold): the title, and under it what the
// group is set to now, so a page of closed folds still answers "how is this
// set?" without opening any of them. The caller writes the body and closes it
// with </div></details>. Appended piece by piece, like every page fragment.
static void foldStart(String& out, const char* id, const char* title,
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
static String foldFromHashScript() {
  return "<script>(function(){function o(){var h=location.hash.slice(1),"
         "d=h&&document.getElementById(h);if(d&&d.tagName==='DETAILS')d.open=true;}"
         "o();addEventListener('hashchange',o);})();</script>";
}

// What goes, said the same way on both steps so the second is not a softer
// version of the first.
static void appendFactoryResetLosses(String& out) {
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
static String choiceGroup(const char* legend, const char* field, uint8_t chosen,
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
static String durationSelect(const char* label, const char* field,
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
static String timeField(const char* label, const char* field,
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
static String pairSelect(const char* label, const char* field, uint8_t value,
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

// Setup's clock, date and week controls: Settings' own, with the browser's
// locale suggested over them as the time zone is. Suggested only while all
// three are still the factory's, so someone returning to step 2 after
// choosing keeps their choice. Silent where the browser cannot say: Firefox
// has no week information, so a short list of the regions whose calendars
// start on Sunday stands in for it, and a region outside both keeps Monday.
static String setupLocaleFields(const DeviceConfig& c) {
  String out;
  out.reserve(1500);
  out += pairSelect("Clock", "clockFormat", c.s19.clockFormat,
                    "24-hour (13:05)", "12-hour (1:05 pm)");
  out += pairSelect("Dates", "dateOrder", c.s19.dateOrder,
                    "Day first (28 Dec)", "Month first (Dec 28)");
  out += pairSelect("Weeks start on", "weekStart", c.s19.weekStart, "Monday",
                    "Sunday");
  const bool factory = c.s19.clockFormat == CLOCK_FORMAT_24H &&
                       c.s19.dateOrder == DATE_ORDER_DAY_MONTH &&
                       c.s19.weekStart == WEEK_START_MONDAY;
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
  // The checking and result screens replace the form, and a channel-hopping
  // scan while the radio is mid-association would only slow the verdict down.
  const bool checkingCredentials =
      step == 2 && server_.arg("checking") == "1" &&
      (trial_ == WifiTrial::Running || trial_ == WifiTrial::Passed);
  const bool shouldStartWifiScan = step == 2 && !checkingCredentials;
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
  if (step == 1) {
    body += "<div class='page-intro'><h1>Let&rsquo;s set up your cube.</h1>"
            "<p class='lede'>It takes a few minutes. Keep the cube nearby &mdash; you&rsquo;ll turn it over near the end.</p></div>";
    body += setupWelcome();
    body += "<a class='button' href='/setup?step=2'>Begin setup &rarr;</a>";
  } else if (checkingCredentials && trial_ == WifiTrial::Passed) {
    body += "<div class='page-intro'>"
            "<h1>The cube joined your Wi-Fi.</h1><p class='lede'>It switches to <b>" +
            htmlEscape(c.wifiSsid) +
            "</b> when setup finishes. Until then it stays on its setup "
            "network so you can carry on here.</p></div>"
            "<a class='button' href='/setup?step=3'>Continue &rarr;</a>";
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
            "<p class='actions'><a class='button' href='/setup?step=2'>Enter different details</a></p>"
            "<script>(function(){const live=document.getElementById('trial-live');"
            "async function tick(){try{"
            "const r=await fetch('/setup/network-check',{cache:'no-store'});"
            "if(!r.ok)throw 0;const state=(await r.text()).trim();"
            "if(state==='ok'){location.href='/setup?step=3';return;}"
            "if(state==='failed'||state==='idle'){location.href='/setup?step=2';return;}"
            "}catch(e){live.textContent='Lost contact with the cube. Rejoin the setup network and reload this page.';return;}"
            "setTimeout(tick,1500);}setTimeout(tick,1500);})();</script>";
  } else if (step == 2) {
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
    body += timezoneField("Time zone", c.timezone,
                          strcmp(c.timezone, FACTORY_TIMEZONE) == 0);
    body += setupLocaleFields(c);
    // Said as it is. "Returns whenever home Wi-Fi is unavailable" stopped being
    // true when recovery gained its ten-minute window and fifteen-minute
    // back-off, and an owner who believed it waited for a network that had
    // already gone quiet.
    body += "<p class='muted'>If home Wi-Fi goes away later, this setup network "
            "comes back for ten minutes so you can fix it from a phone. After that "
            "the cube switches its radio off and tries home Wi-Fi every fifteen "
            "minutes, and at once when it is moved and set down. While it waits, "
            "a tap on <b>WiFi status</b> in its menu tries again straight away "
            "and brings the setup network back for another ten minutes.</p>"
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
  } else if (step == 3) {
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
    body += "<div class='page-intro'><h1>How the cube keeps time.</h1>"
            "<p class='lede'>Three questions about its habits, then the breaks "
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
    body += "<h2 class='setup-h2'>Reminders</h2>";
    body += setupReminders();
    body += "<button>Save and continue &rarr;</button></form>";
    // The glass shows the answer as it is chosen (handleSetupPreview()):
    // side 1, counting the way the row just picked says. Fire and forget - a
    // phone that has dropped off the setup network loses only the preview.
    body += "<script>(function(){"
            "document.querySelectorAll('input[name=timing]').forEach(function(r){"
            "r.addEventListener('change',function(){"
            "fetch('/setup/preview',{method:'POST',body:new URLSearchParams({side:'1',timing:r.value})})"
            ".catch(function(){});});});})();</script>";
  } else if (step == 4) {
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
    body += "<form class='setup-persona' method='get' action='/setup'>"
            "<input type='hidden' name='step' value='4'>"
            "<label>Start from an example<select name='persona'>"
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
            "const body=new URLSearchParams({side:n,timing:'3',"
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
  } else if (step == 5) {
    body += "<div class='page-intro'><h1>Show the cube which side is which.</h1><p class='lede'>Put each numbered side on the desk when asked. There are five.</p></div>";
    noteCalibrationPrompt(nextCalibrationSide(config_->calibrationMask()));
    const bool allCaptured = (config_->calibrationMask() & 0x1F) == 0x1F;
    // The way out sits above the captures, not after them: someone who cannot
    // teach the cube now - no desk, no time, an enclosure that already matches
    // the reference mounting - should find that out before reading five steps
    // rather than after. It carries the palette's danger fill because the
    // factory map is an assumption: every side may read wrong until they come
    // back and capture them, which is not what a quiet secondary link implies.
    if (!allCaptured) {
      body += "<form class='cal-skip' method='post' action='/calibrate'>"
              "<input type='hidden' name='setup' value='1'>"
              "<input type='hidden' name='defaults' value='1'>"
              "<button class='danger'>Skip and use the standard layout</button></form>";
    }
    body += calibrationPanel(true, calibrationNotice(server_.arg("cal")));
    if (allCaptured) {
      body += "<a class='button' href='/setup?step=6'>Continue &rarr;</a>";
    } else {
      body += "<p class='muted'>Continue appears after all five.</p>";
    }
  } else if (step == SETUP_PRACTICE_STEP) {
    body += practiceStep();
  } else {
    body += "<div class='page-intro'><h1>All set.</h1><p class='lede'>Note these down. You&rsquo;ll need them to sign in, or if the cube loses Wi-Fi.</p></div>"
            "<div class='grid setup-keep'><article><b>Setup network</b><strong>" + htmlEscape(setupSsid_) + "</strong></article>"
            "<article><b>Device PIN</b><strong>" + String(c.devicePin) + "</strong></article></div>"
            "<form method='post' action='/setup/complete'><button>Finish setup &rarr;</button></form>";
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
                 c.s19.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS;
      if (stayOnIt) c.s19.lastJoinedNetwork = tried.slot;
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
  c.s19.clockFormat = static_cast<uint8_t>(
      boundedArg(server_, "clockFormat", c.s19.clockFormat, CLOCK_FORMAT_24H,
                 CLOCK_FORMAT_12H));
  c.s19.dateOrder = static_cast<uint8_t>(
      boundedArg(server_, "dateOrder", c.s19.dateOrder, DATE_ORDER_DAY_MONTH,
                 DATE_ORDER_MONTH_DAY));
  c.s19.weekStart = static_cast<uint8_t>(
      boundedArg(server_, "weekStart", c.s19.weekStart, WEEK_START_MONDAY,
                 WEEK_START_SUNDAY));
  if (!config_->save()) {
    sendPage(500, "Setup", setupFailurePage(
                          "Those network details did not save.",
                          "The cube could not store the network, time zone and "
                          "clock you entered. Nothing was lost - go back and save them again.",
                          "/setup?step=2", "Back to step 2"));
    return;
  }
  // An empty name is the "skip Wi-Fi for now" answer, and there is nothing to
  // try; everything else is tried before the owner is walked any further.
  if (c.wifiSsid[0] == '\0') {
    server_.sendHeader("Location", "/setup?step=3");
    server_.send(303);
    return;
  }
  beginWifiTrial();
  server_.sendHeader("Location", "/setup?step=2&checking=1");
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
                          "/setup?step=4", "Back to step 4"));
    return;
  }
  server_.sendHeader("Location", "/setup?step=5");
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
                          "/setup?step=3", "Back to step 3"));
    return;
  }
  server_.sendHeader("Location", "/setup?step=4");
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
                          "capture the ones still outstanding, or accept the "
                          "factory positions there.",
                          "/setup?step=5", "Back to orientation"));
    return;
  }
  if (config_->data().wifiSsid[0] != '\0') {
    // Everything the owner needs once this page is gone, because the phone is
    // about to lose the cube: its address, the address it was given when the
    // password was tried, the PIN, and fair warning that the browser will ask
    // for it again - the new address is a different site to the browser, so
    // the sign-in on this one does not carry over.
    String body = "<main class='login'><h1>Setup saved</h1>"
                  "<p>The cube will leave its setup network in a moment and connect to <b>";
    body += htmlEscape(config_->data().wifiSsid);
    body += "</b>.</p><p>Reconnect this phone to your normal Wi-Fi, then open "
            "<b>http://";
    body += hostname_;
    body += ".local/</b>";
    if (trialIp_.length() && trialIp_ != "0.0.0.0") {
      body += ", or <b>http://";
      body += htmlEscape(trialIp_);
      body += "/</b> - the address your router gave it a minute ago, which is "
              "usually the one it gets again";
    }
    body += ".</p><p>You will be asked for the PIN once more there: <b>";
    body += String(config_->data().devicePin);
    body += "</b>. Your browser treats the new address as a different site.</p>"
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
  body += "<section id='focus-link' class='tip-card'><div><h2>Focus link</h2>"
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
  if (c.s19.networkJoinOrder == NETWORK_ORDER_BY_SLOT) body += " checked";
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
  body += "<p>PIN: <b>";
  body += c.devicePin;
  body += "</b>. Setup credentials are also shown on the device.</p>"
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
    "box.querySelector('.target-share-say').textContent=c?\"of the day's total target\":(f('enabled'+n).checked?'Not counted: target off':'Not counted: side off');"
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
  out += " daily target on'> On</label></div><div class='target-row'>"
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
  out += "</p><div class='target-share'><div class='rhythm-dial share-dial' "
         "style='--fill:";
  out += String(static_cast<uint32_t>(share) * 36UL / 10UL);
  out += "'><span class='rhythm-pct'>";
  out += counted ? String(share) : String("-");
  out += counted ? "<small>%</small>" : "";
  out += "</span></div><p class='target-share-say'>";
  out += counted ? "of the day's total target"
                 : (a.enabled ? "Not counted: target off"
                              : "Not counted: side off");
  out += "</p></div></div>";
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
                "colour and a daily target, and tell the cube which way up it is.</p></div>";
  const String saved = server_.arg("saved");
  if (saved == "fail") {
    body += "<p class='error' role='alert'>" + saveNotice(saved) + "</p>";
  } else if (saved == "1") {
    body += "<p class='cal-live ready' role='status'>Sides saved to the cube.</p>";
  }

  body += "<form class='side-form' method='post' action='/sides/save'>";
  body += dayTargetPanel();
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
  // The result was previously discarded on the combined form, so a save that
  // reached RAM but never reached NVS redirected to a page rendering the
  // in-RAM struct - showing the owner exactly what they typed, and losing all
  // of it on the next boot.
  const bool stored = config_->save();
  server_.sendHeader("Location", stored ? "/sides?saved=1" : "/sides?saved=fail");
  server_.send(303);
}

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
    String state = c.darkMode ? "Dark" : "Light";
    state += c.s19.clockFormat == CLOCK_FORMAT_12H ? ", 12-hour clock"
                                                   : ", 24-hour clock";
    if (c.s19.largerText) state += ", larger text";
    foldStart(body, "appearance", "Appearance", state, false);
  }
  // The two marks the whole convention rests on, drawn rather than set: the
  // page loads no icon font and no CDN, and an emoji sun renders as a different
  // picture on every platform - including, on some, a colour one that ignores
  // the ink it is meant to be drawn in. currentColor makes both inherit the
  // knob's own text colour, so they invert with the knob and need no second
  // copy for the dark palette.
  // The eight rays run 6.6 to 9.8 of the 24-unit box, and the core is r=3.5.
  // The first draft had a fat r=4.1 core with 2-unit rays and read as a fuzzy
  // disc rather than as a sun: at this size the rays ARE the sun, so they get
  // the room and the core gives it up. A round linecap adds half the stroke
  // beyond each end, which is what keeps the outer reach at 11 of the 12 the
  // box allows rather than clipping.
  //
  // The track is decoration and says so. The switch's accessible name is the
  // words beside it, which is the same sentence the checkbox has always been
  // labelled with - a sun and a moon are a convention, not a label, and a
  // control announced as "sun, moon" would be worse than one announced plainly.
  body += "<label class='ap-row'><input type='checkbox' name='darkMode'";
  if (c.darkMode) body += " checked";
  body += "><span class='ap-track' aria-hidden='true'><span class='ap-knob'>"
          "<svg class='ap-sun' viewBox='0 0 24 24' width='17' height='17' "
          "fill='none' stroke='currentColor' stroke-width='2.4' "
          "stroke-linecap='round'><circle cx='12' cy='12' r='3.5' "
          "fill='currentColor' stroke='none'/>"
          "<path d='M12 5.4L12 2.2M12 18.6L12 21.8M5.4 12L2.2 12M18.6 12L21.8 12"
          "M16.67 7.33L18.93 5.07M7.33 7.33L5.07 5.07"
          "M16.67 16.67L18.93 18.93M7.33 16.67L5.07 18.93'/></svg>"
          // A disc with a disc taken out of its upper right, which is the same
          // crescent the cube draws on the glass - see drawMoonMark().
          "<svg class='ap-moon' viewBox='0 0 24 24' width='16' height='16' "
          "fill='currentColor'><path d='M12 3a6 6 0 0 0 9 9 9 9 0 1 1-9-9z'/>"
          "</svg></span></span><span>Dark appearance</span></label>"
          "<p class='muted'>For the cube's calm screens and this app. A running "
          "timer is always dark.</p>";
  // Larger text (A52), which Large names folded into. One switch for every
  // screen rather than one per screen: an owner who needs the larger face on
  // the timer needs it on the menu and the questions too.
  body += "<label><input type='checkbox' name='largerText'";
  if (c.s19.largerText) body += " checked";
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
          "a Pomodoro finished, the cube picked up or turned, a break over - "
          "then hands back to the screen. Never longer than a second and a "
          "half; a tap skips it.</p>";
  // How a time and a date are written, here and on the glass (A39), and which
  // day a week starts on (A40). Beside the time zone because all four answer
  // the same question: what the cube's clock should look like where it lives.
  body += "<h3>Clock and calendar</h3>";
  body += timezoneField("Time zone", c.timezone);
  body += pairSelect("Clock", "clockFormat", c.s19.clockFormat,
                     "24-hour (13:05)", "12-hour (1:05 pm)");
  body += pairSelect("Dates", "dateOrder", c.s19.dateOrder,
                     "Day first (28 Dec)", "Month first (Dec 28)");
  body += pairSelect("Weeks start on", "weekStart", c.s19.weekStart, "Monday",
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
  if (c.s19.travelQuiet) body += " checked";
  body += "> Stay dark while carried</label>"
          "<p class='muted'>After a minute of movement with no session open, the "
          "glass stays off until the cube has rested a minute. A touch still "
          "wakes it.</p>";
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
  if (c.s19.insistentFinish) tail += " checked";
  tail += "> Flash every minute from the start</label>"
          "<label><input type='checkbox' name='quietHours'";
  if (c.s19.quietHoursEnabled) tail += " checked";
  tail += "> Quiet hours</label>";
  tail += timeField("Quiet from", "quietStart", c.s19.quietStartMinute);
  tail += timeField("Quiet until", "quietEnd", c.s19.quietEndMinute);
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
  tail += durationSelect("When a paused timer is set down on another side, switch",
                         "switchWait", c.switchWaitSeconds, SWITCH_VALUES,
                         SWITCH_NAMES, 4, "seconds");
  tail += "<p class='muted'>The glass counts down with <b>Keep</b> beside it.</p>";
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
    foldStart(out, "reminders", "Life support breaks", state, open);
  }
  out += "<p class='muted'>A pulse of colour with an icon and a name over a "
         "running timer. They never pause or end it, and are not recorded. "
         "Intervals count tracked work, not the wall clock.</p>"
         "<label><input type='checkbox' name='lifeSupport'";
  if (c.lifeSupportEnabled) out += " checked";
  out += "> Enable life support breaks</label><p class='muted'>Also on the cube: "
         "hold the glass, then <b>Life support</b>. Off keeps your intervals for "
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
        out += String(c.s19.screenBreakShowSeconds);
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
  if (c.s19.remindOutsideSessions) out += " checked";
  out += "> Remind me outside sessions too</label>";
  out += timeField("Working hours from", "workStart", c.s19.workdayStartMinute);
  out += timeField("Working hours until", "workEnd", c.s19.workdayEndMinute);
  out += "<p class='muted'>On the standby clock, in these hours, counting the "
         "wall clock rather than tracked work, even with the glass dark. Every "
         "day; needs the cube's clock.</p></details></div></details>";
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
  c.s19.travelQuiet = server_.hasArg("travelQuiet");
  // Retired: a session opens from Start session and nothing else. Written off
  // so firmware from before the retirement, if flashed back, agrees.
  c.turnStartsSession = false;
  // The level replaces the old keep-bright box; validate() keeps that field
  // in step with it.
  c.timerLevel = boundedArg(server_, "timerLevel", c.timerLevel, TIMER_LEVEL_DIM,
                            TIMER_LEVEL_FULL);
  c.s19.largerText = server_.hasArg("largerText");
  if (server_.hasArg("buddyCameos")) {
    c.buddyFlags &= ~BUDDY_NO_CAMEOS;
  } else {
    c.buddyFlags |= BUDDY_NO_CAMEOS;
  }
  // Kept in step for a downgrade: firmware before schema 19 reads only this.
  c.largeNames = c.s19.largerText;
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
  c.darkMode = server_.hasArg("darkMode");
  // Absent keeps the stored choice: an older page posting without these
  // fields does not reset them. ConfigStore's validation is the final word.
  c.s19.clockFormat = static_cast<uint8_t>(
      boundedArg(server_, "clockFormat", c.s19.clockFormat, CLOCK_FORMAT_24H,
                 CLOCK_FORMAT_12H));
  c.s19.dateOrder = static_cast<uint8_t>(
      boundedArg(server_, "dateOrder", c.s19.dateOrder, DATE_ORDER_DAY_MONTH,
                 DATE_ORDER_MONTH_DAY));
  c.s19.weekStart = static_cast<uint8_t>(
      boundedArg(server_, "weekStart", c.s19.weekStart, WEEK_START_MONDAY,
                 WEEK_START_SUNDAY));
  c.lifeSupportEnabled = server_.hasArg("lifeSupport");
  c.lifeSupportShowSeconds =
      boundedArg(server_, "lifeShow", c.lifeSupportShowSeconds,
                 LIFE_SHOW_MIN_SECONDS, LIFE_SHOW_MAX_SECONDS);
  c.s19.screenBreakShowSeconds = static_cast<uint16_t>(
      boundedArg(server_, "screenShow", c.s19.screenBreakShowSeconds,
                 LIFE_SHOW_MIN_SECONDS, LIFE_SHOW_MAX_SECONDS));
  // The schema-19 finish and reminder settings. A malformed time leaves the
  // stored one where it was; validateSchema19() has the last word on save.
  c.s19.insistentFinish = server_.hasArg("insistent");
  c.s19.quietHoursEnabled = server_.hasArg("quietHours");
  c.s19.quietStartMinute = parseMinuteOfDay(server_.arg("quietStart").c_str(),
                                            c.s19.quietStartMinute);
  c.s19.quietEndMinute = parseMinuteOfDay(server_.arg("quietEnd").c_str(),
                                          c.s19.quietEndMinute);
  c.s19.remindOutsideSessions = server_.hasArg("remindOutside");
  c.s19.workdayStartMinute = parseMinuteOfDay(server_.arg("workStart").c_str(),
                                              c.s19.workdayStartMinute);
  c.s19.workdayEndMinute = parseMinuteOfDay(server_.arg("workEnd").c_str(),
                                            c.s19.workdayEndMinute);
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
    reordered = order != c.s19.networkJoinOrder;
    c.s19.networkJoinOrder = order;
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

// A side's colour as the browser will paint it. Side 5 is the break base and
// carries no activity colour of its own, so a break takes mint - the recovery
// register the whole product uses for one (DESIGN.md 3).
String Connectivity::sideAccent(uint8_t side) const {
  if (side >= 1 && side <= 4) return colourHex(config_->data().activities[side - 1].colour);
  return colourHex(T_ACCENT_BREAK);
}

namespace {

// Seconds as an axis tick: hours once the step is an hour or more, minutes
// below that. The axis carries the values no bar is directly labelled with, so
// the unit has to be legible at 12 px rather than exact.
String tickLabel(uint32_t seconds) {
  if (seconds == 0) return "0";
  if (seconds >= 3600) {
    const uint32_t hours = seconds / 3600;
    const uint32_t remainder = (seconds % 3600) / 60;
    if (remainder == 0) return String(hours) + "h";
    return String(hours) + "h" + String(remainder);
  }
  return String(seconds / 60) + "m";
}

// The donut's hole is 138 units across and the figure inside it is set at 27,
// so the centre gets a SHORT form: "52 h 30 min" is eleven characters and ran
// out over the ring it was meant to sit inside. One decimal of an hour says the
// same thing about a window this long in six.
String compactLabel(uint32_t seconds) {
  if (seconds < 60) return "0 min";
  if (seconds < 3600) return String(seconds / 60) + " min";
  return String(seconds / 3600.0f, 1) + " h";
}

// The same figure in the register the rest of the site reads in.
String spanLabel(uint32_t seconds) {
  if (seconds == 0) return "0 min";
  if (seconds < 60) return "<1 min";
  const uint32_t minutes = seconds / 60;
  if (minutes < 60) return String(minutes) + " min";
  const uint32_t remainder = minutes % 60;
  String text = String(minutes / 60) + " h";
  if (remainder) text += " " + String(remainder) + " min";
  return text;
}

// A round number at or above the tallest bar, from a fixed ladder rather than
// from arithmetic on the maximum. An axis that tops out at "2h37" is an axis
// nobody reads a bar against; every rung here divides into four clean ticks.
uint32_t niceCeiling(uint32_t seconds) {
  static const uint32_t LADDER[] = {1200,  2400,  3600,  7200,   10800,  14400,
                                    21600, 28800, 43200, 57600,  86400,  144000,
                                    216000, 288000, 432000, 604800};
  for (uint32_t rung : LADDER) {
    if (seconds <= rung) return rung;
  }
  return seconds;
}

// A bar with a rounded data end and a square baseline, as one path. The radius
// collapses on a bar shorter than it is round, so a two-minute bar is a sliver
// rather than a circle.
String barPath(float x, float y, float width, float height) {
  float radius = 4.0f;
  if (radius > width / 2.0f) radius = width / 2.0f;
  if (radius > height) radius = height;
  const float bottom = y + height;
  String path = "M" + String(x, 1) + " " + String(bottom, 1);
  path += "V" + String(y + radius, 1);
  path += "Q" + String(x, 1) + " " + String(y, 1) + " " + String(x + radius, 1) + " " + String(y, 1);
  path += "H" + String(x + width - radius, 1);
  path += "Q" + String(x + width, 1) + " " + String(y, 1) + " " + String(x + width, 1) + " " +
          String(y + radius, 1);
  path += "V" + String(bottom, 1) + "Z";
  return path;
}

}  // namespace

// A series is one side under one name (D10). The current name for a side is
// drawn solid; a name the side has since been renamed from keeps the side's
// colour, drawn lighter, and is labelled as an earlier name. A series that had
// more names folded into it than the chart has room for says so.
namespace {
bool seriesIsCurrent(const SeriesKey& key, const DeviceConfig& config) {
  return key.side >= 1 && key.side <= 4 &&
         strncmp(key.name, config.activities[key.side - 1].name, sizeof(key.name)) == 0;
}
}  // namespace

String Connectivity::seriesLabel(const SeriesKey& key) const {
  String label = htmlEscape(String(key.name));
  if (!seriesIsCurrent(key, config_->data())) label += " (earlier name)";
  if (key.merged) label += " and other names";
  return label;
}

// A week on paper (A16), for a supervisor or a timesheet: the week by day and
// activity, then the eight-week chart with its numbers. Charts and tables
// only - no forms, no session cards, no exports - and in the light palette
// whatever the owner's appearance, because paper is light. The table comes
// from the daily summary's rows, so it is the same amended history as the
// summary CSV: an excluded timer is not in it, a trimmed one counts to its new
// end, a timer across midnight gives each day its own minutes, and the week
// starts on the owner's week start. week=last shows the week before.
void Connectivity::handleHistoryPrintWeek() {
  const time_t now = epochNow();
  const bool last = server_.arg("week") == "last";
  const TimeLocale locale = timeLocale();
  String body;
  body.reserve(9000);
  body += "<main class='paper'>";
  if (now <= 0) {
    body += "<div class='page-intro'><h1>Weekly report.</h1><p class='lede'>The "
            "cube's clock has not been set, so it cannot tell which week this is. "
            "Connect it to Wi-Fi, or use <b>Sync time now</b> on the Device "
            "page.</p></div><p class='actions no-print'><a class='button "
            "secondary' href='/history'>Back to history</a></p></main>";
    sendPage(200, "Weekly report", body, "paper");
    return;
  }
  // The week's seven local dates, stepped on the calendar fields so a clock
  // change inside the week does not move a day.
  struct tm local{};
  localtime_r(&now, &local);
  local.tm_hour = 12;  // Noon: no clock change lands there.
  local.tm_min = local.tm_sec = 0;
  local.tm_isdst = -1;
  local.tm_mday -= daysIntoWeek(static_cast<uint8_t>(local.tm_wday), locale.weekStart) +
                   (last ? 7 : 0);
  mktime(&local);
  struct tm days[WeekGrid::DAYS];
  for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
    days[d] = local;
    days[d].tm_mday += d;
    mktime(&days[d]);
  }
  WeekGrid* grid = new (std::nothrow) WeekGrid();
  if (grid == nullptr) {
    server_.send(503, "text/plain; charset=utf-8",
                 "The cube is short of memory for the report just now. Try again in a minute.");
    return;
  }
  grid->firstDay = civilDayNumber(days[0].tm_year + 1900, days[0].tm_mon + 1, days[0].tm_mday);
  DayRange range;
  range.first = grid->firstDay;
  range.last = grid->firstDay + WeekGrid::DAYS - 1;
  const bool read = history_->daySummaryRows(range, []() {}, [&](const DaySummaryRow& row) {
    weekGridAdd(*grid, row.day, row.side, row.name, row.workSeconds, row.pomodoros);
  });
  weekGridSort(*grid);

  auto dateText = [&](const struct tm& t, DateStyle style) {
    char text[24];
    formatDate(t.tm_year + 1900, static_cast<uint8_t>(t.tm_mon + 1),
               static_cast<uint8_t>(t.tm_mday), static_cast<uint8_t>(t.tm_wday),
               locale.dateOrder, style, text, sizeof(text));
    return String(text);
  };
  body += "<div class='page-intro'><p class='eyebrow'>Weekly report</p><h1>Week of ";
  body += dateText(days[0], DateStyle::Long);
  body += ".</h1><p class='lede'>Tracked focus from ";
  body += dateText(days[0], DateStyle::Weekday);
  body += " to ";
  body += dateText(days[WeekGrid::DAYS - 1], DateStyle::Weekday);
  body += ". Breaks, pauses and movement are not counted. Removed timers are "
          "left out, and edited ones count only the times they kept.</p></div>";
  body += "<p class='actions no-print'><button type='button' onclick='print()'>Print"
          "</button><a class='button secondary' href='/history?print=week";
  body += last ? "'>This week" : "&amp;week=last'>Last week";
  body += "</a><a class='button secondary' href='/history'>Back to history</a></p>";

  body += "<section class='chart-card paper-table'><h2>Day by day</h2>";
  if (!read) {
    body += "<p class='error' role='alert'>The cube was short of memory for the "
            "table. Reload to try again.</p>";
  } else if (grid->seriesCount == 0) {
    body += "<p class='chart-empty'>No tracked work this week.</p>";
  } else {
    body += "<div class='chart-table' style='overflow-x:auto'><table><thead><tr><th>Day</th>";
    for (uint8_t i = 0; i < grid->seriesCount; ++i) {
      body += "<th>";
      body += seriesLabel(grid->series[i]);
      body += "</th>";
    }
    body += "<th>Total</th><th>Pomodoros</th></tr></thead><tbody>";
    uint32_t columnTotals[WeekGrid::MAX_SERIES] = {};
    uint32_t weekTotal = 0, weekPomodoros = 0;
    for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
      uint32_t dayTotal = 0;
      body += "<tr><td>";
      body += dateText(days[d], DateStyle::Weekday);
      body += "</td>";
      for (uint8_t i = 0; i < grid->seriesCount; ++i) {
        const uint32_t seconds = grid->seconds[d][i];
        dayTotal += seconds;
        columnTotals[i] += seconds;
        body += "<td>";
        body += seconds / 60;
        body += " min</td>";
      }
      weekTotal += dayTotal;
      weekPomodoros += grid->pomodoros[d];
      body += "<td><b>";
      body += dayTotal / 60;
      body += " min</b></td><td>";
      body += grid->pomodoros[d];
      body += "</td></tr>";
    }
    body += "</tbody><tfoot><tr><th>Week</th>";
    for (uint8_t i = 0; i < grid->seriesCount; ++i) {
      body += "<th>";
      body += columnTotals[i] / 60;
      body += " min</th>";
    }
    body += "<th>";
    body += weekTotal / 60;
    body += " min</th><th>";
    body += weekPomodoros;
    body += "</th></tr></tfoot></table></div>";
    if (grid->unplacedSeconds) {
      body += "<p class='muted'>";
      body += grid->unplacedSeconds / 60;
      body += " min under further names have no column of their own. The daily "
              "summary export lists every one.</p>";
    }
  }
  body += "</section>";
  delete grid;

  // The eight weeks around it, as the history page draws them, with the
  // numbers shown rather than folded: a printout cannot open a disclosure.
  const HistoryStore::FocusBuckets buckets = history_->focusBuckets(now, false, locale);
  if (buckets.valid) {
    body += "<section class='chart-card'><h2>The last eight weeks</h2>";
    body += focusBarChart(buckets, false);
    // Every name the chart draws, with its colour and its eight-week minutes,
    // earlier names lighter as on the history page.
    body += "<ul class='chart-legend'>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<li><i aria-hidden='true' style='--side-accent:";
      body += sideAccent(buckets.series[i].side);
      if (!seriesIsCurrent(buckets.series[i], config_->data())) body += ";opacity:.5";
      body += "'></i><span>";
      body += seriesLabel(buckets.series[i]);
      body += "</span><b>";
      body += buckets.windowSeriesSeconds[i] / 60;
      body += " min</b></li>";
    }
    body += "</ul>";
    body += "<div class='chart-table' style='overflow-x:auto'><table><thead><tr><th>Week of</th>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<th>";
      body += seriesLabel(buckets.series[i]);
      body += "</th>";
    }
    body += "<th>Breaks</th></tr></thead><tbody>";
    for (uint8_t b = 0; b < buckets.count; ++b) {
      body += "<tr><td>";
      body += buckets.labels[b];
      body += "</td>";
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        body += "<td>";
        body += buckets.seriesSeconds[b][i] / 60;
        body += " min</td>";
      }
      body += "<td>";
      body += buckets.breakSeconds[b] / 60;
      body += " min</td></tr>";
    }
    body += "</tbody></table></div></section>";
  }
  body += "</main>";
  sendPage(200, "Weekly report", body, "paper");
}

// Tracked work per side and name, per calendar week or month.
//
// Grouped columns, in side order, one group per bucket. Server-rendered SVG
// because the site may load no script from anywhere (DESIGN.md 18) and the
// device is the only thing that can read the file being described - which also
// makes the chart free of the one failure a client-side chart has, where the
// page arrives and the data does not.
String Connectivity::focusBarChart(const HistoryStore::FocusBuckets& buckets,
                                   bool monthly) const {
  uint32_t tallest = 0;
  for (uint8_t b = 0; b < buckets.count; ++b) {
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      if (buckets.seriesSeconds[b][i] > tallest) tallest = buckets.seriesSeconds[b][i];
    }
  }
  if (tallest == 0) {
    return "<p class='chart-empty'>No tracked work in this window yet. Rest a "
           "numbered side on the desk and the first bar appears here.</p>";
  }

  const uint32_t ceiling = niceCeiling(tallest);
  // The plot box. A fixed viewBox scaled by CSS rather than a measured width:
  // the page has no script to measure with, and letting the browser scale the
  // whole drawing keeps the type and the marks in proportion at every width.
  const float VIEW_W = 720.0f, VIEW_H = 288.0f;
  const float PAD_L = 48.0f, PAD_R = 8.0f, PAD_T = 16.0f, PAD_B = 36.0f;
  const float plotW = VIEW_W - PAD_L - PAD_R;
  const float plotH = VIEW_H - PAD_T - PAD_B;
  const float baseline = PAD_T + plotH;
  const float bandW = plotW / buckets.count;

  String svg;
  svg.reserve(3400);
  svg = "<svg class='chart-svg' viewBox='0 0 720 288' role='img' aria-label='Tracked "
        "work per activity, by ";
  svg += monthly ? "month" : "week";
  svg += ". The figures are in the table below the chart.'>";

  // Gridlines first, so every mark is drawn over them. Hairline, one step off
  // the ground, and solid - a gridline is scaffolding, not data.
  for (uint8_t t = 0; t <= 4; ++t) {
    const float y = baseline - (plotH * t) / 4.0f;
    const uint32_t value = (ceiling / 4) * t;
    svg += "<line x1='" + String(PAD_L, 1) + "' y1='" + String(y, 1) + "' x2='" +
           String(VIEW_W - PAD_R, 1) + "' y2='" + String(y, 1) +
           "' stroke='#2b322d' stroke-width='1'/>";
    svg += "<text x='" + String(PAD_L - 10.0f, 1) + "' y='" + String(y + 4.0f, 1) +
           "' text-anchor='end' font-size='12' font-weight='700' fill='#aeb6af'>" +
           tickLabel(value) + "</text>";
  }

  for (uint8_t b = 0; b < buckets.count; ++b) {
    // Four bars, 2 px apart. The gap is what separates them: the accents are
    // owner-configurable and two sides can legitimately be set to neighbouring
    // colours, so touching fills would merge into one bar. A stroke around each
    // would add ink that is not data - the gap does the same work with none.
    const float GAP = 2.0f;
    const uint8_t bars = buckets.seriesCount ? buckets.seriesCount : 1;
    float barW = (bandW - 20.0f - (bars - 1) * GAP) / bars;
    if (barW > 24.0f) barW = 24.0f;  // Never fill the slot; the leftover is air.
    if (barW < 3.0f) barW = 3.0f;
    const float groupW = barW * bars + GAP * (bars - 1);
    const float x0 = PAD_L + bandW * b + (bandW - groupW) / 2.0f;

    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      const uint32_t value = buckets.seriesSeconds[b][i];
      if (value == 0) continue;  // No mark for no data.
      const SeriesKey& key = buckets.series[i];
      const float height = (plotH * value) / static_cast<float>(ceiling);
      const float x = x0 + i * (barW + GAP);
      svg += "<path d='" + barPath(x, baseline - height, barW, height) + "' fill='" +
             sideAccent(key.side) + "'";
      // An earlier name keeps its side's colour, lighter, so the side reads as
      // one family and the rename as a change within it. The tooltip and the
      // table below name it; the lightness is never the only cue.
      if (!seriesIsCurrent(key, config_->data())) svg += " fill-opacity='0.5'";
      svg += ">";
      // The hover layer, and it costs nothing: a native SVG tooltip needs no
      // script, no library and no CDN, which is the only kind this site can
      // have. It is also the only place a single bar's exact figure is named -
      // 32 printed values would bury the shape the chart exists to show.
      svg += "<title>" + seriesLabel(key) + " · " + String(buckets.labels[b]) + " · " +
             spanLabel(value) + "</title></path>";
    }

    svg += "<text x='" + String(PAD_L + bandW * b + bandW / 2.0f, 1) + "' y='" +
           String(baseline + 22.0f, 1) +
           "' text-anchor='middle' font-size='12' font-weight='700' fill='#aeb6af'>" +
           String(buckets.labels[b]) + "</text>";
  }
  return "<div class='chart-scroll'>" + svg + "</svg></div>";
}

// Where the tracked time went, as a share of the whole.
//
// A donut rather than a flat pie: the hole is where the total goes, and a ring
// carrying a figure is the mark this product already makes on the glass and on
// the live panel. Five segments is inside what a part-to-whole reads at a
// glance; past that it would owe the reader a bar chart instead.
String Connectivity::focusDonutChart(const HistoryStore::FocusBuckets& buckets) const {
  uint32_t total = buckets.windowBreakSeconds;
  for (uint8_t i = 0; i < buckets.seriesCount; ++i) total += buckets.windowSeriesSeconds[i];
  if (total == 0) {
    return "<p class='chart-empty'>Nothing tracked in this window yet, so there is "
           "no split to show.</p>";
  }

  const float RADIUS = 84.0f, WIDTH = 30.0f;
  const float circumference = 2.0f * 3.14159265f * RADIUS;
  // 3 units of arc between segments, in the card's own ground. Same rule as the
  // bars: the separation is a gap, never a stroke.
  const float GAP = 3.0f;

  String svg;
  svg.reserve(2600);
  svg = "<svg class='chart-svg' viewBox='0 0 240 240' role='img' aria-label='Share of "
        "tracked time by side, with breaks counted together. The figures are in the "
        "list beside the chart.'>";
  // A break is mint, and an owner may give a side mint, or a colour close to
  // it - side 1 shipped mint until schema 16. The hatch is what tells the
  // break apart whatever the sides are, and it keeps working in greyscale, on
  // paper, and for a reader who cannot separate the two hues at all.
  svg += "<defs><pattern id='breakhatch' width='7' height='7' patternUnits='userSpaceOnUse' "
         "patternTransform='rotate(45)'><rect width='7' height='7' fill='" +
         colourHex(T_ACCENT_BREAK) + "'/><line x1='0' y1='0' x2='0' y2='7' stroke='#141916' "
         "stroke-width='2.6'/></pattern></defs>";
  // -90 so the first segment starts at twelve o'clock, where a reader starts.
  svg += "<g transform='rotate(-90 120 120)' fill='none' stroke-width='" + String(WIDTH, 0) + "'>";

  float offset = 0.0f;
  const uint8_t breakSlot = buckets.seriesCount;
  for (uint8_t i = 0; i <= breakSlot; ++i) {
    const bool isBreak = i == breakSlot;
    const uint32_t value = isBreak ? buckets.windowBreakSeconds : buckets.windowSeriesSeconds[i];
    if (value == 0) continue;
    const float share = static_cast<float>(value) / static_cast<float>(total);
    float length = share * circumference - GAP;
    // A segment thinner than the gap would render as nothing at all, which
    // reads as "this side did not run" rather than "this side barely ran".
    if (length < 1.5f) length = 1.5f;
    svg += "<circle cx='120' cy='120' r='" + String(RADIUS, 0) + "' stroke='" +
           (isBreak ? String("url(#breakhatch)") : sideAccent(buckets.series[i].side)) + "'";
    if (!isBreak && !seriesIsCurrent(buckets.series[i], config_->data())) {
      svg += " stroke-opacity='0.5'";
    }
    svg += " stroke-dasharray='" + String(length, 2) + " " +
           String(circumference - length, 2) + "' stroke-dashoffset='" +
           String(-offset, 2) + "'><title>" +
           (isBreak ? String("Breaks") : seriesLabel(buckets.series[i])) +
           " · " + spanLabel(value) + " · " +
           String(static_cast<uint32_t>(share * 100.0f + 0.5f)) + "%</title></circle>";
    offset += share * circumference;
  }
  svg += "</g>";
  // The hole carries the total, which is the one figure the segments cannot
  // show: a share of an unstated whole is not a quantity.
  svg += "<text x='120' y='114' text-anchor='middle' font-size='27' font-weight='800' "
         "letter-spacing='-1' fill='#ffffff'>" + compactLabel(total) + "</text>";
  svg += "<text x='120' y='136' text-anchor='middle' font-size='11' font-weight='800' "
         "letter-spacing='1.4' fill='#aeb6af'>TRACKED</text>";
  svg += "</svg>";

  // The legend, which is the dependable half of the identity. Every segment is
  // named, with its figure and its share, so nothing on this chart is carried
  // by colour alone.
  String legend = "<ul class='chart-legend'>";
  for (uint8_t i = 0; i <= breakSlot; ++i) {
    const bool isBreak = i == breakSlot;
    const uint32_t value = isBreak ? buckets.windowBreakSeconds : buckets.windowSeriesSeconds[i];
    if (value == 0) continue;
    const uint32_t percent = static_cast<uint32_t>(
        (static_cast<float>(value) / static_cast<float>(total)) * 100.0f + 0.5f);
    legend += "<li><i aria-hidden='true'";
    if (isBreak) {
      legend += " style='background:repeating-linear-gradient(45deg," +
                colourHex(T_ACCENT_BREAK) + " 0 4px,#141916 4px 6px)'";
    } else {
      legend += " style='--side-accent:" + sideAccent(buckets.series[i].side);
      if (!seriesIsCurrent(buckets.series[i], config_->data())) legend += ";opacity:.5";
      legend += "'";
    }
    legend += "></i><span>" +
              (isBreak ? String("Breaks") : seriesLabel(buckets.series[i])) +
              "</span><b>" + spanLabel(value) + " · " + String(percent) + "%</b></li>";
  }
  return "<div class='donut-wrap'>" + svg + legend + "</ul></div>";
}

void Connectivity::handleHistory() {
  if (!authenticated()) return requireLogin();
  if (server_.arg("print") == "week") return handleHistoryPrintWeek();
  const String del = server_.arg("del");
  // Week or month as a link rather than a control: the choice survives a
  // reload, it can be bookmarked, and the page needs no script to change what
  // it is showing.
  const bool monthly = server_.arg("span") == "month";
  const time_t now = timeValid() ? time(nullptr) : 0;
  String body = "<main><div class='page-intro'>"
                "<h1>Focus history.</h1><p class='lede'>Every session, by day and by activity, with exports.</p></div>";
  String notice = historyNotice(del);
  if (notice.length() == 0) {
    notice = importNotice(server_.arg("imp"),
                          server_.arg("n").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(server_.arg("n").toInt()),
                          server_.arg("bad").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(
                                    server_.arg("bad").toInt()),
                          server_.arg("orph").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(
                                    server_.arg("orph").toInt()));
  }
  // role=alert rather than a bare paragraph: the outcome arrives on a fresh
  // page load, so a screen reader that is not told about it never reads it.
  if (notice.length()) {
    body += "<p class='error' role='alert'>";
    body += notice;
    body += "</p>";
  }
  // An amendment's outcome (B11), said on the page it was made from. Success
  // is a status rather than an alert, in the register of the delete above.
  if (server_.hasArg("amend")) {
    bool ok = false;
    const String said = amendNotice(server_.arg("amend"), server_.arg("at"), ok);
    if (said.length()) {
      body += ok ? "<p class='cal-live ready' role='status'>" : "<p class='error' role='alert'>";
      body += said;
      body += "</p>";
    }
  }
  const long reopen = server_.arg("s").toInt();
  const uint32_t openSession = reopen > 0 ? static_cast<uint32_t>(reopen) : 0;
  if (del == "done") {
    body += "<p class='cal-live ready' role='status'>Every stored session has been "
            "deleted from the cube.</p>";
  }
  // After the outcome of whatever the owner just did, which is the one thing on
  // this page more urgent than how full the store is.
  const String banner = storageBanner();
  body += banner;
  // Which of the folded errands below arrive open: the one just attempted, so
  // its outcome and its form stay together, and export whenever the banner is
  // asking for one.
  const String summaryRefused = server_.arg("summary");
  const bool exportOpen = banner.length() > 0 || summaryRefused.length() > 0;
  const bool importOpen = server_.hasArg("imp");
  const bool deleteOpen = del.length() > 0 && del != "done";

  const HistoryStore::FocusBuckets buckets = history_->focusBuckets(now, monthly, timeLocale());

  body += "<section class='chart-card'><div class='chart-head'><div>"
          "<p class='eyebrow'>Where the hours went</p><h2>Focus by activity</h2>"
          "<p class='chart-sub'>Tracked work only — pauses, movement and idle time "
          "never reach a side. Each name a side has carried is its own bar, in side "
          "order, so a renamed side keeps its old hours under its old name. Bars run "
          "within each ";
  body += monthly ? "month" : "week";
  body += ".</p></div><div class='seg'><a href='/history?span=week'";
  if (!monthly) body += " aria-current='true'";
  body += ">Weekly</a><a href='/history?span=month'";
  if (monthly) body += " aria-current='true'";
  body += ">Monthly</a></div></div>";

  if (!buckets.valid) {
    // A clock that has never synchronised is reported as unset, never as a
    // history with no work in it.
    body += "<p class='chart-empty'>The cube's clock has not been set, so it cannot "
            "sort your work into weeks yet. Connect it to Wi-Fi, or use <b>Sync time "
            "now</b> on the Device page.</p>";
  } else {
    body += focusBarChart(buckets, monthly);
    // The legend names every side whether or not it drew a bar this window: a
    // side missing from the legend reads as a side that does not exist, rather
    // than as one that recorded nothing.
    //
    // Each side under its current name first, recorded or not, then any
    // earlier name a side carried in this window (D10).
    body += "<ul class='chart-legend'>";
    for (uint8_t side = 1; side <= 4; ++side) {
      uint32_t seconds = 0;
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        if (buckets.series[i].side == side &&
            seriesIsCurrent(buckets.series[i], config_->data())) {
          seconds = buckets.windowSeriesSeconds[i];
        }
      }
      body += "<li><i aria-hidden='true' style='--side-accent:" + sideAccent(side) +
              "'></i><span>" + htmlEscape(config_->data().activities[side - 1].name) +
              "</span><b>" + String(seconds / 60) + " min</b></li>";
    }
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      if (seriesIsCurrent(buckets.series[i], config_->data())) continue;
      body += "<li><i aria-hidden='true' style='--side-accent:" +
              sideAccent(buckets.series[i].side) + ";opacity:.5'></i><span>" +
              seriesLabel(buckets.series[i]) + "</span><b>" +
              String(buckets.windowSeriesSeconds[i] / 60) + " min</b></li>";
    }
    body += "</ul>";
    if (buckets.unplacedSeconds) {
      body += "<p class='muted'>" + String(buckets.unplacedSeconds / 60) +
              " min of work under further names are not drawn: this window "
              "holds more names than the chart has room for. The daily summary "
              "export lists every one.</p>";
    }

    // Every figure the chart draws, as numbers. The accents are owner-set, so
    // two sides can be given colours no reader can separate, and the per-bar
    // tooltips are invisible to a keyboard and to a printout. This is the
    // channel that always works.
    body += "<details class='chart-table'><summary>Show the numbers</summary>"
            "<div style='overflow-x:auto'><table><thead><tr><th>";
    body += monthly ? "Month" : "Week of";
    body += "</th>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<th>" + seriesLabel(buckets.series[i]) + "</th>";
    }
    body += "<th>Breaks</th></tr></thead><tbody>";
    for (uint8_t b = 0; b < buckets.count; ++b) {
      body += "<tr><td>" + String(buckets.labels[b]) + "</td>";
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        body += "<td>" + String(buckets.seriesSeconds[b][i] / 60) + " min</td>";
      }
      body += "<td>" + String(buckets.breakSeconds[b] / 60) + " min</td></tr>";
    }
    body += "</tbody></table></div></details></section>";

    body += "<section class='chart-card'><div class='chart-head'><div>"
            "<p class='eyebrow'>The balance</p><h2>Work and recovery</h2>"
            "<p class='chart-sub'>The same ";
    body += monthly ? "six months" : "eight weeks";
    body += ", as a share of everything the cube timed. Every break counts as a "
            "break, including the one a Pomodoro offers when it finishes.</p></div></div>";
    body += focusDonutChart(buckets);
    body += "</section>";
  }

  // The shelf, after the charts: the same record read over the cube's whole
  // life rather than a window of it. Needs no clock - a total is a total.
  {
    const HistoryStore::FocusSummary marks =
        history_->focusSummary(now, timeLocale().weekStart);
    body += marksShelfHtml(marks, server_.arg("marks") == "open");
  }

  // A16: the week on paper, for a supervisor or a timesheet.
  if (buckets.valid) {
    body += "<p class='actions'><a class='button secondary' href='/history?print=week'>"
            "This week, ready to print</a></p>";
  }
  // Each piece appended on its own: the session list is the largest fragment
  // on the page, and a chain of operator+ around it would hold it twice and
  // empty the lot on a failed reallocation.
  // "View history" led here from the dashboard, so the page owes the reader
  // the fact that it is also a window rather than the whole file - said
  // before the list now, so it is read before twenty sessions rather than
  // after them. The rings are today's targets laid over every day, as the
  // glass lays them; the history does not record what a target was.
  body += "<h2>Recent sessions</h2>";
  body += "<p class='muted'>The twenty most recent sessions, newest first, with "
          "each day's work against your daily targets as they are set now. Show "
          "a day's sessions to edit or remove a timer you forgot to stop, or to "
          "add a note. Export below for the full record the cube is holding.</p>";
  {
    HistoryStore::SessionDays days;
    days.now = now;
    for (uint8_t i = 0; i < 4; ++i) {
      const ActivityConfig& activity = config_->data().activities[i];
      days.targetMinutes[i] = activity.dailyTargetMinutes;
      days.names[i] = activity.name;
      if (dailyTargetCounted(activity.enabled, config_->data().dailyTargetOffMask,
                             i + 1)) {
        days.countedMask |= static_cast<uint8_t>(1U << i);
      }
    }
    body += history_->sessionsHtml(0, 20, false, timeLocale(), true, openSession,
                                   &days);
  }
  // Export, import and delete are each folded away. They are the page's
  // rarest errands and were its longest stretch: four headings and three
  // forms under the sessions, more reading than the record above them. Each
  // opens on its own when the owner has just used it, or when the storage
  // banner is asking them to.
  body += "<h2>Your data</h2><details class='fold' id='export'";
  if (exportOpen) body += " open";
  body += "><summary>Export your history</summary><div class='fold-body'>"
          "<p class='muted'>Nothing here expires by date, but the cube's storage is finite: once it fills, the oldest sessions are deleted to make room for new ones, and this page says so well before that starts. An export is the only copy that neither expires nor outgrows the cube.</p>"
          "<p class='actions'><a class='button' href='/export.csv'>Export CSV</a><a class='button' href='/export.json'>Export JSON</a></p>"
          // Item 4. The two files built for an invoice rather than for a
          // backup, said as such: neither is a copy of the whole history, so
          // neither counts as an export for the delete form below.
          "<h3>For invoices and timesheets</h3><p class='muted'><b>Work only</b> has one row per stretch of work and nothing else, so the <code>duration_hours</code> column sums to the hours worked. <b>Daily summary</b> has one row per day and activity, keyed by name and side, so a renamed side keeps its clients apart. Both give exact minutes and hours to four places, the time zone of each row, and open cleanly in Excel. Neither is a backup: use the CSV or JSON above for that.</p>"
          "<p class='actions'><a class='button' href='/export-work.csv'>Work only</a></p>";
  // A12: the daily summary for an invoice period. A GET form, so the period is
  // in the address and a bookmark fetches next month's file the same way.
  if (summaryRefused == "baddates") {
    body += "<p class='error' role='alert'>Those dates did not make a range. Use "
            "real dates, with the first no later than the last.</p>";
  } else if (summaryRefused == "noclock") {
    body += "<p class='error' role='alert'>The cube does not know today's date yet, "
            "so it cannot tell which month this is. Choose all history or dates of "
            "your own.</p>";
  }
  body += "<form method='get' action='/export-summary.csv'>"
          "<label>Daily summary for<select name='range'>"
          "<option value='all'>All history</option>"
          "<option value='this-month'>This month</option>"
          "<option value='last-month'>Last month</option>"
          "<option value='custom'>These dates</option></select></label>"
          "<label>From<input type='date' name='from'></label>"
          "<label>To<input type='date' name='to'></label>"
          "<p class='muted'>From and To are read only with <b>These dates</b>; leave "
          "either empty to run from the first record or to today. Both days are "
          "included.</p><button>Daily summary</button></form>";
  body += "</div></details><details class='fold'";
  if (importOpen) body += " open";
  body += "><summary>Move your history to a new cube</summary><div class='fold-body'>";
  if (history_->isEmpty()) {
    body += "<p class='muted'>Upload a <b>JSON</b> export to restore it here. "
            "Every record carries a checksum, so the cube verifies each one and "
            "refuses any that were altered on the way — which also means the CSV "
            "cannot be imported, as it has no checksum to check.</p>"
            "<form method='post' action='/import' enctype='multipart/form-data'>"
            // accept is a hint to the file picker, not a check. The cube
            // decides what it will take from the contents, not the extension.
            "<label>History file<input type='file' name='history' accept='.json,application/json' required></label>"
            "<button>Import history</button></form>";
  } else {
    // Said before it can be attempted rather than after: the button would
    // otherwise be a control whose only outcome is a refusal.
    body += "<p class='muted'>An import has to be the oldest history on the cube, "
            "so it can only go onto an empty one. This cube already holds "
            "sessions — export them first if you want to keep them, then use "
            "<b>Delete history</b> below, and the import form will appear here.</p>";
  }
  body += "</div></details><details class='fold'" + String(deleteOpen ? " open" : "") +
          "><summary>Delete history</summary><div class='fold-body'>"
          "<form method='post' action='/history/delete'>";
  // What is about to be lost, in the one place it can still be prevented.
  // "Export first if you want to keep it" said the same thing to an owner who
  // exported an hour ago and to one who never has; this says which they are.
  {
    const ExportMark mark = history_->exportMark();
    const bool everExported = mark.positional || mark.legacyThrough > 0;
    const uint32_t unexported = everExported ? history_->recordsAfterMark(mark) : 0;
    // When the export was TAKEN, which is what "taken" says. The old mark
    // could only offer the newest record's start (D12).
    const String taken = mark.positional && mark.takenAt > 0
                             ? stampText(static_cast<time_t>(mark.takenAt))
                             : String("on a date the cube did not record");
    if (history_->isEmpty()) {
      body += "<p class='muted'>There is nothing stored to delete.</p>";
    } else if (!everExported) {
      body += "<p class='error'>This cube has not been exported. Deleting now "
              "loses every session on it permanently — take an export above "
              "first.</p>";
    } else if (unexported == 0) {
      body += "<p class='muted'>Everything on this cube was included in your "
              "last export, taken " +
              taken +
              ". Deleting now frees the space without losing anything you do "
              "not already have in a file.</p>";
    } else {
      body += "<p class='error'>" + String(unexported) +
              (unexported == 1 ? " record has" : " records have") +
              " been added since your last export, taken " +
              taken +
              ". Deleting now loses them permanently. Export again above "
              "first.</p>";
    }
  }
  body +=
          "<p class='muted'>This permanently removes every stored session from the cube, including every sealed segment.</p>"
          // required and pattern stop the wrong word at the browser rather than
          // spending a round trip to say nothing happened.
          "<label>Type DELETE to confirm<input name='confirm' autocomplete='off' autocapitalize='off' spellcheck='false' required pattern='DELETE' title='Type DELETE in capitals'></label>"
          "<button class='danger'>Delete all history</button></form></div></details></main>";
  sendPage(200, "History", body);
}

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

  return "<section class='cube-card'><p class='eyebrow'>The cube</p>"
         "<h2>Six faces. Rest one on the desk.</h2>"
         "<p style='margin:0;color:#aeb6af;font-size:.86rem;max-width:62ch'>"
         "Hold the cube with the glass facing you and the interface upright: "
         "that pose fixes every number below, and the printed inserts follow "
         "it. Whichever numbered face is on the desk is the one being timed."
         "</p><div class='cube-wrap'>" + svg + list + "</div></section>";
}

String Connectivity::handedOverText() const {
  const DeviceConfig& c = config_->data();
  String out = "On another side, it ";
  if (c.switchWaitSeconds == SWITCH_WAIT_NEVER) {
    out += "asks: Start switches, End saves the old timer.";
    return out;
  }
  out += "switches after ";
  out += String(offerWaitMs(c.switchWaitSeconds, c.provisionalSeconds) / 1000UL);
  out += "s. Keep holds the old timer.";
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
  // Asked the way drawPill() asks it, rather than inferred from darkMode, which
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

  // The same timer dimmed (DESIGN.md 10a): renderDimTimer()'s band from
  // T_DIM_RING_INNER to T_RING_OUTER, the name kept at 58, the whole minutes
  // at 88 - 18:42 left reads 19, as dimFaceMinutes() rounds a countdown up -
  // and the unit at 134. No hints and no view dots: a touch only wakes it.
  {
    const float dimR = (T_DIM_RING_INNER + T_RING_OUTER) / 2.0f;
    const float dimC = 2.0f * 3.14159265f * dimR;
    const float dimLit = dimC * 0.62f;
    String dim = disc;
    dim += ink;
    dim += "'/><circle cx='120' cy='120' r='";
    dim += String(dimR, 1);
    dim += "' fill='none' stroke='";
    dim += trackInk;
    dim += "' stroke-width='";
    dim += String(T_RING_OUTER - T_DIM_RING_INNER);
    dim += "'/><circle cx='120' cy='120' r='";
    dim += String(dimR, 1);
    dim += "' fill='none' stroke='";
    dim += accent;
    dim += "' stroke-width='";
    dim += String(T_RING_OUTER - T_DIM_RING_INNER);
    dim += "' stroke-dasharray='";
    dim += String(dimLit, 0);
    dim += " ";
    dim += String(dimC - dimLit, 0);
    dim += "' transform='rotate(-90 120 120)'/>";
    dim += sEyebrow(name, 58, accent);
    dim += sText(String(dimFaceMinutes(18UL * 60UL + 42UL, true)), 88, S_HERO,
                 34, onInk, "800", "-1.5");
    dim += sMeta("min left", 134, mutedInk);
    out += helpScreen(
        "Dimmed",
        "When the timer dims, it rests: whole minutes, a thin ring, "
        "no hints. A touch only wakes it, so it never pauses by accident.",
        dim);
  }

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
        config_->data().s19.largerText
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
  const FaceShape pip = faceShapeFor(FaceMood::Working);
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
  face += sViewDots(1, false, calmIsInk ? onInk : calmText, trackCalm, !calmIsInk);
  out += helpScreen("Pip",
                    "The same timer, showing the time put in. Pip looks about, "
                    "blinks and breathes, smiles on a break, settles in on a "
                    "long timer and grows drowsy on a quiet standby. Tap Pip and it "
                    "looks at you and hops; keep tapping and it giggles - but "
                    "not too many. Tilt the cube and its eyes lean towards the "
                    "low side. Pip also steps in for a moment when "
                    "something happens, then hands back; a tap skips it, and "
                    "Settings, Appearance turns it off. On USB power Pip moves "
                    "more smoothly, and squints contentedly as the power "
                    "arrives.",
                    face);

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

  // The hand-over: the paused timer's own ring and digits, the countdown at
  // 134 - 12 px under the digits - and the two pills renderTimer() draws
  // under it at 152.
  // The owner's own words, so escaped - and so is the first side's name above,
  // which went into the page raw.
  const String switchName =
      config_->data().activities[1].name[0]
          ? htmlEscape(String(config_->data().activities[1].name))
          : String("Reading");
  out += helpScreen(
      "Handed over",
      handedOverText(),
      disc + ink + "'/>" + sRing(0.34f, accent, trackInk) + sEyebrow(name, 58, accent) +
          sText("07:12", 88, S_HERO, 34, onInk, "800", "-1.5") +
          sMeta(switchName + " in 3", 134, mutedInk) +
          sPill(52, 152, 64, 32, "Keep", ink, paper, colourHex(T_MUTED_INK)) +
          sPill(124, 152, 64, 32, "Start", paper, ink, ""));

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
      "It waits, and the glass flashes three times - work done. A finished "
      "break swells once instead, so you can tell them apart across the "
      "room. The dots count towards a long break. Take the break, or add "
      "five more minutes. If the Pomodoro earned a mark, a line underneath "
      "says so; the Marks views show which.",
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
  out += helpScreen("Break selector", "Rest the cube on its base. Four presets, or your own.", breaks, "breaks");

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
          sText(menuLabel(MENU_SCREEN), 92, S_BODY, 17, calmText) +
          sMeta("Balanced 60/255", 120, calmLabel) +
          sMeta("Tap to change", 158, calmMuted) +
          sPill(88, 176, 64, 28, "Close", hairFill, hairInk, hairLine));

  // Today, the last segment: renderMenu()'s rows, the value at 120, the met
  // line at 138 and the hint at 158, and drawMenuIcon()'s mark - a thin ring
  // with its first quarter thickened and a dot at the centre - in its own
  // segment. Built with += (CLAUDE.md, operator+).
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
    today += sText(menuLabel(MENU_TODAY), 92, S_BODY, 17, calmText);
    today += sMeta("3h 10m of 5h 30m", 120, calmLabel);
    today += sMeta("2 of 3 targets met", 138, calmMuted);
    today += sMeta("Tap for each side", 158, calmMuted);
    today += sPill(88, 176, 64, 28, "Close", hairFill, hairInk, hairLine);
    out += helpScreen(
        "Today, in the menu",
        "The day ring in words: today's work on the sides with a target, "
        "against their total, and how many targets are met. Tap the middle to "
        "step through the sides one at a time, each against its own target, "
        "and back to the day. Set the targets on the Sides page.",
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
  // reason at 120 and the setup network's name at 138, and the hint at 158.
  {
    String alone = menuRimFor(MENU_WIFI_STATUS);
    alone += sText(menuLabel(MENU_WIFI_STATUS), 92, S_BODY, 17, calmText);
    alone += sMeta("Setup network only", 120, calmLabel);
    alone += sMeta(setupSsid_, 138, calmText);
    alone += sMeta("Tap to try now", 158, calmMuted);
    alone += sPill(88, 176, 64, 28, "Close", hairFill, hairInk, hairLine);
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
    String art = disc;
    art += calm;
    art += "'/><rect x='";
    art += n(T_CENTRE - T_QR_BOX / 2);
    art += "' y='";
    art += n(T_QR_TOP);
    art += "' width='";
    art += n(T_QR_BOX);
    art += "' height='";
    art += n(T_QR_BOX);
    art += "' rx='8' fill='";
    art += colourHex(T_PAPER);
    art += "'/><path fill='";
    art += colourHex(T_INK);
    art += "' d='";
    // One run of dark modules per subpath, so the figure is a few kilobytes
    // rather than a rectangle for every module.
    const int left = T_CENTRE - T_QR_BOX / 2 + T_QR_QUIET_MODULES * T_QR_MODULE_PX;
    const int top = T_QR_TOP + T_QR_QUIET_MODULES * T_QR_MODULE_PX;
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
    art += sMeta(caption, T_QR_CAPTION_Y, calmMuted);
    return art;
  };

  // Device PIN's code, for this cube's own address, so the figure scans as
  // the glass's does; pomocube.local when the cube has no address of its own
  // to give, which is the name the README sends owners to. The PIN is not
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
        "the cube on a network: offline, the tap says so instead.",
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
  frames[0].text = c.turnStartsSession
                       ? "Turn a numbered side down, or press <b>Start session</b>."
                       : "Press <b>Start session</b>, then turn a side down.";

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
  frames[3].text = "Set it back on the same side within ";
  frames[3].text += resume;
  frames[3].text += " and it carries on.";

  // 4. The hand-over, as helpScreens() draws it.
  const bool asks = c.switchWaitSeconds == SWITCH_WAIT_NEVER;
  const String wait =
      String(offerWaitMs(c.switchWaitSeconds, c.provisionalSeconds) / 1000UL);
  frames[4].art = inkDisc;
  frames[4].art += runRing(0.34f);
  frames[4].art += sEyebrow(name, 58, accent);
  frames[4].art += sText("07:12", 88, S_HERO, 34, onInk, "800", "-1.5");
  if (asks) {
    String ask = "Start ";
    ask += other;
    ask += "?";
    frames[4].art += sMeta(ask, 134, onInk);
    frames[4].art += sPill(56, 152, 64, 32, "Start", paper, ink, "");
    frames[4].art += sPill(128, 152, 56, 32, "End", colourHex(T_DANGER_FILL),
                           colourHex(T_DANGER_INK), "");
  } else {
    String count = other;
    count += " in ";
    count += wait;
    frames[4].art += sMeta(count, 134, onInk);
    frames[4].art += sPill(52, 152, 64, 32, "Keep", ink, paper, colourHex(T_MUTED_INK));
    frames[4].art += sPill(124, 152, 64, 32, "Start", paper, ink, "");
  }
  frames[4].title = "Turn to switch";
  if (asks) {
    frames[4].text = "Another side asks before it takes over. The first timer is saved.";
  } else {
    frames[4].text = "Another side takes over after ";
    frames[4].text += wait;
    frames[4].text += " s. The first timer is saved.";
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
  frames[7].art += sPill(36, 152, 80, 36, "Cancel", hairFill, hairInk, hairLine);
  frames[7].art += sPill(124, 152, 80, 36, "End", colourHex(T_DANGER_FILL),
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

// Setup's sixth step: one real session on the cube, recorded nowhere. The
// strip is the map, and the line above it says what to do next; both follow
// the stage the cube reports, so the page moves on when the glass did and
// never because a button was pressed. Every instruction is in the page from
// the start, as text, and the script only chooses which one shows: the names
// in them are the owner's, escaped once here, and never become script.
String Connectivity::practiceStep() const {
  const DeviceConfig& c = config_->data();
  const String name = htmlEscape(String(c.activities[0].name));
  const bool asks = c.switchWaitSeconds == SWITCH_WAIT_NEVER;
  const String settle = String(c.provisionalSeconds);
  const String resume = String(c.resumeWindowSeconds / 60);

  String out;
  out.reserve(12288);
  out += "<div class='page-intro'><h1>Try a session.</h1><p class='lede'>"
         "One real session, start to finish, with nothing saved. This page "
         "moves on each time the cube sees you do the step.</p></div>"
         "<p><a href='/setup?step=7'>Skip, I&rsquo;ll learn as I go</a></p>"
         "<div class='practice-now' aria-live='polite'>";
  // One line a stage, the frame the cube says the owner has reached.
  const uint8_t STAGES = PRACTICE_DONE + 1;
  String say[STAGES];
  say[0] = c.turnStartsSession ? "Turn the cube so side 1, <b>" : "Press <b>Start session</b> on the glass, then turn side 1, <b>";
  say[0] += name;
  say[0] += "</b>, face down on the desk.";
  say[1] = "Leave it still. It starts after ";
  say[1] += settle;
  say[1] += " s; lift it before then and nothing is kept.";
  say[2] = "It is counting. Now pick the cube up.";
  say[3] = "Paused while it is in your hand. Set it back on the same side within ";
  say[3] += resume;
  say[3] += " min.";
  say[4] = asks ? "Now turn it onto another numbered side, and press <b>Start</b>."
                : "Now turn it onto another numbered side, and wait for it to take over.";
  say[5] = "End this timer by hand: tap the glass, then press <b>End</b>. "
           "A Pomodoro ends by itself when its time is up.";
  say[6] = "Rest the cube on its base, side 5. That is a break.";
  say[7] = "Swipe up from the bottom edge of the glass.";
  say[8] = "Press <b>End</b>. The cube adds the session up.";
  say[9] = "<b>That was practice. Nothing was saved.</b> From now on, every session is.";
  for (uint8_t i = 0; i < STAGES; ++i) {
    out += "<p data-say='";
    out += String(i);
    out += "'";
    if (i != 0) out += " hidden";
    out += ">";
    out += say[i];
    out += "</p>";
  }
  out += "</div>";
  out += sessionStrip(0);
  // The one finish practice cannot reach: a Pomodoro takes its whole length.
  out += "<p class='practice-extra'><button type='button' class='secondary' "
         "id='practice-finish'>Show a Pomodoro finishing</button> "
         "<span class='muted'>On the glass for ten seconds, whenever it is "
         "showing the clock.</span></p>"
         "<p class='actions'><a class='button' id='practice-next' "
         "href='/setup?step=7'>Continue &rarr;</a></p>";
  // A failed poll changes nothing on the page; the device keeps the stage
  // for PRACTICE_KEEPALIVE_MS, so a phone that dropped off the setup network
  // and comes back carries on from where it was.
  out += "<script>(function(){"
         "var items=document.querySelectorAll('.strip li');"
         "var lines=document.querySelectorAll('[data-say]');"
         "function show(stage){"
         "for(var i=0;i<items.length;i++){var li=items[i];"
         "li.classList.toggle('done',i<stage);li.classList.toggle('now',i===stage);"
         "if(i===stage){li.setAttribute('aria-current','step');}else{li.removeAttribute('aria-current');}}"
         "for(var j=0;j<lines.length;j++){lines[j].hidden=Number(lines[j].dataset.say)!==stage;}}"
         "var last=0;"
         "function ask(extra){var x=new XMLHttpRequest();"
         "x.open('POST','/setup/practice');"
         "x.setRequestHeader('Content-Type','application/x-www-form-urlencoded');"
         "x.onload=function(){if(x.status!==200)return;"
         "try{var s=JSON.parse(x.responseText).stage;}catch(e){return;}"
         "if(typeof s==='number'&&s>=0&&s!==last){last=s;show(s);"
         "var now=document.querySelector('.strip .now');"
         "if(now&&now.scrollIntoView)now.scrollIntoView({block:'nearest',inline:'nearest'});}};"
         "x.send(extra||'');}"
         "ask();setInterval(function(){ask();},1500);"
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
  body += "<h2>Gestures</h2><p class='muted'>A tap acts when your finger "
          "lifts, so a hold or a swipe never presses anything on the way. A "
          "swipe that means nothing on a screen does nothing.</p>";
  body += "<div class='help-grid'>";

  body += helpGesture(
      "Tap", "Start a session",
      "The button below the time asks <b>Ready to start?</b> Confirm, and the "
      "face on the desk begins timing. A tap elsewhere on standby does nothing.",
      "Clock standby",
      gGlass() + gStandby() + gRipple(130, 181) + gHand(130, 181));

  body += helpGesture(
      "Tap", "Pause the timer",
      "The figure and ring freeze where they stopped, and only <b>Resume</b> "
      "starts them again - a knock on the desk will not. Turn the cube to "
      "another side and it asks before starting that one. Once the timer has "
      "dimmed, the first tap only brings the full face back.",
      "Any running timer",
      gGlass() + gRing(accent) + gRipple() + gHand(G_CX, G_CY));
  // The dim face's wake (DESIGN.md 10a) is said here rather than given a card:
  // it is the same tap, answered with the bright face instead of the pause.

  body += helpGesture(
      "Hold", "Open the menu",
      "About two thirds of a second, anywhere. Sleep, End session, Screen, "
      "Appearance, Life support, WiFi, battery, storage, PIN, About and "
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
      "behind the question. Cancel, or pull down from the bar at the top, "
      "to go back.",
      "Running and paused timers",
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
          ". Lift the cube and the timer pauses; put it back within " + resume +
          " to carry on. A different face switches after " + settle +
          " unless you press Keep.",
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
  body += "<h2>The screens</h2><p class='muted'>As the cube draws them, in "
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

  tail += "<h2>Worth knowing</h2><div class='faq-groups'>";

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
  tail += "The glass flashes three times and waits for you. ";
  tail += c.s19.insistentFinish
              ? "It flashes again every minute until you answer."
              : "It breathes for two minutes, then flashes once a minute until "
                "you answer.";
  if (c.s19.quietHoursEnabled) {
    const uint8_t fmt = timeLocaleOf(c.s19).clockFormat;
    char from[12];
    char until[12];
    formatClock(c.s19.quietStartMinute / 60, c.s19.quietStartMinute % 60, fmt,
                from, sizeof(from));
    formatClock(c.s19.quietEndMinute / 60, c.s19.quietEndMinute % 60, fmt,
                until, sizeof(until));
    tail += " Between ";
    tail += from;
    tail += " and ";
    tail += until;
    tail += ", your quiet hours, it flashes once and then waits dim.";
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
            "long without a pause. It works with life support breaks switched off.";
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
          "password show as you reach them. <b>Close</b>, or a hold, leaves, and "
          "a minute untouched closes the menu.";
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
  if (c.s19.travelQuiet) {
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
  tail += "<h2>Life support breaks</h2><p class='muted'>Reminders over a running "
          "timer: a pulse of colour for ";
  tail += String(c.lifeSupportShowSeconds);
  tail += " seconds, then the timer again. They never pause or end it and are not "
          "recorded. A touch clears one early. Switch them on in <a "
          "href='/config#reminders'>Settings</a>.</p>";
  tail += helpLifeSupport();
  {
    // The two settings beside the shared display time, said where an owner
    // reading about reminders will look for them.
    tail += "<p class='muted'>The screen break stands for its own ";
    tail += String(c.s19.screenBreakShowSeconds);
    tail += " seconds; 20 suits the 20-20-20 rule, looking about six metres "
            "away for twenty seconds. The three are staggered so two never "
            "arrive together.</p>";
    // In the owner's clock format (B7); the form's own fields stay 24-hour.
    const uint8_t fmt = timeLocaleOf(c.s19).clockFormat;
    char from[12];
    char until[12];
    formatClock(c.s19.workdayStartMinute / 60, c.s19.workdayStartMinute % 60,
                fmt, from, sizeof(from));
    formatClock(c.s19.workdayEndMinute / 60, c.s19.workdayEndMinute % 60, fmt,
                until, sizeof(until));
    tail += "<p class='muted'><b>Outside sessions";
    tail += onOff(c.s19.remindOutsideSessions);
    tail += ".</b> When on, the same reminders come on the standby clock between ";
    tail += from;
    tail += " and ";
    tail += until;
    tail += ", counting the wall clock instead of tracked work - even with the "
            "glass dimmed or dark, which they light for their display time. A "
            "session started meanwhile starts their count again.</p>";
  }

  // --------------------------------------------------------------- focus link
  // Nothing on the cube advertises it, so Help names it - and sends the owner
  // to the one page that sets it up rather than explaining it twice.
  tail += "<h2>Focus link</h2><p class='muted'>While a work timer runs, your "
          "computer can block distracting sites and your iPhone can turn on a "
          "Focus. <a href='/focus'>Set up the focus link</a> has a guide for each, "
          "and for a one-tap NFC tag.</p>";

  // ------------------------------------------------------------------ the app
  // Settings teaches itself through named choices, so this names them and
  // where the numbers went.
  const uint8_t helpPower = matchPowerPreset(powerSettingsOf(c));
  const uint8_t helpDesk = matchDeskPreset(deskSettingsOf(c));
  const uint8_t helpCadence = matchReminderCadenceOf(c);
  tail += "<h2>This app</h2><ul class='help-tabs'>"
          "<li><i>&#9675;</i><b>Today</b><span>the live timer, today's focus "
          "and your targets</span></li>"
          "<li><i>";
  tail += NAV_CHART;
  tail += "</i><b>History</b><span>past sessions, charts, "
          "and JSON or CSV export</span></li>"
          "<li><i>&#9635;</i><b>Sides</b><span>names, colours, durations, "
          "targets and calibration</span></li>"
          "<li><i>&#9679;</i><b>Device</b><span>Wi-Fi, sensors, power, time, "
          "the PIN, automation and factory reset</span></li>"
          "<li><i>";
  tail += NAV_GEAR;
  tail += "</i><b>Settings</b><span>appearance, screen and battery, timers, "
          "pauses and reminders</span></li>"
          "<li><i>?</i><b>Help</b><span>this page</span></li></ul>";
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
  tail += "</main>";
  sendSplitPage(200, "Help", opening, body, tail);
}

// Three registers, and the middle one is the point of the feature: history is
// no longer dropped at ninety days, so the store has an end, and the whole
// value of naming it at 80% is that the owner acts while acting is still free.
//
// The figure is the partition rather than the record file: settings and the
// repair copy share the space, and a warning that quoted only the records would
// under-report the room actually left.
// When the last export was taken. The old mark held the newest record's start,
// which the delete form quoted as the date the export was "taken" (D12); a
// mark from that firmware is still honoured, but its date is not repeated.
String Connectivity::lastExportText() const {
  const ExportMark mark = history_->exportMark();
  if (mark.positional && mark.takenAt > 0) {
    return "Last exported " + stampText(static_cast<time_t>(mark.takenAt)) + ".";
  }
  if (mark.positional || mark.legacyThrough > 0) {
    return String("Exported before, on a date the cube did not record.");
  }
  return String("Never exported from this cube.");
}

// The battery, said on the dashboard when it needs doing something about, in
// the three states the glass already has (B1, A50): low below 20%, critical at
// the cut-off, and the notice that the battery closed a session. Low is a
// tip card, calm and coral, because it arrives hours before it matters and a
// warning that shouts that early is one the owner learns to scroll past;
// critical and closed are the danger register, as on the glass. Every one
// carries its remedy, which is the rule storageBanner() follows too.
String Connectivity::batteryBanner() const {
  const BatteryReading& cell = hardware_->battery();
  String banner;
  if (live_.batteryClosedAt != 0) {
    banner += "<p class='error'>The battery closed your last session";
    if (live_.batteryClosedAt > 1) {
      banner += " at ";
      banner += clockTextAt(live_.batteryClosedAt);
    }
    banner += " and saved it, so nothing you tracked was lost. "
              "<a href='/history'>See it in History</a>. Plug the cube in to "
              "start another.</p>";
    return banner;
  }
  if (!cell.valid) return banner;
  const BatteryLevel level = batteryLevelFor(cell.millivolts, cell.percent, cell.charging);
  if (level == BatteryLevel::Critical) {
    banner += "<p class='error'>";
    banner += live_.sessionActive
                  ? "The battery is nearly flat. Within a minute the cube saves "
                    "this session and ends it. Plug it in to keep going."
                  : "The battery is nearly flat, so the cube will not start a "
                    "session. Plug it in to start one.";
    banner += "</p>";
    return banner;
  }
  if (level != BatteryLevel::Low) return banner;
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(cell.minutesRemaining, false, remaining, sizeof(remaining));
  banner += "<section class='tip-card battery-tip'><div><h2>Battery is low: ";
  banner += static_cast<unsigned>(cell.percent);
  banner += '%';
  if (cell.minutesRemaining > 0) {
    banner += ", ";
    remaining[0] = static_cast<char>(tolower(remaining[0]));
    banner += remaining;
    banner += " left";
  }
  banner += "</h2><p>";
  banner += live_.sessionActive
                ? "Plug the cube in when this session ends. It keeps timing while it charges."
                : "Plug the cube in before you start a long session. It keeps timing while it charges.";
  banner += "</p></div><a class='button secondary' href='/status#battery'>Battery details</a></section>";
  return banner;
}

String Connectivity::storageBanner() const {
  String banner = storageBannerText();
  if (banner.length() == 0) return banner;
  // Every warning carries its remedy and the one fact that decides whether it
  // is urgent (item 12): when the owner last took a copy.
  banner += "<p class='actions'><span class='muted'>" + lastExportText() +
            "</span> <a class='button' href='/export.csv'>Export now</a></p>";
  return banner;
}

String Connectivity::storageBannerText() const {
  const HistoryStore::StorageUsage usage = history_->usage();
  if (!usage.valid) {
    // A store that cannot be measured is a fault, not a store with room.
    return "<p class='error'>The cube cannot read its storage, so it cannot say "
           "how much history it is holding or whether new sessions are being "
           "saved. Export what you can and restart the cube.</p>";
  }
  if (usage.dropping) {
    // A refused write, which trimming is meant to prevent - so unlike the two
    // messages below this is a fault, and it asks for the deletion rather than
    // only the backup: an export alone leaves the cube unable to record
    // tomorrow.
    return "<p class='error'>Storage is full and the cube could not free any, so " +
           String(usage.droppedRecords) +
           (usage.droppedRecords == 1 ? " session has" : " sessions have") +
           " not been saved since it started. Export your history below, then "
           "delete it from the cube to start recording again.</p>";
  }
  if (usage.trimmed) {
    // Not a threshold but something that has already happened, and it will keep
    // happening - so the message is in the present tense and stays for the life
    // of the store. It does not ask for a deletion: the cube is making its own
    // room and is recording normally.
    return "<p class='error'>Storage is full, so the cube is deleting your "
           "oldest sessions to keep recording. Recent history is safe and "
           "nothing has stopped working, but the earliest weeks are going. "
           "Export below to keep a copy that does not expire.</p>";
  }
  if (usage.nearFull) {
    return "<p class='error'>Storage is " + String(usage.percent) +
           "% full. Nothing has been lost yet, but when it fills the cube will "
           "start deleting your oldest sessions to keep recording. Export now "
           "if you want to keep them.</p>";
  }
  return "";
}

void Connectivity::handleJsonExport() {
  if (!authenticated()) return requireLogin();
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.sendHeader("Content-Disposition", "attachment; filename=pomocube-history.json");
  server_.send(200, "application/json", "");
  server_.sendContent("[");
  bool first = true;
  // Across every segment, oldest first, and CRC-checked on the way past. The
  // old loop admitted any line beginning with a brace, which would have written
  // a torn record into the one copy of this history that outlives the cube.
  //
  // Amendments travel as the lines they are, checksums and all, and between
  // the lines go the place markers that let an import put each one back at
  // the offset its amendments name (version 5).
  history_->forEachExportObject([&](const char* object, size_t length) {
    if (!first) server_.sendContent(",");
    server_.sendContent(object, length);
    first = false;
    // A browser that has gone is not read the rest of the store for nothing.
    return server_.client().connected();
  });
  server_.sendContent("]");
  // Marked after the last record is on the wire, not before, and only if the
  // browser was still there to take it (D13): a stream that failed part way
  // through has not exported anything the delete form should reassure anyone
  // about.
  if (streamDelivered()) history_->markExported(timeValid() ? time(nullptr) : 0);
}

// A record is about 235 bytes at its widest. The cap is generous enough that no
// genuine record approaches it and tight enough that a file of anything else
// cannot grow a String until the heap gives out.
static constexpr size_t IMPORT_MAX_RECORD = 1024;

void Connectivity::importResetParser() {
  importBuffer_ = "";
  importFramer_.reset();
}

void Connectivity::importFeed(const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = static_cast<char>(data[i]);
    switch (importFramer_.feed(c)) {
      case FrameStep::Skip:
        // The array's brackets, the commas and any whitespace between records.
        break;
      case FrameStep::Begin:
        importBuffer_ = c;
        break;
      case FrameStep::Inside:
        importBuffer_ += c;
        // Bounded here rather than in the framer, which holds no buffer of its
        // own. A run of bytes that never closes is the one way a hostile file
        // could grow a String until the heap gives out.
        if (importBuffer_.length() > IMPORT_MAX_RECORD) {
          ++importMalformed_;
          importResetParser();
        }
        break;
      case FrameStep::End:
        importBuffer_ += c;
        history_->importObject(importBuffer_);
        importBuffer_ = "";
        break;
    }
  }
}

void Connectivity::handleImportUpload() {
  HTTPUpload& upload = server_.upload();
  if (upload.status == UPLOAD_FILE_START) {
    // countsAsActivity is false: this is a file arriving, not someone reading a
    // page, and deferring sleep for it would be deferring it for a machine.
    importAuthorised_ = authenticated(false);
    importOpen_ = importAuthorised_ && history_->importBegin();
    importMalformed_ = 0;
    importResetParser();
    return;
  }
  if (!importOpen_) return;  // Refused: the bytes are read and dropped.
  if (upload.status == UPLOAD_FILE_WRITE) {
    importFeed(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    // Whatever landed is kept and the store is closed properly. An abandoned
    // upload leaves a shorter history, not a broken one - every record that
    // arrived was checksummed and sealed before the next was read.
    history_->importFinish();
    importOpen_ = false;
  }
}

void Connectivity::handleImportDone() {
  if (!authenticated()) return requireLogin();
  String code;
  if (!importOpen_) {
    // importBegin() refuses a store that is not empty, which is the one outcome
    // worth its own message: the owner has to be told what to do about it
    // rather than shown a count of nothing.
    code = history_->isEmpty() ? "importfailed" : "notempty";
  } else {
    const HistoryStore::ImportResult result = history_->importFinish();
    importOpen_ = false;
    if (result.full) {
      code = "importfull";
    } else if (result.accepted == 0) {
      code = "importnone";
    } else if (result.rejected || importMalformed_ || result.unmatched) {
      code = "importsome";
    } else {
      code = "importdone";
    }
    // The counts belong in the message, and the message is rebuilt on the next
    // page load - so they travel in the redirect rather than in a member that
    // would go stale behind a refresh.
    code += "&n=" + String(result.accepted);
    code += "&bad=" + String(result.rejected + importMalformed_);
    code += "&orph=";
    code += String(result.unmatched);
  }
  server_.sendHeader("Location", "/history?imp=" + code);
  server_.send(302);
}

bool Connectivity::streamDelivered() {
  return server_.client().connected();
}

// UTF-8 with a byte-order mark (D8). Without it Excel opens the file in the
// system code page and an accented client name arrives as mojibake.
void Connectivity::beginCsv(const char* filename, const String& header) {
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.sendHeader("Content-Disposition", String("attachment; filename=") + filename);
  server_.send(200, "text/csv; charset=utf-8", "");
  server_.sendContent("\xEF\xBB\xBF");
  server_.sendContent(header);
}

void Connectivity::handleCsvExport() {
  if (!authenticated()) return requireLogin();
  beginCsv("pomocube-history.csv", HistoryStore::csvHeader());
  const TimeLocale locale = timeLocale();
  history_->csvRows(false, locale, [&](const String& csv) {
    server_.sendContent(csv);
    return server_.client().connected();
  });
  // The CSV cannot be imported, but it is still a copy the owner now holds, so
  // it moves the watermark exactly as the JSON does. Refusing to count it would
  // be the cube telling someone who has their data that they do not. Only once
  // it has all arrived, though (D13).
  if (streamDelivered()) history_->markExported(timeValid() ? time(nullptr) : 0);
}

// Work rows only: no session wall time, no breaks. The one file where every
// row is billable-shaped and SUM(duration_hours) is the hours worked (D2).
void Connectivity::handleWorkCsvExport() {
  if (!authenticated()) return requireLogin();
  beginCsv("pomocube-work.csv", HistoryStore::csvHeader());
  const TimeLocale locale = timeLocale();
  history_->csvRows(true, locale, [&](const String& csv) {
    server_.sendContent(csv);
    return server_.client().connected();
  });
}

// One row per local day, side and name. Already the pivot an accountant would
// build, and keyed by name so a renamed side keeps its clients apart (D10).
// The summary holds its rows on the heap; if there is no room for them the
// owner is told so plainly, before any of the file has been sent.
//
// A12: range=this-month, last-month or custom (with from and to, YYYY-MM-DD,
// either of which may be left empty) narrows it to an invoice period, and the
// file is named after the period so a month's download does not overwrite the
// last. A range that needs a date the cube does not have, or a custom one that
// does not parse, goes back to the form with the reason rather than quietly
// exporting everything.
void Connectivity::handleSummaryCsvExport() {
  if (!authenticated()) return requireLogin();
  const String period = server_.arg("range");
  const String from = server_.arg("from");
  const String to = server_.arg("to");
  SummaryPeriod which = SummaryPeriod::All;
  if (period == "this-month") which = SummaryPeriod::ThisMonth;
  else if (period == "last-month") which = SummaryPeriod::LastMonth;
  else if (period == "custom") which = SummaryPeriod::Custom;
  int32_t year = 0, month = 0;
  const time_t now = epochNow();
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    year = local.tm_year + 1900;
    month = local.tm_mon + 1;
  }
  DayRange range;
  const char* refused = nullptr;
  if ((which == SummaryPeriod::ThisMonth || which == SummaryPeriod::LastMonth) &&
      now <= 0) {
    refused = "noclock";
  } else if (!summaryRange(which, year, month, from.c_str(), to.c_str(), range)) {
    refused = "baddates";
  }
  if (refused) {
    server_.sendHeader("Location", String("/history?summary=") + refused + "#export");
    server_.send(303);
    return;
  }
  String filename = "pomocube-daily-summary";
  if (which == SummaryPeriod::ThisMonth || which == SummaryPeriod::LastMonth) {
    if (which == SummaryPeriod::LastMonth && --month == 0) {
      month = 12;
      --year;
    }
    char label[12];
    snprintf(label, sizeof(label), "-%04d-%02d", static_cast<int>(year),
             static_cast<int>(month));
    filename += label;
  } else if (which == SummaryPeriod::Custom) {
    // Validated by summaryRange(), so only digits and hyphens reach the header.
    filename += '-';
    filename += from.length() ? from : String("start");
    filename += "-to-";
    filename += to.length() ? to : String("now");
  }
  filename += ".csv";
  const bool sent = history_->daySummaryCsv(
      timeLocale(),
      [&]() { beginCsv(filename.c_str(), HistoryStore::summaryCsvHeader()); },
      [&](const String& row) { server_.sendContent(row); }, range);
  if (!sent) {
    server_.send(503, "text/plain; charset=utf-8",
                 "The cube is short of memory for the daily summary just now. "
                 "Try again in a minute.");
  }
}

// Every outcome is named. This used to redirect to an unchanged page whether
// the word was wrong, the word was right and the erase failed, or the erase
// succeeded on an already-empty store - three very different things that all
// looked like a broken button.
void Connectivity::handleDeleteHistory() {
  if (!authenticated()) return requireLogin();
  String code;
  if (server_.arg("confirm") != "DELETE") {
    code = "mismatch";
  } else {
    code = history_->clear() ? "done" : "failed";
  }
  server_.sendHeader("Location", "/history?del=" + code);
  server_.send(303);
}

// ---------------------------------------------------------------------------
// History editing (B11)
// ---------------------------------------------------------------------------
// Four small routes rather than one with an action field: each does one thing,
// and a form that names its route is a form whose outcome can be said in one
// sentence. Every one appends an amendment and never rewrites a record, so
// every one can be undone from the row it changed.
//
// The place comes from a hidden field the page wrote, which makes it owner
// input like any other: parsed strictly here, then matched against the
// checksum of the line actually at that place before anything is written.

bool Connectivity::amendPlace(HistoryStore::Place& place) {
  const String token = server_.arg("p");
  if (token.length() == 0 || token.length() > 30) return false;
  return parseHistoryPlaceToken(token.c_str(), place.segment, place.offset, place.crc);
}

void Connectivity::amendRedirect(const char* code, const HistoryStore::Place& place,
                                 HistoryStore::AmendResult result, const char* extra) {
  const char* outcome = code;
  if (result == HistoryStore::AmendResult::NotFound) outcome = "notfound";
  else if (result == HistoryStore::AmendResult::Failed) outcome = "failed";
  String location;
  location.reserve(64);
  location += "/history?amend=";
  location += outcome;
  if (extra && result == HistoryStore::AmendResult::Done) {
    location += "&at=";
    location += extra;
  }
  const uint32_t session = place.segment ? history_->sessionIdAt(place) : 0;
  if (session) {
    location += "&s=";
    location += String(session);
    location += "#session-";
    location += String(session);
  }
  server_.sendHeader("Location", location);
  server_.send(303);
}

void Connectivity::handleHistoryExclude() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  const HistoryStore::AmendResult result = history_->exclude(place);
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "refused" : "excluded", place,
                result);
}

void Connectivity::handleHistoryRestore() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  const HistoryStore::AmendResult result = history_->restore(place);
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "refused" : "restored", place,
                result);
}

void Connectivity::handleHistoryTrim() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  // Edit sends both ends; a form from before it sent only "until". A field
  // that is absent leaves its end as recorded (hour 24 says so), but one that
  // is present has to be a time - an empty end is not "keep the end".
  uint8_t fromHour = 24, fromMinute = 0, untilHour = 24, untilMinute = 0;
  const bool hasFrom = server_.hasArg("from");
  const String fromClock = server_.arg("from");
  const String untilClock = server_.arg("until");
  if ((hasFrom && (fromClock.length() > 8 ||
                   !parseClockInput(fromClock.c_str(), fromHour, fromMinute))) ||
      untilClock.length() > 8 ||
      !parseClockInput(untilClock.c_str(), untilHour, untilMinute)) {
    // Not an amendment that failed but one that was never asked for properly;
    // the page reopens on the row with the time fields still there.
    return amendRedirect("badtime", place, HistoryStore::AmendResult::Refused);
  }
  int64_t from = 0, until = 0;
  const HistoryStore::AmendResult result =
      history_->trimTo(place, fromHour, fromMinute, untilHour, untilMinute, from, until);
  if (result == HistoryStore::AmendResult::Unchanged) {
    return amendRedirect("unchanged", place, HistoryStore::AmendResult::Done);
  }
  // The kept times as "HHMM-HHMM", for the sentence that says what was done.
  char at[12] = "";
  if (result == HistoryStore::AmendResult::Done) {
    auto minuteOfDay = [](int64_t local) {
      return static_cast<unsigned>((((local % 86400) + 86400) % 86400) / 60);
    };
    const unsigned a = minuteOfDay(from), b = minuteOfDay(until);
    snprintf(at, sizeof(at), "%02u%02u-%02u%02u", a / 60, a % 60, b / 60, b % 60);
  }
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "trimrange" : "trimmed", place,
                result, at);
}

void Connectivity::handleHistoryNote() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  String text = server_.arg("note");
  text.trim();
  // Bounded again in note(), to characters rather than bytes; this only keeps
  // a pasted essay from being carried any further than the handler.
  if (text.length() > HISTORY_NOTE_MAX_BYTES) text.remove(HISTORY_NOTE_MAX_BYTES);
  const uint32_t session = history_->sessionIdAt(place);
  if (text.length() == 0 && session && history_->noteFor(session).length() == 0) {
    // Clearing a note that is not there writes nothing, and says so.
    return amendRedirect("noteempty", place, HistoryStore::AmendResult::Done);
  }
  const HistoryStore::AmendResult result = history_->note(place, text.c_str());
  amendRedirect(result == HistoryStore::AmendResult::Refused
                    ? "refused"
                    : (text.length() ? "noted" : "unnoted"),
                place, result);
}

String Connectivity::amendNotice(const String& code, const String& at, bool& ok) const {
  ok = true;
  if (code == "excluded") {
    return "Timer removed. It counts towards no total and no export now; "
           "<b>Undo</b> on its row brings it back.";
  }
  if (code == "restored") {
    return "Timer restored. It counts exactly as it was recorded again.";
  }
  if (code == "trimmed") {
    String text = "Timer changed";
    // "HHMM-HHMM", digits only, so nothing from the address reaches the page.
    bool digits = at.length() == 9 && at[4] == '-';
    for (uint8_t i = 0; digits && i < 9; ++i) {
      if (i != 4 && (at[i] < '0' || at[i] > '9')) digits = false;
    }
    if (digits) {
      const unsigned values[4] = {
          static_cast<unsigned>(at.substring(0, 2).toInt()),
          static_cast<unsigned>(at.substring(2, 4).toInt()),
          static_cast<unsigned>(at.substring(5, 7).toInt()),
          static_cast<unsigned>(at.substring(7, 9).toInt())};
      if (values[0] < 24 && values[1] < 60 && values[2] < 24 && values[3] < 60) {
        char clock[12];
        text += " to ";
        formatClock(static_cast<uint8_t>(values[0]), static_cast<uint8_t>(values[1]),
                    timeLocale().clockFormat, clock, sizeof(clock));
        text += clock;
        text += " &ndash; ";
        formatClock(static_cast<uint8_t>(values[2]), static_cast<uint8_t>(values[3]),
                    timeLocale().clockFormat, clock, sizeof(clock));
        text += clock;
      }
    }
    text += ". The minutes cut from it count towards nothing; <b>Restore recorded "
            "times</b> under its <b>Edit</b> puts them back.";
    return text;
  }
  if (code == "unchanged") {
    return "Nothing was changed: the start and end were already as recorded.";
  }
  if (code == "noted") return "Note saved. It shows on the session and in the CSV exports.";
  if (code == "unnoted") return "Note removed from the session.";
  if (code == "noteempty") return "Nothing was saved: the note was empty.";
  ok = false;
  if (code == "badtime") {
    return "Nothing was changed. Give the start and end as times of day, such as 17:00.";
  }
  if (code == "trimrange") {
    return "Nothing was changed. A timer can only be shortened: its start and end "
           "have to fall inside the times the cube recorded, with the start first.";
  }
  if (code == "refused") {
    return "Nothing was changed. That change cannot be made to this record.";
  }
  if (code == "notfound") {
    return "Nothing was changed. That record is not where this page last saw it — "
           "the history has changed since the page was loaded. The list below is "
           "current; try again from it.";
  }
  if (code == "failed") {
    return "Nothing was changed: the cube could not write to its history. Try "
           "again, and restart the cube from its menu if it keeps failing.";
  }
  return String();
}

String Connectivity::historyNotice(const String& code) {
  if (code == "mismatch") {
    return "Nothing was deleted. The confirmation has to be the word DELETE in "
           "capitals, on its own.";
  }
  if (code == "failed") {
    return "The cube could not erase its history file. Nothing was removed. "
           "Try again, and restart the cube from its menu if it keeps failing.";
  }
  return String();
}

// Every outcome names what is now on the cube, because an import is the one
// action here whose result the owner cannot see by looking at the page it
// returns to - a restored history looks exactly like a recorded one.
String Connectivity::importNotice(const String& code, uint32_t accepted,
                                  uint32_t bad, uint32_t unmatched) {
  if (code == "notempty") {
    return "Nothing was imported. An import has to be the oldest history on the "
           "cube, so it can only go onto an empty one — export what is here if "
           "you have not already, then use Delete history below and import "
           "again.";
  }
  if (code == "importfailed") {
    return "The cube could not open its history store to import into. Nothing "
           "was changed. Restart the cube (Device, Restart) and try again.";
  }
  if (code == "importnone") {
    return bad ? "Nothing was imported: all " + String(bad) +
                     " records in that file failed their checksum. Export files "
                     "carry a checksum per record, so this usually means the "
                     "file was edited or is not a cube export."
               : String("Nothing was imported. That file contained no records "
                        "the cube recognised — it needs the JSON export, not "
                        "the CSV.");
  }
  if (code == "importfull") {
    return "The cube filled up part way through, so " + String(accepted) +
           " records were imported and the rest of the file was not. What "
           "landed is the oldest part of the history, and it is intact.";
  }
  if (code == "importsome") {
    String notice = String(accepted);
    notice += " records imported.";
    if (bad) {
      notice += " ";
      notice += String(bad);
      notice += " were refused because they failed their checksum — those are "
                "skipped rather than guessed at, so what is on the cube is only "
                "what it could verify.";
    }
    // An exclusion, trim or note that names a record the file does not hold -
    // usually one the old cube had already deleted to make room. Refused
    // rather than applied to whatever is there instead.
    if (unmatched) {
      notice += " ";
      notice += String(unmatched);
      notice += unmatched == 1 ? " edit was" : " edits were";
      notice += " left out because the record it changes is not in the file, "
                "so nothing else was changed in its place.";
    }
    return notice;
  }
  if (code == "importdone") {
    return String(accepted) +
           " records imported and every one verified. Your history is on this "
           "cube.";
  }
  return String();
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
    body += "</p><p class='muted cal-mirror'>The cube&rsquo;s screen shows the same.</p>"
            "<form method='post' action='/calibrate'>";
    if (duringSetup) body += "<input type='hidden' name='setup' value='1'>";
    body += "<input type='hidden' name='side' value='" + String(next) +
            "'><button>Capture side " + String(next) + "</button></form></div>";
    // Only the kind of face is checked here, wall against base: which numeral
    // sits where is exactly what calibration is measuring, so the page must not
    // pretend to know it in advance. The server re-checks everything anyway.
    body += "<script>(function(){const live=document.getElementById('cal-live');"
            "if(!live)return;const walls=['above','below','left','right'];"
            "const wantsWall=" + String(next <= POMO_ACTIVITY_SIDES ? "true" : "false") +
            ";const side='" + String(next) + "';"
            "function show(text,ready){live.textContent=text;live.className='cal-live '+(ready?'ready':'muted');}"
            "async function tick(){let reading=null;"
            "try{const response=await fetch('/orientation?side='+side,{cache:'no-store'});"
            "if(response.ok)reading=await response.text();}catch(error){}"
            "if(reading===null){setTimeout(tick,1500);return;}"
            "const parts=reading.split(' ');"
            // A reply that is not a reading means the session went away: leave
            // the last message standing rather than polling a login page.
            "if(parts[0]!=='steady'&&parts[0]!=='moving')return;"
            "const face=parts[1]||'--';const isWall=walls.includes(face);"
            "if(parts[0]!=='steady'){show('Set the cube down and let it settle.',false);}"
            "else if(wantsWall&&!isWall){show('The base or the glass is on the desk - turn side '+side+' face down.',false);}"
            "else if(!wantsWall&&isWall){show('A wall is on the desk - side 5 is the base, so the screen faces the ceiling.',false);}"
            "else{show('Steady - ready to capture side '+side+'.',true);}"
            "setTimeout(tick,900);}tick();})();</script>";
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
  const String panel = duringSetup ? String("/setup?step=5") : String("/sides");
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
                            duringSetup ? "/setup?step=5" : "/sides#calibration",
                            duringSetup ? "Back to orientation" : "Back to sides"));
      return;
    }
    server_.sendHeader("Location", duringSetup ? "/setup?step=6" : "/sides");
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

// Side 0 clears the prompt rather than refreshing it, which is what a finished
// sequence or a page that has moved on sends: the screen leaves calibration on
// the same pass instead of waiting out the timeout.
void Connectivity::noteCalibrationPrompt(uint8_t side) {
  calibrationSide_ = side;
  calibrationSeenAt_ = loopNow_;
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
  const DeviceConfig& c = config_->data();
  SetupPreview next;
  next.side = boundedArg(server_, "side", 1, 1, 4);
  const ActivityConfig& a = c.activities[next.side - 1];
  // The step-3 question sends only the kind: 0 counts down, 1 counts up, and
  // 2, "Some of each", shows side 1 as its own switch has it.
  const uint8_t timing = boundedArg(server_, "timing", 3, 0, 3);
  next.pomodoro = timing == 0 ? true
                  : timing == 1 ? false
                  : server_.hasArg("pomo") ? server_.arg("pomo") == "1"
                                           : a.pomodoro;
  next.workMinutes = boundedArg(server_, "work", a.workMinutes, 1, 240);
  next.colour = a.colour;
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
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "text/plain",
               String(hardware_->currentAxisStable() ? "steady " : "moving ") +
                   restingFaceText(hardware_->currentDominantAxis(), config_->baseAxis()));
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
      "<p>Your new six-digit PIN is on the cube: long-press the glass, turn to "
      "<b>Device PIN</b>. The old PIN " + htmlEscape(pin) + " no longer works.</p>"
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
          "<p>Your new six-digit PIN is on the cube: long-press the glass, turn to "
          "<b>Device PIN</b>. The old PIN ";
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
    const bool everExported = mark.positional || mark.legacyThrough > 0;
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
  json += "\"}";
  return json;
}

// The same sentence the script keeps current, rendered server-side so the strip
// is right on first paint rather than blank until the first poll lands.
String Connectivity::liveStrip() const {
  if (!live_.sessionActive) return "The cube is idle.";
  if (live_.timing) {
    const String what = live_.onBreak ? String("On a break")
                                      : String("Working on ") + htmlEscape(live_.activity);
    return what + " &#183; " + liveTimerText(live_);
  }
  if (live_.paused && live_.offer.length()) {
    return String("Timer paused, waiting on whether to start ") +
           htmlEscape(live_.offer) + ".";
  }
  if (live_.paused) return "Session running, timer paused.";
  return "Session running, no timer.";
}

// The kind line under the digits, worded exactly as renderTimer() words it. The
// cube and the browser must not disagree about what sort of timer this is.
String Connectivity::liveKindLabel() const {
  if (live_.onBreak) return "Break";
  return live_.pomodoro ? "Pomodoro" : "Open timer";
}

// A face is only worth enlarging when there are digits on it. An idle cube, or
// a session whose timer has not started, keeps the one-line strip - the panel
// would be a large empty circle asserting a timer that does not exist.
bool Connectivity::liveFaceReady() const {
  return live_.sessionActive && (live_.timing || live_.paused);
}

// The cube's timer face, rebuilt in the browser.
//
// Geometry is Theme.h read as fractions of the diameter rather than restated:
// the ring's outer radius is T_RING_OUTER of T_CENTRE and its inner radius is
// T_RING_INNER, so the annulus lands on the same fractions of the same circle
// the panel draws. The ring is a conic gradient, which starts at twelve and
// runs clockwise - the convention drawRing() spells out in trigonometry.
//
// An open-ended timer orbits the same short arc for the same reason: a filling
// ring on a timer with no target reads as one approaching full. The arc is
// T_ORBIT_PIP_DEGREES wide and its rotation is stepped once a second by the
// script below, which is the cadence the glass repaints at, so the two marks
// sit at the same angle when the cube and the browser are side by side.
String Connectivity::livePanel() const {
  const bool open = live_.targetSeconds == 0;
  // The pip's phase, from the figure rather than from trackedMs: an open timer
  // counts up, so its display seconds ARE its tracked seconds, and orbitPhase()
  // turns once a minute.
  const uint32_t sweep =
      open ? static_cast<uint32_t>(T_ORBIT_PIP_DEGREES)
           : (live_.seconds >= live_.targetSeconds
                  ? 360UL
                  : (live_.targetSeconds - live_.seconds) * 360UL /
                        live_.targetSeconds);
  const uint32_t spin = open ? (live_.seconds % 60UL) * 6UL : 0UL;
  const String lead = live_.onBreak
                          ? String("On a break.")
                          : String("Working on ") + htmlEscape(live_.activity) + ".";
  const String figure = live_.paused ? String("Paused &#183; ") + liveTimerText(live_)
                                     : liveTimerText(live_);
  // The ways out of a running timer, and out of a paused one, are the ones the
  // glass is offering at this moment - see renderTimer(). A paused timer over a
  // face the cube has been turned to offers Start and End timer rather than
  // Resume, so the offer is named here too: the panel is a second display, and
  // it may not describe a control the glass has stopped drawing.
  String hint = live_.paused
                    ? String("Tap Resume on the cube, or end the timer there.")
                    : String("Tap the cube to pause, or hold it for the menu.");
  if (live_.paused && live_.offer.length()) {
    hint = String("The cube is asking whether to start ") +
           htmlEscape(live_.offer) + ". Answer it there.";
  }

  // All three custom properties are declared on the panel, not on the face they
  // drive. They inherit, and the script updates them here - an inline style on
  // the face itself would outrank what it inherits and freeze the ring at the
  // angle the page was served with.
  String panel = "<section class='live-panel' id='live-panel' style='--live-accent:" +
                 colourHex(live_.colour) + ";--live-sweep:" + String(sweep) +
                 ";--live-spin:" + String(spin) +
                 "' aria-label='What the cube is doing now'>"
                 "<div class='live-say' id='live-say' role='status' aria-live='polite'>"
                 "<p class='eyebrow'>Live on the cube</p>"
                 "<p class='live-lead' id='live-lead'>" + lead + "</p>"
                 "<p class='live-figure' id='live-figure'>" + figure + "</p>"
                 "<p class='live-hint' id='live-hint'>" + hint + "</p>";
  // The glass's "Battery low" line beneath the timer, said here too, with the
  // figures the glass leaves to its menu. Always present, hidden while the
  // cell is fine, so the script can show it without a swap.
  {
    const BatteryReading& cell = hardware_->battery();
    const BatteryLevel level =
        cell.valid ? batteryLevelFor(cell.millivolts, cell.percent, cell.charging)
                   : BatteryLevel::Fine;
    char chip[BATTERY_WEB_TEXT_SIZE];
    batteryChipText(level, cell.percent, cell.minutesRemaining, chip, sizeof(chip));
    panel += "<p class='live-battery";
    if (level == BatteryLevel::Critical) panel += " critical";
    panel += "' id='live-battery'";
    if (level == BatteryLevel::Fine) panel += " hidden";
    panel += "><span class='battery-glyph' aria-hidden='true'><i style='width:";
    panel += static_cast<unsigned>(cell.percent > 100 ? 100 : cell.percent);
    panel += "%'></i></span><span id='live-battery-text'>";
    panel += htmlEscape(String(chip));
    panel += "</span></p>";
  }
  panel += "</div>";
  // aria-hidden because every word on it is already in .live-say, and a face
  // that announced itself would read the activity name and the figure twice.
  panel += "<div class='live-face' id='live-face' aria-hidden='true'>"
           "<div class='live-face-stack'>"
           "<p class='live-name' id='live-name'>" + htmlEscape(live_.activity) + "</p>";
  const String digits = liveDigits(live_.seconds);
  panel += "<p class='live-clock" + String(digits.length() > 5 ? " long" : "") +
           "' id='live-clock'>" + digits + "</p>";
  panel += "<p class='live-kind" + String(live_.paused ? " paused" : "") +
           "' id='live-kind'>" + (live_.paused ? String("Paused") : liveKindLabel()) +
           "</p></div></div></section>";
  return panel;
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
  const String action = server_.arg("action");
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
  remoteCommand_ = command;
  remoteCommandSide_ = side;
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
// both, and the streak. Behind the read-only focus token, because it says no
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
      history_->focusSummary(epochNow(), weekStart);
  String json;
  json.reserve(1100);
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
    // Schema 20: the minutes are kept while a target is off, so a reader
    // needs this to know whether they count.
    json += ",\"dailyTargetOn\":";
    json += sideFlag(static_cast<uint8_t>(c.dailyTargetOffMask), side)
                ? "false"
                : "true";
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
  body += "<main><div class='page-intro'>"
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
  sendFlashTailPage(200, "Focus link", body, FOCUS_GUIDE_HTML);
}

void Connectivity::handleLogout() {
  // Deliberately not gated on authenticated(): signing out an already-lapsed
  // browser should clear its stale cookie, not answer with a sign-in form that
  // leaves the cookie in place.
  if (server_.hasHeader("Cookie")) {
    const int8_t slot = matchSession(server_.header("Cookie"));
    if (slot >= 0) {
      sessions_.slots[slot] = StoredSession{};
      sessions_.labels[slot][0] = '\0';
      sessionSeenAt_[slot] = 0;
      saveSessions();
    }
  }
  server_.sendHeader("Set-Cookie", "sid=; Max-Age=0; Path=/");
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  server_.sendHeader("Location", "/login");
  server_.send(303);
}

// The new PIN already retires every stored hash; clearing the table as well
// keeps NVS from holding four dead entries until they are overwritten, and
// the back-off has nothing left to protect.
void Connectivity::signOutEveryBrowser() {
  sessions_ = SessionTable{};
  saveSessions();
  for (uint32_t& seen : sessionSeenAt_) seen = 0;
  browserSignedIn_ = false;
  pinFailures_ = 0;
}

void Connectivity::regenerateSecurity() {
  config_->regenerateSecurity();
  config_->save();
  signOutEveryBrowser();

  // Only rebuild the setup AP if one is supposed to be running. Doing it
  // unconditionally raised a setup AP on a fully provisioned, station-connected
  // device, and the next updateNetworkLifecycle() pass would immediately tear
  // it down again. The radio is left alone here for a second reason: this runs
  // inside a live HTTP handler, and re-initialising the interface before the
  // response is written drops the reply the browser is waiting for.
  const bool provisioning =
      !config_->isSetupComplete() || config_->data().wifiSsid[0] == '\0';
  if (!provisioning) {
    Log.println("[network] security regenerated; setup AP not restarted "
                   "(device is provisioned)");
    return;
  }
  // Defer the restart to the next lifecycle pass, after the response is sent.
  apReady_ = false;
  lastApAttempt_ = 0;
}

void Connectivity::handleNotFound() {
  if (!authenticated()) {
    requireLogin();
  } else {
    server_.sendHeader("Location", "/");
    server_.send(302);
  }
}

void Connectivity::configureRoutes() {
  server_.on("/", HTTP_GET, [this]() { handleDashboard(); });
  server_.on("/login", HTTP_GET, [this]() { requireLogin(); });
  server_.on("/login", HTTP_POST, [this]() { handleLogin(); });
  // Common captive-portal probes. Redirecting these to a normal HTTP 200 login
  // page makes Android, iOS/macOS, and Windows open their setup assistant.
  server_.on("/generate_204", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/gen_204", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/hotspot-detect.html", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/library/test/success.html", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/connecttest.txt", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/ncsi.txt", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/redirect", HTTP_GET, [this]() { handleCaptiveProbe(); });
  server_.on("/favicon.ico", HTTP_GET, [this]() {
    server_.sendHeader("Location", "/icon.svg");
    server_.send(301);
  });
  server_.on("/icon.svg", HTTP_GET, [this]() { handleIcon(); });
  server_.on("/app.webmanifest", HTTP_GET, [this]() { handleWebManifest(); });
  server_.on("/style.css", HTTP_GET, [this]() { handleStylesheet(); });
  server_.on("/marks.svg", HTTP_GET, [this]() { handleMarkSprite(); });
  server_.on("/setup", HTTP_GET, [this]() { handleSetup(); });
  server_.on("/wifi-scan", HTTP_GET, [this]() { handleWifiScan(); });
  server_.on("/setup/network", HTTP_POST, [this]() { handleSetupNetwork(); });
  server_.on("/setup/activities", HTTP_POST, [this]() { handleSetupActivities(); });
  server_.on("/setup/preferences", HTTP_POST, [this]() { handleSetupPreferences(); });
  server_.on("/setup/complete", HTTP_POST, [this]() { handleSetupComplete(); });
  server_.on("/setup/preview", HTTP_POST, [this]() { handleSetupPreview(); });
  server_.on("/setup/practice", HTTP_POST, [this]() { handleSetupPractice(); });
  server_.on("/show", HTTP_POST, [this]() { handleShowOnCube(); });
  server_.on("/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/config", HTTP_GET, [this]() { handleConfig(); });
  server_.on("/save", HTTP_POST, [this]() { handleSaveConfig(); });
  server_.on("/sides", HTTP_GET, [this]() { handleSides(); });
  server_.on("/sides/save", HTTP_POST, [this]() { handleSaveSides(); });
  server_.on("/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
  server_.on("/history", HTTP_GET, [this]() { handleHistory(); });
  server_.on("/help", HTTP_GET, [this]() { handleHelp(); });
  server_.on("/diagnostics.txt", HTTP_GET, [this]() { handleDiagnostics(); });
  server_.on("/diagnostics/clear", HTTP_POST, [this]() { handleClearDiagnostics(); });
  server_.on("/export.json", HTTP_GET, [this]() { handleJsonExport(); });
  server_.on("/export.csv", HTTP_GET, [this]() { handleCsvExport(); });
  server_.on("/export-work.csv", HTTP_GET, [this]() { handleWorkCsvExport(); });
  server_.on("/export-summary.csv", HTTP_GET, [this]() { handleSummaryCsvExport(); });
  server_.on("/history/delete", HTTP_POST, [this]() { handleDeleteHistory(); });
  server_.on("/history/exclude", HTTP_POST, [this]() { handleHistoryExclude(); });
  server_.on("/history/restore", HTTP_POST, [this]() { handleHistoryRestore(); });
  server_.on("/history/trim", HTTP_POST, [this]() { handleHistoryTrim(); });
  server_.on("/history/note", HTTP_POST, [this]() { handleHistoryNote(); });
  // Four arguments: the completion handler and the upload handler. The upload
  // handler is called for every chunk and runs first, which is why the
  // authentication check lives there as well as here.
  server_.on(
      "/import", HTTP_POST, [this]() { handleImportDone(); },
      [this]() { handleImportUpload(); });
  server_.on("/calibrate", HTTP_POST, [this]() { handleCalibration(); });
  server_.on("/orientation", HTTP_GET, [this]() { handleOrientation(); });
  server_.on("/security/regenerate", HTTP_POST, [this]() { handleRegenerateSecurity(); });
  server_.on("/security/new-pin", HTTP_POST, [this]() { handleRegeneratePin(); });
  server_.on("/restart", HTTP_POST, [this]() { handleRestart(); });
  server_.on("/factory-reset/check", HTTP_POST, [this]() { handleFactoryResetCheck(); });
  server_.on("/factory-reset", HTTP_POST, [this]() { handleFactoryReset(); });
  server_.on("/sessions/revoke", HTTP_POST, [this]() { handleRevokeSession(); });
  server_.on("/logout", HTTP_POST, [this]() { handleLogout(); });
  server_.on("/live", HTTP_GET, [this]() { handleLive(); });
  server_.on("/focus.json", HTTP_GET, [this]() { handleFocusJson(); });
  server_.on("/summary.json", HTTP_GET, [this]() { handleSummaryJson(); });
  server_.on("/focus", HTTP_GET, [this]() { handleFocus(); });
  server_.on("/focus/browser.svg", HTTP_GET, [this]() { sendFlashSvg(FOCUS_FIG_BROWSER); });
  server_.on("/focus/ios-prompt.svg", HTTP_GET, [this]() { sendFlashSvg(FOCUS_FIG_IOS_PROMPT); });
  server_.on("/focus/ios-shortcut.svg", HTTP_GET, [this]() { sendFlashSvg(FOCUS_FIG_IOS_SHORTCUT); });
  server_.on("/focus/ios-nfc.svg", HTTP_GET, [this]() { sendFlashSvg(FOCUS_FIG_IOS_NFC); });
  server_.on("/clock", HTTP_POST, [this]() { handleClock(); });
  server_.on("/control", HTTP_POST, [this]() { handleControl(); });
  server_.on("/automation", HTTP_POST, [this]() { handleSaveAutomation(); });
  server_.on("/automation/resend", HTTP_POST, [this]() { handleResendWebhook(); });
  server_.on("/setup/network-check", HTTP_GET, [this]() { handleNetworkCheck(); });
  server_.on("/sync", HTTP_POST, [this]() {
    if (!authenticated()) return requireLogin();
    const bool requested = syncTimeNow();
    server_.sendHeader("Location",
                       requested ? "/status?sync=sent" : "/status?sync=offline");
    server_.send(303);
  });
  server_.onNotFound([this]() { handleNotFound(); });
}
