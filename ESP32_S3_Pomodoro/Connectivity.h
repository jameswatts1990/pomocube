#pragma once

#include <time.h>

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include "BoardHardware.h"
#include "ConfigStore.h"
#include "CoreLogic.h"
#include "HistoryStore.h"

// What the glass is doing right now, pushed from AppController so the dashboard
// can show it without reading LittleFS on every poll. Cheap to keep current and
// cheap to serve: no file access, no history scan.
// What a phone shortcut or script asked for through /control. Held here and
// taken by AppController on its next pass, so the web server never reaches into
// the state machine from inside a request.
// The verbs and the verdict that judges them live in CoreLogic.h, host-tested.
using RemoteCommand = RemoteVerb;

// The screens sessionStrip() draws, Start to End.
constexpr uint8_t SESSION_STRIP_STAGES = 9;

// SETUP_STEPS and SETUP_PRACTICE_STEP are in CoreLayout.h, which the glass shares.

struct LiveTimer {
  bool sessionActive = false;
  bool timing = false;     // a timer is counting at this moment
  bool paused = false;     // held by a tap, or parked by movement
  bool onBreak = false;
  bool countdown = false;  // seconds counts DOWN to a target
  bool pomodoro = false;   // a work countdown, rather than a break or open timer
  uint32_t seconds = 0;
  // What the ring is filling towards, so the dashboard can draw the ring the
  // glass is drawing rather than inferring one from the figure. Zero is an
  // open-ended timer, which orbits a pip instead - see drawOrbitPip().
  uint32_t targetSeconds = 0;
  uint16_t colour = 0;     // the activity colour, as the ring carries it
  String activity;
  // The face the glass is offering to start while the timer above is held, and
  // empty when it is not asking. Without it the dashboard tells the owner to
  // press Resume on a screen that is showing Start and End timer instead - the
  // panel is a second display, and it may not describe controls the glass has
  // stopped drawing.
  String offer;
  // What the cube is waiting on, in one word a consumer can switch on: idle,
  // starting, running, paused, asking, complete, breakOver or waiting. The flags above
  // cannot say "a Pomodoro has just finished" - the timer is no longer timing
  // and nothing is paused - and that is the one moment the owner most needs to
  // hear about away from the glass.
  const char* phase = "idle";
  // What the running timer will add to history when it closes, so the day's
  // figures under the panel count it now rather than jumping by its whole
  // length when it ends. Zero for a timer still inside its provisional window,
  // which may yet be thrown away, and once the timer has been written.
  uint32_t trackedSeconds = 0;
  uint8_t side = 0;  // 1-4 for a side's work; anything else counts on no ring
  // When the open session began, for the wall-time tiles. Zero with no session
  // or an unset clock.
  time_t sessionStart = 0;
  // Setup's practice: the beat the owner has reached, PRACTICE_DONE
  // once it is over, and -1 when the glass is not in practice.
  int8_t practiceStage = -1;
  // When the battery closed the last session (B1), while the standby face still
  // says so - until the cube goes on charge or a session starts. Zero with no
  // notice; 1 when the clock was unset at the time.
  time_t batteryClosedAt = 0;
};

// The outcome of actually trying the credentials the owner typed, rather than
// saving them and asserting three steps later that the cube "will connect".
enum class WifiTrial : uint8_t {
  Idle,        // nothing has been tried
  Running,     // association in progress
  Passed,      // the cube reached the network
  NotFound,    // the SSID never answered - wrong name, or a 5 GHz-only network
  AuthFailed,  // the network answered and refused the password
  NoHandshake, // the network answered and never finished checking it
  Failed       // no verdict inside the timeout
};

