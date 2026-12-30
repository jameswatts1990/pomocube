#include "ConfigStore.h"
#include "DiagnosticLog.h"
#include "Theme.h"
#include "FirmwareInfo.h"

#include <esp_system.h>
#include <nvs.h>
#include <stddef.h>
#include <string.h>

namespace {
// Schemas 3-6 shared this payload. Keep an explicit reader so appending the
// session timeout in schema 7 migrates existing cubes instead of treating the
// changed struct size as corrupt and factory-resetting their configuration.
struct DeviceConfigV6 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
};

// Schemas 7-10 shared this payload, 384 bytes of it. Schema 10 did not grow the
// struct - darkMode is a single byte and landed in the trailing padding the
// layout already carried to its 4-byte alignment - so a schema-7, -8, -9 or -10
// blob is all this one size, and the stored version field is what tells the
// migration which of them it is holding.
//
// Schema 11 is the growth this was written to catch. The life-support fields
// take the payload to 420 bytes, so a stored 384-byte blob no longer matches
// sizeof(DeviceConfig) - and without a reader for it begin() would call it
// neither known size, declare it corrupt, and factory-reset the configuration
// of every cube that had one. Hence the explicit copy in begin(), in the manner
// of DeviceConfigV6, and the size assertions below: this struct describes what
// is on someone's cube and may never be edited again.
struct DeviceConfigV10 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  // Present in schema 10 and pure padding in 7, 8 and 9 - which is harmless to
  // read, because every blob was written from a struct that had been memset to
  // zero, and false is exactly what the schema-10 step would set here anyway.
  bool darkMode;
};
static_assert(sizeof(DeviceConfigV10) == 384,
              "the schema 7-10 payload is what is stored on existing cubes and "
              "may not change size");

// Schema 11's payload, 420 bytes of it, and the growth schema 12 catches. The
// focus token appends a char[17] to this, so a stored 420-byte blob no longer
// matches sizeof(DeviceConfig); without a reader for it begin() would call it
// neither known size and factory-reset every cube that had one. Written in the
// manner of DeviceConfigV10 above: it describes what is on someone's cube and
// may never be edited again.
struct DeviceConfigV11 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  bool darkMode;
  bool lifeSupportEnabled;
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
};
static_assert(sizeof(DeviceConfigV11) == 420,
              "the schema 11 payload is what is stored on existing cubes and "
              "may not change size");

// Schema 12's payload, and the growth schema 13 catches. The timer-dim pair
// appends four bytes to this, so a stored 440-byte blob no longer matches
// sizeof(DeviceConfig); without a reader for it begin() would call it neither
// known size and factory-reset every cube that had one. Written in the manner
// of the two above: it describes what is on someone's cube and may never be
// edited again.
struct DeviceConfigV12 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  bool darkMode;
  bool lifeSupportEnabled;
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
  char focusToken[17];
};
// 436, not 437: the focus token was laid into the trailing padding schema 11's
// layout was already carrying, so the array costs sixteen bytes of growth
// rather than seventeen. Measured from the compiler rather than reasoned about,
// which is the only way this number is ever right.
static_assert(sizeof(DeviceConfigV12) == 436,
              "the schema 12 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(sizeof(DeviceConfig) > sizeof(DeviceConfigV12),
              "the current layout must stay distinguishable by size from the "
              "one before it, since that is how begin() tells them apart");
static_assert(sizeof(DeviceConfigV12) > sizeof(DeviceConfigV11),
              "every stored layout must have its own size, or begin() reads a "
              "blob back through the wrong struct");

// Schema 13, frozen. The schema-14 fields were appended after timerDimAfterSeconds,
// so a stored schema-13 blob is exactly this size and is read back through it.
struct DeviceConfigV13 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  bool darkMode;
  bool lifeSupportEnabled;
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
  char focusToken[17];
  uint8_t timerBrightness;
  uint32_t timerDimAfterSeconds;
};
static_assert(sizeof(DeviceConfigV13) == 444,
              "the schema 13 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(sizeof(DeviceConfig) > sizeof(DeviceConfigV13),
              "the current layout must stay distinguishable by size from the "
              "one before it, since that is how begin() tells them apart");
static_assert(sizeof(DeviceConfigV13) > sizeof(DeviceConfigV12),
              "every stored layout must have its own size");

// Schema 14, frozen. The schema-15 fields were appended after controlToken,
// so a schema-14 blob is this size and its bytes are the new layout's prefix:
// begin() reads it straight into the front of the current struct.
struct DeviceConfigV14 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  bool darkMode;
  bool lifeSupportEnabled;
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
  char focusToken[17];
  uint8_t timerBrightness;
  uint32_t timerDimAfterSeconds;
  bool turnStartsSession;
  bool keepTimerBright;
  bool offlineMode;
  uint8_t longBreakEvery;
  uint16_t longBreakMinutes;
  uint16_t idleGuardMinutes;
  uint16_t hyperfocusMinutes;
  char wifiSsid2[33];
  char wifiPassword2[65];
  char webhookUrl[129];
  char controlToken[17];
};
static_assert(sizeof(DeviceConfigV14) == 700,
              "the schema 14 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(offsetof(DeviceConfig, controlToken) ==
                  offsetof(DeviceConfigV14, controlToken) &&
                  offsetof(DeviceConfig, timerLevel) >=
                      offsetof(DeviceConfigV14, controlToken) + 17,
              "schema 15 must only append, so a schema-14 blob is its prefix");
static_assert(sizeof(DeviceConfig) > sizeof(DeviceConfigV14),
              "the current layout must stay distinguishable by size from the "
              "one before it, since that is how begin() tells them apart");
static_assert(sizeof(DeviceConfigV14) > sizeof(DeviceConfigV13),
              "every stored layout must have its own size");

// Schema 15, frozen: schema 14 with the four glass settings appended. The
// schema-16 off delay was appended after gentleStartMask, so a schema-15 blob
// is this size and its bytes are the new layout's prefix, read straight in.
struct DeviceConfigV15 {
  uint32_t version;
  ActivityConfig activities[4];
  uint16_t breakPresets[4];
  uint16_t provisionalSeconds;
  uint16_t stableOrientationMs;
  uint16_t resumeWindowSeconds;
  uint16_t sessionInactivityMinutes;
  uint8_t activeBrightness;
  uint8_t standbyBrightness;
  uint32_t dimAfterSeconds;
  uint32_t deepSleepAfterSeconds;
  bool deepSleepEnabled;
  char timezone[65];
  char wifiSsid[33];
  char wifiPassword[65];
  char devicePin[7];
  char setupPassword[17];
  int8_t sideAxis[5];
  uint8_t sideRotation[5];
  bool darkMode;
  bool lifeSupportEnabled;
  LifeSupportConfig lifeSupport[LIFE_SUPPORT_KINDS];
  uint16_t manualLifeSupportColour;
  char manualLifeSupportName[LIFE_SUPPORT_NAME_SIZE];
  char focusToken[17];
  uint8_t timerBrightness;
  uint32_t timerDimAfterSeconds;
  bool turnStartsSession;
  bool keepTimerBright;
  bool offlineMode;
  uint8_t longBreakEvery;
  uint16_t longBreakMinutes;
  uint16_t idleGuardMinutes;
  uint16_t hyperfocusMinutes;
  char wifiSsid2[33];
  char wifiPassword2[65];
  char webhookUrl[129];
  char controlToken[17];
  uint8_t timerLevel;
  uint8_t switchWaitSeconds;
  bool largeNames;
  uint8_t gentleStartMask;
};
static_assert(sizeof(DeviceConfigV15) == 704,
              "the schema 15 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(offsetof(DeviceConfig, timerLevel) ==
                      offsetof(DeviceConfigV15, timerLevel) &&
                  offsetof(DeviceConfig, gentleStartMask) ==
                      offsetof(DeviceConfigV15, gentleStartMask) &&
                  offsetof(DeviceConfig, screenOffAfterSeconds) >=
                      sizeof(DeviceConfigV15),
              "schema 16 must only append, so a schema-15 blob is its prefix");
