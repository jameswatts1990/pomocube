#pragma once

// Settings: the stored record (schema 22), the fields with their defaults and
// validation, and the named groups (presets) the configuration offers.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreReminders.h"

// ---------------------------------------------------------------------------
// The extended settings: the fields whose defaults and checks are host-tested
// ---------------------------------------------------------------------------
// Kept as one struct inside DeviceConfig so that the defaults and the range
// checks are host-tested on the very type the cube stores. The rest of the
// record is validated by ConfigStore, which needs the palette and the random
// source.

// The order the saved networks are tried in. Last-success first tries
// lastJoinedNetwork before the rest, so a cube carried between home and office
// spends its first stage on the network it most likely sits beside. By slot
// stays on offer on the Device page for an owner who wants network 1 asked
// first every time.
constexpr uint8_t NETWORK_ORDER_BY_SLOT = 0;

constexpr uint8_t NETWORK_ORDER_LAST_SUCCESS = 1;

constexpr uint8_t NETWORK_SLOTS = 4;

constexpr uint8_t CLOCK_FORMAT_24H = 0;

constexpr uint8_t CLOCK_FORMAT_12H = 1;

constexpr uint8_t DATE_ORDER_DAY_MONTH = 0;

constexpr uint8_t DATE_ORDER_MONTH_DAY = 1;

constexpr uint8_t WEEK_START_MONDAY = 0;

constexpr uint8_t WEEK_START_SUNDAY = 1;

// Times of day are stored as minutes since local midnight, 0..1439. A window
// whose end is earlier than its start runs across midnight, which is the usual
// shape of quiet hours; reading it is the behaviour batch's business.
constexpr uint16_t MINUTES_PER_DAY = 24 * 60;

constexpr uint16_t QUIET_START_DEFAULT = 22 * 60;            // 22:00

constexpr uint16_t QUIET_END_DEFAULT = 7 * 60;               // 07:00

constexpr uint16_t WORKDAY_START_DEFAULT = 9 * 60;           // 09:00

constexpr uint16_t WORKDAY_END_DEFAULT = 17 * 60 + 30;       // 17:30

// The idle guard: zero is off, anything else is held to this range. The floor
// is low enough for the 15, 30 and 45 minute presets the form is to offer.
constexpr uint16_t IDLE_GUARD_MIN_MINUTES = 15;

constexpr uint16_t IDLE_GUARD_MAX_MINUTES = 480;

// ---- Schema 22's new fields. Stored, defaulted and range-checked now, with no
// control yet: later releases wire them up (ROADMAP_V2.md C1, C2, E2, E3, G2),
// so none of them needs a schema of its own.

// Rest days, one bit per weekday in struct tm's numbering: Sunday in bit 0,
// Saturday in bit 6. None on a new cube. Read from 1.7 (C1).
constexpr uint8_t REST_DAY_MASK_ALL = 0x7F;

// A weekly target per side, beside the daily one. The minutes are kept while a
// side's switch is off, so switching it on finds the figure it had. A week
// holds 10080 minutes. Read from 1.7 (C2).
constexpr uint16_t WEEKLY_TARGET_MIN_MINUTES = 30;
constexpr uint16_t WEEKLY_TARGET_MAX_MINUTES = 7 * 24 * 60;
constexpr uint16_t WEEKLY_TARGET_DEFAULT_MINUTES = 5 * 60;

// The appearance: light, dark, or following the time of day between the two
// hours below. Replaces the dark-appearance switch. Until 1.9 wires up Follow
// the time (E2), nothing sets it, and a record holding it is drawn dark - the
// new cube's appearance - rather than guessed from a clock.
constexpr uint8_t APPEARANCE_LIGHT = 0;
constexpr uint8_t APPEARANCE_DARK = 1;
constexpr uint8_t APPEARANCE_FOLLOW_TIME = 2;
constexpr uint16_t APPEARANCE_LIGHT_FROM_DEFAULT = 7 * 60;   // 07:00
constexpr uint16_t APPEARANCE_DARK_FROM_DEFAULT = 19 * 60;   // 19:00

// The stored choice alone, for a control that shows what was chosen: Follow
// the time reads as neither. What the glass is actually in is
// appearanceDarkAt(), below.
constexpr bool appearanceDark(uint8_t mode) { return mode == APPEARANCE_DARK; }

