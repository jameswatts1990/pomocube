#pragma once

// Wi-Fi and access: which network an attempt is on, recovery, the setup
// network's name, the signal bars, the focus endpoint, remote control, the
// PIN, browser sessions and the webhook.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "CoreSides.h"
#include "CoreSettings.h"

// ---------------------------------------------------------------------------
// Focus-signal endpoint (/focus.json)
// ---------------------------------------------------------------------------
// The one fact a browser add-on or a phone shortcut needs to lock itself down:
// is the cube in a state that should keep the owner off distractions right now?
// True only while a work timer is actually running - a paused timer is the
// owner deliberately stepping away, and a break is time the product hands back,
// so neither should hold a blocklist closed. Kept here, with a host test, so the
// cube and every consumer of the endpoint derive the boolean from the same rule
// rather than three subtly different ones drifting apart.
constexpr bool focusEnforcementActive(bool timing, bool paused, bool onBreak) {
  return timing && !paused && !onBreak;
}

static_assert(focusEnforcementActive(true, false, false),
              "a running, unpaused work timer must enforce focus");

static_assert(!focusEnforcementActive(false, false, false) &&
                  !focusEnforcementActive(true, true, false) &&
                  !focusEnforcementActive(true, false, true),
              "no timer, a paused timer, and a break must all release focus");

// Equality for the focus-link token, folded over the whole of both strings so a
// wrong guess does not return the instant its first character differs - the
// prefix-timing oracle a plain strcmp or String::operator!= leaks. This is not a
// defence against a determined attacker: the token crosses the LAN in clear HTTP
// and length still shows in the timing. It removes the free per-character oracle,
// and - the property that actually matters here - an empty stored token can
// never match, so an unset cube does not answer an empty ?token= as authorised.
inline bool focusTokenEquals(const char* provided, const char* stored) {
  if (provided == nullptr || stored == nullptr) return false;
  const size_t storedLen = strlen(stored);
  if (storedLen == 0) return false;  // an unset token authorises nobody
  const size_t providedLen = strlen(provided);
  uint32_t diff = static_cast<uint32_t>(storedLen ^ providedLen);
  const size_t span = storedLen > providedLen ? storedLen : providedLen;
  for (size_t i = 0; i < span; ++i) {
    const uint8_t a = i < providedLen ? static_cast<uint8_t>(provided[i]) : 0;
    const uint8_t b = i < storedLen ? static_cast<uint8_t>(stored[i]) : 0;
    diff |= static_cast<uint32_t>(a ^ b);
  }
  return diff == 0;
}

// ---------------------------------------------------------------------------
// The Wi-Fi mark's bars (1.2.1)
// ---------------------------------------------------------------------------
// Standby's connection mark is the usual Wi-Fi fan: a dot and two arcs. Online,
// how many of the three are lit says how well the cube hears its network -
// worth knowing on a desk at the edge of a router's reach, where the dashboard
// will be slow before it is gone. Zero is offline, which draws its own shape.
//
// The thresholds are the conventional ones for 2.4 GHz: -60 dBm and better is a
// strong link, -72 still a usable one. A level is left only once the reading
// is WIFI_BARS_HYSTERESIS_DB past its threshold, because RSSI wanders a few dB
// from one sample to the next and a mark that flickered between two and three
// arcs on the calm face would be the only thing on it moving.
constexpr int32_t WIFI_BARS_STRONG_DBM = -60;

constexpr int32_t WIFI_BARS_FAIR_DBM = -72;

constexpr int32_t WIFI_BARS_HYSTERESIS_DB = 4;

constexpr uint8_t wifiBarsFor(int32_t rssi) {
  return rssi >= WIFI_BARS_STRONG_DBM ? 3 : rssi >= WIFI_BARS_FAIR_DBM ? 2 : 1;
}

// shown is the level on the glass now (0 when offline or unknown). A reading
// of 0 dBm or above is the driver's "no reading", not a perfect link.
inline uint8_t wifiSignalBars(bool connected, int32_t rssi, uint8_t shown) {
  if (!connected) return 0;
  if (rssi >= 0) return shown >= 1 && shown <= 3 ? shown : 1;
  if (shown < 1 || shown > 3) return wifiBarsFor(rssi);
  // Up only when a reading H dB weaker would still earn the higher level, and
  // down only when one H dB stronger would still fall short of the current.
  const uint8_t up = wifiBarsFor(rssi - WIFI_BARS_HYSTERESIS_DB);
  if (up > shown) return up;
  const uint8_t down = wifiBarsFor(rssi + WIFI_BARS_HYSTERESIS_DB);
  if (down < shown) return down;
  return shown;
}