static_assert(sizeof(DeviceConfigV15) > sizeof(DeviceConfigV14),
              "every stored layout must have its own size");

// Schema 16, frozen, and schema 17's too: 17 moved a colour and left the
// layout alone. The schema-18 reminder duration was appended after
// screenOffAfterSeconds, so a blob of this size is the new layout's prefix.
// Composed rather than derived, so it stays standard-layout and offsetof is
// well defined on it.
struct DeviceConfigV16 {
  DeviceConfigV15 v15;
  uint32_t screenOffAfterSeconds;
};
static_assert(sizeof(DeviceConfigV16) == 708,
              "the schema 16 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(offsetof(DeviceConfig, screenOffAfterSeconds) ==
                      offsetof(DeviceConfigV16, screenOffAfterSeconds) &&
                  offsetof(DeviceConfig, lifeSupportShowSeconds) >=
                      sizeof(DeviceConfigV16),
              "schema 18 must only append, so a schema-16 blob is its prefix");
static_assert(sizeof(DeviceConfigV16) > sizeof(DeviceConfigV15),
              "every stored layout must have its own size");

// Schema 18, frozen: schema 16 with the reminder duration appended. Schema 19
// appended its block after it, so a schema-18 blob is the new layout's prefix.
struct DeviceConfigV18 {
  DeviceConfigV16 v16;
  uint32_t lifeSupportShowSeconds;
};
static_assert(sizeof(DeviceConfigV18) == 712,
              "the schema 18 payload is what is stored on existing cubes and "
              "may not change size");
static_assert(offsetof(DeviceConfig, lifeSupportShowSeconds) ==
                      offsetof(DeviceConfigV18, lifeSupportShowSeconds) &&
                  offsetof(DeviceConfig, s19) >= sizeof(DeviceConfigV18),
              "schema 19 must only append, so a schema-18 blob is its prefix");
static_assert(sizeof(DeviceConfigV18) > sizeof(DeviceConfigV16),
              "every stored layout must have its own size");

// Schema 19, frozen: schema 18 with the release block appended. Schema 20
// appended the daily-target switches after it, so a schema-19 blob is the new
// layout's prefix.
struct DeviceConfigV19 {
  DeviceConfigV18 v18;
  Schema19Settings s19;
};
static_assert(offsetof(DeviceConfig, s19) == offsetof(DeviceConfigV19, s19) &&
                  offsetof(DeviceConfig, dailyTargetOffMask) >=
                      sizeof(DeviceConfigV19),
              "schema 20 must only append, so a schema-19 blob is its prefix");
static_assert(sizeof(DeviceConfigV19) > sizeof(DeviceConfigV18),
              "every stored layout must have its own size");
// Schema 20, frozen: schema 19 with the daily-target switches appended.
// Schema 21 appended the buddy's switches after it, so a schema-20 blob is the
// new layout's prefix.
struct DeviceConfigV20 {
  DeviceConfigV19 v19;
  uint32_t dailyTargetOffMask;
};
static_assert(offsetof(DeviceConfig, dailyTargetOffMask) ==
                      offsetof(DeviceConfigV20, dailyTargetOffMask) &&
                  offsetof(DeviceConfig, buddyFlags) >= sizeof(DeviceConfigV20),
              "schema 21 must only append, so a schema-20 blob is its prefix");
static_assert(sizeof(DeviceConfigV20) > sizeof(DeviceConfigV19),
              "every stored layout must have its own size");
static_assert(sizeof(DeviceConfig) > sizeof(DeviceConfigV20),
              "the current layout must stay distinguishable by size from the "
              "one before it, since that is how begin() tells them apart");

void copyText(char* destination, size_t size, const char* source) {
  if (size == 0) return;
  strlcpy(destination, source ? source : "", size);
}

bool validDevicePin(const char* pin) {
  if (!pin || strlen(pin) != 6) return false;
  for (uint8_t i = 0; i < 6; ++i) {
    if (pin[i] < '0' || pin[i] > '9') return false;
  }
  return true;
}

bool validSetupPassword(const char* password) {
  if (!password) return false;
  const size_t length = strlen(password);
  return length >= 8 && length <= 16;
}

// A focus token is repaired on the same footing as the PIN and setup password:
// an interrupted NVS write can leave it empty, and an empty token would make
// /focus.json unusable rather than merely stale. Exactly sixteen characters, as
// regenerateSecurity() writes it.
bool validFocusToken(const char* token) {
  return token && strlen(token) == 16;
}

// The reminders as they ship, and as a cube upgrading onto schema 11 receives
// them: every one switched off, with the interval each is meant to run at
// already in the field. Off is not timidity - a reminder takes the glass from
// whatever is on it, so it is the owner's to ask for - and a pre-filled
// interval is what makes asking cost one checkbox.
//
// The manual reminder gets no interval, because it has no natural one to guess:
// it is whatever the owner decided to be reminded of. Zero means "not set" and
// never fires; lifeSupportArmed() is where the two halves are read together.
void applyLifeSupportDefaults(DeviceConfig& config) {
  config.lifeSupportEnabled = false;
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    config.lifeSupport[i].enabled = false;
    config.lifeSupport[i].intervalMinutes = LIFE_SUPPORT_DEFAULT_MINUTES[i];
  }
  config.manualLifeSupportColour = T_LIFE_MANUAL_DEFAULT;
  copyText(config.manualLifeSupportName,
           sizeof(config.manualLifeSupportName), "Reminder");
}

// What schema 13 shipped, and only the schema-13 migration step calls it. It
// stays 12 even though Balanced now dims to 30: the schema-16 step recognises
// schema 15's Balanced by these exact figures and moves it to today's preset,
// so filling the new level here would turn every such cube into Custom on the
// way up. A new cube takes its level from POWER_PRESETS instead. A minute of
// stillness before it falls: long enough that setting a session going and
// watching the first digits change is never interrupted, short enough that the
// twenty-four minutes nobody is looking at are spent dim.
void applyTimerDimDefaults(DeviceConfig& config) {
  config.timerBrightness = 12;
  config.timerDimAfterSeconds = 60;
}

// Schema 14's habits. Long breaks and the idle guard arrive ON,
// on a new cube and an upgraded one alike: each removes a step or a wrong
// total the owner was already living with. The idle guard is the one that
// does take the glass from a running timer, and it is on regardless, because
// the total it protects - an evening left running - is the wronger of the
// two; it only asks after 90 untouched minutes. The hyperfocus nudge takes
// the glass from someone who is working, so it arrives off, as the
// life-support reminders did. The control token is generated by
// the caller, which owns the random source.
void applyHabitDefaults(DeviceConfig& config) {
  config.turnStartsSession = false;  // retired; see AppTypes.h
  config.keepTimerBright = false;
  config.offlineMode = false;
  config.longBreakEvery = 4;
  config.longBreakMinutes = 15;
  config.idleGuardMinutes = 90;
  config.hyperfocusMinutes = 0;
  config.wifiSsid2[0] = '\0';
  config.wifiPassword2[0] = '\0';
  config.webhookUrl[0] = '\0';
}