// The menu entry's value and its press: Light, Dark, then Follow the time.
// "By time" is the glass's word for the third, held to the width the menu row
// measures (check_layout.py).
inline const char* appearanceMenuValue(uint8_t mode) {
  return mode == APPEARANCE_LIGHT  ? "Light"
         : mode == APPEARANCE_DARK ? "Dark"
                                   : "By time";
}

constexpr uint8_t nextAppearanceMode(uint8_t mode) {
  return mode == APPEARANCE_LIGHT  ? APPEARANCE_DARK
         : mode == APPEARANCE_DARK ? APPEARANCE_FOLLOW_TIME
                                   : APPEARANCE_LIGHT;
}

// The appearance at a minute of the local day (1.9, E2). Follow the time is
// light from lightFrom until darkFrom and dark the rest of the day; either
// stretch may run across midnight. With no clock it is dark - the new cube's
// appearance, which the owner chose to wait in until the time is known - and
// so it is when both hours are the same, which describes no light stretch at
// all. The swap itself goes out under the ground dip on the glass, because it
// is a change of paper and ink (DESIGN.md 10).
constexpr bool appearanceDarkAt(uint8_t mode, int16_t minuteOfDay,
                                uint16_t lightFrom, uint16_t darkFrom) {
  return mode == APPEARANCE_LIGHT  ? false
         : mode != APPEARANCE_FOLLOW_TIME ? true
                                          : !dailyWindowNow(true, lightFrom,
                                                            darkFrom, minuteOfDay);
}

// Night brightness: between start and end every backlight level is scaled to
// this percentage. Off on a new cube. The floor keeps the lowest levels from
// scaling to nothing; whether they still read is a bench question (E3).
constexpr uint16_t NIGHT_START_DEFAULT = 22 * 60;            // 22:00
constexpr uint16_t NIGHT_END_DEFAULT = 7 * 60;               // 07:00
constexpr uint8_t NIGHT_SCALE_MIN_PERCENT = 10;
constexpr uint8_t NIGHT_SCALE_MAX_PERCENT = 90;
constexpr uint8_t NIGHT_SCALE_DEFAULT_PERCENT = 50;

// Night brightness (1.9, E3). Inside the window, with the clock known, every
// backlight level the cube sets is scaled - the timer's, standby's, a dim
// glass's and a finish's flashes alike, so a finish rises to a softer peak and
// its swing stays the same shape. Outside it, or with no clock, nothing
// changes: a cube that has lost its time keeps its daytime levels rather than
// guessing at the dark.
constexpr bool nightBrightnessNow(bool enabled, uint16_t start, uint16_t end,
                                  int16_t minuteOfDay) {
  return dailyWindowNow(enabled, start, end, minuteOfDay);
}

// A lit glass stays lit: scaling never takes a level the cube chose to show
// below NIGHT_LEVEL_FLOOR, and never raises one already under it. Zero - the
// backlight off - stays off. Whether the lowest levels still read is a bench
// question (HARDWARE_TEST_PLAN.md).
constexpr uint8_t NIGHT_LEVEL_FLOOR = 3;

constexpr uint8_t nightScaledLevel(uint8_t level, bool night, uint8_t percent) {
  return !night || level == 0 ? level
         : static_cast<uint16_t>(level) * percent / 100U >= NIGHT_LEVEL_FLOOR
             ? static_cast<uint8_t>(static_cast<uint16_t>(level) * percent / 100U)
         : level < NIGHT_LEVEL_FLOOR ? level
                                     : NIGHT_LEVEL_FLOOR;
}

constexpr uint16_t SSID_SIZE = 33;

constexpr uint16_t WIFI_PASSWORD_SIZE = 65;