class Connectivity {
 public:
  void begin(ConfigStore& config, HistoryStore& history, BoardHardware& hardware);
  void loop(uint32_t now);
  bool wifiConnected() const { return WiFi.status() == WL_CONNECTED; }
  // The Wi-Fi mark's lit arcs, 0 offline and 1 to 3 online: wifiSignalBars()
  // in CoreLogic.h, sampled every few seconds in loop().
  uint8_t signalBars() const { return signalBars_; }
  bool timeValid() const;
  // The clock as the stores should see it: zero until NTP has answered, so a
  // reading taken before the first sync can never be mistaken for 1970.
  time_t epochNow() const { return timeValid() ? time(nullptr) : 0; }
  bool syncTimeNow();
  // The owner's clock format and date order (A39) and week start (A40).
  TimeLocale timeLocale() const;
  ClockText clockNow() const;
  ClockText clockAt(time_t when) const;
  String timeText() const;
  String clockTextAt(time_t when) const;
  String dateText() const;
  String dateTextAt(time_t when, DateStyle style) const;
  // A past moment, dated in full - see the note at the definition.
  String stampText(time_t when) const;
  String stationIp() const;
  String setupSsid() const { return setupSsid_; }
  // The cube's name on a network: pomocube, as in http://pomocube.local/. The
  // same on every cube, by the owner's choice - see the note in begin().
  String hostname() const { return hostname_; }
  // The station MAC, AA:BB:CC:DD:EE:FF, read from efuse so it is right before
  // the station interface exists - which is when a campus registration form
  // asks for it.
  String macAddress() const { return macText_; }
  // Why the station last lost or failed to reach a network.
  DisconnectCause disconnectCause() const {
    return ::disconnectCause(lastDisconnectReason_);
  }
  // Who last set the clock. A browser may correct a clock only browsers have
  // set; see browserClockVerdict().
  ClockSource clockSource() const { return clockSource_; }
  // Told every loop pass by AppController, which owns the motion reading. A
  // cube carried and set down during back-off looks for a network at once.
  void noteMotion(bool moving, bool travelling, uint32_t now);
  String setupPassword() const;
  bool accessPointReady() const { return apReady_; }
  // apReady_ records that configuration succeeded; WiFi.AP.started() reads
  // ESP_NETIF_STARTED_BIT, which the core maintains in the system event task.
  // Only the pair together mean the soft-AP is actually up.
  bool accessPointLive() const { return apReady_ && WiFi.AP.started(); }
  // A phone or laptop has associated with the setup network. Onboarding reads
  // this to confirm the join happened - not to move itself along. Association
  // is not arrival: the captive window may still be closed, and a phone that
  // fumbles the passphrase gets its next attempt from the same screen.
  bool setupClientJoined() const {
    return accessPointLive() && WiFi.softAPgetStationNum() > 0;
  }
  // A browser has actually reached the sign-in step - the PIN prompt has been
  // served to it, or a session is already open. This, and not association, is
  // what retires the password from the glass, so the two surfaces change over
  // together: the browser asks for the PIN on the same beat the cube starts
  // showing it.
  bool browserReachedPin() const { return pinPromptServed_ || browserSignedIn_; }
  // Someone has entered the PIN in a browser, so the glass can stop repeating
  // the address and the PIN and say where setup continues instead.
  bool browserSignedIn() const { return browserSignedIn_; }
  void regenerateSecurity();
  void setDeviceState(const String& state) { deviceState_ = state; }
  // Also where a phase change is noticed and handed to the webhook.
  void setLiveTimer(const LiveTimer& live);
  // side is the side a Start names, and 0 for the other verbs.
  RemoteCommand takeRemoteCommand(uint8_t& side) {
    const RemoteCommand command = remoteCommand_;
    side = remoteCommandSide_;
    remoteCommand_ = RemoteCommand::None;
    remoteCommandSide_ = 0;
    return command;
  }
  // A restart asked for from the Device page. Due a moment after the request
  // so the page saying so reaches the browser before the radio goes; the
  // controller closes the timer properly and then restarts (it is the only
  // one that can close it).
  bool restartDue(uint32_t now) const {
    return restartRequested_ && now - restartRequestedAt_ >= 750UL;
  }
  // A factory reset confirmed twice from the Device page, due on the same
  // delay as a restart and for the same reason. The controller calls
  // performFactoryReset() and then restarts; it does not close the session
  // first, because the reset is refused while one is open.
  bool factoryResetDue(uint32_t now) const {
    return factoryResetRequested_ && now - factoryResetRequestedAt_ >= 750UL;
  }
  // Stops serving, takes the radio down so the driver writes nothing back,
  // then erases every NVS namespace, formats the file system and drops the
  // kept log. The firmware's own partitions are not touched. Restart after.
  void performFactoryReset();
  // What the glass could do with a remote verb, as of AppController's last
  // pass. /control answers 409 from this rather than queueing a command the
  // glass would then ignore - see remoteVerdict().
  void setRemoteGlass(const RemoteGlass& glass) { remoteGlass_ = glass; }
  // Offline mode: the owner has switched the radio off from the cube's menu.
  bool radioOff() const { return radioOff_; }
  // Something a browser can reach the web server on: the home network, or
  // the setup network the cube raises without it. What a new image has to
  // show before it keeps itself (UpdateGuard), because either is a way to
  // send it the next update.
  bool reachable() const { return wifiConnected() || accessPointLive(); }
  // The home network has been gone for longer than the recovery window, and
  // the radio is off between fifteen-minute retries. See RECOVERY_WINDOW_MS.
  bool networkBackingOff() const { return backoff_; }
  // Start a fresh recovery window now: setup network up, station retried.
  void retryNetworkNow();
  // The setup network on its own, asked for with three taps on WiFi status:
  // the station stops trying the saved networks, so the radio stays on the
  // setup network's channel where a phone can find it. Lasts the recovery
  // window (renewed while a phone is joined), ends early on a network joined
  // from its pages or a tap on WiFi status, and then the saved networks are
  // tried again as usual. Refused - returns false - while a network typed in
  // the browser is being tried, which owns the radio until it has a verdict.
  bool forceSetupNetwork(uint32_t now);
  bool setupNetworkOnly() const { return setupOnly_; }
  // The setup network is up because the last whole attempt heard "not found"
  // from every saved network: the cube has been carried somewhere none of them
  // reaches. Not said for a refusal or a silence, which do not mean that.
  // The saved network the station is on now, by slot.
  bool joinedNetwork(uint8_t slot) const {
    return wifiConnected() && attemptNetwork_ == slot;
  }
  bool noKnownNetworkHere() const {
    return noKnownNetwork_ && !wifiConnected() && accessPointLive();
  }
  WifiTrial wifiTrial() const { return trial_; }
  bool mdnsActive() const { return mdnsStarted_; }
  // What the open calibration panel is asking for, in the sketch loop's clock
  // domain. The panel polls /orientation about once a second, and that poll is
  // what keeps this alive: close the tab and the prompt lapses on its own, so
  // the screen never asks for a side nobody is waiting on.
  CalibrationPrompt calibrationPrompt(uint32_t now) const;
  // The side a setup page is previewing, while the browser is still on the
  // step that sent it and for at most SETUP_PREVIEW_MS after the last change;
  // side 0 otherwise. Only before setup has finished.
  SetupPreview setupPreview(uint32_t now) const;
  void clearSetupPreview() { preview_ = SetupPreview{}; }
  // The setup step the browser last opened, 1 to SETUP_STEPS, or 0 before it
  // has opened one. The glass names it once a browser is signed in.
  uint8_t setupStep() const { return setupStep_; }
  // A reminder switched on in the habits step, to pulse once on the glass: its index,
  // handed over once, or LIFE_SUPPORT_NONE.
  uint8_t takeSetupReminder() {
    const uint8_t asked = setupReminder_;
    setupReminder_ = LIFE_SUPPORT_NONE;
    return asked;
  }
  // Whether setup's practice step is open and asking, kept alive by its poll
  // like the calibration prompt; see PRACTICE_KEEPALIVE_MS. Leaving the step,
  // in either direction, or finishing setup ends it at once.
  bool practiceLive(uint32_t now) const;
  // What a screen shown from the browser would cover, as AppController last
  // described it; see previewVerdict().
  void setPreviewGlass(const PreviewGlass& glass) { previewGlass_ = glass; }
  // A screen a help card or the practice step asked to see, handed over once.
  PreviewScreen takePreviewRequest() {
    const PreviewScreen asked = previewRequest_;
    previewRequest_ = PreviewScreen::None;
    return asked;
  }
  // millis() stamp of the last authenticated HTTP request. AppController folds
  // this into the deep-sleep idle timer, so reading the dashboard counts as
  // activity - without it the cube can drop off the network mid-page.
  uint32_t lastRequestAt() const { return lastRequestAt_; }
  // Whether the radio is listening continuously - the access point, a scan, or
  // a station not yet associated - rather than dozing between beacons. See
  // applyRadioPowerPolicy(); it is the one place that decides.
  // What external power lets the network side spend (powerProfileFor()): the
  // radio kept awake between beacons, and the dashboard's quicker poll. Handed
  // over by AppController on every pass; a change of the first reapplies the
  // radio policy at once rather than at its next scheduled look.
  void setPowerProfile(const PowerProfile& power) {
    livePollMs_ = power.livePollMs;
    externalPower_ = power.external;
    if (power.radioAwake == radioAwakeOnPower_) return;
    radioAwakeOnPower_ = power.radioAwake;
    applyRadioPowerPolicy();
  }
  bool radioListening() const {
    if (radioOff_ || backoffRadioIdle_) return false;
    return !radioPowerSaveApplied_ || radioPowerSave_ == WIFI_PS_NONE;
  }