// Schema 15's glass settings, as a new cube and an upgraded one receive them:
// every one exactly as the cube behaved before it existed.
void applyGlassDefaults(DeviceConfig& config) {
  config.timerLevel = TIMER_LEVEL_DIM;
  config.switchWaitSeconds = 0;
  config.largeNames = false;
  config.gentleStartMask = 0;
  config.lifeSupportShowSeconds = LIFE_SHOW_DEFAULT_SECONDS;
}

void applyDefaultOrientation(DeviceConfig& config) {
  // Both halves come from CoreLogic.h so the numbering lives in exactly one
  // place: defaultSideAxis() states which face is which, and rotationForAxis()
  // turns that into a screen rotation. Calibration can replace the result
  // later without changing any other setting.
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    config.sideAxis[side - 1] = defaultSideAxis(side);
    config.sideRotation[side - 1] = rotationForAxis(defaultSideAxis(side));
  }
}
}

bool ConfigStore::begin() {
  if (!preferences_.begin("pomocube", false)) return false;
  bool migrated = false;
  setupComplete_ = preferences_.getBool("setupDone", false);
  focusLinkUsed_ = preferences_.getBool("focusUsed", false);
  // No lessons stored is either a cube still in setup, which has everything
  // to learn, or one set up on firmware from before lessons were kept, whose
  // owner has been using it and should not meet a beginner's line. Written
  // straight away either way, so the second case is decided once: left
  // unwritten, a new cube finishing setup would be read as the old kind at
  // its next boot and lose every lesson it had not yet given.
  if (preferences_.isKey("taught")) {
    taught_ = preferences_.getUShort("taught", 0);
  } else {
    taught_ = initialLessons(setupComplete_);
    preferences_.putUShort("taught", taught_);
  }
  // Decided once, as the lessons are: an absent key on a cube already set up
  // is an owner who has always had the clock on standby, and writing the
  // answer straight away stops a new cube finishing setup from being read as
  // that kind at its next boot.
  {
    const bool present = preferences_.isKey("views");
    viewMemory_ = viewMemoryLoaded(preferences_.getUChar("views", 0), present,
                                   setupComplete_);
    if (!present) preferences_.putUChar("views", viewMemory_);
  }
  calibrationMask_ = preferences_.getUChar("calMask", 0);
  loadBatteryLearning();
  const size_t storedSize = preferences_.getBytesLength("config");
  if (storedSize == sizeof(config_)) {
    preferences_.getBytes("config", &config_, sizeof(config_));
  } else if (storedSize == sizeof(DeviceConfigV6)) {
    DeviceConfigV6 old{};
    preferences_.getBytes("config", &old, sizeof(old));
    config_.version = old.version;
    memcpy(config_.activities, old.activities, sizeof(old.activities));
    memcpy(config_.breakPresets, old.breakPresets, sizeof(old.breakPresets));
    config_.provisionalSeconds = old.provisionalSeconds;
    config_.stableOrientationMs = old.stableOrientationMs;
    config_.resumeWindowSeconds = old.resumeWindowSeconds;
    config_.sessionInactivityMinutes = 30;
    config_.activeBrightness = old.activeBrightness;
    config_.standbyBrightness = old.standbyBrightness;
    config_.dimAfterSeconds = old.dimAfterSeconds;
    config_.deepSleepAfterSeconds = old.deepSleepAfterSeconds;
    config_.deepSleepEnabled = old.deepSleepEnabled;
    memcpy(config_.timezone, old.timezone, sizeof(old.timezone));
    memcpy(config_.wifiSsid, old.wifiSsid, sizeof(old.wifiSsid));
    memcpy(config_.wifiPassword, old.wifiPassword, sizeof(old.wifiPassword));
    memcpy(config_.devicePin, old.devicePin, sizeof(old.devicePin));
    memcpy(config_.setupPassword, old.setupPassword, sizeof(old.setupPassword));
    memcpy(config_.sideAxis, old.sideAxis, sizeof(old.sideAxis));
    memcpy(config_.sideRotation, old.sideRotation, sizeof(old.sideRotation));
    config_.darkMode = false;
  } else if (storedSize == sizeof(DeviceConfigV10)) {
    // Schemas 7 to 10. Copied field by field rather than memcpy'd as a prefix:
    // the two layouts do agree up to darkMode, but that is a fact about the
    // compiler's padding rather than one this file states, and a silent
    // disagreement would land every setting an owner has on the wrong field.
    DeviceConfigV10 old{};
    preferences_.getBytes("config", &old, sizeof(old));
    config_.version = old.version;
    memcpy(config_.activities, old.activities, sizeof(old.activities));
    memcpy(config_.breakPresets, old.breakPresets, sizeof(old.breakPresets));
    config_.provisionalSeconds = old.provisionalSeconds;
    config_.stableOrientationMs = old.stableOrientationMs;
    config_.resumeWindowSeconds = old.resumeWindowSeconds;
    config_.sessionInactivityMinutes = old.sessionInactivityMinutes;
    config_.activeBrightness = old.activeBrightness;
    config_.standbyBrightness = old.standbyBrightness;
    config_.dimAfterSeconds = old.dimAfterSeconds;
    config_.deepSleepAfterSeconds = old.deepSleepAfterSeconds;
    config_.deepSleepEnabled = old.deepSleepEnabled;
    memcpy(config_.timezone, old.timezone, sizeof(old.timezone));
    memcpy(config_.wifiSsid, old.wifiSsid, sizeof(old.wifiSsid));
    memcpy(config_.wifiPassword, old.wifiPassword, sizeof(old.wifiPassword));
    memcpy(config_.devicePin, old.devicePin, sizeof(old.devicePin));
    memcpy(config_.setupPassword, old.setupPassword, sizeof(old.setupPassword));
    memcpy(config_.sideAxis, old.sideAxis, sizeof(old.sideAxis));
    memcpy(config_.sideRotation, old.sideRotation, sizeof(old.sideRotation));
    // Only meaningful from schema 10, and false in the earlier three - which is
    // the value their own migration step would supply.
    config_.darkMode = old.darkMode;
    // The reminders themselves are the schema-11 step's business, below.
  } else if (storedSize == sizeof(DeviceConfigV11)) {
    // Schema 11. Copied field by field for the same reason as the block above:
    // the two layouts agree up to focusToken, but that is padding, not a
    // promise. The token itself is not in this blob - it is the schema-12
    // migration's business, below - so it is left empty here and generated there.
    DeviceConfigV11 old{};
    preferences_.getBytes("config", &old, sizeof(old));
    config_.version = old.version;
    memcpy(config_.activities, old.activities, sizeof(old.activities));
    memcpy(config_.breakPresets, old.breakPresets, sizeof(old.breakPresets));
    config_.provisionalSeconds = old.provisionalSeconds;
    config_.stableOrientationMs = old.stableOrientationMs;
    config_.resumeWindowSeconds = old.resumeWindowSeconds;
    config_.sessionInactivityMinutes = old.sessionInactivityMinutes;
    config_.activeBrightness = old.activeBrightness;
    config_.standbyBrightness = old.standbyBrightness;
    config_.dimAfterSeconds = old.dimAfterSeconds;
    config_.deepSleepAfterSeconds = old.deepSleepAfterSeconds;
    config_.deepSleepEnabled = old.deepSleepEnabled;
    memcpy(config_.timezone, old.timezone, sizeof(old.timezone));
    memcpy(config_.wifiSsid, old.wifiSsid, sizeof(old.wifiSsid));
    memcpy(config_.wifiPassword, old.wifiPassword, sizeof(old.wifiPassword));
    memcpy(config_.devicePin, old.devicePin, sizeof(old.devicePin));
    memcpy(config_.setupPassword, old.setupPassword, sizeof(old.setupPassword));
    memcpy(config_.sideAxis, old.sideAxis, sizeof(old.sideAxis));
    memcpy(config_.sideRotation, old.sideRotation, sizeof(old.sideRotation));
    config_.darkMode = old.darkMode;
    config_.lifeSupportEnabled = old.lifeSupportEnabled;
    memcpy(config_.lifeSupport, old.lifeSupport, sizeof(old.lifeSupport));
    config_.manualLifeSupportColour = old.manualLifeSupportColour;
    memcpy(config_.manualLifeSupportName, old.manualLifeSupportName,
           sizeof(old.manualLifeSupportName));
    config_.focusToken[0] = '\0';
  } else if (storedSize == sizeof(DeviceConfigV12)) {
    // Schema 12. Copied field by field for the same reason as the blocks above:
    // the layouts do agree up to the timer-dim pair, but that is the compiler's
    // padding rather than a promise this file makes. The pair itself is the
    // schema-13 migration's business, below.
    DeviceConfigV12 old{};
    preferences_.getBytes("config", &old, sizeof(old));
    config_.version = old.version;
    memcpy(config_.activities, old.activities, sizeof(old.activities));
    memcpy(config_.breakPresets, old.breakPresets, sizeof(old.breakPresets));
    config_.provisionalSeconds = old.provisionalSeconds;
    config_.stableOrientationMs = old.stableOrientationMs;
    config_.resumeWindowSeconds = old.resumeWindowSeconds;
    config_.sessionInactivityMinutes = old.sessionInactivityMinutes;
    config_.activeBrightness = old.activeBrightness;
    config_.standbyBrightness = old.standbyBrightness;
    config_.dimAfterSeconds = old.dimAfterSeconds;
    config_.deepSleepAfterSeconds = old.deepSleepAfterSeconds;
    config_.deepSleepEnabled = old.deepSleepEnabled;
    memcpy(config_.timezone, old.timezone, sizeof(old.timezone));
    memcpy(config_.wifiSsid, old.wifiSsid, sizeof(old.wifiSsid));
    memcpy(config_.wifiPassword, old.wifiPassword, sizeof(old.wifiPassword));
    memcpy(config_.devicePin, old.devicePin, sizeof(old.devicePin));
    memcpy(config_.setupPassword, old.setupPassword, sizeof(old.setupPassword));
    memcpy(config_.sideAxis, old.sideAxis, sizeof(old.sideAxis));
    memcpy(config_.sideRotation, old.sideRotation, sizeof(old.sideRotation));
    config_.darkMode = old.darkMode;
    config_.lifeSupportEnabled = old.lifeSupportEnabled;
    memcpy(config_.lifeSupport, old.lifeSupport, sizeof(old.lifeSupport));
    config_.manualLifeSupportColour = old.manualLifeSupportColour;
    memcpy(config_.manualLifeSupportName, old.manualLifeSupportName,
           sizeof(old.manualLifeSupportName));
    memcpy(config_.focusToken, old.focusToken, sizeof(old.focusToken));
  }
  else if (storedSize == sizeof(DeviceConfigV20)) {
    // Schema 20 is the current layout's prefix (asserted above), so its bytes
    // are read straight in; the buddy's switches are schema 21's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV20));
  }
  else if (storedSize == sizeof(DeviceConfigV19)) {
    // Schema 19 is the current layout's prefix (asserted above), so its bytes
    // are read straight in; the daily-target switches are schema 20's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV19));
  }
  else if (storedSize == sizeof(DeviceConfigV18)) {
    // Schema 18 is the current layout's prefix (asserted above), so its bytes
    // are read straight in; the schema-19 block is the migration's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV18));
  }
  else if (storedSize == sizeof(DeviceConfigV16)) {
    // Schemas 16 and 17 are the current layout's prefix (asserted above), so
    // their bytes are read straight in; the reminder duration is schema 18's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV16));
  }
  else if (storedSize == sizeof(DeviceConfigV15)) {
    // Schema 15 is the current layout's prefix (asserted above), so its bytes
    // are read straight in; the off delay is the schema-16 migration's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV15));
  }
  else if (storedSize == sizeof(DeviceConfigV14)) {
    // Schema 14 is the current layout's prefix (asserted above), so its bytes
    // are read straight in; the schema-15 fields are the migration's.
    preferences_.getBytes("config", &config_, sizeof(DeviceConfigV14));
  }
  else if (storedSize == sizeof(DeviceConfigV13)) {
    // Schema 13, field by field like the blocks above. The schema-14 fields
    // are the schema-14 migration's business, below.
    DeviceConfigV13 old{};
    preferences_.getBytes("config", &old, sizeof(old));
    config_.version = old.version;
    memcpy(config_.activities, old.activities, sizeof(old.activities));
    memcpy(config_.breakPresets, old.breakPresets, sizeof(old.breakPresets));
    config_.provisionalSeconds = old.provisionalSeconds;
    config_.stableOrientationMs = old.stableOrientationMs;
    config_.resumeWindowSeconds = old.resumeWindowSeconds;
    config_.sessionInactivityMinutes = old.sessionInactivityMinutes;
    config_.activeBrightness = old.activeBrightness;
    config_.standbyBrightness = old.standbyBrightness;
    config_.dimAfterSeconds = old.dimAfterSeconds;
    config_.deepSleepAfterSeconds = old.deepSleepAfterSeconds;
    config_.deepSleepEnabled = old.deepSleepEnabled;
    memcpy(config_.timezone, old.timezone, sizeof(old.timezone));
    memcpy(config_.wifiSsid, old.wifiSsid, sizeof(old.wifiSsid));
    memcpy(config_.wifiPassword, old.wifiPassword, sizeof(old.wifiPassword));
    memcpy(config_.devicePin, old.devicePin, sizeof(old.devicePin));
    memcpy(config_.setupPassword, old.setupPassword, sizeof(old.setupPassword));
    memcpy(config_.sideAxis, old.sideAxis, sizeof(old.sideAxis));
    memcpy(config_.sideRotation, old.sideRotation, sizeof(old.sideRotation));
    config_.darkMode = old.darkMode;
    config_.lifeSupportEnabled = old.lifeSupportEnabled;
    memcpy(config_.lifeSupport, old.lifeSupport, sizeof(old.lifeSupport));
    config_.manualLifeSupportColour = old.manualLifeSupportColour;
    memcpy(config_.manualLifeSupportName, old.manualLifeSupportName,
           sizeof(old.manualLifeSupportName));
    memcpy(config_.focusToken, old.focusToken, sizeof(old.focusToken));
    config_.timerBrightness = old.timerBrightness;
    config_.timerDimAfterSeconds = old.timerDimAfterSeconds;
  }
  if (config_.version != POMO_CONFIG_SCHEMA_VERSION) {
    if (!migrate(config_)) {
      Log.printf("[config] unsupported schema %lu; starting first-time setup\n",
                    static_cast<unsigned long>(config_.version));
      factoryDefaults();
      setupComplete_ = false;
      calibrationMask_ = 0;
      preferences_.putBool("setupDone", false);
      preferences_.putUChar("calMask", 0);
      taught_ = initialLessons(false);
      preferences_.putUShort("taught", taught_);
      viewMemory_ = viewMemoryDefault(false);
      preferences_.putUChar("views", viewMemory_);
      return save();
    }
    migrated = true;
  }
  // A cube that took "Skip and use the standard layout" on earlier firmware
  // stored the old factory map, which named the walls for a USB-C edge on side
  // 4 and read the glass as the base. No real board can capture that map, so
  // matching it means "skipped", never "measured", and the corrected map takes
  // its place. A calibrated cube stored what its sensor read and is left alone.
  if (isRetiredDefaultSideMap(config_.sideAxis)) {
    applyDefaultOrientation(config_);
    migrated = true;
  }
  validate(config_);

  // Older or interrupted NVS writes can leave the AP password or login PIN
  // empty. An invalid WPA2 password makes softAP() fail completely, which is
  // indistinguishable from a hidden SSID to the person holding the cube.
  bool repairedSecurity = false;
  if (!validDevicePin(config_.devicePin)) {
    generateDigits(config_.devicePin, 6);
    repairedSecurity = true;
  }
  if (!validSetupPassword(config_.setupPassword)) {
    generatePassword(config_.setupPassword, 10);
    repairedSecurity = true;
  }
  // A cube that migrated up from schema 11 reaches here with an empty token
  // (the schema-12 step fills it), but an interrupted write can also empty it,
  // so it is repaired on the same footing as the two credentials above.
  if (!validFocusToken(config_.focusToken)) {
    generatePassword(config_.focusToken, 16);
    repairedSecurity = true;
  }
  if (!validFocusToken(config_.controlToken)) {
    generatePassword(config_.controlToken, 16);
    repairedSecurity = true;
  }
  if (repairedSecurity) {
    Log.println("[config] repaired invalid setup security credentials");
  }
  applyAppearance();
  return (migrated || repairedSecurity) ? save() : true;
}