struct ExtendedSettings {
  // Networks 3 and 4, tried after the two the cube already holds.
  char wifiSsid3[SSID_SIZE];
  char wifiPassword3[WIFI_PASSWORD_SIZE];
  char wifiSsid4[SSID_SIZE];
  char wifiPassword4[WIFI_PASSWORD_SIZE];
  uint8_t networkJoinOrder;
  // The slot (1..4) last joined, for last-success first; zero for none yet.
  uint8_t lastJoinedNetwork;
  uint8_t clockFormat;
  uint8_t dateOrder;
  uint8_t weekStart;
  // An unanswered finish dims rather than pulses inside this window. Does
  // nothing without a valid clock.
  bool quietHoursEnabled;
  uint16_t quietStartMinute;
  uint16_t quietEndMinute;
  // The once-a-minute finish pulse from the first minute rather than after
  // two quiet ones.
  bool insistentFinish;
  // Larger text on the glass, the running name included.
  bool largerText;
  // Screen off and no move-triggered network retry while the cube is carried
  // with no session open. On: it only ever darkens a screen nobody is reading.
  bool travelQuiet;
  // Life-support reminders counted on wall time from the standby clock, inside
  // working hours. Opt-in: it is the one mode that is not tracked work.
  bool remindOutsideSessions;
  uint16_t workdayStartMinute;
  uint16_t workdayEndMinute;
  // How long the screen break stands on the glass, apart from the other three,
  // so that twenty seconds of looking away can be twenty seconds. 3..60 s.
  uint16_t screenBreakShowSeconds;
  // ---- New in schema 22, with no control yet (see the constants above).
  uint8_t restDayMask;
  // One bit per activity side (sideFlag()), SET for a weekly target that is on.
  uint8_t weeklyTargetOnMask;
  uint16_t weeklyTargetMinutes[4];
  uint8_t appearanceMode;
  uint16_t lightFromMinute;
  uint16_t darkFromMinute;
  bool nightBrightnessEnabled;
  uint8_t nightScalePercent;
  uint16_t nightStartMinute;
  uint16_t nightEndMinute;
  // The Device page's notice of a newer release, asked by the browser and
  // never by the cube. On for a new cube (ROADMAP_V2.md Q5, the owner's
  // answer of 31 December 2026); a cube already set up keeps what it holds.
  // Read from 2.0.
  bool updateNotice;
};

// A stored bool held to 0 or 1. A corrupt record can hold any byte where a
// bool sits, and reading that byte as a bool is undefined, so it is read as a
// byte. Used for the fields that arrived with no control to rewrite them.
inline void holdStoredBool(bool& value) {
  uint8_t byte = 0;
  memcpy(&byte, &value, 1);
  value = byte != 0;
}

constexpr bool validMinuteOfDay(uint16_t minute) {
  return minute < MINUTES_PER_DAY;
}

// A time of day as an <input type='time'> posts it, "HH:MM" (seconds, if a
// browser adds them, are ignored), to minutes since midnight. That field's
// value is always 24-hour whatever the browser shows, so this never reads a
// 12-hour clock. Anything else - empty, out of range, stray text - answers
// fallback, so a malformed post leaves the stored time where it was.
inline uint16_t parseMinuteOfDay(const char* text, uint16_t fallback) {
  if (!text) return fallback;
  const char* p = text;
  int fields[2] = {0, 0};
  for (int f = 0; f < 2; ++f) {
    if (*p < '0' || *p > '9') return fallback;
    int value = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 3) {
      value = value * 10 + (*p - '0');
      ++p;
      ++digits;
    }
    if (digits != 2) return fallback;
    fields[f] = value;
    if (f == 0) {
      if (*p != ':') return fallback;
      ++p;
    }
  }
  if (*p != '\0' && *p != ':') return fallback;
  if (fields[0] > 23 || fields[1] > 59) return fallback;
  return static_cast<uint16_t>(fields[0] * 60 + fields[1]);
}

// The other direction, for the field's value attribute: always "HH:MM".
inline void formatMinuteOfDay(uint16_t minute, char* out, size_t size) {
  if (!out || size == 0) return;
  const uint16_t held = minute < MINUTES_PER_DAY ? minute : 0;
  snprintf(out, size, "%02u:%02u", static_cast<unsigned>(held / 60),
           static_cast<unsigned>(held % 60));
}

constexpr uint16_t heldIdleGuardMinutes(uint16_t minutes) {
  return minutes == 0                         ? 0
         : minutes < IDLE_GUARD_MIN_MINUTES   ? IDLE_GUARD_MIN_MINUTES
         : minutes > IDLE_GUARD_MAX_MINUTES   ? IDLE_GUARD_MAX_MINUTES
                                              : minutes;
}

constexpr uint16_t heldScreenBreakShowSeconds(uint32_t seconds) {
  return static_cast<uint16_t>(
      seconds < LIFE_SHOW_MIN_SECONDS   ? LIFE_SHOW_MIN_SECONDS
      : seconds > LIFE_SHOW_MAX_SECONDS ? LIFE_SHOW_MAX_SECONDS
                                        : seconds);
}

