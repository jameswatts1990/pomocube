#pragma once

#include <Arduino.h>
#include "CoreLogic.h"

// Waveshare ESP32-S3-Touch-LCD-1.28 hardware.
constexpr uint8_t PIN_LCD_BL = 2;
constexpr uint8_t PIN_LCD_DC = 8;
constexpr uint8_t PIN_LCD_CS = 9;
constexpr uint8_t PIN_LCD_SCLK = 10;
constexpr uint8_t PIN_LCD_MOSI = 11;
constexpr uint8_t PIN_LCD_MISO = 12;
constexpr uint8_t PIN_LCD_RST = 14;
constexpr uint8_t PIN_TOUCH_INT = 5;
constexpr uint8_t PIN_I2C_SDA = 6;
constexpr uint8_t PIN_I2C_SCL = 7;
constexpr uint8_t PIN_TOUCH_RST = 13;
constexpr uint8_t PIN_BATTERY_ADC = 1;
// External passive buzzer through 220 ohm, on one of the six GPIOs Waveshare
// bring out on the SH1.0 header. Not a strapping pin, and unused on the board.
constexpr uint8_t PIN_BUZZER = 15;

constexpr uint8_t CST816S_ADDRESS = 0x15;
constexpr uint8_t QMI8658_ADDRESS_HIGH = 0x6B;
constexpr uint8_t QMI8658_ADDRESS_LOW = 0x6A;

// Local RGB565 values avoid Arduino_GFX colour-name API changes.
constexpr uint16_t C_BLACK = 0x0000;
constexpr uint16_t C_WHITE = 0xFFFF;
constexpr uint16_t C_RED = 0xF800;
constexpr uint16_t C_ORANGE = 0xFD20;
constexpr uint16_t C_YELLOW = 0xFFE0;
constexpr uint16_t C_GREEN = 0x07E0;
constexpr uint16_t C_CYAN = 0x07FF;
constexpr uint16_t C_BLUE = 0x001F;
constexpr uint16_t C_PURPLE = 0x8010;
constexpr uint16_t C_DARK_GREY = 0x4208;
constexpr uint16_t C_MID_GREY = 0x7BEF;
constexpr uint16_t C_LIGHT_GREY = 0xC618;

enum class DeviceState : uint8_t {
  BootSetup,
  Calibrating,
  ClockStandby,
  StartSessionConfirmation,
  ProvisionalActivity,
  ActivePomodoro,
  ActiveOpenEndedTimer,
  MovingPaused,
  ManualPaused,
  TimerEnded,
  PomodoroComplete,
  BreakDurationSelection,
  ActiveBreak,
  BreakComplete,
  // The clock, revealed over a timer that is still running. It sits beside
  // DeviceMenu because it is the same kind of thing: a face standing in front
  // of a timer rather than a state of the timer itself, which is why both
  // resolve through effectiveState() to the screen underneath them.
  TimerGlance,
  // "End this session?", raised by the swipe up from the bottom of the glass.
  // The third of those faces, and the only one that can act on the timer
  // underneath it - which is why it is the only one that carries what that
  // action would cost. The timer keeps running behind it, so declining is free.
  EndSessionConfirmation,
  // What a session the owner has just ended added up to: the tracked work and
  // the wall time it stood open, for SESSION_SUMMARY_MS or until a tap or a
  // turn, then the clock. It is standby in all but its face - no session is
  // open, and a turn from here starts one exactly as from the clock.
  SessionSummary,
  // A screen shown on request rather than reached: from a help card's Show
  // on the cube, or setup's practice asking for the finish a Pomodoro takes
  // twenty-five minutes to reach. Only ever over the clock, with no session
  // open (previewVerdict()), for SCREEN_PREVIEW_MS or until a tap or a turn;
  // like the summary it is standby in all but its face. Which screen is
  // previewScreen_ in AppController.
  ScreenPreview,
  // A life-support reminder: the fourth face that stands in front of a running
  // timer, and the only one the cube raises and retires by itself. It holds the
  // glass for one pulse and hands it back, so it resolves through
  // effectiveState() like the other three and the count never notices it.
  LifeSupportReminder,
  // "Still on Writing?", raised over an open-ended timer that has seen no touch
  // and no movement for the owner's idle-guard interval. A fifth face over the
  // timer, resolved through effectiveState() like the others; the timer runs on
  // behind it, and an unanswered question closes the timer at the moment it was
  // asked, so the wait is never counted.
  IdleGuardPrompt,
  DeviceMenu,
  // The menu's long press, still held past SLEEP_HOLD_GRACE_MS: the ring
  // becomes a three-second timer filling from twelve. It is the
  // menu in everything but its face and its ways out - effectiveState() looks
  // through it the same way - and only DeviceMenu enters it. Lift early, move
  // or turn the cube and it hands the glass back to the menu unchanged; lift
  // once the ring is full and any running session is ended and the cube
  // sleeps. See AppController::updateSleepHold().
  SleepHold,
  DimStandby,
  // The glass dark and the panel asleep, with the cube itself awake: on the
  // network, counting nothing, and listening for a touch, a lift or a turn.
  // It is the short off, before deep sleep's long one: it never leaves the
  // loop, so the web app stays reachable and a wake costs no reboot. It stands
  // in front of whatever screen went dark (screenOffReturnState_), which is
  // the screen a wake brings back.
  ScreenOff,
  DeepSleep,
  // "Pick a side": a session Start has just opened, waiting for the cube to be
  // set down on the side it should time (sidePickStep() in CoreLogic.h). Last
  // in the list rather than beside the start question, so the numbers the
  // diagnostic record already holds keep naming the screens they named.
  ChoosingSide
};