// Recovery when the home network goes away. The setup access point used to come
// up on the first missed retry and stay up, with the station retrying every 30
// seconds beside it, for as long as the router was gone - a week's holiday with
// the cube left on the desk was a week of continuous listening and an open
// setup network nobody was using. Now the access point gets a window, renewed
// while a phone is joined to it; once the window passes with nobody there, the
// radio goes off and the station is tried once every fifteen minutes, for long
// enough to associate. The cube's menu can start a fresh window at any time.
constexpr uint32_t RECOVERY_WINDOW_MS = 10UL * 60UL * 1000UL;

constexpr uint32_t RECOVERY_BACKOFF_MS = 15UL * 60UL * 1000UL;

// A cold radio has to start, scan and associate. 45 s covers two networks, a
// slow router and the core's own first retry with room to spare; more networks
// lengthen it by a stage each (recoveryAttemptMs()).
constexpr uint32_t RECOVERY_ATTEMPT_MS = 45000UL;

constexpr bool recoveryWindowOver(uint32_t sinceWindowStart, bool clientJoined) {
  return !clientJoined && sinceWindowStart >= RECOVERY_WINDOW_MS;
}

// During back-off the radio is on only while an attempt runs -
// recoveryAttemptRunning(), beside the stage timings further down, since its
// length now depends on how many networks there are to try. The retry itself
// is due when that has been false for the rest of the back-off period.
constexpr bool recoveryRetryDue(uint32_t sinceAttempt) {
  return sinceAttempt >= RECOVERY_BACKOFF_MS;
}

// The webhook remembers the phase it last DELIVERED, not the last it saw. It
// used to record a phase before posting it, so a post skipped while the radio
// was off, dropped behind one still in flight, or refused by the far end was
// never sent again, and a lamp could say "in focus" all evening. A phase is
// due when it differs from the delivered one: at once if it has not been tried
// yet, otherwise once the retry interval has passed since the last try. At
// boot nothing has been delivered, so the first phase goes out as soon as the
// network allows - a restart mid-session no longer leaves the lamp stale.
constexpr uint32_t WEBHOOK_RETRY_MS = 30000UL;

inline bool webhookPostDue(const char* phase, const char* delivered,
                           const char* attempted, uint32_t sinceAttemptMs) {
  if (phase == nullptr || delivered == nullptr || attempted == nullptr) return false;
  if (strcmp(phase, delivered) == 0) return false;
  return strcmp(phase, attempted) != 0 || sinceAttemptMs >= WEBHOOK_RETRY_MS;
}

// ---------------------------------------------------------------------------
// Which network an attempt is on
// ---------------------------------------------------------------------------
// Every attempt tries every saved network in turn, rather than one per attempt:
// alternating meant a hybrid worker arriving at the office waited for the
// attempt that happened to be the office's turn - thirty minutes in back-off.
// Each network gets a stage of up to fifteen seconds, or less once it has given
// a verdict (not found, password refused), so four networks cost a minute at
// most and a cube at a desk none of them reaches learns so in a few seconds each.
constexpr uint32_t STATION_STAGE_MS = 15000UL;

// A verdict that arrives this soon after a stage began is the network before
// it being let go, not this one answering: a scan of every channel takes
// longer than this before the driver can say "not found".
constexpr uint32_t STATION_VERDICT_SETTLE_MS = 1000UL;

constexpr bool stationVerdictCounts(uint32_t sinceStage) {
  return sinceStage >= STATION_VERDICT_SETTLE_MS;
}

// Whether the network being tried has had its turn.
constexpr bool stationStageOver(uint32_t sinceStage, bool refused) {
  return sinceStage >= STATION_STAGE_MS ||
         (refused && stationVerdictCounts(sinceStage));
}

// The saved networks in the order an attempt tries them: the one last joined
// first when the owner keeps that order, then the rest by slot. Slots are
// 1..NETWORK_SLOTS; `saved` is indexed by slot - 1. Returns how many were
// written. A last-joined slot that has since been cleared is skipped rather
// than tried empty.
inline uint8_t networkJoinOrder(const bool saved[NETWORK_SLOTS], uint8_t order,
                                uint8_t lastJoined,
                                uint8_t out[NETWORK_SLOTS]) {
  uint8_t count = 0;
  const bool lead = order == NETWORK_ORDER_LAST_SUCCESS && lastJoined >= 1 &&
                    lastJoined <= NETWORK_SLOTS && saved[lastJoined - 1];
  if (lead) out[count++] = lastJoined;
  for (uint8_t slot = 1; slot <= NETWORK_SLOTS; ++slot) {
    if (!saved[slot - 1] || (lead && slot == lastJoined)) continue;
    out[count++] = slot;
  }
  return count;
}