// Every field as a new cube receives it.
inline ExtendedSettings extendedSettingsFirstBoot() {
  ExtendedSettings s;
  memset(&s, 0, sizeof(s));
  s.networkJoinOrder = NETWORK_ORDER_LAST_SUCCESS;
  s.lastJoinedNetwork = 0;
  s.clockFormat = CLOCK_FORMAT_24H;
  s.dateOrder = DATE_ORDER_DAY_MONTH;
  s.weekStart = WEEK_START_MONDAY;
  s.quietHoursEnabled = false;
  s.quietStartMinute = QUIET_START_DEFAULT;
  s.quietEndMinute = QUIET_END_DEFAULT;
  s.insistentFinish = false;
  s.largerText = false;
  s.travelQuiet = true;
  s.remindOutsideSessions = false;
  s.workdayStartMinute = WORKDAY_START_DEFAULT;
  s.workdayEndMinute = WORKDAY_END_DEFAULT;
  s.screenBreakShowSeconds = LIFE_SHOW_DEFAULT_SECONDS;
  s.restDayMask = 0;
  s.weeklyTargetOnMask = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    s.weeklyTargetMinutes[i] = WEEKLY_TARGET_DEFAULT_MINUTES;
  }
  s.appearanceMode = APPEARANCE_DARK;
  s.lightFromMinute = APPEARANCE_LIGHT_FROM_DEFAULT;
  s.darkFromMinute = APPEARANCE_DARK_FROM_DEFAULT;
  s.nightBrightnessEnabled = false;
  s.nightScalePercent = NIGHT_SCALE_DEFAULT_PERCENT;
  s.nightStartMinute = NIGHT_START_DEFAULT;
  s.nightEndMinute = NIGHT_END_DEFAULT;
  s.updateNotice = true;
  return s;
}

// Run on every load and every save. A value out of range is a corrupt or
// half-written record rather than a choice, so it falls back to the field's
// default rather than to the nearest legal value - a quiet-hours start of
// 25:00 says nothing about which hour was meant.
inline void validateExtendedSettings(ExtendedSettings& s) {
  const ExtendedSettings d = extendedSettingsFirstBoot();
  s.wifiSsid3[sizeof(s.wifiSsid3) - 1] = '\0';
  s.wifiPassword3[sizeof(s.wifiPassword3) - 1] = '\0';
  s.wifiSsid4[sizeof(s.wifiSsid4) - 1] = '\0';
  s.wifiPassword4[sizeof(s.wifiPassword4) - 1] = '\0';
  if (s.networkJoinOrder > NETWORK_ORDER_LAST_SUCCESS) {
    s.networkJoinOrder = d.networkJoinOrder;
  }
  if (s.lastJoinedNetwork > NETWORK_SLOTS) s.lastJoinedNetwork = 0;
  if (s.clockFormat > CLOCK_FORMAT_12H) s.clockFormat = d.clockFormat;
  if (s.dateOrder > DATE_ORDER_MONTH_DAY) s.dateOrder = d.dateOrder;
  if (s.weekStart > WEEK_START_SUNDAY) s.weekStart = d.weekStart;
  if (!validMinuteOfDay(s.quietStartMinute)) {
    s.quietStartMinute = d.quietStartMinute;
  }
  if (!validMinuteOfDay(s.quietEndMinute)) s.quietEndMinute = d.quietEndMinute;
  if (!validMinuteOfDay(s.workdayStartMinute)) {
    s.workdayStartMinute = d.workdayStartMinute;
  }
  if (!validMinuteOfDay(s.workdayEndMinute)) {
    s.workdayEndMinute = d.workdayEndMinute;
  }
  s.screenBreakShowSeconds = heldScreenBreakShowSeconds(s.screenBreakShowSeconds);
  s.restDayMask &= REST_DAY_MASK_ALL;
  s.weeklyTargetOnMask &= 0x0FU;
  for (uint8_t i = 0; i < 4; ++i) {
    if (s.weeklyTargetMinutes[i] < WEEKLY_TARGET_MIN_MINUTES ||
        s.weeklyTargetMinutes[i] > WEEKLY_TARGET_MAX_MINUTES) {
      s.weeklyTargetMinutes[i] = d.weeklyTargetMinutes[i];
    }
  }
  if (s.appearanceMode > APPEARANCE_FOLLOW_TIME) s.appearanceMode = d.appearanceMode;
  if (!validMinuteOfDay(s.lightFromMinute)) s.lightFromMinute = d.lightFromMinute;
  if (!validMinuteOfDay(s.darkFromMinute)) s.darkFromMinute = d.darkFromMinute;
  if (s.nightScalePercent < NIGHT_SCALE_MIN_PERCENT ||
      s.nightScalePercent > NIGHT_SCALE_MAX_PERCENT) {
    s.nightScalePercent = d.nightScalePercent;
  }
  if (!validMinuteOfDay(s.nightStartMinute)) s.nightStartMinute = d.nightStartMinute;
  if (!validMinuteOfDay(s.nightEndMinute)) s.nightEndMinute = d.nightEndMinute;
  holdStoredBool(s.nightBrightnessEnabled);
  holdStoredBool(s.updateNotice);
}

