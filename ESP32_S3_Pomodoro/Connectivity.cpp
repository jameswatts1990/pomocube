// Wi-Fi, time, sign-in and the route table. The pages and routes themselves
// are in the other Connectivity*.cpp files, one per page or route family:
// Shell, Today, Setup, Device, Sides, Settings, History, Help and Routes.

#include "Connectivity.h"
#include "ConnectivityPages.h"
#include "DiagnosticLog.h"
#include "FirmwareInfo.h"
#include "FocusGuide.h"

#include <ESPmDNS.h>
#include <Preferences.h>
#include <mbedtls/sha256.h>
#include <atomic>
#include <esp_mac.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

namespace {
constexpr time_t VALID_TIME = 1700000000;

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
// The three X-Pomo-Update headers carry the updater's token, the PIN and the
// file's size, which have to be known before the first byte of the upload is
// handled (ConnectivityUpdate.cpp).
// Origin is how a POST from another site's page is told apart from one of the
// cube's own (postOriginAllowed() in CoreNetwork.h).
const char* KEPT_HEADERS[] = {"Cookie", "If-None-Match", "Accept", "X-Pomo-Token",
                              "User-Agent", "X-Pomo-Update-Token", "X-Pomo-Update-Pin",
                              "X-Pomo-Update-Size", "Origin"};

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
  updateCalibrationHold(now);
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
  joinCount_ = networkJoinOrder(saved, c.ext.networkJoinOrder,
                                c.ext.lastJoinedNetwork, joinOrder_);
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
  if (slot == 0 || slot == c.ext.lastJoinedNetwork) return;
  c.ext.lastJoinedNetwork = slot;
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
  return config_ ? timeLocaleOf(config_->data().ext) : TimeLocale{};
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
  }
  prefs.end();
  // Anything else is discarded, never migrated: the cost of losing it is one
  // PIN entry per browser. The clean cut's new PIN (1.6) retires every table
  // written before it the same way.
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
  // The hand-over is done once the owner has reached the dashboard from home
  // Wi-Fi, which is what the code on the first standby is for. A request that
  // came in on the setup network does not count: that phone found the cube
  // through the captive page, and will not find it again that way.
  if (!config_->dashboardOpened() && config_->isSetupComplete() &&
      wifiConnected() && server_.client().localIP() == WiFi.localIP()) {
    config_->markDashboardOpened();
  }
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
  // A cube not yet set up is met here first, from the captive page, so the
  // welcome is here too rather than a setup step of its own that asked
  // nothing: the cube whose walls the owner is about to name, and how long it
  // takes. The PIN is on the glass already (AppController::renderBoot()).
  const bool setup = !config_->isSetupComplete();
  String body = "<main class='login'>";
  if (setup) {
    body += setupWelcome();
    body += "<p class='eyebrow'>Pomocube</p><h1>Let&rsquo;s set up your cube.</h1>"
            "<p class='lede'>It takes five to ten minutes. Keep the cube nearby "
            "&mdash; you&rsquo;ll turn it over near the end. Enter the six-digit "
            "PIN on its glass to begin.</p>";
  } else {
    body += "<div class='login-mark' aria-hidden='true'><span></span></div>"
            "<p class='eyebrow'>Pomocube</p><h1>Your focus, in view.</h1>"
            "<p class='lede'>Enter the six-digit PIN shown on your cube to open your private dashboard.</p>";
  }
  body += "<form method='post' action='/login'>";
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
  body += "></label>";
  if (setup) {
    body += "<button>Begin setup <span aria-hidden='true'>&rarr;</span></button></form>"
            "<p class='privacy-note'>Your focus data stays on this device.</p></main>";
  } else {
    body += "<button>Open dashboard <span aria-hidden='true'>&rarr;</span></button></form>"
            // The PIN is only ever on the cube, and someone reaching this page
            // after a regeneration has no way to know that.
            "<p class='privacy-note'>The PIN is shown on the cube itself: long-press "
            "the glass, tap <b>Device PIN</b> on the ring and read it. Your focus data stays on this device.</p></main>";
  }
  server_.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  // Captive assistants frequently suppress or retry a 401 response. This is
  // application-level PIN authentication, so a normal HTML 200 is appropriate.
  sendPage(200, setup ? "Set up your cube" : "Sign in", body);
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
  // Before any handler: a POST another site's page sent is refused whole, so
  // no route has to remember to ask. It runs after the body is read, which is
  // why the uploads keep their own checks - a session, and for an update a
  // token only a script on the cube's own page can send as a header.
  server_.addMiddleware([](WebServer& server, Middleware::Callback next) {
    if (server.method() == HTTP_POST &&
        !postOriginAllowed(server.header("Origin").c_str(), server.hostHeader().c_str())) {
      server.send(403, "text/plain",
                  "This form came from another website, so the cube refused it. "
                  "Open the cube's own page and try again.");
      return true;
    }
    return next();
  });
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
  server_.on("/icon-180.png", HTTP_GET, [this]() { handleAppIcon(180); });
  server_.on("/icon-192.png", HTTP_GET, [this]() { handleAppIcon(192); });
  server_.on("/icon-512.png", HTTP_GET, [this]() { handleAppIcon(512); });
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
  server_.on("/settings-backup.json", HTTP_GET, [this]() { handleSettingsBackup(); });
  // As /import: the upload handler runs first, chunk by chunk.
  server_.on(
      "/settings/restore", HTTP_POST, [this]() { handleSettingsRestoreDone(); },
      [this]() { handleSettingsRestoreUpload(); });
  // As /import: the upload handler runs first, chunk by chunk, and writes
  // the idle slot as the file arrives.
  server_.on(
      "/update", HTTP_POST, [this]() { handleUpdateDone(); },
      [this]() { handleUpdateUpload(); });
  server_.on("/update/state", HTTP_GET, [this]() { handleUpdateState(); });
  server_.on("/update/notice", HTTP_POST, [this]() { handleUpdateNotice(); });
  server_.on("/update.js", HTTP_GET, [this]() { handleUpdateScript(); });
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
  server_.on("/live/control", HTTP_POST, [this]() { handleLiveControl(); });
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