// How long one attempt runs in the recovery window before the next starts: a
// stage for each network, and never less than the thirty seconds the cube has
// always given its first network to reappear before raising the setup network.
constexpr uint32_t stationAttemptMs(uint8_t networks) {
  return (networks < 2 ? 2U : networks) * STATION_STAGE_MS;
}

// The back-off attempt, from a cold radio: every stage, plus the start-up the
// single 45-second figure was sized for.
constexpr uint32_t RECOVERY_RADIO_START_MS = RECOVERY_ATTEMPT_MS - 2 * STATION_STAGE_MS;

constexpr uint32_t recoveryAttemptMs(uint8_t networks) {
  return stationAttemptMs(networks) + RECOVERY_RADIO_START_MS;
}

constexpr bool recoveryAttemptRunning(uint32_t sinceAttempt, uint8_t networks) {
  return sinceAttempt < recoveryAttemptMs(networks);
}

static_assert(recoveryAttemptMs(2) == RECOVERY_ATTEMPT_MS,
              "two networks keep the attempt length the cube always had");

static_assert(recoveryAttemptMs(NETWORK_SLOTS) < RECOVERY_BACKOFF_MS,
              "a full sweep must end before the next one is due");

// "No known network here": an attempt in which every saved network said it was
// not there. A refusal or a silence is not that - the network may be here with
// a changed password, or slow - so the glass only says it on the one verdict
// that means it.
constexpr bool noKnownNetworkHere(uint8_t stagesNotFound, uint8_t stages) {
  return stages > 0 && stagesNotFound >= stages;
}

// Whether the station may try the saved networks on this pass of a recovery
// window. Not while the setup network was asked for on its own, and not while
// a phone is joined to it: the radio has one channel, and an attempt takes it
// away to scan and then to the router's channel, so the setup network that a
// phone has just found disappears under it - or, for a phone still looking,
// is never on air long enough to be found. The saved networks are tried again
// the pass the phone leaves.
constexpr bool homeRetryAllowed(bool setupOnly, bool phoneOnSetup) {
  return !setupOnly && !phoneOnSetup;
}

// A cube carried in from elsewhere during back-off should not wait out the
// rest of fifteen minutes before looking for the network it has just arrived
// at. Movement followed by rest - set down on a new desk - starts an attempt at
// once, but no more often than this, so a cube fidgeted with on one desk does
// not keep its radio cycling.
constexpr uint32_t SETTLED_RETRY_GAP_MS = 60000UL;

// A cube still travelling (travelStep() below) has not been set down on a new
// desk, however still it is for the moment: a bus at a stop is not an arrival.
// The retry waits for the travel to end, which is a minute of rest.
constexpr bool settledRetryDue(bool backoffRadioIdle, bool carried, bool settled,
                               uint32_t sinceAttempt, bool travelling) {
  return backoffRadioIdle && carried && settled && !travelling &&
         sinceAttempt >= SETTLED_RETRY_GAP_MS;
}

// Travel quiet (A49). A cube in a bag is handled for the length of a commute,
// and every rule that reads movement as a hand - motion wake, the settled
// network retry, turn-to-start - reads the bag as a hand over and over. So
// when movement has gone on for more than a minute with no session open, the
// cube is travelling: nothing it feels lights the glass, starts a session or
// sends the radio looking for a network, until it has rested for a minute.
//
// It is a condition those rules consult, not a state of the machine: what is
// on the glass is still standby or screen off, and a touch is still a person.
//
// "More than a minute" has to survive the gaps in a gyro reading of a walk -
// a step's dead point, a pause at a kerb - so a stillness shorter than
// TRAVEL_GAP_MS does not break the run. It has to NOT survive the gaps in a
// fidget: a cube picked up every twenty seconds on one desk rests fifteen
// seconds between handlings, and that is a desk, not a journey. Once
// travelling, only TRAVEL_REST_MS of stillness ends it, so a bus stop or a
// bag set on a station bench for half a minute is still the journey.
//
// The three figures are first estimates, to be tuned against a real commute on
// a board (HARDWARE_TEST_PLAN, travel quiet). The gyro threshold behind
// "moving" is BoardHardware's 80 dps, which a bag on a lap may not reach.
constexpr uint32_t TRAVEL_AFTER_MS = 60000UL;

constexpr uint32_t TRAVEL_GAP_MS = 15000UL;

constexpr uint32_t TRAVEL_REST_MS = 60000UL;