bool ConfigStore::migrate(DeviceConfig& config) {
  const uint32_t original = config.version;
  while (config.version != POMO_CONFIG_SCHEMA_VERSION) {
    const uint32_t next = nextConfigSchemaVersion(config.version);
    if (next == 0 || next > POMO_CONFIG_SCHEMA_VERSION) return false;

    // Schema 4 has no step of its own: it added release/migration
    // infrastructure without changing the stored payload, so v3 values are
    // retained byte-for-byte.

    if (next == 6) {
      // Schema 6 settles the side numbering against the printed inserts: with
      // the glass facing you, 1 is the left wall, 2 the wall above the glass,
      // 3 the right wall and 4 the wall below it. Schemas up to 5 numbered
      // those two horizontal walls the other way round, so the stored map is
      // relabelled rather than remeasured - the faces did not move, only their
      // names did, and swapping the entries keeps every face bound to the
      // orientation it was actually captured at.
      const int8_t above = config.sideAxis[3];
      config.sideAxis[3] = config.sideAxis[1];
      config.sideAxis[1] = above;
      const uint8_t twoAndFour = calibrationMask_ & 0x0AU;
      if (twoAndFour != 0x0AU && twoAndFour != 0x00U) {
        // Only one of the pair was captured, so its "captured" flag has to
        // follow the label it now belongs to.
        calibrationMask_ = static_cast<uint8_t>((calibrationMask_ & ~0x0AU) |
                                               (twoAndFour ^ 0x0AU));
        preferences_.putUChar("calMask", calibrationMask_);
      }
    }
    if (next == 7) {
      config.sessionInactivityMinutes = 30;
    }
    if (next == 8) {
      // Schema 8 moves the activity colours onto the website palette so the
      // cube and the dashboard stop disagreeing about what a side looks like.
      //
      // Only colours still sitting on the old saturated defaults are moved. A
      // colour the owner chose is theirs, and silently repainting it would be
      // the same class of bug this migration exists to fix.
      const uint16_t legacyDefaults[4] = {C_RED, C_ORANGE, C_CYAN, C_PURPLE};
      for (uint8_t i = 0; i < 4; ++i) {
        if (config.activities[i].colour == legacyDefaults[i]) {
          config.activities[i].colour = T_SIDE_DEFAULTS[i];
        }
      }
    }
    if (next == 5 || next == 6) {
      // Schema 5 corrected the axis-to-rotation map, which left every upright
      // side a quarter turn clockwise, and schema 6 moves two axes between
      // labels. sideAxis holds what calibration actually measured either way,
      // so the rotations are re-derived from it instead of asking the owner to
      // calibrate the cube again.
      for (uint8_t i = 0; i < POMO_SIDES; ++i) {
        config.sideRotation[i] = rotationForAxis(config.sideAxis[i]);
      }
    }
    if (next == 10) {
      // Schema 10 adds the light/dark choice. Existing cubes keep the paper
      // appearance they were set up with: a stored configuration says nothing
      // about a setting that did not exist, and guessing dark would repaint
      // every screen on an owner who never asked for it.
      config.darkMode = false;
    }
    if (next == 11) {
      // Schema 11 adds the life-support reminders, and adds them switched OFF -
      // the whole system and all four of them. The intervals are filled in so
      // that switching one on is one checkbox rather than a form to complete,
      // but nothing starts pulsing at a cube that was set up before the feature
      // existed. That is the same reading schema 10 took of the appearance
      // setting, and it matters more here: this one interrupts the screen an
      // owner is looking at, and §15 of DESIGN.md is "never interrupt a running
      // timer".
      applyLifeSupportDefaults(config);
    }
    if (next == 9) {
      // Five seconds of settling reads as hesitation in use. Only cubes still
      // on the old default are moved; a threshold that was chosen deliberately
      // in the web form stays where it was put.
      if (config.provisionalSeconds == 5) config.provisionalSeconds = 3;
    }
    if (next == 12) {
      // Schema 12 adds the focus-link token. An upgrading cube is given a fresh
      // one so /focus.json works the moment the firmware lands; nothing on the
      // cube changes visibly, and the owner copies the link from the dashboard
      // when they want the add-on or a shortcut to read it.
      generatePassword(config.focusToken, 16);
    }
    if (next == 13) {
      // Schema 13 dims the glass during a running timer. It arrives switched
      // ON, which is the opposite reading to schemas 10 and 11 - and
      // deliberately so. Those two added things that would have interrupted an
      // owner who never asked for them; this one only makes an idle screen
      // darker, and the cube it lands on is running about eight hours to a
      // charge. Defaulting it off would hide the change from every existing
      // cube behind a setting nobody knew to look for.
      applyTimerDimDefaults(config);
    }
    if (next == 14) {
      applyHabitDefaults(config);
      generatePassword(config.controlToken, 16);
    }
    if (next == 15) {
      // Schema 15 carries "keep the timer bright" over as the top of the new
      // level, and arrives with every other glass setting as it was: the
      // switch offer on its old wait, names at their old size, no gentle start.
      applyGlassDefaults(config);
      config.timerLevel =
          config.keepTimerBright ? TIMER_LEVEL_FULL : TIMER_LEVEL_DIM;
    }
    if (next == 16) {
      // Schema 16 gives the glass an off. An owner still on one of schema 15's
      // named presets is moved to the preset of the same name, which dims an
      // idle clock in minutes rather than a quarter of an hour - that slow dim
      // and the lack of any dark after it are what this schema exists to fix,
      // and a name is a promise about behaviour rather than about figures.
      // Figures the owner typed are left exactly as typed, with an off delay
      // in their own proportion. Either way it arrives ON: it changes only
      // what an unwatched screen does, and a touch or a lift undoes it.
      const PowerSettingsV15 old = {
          config.activeBrightness, config.standbyBrightness,
          config.timerBrightness,
          static_cast<uint16_t>(config.timerDimAfterSeconds),
          config.dimAfterSeconds, config.deepSleepAfterSeconds};
      const uint8_t preset = matchPowerPresetV15(old);
      if (preset != PRESET_CUSTOM) {
        applyPowerSettings(config, legacyPowerPresetValues(preset));
      } else {
        config.screenOffAfterSeconds =
            migratedScreenOffSeconds(config.dimAfterSeconds);
      }
    }
    if (next == 17) {
      // Schema 17 gives side 1 a default of its own (A8): it shipped mint,
      // the break's colour. The stored layout is unchanged; only a side 1
      // still on mint moves, the same reading schema 8 took of a colour.
      for (uint8_t i = 0; i < 4; ++i) {
        config.activities[i].colour =
            sideColourForSchema17(i, config.activities[i].colour);
      }
    }
    if (next == 18) {
      // Schema 18 lets a reminder stand longer than one 2.4 s pulse. Every
      // cube takes the new default: the old length was the complaint.
      config.lifeSupportShowSeconds = LIFE_SHOW_DEFAULT_SECONDS;
    }
    if (next == 19) {
      // Schema 19 appends the release's settings, every one as the cube
      // already behaved: no new network, the 24-hour clock and Monday weeks it
      // has always drawn, quiet hours and insistent finish off, reminders
      // inside sessions only. Large names becomes larger text, and the screen
      // break keeps the length every reminder had. The hydration interval is
      // the owner's and is not touched; only a new cube's pre-fill moved.
      config.s19 = schema19FromSchema18(config.largeNames,
                                        config.lifeSupportShowSeconds);
      // The presets' timer levels rose with this release (Balanced from 12 to
      // 30, the level the owner's bench read at a glance across a desk). A
      // named choice is not stored, so an owner still on one of schema 18's
      // presets exactly would otherwise read Custom; they are moved to the
      // same name. Figures anyone typed are not touched, and nothing but the
      // timer level differs between the two lists.
      const uint8_t preset = matchPowerPresetV18(powerSettingsOf(config));
      if (preset != PRESET_CUSTOM) {
        applyPowerSettings(config, legacyPowerPresetValues(preset));
      }
    }
    if (next == 20) {
      // Schema 20 lets a side go without a daily target. Every target arrives
      // switched on, as every cube has counted until now; the minutes are not
      // touched.
      config.dailyTargetOffMask = 0;
    }
    if (next == 21) {
      // Schema 21 holds the buddy's switches. Every cube takes the buddy as
      // designed, cameos on; an owner who would rather not see them has the
      // switch on Appearance.
      config.buddyFlags = 0;
    }
    config.version = next;
  }
  Log.printf("[config] migrated schema %lu -> %lu\n",
                static_cast<unsigned long>(original),
                static_cast<unsigned long>(config.version));
  return true;
}

