// Host tests for CoreNetwork.h, one of the topic headers CoreLogic.h includes.
// Called from main() in ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include "../../ESP32_S3_Pomodoro/Theme.h"
#include "../../ESP32_S3_Pomodoro/LifeArt.h"
#include "../../ESP32_S3_Pomodoro/MarkArt.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>
#include "../core_logic_test.h"

void testNetwork() {
  // The two rules /focus.json shares with every add-on and shortcut that reads
  // it, pinned here so the cube and its consumers cannot drift apart on either.
  {
    // Enforcement is on only while a work timer is genuinely running: not when
    // there is no timer, not when it is paused (the owner stepped away), and not
    // on a break (time the product is handing back).
    assert(focusEnforcementActive(true, false, false));
    assert(!focusEnforcementActive(false, false, false));
    assert(!focusEnforcementActive(true, true, false));
    assert(!focusEnforcementActive(true, false, true));
    assert(!focusEnforcementActive(true, true, true));

    // The token compare admits the exact token and nothing else. The property
    // that matters most: an unset (empty) token admits no one, so a cube that
    // never generated one cannot be read by an empty ?token=.
    assert(focusTokenEquals("abc123def456ghij", "abc123def456ghij"));
    assert(!focusTokenEquals("abc123def456ghi", "abc123def456ghij"));    // short
    assert(!focusTokenEquals("abc123def456ghijk", "abc123def456ghij"));  // long
    assert(!focusTokenEquals("Abc123def456ghij", "abc123def456ghij"));   // 1 char
    assert(!focusTokenEquals("", ""));
    assert(!focusTokenEquals("anything", ""));
    assert(!focusTokenEquals("", "realtoken"));
    assert(!focusTokenEquals(nullptr, "realtoken"));
    assert(!focusTokenEquals("realtoken", nullptr));
  }

  // Every saved network on every attempt (N3, A13).
  {
    // A stage ends at fifteen seconds, or on a verdict - but not on one that
    // arrives before the network could have answered.
    assert(!stationStageOver(0, false));
    assert(!stationStageOver(STATION_STAGE_MS - 1, false));
    assert(stationStageOver(STATION_STAGE_MS, false));
    assert(stationStageOver(2000, true));
    assert(!stationStageOver(STATION_VERDICT_SETTLE_MS - 1, true));
    assert(stationStageOver(STATION_VERDICT_SETTLE_MS, true));
    assert(!stationVerdictCounts(0));

    uint8_t order[NETWORK_SLOTS] = {};
    const bool all[NETWORK_SLOTS] = {true, true, true, true};
    // By slot: 1, 2, 3, 4 whatever was joined last.
    assert(networkJoinOrder(all, NETWORK_ORDER_BY_SLOT, 3, order) == 4);
    assert(order[0] == 1 && order[1] == 2 && order[2] == 3 && order[3] == 4);
    // Last success first, the rest by slot, none twice.
    assert(networkJoinOrder(all, NETWORK_ORDER_LAST_SUCCESS, 3, order) == 4);
    assert(order[0] == 3 && order[1] == 1 && order[2] == 2 && order[3] == 4);
    // Nothing joined yet: by slot.
    assert(networkJoinOrder(all, NETWORK_ORDER_LAST_SUCCESS, 0, order) == 4);
    assert(order[0] == 1 && order[3] == 4);
    // Gaps are skipped, and a last-joined slot since cleared is not tried.
    const bool gaps[NETWORK_SLOTS] = {true, false, false, true};
    assert(networkJoinOrder(gaps, NETWORK_ORDER_LAST_SUCCESS, 4, order) == 2);
    assert(order[0] == 4 && order[1] == 1);
    assert(networkJoinOrder(gaps, NETWORK_ORDER_LAST_SUCCESS, 2, order) == 2);
    assert(order[0] == 1 && order[1] == 4);
    const bool none[NETWORK_SLOTS] = {false, false, false, false};
    assert(networkJoinOrder(none, NETWORK_ORDER_LAST_SUCCESS, 1, order) == 0);

    // The bounded budget: a stage a network, never under the thirty seconds a
    // single network always had, and every stage inside the back-off attempt.
    assert(stationAttemptMs(1) == 2 * STATION_STAGE_MS);
    assert(stationAttemptMs(2) == 2 * STATION_STAGE_MS);
    assert(stationAttemptMs(4) == 4 * STATION_STAGE_MS);
    for (uint8_t n = 1; n <= NETWORK_SLOTS; ++n) {
      assert(stationAttemptMs(n) <= recoveryAttemptMs(n));
      assert(recoveryAttemptMs(n) < RECOVERY_BACKOFF_MS);
    }

    // Only "not found" from every network means none of them is here.
    assert(noKnownNetworkHere(2, 2));
    assert(!noKnownNetworkHere(1, 2));
    assert(!noKnownNetworkHere(0, 0));

    assert(settledRetryDue(true, true, true, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(true, true, true, SETTLED_RETRY_GAP_MS - 1, false));
    assert(!settledRetryDue(true, true, false, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(true, false, true, SETTLED_RETRY_GAP_MS, false));
    assert(!settledRetryDue(false, true, true, SETTLED_RETRY_GAP_MS, false));
    // Still, but still travelling: a bus stop is not a new desk.
    assert(!settledRetryDue(true, true, true, UINT32_MAX, true));
  }

  // Travel quiet (A49). Driven at the IMU's 40 ms poll, as the loop drives it.
  {
    struct Run {
      TravelState state;
      uint32_t now;
      bool everTravelled;
    };
    auto drive = [](Run r, uint32_t forMs, bool moving, bool enabled = true,
                    bool sensor = true, bool session = false) {
      for (uint32_t t = 0; t < forMs; t += 40) {
        r.state = travelStep(r.state, enabled, sensor, session, moving, r.now);
        r.everTravelled = r.everTravelled || r.state.travelling;
        r.now += 40;
      }
      return r;
    };
    const Run fresh{TRAVEL_IDLE, 1000, false};

    // A knock: a 40 ms spike, then the desk.
    Run knock = drive(drive(fresh, 40, true), 120000, false);
    assert(!knock.everTravelled && !knock.state.inRun);

    // A desk move: picked up, carried a few seconds, set down. Not travel, and
    // the run it began is forgotten once the gap has passed.
    Run desk = drive(drive(fresh, 4000, true), 120000, false);
    assert(!desk.everTravelled && !desk.state.inRun);

    // Fidgeting on one desk: five seconds in the hand every twenty, for ten
    // minutes. Each rest is a full gap, so no run reaches a minute.
    Run fidget = fresh;
    for (int i = 0; i < 30; ++i) {
      fidget = drive(drive(fidget, 5000, true), 15000, false);
    }
    assert(!fidget.everTravelled);

    // Exactly a minute of movement is not yet more than a minute; past it is.
    Run edge = drive(fresh, TRAVEL_AFTER_MS, true);
    assert(!edge.state.travelling);
    edge = drive(edge, 80, true);
    assert(edge.state.travelling);

    // A commute. A walk to the stop with the gyro's short dead points in it...
    Run commute = fresh;
    for (int i = 0; i < 20; ++i) {
      commute = drive(drive(commute, 8000, true), 2000, false);
    }
    assert(commute.state.travelling);
    // ...a bus that stops for forty seconds at a time...
    for (int i = 0; i < 20; ++i) {
      commute = drive(drive(commute, 20000, true), 40000, false);
      assert(commute.state.travelling);
    }
    // ...a walk from the last stop, and arrival. Fifty-nine seconds on the
    // desk is still the journey; a minute ends it, and with it the hold on the
    // glass and the radio.
    commute = drive(commute, 30000, true);
    commute = drive(commute, 59000, false);
    assert(commute.state.travelling);
    assert(!settledRetryDue(true, true, true, UINT32_MAX,
                            commute.state.travelling));
    commute = drive(commute, 1040, false);
    assert(!commute.state.travelling && !commute.state.inRun);
    assert(settledRetryDue(true, true, true, UINT32_MAX,
                           commute.state.travelling));

    // A session opened mid-journey ends the travel at once; its own movement
    // rules apply from there, and the run does not resume when it closes.
    Run session = drive(fresh, 70000, true);
    assert(session.state.travelling);
    session = drive(session, 40, true, true, true, true);
    assert(!session.state.travelling && !session.state.inRun);
    session = drive(session, 30000, true);
    assert(!session.state.travelling);

    // Off, or no IMU (moving reads true for ever there): never travelling.
    assert(!drive(fresh, 300000, true, false).everTravelled);
    assert(!drive(fresh, 300000, true, true, false).everTravelled);

    // Across the millis() rollover.
    Run wrap{TRAVEL_IDLE, UINT32_MAX - 30000, false};
    wrap = drive(wrap, 70000, true);
    assert(wrap.state.travelling && wrap.now < 60000);
    wrap = drive(wrap, TRAVEL_REST_MS + 40, false);
    assert(!wrap.state.travelling);
  }

  // Why it is offline (N6).
  {
    assert(disconnectCause(0) == DisconnectCause::None);
    assert(disconnectCause(201) == DisconnectCause::NotFound);
    assert(disconnectCause(211) == DisconnectCause::NotFound);
    // A wrong WPA2 passphrase and a weak signal both end in a handshake that
    // never finishes; only AUTH_FAIL is the network saying no.
    assert(disconnectCause(202) == DisconnectCause::Refused);
    for (uint8_t reason : {2, 15, 16, 204}) {
      assert(disconnectCause(reason) == DisconnectCause::NoHandshake);
    }
    assert(disconnectWasRefusal(DisconnectCause::Refused));
    assert(disconnectWasRefusal(DisconnectCause::NoHandshake));
    assert(!disconnectWasRefusal(DisconnectCause::NotFound));
    assert(!disconnectWasRefusal(DisconnectCause::Lost));
    assert(strcmp(disconnectCauseShort(DisconnectCause::Refused), "Password refused") == 0);
    assert(strcmp(disconnectCauseShort(DisconnectCause::NoHandshake),
                  "Password or signal") == 0);
    assert(strstr(disconnectCauseText(DisconnectCause::NoHandshake), "signal"));
    assert(disconnectCause(200) == DisconnectCause::Lost);
    assert(disconnectCause(8) == DisconnectCause::Left);
    assert(disconnectCause(99) == DisconnectCause::Other);
    assert(strlen(disconnectCauseText(DisconnectCause::None)) == 0);
    assert(strlen(disconnectCauseText(DisconnectCause::Refused)) > 0);
    assert(strcmp(disconnectCauseShort(DisconnectCause::NotFound), "Network not found") == 0);
  }

  // The saved networks wait while the setup network is wanted.
  {
    assert(homeRetryAllowed(false, false));
    assert(!homeRetryAllowed(false, true));
    assert(!homeRetryAllowed(true, false));
    assert(!homeRetryAllowed(true, true));
  }

  // A setup network of its own (N5). The web address stays pomocube.local.
  {
    const uint8_t mac[6] = {0x24, 0x58, 0x7C, 0xA1, 0x0B, 0xE2};
    char suffix[CUBE_SUFFIX_SIZE];
    cubeNameSuffix(mac, suffix, sizeof(suffix));
    assert(strcmp(suffix, "0BE2") == 0);
    char ssid[CUBE_SETUP_SSID_SIZE];
    cubeSetupSsid(suffix, ssid, sizeof(ssid));
    assert(strcmp(ssid, "POMO-CUBE-0BE2") == 0);
    char text[MAC_TEXT_SIZE];
    macText(mac, text, sizeof(text));
    assert(strcmp(text, "24:58:7C:A1:0B:E2") == 0);
    cubeNameSuffix(nullptr, suffix, sizeof(suffix));
    assert(suffix[0] == '\0');
  }

  // /control tells the truth (W5): the verdict is the glass's own answer.
  {
    RemoteGlass glass{};
    glass.timer = RemoteTimer::Running;
    glass.sessionActive = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Accept);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::NotPaused);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Accept);
    // Someone is at the cube: nothing acts behind them.
    glass.menuOpen = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::MenuOpen);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::MenuOpen);
    glass.menuOpen = false;
    // A question about this very timer is the owner's to answer.
    glass.asking = true;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Asking);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Asking);
    glass.asking = false;
    glass.timer = RemoteTimer::Paused;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::AlreadyPaused);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::Accept);
    glass.timer = RemoteTimer::Moving;
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::Moving);
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::AlreadyPaused);
    glass.timer = RemoteTimer::Starting;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Starting);
    glass.timer = RemoteTimer::Finished;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::NothingRunning);
    assert(remoteVerdict(RemoteVerb::Resume, glass) == RemoteVerdict::NothingRunning);
    // A finished Pomodoro still has a session to close from afar.
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::Accept);
    glass.timer = RemoteTimer::None;
    glass.sessionActive = false;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::NothingRunning);
    assert(remoteVerdict(RemoteVerb::End, glass) == RemoteVerdict::NoSession);
    // Every refusal has a machine word and a sentence.
    for (uint8_t v = 0; v <= static_cast<uint8_t>(RemoteVerdict::OtherFace); ++v) {
      const RemoteVerdict verdict = static_cast<RemoteVerdict>(v);
      assert(strlen(remoteVerdictCode(verdict)) > 0);
      assert(strlen(remoteVerdictText(verdict)) > 0);
      assert(strchr(remoteVerdictCode(verdict), ' ') == nullptr);
    }
    assert(strcmp(remoteVerdictCode(RemoteVerdict::MenuOpen), "menu-open") == 0);
  }

  // /control start (A01): an established timer on the side the cube rests on,
  // refused with a reason whenever the glass could not start it itself.
  {
    RemoteGlass glass{};
    glass.restingSide = 2;
    glass.enabledSides = 0x0F;
    // Standby on side 2: the one plain yes.
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Accept);
    // Another side is refused, not started under the wrong face.
    assert(remoteVerdict(RemoteVerb::Start, glass, 1) == RemoteVerdict::OtherFace);
    // The finished screens wait on the owner and a start answers them, as a
    // turn would.
    glass.sessionActive = true;
    glass.timer = RemoteTimer::Finished;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Accept);
    // A question on the glass is the owner's, and so is the menu.
    glass.asking = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Asking);
    glass.asking = false;
    glass.menuOpen = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::MenuOpen);
    glass.menuOpen = false;
    // Moving: in the hand with nothing held, and in a movement pause.
    glass.restingSide = 0;
    glass.timer = RemoteTimer::None;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Moving);
    glass.restingSide = 2;
    glass.timer = RemoteTimer::Moving;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Moving);
    // A running or held timer is never switched from afar.
    glass.timer = RemoteTimer::Running;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::TimerRunning);
    glass.timer = RemoteTimer::Paused;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::TimerRunning);
    glass.timer = RemoteTimer::Starting;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::Starting);
    glass.timer = RemoteTimer::None;
    // A disabled side, and anything that is not an activity side.
    glass.enabledSides = 0x0D;  // side 2 off
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::SideDisabled);
    glass.enabledSides = 0x0F;
    assert(remoteVerdict(RemoteVerb::Start, glass, 0) == RemoteVerdict::SideDisabled);
    assert(remoteVerdict(RemoteVerb::Start, glass, 5) == RemoteVerdict::SideDisabled);
    // The battery at its cut-off: the guard would close it within the minute.
    glass.batteryCutOff = true;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::BatteryLow);
    glass.batteryCutOff = false;
    // Setup, calibration or sleep on the glass.
    glass.ready = false;
    assert(remoteVerdict(RemoteVerb::Start, glass, 2) == RemoteVerdict::NotReady);
    glass.ready = true;
    // The other verbs read none of start's fields.
    glass.restingSide = 0;
    glass.enabledSides = 0;
    glass.batteryCutOff = true;
    glass.timer = RemoteTimer::Running;
    assert(remoteVerdict(RemoteVerb::Pause, glass) == RemoteVerdict::Accept);
    assert(strcmp(remoteVerdictCode(RemoteVerdict::OtherFace), "other-face") == 0);
    assert(strcmp(remoteVerdictCode(RemoteVerdict::BatteryLow), "battery-low") == 0);
  }

  // PIN back-off (P1): three free tries, then doubling to a five-minute cap,
  // and forgotten after a day of quiet.
  {
    assert(pinBackoffMs(0) == 0);
    assert(pinBackoffMs(PIN_FREE_TRIES) == 0);
    assert(pinBackoffMs(PIN_FREE_TRIES + 1) == 2000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 2) == 4000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 8) == 256000);
    assert(pinBackoffMs(PIN_FREE_TRIES + 9) == PIN_BACKOFF_CAP_MS);
    assert(pinBackoffMs(60000) == PIN_BACKOFF_CAP_MS);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES, 0) == 0);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES + 1, 500) == 1500);
    assert(pinWaitRemainingMs(PIN_FREE_TRIES + 1, 2000) == 0);
    assert(pinWaitRemainingMs(60000, 1000) == PIN_BACKOFF_CAP_MS - 1000);
    assert(pinFailuresAfterQuiet(9, PIN_FAILURES_FORGOTTEN_MS - 1) == 9);
    assert(pinFailuresAfterQuiet(9, PIN_FAILURES_FORGOTTEN_MS) == 0);
    // The PIN comparison takes the same path for every wrong guess.
    assert(pinEquals("123456", "123456"));
    assert(!pinEquals("123457", "123456"));
    assert(!pinEquals("12345", "123456"));
    assert(!pinEquals("", ""));
    // Seconds as the sign-in page says them: never "0 seconds".
    assert(pinWaitSecondsText(1) == 1);
    assert(pinWaitSecondsText(1500) == 2);
    assert(pinWaitSecondsText(0) == 0);
  }

  // Session ages (stress test 5): no clock at sign-in, a clock stepped back.
  {
    const uint32_t day = 86400UL;
    const uint32_t max = 30UL * day;
    assert(sessionAge(0, 0, max) == SessionAge::Undated);
    assert(sessionAge(1000, 0, max) == SessionAge::Fresh);  // no clock now
    assert(sessionAge(0, 1700000000UL, max) == SessionAge::Undated);
    assert(sessionAge(1700000000UL, 1700000000UL + max, max) == SessionAge::Fresh);
    assert(sessionAge(1700000000UL, 1700000000UL + max + 1, max) == SessionAge::Expired);
    // Stepped backwards: not wrapped into an enormous age.
    assert(sessionAge(1700000000UL, 1600000000UL, max) == SessionAge::Ahead);
    assert(sessionAccepted(SessionAge::Undated));
    assert(sessionAccepted(SessionAge::Ahead));
    assert(sessionAccepted(SessionAge::Fresh));
    assert(!sessionAccepted(SessionAge::Expired));
    // Undated and ahead are re-dated from the clock once there is one.
    assert(sessionRedated(0, 1700000000UL) == 1700000000UL);
    assert(sessionRedated(1800000000UL, 1700000000UL) == 1700000000UL);
    assert(sessionRedated(1600000000UL, 1700000000UL) == 1600000000UL);
    assert(sessionRedated(0, 0) == 0);
  }

  // Login takes a free slot first, then the oldest (stress test 5).
  {
    bool used[4] = {true, false, true, false};
    uint32_t issued[4] = {500, 0, 400, 0};
    assert(chooseSessionSlot(used, issued, 4, 2) == 3);  // free, from next
    assert(chooseSessionSlot(used, issued, 4, 0) == 1);
    bool full[4] = {true, true, true, true};
    uint32_t ages[4] = {500, 300, 400, 600};
    assert(chooseSessionSlot(full, ages, 4, 0) == 1);   // oldest
    uint32_t undated[4] = {500, 300, 0, 600};
    assert(chooseSessionSlot(full, undated, 4, 0) == 2);  // undated is oldest
    uint32_t none[4] = {0, 0, 0, 0};
    assert(chooseSessionSlot(full, none, 4, 3) == 3);   // ties: round robin
  }

  // A browser's name from its user agent, for the signed-in list (P3).
  {
    char label[BROWSER_LABEL_SIZE];
    browserLabel("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Safari/537.36",
                 label, sizeof(label));
    assert(strcmp(label, "Chrome on Windows") == 0);
    browserLabel("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Safari/537.36 Edg/120.0",
                 label, sizeof(label));
    assert(strcmp(label, "Edge on Windows") == 0);
    browserLabel("Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) "
                 "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 "
                 "Mobile/15E148 Safari/604.1",
                 label, sizeof(label));
    assert(strcmp(label, "Safari on iPhone") == 0);
    browserLabel("Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 "
                 "(KHTML, like Gecko) Chrome/120.0 Mobile Safari/537.36",
                 label, sizeof(label));
    assert(strcmp(label, "Chrome on Android") == 0);
    browserLabel("Mozilla/5.0 (Macintosh; Intel Mac OS X 14.1; rv:121.0) "
                 "Gecko/20100101 Firefox/121.0",
                 label, sizeof(label));
    assert(strcmp(label, "Firefox on Mac") == 0);
    browserLabel("curl/8.4.0", label, sizeof(label));
    assert(strcmp(label, "A browser") == 0);
    browserLabel(nullptr, label, sizeof(label));
    assert(strcmp(label, "A browser") == 0);
    // Whatever the header claims, the label is one of the fixed words.
    browserLabel("<script>Firefox</script>", label, sizeof(label));
    assert(strchr(label, '<') == nullptr);
  }

  // A POST is refused when another site's page sent it, and let through from
  // the cube's own pages, whatever name the owner reached it by, and from
  // programs that send no Origin at all.
  {
    assert(postOriginAllowed("http://pomocube.local", "pomocube.local"));
    assert(postOriginAllowed("http://192.168.1.50", "192.168.1.50"));
    assert(postOriginAllowed("http://192.168.4.1", "192.168.4.1"));
    assert(postOriginAllowed("http://PomoCube.local", "pomocube.local"));
    assert(postOriginAllowed("http://192.168.1.50:8080", "192.168.1.50:8080"));
    assert(postOriginAllowed(nullptr, "pomocube.local"));
    assert(postOriginAllowed("", "pomocube.local"));
    assert(!postOriginAllowed("https://evil.example", "pomocube.local"));
    assert(!postOriginAllowed("http://pomocube.local.evil.example", "pomocube.local"));
    assert(!postOriginAllowed("http://192.168.1.50", "192.168.1.5"));
    assert(!postOriginAllowed("http://192.168.1.50:8080", "192.168.1.50"));
    assert(!postOriginAllowed("null", "pomocube.local"));
    assert(!postOriginAllowed("chrome-extension://abc", "pomocube.local"));
    assert(!postOriginAllowed("http://pomocube.local", ""));
  }

  // The stylesheet key: the published FNV-1a vectors, and one byte moves it.
  {
    assert(fnv1a32("", 0) == 0x811C9DC5UL);
    assert(fnv1a32("a", 1) == 0xE40C292CUL);
    assert(fnv1a32("foobar", 6) == 0xBF9CF968UL);
    assert(fnv1a32("a{}", 3) != fnv1a32("b{}", 3));
  }
}
