#pragma once
// Host stand-in for Connectivity. The fields at the top are what a scenario
// sets; the values are the widest realistic ones, as in check_layout.py.
#include <time.h>
#include "BoardHardware.h"
#include "ConfigStore.h"
#include "CoreLogic.h"
#include "HistoryStore.h"
using RemoteCommand = RemoteVerb;
enum class WifiTrial : uint8_t { Idle, Running, Passed, NotFound, AuthFailed, NoHandshake, Failed };
struct LiveTimer { bool sessionActive = false, timing = false, paused = false, onBreak = false, countdown = false, pomodoro = false; uint32_t seconds = 0, targetSeconds = 0; uint16_t colour = 0; String activity; String offer; const char* phase = "idle"; uint32_t trackedSeconds = 0; uint8_t side = 0; time_t sessionStart = 0; int8_t practiceStage = -1; time_t batteryClosedAt = 0; };
class Connectivity {
 public:
  bool apLive = true, signedIn = false, joined = false, wifi = true, noKnown = false, backoff = false, clock12 = false, setupOnly = false;
  String ssid = "POMO-CUBE-SETUP", password = "qqqqqqqqqq", date = "WED 30 SEP";
  bool accessPointLive() const { return apLive; }
  bool browserReachedPin() const { return signedIn; }
  bool browserSignedIn() const { return signedIn; }
  CalibrationPrompt calibrationPrompt(uint32_t) const { return CalibrationPrompt{}; }
  ClockText clockNow() const { return clock12 ? clockText(12, 59, 1) : clockText(23, 59, 0); }
  String clockTextAt(time_t) const { return clock12 ? "12:59 pm" : "23:59"; }
  String dateText() const { return date; }
  String dateTextAt(time_t, DateStyle) const { return "30 Sep"; }
  DisconnectCause cause = DisconnectCause{};
  DisconnectCause disconnectCause() const { return cause; }
  time_t epochNow() const { return 1790000000; }
  uint32_t lastRequestAt() const { return 0; }
  String mac = "D8:3B:DA:4E:A0:C8";
  String macAddress() const { return mac; }
  bool networkBackingOff() const { return backoff; }
  bool noKnownNetworkHere() const { return noKnown; }
  bool setupNetworkOnly() const { return setupOnly; }
  bool forceSetupNetwork(uint32_t) { setupOnly = true; return true; }
  void noteMotion(bool, bool, uint32_t) {}
  bool radioListening() const { return true; }
  void setPowerProfile(const PowerProfile&) {}
  void retryNetworkNow() {}
  void setDeviceState(const String&) {}
  void setLiveTimer(const LiveTimer&) {}
  void setRemoteGlass(const RemoteGlass&) {}
  bool setupClientJoined() const { return joined; }
  String setupPassword() const { return password; }
  String setupSsid() const { return ssid; }
  String ip = "192.168.100.200";
  String stationIp() const { return ip; }
  RemoteCommand takeRemoteCommand(uint8_t& side) { side = 0; return RemoteCommand::None; }
  bool restartDue(uint32_t) const { return false; }
  bool factoryResetDue(uint32_t) const { return false; }
  void performFactoryReset() {}
  String timeText() const { return "23:59"; }
  bool timeValid() const { return true; }
  bool wifiConnected() const { return wifi; }
  uint8_t bars = 3;
  uint8_t signalBars() const { return wifi ? bars : 0; }
  SetupPreview preview;
  SetupPreview setupPreview(uint32_t) const { return preview; }
  void clearSetupPreview() { preview = SetupPreview{}; }
  bool practiceLive(uint32_t) const { return false; }
  uint8_t step = 0;
  uint8_t setupStep() const { return step; }
  WifiTrial trial = WifiTrial::Idle;
  WifiTrial wifiTrial() const { return trial; }
  uint8_t takeSetupReminder() { return LIFE_SUPPORT_NONE; }
  PreviewScreen takePreviewRequest() { return PreviewScreen::None; }
  void setPreviewGlass(const PreviewGlass&) {}
};