void ConfigStore::factoryDefaults() {
  memset(&config_, 0, sizeof(config_));
  config_.version = POMO_CONFIG_SCHEMA_VERSION;

  const char* names[] = {"Deep Work", "Admin", "Learning", "Creative"};
  // Apricot, lilac, coral, lime - the same four accents .activity-card.side-N
  // paints in the browser, so a side is one colour across both surfaces.
  const uint16_t* colours = T_SIDE_DEFAULTS;
  for (uint8_t i = 0; i < 4; ++i) {
    copyText(config_.activities[i].name, sizeof(config_.activities[i].name), names[i]);
    config_.activities[i].colour = colours[i];
    config_.activities[i].enabled = true;
    config_.activities[i].pomodoro = i != 1;
    config_.activities[i].workMinutes = 25;
    config_.activities[i].breakMinutes = 5;
    config_.activities[i].dailyTargetMinutes = 60;
    config_.activities[i].side = i + 1;
  }

  config_.breakPresets[0] = 5;
  config_.breakPresets[1] = 15;
  config_.breakPresets[2] = 30;
  config_.breakPresets[3] = 60;
  config_.provisionalSeconds = 3;
  config_.stableOrientationMs = 800;
  config_.resumeWindowSeconds = 300;
  config_.sessionInactivityMinutes = 30;
  // Balanced, exactly: the middle of POWER_PRESETS is the shipped default, so
  // a cube that has never been configured reads as a name and not as Custom.
  applyPowerPreset(config_, POWER_PRESETS[1]);
  // On for a new cube now that touch wake has passed on the owner's board
  // (HARDWARE_TEST_PLAN.md 5.7). Only here: an upgrading cube keeps whatever it
  // had stored, and nothing sleeps while a timer runs.
  config_.deepSleepEnabled = true;
  // Dark on a new cube (1.2.1). Only here, as with sleep above: an upgrading
  // cube keeps the appearance it had stored, because a stored light is as
  // likely to be the owner's choice as the old default, and the two cannot
  // be told apart.
  config_.darkMode = true;
  copyText(config_.timezone, sizeof(config_.timezone), FACTORY_TIMEZONE);

  // Off on a new cube for the same reason as on an upgraded one: the reminders
  // take the glass, so they are asked for rather than assumed.
  applyLifeSupportDefaults(config_);
  applyHabitDefaults(config_);
  applyGlassDefaults(config_);
  config_.s19 = schema19FirstBoot();
  // Thirty rather than the hour the schema-11 step fills (A62). Every reminder
  // still ships off; only the figure already in the box moves, and only here,
  // so an upgrading owner keeps whatever interval they had.
  config_.lifeSupport[lifeSupportIndex(LifeSupportKind::Hydration)]
      .intervalMinutes = HYDRATION_FIRST_BOOT_MINUTES;
  applyDefaultOrientation(config_);
  regenerateSecurity();
}