// ---------------------------------------------------------------------------
// The stored record, schema 22
// ---------------------------------------------------------------------------
// One layout, written whole to NVS by ConfigStore. Schema 22 is the layout
// firmware 2.1.1 stores, and every later build reads it: an owner who updates
// keeps every setting (decided 1 January 2027; PRODUCT_GUIDELINES.md, Every
// format from 2.1.1 on is read). So a change to the layout is a new
// POMO_CONFIG_SCHEMA_VERSION and a step in loadStoredConfig() that carries a
// schema 22 record into it - the old layout frozen as a struct of its own,
// never edited again - and tests/core_logic/compat_test.cpp reads 2.1.1's own
// record to prove it.

struct ActivityConfig {
  char name[25];
  uint16_t colour;
  bool enabled;
  bool pomodoro;
  uint16_t workMinutes;
  uint16_t breakMinutes;
  uint16_t dailyTargetMinutes;
  uint8_t side;
};

// One life-support reminder, as stored. Only the two fields an owner can move
// for every kind are here: the three fixed reminders take their name and colour
// from the product (lifeSupportName() and lifeSupportColour()), and storing
// those would be storing four copies of a constant that could then disagree
// with it. The manual reminder's name and colour sit in DeviceConfig.
struct LifeSupportConfig {
  bool enabled;
  // Of TRACKED WORK, not of wall time. Zero means the reminder has no interval
  // yet, which is the manual one's shipped state and never fires.
  uint16_t intervalMinutes;
};

struct DeviceConfig {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  // The running timer's own backlight level, and how long the glass waits
  // before falling to it. Separate from standbyBrightness because they answer
  // different questions: a cube in standby is not being read and can go almost
  // dark; a cube counting down is still doing its job across a desk, so this
  // floor is set by legibility rather than by how little the backlight draws.
  uint8_t timerBrightness;
  uint32_t timerDimAfterSeconds;
  uint32_t dimAfterSeconds;
  // How long after the last touch the glass switches off, on every screen that
  // can (screenPhase() in CorePower.h). Zero is never.
  uint32_t screenOffAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[SSID_SIZE];
  char wifiPassword[WIFI_PASSWORD_SIZE];
  // A second network, tried when the first is not in range: home and office.
  // Networks 3 and 4 are in ext; networkSsid() in AppTypes.h reads all four.
  char wifiSsid2[SSID_SIZE];
  char wifiPassword2[WIFI_PASSWORD_SIZE];
  char devicePin[7];
  char setupPassword[17];
  // Bearer token for the read-only /focus.json endpoint, so a browser add-on or
  // a phone shortcut can watch the cube's focus state without holding the
  // dashboard PIN cookie. Sixteen characters from the setup-password alphabet
  // (~78 bits); regenerated alongside the PIN and setup password.
  char focusToken[17];
  // Bearer token for /control, which can pause, resume and end from a script
  // or the browser add-on. Separate from the read-only focus token, so that
  // the link pasted into a blocker cannot also stop a session.
  char controlToken[17];
  // Indexed by side number - 1, for sides 1..5 as defined in CoreSides.h.
  int8_t sideAxis[5];       // Axis pointing up while that side rests on the
                            // desk: +1/-1 X, +2/-2 Y, +3/-3 Z.
  uint8_t sideRotation[5];  // Arduino_GFX rotations 0..3.
  // The master switch is asked before any of the four, so an owner can put the
  // whole system down for one deep session without losing the intervals they
  // set - which is also the one thing the device menu can change on its own.
  bool lifeSupportEnabled;
  // Indexed by LifeSupportKind, in the order it declares.
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  // The manual reminder's, and only its. Held already darkened into legibility
  // by readableGroundRgb565(), so the panel paints and the browser shows the
  // one value.
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
  // How long a reminder stands on the glass, in seconds (lifeSupportShowMs()
  // rounds it to whole pulses).
  uint32_t lifeSupportShowSeconds;
  // The radio stays off: timers, history and the clock carry on, and the web
  // app is unreachable until it is switched back. Toggled from the menu.
  bool offlineMode;
  // Every Nth completed Pomodoro in a session offers a long break as its
  // primary pill. Zero switches it off.
  uint8_t longBreakEvery;
  uint16_t longBreakMinutes;
  // An open-ended timer left untouched and unmoved this long asks whether it is
  // still being worked; unanswered, it closes at the moment it asked. Zero off.
  uint16_t idleGuardMinutes;
  // A notice, in the life-support manner, after this long on one open-ended
  // timer. Zero off - the shipped state, since it takes the glass.
  uint16_t hyperfocusMinutes;
  // A local URL the cube POSTs a small JSON body to whenever its phase changes.
  // Empty is off. http only - the cube carries no certificate store.
  char webhookUrl[129];
  // What a running timer dims to (TIMER_LEVEL_* in CorePower.h).
  uint8_t timerLevel;
  // How long the switch offer counts down before it switches by itself:
  // zero for the provisional threshold, or SWITCH_WAIT_NEVER to wait for a
  // press. See offerWaitMs().
  uint8_t switchWaitSeconds;
  // Gentle start, one bit per activity side (sideFlag()).
  uint8_t gentleStartMask;
  // A daily target each side can do without: one bit per activity side, SET
  // for a side whose target is switched off. The minutes stay in
  // ActivityConfig while it is off, so switching it back on finds the figure.
  uint8_t dailyTargetOffMask;
  // The buddy's switches (BUDDY_* in CorePip.h), each SET to turn something of
  // Pip's OFF, so zero is the buddy as designed.
  uint32_t buddyFlags;
  ExtendedSettings ext;
};