 private:
  WebServer server_{80};
  DNSServer dns_;
  ConfigStore* config_ = nullptr;
  HistoryStore* history_ = nullptr;
  BoardHardware* hardware_ = nullptr;
  // A ring of sessions rather than one token, written oldest-first: a phone
  // and a laptop can be signed in at once, and a bookmarked dashboard tab is
  // no longer evicted by the next login from another device.
  //
  // Kept in NVS, so a restart or a battery swap no longer signs every browser
  // out - which made the bookmarked dashboard ask for the PIN after every
  // firmware update. Only a SHA-256 of each token is stored, salted with the
  // device PIN: whoever reads the flash cannot replay a cookie from it, and a
  // new PIN (regeneration, a reset to defaults) retires every stored session
  // without anything having to remember to clear them.
  static constexpr uint8_t SESSION_SLOTS = 4;
  static constexpr uint32_t SESSION_MAX_AGE_SECONDS = 2592000UL;  // 30 days.
  struct StoredSession {
    uint8_t hash[32];
    // Epoch seconds at sign-in, or 0 if the clock was not yet set. A session
    // with a known age is refused once it outlives the cookie's own Max-Age;
    // an undated one is dated when the clock arrives (sessionRedated()).
    uint32_t issued;
    uint8_t used;
    uint8_t reserved[3];
  };
  // Layout 2, the only one read: which browser each slot is, for the Device
  // page's list, and a tag of the PIN the hashes were made with. A table whose tag does not
  // match the PIN in force is dead - every hash in it was salted with another
  // PIN - so it no longer tells onboarding that a browser is signed in. That
  // is what a factory reset used to leave behind (stress test 5).
  struct SessionTable {
    uint8_t version;
    uint8_t next;
    uint8_t reserved[2];
    uint8_t pinTag[8];
    StoredSession slots[SESSION_SLOTS];
    char labels[SESSION_SLOTS][BROWSER_LABEL_SIZE];
  };

