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
  assert(nextConfigSchemaVersion(3) == 4);
  assert(nextConfigSchemaVersion(4) == 5);
  assert(nextConfigSchemaVersion(5) == 6);
  assert(nextConfigSchemaVersion(6) == 7);
  assert(nextConfigSchemaVersion(2) == 0);
  assert(nextConfigSchemaVersion(7) == 8);
  assert(nextConfigSchemaVersion(8) == 9);
  assert(nextConfigSchemaVersion(9) == 10);
  assert(nextConfigSchemaVersion(10) == 11);
  assert(nextConfigSchemaVersion(11) == 12);
  assert(nextConfigSchemaVersion(12) == 13);
  assert(nextConfigSchemaVersion(13) == 14);
  // The head of the chain, which is what makes an unknown schema a refusal
  // rather than an endless migration loop.
  assert(nextConfigSchemaVersion(14) == 15);
  assert(nextConfigSchemaVersion(15) == 16);
  assert(nextConfigSchemaVersion(16) == 17);
  assert(nextConfigSchemaVersion(17) == 18);
  assert(nextConfigSchemaVersion(18) == 19);
  assert(nextConfigSchemaVersion(19) == 20);
  assert(nextConfigSchemaVersion(20) == 21);
  assert(nextConfigSchemaVersion(21) == 0);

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
    // Schema 18's presets are recognised by name so the schema-19 step can
    // move them, and differ from today's in the timer level alone - so moving
    // one changes nothing else the owner chose. The old Balanced is the 12
    // every cube up to this release shipped with.
    for (uint8_t index = 0; index < LEGACY_POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPresetV18(POWER_PRESETS_V18[index]) == index);
      assert(matchPowerPreset(POWER_PRESETS_V18[index]) == PRESET_CUSTOM);
      PowerSettings moved = POWER_PRESETS_V18[index];
      moved.timerBrightness = legacyPowerPresetValues(index).timerBrightness;
      assert(powerSettingsEqual(moved, legacyPowerPresetValues(index)));
    }
    // Three names now. The four old ones land on the same name, and the
    // retired Brighter screen on the figures 1.0.0 gave it - which read as
    // Custom, as any hand-set screen does, rather than as its neighbour.
    assert(powerSettingsEqual(legacyPowerPresetValues(0), POWER_PRESETS[0].values));
    assert(powerSettingsEqual(legacyPowerPresetValues(1), POWER_PRESETS[1].values));
    assert(powerSettingsEqual(legacyPowerPresetValues(2), POWER_BRIGHTER_SCREEN_1_0));
    assert(matchPowerPreset(POWER_BRIGHTER_SCREEN_1_0) == PRESET_CUSTOM);
    assert(powerSettingsEqual(legacyPowerPresetValues(3), POWER_PRESETS[2].values));
    assert(strcmp(POWER_PRESETS[2].name, "Brightest") == 0);
    const PowerSettings oldBalanced = {60, 3, 12, 60, 120UL, 600UL, 3600UL};
    assert(matchPowerPresetV18(oldBalanced) == 1);
    // An owner who chose 12 with anything else of their own is left alone.
    const PowerSettings ownTwelve = {60, 3, 12, 90, 120UL, 600UL, 3600UL};
    assert(matchPowerPresetV18(ownTwelve) == PRESET_CUSTOM);
    // Today's presets are not mistaken for schema 18's, so the step cannot
    // fire twice on a cube the schema-16 step has already moved.
    for (uint8_t index = 0; index < POWER_PRESET_COUNT; ++index) {
      assert(matchPowerPresetV18(POWER_PRESETS[index].values) == PRESET_CUSTOM);
    }
    const DeskSettings shippedDesk = {3, 800};
    assert(matchDeskPreset(shippedDesk) == 1);
    // The reminder intervals a migration fills are Regular. A new cube's
    // hydration pre-fill (HYDRATION_FIRST_BOOT_MINUTES) departs from them until
    // the named rhythms are re-staggered around it.
    // Regular is what a new cube ships with: the migration table with the
    // drink at HYDRATION_FIRST_BOOT_MINUTES rather than an hour (A62).
    {
      uint16_t firstBoot[LIFE_SUPPORT_FIXED_KINDS];
      for (uint8_t kind = 0; kind < LIFE_SUPPORT_FIXED_KINDS; ++kind) {
        firstBoot[kind] = LIFE_SUPPORT_DEFAULT_MINUTES[kind];
      }
      firstBoot[lifeSupportIndex(LifeSupportKind::Hydration)] =
          HYDRATION_FIRST_BOOT_MINUTES;
      assert(matchReminderCadence(firstBoot) == 1);
      // The old Regular is an owner's own figures now, and reads Custom.
      assert(matchReminderCadence(LIFE_SUPPORT_DEFAULT_MINUTES) ==
             PRESET_CUSTOM);
    }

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

  // Schema 19: the release's settings, stored before anything reads them.
  {
    // First boot: every field exactly as the cube behaved without it, but the
    // join order, which B9 turns to the behaviour it was stored for.
    const Schema19Settings fresh = schema19FirstBoot();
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
    // The defaults are themselves valid: validating them changes nothing.
    Schema19Settings checked = fresh;
    validateSchema19(checked);
    assert(memcmp(&checked, &fresh, sizeof(fresh)) == 0);

    // A new cube's hydration pre-fill is thirty minutes; the table every
    // migration fills from is not moved, so an upgrade keeps the owner's.
    assert(HYDRATION_FIRST_BOOT_MINUTES == 30);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Hydration)] == 60);
    assert(HYDRATION_FIRST_BOOT_MINUTES <= LIFE_SUPPORT_MAX_MINUTES);

    // Migrating a schema-18 configuration: everything the first-boot value,
    // except what the schema-18 record already said.
    const Schema19Settings plain = schema19FromSchema18(false, 10);
    assert(memcmp(&plain, &fresh, sizeof(fresh)) == 0);
    const Schema19Settings large = schema19FromSchema18(true, 10);
    assert(large.largerText);
    assert(large.travelQuiet && !large.quietHoursEnabled &&
           !large.insistentFinish && !large.remindOutsideSessions);
    // The screen break keeps the length every reminder had, held to its range.
    assert(schema19FromSchema18(false, 25).screenBreakShowSeconds == 25);
    assert(schema19FromSchema18(false, 3).screenBreakShowSeconds == 3);
    assert(schema19FromSchema18(false, 60).screenBreakShowSeconds == 60);
    assert(schema19FromSchema18(false, 0).screenBreakShowSeconds == 3);
    assert(schema19FromSchema18(false, 9999).screenBreakShowSeconds == 60);
    // Whatever the bytes past the schema-18 prefix held, the migration step
    // replaces them whole, so a stale or erased tail cannot leak through.
    Schema19Settings stale;
    memset(&stale, 0xFF, sizeof(stale));
    stale = schema19FromSchema18(false, 10);
    assert(memcmp(&stale, &fresh, sizeof(fresh)) == 0);

    // Range checks. A corrupt record - every byte 0xFF, as erased flash reads -
    // comes back with each field on its default and every string terminated.
    Schema19Settings corrupt;
    memset(&corrupt, 0xFF, sizeof(corrupt));
    validateSchema19(corrupt);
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

    // Every legal value survives.
    Schema19Settings chosen = fresh;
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
    strcpy(chosen.wifiSsid4, "Office");
    strcpy(chosen.wifiPassword4, "correct horse");
    const Schema19Settings before = chosen;
    validateSchema19(chosen);
    assert(memcmp(&chosen, &before, sizeof(chosen)) == 0);
    // And one past each edge does not.
    chosen.lastJoinedNetwork = NETWORK_SLOTS + 1;
    chosen.networkJoinOrder = 2;
    chosen.quietStartMinute = 24 * 60;
    chosen.workdayEndMinute = 24 * 60;
    chosen.screenBreakShowSeconds = 2;
    validateSchema19(chosen);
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
}
