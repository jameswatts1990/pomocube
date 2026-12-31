#pragma once

// Settings: the schema 19 fields and their validation, and the named groups
// (presets) the configuration offers.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreReminders.h"

// Returns the next supported schema, or zero when no safe migration exists.
constexpr uint32_t nextConfigSchemaVersion(uint32_t current) {
  return current == 3 ? 4 : current == 4 ? 5 : current == 5 ? 6
       : current == 6 ? 7 : current == 7 ? 8 : current == 8 ? 9
       : current == 9 ? 10 : current == 10 ? 11 : current == 11 ? 12
       : current == 12 ? 13 : current == 13 ? 14 : current == 14 ? 15
       : current == 15 ? 16
       : current == 16 ? 17 : current == 17 ? 18 : current == 18 ? 19
       : current == 19 ? 20 : current == 20 ? 21 : 0;
}

// ---------------------------------------------------------------------------
// Schema 19: the release's settings, stored ahead of the code that reads them
// ---------------------------------------------------------------------------
// One schema for every field this release needs, rather than one per feature:
// ConfigStore migrates a step at a time, and seven small bumps would be seven
// chances to strand a cube between them. Nothing reads these yet - the batches
// that build each behaviour wire them up - so every default below is the cube
// exactly as it behaved before the field existed.
//
// Kept here as one struct, appended whole to DeviceConfig, so that the defaults,
// the migration and the range checks are host-tested on the very type the cube
// stores. DeviceConfig itself cannot be: it lives behind Arduino.h.

// The order the saved networks are tried in. Last-success first tries
// lastJoinedNetwork before the rest, so a cube carried between home and office
// spends its first stage on the network it most likely sits beside. By slot is
// how the cube joined before it held four, and stays on offer on the Device
// page for an owner who wants network 1 asked first every time. The one
// default in this block that is not the old behaviour: B9 owns the behaviour
// the field was stored for, and that behaviour is the point of it.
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

// A new cube's hydration pre-fill. Every reminder still ships off; this is
// only the figure already in the box when the owner ticks it. Not applied by
// any migration - an existing owner's interval is theirs - and not written into
// LIFE_SUPPORT_DEFAULT_MINUTES, which is what the schema-11 step has always
// filled and must go on filling for a cube coming up from that far back.
constexpr uint16_t HYDRATION_FIRST_BOOT_MINUTES = 30;

constexpr uint16_t SSID_SIZE = 33;

constexpr uint16_t WIFI_PASSWORD_SIZE = 65;

struct Schema19Settings {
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
  // Larger text on the glass. Large names folds into it; the migration carries
  // that flag over, and largeNames itself is left for the batch that retires it.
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
};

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
inline Schema19Settings schema19FirstBoot() {
  Schema19Settings s;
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
  return s;
}

// Every field as a cube upgrading from schema 18 receives it: the first-boot
// values, except where a schema-18 setting already said what the owner wanted.
// Large names becomes larger text, and the screen break keeps standing as long
// as every reminder stood before it had a length of its own.
inline Schema19Settings schema19FromSchema18(bool largeNames,
                                             uint32_t lifeSupportShowSeconds) {
  Schema19Settings s = schema19FirstBoot();
  s.largerText = largeNames;
  s.screenBreakShowSeconds = heldScreenBreakShowSeconds(lifeSupportShowSeconds);
  return s;
}

