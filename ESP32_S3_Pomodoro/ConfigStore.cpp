#include "ConfigStore.h"
#include "DiagnosticLog.h"
#include "Theme.h"
#include "FirmwareInfo.h"

#include <esp_system.h>
#include <nvs.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

namespace {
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

void applyDefaultOrientation(DeviceConfig& config) {
  // Both halves come from CoreSides.h so the numbering lives in exactly one
  // place: defaultSideAxis() states which face is which, and rotationForAxis()
  // turns that into a screen rotation. Calibration can replace the result
  // later without changing any other setting.
  for (uint8_t side = 1; side <= POMO_SIDES; ++side) {
    config.sideAxis[side - 1] = defaultSideAxis(side);
    config.sideRotation[side - 1] = rotationForAxis(defaultSideAxis(side));
  }
}
}  // namespace

// A record of this firmware's schema is read only when its size is
// sizeof(DeviceConfig), so a field added without a new schema number would
// make every cube, on its first start after the update, a new cube - Wi-Fi,
// PIN and calibration gone - and the update would still confirm itself on the
// setup network. The size is pinned to the schema here: moving one without the
// other does not build. A new schema updates both numbers, and adds the step
// that carries schema 22 forward.
static_assert(POMO_CONFIG_SCHEMA_VERSION != 22 || sizeof(DeviceConfig) == 952,
              "DeviceConfig changed size: a new layout needs a new "
              "POMO_CONFIG_SCHEMA_VERSION, and this check updated to match");

// Every settings record from schema 22 - 2.1.1's - to this firmware's own is
// read, an older one carried forward by loadStoredConfig() (PRODUCT_GUIDELINES.md,
// Every format from 2.1.1 on is read). Anything else in NVS - a later firmware's
// record, a short write, nothing at all - makes this a new cube: first-time
// setup on the defaults, with the calibration, the lessons, the remembered
// views, the focus link's first read and the dashboard's first opening
// forgotten with it, since each belonged to the setup that is being replaced.
// What the cube has learned about its cell is kept: it is a fact about the
// battery rather than a setting, and versioned on its own.
bool ConfigStore::begin() {
  if (!preferences_.begin("pomocube", false)) return false;
  setupComplete_ = preferences_.getBool("setupDone", false);
  focusLinkUsed_ = preferences_.getBool("focusUsed", false);
  dashboardOpened_ = preferences_.getBool("dashSeen", false);
  taught_ = preferences_.getUShort("taught", 0);
  viewMemory_ = viewMemoryLoaded(preferences_.getUChar("views", 0),
                                 preferences_.isKey("views"));
  calibrationMask_ = preferences_.getUChar("calMask", 0);
  loadBatteryLearning();

  const size_t storedSize = preferences_.getBytesLength("config");
  bool loaded = false;
  uint32_t storedSchema = 0;
  if (storedSize >= sizeof(uint32_t) && storedSize <= POMO_CONFIG_MAX_STORED_BYTES) {
    // Whatever size is stored, not only this build's: a record from an
    // older schema is a different size and is carried forward, not refused.
    // Read whole into a copy first, so a refused record leaves nothing of
    // itself in config_. On the heap: 2 KB is a large share of the loop
    // task's stack, and this runs once.
    uint8_t* stored = static_cast<uint8_t*>(malloc(storedSize));
    if (stored != nullptr) {
      if (preferences_.getBytes("config", stored, storedSize) == storedSize) {
        memcpy(&storedSchema, stored, sizeof(storedSchema));
        loaded = loadStoredConfig(stored, storedSize, POMO_CONFIG_SCHEMA_VERSION, config_);
      }
      free(stored);
    }
  }
  if (!loaded) {
    Log.printf("[config] no settings record from schema %lu to %lu (%u bytes "
               "stored); starting first-time setup\n",
               static_cast<unsigned long>(POMO_CONFIG_OLDEST_SCHEMA),
               static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION),
               static_cast<unsigned>(storedSize));
    startAsNewCube();
    return save();
  }
  validate(config_);

  // An interrupted NVS write can leave the AP password or login PIN empty. An
  // invalid WPA2 password makes softAP() fail completely, which is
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
  // A record carried forward from an older schema is written back in this
  // one at once, so the old layout is read once rather than on every start.
  const bool carried = storedSchema != POMO_CONFIG_SCHEMA_VERSION;
  if (carried) {
    Log.printf("[config] settings carried from schema %lu to %lu\n",
               static_cast<unsigned long>(storedSchema),
               static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION));
  }
  return repairedSecurity || carried ? save() : true;
}