// The stored record of this firmware's own schema, or false. Only that schema
// at exactly this size is read; anything else - a short write, nothing stored,
// a record from a newer firmware - is refused whole and out is left untouched,
// so the caller never reads a field out of what used to be another. An older
// record goes through loadStoredConfig() instead. Host-tested in
// settings_test.cpp.
inline bool readStoredConfig(const void* bytes, size_t size, uint32_t schema,
                             DeviceConfig& out) {
  if (bytes == nullptr || size != sizeof(DeviceConfig)) return false;
  uint32_t version = 0;
  memcpy(&version, bytes, sizeof(version));
  if (version != schema) return false;
  memcpy(&out, bytes, sizeof(DeviceConfig));
  return true;
}

// The oldest settings schema this firmware still reads: 2.1.1's. It never
// moves forward, so an owner can update from 2.1.1 straight to any later build.
constexpr uint32_t POMO_CONFIG_OLDEST_SCHEMA = 22;

// Room for a stored record of any layout from POMO_CONFIG_OLDEST_SCHEMA on.
// ConfigStore reads this much at most, whatever size NVS says is stored.
constexpr size_t POMO_CONFIG_MAX_STORED_BYTES = 2048;
static_assert(sizeof(DeviceConfig) <= POMO_CONFIG_MAX_STORED_BYTES,
              "a stored record must fit the buffer ConfigStore reads it into");

// The one way ConfigStore reads what NVS holds, given the running schema: a
// record of that schema is read as it is, and one from an older schema back to
// POMO_CONFIG_OLDEST_SCHEMA is carried forward into the current layout. False
// - and out untouched - for anything else, which makes this a new cube. The
// schema is the record's first four bytes in every layout, which is how an
// older record is told apart before its size is trusted.
//
// There is no older schema yet. The first layout change adds its step here:
// freeze schema 22 as DeviceConfigV22, check size == sizeof(DeviceConfigV22),
// copy it out, and carry each field across with a first-boot value for what is
// new (docs/DEVELOPMENT.md, Changing the settings layout).
inline bool loadStoredConfig(const void* bytes, size_t size, uint32_t current,
                             DeviceConfig& out) {
  if (bytes == nullptr || size < sizeof(uint32_t)) return false;
  uint32_t schema = 0;
  memcpy(&schema, bytes, sizeof(schema));
  if (schema < POMO_CONFIG_OLDEST_SCHEMA || schema > current) return false;
  return readStoredConfig(bytes, size, current, out);
}

