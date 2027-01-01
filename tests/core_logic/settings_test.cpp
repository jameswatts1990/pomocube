// Host tests for CoreSettings.h, one of the topic headers CoreLogic.h includes.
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

void testSettings() {
  // -------------------------------------------------------------------------
  // The stored record: schema 22, 2.1.1's, and every later one
  // -------------------------------------------------------------------------
  {
    static_assert(POMO_CONFIG_SCHEMA_VERSION == 22, "2.0 starts at schema 22");
    // A record in every field, as a cube that has been used would hold one.
    DeviceConfig saved;
    memset(&saved, 0, sizeof(saved));
    saved.version = POMO_CONFIG_SCHEMA_VERSION;
    strcpy(saved.activities[0].name, "Writing");
    saved.activities[2].dailyTargetMinutes = 95;
    saved.breakPresets[3] = 45;
    saved.activeBrightness = 120;
    saved.screenOffAfterSeconds = 900;
    strcpy(saved.wifiSsid2, "Office");
    strcpy(saved.devicePin, "042917");
    saved.sideAxis[4] = -3;
    saved.lifeSupport[1].intervalMinutes = 45;
    saved.dailyTargetOffMask = 0x05;
    saved.buddyFlags = BUDDY_NO_DAY_CAMEOS;
    saved.ext = extendedSettingsFirstBoot();
    saved.ext.restDayMask = 0x41;  // Saturday and Sunday.
    saved.ext.weeklyTargetOnMask = 0x02;
    saved.ext.weeklyTargetMinutes[1] = 120;
    saved.ext.appearanceMode = APPEARANCE_FOLLOW_TIME;
    saved.ext.nightBrightnessEnabled = true;
    saved.ext.nightScalePercent = 30;
    saved.ext.updateNotice = false;  // Not the default, so the round trip shows.
    // Round trip: the bytes NVS holds come back as the record that was saved.
    uint8_t blob[sizeof(DeviceConfig)];
    memcpy(blob, &saved, sizeof(saved));
    DeviceConfig loaded;
    memset(&loaded, 0xA5, sizeof(loaded));
    assert(readStoredConfig(blob, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(memcmp(&loaded, &saved, sizeof(saved)) == 0);
    assert(strcmp(loaded.activities[0].name, "Writing") == 0);
    assert(loaded.ext.appearanceMode == APPEARANCE_FOLLOW_TIME);
    assert(loaded.ext.weeklyTargetMinutes[1] == 120);

    // readStoredConfig reads the running schema only, refusing any other
    // whole with nothing of it read; an older record is loadStoredConfig's to
    // carry forward. 21 is 1.4 and 1.5's; 23 is a later firmware's; 0 is
    // erased or never written.
    const uint32_t others[] = {0, 3, 20, 21, 23, 0xFFFFFFFFu};
    for (uint32_t version : others) {
      DeviceConfig stale = saved;
      stale.version = version;
      memcpy(blob, &stale, sizeof(stale));
      DeviceConfig untouched;
      memset(&untouched, 0xA5, sizeof(untouched));
      const DeviceConfig before = untouched;
      assert(!readStoredConfig(blob, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, untouched));
      assert(memcmp(&untouched, &before, sizeof(before)) == 0);
    }
    // Schema 22 at any other size - an older layout that happens to carry the
    // number, a short write, nothing at all - is refused too.
    memcpy(blob, &saved, sizeof(saved));
    assert(!readStoredConfig(blob, sizeof(blob) - 4, POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(!readStoredConfig(blob, 0, POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(!readStoredConfig(nullptr, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, loaded));
    // loadStoredConfig, which ConfigStore reads through, takes this schema and
    // every older one back to 2.1.1's (compat_test.cpp reads 2.1.1's record);
    // a newer firmware's record, one from before 2.1.1 or a torn write that
    // leaves no schema is a new cube, and out is left as it was.
    assert(POMO_CONFIG_OLDEST_SCHEMA <= POMO_CONFIG_SCHEMA_VERSION);
    memset(&loaded, 0xA5, sizeof(loaded));
    assert(loadStoredConfig(blob, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(memcmp(&loaded, &saved, sizeof(saved)) == 0);
    for (uint32_t schema : {0u, POMO_CONFIG_OLDEST_SCHEMA - 1, POMO_CONFIG_SCHEMA_VERSION + 1,
                            0xFFFFFFFFu}) {
      DeviceConfig copy = saved;
      copy.version = schema;
      memcpy(blob, &copy, sizeof(copy));
      DeviceConfig untouched;
      memset(&untouched, 0xA5, sizeof(untouched));
      const DeviceConfig before = untouched;
      assert(!loadStoredConfig(blob, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, untouched));
      assert(memcmp(&untouched, &before, sizeof(before)) == 0);
    }
    memcpy(blob, &saved, sizeof(saved));
    assert(!loadStoredConfig(blob, 3, POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(!loadStoredConfig(blob, sizeof(blob) - 4, POMO_CONFIG_SCHEMA_VERSION, loaded));
    assert(!loadStoredConfig(nullptr, sizeof(blob), POMO_CONFIG_SCHEMA_VERSION, loaded));
    // A day cameo bit is a known one, so validation keeps it.
    assert((BUDDY_FLAGS_KNOWN & BUDDY_NO_DAY_CAMEOS) != 0);
  }

  // -------------------------------------------------------------------------
  // Named settings groups
  // -------------------------------------------------------------------------
  {
    // Every preset resolves back to itself. This is what lets the browser store
    // nothing: the page reads the name off the fields it already had.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPreset(POWER_PRESETS[index].values) == index);
    }
    for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
      assert(matchDeskPreset(DESK_PRESETS[index].values) == index);
    }
    for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
      assert(matchReminderCadence(REMINDER_CADENCES[index].intervalMinutes) ==
             index);
    }

    // The middle entry is the shipped configuration exactly, so a cube that has
    // never been configured reads as Balanced rather than as Custom. These are
    // ConfigStore::factoryDefaults(); if that file moves a default, this fails
    // rather than the owner quietly losing the name for their settings.
    const PowerSettings shippedPower = {60, 3, 30, 60, 120UL, 600UL, 3600UL};
    assert(matchPowerPreset(shippedPower) == 1);
    // Balanced's timer level is the one the owner's bench read at a glance
    // across a desk (HARDWARE_TEST_PLAN.md 5.8), and the levels rise down the
    // list, so Brightest is never dimmer than Balanced.
    assert(POWER_PRESETS[1].values.timerBrightness == 30);
    for (uint8_t index = 1; index < POWER_PRESET_COUNT; ++index) {
      assert(POWER_PRESETS[index].values.timerBrightness >
             POWER_PRESETS[index - 1].values.timerBrightness);
    }
    const DeskSettings shippedDesk = {3, 800};
    assert(matchDeskPreset(shippedDesk) == 1);
    // Regular is what a new cube ships with, the drink at half an hour (A62).
    assert(matchReminderCadence(LIFE_SUPPORT_DEFAULT_MINUTES) == 1);

    // One field moved by hand is Custom, not the nearest neighbour. The page
    // opens its Advanced block on this and says so.
    PowerSettings edited = POWER_PRESETS[1].values;
    edited.activeBrightness = 137;
    assert(matchPowerPreset(edited) == PRESET_CUSTOM);
    DeskSettings nudged = DESK_PRESETS[1].values;
    nudged.stableOrientationMs = 1234;
    assert(matchDeskPreset(nudged) == PRESET_CUSTOM);

    // Every value sits inside the range the save path clamps to, or a preset
    // would be altered on the way in and never match itself again. The bounds
    // are ConfigStore::validate()'s, mirrored by the form's min and max.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      const PowerSettings& v = POWER_PRESETS[index].values;
      assert(v.activeBrightness >= 10 && v.activeBrightness <= 255);
      assert(v.standbyBrightness >= 1 && v.standbyBrightness <= 50);
      assert(v.timerBrightness >= 1 && v.timerBrightness <= 50);
      assert(v.timerDimAfterSeconds >= 15 && v.timerDimAfterSeconds <= 900);
      assert(v.dimAfterSeconds >= 60UL && v.dimAfterSeconds <= 86400UL);
      // validate() raises the sleep delay to the dim delay whenever it is set
      // below it, so a preset that broke this would not survive its own save.
      assert(v.deepSleepAfterSeconds >= v.dimAfterSeconds);
      // The off delay sits between the dim and the sleep, as validate()
      // holds it: zero, or no sooner than the dim and no later than a day.
      assert(v.screenOffAfterSeconds == 0 ||
             (v.screenOffAfterSeconds >= v.dimAfterSeconds &&
              v.screenOffAfterSeconds <= 86400UL));
      assert(v.deepSleepAfterSeconds >= v.screenOffAfterSeconds);
      assert(v.deepSleepAfterSeconds <= 604800UL);
      // And neither dim may outrank the level it is dimming from, or
      // phaseBrightness() clamps it and the preset stops matching.
      assert(v.standbyBrightness < v.activeBrightness);
      assert(v.timerBrightness < v.activeBrightness);
    }
    for (uint8_t index = 0; index < DESK_PRESET_COUNT; ++index) {
      const DeskSettings& v = DESK_PRESETS[index].values;
      assert(v.provisionalSeconds >= 2 && v.provisionalSeconds <= 60);
      assert(v.stableOrientationMs >= 300 && v.stableOrientationMs <= 5000);
    }
    for (uint8_t index = 0; index < REMINDER_CADENCE_COUNT; ++index) {
      for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
        const uint16_t minutes = REMINDER_CADENCES[index].intervalMinutes[kind];
        // One rather than zero: zero is "not set", which is the manual
        // reminder's shipped state and never a rhythm the product offers.
        assert(minutes >= 1 && minutes <= LIFE_SUPPORT_MAX_MINUTES);
      }
    }
  }

  // -------------------------------------------------------------------------
  // Which control the owner moved
  // -------------------------------------------------------------------------
  {
    // Moving the row wins: the numbers that arrived with it are the ones it was
    // chosen to replace. This is the case that used to make a preset appear to
    // do nothing at all.
    assert(presetChosen(0, 1, POWER_PRESET_COUNT));
    assert(presetChosen(2, 1, POWER_PRESET_COUNT));
    // An old page's Brightest, the fourth row, is not a row any more.
    assert(!presetChosen(3, 1, POWER_PRESET_COUNT));

    // Leaving it alone does not: the numbers underneath are then the intent,
    // which is how an edit under Advanced survives a save.
    assert(!presetChosen(1, 1, POWER_PRESET_COUNT));

    // A page showing Custom checks no row at all, so nothing is posted and the
    // fallback arrives on both sides. That is the untouched Custom case, and it
    // must read as untouched rather than as a choice.
    assert(!presetChosen(PRESET_CUSTOM, PRESET_CUSTOM, POWER_PRESET_COUNT));

    // Coming off Custom by picking a row is a choice.
    assert(presetChosen(2, PRESET_CUSTOM, POWER_PRESET_COUNT));

    // Nothing out of range is ever a choice, whatever it is compared against -
    // a posted index the table does not have would otherwise index past it.
    assert(!presetChosen(PRESET_CUSTOM, 1, POWER_PRESET_COUNT));
    assert(!presetChosen(POWER_PRESET_COUNT, 1, POWER_PRESET_COUNT));
    assert(!presetChosen(-1, 1, POWER_PRESET_COUNT));

    // The same rule serves the shorter tables.
    assert(presetChosen(0, 2, DESK_PRESET_COUNT));
    assert(!presetChosen(DESK_PRESET_COUNT, 0, DESK_PRESET_COUNT));
    assert(presetChosen(2, 1, REMINDER_CADENCE_COUNT));
    assert(!presetChosen(REMINDER_CADENCE_COUNT, 1, REMINDER_CADENCE_COUNT));
  }

  // The extended settings: first boot, and the range checks.
  {
    const ExtendedSettings fresh = extendedSettingsFirstBoot();
    assert(fresh.wifiSsid3[0] == '\0' && fresh.wifiPassword3[0] == '\0');
    assert(fresh.wifiSsid4[0] == '\0' && fresh.wifiPassword4[0] == '\0');
    assert(fresh.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(fresh.lastJoinedNetwork == 0);
    assert(fresh.clockFormat == CLOCK_FORMAT_24H);
    assert(fresh.dateOrder == DATE_ORDER_DAY_MONTH);
    assert(fresh.weekStart == WEEK_START_MONDAY);
    assert(!fresh.quietHoursEnabled);
    assert(fresh.quietStartMinute == 22 * 60);
    assert(fresh.quietEndMinute == 7 * 60);
    assert(!fresh.insistentFinish);
    assert(!fresh.largerText);
    assert(fresh.travelQuiet);
    assert(!fresh.remindOutsideSessions);
    assert(fresh.workdayStartMinute == 9 * 60);
    assert(fresh.workdayEndMinute == 17 * 60 + 30);
    assert(fresh.screenBreakShowSeconds == 10);
    // Schema 22's new fields, which have no control yet: no rest days, weekly
    // targets off with five hours in the box, dark, night brightness off,
    // no update notice.
    assert(fresh.restDayMask == 0);
    assert(fresh.weeklyTargetOnMask == 0);
    for (uint8_t i = 0; i < 4; ++i) {
      assert(fresh.weeklyTargetMinutes[i] == WEEKLY_TARGET_DEFAULT_MINUTES);
    }
    assert(fresh.appearanceMode == APPEARANCE_DARK && appearanceDark(fresh.appearanceMode));
    assert(!appearanceDark(APPEARANCE_LIGHT));
    // The stored choice alone: Follow the time is neither.
    assert(!appearanceDark(APPEARANCE_FOLLOW_TIME));
    assert(fresh.lightFromMinute == 7 * 60 && fresh.darkFromMinute == 19 * 60);
    assert(!fresh.nightBrightnessEnabled);
    assert(fresh.nightScalePercent == 50);
    assert(fresh.nightStartMinute == 22 * 60 && fresh.nightEndMinute == 7 * 60);
    assert(fresh.updateNotice);
    // The defaults are themselves valid: validating them changes nothing.
    ExtendedSettings checked = fresh;
    validateExtendedSettings(checked);
    assert(memcmp(&checked, &fresh, sizeof(fresh)) == 0);

    // Range checks. A corrupt record - every byte 0xFF, as erased flash reads -
    // comes back with each field on its default and every string terminated.
    ExtendedSettings corrupt;
    memset(&corrupt, 0xFF, sizeof(corrupt));
    validateExtendedSettings(corrupt);
    assert(strlen(corrupt.wifiSsid3) == sizeof(corrupt.wifiSsid3) - 1);
    assert(strlen(corrupt.wifiPassword3) == sizeof(corrupt.wifiPassword3) - 1);
    assert(strlen(corrupt.wifiSsid4) == sizeof(corrupt.wifiSsid4) - 1);
    assert(strlen(corrupt.wifiPassword4) == sizeof(corrupt.wifiPassword4) - 1);
    assert(corrupt.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(corrupt.lastJoinedNetwork == 0);
    assert(corrupt.clockFormat == CLOCK_FORMAT_24H);
    assert(corrupt.dateOrder == DATE_ORDER_DAY_MONTH);
    assert(corrupt.weekStart == WEEK_START_MONDAY);
    assert(corrupt.quietStartMinute == 22 * 60);
    assert(corrupt.quietEndMinute == 7 * 60);
    assert(corrupt.workdayStartMinute == 9 * 60);
    assert(corrupt.workdayEndMinute == 17 * 60 + 30);
    assert(corrupt.screenBreakShowSeconds == 60);
    assert(corrupt.restDayMask == REST_DAY_MASK_ALL);
    assert(corrupt.weeklyTargetOnMask == 0x0F);
    for (uint8_t i = 0; i < 4; ++i) {
      assert(corrupt.weeklyTargetMinutes[i] == WEEKLY_TARGET_DEFAULT_MINUTES);
    }
    assert(corrupt.appearanceMode == APPEARANCE_DARK);
    assert(corrupt.lightFromMinute == 7 * 60 && corrupt.darkFromMinute == 19 * 60);
    assert(corrupt.nightScalePercent == 50);
    assert(corrupt.nightStartMinute == 22 * 60 && corrupt.nightEndMinute == 7 * 60);
    uint8_t night = 0, notice = 0;
    memcpy(&night, &corrupt.nightBrightnessEnabled, 1);
    memcpy(&notice, &corrupt.updateNotice, 1);
    assert(night == 1 && notice == 1);

    // Every legal value survives.
    ExtendedSettings chosen = fresh;
    chosen.networkJoinOrder = NETWORK_ORDER_BY_SLOT;
    chosen.lastJoinedNetwork = 4;
    chosen.clockFormat = CLOCK_FORMAT_12H;
    chosen.dateOrder = DATE_ORDER_MONTH_DAY;
    chosen.weekStart = WEEK_START_SUNDAY;
    chosen.quietStartMinute = 0;
    chosen.quietEndMinute = 23 * 60 + 59;
    chosen.workdayStartMinute = 23 * 60 + 59;
    chosen.workdayEndMinute = 0;
    chosen.screenBreakShowSeconds = 20;
    chosen.restDayMask = 0x7F;
    chosen.weeklyTargetOnMask = 0x0F;
    chosen.weeklyTargetMinutes[0] = WEEKLY_TARGET_MIN_MINUTES;
    chosen.weeklyTargetMinutes[3] = WEEKLY_TARGET_MAX_MINUTES;
    chosen.appearanceMode = APPEARANCE_LIGHT;
    chosen.lightFromMinute = 0;
    chosen.darkFromMinute = 23 * 60 + 59;
    chosen.nightBrightnessEnabled = true;
    chosen.nightScalePercent = NIGHT_SCALE_MIN_PERCENT;
    chosen.nightStartMinute = 21 * 60 + 30;
    chosen.nightEndMinute = 6 * 60;
    chosen.updateNotice = false;
    strcpy(chosen.wifiSsid4, "Office");
    strcpy(chosen.wifiPassword4, "correct horse");
    const ExtendedSettings before = chosen;
    validateExtendedSettings(chosen);
    assert(memcmp(&chosen, &before, sizeof(chosen)) == 0);
    // And one past each edge does not.
    chosen.lastJoinedNetwork = NETWORK_SLOTS + 1;
    chosen.networkJoinOrder = 2;
    chosen.quietStartMinute = 24 * 60;
    chosen.workdayEndMinute = 24 * 60;
    chosen.screenBreakShowSeconds = 2;
    chosen.restDayMask = 0x80 | 0x01;
    chosen.weeklyTargetOnMask = 0x10 | 0x02;
    chosen.weeklyTargetMinutes[0] = WEEKLY_TARGET_MIN_MINUTES - 1;
    chosen.weeklyTargetMinutes[3] = WEEKLY_TARGET_MAX_MINUTES + 1;
    chosen.appearanceMode = APPEARANCE_FOLLOW_TIME + 1;
    chosen.darkFromMinute = 24 * 60;
    chosen.nightScalePercent = NIGHT_SCALE_MAX_PERCENT + 1;
    chosen.nightEndMinute = 24 * 60;
    validateExtendedSettings(chosen);
    assert(chosen.restDayMask == 0x01);
    assert(chosen.weeklyTargetOnMask == 0x02);
    assert(chosen.weeklyTargetMinutes[0] == WEEKLY_TARGET_DEFAULT_MINUTES);
    assert(chosen.weeklyTargetMinutes[3] == WEEKLY_TARGET_DEFAULT_MINUTES);
    assert(chosen.appearanceMode == APPEARANCE_DARK);
    assert(chosen.darkFromMinute == 19 * 60);
    assert(chosen.nightScalePercent == 50);
    assert(chosen.nightEndMinute == 7 * 60);
    chosen.nightScalePercent = NIGHT_SCALE_MIN_PERCENT - 1;
    validateExtendedSettings(chosen);
    assert(chosen.nightScalePercent == 50);
    assert(chosen.lastJoinedNetwork == 0);
    assert(chosen.networkJoinOrder == NETWORK_ORDER_LAST_SUCCESS);
    assert(chosen.quietStartMinute == 22 * 60);
    assert(chosen.workdayEndMinute == 17 * 60 + 30);
    assert(chosen.screenBreakShowSeconds == 3);
    assert(validMinuteOfDay(0) && validMinuteOfDay(1439));
    assert(!validMinuteOfDay(1440));

    // The idle guard keeps off, and the 15, 30 and 45 minute presets.
    assert(heldIdleGuardMinutes(0) == 0);
    assert(heldIdleGuardMinutes(15) == 15);
    assert(heldIdleGuardMinutes(30) == 30);
    assert(heldIdleGuardMinutes(45) == 45);
    assert(heldIdleGuardMinutes(90) == 90);
    assert(heldIdleGuardMinutes(480) == 480);
    assert(heldIdleGuardMinutes(1) == 15);
    assert(heldIdleGuardMinutes(481) == 480);
  }

  // Appearance by the time of day (E2).
  {
    const uint16_t L = 7 * 60, D = 19 * 60;
    // Light and Dark ignore the clock entirely.
    assert(!appearanceDarkAt(APPEARANCE_LIGHT, 23 * 60, L, D));
    assert(!appearanceDarkAt(APPEARANCE_LIGHT, MINUTE_OF_DAY_UNKNOWN, L, D));
    assert(appearanceDarkAt(APPEARANCE_DARK, 12 * 60, L, D));
    // Follow the time: light from 07:00 up to 19:00, dark otherwise.
    const uint8_t F = APPEARANCE_FOLLOW_TIME;
    assert(appearanceDarkAt(F, 6 * 60 + 59, L, D));
    assert(!appearanceDarkAt(F, 7 * 60, L, D));
    assert(!appearanceDarkAt(F, 18 * 60 + 59, L, D));
    assert(appearanceDarkAt(F, 19 * 60, L, D));
    assert(appearanceDarkAt(F, 0, L, D));
    assert(appearanceDarkAt(F, 23 * 60 + 59, L, D));
    // A light stretch across midnight: a night-shift owner, light 22:00-06:00.
    assert(!appearanceDarkAt(F, 23 * 60, 22 * 60, 6 * 60));
    assert(!appearanceDarkAt(F, 0, 22 * 60, 6 * 60));
    assert(!appearanceDarkAt(F, 5 * 60 + 59, 22 * 60, 6 * 60));
    assert(appearanceDarkAt(F, 6 * 60, 22 * 60, 6 * 60));
    assert(appearanceDarkAt(F, 12 * 60, 22 * 60, 6 * 60));
    // No clock: dark, the appearance the cube waits in (the owner's answer).
    assert(appearanceDarkAt(F, MINUTE_OF_DAY_UNKNOWN, L, D));
    // The same hour twice describes no light stretch.
    assert(appearanceDarkAt(F, 12 * 60, 9 * 60, 9 * 60));
    // A stored mode out of range is read dark, as validate() would repair it.
    assert(appearanceDarkAt(7, 12 * 60, L, D));

    // The menu entry cycles the three and names each.
    assert(nextAppearanceMode(APPEARANCE_LIGHT) == APPEARANCE_DARK);
    assert(nextAppearanceMode(APPEARANCE_DARK) == APPEARANCE_FOLLOW_TIME);
    assert(nextAppearanceMode(APPEARANCE_FOLLOW_TIME) == APPEARANCE_LIGHT);
    assert(strcmp(appearanceMenuValue(APPEARANCE_FOLLOW_TIME), "By time") == 0);
    assert(strcmp(appearanceMenuValue(APPEARANCE_LIGHT), "Light") == 0);
  }

  // Dimmer at night (E3).
  {
    const uint16_t S = NIGHT_START_DEFAULT, E = NIGHT_END_DEFAULT;  // 22:00-07:00
    assert(!nightBrightnessNow(false, S, E, 23 * 60));
    assert(nightBrightnessNow(true, S, E, 22 * 60));
    assert(nightBrightnessNow(true, S, E, 0));
    assert(nightBrightnessNow(true, S, E, 6 * 60 + 59));
    assert(!nightBrightnessNow(true, S, E, 7 * 60));
    assert(!nightBrightnessNow(true, S, E, 21 * 60 + 59));
    // No clock: the daytime levels, never a guess at the dark.
    assert(!nightBrightnessNow(true, S, E, MINUTE_OF_DAY_UNKNOWN));
    // A window inside one day works as well.
    assert(nightBrightnessNow(true, 1 * 60, 5 * 60, 3 * 60));
    assert(!nightBrightnessNow(true, 1 * 60, 5 * 60, 6 * 60));

    // Scaled, floored, and off stays off.
    assert(nightScaledLevel(200, false, 50) == 200);
    assert(nightScaledLevel(200, true, 50) == 100);
    assert(nightScaledLevel(255, true, 25) == 63);
    assert(nightScaledLevel(30, true, 25) == 7);
    assert(nightScaledLevel(8, true, 25) == NIGHT_LEVEL_FLOOR);
    assert(nightScaledLevel(2, true, 25) == 2);
    assert(nightScaledLevel(0, true, 50) == 0);
    // Never brighter than the level asked for, at any scale the form offers.
    for (uint16_t level = 0; level <= 255; ++level) {
      for (uint8_t pct = NIGHT_SCALE_MIN_PERCENT; pct <= NIGHT_SCALE_MAX_PERCENT; ++pct) {
        const uint8_t scaled = nightScaledLevel(static_cast<uint8_t>(level), true, pct);
        assert(scaled <= level);
        assert(level == 0 || scaled >= 1);
      }
    }
    // A finish's flash keeps its shape and loses its height: the bell's peak
    // at night is the scaled active level.
    assert(nightScaledLevel(completionBellBacklight(0, 200), true, 50) <=
           completionBellBacklight(0, 200));
  }
}