void ConfigStore::generateDigits(char* output, size_t digits) {
  for (size_t i = 0; i < digits; ++i) output[i] = '0' + (esp_random() % 10);
  output[digits] = '\0';
}

void ConfigStore::generatePassword(char* output, size_t chars) {
  // Lower case and digits only, minus the letters that are either wide or easy
  // to misread off a small round screen: l and o for their digit twins, and m
  // and w because a string of them is half again as wide as the rest of the
  // alphabet and would not fit the one line the setup screen has for it.
  // Thirty-one characters over ten positions is about 49 bits, which is ample
  // for a network that exists for the length of one setup.
  static const char alphabet[] = "abcdefghijknpqrstuvxyz23456789";
  for (size_t i = 0; i < chars; ++i) {
    output[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
  }
  output[chars] = '\0';
}

void ConfigStore::regeneratePin() {
  // Never the PIN it replaces: a new PIN that happened to equal the old one
  // would leave every browser the owner meant to sign out still signed in.
  char previous[sizeof(config_.devicePin)];
  memcpy(previous, config_.devicePin, sizeof(previous));
  do {
    generateDigits(config_.devicePin, 6);
  } while (strcmp(previous, config_.devicePin) == 0);
}

void ConfigStore::regenerateSecurity() {
  generateDigits(config_.devicePin, 6);
  generatePassword(config_.setupPassword, 12);
  // The focus link is a credential too: regenerating security invalidates it
  // alongside the PIN, so any add-on or shortcut that held the old token stops
  // reading focus state until the owner copies the new link.
  generatePassword(config_.focusToken, 16);
  generatePassword(config_.controlToken, 16);
}

void ConfigStore::validate(DeviceConfig& c) {
  c.version = POMO_CONFIG_SCHEMA_VERSION;
  for (uint8_t i = 0; i < 4; ++i) {
    c.activities[i].name[sizeof(c.activities[i].name) - 1] = '\0';
    if (c.activities[i].name[0] == '\0') snprintf(c.activities[i].name, 25, "Side %u", i + 1);
    c.activities[i].side = i + 1;
    c.activities[i].workMinutes = constrain(c.activities[i].workMinutes, 1, 240);
    c.activities[i].breakMinutes = constrain(c.activities[i].breakMinutes, 1, 120);
    c.activities[i].dailyTargetMinutes = constrain(c.activities[i].dailyTargetMinutes, 1, 1440);
  }
  for (uint8_t i = 0; i < 4; ++i) c.breakPresets[i] = constrain(c.breakPresets[i], 1, 240);
  c.provisionalSeconds = constrain(c.provisionalSeconds, 2, 60);
  c.stableOrientationMs = constrain(c.stableOrientationMs, 300, 5000);
  c.resumeWindowSeconds = constrain(c.resumeWindowSeconds, 30, 1800);
  c.sessionInactivityMinutes =
      constrain(c.sessionInactivityMinutes, 5, 24 * 60);
  c.activeBrightness = constrain(c.activeBrightness, 10, 255);
  c.standbyBrightness = constrain(c.standbyBrightness, 1, 50);
  c.timerBrightness = constrain(c.timerBrightness, 1, 50);
  // Floor of fifteen seconds rather than zero: a timer that dimmed the instant
  // it started would look like a cube that had crashed on being set going.
  c.timerDimAfterSeconds = constrain(c.timerDimAfterSeconds, 15UL, 900UL);
  c.dimAfterSeconds = constrain(c.dimAfterSeconds, 60UL, 86400UL);
  // Zero is never; anything else waits at least as long as the dim, so the
  // glass always passes through dim on its way to dark.
  if (c.screenOffAfterSeconds != 0) {
    c.screenOffAfterSeconds =
        constrain(c.screenOffAfterSeconds, c.dimAfterSeconds, 86400UL);
  }
  c.deepSleepAfterSeconds = constrain(
      c.deepSleepAfterSeconds,
      max(c.dimAfterSeconds, c.screenOffAfterSeconds), 604800UL);
  c.lifeSupportShowSeconds =
      constrain(c.lifeSupportShowSeconds,
                static_cast<uint32_t>(LIFE_SHOW_MIN_SECONDS),
                static_cast<uint32_t>(LIFE_SHOW_MAX_SECONDS));
  c.timezone[sizeof(c.timezone) - 1] = '\0';
  c.wifiSsid[sizeof(c.wifiSsid) - 1] = '\0';
  c.wifiPassword[sizeof(c.wifiPassword) - 1] = '\0';
  c.devicePin[6] = '\0';
  c.setupPassword[16] = '\0';
  c.focusToken[16] = '\0';
  c.controlToken[16] = '\0';
  c.wifiSsid2[sizeof(c.wifiSsid2) - 1] = '\0';
  c.wifiPassword2[sizeof(c.wifiPassword2) - 1] = '\0';
  c.webhookUrl[sizeof(c.webhookUrl) - 1] = '\0';
  validateSchema19(c.s19);
  // Only a plain-http URL is kept. The cube has no certificate store, and a
  // value that is not a URL at all would be retried on every phase change.
  if (strncmp(c.webhookUrl, "http://", 7) != 0) c.webhookUrl[0] = '\0';
  // Zero survives each of these: it is the "off" the form offers.
  if (c.longBreakEvery == 1 || c.longBreakEvery > 8) c.longBreakEvery = 4;
  c.longBreakMinutes = constrain(c.longBreakMinutes, 5, 60);
  // A side colour has a floor, as the manual reminder's ground has (A4): it is
  // the running name's colour on ink and the fill under ink text everywhere
  // else, so a dark pick is lifted towards paper until ink reads on it.
  for (uint8_t i = 0; i < 4; ++i) {
    c.activities[i].colour =
        readableAccentRgb565(c.activities[i].colour, T_INK, T_PAPER);
  }
  if (c.timerLevel > TIMER_LEVEL_FULL) c.timerLevel = TIMER_LEVEL_DIM;
  c.keepTimerBright = c.timerLevel == TIMER_LEVEL_FULL;
  // The form's three waits and "never"; anything else is the old default.
  if (c.switchWaitSeconds != 0 && c.switchWaitSeconds != 10 &&
      c.switchWaitSeconds != 30 && c.switchWaitSeconds != SWITCH_WAIT_NEVER) {
    c.switchWaitSeconds = 0;
  }
  c.gentleStartMask &= 0x0F;
  c.dailyTargetOffMask &= 0x0FU;
  c.buddyFlags &= BUDDY_FLAGS_KNOWN;
  c.idleGuardMinutes = heldIdleGuardMinutes(c.idleGuardMinutes);
  if (c.hyperfocusMinutes != 0) c.hyperfocusMinutes = constrain(c.hyperfocusMinutes, 30, 480);
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    // Zero survives the clamp, deliberately: it is the manual reminder's "no
    // interval yet", and clamping it up to one minute would turn an unset
    // reminder into one that pulses every sixty seconds the moment it is
    // switched on.
    if (c.lifeSupport[i].intervalMinutes > LIFE_SUPPORT_MAX_MINUTES) {
      c.lifeSupport[i].intervalMinutes = LIFE_SUPPORT_MAX_MINUTES;
    }
  }
  c.manualLifeSupportName[sizeof(c.manualLifeSupportName) - 1] = '\0';
  if (c.manualLifeSupportName[0] == '\0') {
    copyText(c.manualLifeSupportName, sizeof(c.manualLifeSupportName),
             "Reminder");
  }
  // Black is the unset value for a stored colour rather than a choice: it is
  // what a corrupt or half-written record reads as, and as a pulse it would be
  // a screen that lights up to no visible difference.
  if (c.manualLifeSupportColour == 0) {
    c.manualLifeSupportColour = T_LIFE_MANUAL_DEFAULT;
  }
  // Applied on the way IN, so the stored colour is the colour the glass will
  // paint and the browser will show back. A pale choice is darkened here rather
  // than compensated for on the render path - see readableGroundRgb565().
  c.manualLifeSupportColour =
      readableGroundRgb565(c.manualLifeSupportColour, T_INK, T_PAPER);
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    // A stored axis that the numbering cannot produce - a wall claiming the
    // glass normal, or the base claiming a horizontal axis - is a corrupt or
    // pre-numbering record rather than a measurement, so that one side falls
    // back to the factory map and re-derives its rotation with it. The old
    // fallback here could write axis 4, which is not an axis at all.
    if (!sideAxisPlausible(side, c.sideAxis[side - 1])) {
      c.sideAxis[side - 1] = defaultSideAxis(side);
    }
    // Re-derived rather than merely masked. Every writer of sideRotation
    // computes it from the axis, and the paused screens now take their turn
    // from the measured axis directly, so a stored rotation that disagreed with
    // its own axis would put those screens and the hand-overs at different
    // angles for the same face. Deriving it here makes the two the same fact.
    c.sideRotation[side - 1] = rotationForAxis(c.sideAxis[side - 1]);
  }
}