// ---------------------------------------------------------------------------
// Named settings groups
// ---------------------------------------------------------------------------
// Three places in the configuration ask the owner for numbers they cannot
// reason about one at a time. A brighter glass with the same dim delay spends
// the cost twice over; a settling time means nothing without the hold that
// qualifies it; a reminder interval is a rhythm rather than a figure. Each is
// offered as a short list of named points, with the numbers themselves kept
// behind a disclosure for anyone who wants them.
//
// Nothing here is stored, and that is the whole design. The existing fields
// stay the record; a preset is a point in their space, matched on the way out
// and expanded on the way in. So there is no schema field, no version bump and
// no migration - and an owner who moves one number by hand has not created a
// state the configuration has to remember. They have simply stopped matching,
// and match*() says so by returning CUSTOM.
//
// The middle entry of every list is the shipped default exactly, so a cube that
// has never been configured resolves to a name rather than to Custom.

// Not an option the owner can pick. It is a readout of a state they reached by
// moving a number themselves, and DESIGN.md 14 is the rule it answers to:
// readouts are not buttons.
constexpr uint8_t PRESET_CUSTOM = 0xFF;

struct PowerSettings {
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint8_t timerBrightness;
  uint16_t timerDimAfterSeconds;
  uint32_t dimAfterSeconds;
  // Zero is never. Otherwise at least dimAfterSeconds, which validate() and
  // the form both hold it to.
  uint32_t screenOffAfterSeconds;
  uint32_t deepSleepAfterSeconds;
};

struct PowerPreset {
  const char* name;
  // What it does on the desk, never what it yields. The backlight is around
  // 8 mA of a ~115 mA budget (docs/HARDWARE_NOTES.md, "Where the current goes"), and the cube's
  // own time-remaining figure is a measured slope that takes the better part
  // of half an hour to notice a change - so a preset quoting hours would be
  // quoting the load it had just replaced. So each says what the glass looks like first - how a
  // running timer dims and when the idle clock goes dark, the figures below -
  // and only the direction of the battery cost after it (A53). Setup and
  // Settings both print it. The timer levels rest on docs/HARDWARE_TEST_PLAN.md
  // 5.8: on the owner's desk 30/255 reads at a glance from the chair, so
  // Balanced dims to that and the others step either side of it.
  const char* effect;
  PowerSettings values;
};

// Three, like the desk and reminder groups, and the three setup has always
// offered.
constexpr uint8_t POWER_PRESET_COUNT = 3;

// deepSleepEnabled is deliberately absent. It takes the cube off the network,
// which is a different kind of choice from how bright the glass is, so picking
// the battery end of a list never switches it on or off. A new cube ships with
// it on (ConfigStore::factoryDefaults()); after that it is the owner's.
//
// The idle figures are the ones the owner notices. An idle clock used to hold
// full brightness for fifteen minutes and then sit at the standby level for as
// long as the battery lasted. Each preset now dims a clock nobody is reading
// within minutes and switches the glass off a few minutes after that; the cube
// itself stays awake, on the network and listening for a touch or a lift,
// until the deep-sleep delay - if deep sleep is on.
//
// The timer levels are set by legibility, not by what draws least. 30/255 is
// the level the owner read at a glance across a desk (HARDWARE_TEST_PLAN.md
// 5.8), and the backlight is linear in its duty: on the modelled 8 mA at 60,
// each step of 10 is about 1.3 mA of a ~50 mA load. Longest battery's whole
// glass runs at 30 already, so its timer goes to 20 - a visible step down,
// still read at arm's length - rather than back to the old 6, a glow nobody
// could read, which would save under 2 mA more (about 4% of the load).
// Brightest sits above Balanced at 50, the top of the range, so the list
// still rises.
constexpr PowerPreset POWER_PRESETS[POWER_PRESET_COUNT] = {
    {"Longest battery",
     "A low glass throughout: the timer dims after 20 seconds to a level read "
     "at arm's length, and the idle clock goes dark after five minutes. Lasts "
     "longest on battery.",
     {30, 1, 20, 20, 60UL, 300UL, 900UL}},
    {"Balanced",
     "The timer dims after a minute to a level still read at a glance across "
     "a desk, and the idle clock goes dark after ten. A middle path for "
     "battery.",
     {60, 3, 30, 60, 120UL, 600UL, 3600UL}},
    {"Brightest",
     "As bright as the glass goes: the timer stays bright for five minutes and "
     "the idle clock for an hour. Uses the most battery.",
     {200, 10, 50, 300, 900UL, 3600UL, 14400UL}},
};