// The screen's name for the serial log, the report and the diagnostic record of
// where a stopped cube was (DiagnosticLog), which reads it from a stored number.
constexpr uint8_t DEVICE_STATE_COUNT = static_cast<uint8_t>(DeviceState::ChoosingSide) + 1;
static_assert(DEVICE_STATE_COUNT <= 64, "the diagnostic record keeps six bits");
inline const char* deviceStateName(DeviceState state) {
  switch (state) {
    case DeviceState::BootSetup: return "boot/setup";
    case DeviceState::Calibrating: return "web calibration";
    case DeviceState::ClockStandby: return "clock standby";
    case DeviceState::StartSessionConfirmation: return "start-session confirmation";
    case DeviceState::ProvisionalActivity: return "provisional activity";
    case DeviceState::ActivePomodoro: return "active Pomodoro";
    case DeviceState::ActiveOpenEndedTimer: return "active open-ended timer";
    case DeviceState::MovingPaused: return "moving/paused";
    case DeviceState::ManualPaused: return "paused by tap";
    case DeviceState::TimerEnded: return "timer ended";
    case DeviceState::PomodoroComplete: return "Pomodoro complete";
    case DeviceState::BreakDurationSelection: return "break-duration selection";
    case DeviceState::ActiveBreak: return "active break";
    case DeviceState::BreakComplete: return "break complete";
    case DeviceState::TimerGlance: return "timer glance";
    case DeviceState::EndSessionConfirmation: return "end-session confirmation";
    case DeviceState::SessionSummary: return "session summary";
    case DeviceState::ScreenPreview: return "screen preview";
    case DeviceState::LifeSupportReminder: return "life-support reminder";
    case DeviceState::IdleGuardPrompt: return "idle guard";
    case DeviceState::DeviceMenu: return "device menu";
    case DeviceState::SleepHold: return "sleep hold";
    case DeviceState::DimStandby: return "dim standby";
    case DeviceState::ScreenOff: return "screen off";
    case DeviceState::ChoosingSide: return "choosing a side";
    case DeviceState::DeepSleep: return "deep sleep";
  }
  return "unknown";
}
inline const char* deviceStateName(uint8_t state) {
  return state < DEVICE_STATE_COUNT ? deviceStateName(static_cast<DeviceState>(state))
                                    : "unknown";
}

enum class SessionKind : uint8_t { Work, Break };

// What DeviceState::ScreenPreview draws: the help page's screen cards that
// can be shown without a session behind them. Each is the real render
// function, fed side 1's name and colour and the figures the help page uses.
enum class PreviewScreen : uint8_t {
  None,
  Finish,   // Pomodoro complete, in side 1's colour
  Breaks,   // the break selector's presets
  Summary,  // Session ended: 1h 42m in a 2h 5m session
};