bool ConfigStore::save() {
  validate(config_);
  applyAppearance();
  return preferences_.putBytes("config", &config_, sizeof(config_)) == sizeof(config_);
}

// The stored appearance and the palette the renderer reads are one fact, so
// they are made to agree here rather than at each of the places that can change
// it - the web form, the menu entry, a migration, a factory reset. Called on
// every load and every save, which between them are every moment the setting
// can move.
void ConfigStore::applyAppearance() { setThemeDark(config_.darkMode); }

bool ConfigStore::markSetupComplete() {
  if (!calibrationComplete(calibrationMask_)) return false;
  if (preferences_.putBool("setupDone", true) == 0) return false;
  setupComplete_ = true;
  return true;
}

// The flag is set in RAM first and written only on its first transition, so
// an add-on polling every few seconds costs flash one write in its lifetime.
void ConfigStore::loadBatteryLearning() {
  batteryLearning_ = BatteryLearning{};
  if (preferences_.getBytesLength("battLearn") == sizeof(batteryLearning_)) {
    preferences_.getBytes("battLearn", &batteryLearning_, sizeof(batteryLearning_));
    // Another version's bytes are not this one's fields: start again rather
    // than read a rate out of what used to be a timestamp.
    if (batteryLearning_.version != BATTERY_LEARNING_VERSION) {
      batteryLearning_ = BatteryLearning{};
    }
  }
  batteryLearningValidate(batteryLearning_);
}