constexpr bool powerSettingsEqual(const PowerSettings& a,
                                  const PowerSettings& b) {
  return a.activeBrightness == b.activeBrightness &&
         a.standbyBrightness == b.standbyBrightness &&
         a.timerBrightness == b.timerBrightness &&
         a.timerDimAfterSeconds == b.timerDimAfterSeconds &&
         a.dimAfterSeconds == b.dimAfterSeconds &&
         a.screenOffAfterSeconds == b.screenOffAfterSeconds &&
         a.deepSleepAfterSeconds == b.deepSleepAfterSeconds;
}

constexpr uint8_t matchPowerPreset(const PowerSettings& current) {
  for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
    if (powerSettingsEqual(current, POWER_PRESETS[index].values)) return index;
  }
  return PRESET_CUSTOM;
}

// How the cube reads the desk: the grace period before a new side starts
// timing, and the hold that qualifies a side as chosen. These two were the
// obscurest controls on the page - one was labelled in milliseconds - and they
// are the pair a knocked desk moves together.
struct DeskSettings {
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
};

struct DeskPreset {
  const char* name;
  const char* effect;
  DeskSettings values;
};

constexpr uint8_t DESK_PRESET_COUNT = 3;

constexpr DeskPreset DESK_PRESETS[DESK_PRESET_COUNT] = {
    {"Quick to notice", "Starts timing almost as soon as the cube lands.",
     {2, 400}},
    {"Balanced", "Waits long enough to tell a turn from a pass.", {3, 800}},
    {"Ignores knocks", "For a desk that gets bumped, or a cube that is handled.",
     {8, 2000}},
};

constexpr uint8_t matchDeskPreset(const DeskSettings& current) {
  for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
    const DeskSettings& v = DESK_PRESETS[index].values;
    if (current.provisionalSeconds == v.provisionalSeconds &&
        current.stableOrientationMs == v.stableOrientationMs) {
      return index;
    }
  }
  return PRESET_CUSTOM;
}

// The three product reminders move together as a rhythm; the manual one is the
// owner's own and keeps whatever interval they gave it. Manual being last in
// LifeSupportKind is what lets the fixed three be a prefix of the array.
constexpr uint8_t LIFE_SUPPORT_FIXED_KINDS = LIFE_SUPPORT_KINDS - 1;

static_assert(lifeSupportIndex(LifeSupportKind::Manual) ==
                  LIFE_SUPPORT_FIXED_KINDS,
              "the manual reminder must stay last, or a cadence would write "
              "over the interval the owner set for it");

struct ReminderCadence {
  const char* name;
  const char* effect;
  // Indexed as LifeSupportKind declares: Stretch, Hydration, Screen.
  uint16_t intervalMinutes[LIFE_SUPPORT_FIXED_KINDS];
};

constexpr uint8_t REMINDER_CADENCE_COUNT = 3;

constexpr ReminderCadence REMINDER_CADENCES[REMINDER_CADENCE_COUNT] = {
    {"Occasional", "Fewer interruptions.", {60, 90, 30}},
    // The shipped default: a new cube's intervals (LIFE_SUPPORT_DEFAULT_MINUTES).
    {"Regular", "Move and drink every 30 minutes, eyes every 20. Never two at once.", {30, 30, 20}},
    {"Frequent", "More often, for long desk days.", {20, 30, 15}},
};

constexpr uint8_t matchReminderCadence(const uint16_t* intervalMinutes) {
  for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
    bool same = true;
    for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
      if (intervalMinutes[kind] !=
          REMINDER_CADENCES[index].intervalMinutes[kind]) {
        same = false;
      }
    }
    if (same) return index;
  }
  return PRESET_CUSTOM;
}

// Which control the owner actually moved, for a form that posts both a named
// choice and the numbers underneath it.
//
// A collapsed <details> still submits the fields inside it, so the numbers
// always arrive whether or not anyone opened the block. The page therefore
// sends back the preset it rendered, and a posted value that differs from it is
// the owner moving the row - which wins, because the numbers it arrived with
// are the ones the row was chosen to replace. When the two agree the row was
// not touched and the numbers are the intent.
//
// An out-of-range posted value is never a choice: PRESET_CUSTOM arrives that
// way whenever no row is checked, which is exactly the untouched Custom case.
constexpr bool presetChosen(long posted, long rendered, uint8_t count) {
  return posted != rendered && posted >= 0 && posted < static_cast<long>(count);
}