struct TravelState {
  bool travelling;
  bool inRun;            // a run of movement, gaps under TRAVEL_GAP_MS bridged
  uint32_t runStartedAt;
  uint32_t lastMovedAt;
};

constexpr TravelState TRAVEL_IDLE = {false, false, 0, 0};

// One pass. Off, without a sensor (moving reads true for ever there), or with a
// session open, nothing is tracked: a session's own movement rules are the
// ones that apply, and a run does not carry across one. Rollover-safe: every
// comparison is an unsigned difference.
constexpr TravelState travelStep(TravelState s, bool enabled,
                                 bool sensorAvailable, bool sessionOpen,
                                 bool moving, uint32_t now) {
  if (!enabled || !sensorAvailable || sessionOpen) return TRAVEL_IDLE;
  if (moving) {
    const bool fresh = !s.inRun || now - s.lastMovedAt >= TRAVEL_GAP_MS;
    const uint32_t start = fresh ? now : s.runStartedAt;
    return TravelState{s.travelling || now - start >= TRAVEL_AFTER_MS, true,
                       start, now};
  }
  if (s.travelling) {
    return now - s.lastMovedAt >= TRAVEL_REST_MS ? TRAVEL_IDLE : s;
  }
  if (s.inRun && now - s.lastMovedAt >= TRAVEL_GAP_MS) return TRAVEL_IDLE;
  return s;
}

// Why the station last lost or failed to reach its network, from the reason
// codes ESP-IDF reports with WIFI_EVENT_STA_DISCONNECTED (wifi_err_reason_t).
// The numbers are IDF's; written out so this header needs no IDF include.
//
// Refused and NoHandshake used to be one cause, "Password refused". They are
// not the same verdict. AUTH_FAIL (202) is the network saying no. A handshake
// that times out (AUTH_EXPIRE, the 4-way and group-key timeouts,
// HANDSHAKE_TIMEOUT) is the network never finishing: a wrong WPA2 passphrase
// is the usual reason, but a signal too weak to carry the exchange ends the
// same way - and the cube's transmit ceiling (MAX_TX_POWER_QUARTER_DBM) makes
// that likelier at the far end of a house. Telling an owner whose password is
// right that it was refused sends them to retype it, which fixes nothing.
enum class DisconnectCause : uint8_t {
  None, NotFound, Refused, NoHandshake, Lost, Left, Other
};

constexpr DisconnectCause disconnectCause(uint8_t reason) {
  return reason == 0 ? DisconnectCause::None
         // NO_AP_FOUND and its IDF 5 variants (security, authmode, RSSI).
         : (reason == 201 || reason == 210 || reason == 211 || reason == 212)
             ? DisconnectCause::NotFound
         // AUTH_FAIL: the network answered and turned the cube away.
         : reason == 202 ? DisconnectCause::Refused
         // AUTH_EXPIRE, 4-way and group-key timeouts, HANDSHAKE_TIMEOUT: the
         // network answered and the exchange never finished.
         : (reason == 2 || reason == 15 || reason == 16 || reason == 204)
             ? DisconnectCause::NoHandshake
         // BEACON_TIMEOUT and inactivity: out of range, or the router went.
         : (reason == 200 || reason == 4 || reason == 23) ? DisconnectCause::Lost
         // The cube itself left (a network change, offline mode).
         : (reason == 3 || reason == 8) ? DisconnectCause::Left
                                        : DisconnectCause::Other;
}

// Either kind of no: the network was there and did not let the cube in. An
// attempt moves on to the next saved network at once on either.
constexpr bool disconnectWasRefusal(DisconnectCause cause) {
  return cause == DisconnectCause::Refused ||
         cause == DisconnectCause::NoHandshake;
}

// One sentence for the Device page.
constexpr const char* disconnectCauseText(DisconnectCause cause) {
  return cause == DisconnectCause::NotFound
             ? "The network was not found. It may be out of range, renamed, or "
               "5 GHz only - the cube joins 2.4 GHz networks."
         : cause == DisconnectCause::Refused
             ? "The network refused the password. A campus or office network "
               "that signs people in with a username will not accept the cube "
               "this way - see Help."
         : cause == DisconnectCause::NoHandshake
             ? "The network did not finish checking the password. Usually the "
               "password is wrong, but a weak signal ends the same way, so try "
               "the cube nearer the router before typing it again."
         : cause == DisconnectCause::Lost
             ? "The network stopped answering: out of range, or the router went "
               "away."
         : cause == DisconnectCause::Left ? "The cube left the network itself."
         : cause == DisconnectCause::Other ? "The network dropped the connection."
                                           : "";
}