// Why a calibration capture was refused, so both the screen and the web page
// can say which part of the side numbering was contradicted.
enum class SideCapture : uint8_t {
  Saved,
  UnknownSide,   // Not one of the five calibrated sides.
  WantsWall,     // Sides 1-4 are the walls around the glass.
  WantsBase,     // Side 5 is the base behind the glass.
  AxisInUse,     // Another side already answers to this orientation.
  StorageFailed  // Measured fine, but NVS refused the write.
};

// What the open web calibration panel is asking for, read by the screen so
// the cube in the owner's hands and the page in front of them name the same
// side at the same moment. side is 0 when no panel is polling; resultSide is
// the capture just attempted, held only long enough to show a confirmation.
struct CalibrationPrompt {
  uint8_t side = 0;
  uint8_t resultSide = 0;
  bool resultSaved = false;
  // How far through the hold that captures it by itself, 0 to 1, and whether
  // the face down is one another side has already taken.
  float held = 0.0f;
  bool taken = false;
};

// What a setup page is choosing, for the glass to show while it is chosen:
// a side as it would run, before anything is saved. Steps 3 and 4 send it as
// the owner picks a kind of timer or types a side's name. side is 0 when no
// page has sent one lately (SETUP_PREVIEW_MS).
struct SetupPreview {
  uint8_t side = 0;
  // The setup step that sent it, 3 or 4: the glass keeps it while the browser
  // is still on that step, and goes back to the step face when it leaves.
  uint8_t step = 0;
  bool pomodoro = true;
  uint16_t workMinutes = 25;
  uint16_t colour = 0;
  char name[25] = {0};
  // When this side and kind first went up, so the animation starts from its
  // beginning when the choice changes and not when a letter is typed.
  uint32_t startedAt = 0;
};

// ActivityConfig, LifeSupportConfig and DeviceConfig, the stored record, are
// in CoreSettings.h, where the host tests can read them.

// The appearance the palette is drawn in, from the stored mode.
inline bool appearanceDark(const DeviceConfig& c) {
  return appearanceDark(c.ext.appearanceMode);
}

// The four saved networks by slot, 1..NETWORK_SLOTS. Networks 1 and 2 sit in
// the record itself and 3 and 4 in its extended block. Every loop over the
// networks goes through these, so nothing else has to know the record is split.
inline char* networkSsid(DeviceConfig& c, uint8_t slot) {
  return slot == 1 ? c.wifiSsid
         : slot == 2 ? c.wifiSsid2
         : slot == 3 ? c.ext.wifiSsid3
                     : c.ext.wifiSsid4;
}
inline char* networkPassword(DeviceConfig& c, uint8_t slot) {
  return slot == 1 ? c.wifiPassword
         : slot == 2 ? c.wifiPassword2
         : slot == 3 ? c.ext.wifiPassword3
                     : c.ext.wifiPassword4;
}
inline const char* networkSsid(const DeviceConfig& c, uint8_t slot) {
  return networkSsid(const_cast<DeviceConfig&>(c), slot);
}
inline const char* networkPassword(const DeviceConfig& c, uint8_t slot) {
  return networkPassword(const_cast<DeviceConfig&>(c), slot);
}
// Every array in the record is sized from the same two constants.
static_assert(sizeof(DeviceConfig::wifiSsid) == SSID_SIZE &&
                  sizeof(DeviceConfig::wifiSsid2) == SSID_SIZE,
              "networks 1 and 2 are sized as 3 and 4 are");
static_assert(sizeof(DeviceConfig::wifiPassword) == WIFI_PASSWORD_SIZE &&
                  sizeof(DeviceConfig::wifiPassword2) == WIFI_PASSWORD_SIZE,
              "networks 1 and 2 are sized as 3 and 4 are");

// The bridge between the stored record and the named groups in CoreLogic.h.
// CoreLogic.h cannot see DeviceConfig - this file includes it rather than the
// other way round, and the host tests compile it with no Arduino at all - so
// the conversion lives here, where both are in scope. Nothing below is stored:
// a preset is read off the fields on the way out and written into them on the
// way in, which is what keeps it out of the schema entirely.
inline PowerSettings powerSettingsOf(const DeviceConfig& c) {
  return PowerSettings{c.activeBrightness,
                       c.standbyBrightness,
                       c.timerBrightness,
                       static_cast<uint16_t>(c.timerDimAfterSeconds),
                       c.dimAfterSeconds,
                       c.screenOffAfterSeconds,
                       c.deepSleepAfterSeconds};
}