  String setupSsid_;
  String hostname_;
  String macText_;
  ClockSource clockSource_ = ClockSource::None;
  // Installs the saved zone for localtime(). configTzTime() does this when
  // NTP is asked, but a cube restarted offline never asks, and ran on UTC.
  void installTimezone();
  SessionTable sessions_{};
  void loadSessions();
  void saveSessions();
  void hashSession(const String& token, uint8_t out[32]) const;
  void computePinTag(uint8_t out[8]) const;
  // The slot holding any sid= value in the request's cookie, or -1.
  int8_t matchSession(const String& cookie) const;
  // Once the clock is set: dates sessions issued without one, and re-dates
  // any the clock has since stepped behind. Checked once a second.
  void dateSessions();
  uint32_t sessionsDatedAt_ = 0;
  // Since boot only, in the sketch loop's clock: written on each match, which
  // is too often for flash. 0 means not seen since the restart.
  uint32_t sessionSeenAt_[SESSION_SLOTS] = {0};
  // Failed PINs, for the back-off (pinBackoffMs()). RAM only: a restart needs
  // the cube in hand, and whoever has that can read the PIN off the menu.
  uint16_t pinFailures_ = 0;
  uint32_t pinLastFailureAt_ = 0;
  RemoteGlass remoteGlass_{};
  bool browserSignedIn_ = false;
  // Latched by requireLogin(), which is the one funnel every unauthenticated
  // route passes through, so it records the PIN form reaching a browser rather
  // than any one page's guess at where the owner is.
  bool pinPromptServed_ = false;
  // Both are in the sketch loop's clock domain, not raw millis(). HTTP
  // handlers run inside Connectivity::loop(now), so millis() read from a
  // handler is strictly AHEAD of the now that AppController::updatePower is
  // handed on the same pass - and elapsedMs() would then underflow to ~4.29e9
  // and report the device idle on the very pass that served a request.
  uint32_t loopNow_ = 0;
  uint32_t lastRequestAt_ = 0;
  String deviceState_ = "boot";
  LiveTimer live_;
  WifiTrial trial_ = WifiTrial::Idle;
  uint32_t trialStartedAt_ = 0;
  // Written from the Wi-Fi event task, read from the sketch loop. Only ever a
  // store of a byte and a flag - the handler must stay trivial, because the
  // user event queue is bounded and its producer blocks.
  volatile uint8_t trialDisconnectReason_ = 0;
  volatile bool trialDisconnected_ = false;
  // The same reason, kept for the Device page and the menu rather than
  // consumed by a trial. Zero once a network is joined.
  volatile uint8_t lastDisconnectReason_ = 0;
  // A trial of a network changed from the Device page, rather than at setup:
  // the old network stays saved until the new one has actually been joined.
  // slot is the network's, 1..NETWORK_SLOTS. Others saved in the same form
  // wait in queuedTrials_, in slot order, until the one before has its verdict.
  struct NetworkCandidate {
    uint8_t slot = 0;
    char ssid[33] = "";
    char password[65] = "";
  };
  NetworkCandidate changeTrial_;
  // When the scheduled change trial starts, in the loop's clock; 0 for none.
  uint32_t changeTrialStartAt_ = 0;
  NetworkCandidate queuedTrials_[NETWORK_SLOTS - 1];
  uint8_t queuedCount_ = 0;
  void beginChangeTrial(const NetworkCandidate& candidate);
  // The last change's outcome, for the Device page.
  NetworkCandidate lastChange_;
  WifiTrial lastChangeResult_ = WifiTrial::Idle;
  // The address the station was given when a trial passed: the setup-saved
  // page can name it, since the browser is about to lose the cube.
  String trialIp_;
  // Long enough for a slow router and the core's own first-connect retry, short
  // enough that someone holding a phone does not conclude it has hung.
  static constexpr uint32_t WIFI_TRIAL_TIMEOUT_MS = 20000;
  uint32_t lastWifiAttempt_ = 0;
  uint32_t lastApAttempt_ = 0;
  uint32_t stationTransitionAt_ = 0;
  bool apReady_ = false;
  volatile uint32_t probeRequests_ = 0;
  uint32_t reportedProbeRequests_ = 0;
  uint32_t lastProbeReport_ = 0;
  bool wifiEventsRegistered_ = false;
  // What was last written to the radio, so the policy can be evaluated every
  // second without calling into the driver on every one of them. The applied
  // flag is load-bearing rather than tidy: the driver's own default is
  // WIFI_PS_MIN_MODEM, so a cache that started out claiming WIFI_PS_NONE would
  // match on the first evaluation, write nothing, and leave the setup access
  // point dozing - which is the one case this whole policy exists to prevent.
  wifi_ps_type_t radioPowerSave_ = WIFI_PS_NONE;
  bool radioPowerSaveApplied_ = false;
  bool radioAwakeOnPower_ = false;
  bool externalPower_ = false;
  uint32_t livePollMs_ = LIVE_POLL_MS;
  uint32_t lastRadioPolicyAt_ = 0;
  uint32_t lastSignalAt_ = 0;
  uint8_t signalBars_ = 0;
  // Import upload state, carried across the chunks of one request. The framing
  // itself lives in CoreLogic.h so the host tests can drive it directly - a
  // record split across a chunk boundary inside a quoted activity name is not
  // something to find out about on hardware.
  String importBuffer_;
  JsonObjectFramer importFramer_;
  bool importAuthorised_ = false;
  bool importOpen_ = false;
  // Framing failures - a run of bytes that never closed into a record. Kept
  // apart from the store's own count of records that failed their CRC, because
  // the two mean different things to whoever is reading the outcome.
  uint32_t importMalformed_ = 0;
  // A settings restore (D3) arriving in chunks. Held whole, because the
  // reader needs all of it, and bounded by SETTINGS_BACKUP_MAX_BYTES: a file
  // past that is dropped as it arrives rather than grown until the heap goes.
  String restoreBuffer_;
  bool restoreAuthorised_ = false;
  bool restoreTooLarge_ = false;
  bool mdnsStarted_ = false;
  bool ntpStarted_ = false;
  // The station attempt under way: when it began, the saved networks in the
  // order it tries them (networkJoinOrder()), and the stage it has reached.
  // Each network has a stage of its own - see stationStageOver().
  uint32_t attemptStartedAt_ = 0;
  uint8_t joinOrder_[NETWORK_SLOTS] = {1, 0, 0, 0};
  uint8_t joinCount_ = 1;
  uint8_t stageIndex_ = 0;
  uint32_t stageStartedAt_ = 0;
  // The slot being tried, 1..NETWORK_SLOTS.
  uint8_t attemptNetwork_ = 1;
  // Set from the event task: the network being tried refused or was not found,
  // and, of those, not found alone.
  volatile bool attemptRefused_ = false;
  volatile bool stageNotFound_ = false;
  // Stages of this attempt that ended on "not found", and whether the last
  // whole attempt was nothing but - the glass's "No known network here".
  uint8_t stagesNotFound_ = 0;
  bool noKnownNetwork_ = false;
  // The slot last written to lastJoinedNetwork this connection, so a joined
  // cube writes it once rather than on every pass.
  bool joinNoted_ = false;
  // The setup network alone (forceSetupNetwork()), and, in an ordinary
  // recovery window, the saved networks held back while a phone is joined to
  // the setup network: every attempt sends the one radio off to scan other
  // channels and then to the router's, and the setup network goes with it.
  bool setupOnly_ = false;
  bool homeRetriesPaused_ = false;
  void updateSetupOnly(uint32_t now);
  void holdStation();
  // The station was let go on purpose to hold it still: its "left" verdict is
  // not news, and the reason the owner needs - why the saved network failed -
  // stays on the Device page and the glass.
  volatile bool quietLeave_ = false;
  void beginStationAttempt(uint32_t now);
  void loadJoinOrder();
  void startStage(uint32_t now);
  void endStage();
  void stepStationAttempt(uint32_t now);
  void noteJoined();
  // Back-off's settled retry: movement seen since the last attempt.
  bool carriedSinceAttempt_ = false;
  bool settled_ = true;
  bool travelling_ = false;
  bool radioOff_ = false;
  // Recovery bookkeeping, all in the sketch loop's millis() domain.
  bool recoveryStarted_ = false;
  uint32_t recoveryWindowAt_ = 0;
  bool backoff_ = false;
  bool backoffRadioIdle_ = false;
  uint32_t backoffAttemptAt_ = 0;
  void enterBackoffIdle();
  RemoteCommand remoteCommand_ = RemoteCommand::None;
  uint8_t remoteCommandSide_ = 0;
  bool restartRequested_ = false;
  uint32_t restartRequestedAt_ = 0;
  // The factory reset's second confirmation. The first step issues a token
  // that only the browser which asked can spend, once, within the window -
  // so the final press cannot be reached by a bare POST, a second tab, or a
  // page left open since yesterday.
  bool factoryResetRequested_ = false;
  uint32_t factoryResetRequestedAt_ = 0;
  char resetToken_[17] = "";
  uint32_t resetTokenAt_ = 0;
  int8_t resetTokenSlot_ = -1;
  static constexpr uint32_t RESET_TOKEN_MS = 5UL * 60UL * 1000UL;
  // The updater (ConnectivityUpdate.cpp). The Device page issues a token
  // that only the browser it was drawn for can spend, as the factory reset's
  // last step does; the upload carries it and the PIN in headers, because the
  // upload handler runs - and would start writing - before any form field
  // after the file has been read.
  char updateToken_[17] = "";
  uint32_t updateTokenAt_ = 0;
  int8_t updateTokenSlot_ = -1;
  static constexpr uint32_t UPDATE_TOKEN_MS = 30UL * 60UL * 1000UL;
  bool updateOpen_ = false;
  bool updateBegun_ = false;
  uint8_t updateHead_[UPDATE_HEAD_BYTES] = {};
  uint8_t updateHeadLen_ = 0;
  uint32_t updateDeclared_ = 0;
  uint8_t updateSlot_ = 0xFF;
  // The answer the upload ends with, as a short code the page's script reads
  // (updateMessage()). Points at a literal.
  const char* updateCode_ = nullptr;
  // The webhook's delivery bookkeeping, all on the sketch loop. delivered_ is
  // the last phase a post of which was answered 2xx; attempted_ the last one
  // tried, at attemptAt_, with its HTTP result (negative: no answer). Both
  // start empty, so the first phase after boot is always sent. See
  // webhookPostDue() in CoreLogic.h.
  char webhookDelivered_[12] = "";
  char webhookAttempted_[12] = "";
  uint32_t webhookAttemptAt_ = 0;
  int webhookLastStatus_ = 0;
  bool webhookAwaiting_ = false;
  void updateWebhook(uint32_t now);
  uint8_t calibrationSide_ = 0;
  uint32_t calibrationSeenAt_ = 0;
  uint8_t calibrationResultSide_ = 0;
  bool calibrationResultSaved_ = false;
  uint32_t calibrationResultAt_ = 0;
  // Comfortably longer than the panel's poll interval, so a slow reply or a
  // dropped packet does not blink the screen back to the clock mid-capture.
  // Long enough, too, that a phone put down on the desk while the cube
  // captures by itself - which may poll late - does not end it. Leaving
  // setup's calibration step clears it at once (handleSetup()).
  static constexpr uint32_t CALIBRATION_PROMPT_MS = 15000;
  CalibrationHold calibrationHold_;
  bool calibrationTaken_ = false;
  void updateCalibrationHold(uint32_t now);
  // The preview stays while its step is open - the owner is still choosing,
  // and a glass that gave up after half a minute looked as though the cube had
  // forgotten the choice. This is only the ceiling for a page left open with
  // nobody at it, so the PIN is not hidden for the rest of setup; a tap on the
  // glass gives it back at once.
  static constexpr uint32_t SETUP_PREVIEW_MS = 5UL * 60UL * 1000UL;
  SetupPreview preview_;
  uint8_t setupStep_ = 0;
  uint8_t setupReminder_ = LIFE_SUPPORT_NONE;
  uint32_t previewSeenAt_ = 0;
  bool practiceAsked_ = false;
  uint32_t practiceSeenAt_ = 0;
  PreviewScreen previewRequest_ = PreviewScreen::None;
  PreviewGlass previewGlass_{};
  static constexpr uint32_t CALIBRATION_RESULT_MS = 1800;