// A few words for the glass, which has one line - two with the MAC after it,
// which has no space to break at, so "Password or weak signal" left the MAC
// cut short. The Device page says the rest (disconnectCauseText()).
constexpr const char* disconnectCauseShort(DisconnectCause cause) {
  return cause == DisconnectCause::NotFound      ? "Network not found"
         : cause == DisconnectCause::Refused     ? "Password refused"
         : cause == DisconnectCause::NoHandshake ? "Password or signal"
         : cause == DisconnectCause::Lost        ? "Network lost"
                                                 : "Not connected";
}

// ---------------------------------------------------------------------------
// The setup network's name
// ---------------------------------------------------------------------------
// Every cube used to call its setup network POMO-CUBE-SETUP, so two being set
// up in one room were indistinguishable. The suffix is the last two bytes of
// the station MAC: fixed for the board, printed on the Device page beside the
// MAC itself, and short enough to read off the glass. The web address is not
// suffixed: it stays pomocube.local on every cube, which the owner preferred
// to a name per board.
constexpr size_t CUBE_SUFFIX_SIZE = 5;       // "A1B2" and the terminator

constexpr size_t CUBE_SETUP_SSID_SIZE = 15;  // "POMO-CUBE-A1B2"

inline void cubeNameSuffix(const uint8_t* mac, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (mac == nullptr) {
    out[0] = '\0';
    return;
  }
  snprintf(out, size, "%02X%02X", static_cast<unsigned>(mac[4]),
           static_cast<unsigned>(mac[5]));
}

inline void cubeSetupSsid(const char* suffix, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "POMO-CUBE-%s", suffix ? suffix : "");
}

constexpr size_t MAC_TEXT_SIZE = 18;

inline void macText(const uint8_t* mac, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (mac == nullptr) {
    out[0] = '\0';
    return;
  }
  snprintf(out, size, "%02X:%02X:%02X:%02X:%02X:%02X",
           static_cast<unsigned>(mac[0]), static_cast<unsigned>(mac[1]),
           static_cast<unsigned>(mac[2]), static_cast<unsigned>(mac[3]),
           static_cast<unsigned>(mac[4]), static_cast<unsigned>(mac[5]));
}

// ---------------------------------------------------------------------------
// Access and automation (batch E: items 9 and 20).

// /control's four verbs. Connectivity.h names this RemoteCommand, the word the
// rest of the firmware already used for it. Start carries a side, which travels
// beside the verb rather than inside it.
enum class RemoteVerb : uint8_t { None, Pause, Resume, End, Start };

// What the timer under any face is doing, as far as a remote verb cares.
// Finished covers every face that waits on the owner after a timer stops -
// Pomodoro complete, break over, timer ended, the break choice - and Starting
// the provisional seconds before a turn becomes a timer.
enum class RemoteTimer : uint8_t { None, Starting, Running, Paused, Moving, Finished };

// The glass as /control sees it. The clock glance and a reminder are not
// here: they are faces a verb looks through, as picking the cube up does.
// The menu and a question are not looked through: someone is at the cube, or
// the cube is waiting for the owner's own answer about this very timer.
struct RemoteGlass {
  bool menuOpen = false;
  bool asking = false;  // "Still on?" or "End this session?"
  bool sessionActive = false;
  RemoteTimer timer = RemoteTimer::None;
  // What start needs and the other three do not. ready is false before setup
  // has finished and on the screens that are not about timers at all
  // (calibration, sleep). restingSide is the face the cube is settled on, 0
  // while it moves, is unsettled, or is being carried. enabledSides is one bit
  // per activity side, as sideFlag() reads it.
  bool ready = true;
  bool batteryCutOff = false;
  uint8_t restingSide = 0;
  uint8_t enabledSides = 0;
};

enum class RemoteVerdict : uint8_t {
  Accept,
  MenuOpen,
  Asking,
  Starting,
  NothingRunning,
  AlreadyPaused,
  NotPaused,
  Moving,
  NoSession,
  // Another command arrived on the same loop pass and has not been applied.
  Busy,
  // Start's own refusals, appended so the earlier codes keep their numbers.
  NotReady,
  SideDisabled,
  BatteryLow,
  TimerRunning,
  OtherFace
};