// deepSleepEnabled is not written here, and that is deliberate: see the note on
// POWER_PRESETS. Picking the battery end of a list may not take the cube off
// the network, nor picking the bright end put it back on.
inline void applyPowerSettings(DeviceConfig& c, const PowerSettings& values) {
  c.activeBrightness = values.activeBrightness;
  c.standbyBrightness = values.standbyBrightness;
  c.timerBrightness = values.timerBrightness;
  c.timerDimAfterSeconds = values.timerDimAfterSeconds;
  c.dimAfterSeconds = values.dimAfterSeconds;
  c.screenOffAfterSeconds = values.screenOffAfterSeconds;
  c.deepSleepAfterSeconds = values.deepSleepAfterSeconds;
}

inline void applyPowerPreset(DeviceConfig& c, const PowerPreset& preset) {
  applyPowerSettings(c, preset.values);
}

inline DeskSettings deskSettingsOf(const DeviceConfig& c) {
  return DeskSettings{c.provisionalSeconds, c.stableOrientationMs};
}

inline void applyDeskPreset(DeviceConfig& c, const DeskPreset& preset) {
  c.provisionalSeconds = preset.values.provisionalSeconds;
  c.stableOrientationMs = preset.values.stableOrientationMs;
}

// The three product reminders only. The manual one keeps whatever interval the
// owner gave it - a cadence is the product's rhythm, not theirs.
inline uint8_t matchReminderCadenceOf(const DeviceConfig& c) {
  uint16_t minutes[LIFE_SUPPORT_FIXED_KINDS];
  for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
    minutes[kind] = c.lifeSupport[kind].intervalMinutes;
  }
  return matchReminderCadence(minutes);
}

inline void applyReminderCadence(DeviceConfig& c,
                                 const ReminderCadence& cadence) {
  for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
    c.lifeSupport[kind].intervalMinutes = cadence.intervalMinutes[kind];
  }
}

// One finger yields at most one of these, and the driver decides which: the tap
// on its first contact report, the long press or the swipe on a later one. They
// were three booleans, of which no combination but "exactly one" was ever legal
// and two - down and released - were never read at all. A single field makes the
// exclusion structural rather than a promise in a comment.
// SwipeLeft and SwipeRight are the middle band's pair. They are the only two
// that can both come from one band, because the views they move between sit
// either side of the one on the glass - the two rim gestures each have a single
// direction that means anything and refuse the other outright.
// MiddleUp and MiddleDown are the same band's upright pair, offered only on the
// Marks views, where they browse the ladder. They are not SwipeUp and SwipeDown:
// those name the rims, and a drag up the middle of a Marks view must never be
// read as the push that ends a session.
enum class TouchGesture : uint8_t {
  None,
  Tap,
  LongPress,
  SwipeDown,
  SwipeUp,
  SwipeLeft,
  SwipeRight,
  MiddleUp,
  MiddleDown,
  DoubleTap
};

struct TouchEvent {
  // A finger arrived on the glass on this report. The contact FACT, which is not
  // the same thing as an action: a press whose tap is being withheld to see
  // whether it becomes a swipe still reports the contact, because waking from
  // dim standby, the idle clocks and the long-press pairing all key off it
  // rather than off what the press eventually turns out to mean.
  bool pressed = false;
  // A contact that was reported as pressed ended without producing a tap: it
  // moved, or became a long press, or lifted after too long. Whatever was drawn
  // to acknowledge the press has to be taken back.
  bool cancelled = false;
  TouchGesture gesture = TouchGesture::None;
  // The point this report is about: where the finger landed for a tap, and the
  // point that qualified the gesture for a swipe.
  uint16_t x = 0;
  uint16_t y = 0;
  // When the finger that produced this event went down. A tap is delivered on
  // the lift, so the screen may have changed underneath it in between; a tap
  // whose press predates the screen on the glass was aimed at another one.
  uint32_t pressedAt = 0;
};

// A finger the driver is following across an armed band: past the slop, not
// yet lifted, not abandoned. The slide reads it every pass rather than through
// the event queue, because it wants where the finger IS, not each report it
// passed through on the way.
struct DragSample {
  bool active = false;
  SwipeEdge edge = SwipeEdge::None;
  int16_t originX = 0;
  int16_t originY = 0;
  int16_t x = 0;
  int16_t y = 0;
};