bool ConfigStore::saveBatteryLearning() {
  batteryLearningValidate(batteryLearning_);
  return preferences_.putBytes("battLearn", &batteryLearning_, sizeof(batteryLearning_)) ==
         sizeof(batteryLearning_);
}

void ConfigStore::markFocusLinkUsed() {
  if (focusLinkUsed_) return;
  focusLinkUsed_ = true;
  preferences_.putBool("focusUsed", true);
}

// Written only when the count moves, which is at most LESSON_USES times a
// lesson: noteLessonUse() returns the word unchanged once a lesson is learned.
void ConfigStore::noteLesson(Lesson lesson) {
  const uint16_t next = noteLessonUse(taught_, lesson);
  if (next == taught_) return;
  taught_ = next;
  preferences_.putUShort("taught", taught_);
}

void ConfigStore::rememberViews(uint8_t memory) {
  if (memory == viewMemory_) return;
  viewMemory_ = memory;
  preferences_.putUChar("views", viewMemory_);
}

bool ConfigStore::sideCalibrated(uint8_t side) const {
  return side >= 1 && side <= 5 && (calibrationMask_ & (1U << (side - 1)));
}

bool ConfigStore::markSideCalibrated(uint8_t side) {
  if (side < 1 || side > 5) return false;
  const uint8_t updatedMask = calibrationMask_ | (1U << (side - 1));
  if (preferences_.putUChar("calMask", updatedMask) != sizeof(updatedMask)) {
    return false;
  }
  calibrationMask_ = updatedMask;
  return true;
}

SideCapture ConfigStore::captureSideCalibration(uint8_t side, int8_t axis) {
  if (side < 1 || side > POMO_SIDES || axis == 0 || abs(axis) > 3) {
    return SideCapture::UnknownSide;
  }
  // The numbering itself says which orientations a side can legally measure,
  // so a face resting on the desk that contradicts its own numeral is caught
  // here rather than stored and puzzled over later.
  if (!sideAxisPlausible(side, axis)) {
    return wallAxis(axis) ? SideCapture::WantsBase : SideCapture::WantsWall;
  }
  for (uint8_t other = 1; other <= POMO_SIDES; ++other) {
    if (other != side && sideCalibrated(other) &&
        config_.sideAxis[other - 1] == axis) {
      return SideCapture::AxisInUse;
    }
  }

  config_.sideAxis[side - 1] = axis;
  config_.sideRotation[side - 1] = rotationForAxis(axis);
  if (!save() || !markSideCalibrated(side)) return SideCapture::StorageFailed;
  return SideCapture::Saved;
}

void ConfigStore::clearCalibration() {
  calibrationMask_ = 0;
  preferences_.putUChar("calMask", calibrationMask_);
}

bool ConfigStore::useDefaultCalibration() {
  applyDefaultOrientation(config_);
  if (!save()) return false;
  constexpr uint8_t defaultMask = 0x1F;
  if (preferences_.putUChar("calMask", defaultMask) != sizeof(defaultMask)) {
    return false;
  }
  calibrationMask_ = defaultMask;
  return true;
}

// Every namespace found in the partition rather than a list of the ones this
// firmware knows today. A list is the thing that goes stale: the next feature
// to keep something in NVS would survive a factory reset without anyone
// noticing, and the owner was promised everything. Namespaces are gathered
// first and erased afterwards, because erasing under a live iterator is not
// something the NVS API promises to tolerate.
bool ConfigStore::eraseEverything() {
  preferences_.end();
  constexpr uint8_t MAX_NAMESPACES = 24;
  char names[MAX_NAMESPACES][NVS_KEY_NAME_MAX_SIZE];
  uint8_t count = 0;
  nvs_iterator_t it = nullptr;
  esp_err_t err = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it);
  while (err == ESP_OK && it) {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);
    bool seen = false;
    for (uint8_t i = 0; i < count; ++i) {
      if (strcmp(names[i], info.namespace_name) == 0) {
        seen = true;
        break;
      }
    }
    if (!seen && count < MAX_NAMESPACES) {
      strncpy(names[count], info.namespace_name, NVS_KEY_NAME_MAX_SIZE - 1);
      names[count][NVS_KEY_NAME_MAX_SIZE - 1] = '\0';
      ++count;
    }
    err = nvs_entry_next(&it);
  }
  nvs_release_iterator(it);
  bool ok = true;
  for (uint8_t i = 0; i < count; ++i) {
    nvs_handle_t handle;
    if (nvs_open(names[i], NVS_READWRITE, &handle) != ESP_OK) {
      ok = false;
      continue;
    }
    if (nvs_erase_all(handle) != ESP_OK || nvs_commit(handle) != ESP_OK) ok = false;
    nvs_close(handle);
  }
  Log.printf("[reset] %u NVS namespaces erased%s\n", count, ok ? "" : ", some failed");
  return ok;
}