// The one place a remote verb is judged. handleControl() answers from it, and
// applyRemoteCommand() asks again before acting, so a 202 is only ever given
// for a command the glass carries out and a command the glass has stopped
// being able to carry out is dropped rather than left waiting.
//
// Start begins an established timer on a side, the way a press on "Start
// Writing?" does: the command is the decision, so there is no provisional wait.
// It is a start and never a switch - a running or held timer is work the flash
// has not been told about, and closing it is a choice the owner makes by ending
// it first. And it starts only the face the cube is resting on. The cube's
// faces are labelled, and resting a face down is what an activity is: a timer
// for side 1 on a cube sitting on side 3 would show one name while the desk
// shows another, and the next lift and landing on side 3 would offer to switch
// away from a timer the owner had just asked for. So a script names the side
// it means, and the cube refuses it, with the side it is on, when they differ.
inline RemoteVerdict remoteVerdict(RemoteVerb verb, const RemoteGlass& glass,
                                   uint8_t side = 0) {
  if (glass.menuOpen) return RemoteVerdict::MenuOpen;
  if (glass.asking) return RemoteVerdict::Asking;
  if (verb == RemoteVerb::Start) {
    if (!glass.ready) return RemoteVerdict::NotReady;
    if (!sideFlag(glass.enabledSides, side)) return RemoteVerdict::SideDisabled;
    if (glass.batteryCutOff) return RemoteVerdict::BatteryLow;
    switch (glass.timer) {
      case RemoteTimer::Moving: return RemoteVerdict::Moving;
      case RemoteTimer::Starting: return RemoteVerdict::Starting;
      case RemoteTimer::Running:
      case RemoteTimer::Paused: return RemoteVerdict::TimerRunning;
      default: break;
    }
    if (glass.restingSide == 0) return RemoteVerdict::Moving;
    if (glass.restingSide != side) return RemoteVerdict::OtherFace;
    return RemoteVerdict::Accept;
  }
  switch (verb) {
    case RemoteVerb::Pause:
      switch (glass.timer) {
        case RemoteTimer::Running: return RemoteVerdict::Accept;
        case RemoteTimer::Paused:
        case RemoteTimer::Moving: return RemoteVerdict::AlreadyPaused;
        case RemoteTimer::Starting: return RemoteVerdict::Starting;
        default: return RemoteVerdict::NothingRunning;
      }
    case RemoteVerb::Resume:
      switch (glass.timer) {
        case RemoteTimer::Paused: return RemoteVerdict::Accept;
        case RemoteTimer::Moving: return RemoteVerdict::Moving;
        case RemoteTimer::Running:
        case RemoteTimer::Starting: return RemoteVerdict::NotPaused;
        default: return RemoteVerdict::NothingRunning;
      }
    case RemoteVerb::End:
      return glass.sessionActive ? RemoteVerdict::Accept : RemoteVerdict::NoSession;
    default:
      return RemoteVerdict::NothingRunning;
  }
}

// A word a script can switch on, in the style of /live's phase.
inline const char* remoteVerdictCode(RemoteVerdict verdict) {
  switch (verdict) {
    case RemoteVerdict::Accept: return "accepted";
    case RemoteVerdict::MenuOpen: return "menu-open";
    case RemoteVerdict::Asking: return "asking";
    case RemoteVerdict::Starting: return "starting";
    case RemoteVerdict::NothingRunning: return "nothing-running";
    case RemoteVerdict::AlreadyPaused: return "already-paused";
    case RemoteVerdict::NotPaused: return "not-paused";
    case RemoteVerdict::Moving: return "moving";
    case RemoteVerdict::NoSession: return "no-session";
    case RemoteVerdict::Busy: return "busy";
    case RemoteVerdict::NotReady: return "not-ready";
    case RemoteVerdict::SideDisabled: return "side-disabled";
    case RemoteVerdict::BatteryLow: return "battery-low";
    case RemoteVerdict::TimerRunning: return "timer-running";
    case RemoteVerdict::OtherFace: return "other-face";
  }
  return "busy";
}

// remoteVerdictCode() read back. Today's buttons post a form when the page
// has no script, and the cube answers with a redirect carrying the code, so
// the page can say the same sentence the script would. Anything unknown is
// Busy's "try again" rather than a guess at success.
inline RemoteVerdict remoteVerdictFromCode(const char* code) {
  static const RemoteVerdict ALL[] = {
      RemoteVerdict::Accept,        RemoteVerdict::MenuOpen,
      RemoteVerdict::Asking,        RemoteVerdict::Starting,
      RemoteVerdict::NothingRunning, RemoteVerdict::AlreadyPaused,
      RemoteVerdict::NotPaused,     RemoteVerdict::Moving,
      RemoteVerdict::NoSession,     RemoteVerdict::Busy,
      RemoteVerdict::NotReady,      RemoteVerdict::SideDisabled,
      RemoteVerdict::BatteryLow,    RemoteVerdict::TimerRunning,
      RemoteVerdict::OtherFace};
  if (code == nullptr) return RemoteVerdict::Busy;
  for (const RemoteVerdict verdict : ALL) {
    if (strcmp(code, remoteVerdictCode(verdict)) == 0) return verdict;
  }
  return RemoteVerdict::Busy;
}