void ConfigStore::startAsNewCube() {
  factoryDefaults();
  setupComplete_ = false;
  focusLinkUsed_ = false;
  dashboardOpened_ = false;
  calibrationMask_ = 0;
  taught_ = 0;
  viewMemory_ = viewMemoryDefault();
  preferences_.putBool("setupDone", false);
  preferences_.putBool("focusUsed", false);
  preferences_.putBool("dashSeen", false);
  preferences_.putUChar("calMask", 0);
  preferences_.putUShort("taught", taught_);
  preferences_.putUChar("views", viewMemory_);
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
  // On, now that touch wake has passed on the owner's board
  // (HARDWARE_TEST_PLAN.md 5.7). Nothing sleeps while a timer runs.
  config_.deepSleepEnabled = true;
  copyText(config_.timezone, sizeof(config_.timezone), FACTORY_TIMEZONE);

  // The reminders ship switched off - the whole system and all four of them -
  // with the interval each is meant to run at already in the field. Off is not
  // timidity: a reminder takes the glass from whatever is on it, so it is the
  // owner's to ask for, and a pre-filled interval is what makes asking cost
  // one checkbox. The manual reminder gets no interval, because it has no
  // natural one to guess: zero means "not set" and never fires;
  // lifeSupportArmed() is where the two halves are read together.
  config_.lifeSupportEnabled = false;
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    config_.lifeSupport[i].enabled = false;
    config_.lifeSupport[i].intervalMinutes = LIFE_SUPPORT_DEFAULT_MINUTES[i];
  }
  config_.manualLifeSupportColour = T_LIFE_MANUAL_DEFAULT;
  copyText(config_.manualLifeSupportName,
           sizeof(config_.manualLifeSupportName), "Reminder");
  config_.lifeSupportShowSeconds = LIFE_SHOW_DEFAULT_SECONDS;

  // Long breaks and the idle guard arrive on: each removes a step or a wrong
  // total. The idle guard does take the glass from a running timer, and is on
  // regardless, because the total it protects - an evening left running - is
  // the wronger of the two; it only asks after 90 untouched minutes. The
  // hyperfocus nudge takes the glass from someone who is working, so it
  // arrives off, as the reminders do.
  config_.offlineMode = false;
  config_.longBreakEvery = 4;
  config_.longBreakMinutes = 15;
  config_.idleGuardMinutes = 90;
  config_.hyperfocusMinutes = 0;

  config_.timerLevel = TIMER_LEVEL_DIM;
  config_.switchWaitSeconds = 0;
  config_.gentleStartMask = 0;
  config_.dailyTargetOffMask = 0;
  config_.buddyFlags = 0;
  // The appearance (dark), the clock, the extra networks and every field that
  // schema 22 adds with no control yet: extendedSettingsFirstBoot().
  config_.ext = extendedSettingsFirstBoot();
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
  c.manualLifeSupportName[sizeof(c.manualLifeSupportName) - 1] = '\0';
  validateExtendedSettings(c.ext);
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
  // The form's three waits and "never"; anything else is the old default.
  if (c.switchWaitSeconds != 0 && c.switchWaitSeconds != 10 &&
      c.switchWaitSeconds != 30 && c.switchWaitSeconds != SWITCH_WAIT_NEVER) {
    c.switchWaitSeconds = 0;
  }
  c.gentleStartMask &= 0x0F;
  c.dailyTargetOffMask &= 0x0FU;
  holdStoredBool(c.offlineMode);
  holdStoredBool(c.deepSleepEnabled);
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
    // glass normal, or the base claiming a horizontal axis - is a corrupt
    // record rather than a measurement, so that one side falls back to the
    // factory map and re-derives its rotation with it.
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
// it - the web form, the menu entry, a factory reset. Called on every load and
// every save, which between them are every moment the setting can move.
//
// Follow the time is the exception: which of the two it is depends on the
// clock, which this side does not read, so AppController::updateAppearance()
// keeps the palette in step with the hour on every pass. Here it is only set
// to dark the first time, so the cube boots in the appearance it waits in
// until the time is known, and a save during the day does not flash it.
void ConfigStore::applyAppearance() {
  const uint8_t mode = config_.ext.appearanceMode;
  if (mode != APPEARANCE_FOLLOW_TIME || !appearanceApplied_) {
    setThemeDark(appearanceDarkAt(mode, MINUTE_OF_DAY_UNKNOWN,
                                  config_.ext.lightFromMinute,
                                  config_.ext.darkFromMinute));
  }
  appearanceApplied_ = true;
}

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

void ConfigStore::markDashboardOpened() {
  if (dashboardOpened_) return;
  dashboardOpened_ = true;
  preferences_.putBool("dashSeen", true);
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
  if (axisTakenByOther(side, axis)) return SideCapture::AxisInUse;

  config_.sideAxis[side - 1] = axis;
  config_.sideRotation[side - 1] = rotationForAxis(axis);
  if (!save() || !markSideCalibrated(side)) return SideCapture::StorageFailed;
  return SideCapture::Saved;
}

bool ConfigStore::axisTakenByOther(uint8_t side, int8_t axis) const {
  for (uint8_t other = 1; other <= POMO_SIDES; ++other) {
    if (other != side && sideCalibrated(other) &&
        config_.sideAxis[other - 1] == axis) {
      return true;
    }
  }
  return false;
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