// Run on every load and every save. A value out of range is a corrupt or
// half-written record rather than a choice, so it falls back to the field's
// default rather than to the nearest legal value - a quiet-hours start of
// 25:00 says nothing about which hour was meant.
inline void validateSchema19(Schema19Settings& s) {
  const Schema19Settings d = schema19FirstBoot();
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
// offered. 1.0.0 had a fourth, Brighter screen, between Balanced and Brightest;
// a step that small read as a fourth thing to decide rather than a choice, and
// Settings was the only place it appeared. Its figures are kept below
// (POWER_BRIGHTER_SCREEN_1_0) for the cubes that hold them.
constexpr uint8_t POWER_PRESET_COUNT = 3;

// The length of the lists schemas 15 to 18 shipped, which had all four.
constexpr uint8_t LEGACY_POWER_PRESET_COUNT = 4;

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

// Brighter screen as 1.0.0 shipped it. No longer offered: a cube that holds
// these figures keeps them and reads Custom, which is what any hand-set screen
// reads, and its Advanced block shows them. Kept so the schema-19 step below
// still moves an 0.15.0 owner who picked it to what 1.0.0 would have given
// them, rather than to the neighbour that took its index.
constexpr PowerSettings POWER_BRIGHTER_SCREEN_1_0 = {120, 6, 40, 180, 300UL,
                                                     1800UL, 7200UL};

// The list as schemas 16 to 18 shipped it, which differs from 1.0.0's only in
// the timer levels (6, 12, 20 and 30). The schema-19 step moves an owner still
// on one of these exactly to the same name's new level, through
// legacyPowerPresetValues(); anything else keeps its figures.
constexpr PowerSettings POWER_PRESETS_V18[LEGACY_POWER_PRESET_COUNT] = {
    {30, 1, 6, 20, 60UL, 300UL, 900UL},
    {60, 3, 12, 60, 120UL, 600UL, 3600UL},
    {120, 6, 20, 180, 300UL, 1800UL, 7200UL},
    {200, 10, 30, 300, 900UL, 3600UL, 14400UL},
};

// The list as schema 15 shipped it, kept only so that migration can tell an
// owner who picked a name from one who typed numbers. A cube still on one of
// these is moved to the preset of the same name; anything else keeps its
// figures and is given an off delay in proportion (migratedScreenOffSeconds).
struct PowerSettingsV15 {
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint8_t timerBrightness;
  uint16_t timerDimAfterSeconds;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
};

constexpr PowerSettingsV15 POWER_PRESETS_V15[LEGACY_POWER_PRESET_COUNT] = {
    {30, 1, 6, 20, 120UL, 900UL},
    {60, 3, 12, 60, 900UL, 3600UL},
    {120, 6, 20, 180, 1800UL, 7200UL},
    {200, 10, 30, 300, 3600UL, 14400UL},
};

constexpr uint8_t matchPowerPresetV15(const PowerSettingsV15& v) {
  for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
    const PowerSettingsV15& p = POWER_PRESETS_V15[index];
    if (v.activeBrightness == p.activeBrightness &&
        v.standbyBrightness == p.standbyBrightness &&
        v.timerBrightness == p.timerBrightness &&
        v.timerDimAfterSeconds == p.timerDimAfterSeconds &&
        v.dimAfterSeconds == p.dimAfterSeconds &&
        v.deepSleepAfterSeconds == p.deepSleepAfterSeconds) {
      return index;
    }
  }
  return PRESET_CUSTOM;
}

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

// Which schema-16-to-18 preset a stored record is still on exactly, or
// PRESET_CUSTOM. Only the schema-19 migration asks.
constexpr uint8_t matchPowerPresetV18(const PowerSettings& stored) {
  for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
    if (powerSettingsEqual(stored, POWER_PRESETS_V18[index])) return index;
  }
  return PRESET_CUSTOM;
}

// What a preset from one of the four-entry lists above (an index from
// matchPowerPresetV15() or matchPowerPresetV18()) becomes on this firmware: the
// same name's figures, and for the retired Brighter screen the figures 1.0.0
// gave it. Indexing POWER_PRESETS with a legacy index would put Brighter screen
// owners on Brightest, and read past the end for Brightest itself.
constexpr PowerSettings legacyPowerPresetValues(uint8_t legacyIndex) {
  return legacyIndex == 0   ? POWER_PRESETS[0].values
         : legacyIndex == 1 ? POWER_PRESETS[1].values
         : legacyIndex == 2 ? POWER_BRIGHTER_SCREEN_1_0
                            : POWER_PRESETS[2].values;
}

static_assert(LEGACY_POWER_PRESET_COUNT == 4 && POWER_PRESET_COUNT == 3,
              "legacyPowerPresetValues() maps the four old names onto three");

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
    // The shipped default: a new cube's intervals (HYDRATION_FIRST_BOOT_MINUTES
    // moved the drink from an hour to half an hour). An owner still on the old
    // Regular of 30, 60 and 20 keeps those figures and reads as Custom until a
    // rhythm is picked; no migration moves an interval the owner holds.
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