// And a sentence a phone shortcut can show as it is.
inline const char* remoteVerdictText(RemoteVerdict verdict) {
  switch (verdict) {
    case RemoteVerdict::Accept: return "Done.";
    case RemoteVerdict::MenuOpen:
      return "The cube's menu is open. Close it on the cube, then try again.";
    case RemoteVerdict::Asking:
      return "The cube is asking a question on the glass. Answer it there.";
    case RemoteVerdict::Starting:
      return "A timer is still starting. Try again in a few seconds.";
    case RemoteVerdict::NothingRunning: return "No timer is running.";
    case RemoteVerdict::AlreadyPaused: return "The timer is already paused.";
    case RemoteVerdict::NotPaused: return "The timer is not paused.";
    case RemoteVerdict::Moving:
      return "The cube is moving. Set it down to carry on.";
    case RemoteVerdict::NoSession: return "No session is open.";
    case RemoteVerdict::Busy:
      return "Another command is being carried out. Try again.";
    case RemoteVerdict::NotReady:
      return "The cube is not on its timer screens. Finish what it shows first.";
    case RemoteVerdict::SideDisabled: return "That side is switched off.";
    case RemoteVerdict::BatteryLow:
      return "The battery is too low to start. Put the cube on charge.";
    case RemoteVerdict::TimerRunning:
      return "A timer is already running. End it first.";
    case RemoteVerdict::OtherFace:
      return "The cube is resting on another side. Turn it, or start that side.";
  }
  return "Try again.";
}

// Failed PINs on /login (P1). Three free tries cover the owner's own typos;
// after that each wrong PIN doubles the wait, to a five-minute ceiling. At the
// ceiling a million PINs take years to walk, and an owner locked out by
// someone else's guessing waits five minutes at most. The count is forgotten
// after a day with no failure, so a typo a month never builds to a wait.
constexpr uint16_t PIN_FREE_TRIES = 3;

constexpr uint32_t PIN_BACKOFF_CAP_MS = 300000UL;

constexpr uint32_t PIN_FAILURES_FORGOTTEN_MS = 86400000UL;

inline uint32_t pinBackoffMs(uint16_t failures) {
  if (failures <= PIN_FREE_TRIES) return 0;
  const uint16_t doublings = failures - PIN_FREE_TRIES;
  if (doublings >= 9) return PIN_BACKOFF_CAP_MS;
  const uint32_t wait = 1000UL << doublings;
  return wait < PIN_BACKOFF_CAP_MS ? wait : PIN_BACKOFF_CAP_MS;
}

inline uint32_t pinWaitRemainingMs(uint16_t failures, uint32_t sinceLastFailureMs) {
  const uint32_t wait = pinBackoffMs(failures);
  return sinceLastFailureMs >= wait ? 0 : wait - sinceLastFailureMs;
}

inline uint16_t pinFailuresAfterQuiet(uint16_t failures, uint32_t sinceLastFailureMs) {
  return sinceLastFailureMs >= PIN_FAILURES_FORGOTTEN_MS ? 0 : failures;
}

// A form on someone else's web page can post to the cube: the session cookie is
// SameSite=Lax, so it is not sent, but /login, /clock and /logout need none.
// One page left open could post a wrong PIN every few minutes and keep the
// owner out for good, or move the clock of a cube with no time server. Every
// browser names the page a POST came from in Origin, so a POST whose Origin is
// not the address it was sent to is refused. "null" - a sandboxed frame, a
// data: page - is refused too, since a page can choose to send it; the cube's
// own pages set no referrer policy, so theirs always carry the real origin.
// No Origin at all is a program (a phone shortcut, a script, curl), which
// reaches /control with its own token and is let through.
inline bool postOriginAllowed(const char* origin, const char* host) {
  if (origin == nullptr || origin[0] == '\0') return true;
  if (host == nullptr || host[0] == '\0') return false;
  const char* rest = nullptr;
  if (strncasecmp(origin, "http://", 7) == 0) rest = origin + 7;
  else if (strncasecmp(origin, "https://", 8) == 0) rest = origin + 8;
  else return false;  // "null", or anything that is not a web origin
  return strcasecmp(rest, host) == 0;
}

// Rounded up, so a wait of 400 ms is "1 second" rather than "0 seconds".
inline uint32_t pinWaitSecondsText(uint32_t remainingMs) {
  return (remainingMs + 999UL) / 1000UL;
}