  void configureRoutes();
  // countsAsActivity is false for the dashboard's background poll. Every other
  // authenticated request defers deep sleep, which is right for someone reading
  // a page - but a tab polling every twenty seconds would hold the cube awake
  // for as long as it stayed open, silently disabling the sleep setting.
  bool authenticated(bool countsAsActivity = true);
  // waitMs: the PIN back-off is running, and the form says for how long.
  void requireLogin(bool invalidPin = false, uint32_t waitMs = 0);
  void handleLogin();
  void handleCaptiveProbe();
  void handleSetup();
  void handleWifiScan();
  void handleSetupNetwork();
  void handleSetupActivities();
  void handleSetupPreferences();
  void handleSetupComplete();
  void handleDashboard();
  void handleStatus();
  void handleDiagnostics();
  void handleClearDiagnostics();
  void handleConfig();
  void handleSaveConfig();
  // The four activity sides and the break base, on a page of their own. They
  // were the top half of the configuration form, which put the settings an
  // owner returns to weekly under the same Save button as the ones they set
  // once - and pushed calibration below a screenful of power settings.
  void handleSides();
  void handleSaveSides();
  void handleSaveWifi();
  void handleHistory();
  void handleHistoryPrintWeek();
  void handleJsonExport();
  void handleCsvExport();
  // Item 4: the file an invoice is built from (work rows only), and the
  // per-day, per-activity summary. Neither moves the export mark - a file
  // without the breaks and sessions is not a copy of the history.
  void handleWorkCsvExport();
  void handleSummaryCsvExport();
  // Sends the CSV headers, the byte-order mark and the header row.
  void beginCsv(const char* filename, const String& header);
  // The export reached the browser in full (D13): the client is still there
  // once the last byte has been handed over.
  bool streamDelivered();
  // When the last export was taken, in words, for the banner and the delete
  // form.
  String lastExportText() const;
  void handleDeleteHistory();
  // History editing (B11). Each appends one amendment through HistoryStore -
  // the record itself is never touched - and answers with a 303 back to the
  // history page, carrying a code that says what was done and the session to
  // reopen, so the outcome and the row it changed arrive together.
  void handleHistoryExclude();
  void handleHistoryRestore();
  void handleHistoryTrim();
  void handleHistoryNote();
  // The place a form names, read from its p field. False for anything that is
  // not a well-formed token.
  bool amendPlace(HistoryStore::Place& place);
  void amendRedirect(const char* code, const HistoryStore::Place& place,
                     HistoryStore::AmendResult result, const char* extra = nullptr);
  // The help page. Every figure on it is built from the constants the firmware
  // draws with - the swipe bands from SWIPE_BAND_ROWS, the face from the FACE_*
  // geometry, the screens from the pill rectangles and text rows the render
  // functions pass - so a gesture or a layout that moves on the glass moves
  // here too, rather than leaving a drawing that quietly stops being true.
  void handleHelp();
  // The shapes the page reuses, the pointing hand above all: it appears seven
  // times, and seven copies of the same four primitives is 3 KB of heap spent
  // on a hand that has not changed between them.
  static String helpSprite();
  static String helpGesture(const char* eyebrow, const char* title,
                            const String& body, const char* when,
                            const String& art);
  // body is a String, not a const char*, because a caption may be computed -
  // the menu's counts its own entries from T_MENU_SEGMENTS so a segment added
  // or removed cannot leave the sentence behind.
  // show names a PreviewScreen /show accepts; the card then carries a Show on
  // the cube button for it.
  static String helpScreen(const char* title, const String& body,
                           const String& art, const char* show = nullptr);
  // The cube in the reference pose the numbering is defined from, carrying the
  // owner's own side names and colours - so the page that explains the sides is
  // the page that says which of theirs is which.
  String helpCube() const;
  // The seven screens, drawn at the panel's own 240 square. A member rather
  // than a free function because two of them paint the calm ground, which
  // follows the appearance setting.
  String helpScreens() const;
  // The hand-over figure's sentence, which quotes the owner's switch wait.
  String handedOverText() const;
  // The two kinds of side, drawn the way helpScreens() draws a running timer,
  // for the setup step where each side is told which it is.
  String setupTimerKinds() const;
  // A session from Start to End as the strip of screens it passes through, with
  // what moves the cube from one to the next. Drawn once and used on /help, on
  // the dashboard before the first record, and as the map of setup's practice
  // session, where current lights the stage reached (-1 lights none).
  String sessionStrip(int8_t current) const;
  // Setup's opening figure: the cube with its four sides lighting in turn,
  // each naming the owner's activity on the glass.
  String setupWelcome() const;
  // Setup's reminders: the notice shown over a running timer, then the three
  // product reminders with their switches and intervals.
  String setupReminders() const;
  String helpLifeSupport() const;
  void handleCalibration();
  void handleOrientation();
  void noteCalibrationPrompt(uint8_t side);
  void handleSetupPreview();
  void handleSetupPractice();
  void handleShowOnCube();
  String practiceStep() const;
  void handleRegenerateSecurity();
  // A new PIN alone: every browser signed out, the setup password and both
  // tokens kept, so the focus lock and phone shortcuts carry on.
  void handleRegeneratePin();
  void handleRestart();
  void handleFactoryResetCheck();
  void handleUpdateUpload();
  void handleUpdateDone();
  void handleUpdateState();
  void handleUpdateNotice();
  void handleUpdateScript();
  void issueUpdateToken();
  void appendUpdateFold(String& body);
  void updateWrite(const uint8_t* data, size_t length);
  void handleFactoryReset();
  // The Sides page's daily-target pieces; see ConnectivitySides.cpp.
  String dayTargetPanel() const;
  String restDaysPanel() const;
  String sideTargetBlock(uint8_t side, uint32_t dayTotal) const;
  void handleRevokeSession();
  void signOutEveryBrowser();
  void handleLive();
  void handleFocusJson();
  void handleSummaryJson();
  void handleFocus();
  // The focus guide's figures. Unauthenticated, like the icon: fixed drawings
  // with no owner data in them.
  void sendFlashSvg(PGM_P svg);
  void handleNetworkCheck();
  void beginWifiTrial();
  void updateWifiTrial(uint32_t now);
  void finishWifiTrial(WifiTrial result);
  static String wifiTrialNotice(WifiTrial trial);
  String wifiChangeNotice(const String& code) const;
  void handleLogout();
  void handleNotFound();
  void registerWifiEvents();
  bool startSetupAccessPoint();
  void stopSetupAccessPoint();
  void scheduleStationTransition(uint32_t delayMs = 1800);
  void updateNetworkLifecycle(uint32_t now);
  void updateMdns();
  // 1 for the first saved network, 2 for the second.
  void connectStation(uint8_t slot = 1);
  void connectStationTo(const char* ssid, const char* password);
  // The one owner of the radio's power-save register. See the definition for
  // which states refuse modem sleep and why.
  void applyRadioPowerPolicy();
  void beginWifiScan();
  String wifiScanOptions() const;
  // The shell, in two halves. Nothing assembles head + body + foot into one
  // String any more: the finished document and a full copy of the body used to
  // be live at the same instant, and on a board with no PSRAM that peak is what
  // made the two largest pages fail to render at all.
  //
  // bodyClass reaches the <body> element so a page can declare a whole-page
  // mode in its first bytes. The dashboard uses it to dim itself around a
  // running timer without a paint at full strength first.
  String pageHead(const String& title, const String& bodyClass = String());
  String pageFoot();
  // The only way a page reaches the browser. Sends the shell around the body as
  // three writes with the length declared up front, so the largest allocation a
  // response makes is whatever the body already was.
  void sendPage(int code, const String& title, const String& body,
                const String& bodyClass = String());
  // The same thing for a page built in two halves. Not an overload: the four
  // String arguments would be indistinguishable from the bodyClass form above.
  //
  // The two largest pages on the device are the two that once arrived carrying
  // their footer timestamp and nothing else, because assembling them needed one
  // contiguous block the heap could not always meet. A body built as two halves
  // never holds a block larger than half of it - and Arduino's String
  // reallocates on every concat, so the peak is what decides whether the page
  // renders at all.
  void sendSplitPage(int code, const String& title, const String& headBody,
                     const String& tailBody);
  // The same in three pieces, for a page whose opening is a figure of its own.
  void sendSplitPage(int code, const String& title, const String& first,
                     const String& second, const String& third);
  // A page whose second half is fixed and lives in flash: it streams from
  // there and never touches the heap. /focus is one.
  void sendFlashTailPage(int code, const String& title, const String& body,
                         PGM_P flashTail);
  // The stylesheet, out of the page and cached for the life of the firmware
  // version. Unauthenticated by design - see the definition.
  void handleStylesheet();
  static const char* stylesheetKey();
  // The marks' SVGs as one gzipped sprite, served as stored (MarkSprite.h), and
  // the pieces of page that show them: the shelf on History and the next marks
  // on Today. Both read the summary pass, the one the glass reads.
  void handleMarkSprite();
  static String markImage(uint8_t spriteIndex, bool next, uint16_t px);
  String markDistance(bool hours, const MarkTally& marks) const;
  String marksShelfHtml(const HistoryStore::FocusSummary& summary, bool open) const;
  String marksNextHtml(const HistoryStore::FocusSummary& summary) const;
  // Time and targets (1.7), in ConnectivityTargets.cpp. The arithmetic is
  // CoreTargets.h's; these write it out.
  void dailyTargets(uint16_t minutes[4], uint8_t& counted) const;
  // A side's name as set now, escaped for HTML; "Side N" when it has none.
  String sideName(uint8_t side) const;
  String weekRingsHtml(const uint32_t weekSeconds[4], uint8_t liveSide,
                       uint32_t liveSeconds) const;
  String weeklyTargetCell(const uint32_t sideSeconds[4]) const;
  String weekReviewHtml(const WeekReview& review, int32_t firstDay, uint16_t streak,
                        uint8_t marks, bool printed) const;
  String yearHtml(const YearScan& scan, int32_t selected) const;
  String patternsHtml(const Patterns& patterns) const;
  String daySessionsHtml(int32_t day, time_t now, uint32_t openSession) const;
  // The targets, names and rest days a grouped session list reads its day
  // headings from, as they are set now: Today and History list alike.
  HistoryStore::SessionDays sessionDays(time_t now) const;
  void handleIcon();
  void handleClock();
  void handleControl();
  // Today's Pause, Resume and End session (ROADMAP_V2.md D1): /control's
  // verbs and verdicts, signed in by the browser session.
  void handleLiveControl();
  // The verdict and the answer both share. redirect answers a form posted
  // without script with a 303 back to Today rather than with JSON.
  void answerRemoteCommand(const String& action, bool redirect);
  // The settings backup (D3): the download, and the restore's two halves.
  void handleSettingsBackup();
  void handleSettingsRestoreUpload();
  void handleSettingsRestoreDone();
  // The home-screen icons (D2), PNG from flash, cached by firmware version.
  void handleAppIcon(uint16_t size);
  // 304 for a manifest or icon whose ETag (the firmware version) the browser
  // already holds; otherwise sets the immutable caching headers and is false.
  bool versionedNotModified();
  void handleSaveAutomation();
  void handleResendWebhook();
  void postWebhook(const LiveTimer& live);
  void handleWebManifest();
  // Takes the request path rather than reading it back off the server:
  // pageHead() already has it, WebServer::uri() is not const, and passing it
  // keeps the "which tab am I on" decision in one place.
  static String navigation(const String& path);
  // Shared by first-time setup and the configuration page so the printed
  // numbering is described in exactly one place on the web side too. The
  // notice is rendered inside the panel: a rejected capture has to come back
  // to the step it failed on, not strand the owner on a bare error page.
  String calibrationPanel(bool duringSetup, const String& notice) const;
  // The reminders' fold on the settings page, appended to the page's second
  // half. A function of its own for the reason calibrationPanel() is one: it
  // is four repeats of the same group, and inlining it would bury the rest of
  // the form under it. Appended rather than returned, so the half it joins is
  // never held twice.
  //
  // The reminder colours are inlined from Theme.h through lifeSupportColour()
  // rather than mirrored as CSS custom properties, which is what the side
  // colours already do and is the reason a life-support colour cannot drift
  // between the surfaces: there is no second copy of it to drift from.
  void appendLifeSupportFold(String& out, bool open) const;
  // The two history charts, drawn as inline SVG. Server-side because the site
  // may load no script from anywhere (DESIGN.md 18) and the device is the only
  // thing that can read the file the charts describe.
  String focusBarChart(const HistoryStore::FocusBuckets& buckets, bool monthly) const;
  String focusDonutChart(const HistoryStore::FocusBuckets& buckets) const;
  // A side's colour as the browser will paint it, with the mint recovery
  // register standing in for a break - which has no side of its own.
  String sideAccent(uint8_t side) const;
  static String calibrationNotice(const String& code);
  static String setupFailurePage(const String& heading, const String& detail,
                                 const String& backHref, const String& backLabel);
  static String colourHex(uint16_t colour);
  // A reminder's lit icon as SVG for a 100-unit box, coloured from its ground
  // (see the definition). tag keeps the ids of several copies on one page
  // apart.
  static void appendLifeArt(String& out, uint8_t kind, uint16_t ground,
                            char tag);
  static String htmlEscape(const String& text);
  static String historyNotice(const String& code);
  // What an amendment did, in words, or what stopped it. ok says which, so
  // the page can set it as a status rather than an alert.
  String amendNotice(const String& code, const String& at, bool& ok) const;
  // The two halves of an import. The upload handler is called once per chunk of
  // the file and runs BEFORE the completion handler, so authentication and the
  // decision to accept the import both have to be made in it - by the time the
  // completion handler could refuse, the whole file would already be on flash.
  void handleImportUpload();
  void handleImportDone();
  // Counts travel in the query string rather than in a member, so the outcome
  // survives a refresh instead of quietly becoming a different sentence.
  static String importNotice(const String& code, uint32_t accepted,
                             uint32_t bad, uint32_t unmatched = 0);
  // Extracts whole {...} objects from the upload stream. The export is one long
  // line rather than one record per line, and a chunk boundary falls wherever
  // the browser puts it, so records are framed by counting braces rather than
  // by splitting on newlines. String-aware: an activity name containing a brace
  // must not be read as structure.
  void importFeed(const uint8_t* data, size_t length);
  void importResetParser();
  // The backup warning, or "" while the store has room. Shared by the dashboard
  // and the history page rather than written twice: they are the two pages an
  // owner lands on, and a warning that appeared on only one of them would be
  // missed by whichever half of the habit they have.
  String batteryBanner() const;
  String storageBanner() const;
  String storageBannerText() const;
  // A chart series' name, with "(earlier name)" when the side has since been
  // renamed and "and other names" when names were folded into it.
  String seriesLabel(const SeriesKey& key) const;
  static String saveNotice(const String& code);
  // Both halves of the time zone control live here so first-time setup and
  // the configuration page offer an identical picker: the labelled <select>
  // plus its custom POSIX escape hatch, and the reverse mapping back out of
  // whichever of the two fields the browser filled in.
  // suggest asks the browser for its own zone and preselects the matching
  // entry, for first-time setup only: an owner who has already chosen keeps
  // their choice.
  static String timezoneField(const String& label, const char* current,
                              bool suggest = false);
  static String timezoneFromForm(WebServer& server);
  static long boundedArg(WebServer& server, const String& name, long fallback,
                         long minimum, long maximum);
  String randomToken() const;
  String liveJson() const;
  // The open session's wall time so far, or zero without a session or a clock.
  uint32_t liveWallSeconds() const;
  String focusJson() const;
  String liveStrip() const;
  // A timer with digits on it, whether or not those digits are moving. This is
  // what decides between the full live panel and the one-line strip: an idle
  // cube, or a session with no timer, has no face to enlarge.
  bool liveFaceReady() const;
  // The cube's own timer face, rebuilt in the browser: the ink disc, the
  // activity-coloured ring, and the same MM:SS the glass is showing.
  String livePanel() const;
  String liveKindLabel() const;
  static String jsonEscape(const String& text);
  static String liveTimerText(const LiveTimer& live);
};