struct OrientationSample {
  bool sensorAvailable = false;
  bool moving = true;
  bool stable = false;
  uint8_t side = 0;
  int8_t dominantAxis = 0;
  float ax = 0;
  float ay = 0;
  float az = 0;
  float gyroDps = 0;
};

// What the gauge currently believes, held rather than measured on demand. Every
// field is the output of a filter that has been running since boot, so both
// surfaces quote one instant instead of each triggering its own ADC burst - the
// menu and the Settings card used to print a percentage and a voltage taken
// milliseconds apart, which could and did disagree with each other.
struct BatteryReading {
  // False until the first sample lands, which is one loop pass after boot. The
  // surfaces say so rather than printing a confident zero.
  bool valid = false;
  uint16_t millivolts = 0;
  uint8_t percent = 0;
  // Zero while the slope is still too short to mean anything. Rendered as
  // "estimating", never as no time left.
  uint16_t minutesRemaining = 0;
  // Inferred from the voltage alone; the board has no charge-status line. See
  // batteryChargingInferred() and the note in docs/HARDWARE_NOTES.md.
  bool charging = false;
  // What the time left was worked out from, and at what rate - hundredths of
  // a point an hour - for the browser's Device card. measuredMinutes is the
  // span the measured slope covers, zero until there is one.
  BatteryEstimateSource source = BatteryEstimateSource::None;
  uint16_t drainCentiPerHour = 0;
  uint16_t measuredMinutes = 0;
};

struct SessionRecord {
  uint32_t focusSessionId;
  uint32_t id;
  char activityName[25];
  uint8_t side;
  time_t startTimestamp;
  time_t endTimestamp;
  uint32_t durationSeconds;
  SessionKind kind;
  bool pomodoro;
  // A +5 taken instead of the break: a countdown, but not a Pomodoro, so it
  // is written as its own mode and no tally counts it as one (D3).
  bool extension;
  // How it closed. "Completed" is a countdown that reached its target; an
  // owner's own choices (switched, ended, kept) are kept apart from what the
  // cube decided for them (interrupted), because a timesheet reads
  // "interrupted" as something having gone wrong (D4).
  TimerOutcome outcome;
  // Closed by the idle guard with nobody there to answer "Still on?". The
  // minutes up to the last sighting are kept, but nobody confirmed them.
  bool unconfirmed;
  // The zone the start fell in, in minutes east of UTC. Filled by the store
  // from the zone installed at the moment of writing unless offsetKnown says
  // the caller already has it (a recovered checkpoint carries its own), and
  // left off the line altogether when offsetOmit says nobody can vouch for it.
  int16_t utcOffsetMinutes;
  bool offsetKnown;
  bool offsetOmit;
};

// The open focus session and the timer inside it, as they stood at the last
// checkpoint. A timer is otherwise written only when it closes, so a flat
// battery, a brown-out, a watchdog reset or Restart lost the whole of a running
// timer and its session with no record at all. Boot closes whatever this holds
// as interrupted, at the moment it was last saved: what the cube cannot vouch
// for after that moment is not counted.
//
// It carries the extension flag and the zone, so a timer recovered at boot is
// written as what it was and on the day it fell, before the zone is known.
struct TimerCheckpoint {
  uint32_t magic;
  uint32_t focusSessionId;
  time_t focusStartTimestamp;
  uint32_t focusElapsedSeconds;
  time_t savedAt;
  bool timerValid;
  SessionKind kind;
  bool pomodoro;
  uint8_t side;
  char activityName[25];
  time_t timerStartTimestamp;
  uint32_t trackedMs;
  bool extension;
  bool offsetKnown;
  int16_t utcOffsetMinutes;
};

// "PKC2". A checkpoint with any other magic or size is not read.
constexpr uint32_t TIMER_CHECKPOINT_MAGIC = 0x504B4332;

struct FocusSessionRecord {
  uint32_t id;
  time_t startTimestamp;
  time_t endTimestamp;
  uint32_t durationSeconds;
  bool automatic;
  // Recovered at boot, when the zone may not be installed yet: written without
  // one rather than with a guess.
  bool offsetOmit;
};