// The PIN is compared the way the tokens are: every byte, whatever the first
// difference, and an unset PIN admits nobody.
inline bool pinEquals(const char* provided, const char* stored) {
  return focusTokenEquals(provided, stored);
}

// A stored browser session's age (stress test 5). Epoch seconds, 0 for "the
// clock was not set". A session issued before the clock was set is Undated
// and a session issued "after" the present - the clock has been stepped
// backwards since - is Ahead. Both are accepted and re-dated from the clock
// (sessionRedated), so the first lives thirty days from when the clock
// arrived rather than for ever, and the second is neither wrapped into an
// enormous age and expired nor left to outlive its cookie.
enum class SessionAge : uint8_t { Fresh, Expired, Undated, Ahead };

inline SessionAge sessionAge(uint32_t issued, uint32_t now, uint32_t maxAgeSeconds) {
  if (now == 0) return issued == 0 ? SessionAge::Undated : SessionAge::Fresh;
  if (issued == 0) return SessionAge::Undated;
  if (now < issued) return SessionAge::Ahead;
  return now - issued > maxAgeSeconds ? SessionAge::Expired : SessionAge::Fresh;
}

inline bool sessionAccepted(SessionAge age) { return age != SessionAge::Expired; }

inline uint32_t sessionRedated(uint32_t issued, uint32_t now) {
  if (now == 0) return issued;
  if (issued == 0 || issued > now) return now;
  return issued;
}

// Where a new sign-in goes: the first free slot, counting from `next`, else
// the oldest (undated counts as oldest), ties to the first in that rotation.
// Plain round robin used to overwrite a signed-in browser while a slot sat
// empty beside it.
inline uint8_t chooseSessionSlot(const bool* used, const uint32_t* issued,
                                 uint8_t count, uint8_t next) {
  if (count == 0) return 0;
  next %= count;
  for (uint8_t i = 0; i < count; ++i) {
    const uint8_t slot = static_cast<uint8_t>((next + i) % count);
    if (!used[slot]) return slot;
  }
  uint8_t oldest = next;
  for (uint8_t i = 1; i < count; ++i) {
    const uint8_t slot = static_cast<uint8_t>((next + i) % count);
    if (issued[slot] < issued[oldest]) oldest = slot;
  }
  return oldest;
}

// "Chrome on Windows", for the list of signed-in browsers (P3). Built only
// from fixed words, never copied from the header, so whatever a client claims
// to be cannot reach the page as markup.
constexpr size_t BROWSER_LABEL_SIZE = 24;

inline void browserLabel(const char* userAgent, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const char* ua = userAgent ? userAgent : "";
  const char* browser = nullptr;
  if (strstr(ua, "Edg/") || strstr(ua, "EdgA/") || strstr(ua, "EdgiOS/")) browser = "Edge";
  else if (strstr(ua, "OPR/")) browser = "Opera";
  else if (strstr(ua, "Firefox/") || strstr(ua, "FxiOS/")) browser = "Firefox";
  else if (strstr(ua, "Chrome/") || strstr(ua, "CriOS/")) browser = "Chrome";
  else if (strstr(ua, "Safari/")) browser = "Safari";
  const char* system = nullptr;
  if (strstr(ua, "iPhone")) system = "iPhone";
  else if (strstr(ua, "iPad")) system = "iPad";
  else if (strstr(ua, "Android")) system = "Android";
  else if (strstr(ua, "Windows")) system = "Windows";
  else if (strstr(ua, "CrOS")) system = "ChromeOS";
  else if (strstr(ua, "Macintosh") || strstr(ua, "Mac OS X")) system = "Mac";
  else if (strstr(ua, "Linux")) system = "Linux";
  if (browser == nullptr) {
    snprintf(out, size, "A browser");
  } else if (system == nullptr) {
    snprintf(out, size, "%s", browser);
  } else {
    snprintf(out, size, "%s on %s", browser, system);
  }
}

// The stylesheet's cache key: FNV-1a over its bytes, as eight hex digits.
// The sheet is served immutable, so its URL has to change whenever a byte of
// it does. Keyed on the firmware version alone it did not, for a build whose
// sheet changed while its version stood still - and the browser kept the old
// file for a year. A page marked dark with a sheet that had never heard of
// dark stayed light, with nothing anywhere saying why.
inline uint32_t fnv1a32(const char* data, size_t length) {
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < length; ++i) {
    hash ^= static_cast<uint8_t>(data[i]);
    hash *= 16777619UL;
  }
  return hash;
}
