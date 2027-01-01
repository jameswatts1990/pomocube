// Host tests for CoreBackup.h, the settings backup (ROADMAP_V2.md D3).
// Called from main() in ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"
#include "../../ESP32_S3_Pomodoro/Theme.h"

#include <assert.h>
#include <string.h>

#include <string>
#include "../core_logic_test.h"

namespace {

DeviceConfig sampleConfig() {
  DeviceConfig c;
  memset(&c, 0, sizeof(c));
  c.version = POMO_CONFIG_SCHEMA_VERSION;
  const char* names[] = {"Deep \"work\"", "Admin\\desk", "Caf\xC3\xA9 notes", "Creative"};
  for (uint8_t i = 0; i < 4; ++i) {
    snprintf(c.activities[i].name, sizeof(c.activities[i].name), "%s", names[i]);
    c.activities[i].colour = hex24ToRgb565(0x804020 + i * 0x101010);
    c.activities[i].enabled = i != 3;
    c.activities[i].pomodoro = i != 1;
    c.activities[i].workMinutes = 25 + i;
    c.activities[i].breakMinutes = 5 + i;
    c.activities[i].dailyTargetMinutes = 60 * (i + 1);
    c.activities[i].side = i + 1;
  }
  for (uint8_t i = 0; i < 4; ++i) c.breakPresets[i] = 5 * (i + 1);
  c.provisionalSeconds = 3;
  c.stableOrientationMs = 800;
  c.resumeWindowSeconds = 300;
  c.sessionInactivityMinutes = 30;
  const PowerSettings& power = POWER_PRESETS[1].values;
  c.activeBrightness = power.activeBrightness;
  c.standbyBrightness = power.standbyBrightness;
  c.timerBrightness = power.timerBrightness;
  c.timerDimAfterSeconds = power.timerDimAfterSeconds;
  c.dimAfterSeconds = power.dimAfterSeconds;
  c.screenOffAfterSeconds = power.screenOffAfterSeconds;
  c.deepSleepAfterSeconds = power.deepSleepAfterSeconds;
  c.deepSleepEnabled = true;
  snprintf(c.timezone, sizeof(c.timezone), "GMT0BST,M3.5.0/1,M10.5.0");
  snprintf(c.wifiSsid, sizeof(c.wifiSsid), "HomeNet");
  snprintf(c.wifiPassword, sizeof(c.wifiPassword), "wifi-secret-1");
  snprintf(c.wifiPassword2, sizeof(c.wifiPassword2), "wifi-secret-2");
  snprintf(c.devicePin, sizeof(c.devicePin), "482913");
  snprintf(c.setupPassword, sizeof(c.setupPassword), "setup-secret-pw");
  snprintf(c.focusToken, sizeof(c.focusToken), "focustokenAAAAAA");
  snprintf(c.controlToken, sizeof(c.controlToken), "controltokenBBBB");
  c.lifeSupportEnabled = true;
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    c.lifeSupport[i].enabled = i % 2 == 0;
    c.lifeSupport[i].intervalMinutes = LIFE_SUPPORT_DEFAULT_MINUTES[i];
  }
  c.manualLifeSupportColour = hex24ToRgb565(0x336699);
  snprintf(c.manualLifeSupportName, sizeof(c.manualLifeSupportName), "Post");
  c.lifeSupportShowSeconds = 10;
  c.longBreakEvery = 4;
  c.longBreakMinutes = 15;
  c.idleGuardMinutes = 90;
  c.hyperfocusMinutes = 0;
  c.timerLevel = TIMER_LEVEL_HALF;
  c.switchWaitSeconds = 30;
  c.gentleStartMask = 0x05;
  c.dailyTargetOffMask = 0x02;
  c.buddyFlags = BUDDY_SAME_ON_USB;
  snprintf(c.webhookUrl, sizeof(c.webhookUrl), "http://lamp.local/hook");
  c.ext = extendedSettingsFirstBoot();
  snprintf(c.ext.wifiPassword3, sizeof(c.ext.wifiPassword3), "wifi-secret-3");
  c.ext.restDayMask = 0x60;  // Saturday and Sunday
  c.ext.weeklyTargetOnMask = 0x09;
  c.ext.weeklyTargetMinutes[2] = 600;
  c.ext.quietHoursEnabled = true;
  c.ext.appearanceMode = APPEARANCE_FOLLOW_TIME;
  return c;
}

std::string backupOf(const DeviceConfig& c) {
  std::string out;
  writeSettingsBackup(c, POMO_CONFIG_SCHEMA_VERSION, POMO_FIRMWARE_VERSION, 1798000000,
                      [&](const char* piece) { out += piece; });
  return out;
}

BackupResult restore(const std::string& json, const DeviceConfig& current,
                     DeviceConfig& into, char* failed, size_t size) {
  return readSettingsBackup(json.c_str(), json.size(), POMO_CONFIG_SCHEMA_VERSION,
                            current, into, failed, size);
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const size_t at = text.find(from);
  assert(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

}  // namespace

void testBackup() {
  const DeviceConfig original = sampleConfig();
  const std::string json = backupOf(original);
  assert(json.size() < SETTINGS_BACKUP_MAX_BYTES / 2);

  // Never a secret: PIN, setup password, tokens or any Wi-Fi password - nor
  // the networks themselves.
  for (const char* secret : {"482913", "setup-secret-pw", "focustokenAAAAAA",
                             "controltokenBBBB", "wifi-secret-1", "wifi-secret-2",
                             "wifi-secret-3", "HomeNet"}) {
    assert(json.find(secret) == std::string::npos);
  }
  assert(json.find("\"schema\": 22") != std::string::npos);
  assert(json.find("\"firmware\": \"" + std::string(POMO_FIRMWARE_VERSION) + "\"") !=
         std::string::npos);

  // A round trip onto a different cube carries every chosen field and leaves
  // that cube's own secrets, networks and calibration where they were.
  {
    DeviceConfig other = sampleConfig();
    for (uint8_t i = 0; i < 4; ++i) {
      snprintf(other.activities[i].name, sizeof(other.activities[i].name), "x");
      other.activities[i].workMinutes = 50;
    }
    other.ext.restDayMask = 0;
    other.dailyTargetOffMask = 0x0F;
    snprintf(other.devicePin, sizeof(other.devicePin), "111111");
    snprintf(other.wifiSsid, sizeof(other.wifiSsid), "Office");
    other.sideAxis[0] = -2;
    DeviceConfig into;
    memset(&into, 0, sizeof(into));
    char failed[40];
    assert(restore(json, other, into, failed, sizeof(failed)) == BackupResult::Restored);
    for (uint8_t i = 0; i < 4; ++i) {
      assert(strcmp(into.activities[i].name, original.activities[i].name) == 0);
      assert(into.activities[i].colour == original.activities[i].colour);
      assert(into.activities[i].enabled == original.activities[i].enabled);
      assert(into.activities[i].pomodoro == original.activities[i].pomodoro);
      assert(into.activities[i].workMinutes == original.activities[i].workMinutes);
      assert(into.activities[i].dailyTargetMinutes == original.activities[i].dailyTargetMinutes);
      assert(into.ext.weeklyTargetMinutes[i] == original.ext.weeklyTargetMinutes[i]);
    }
    assert(into.dailyTargetOffMask == original.dailyTargetOffMask);
    assert(into.gentleStartMask == original.gentleStartMask);
    assert(into.ext.weeklyTargetOnMask == original.ext.weeklyTargetOnMask);
    assert(into.ext.restDayMask == 0x60);
    assert(into.switchWaitSeconds == 30);
    assert(into.timerLevel == TIMER_LEVEL_HALF);
    assert(into.buddyFlags == BUDDY_SAME_ON_USB);
    assert(into.ext.appearanceMode == APPEARANCE_FOLLOW_TIME);
    assert(into.ext.quietHoursEnabled);
    assert(into.manualLifeSupportColour == original.manualLifeSupportColour);
    assert(strcmp(into.manualLifeSupportName, "Post") == 0);
    assert(strcmp(into.timezone, original.timezone) == 0);
    assert(strcmp(into.webhookUrl, original.webhookUrl) == 0);
    for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
      assert(into.lifeSupport[i].enabled == original.lifeSupport[i].enabled);
      assert(into.lifeSupport[i].intervalMinutes == original.lifeSupport[i].intervalMinutes);
    }
    // Kept from the cube being restored.
    assert(strcmp(into.devicePin, "111111") == 0);
    assert(strcmp(into.wifiSsid, "Office") == 0);
    assert(strcmp(into.wifiPassword, "wifi-secret-1") == 0);
    assert(into.sideAxis[0] == -2);
    // Byte for byte the same file again.
    assert(backupOf(into) == json);
  }

  DeviceConfig untouched = sampleConfig();
  const DeviceConfig before = untouched;
  char failed[40];
  auto refused = [&](const std::string& text, BackupResult expected, const char* field) {
    DeviceConfig into = before;
    into.activities[0].workMinutes = 77;  // a marker: never overwritten on refusal
    const BackupResult result = restore(text, before, into, failed, sizeof(failed));
    assert(result == expected);
    assert(into.activities[0].workMinutes == 77);
    if (field) assert(strcmp(failed, field) == 0);
  };

  // A schema from before 2.1.1 or from newer firmware, or not a backup at all.
  refused(replaced(json, "\"schema\": 22", "\"schema\": 21"), BackupResult::WrongSchema, "21");
  refused(replaced(json, "\"schema\": 22", "\"schema\": 23"), BackupResult::WrongSchema, "23");
  refused(replaced(json, "\"pomocube\": \"settings\"", "\"pomocube\": \"history\""),
          BackupResult::NotBackup, nullptr);
  refused("{\"v\":5,\"record\":\"activity\"}", BackupResult::NotBackup, nullptr);
  refused("", BackupResult::TooLarge, nullptr);
  refused(std::string(SETTINGS_BACKUP_MAX_BYTES + 1, ' '), BackupResult::TooLarge, nullptr);

  // Every field is checked as the forms check it.
  refused(replaced(json, "\"side1WorkMinutes\": 25", "\"side1WorkMinutes\": 241"),
          BackupResult::BadField, "side1WorkMinutes");
  refused(replaced(json, "\"side1WorkMinutes\": 25", "\"side1WorkMinutes\": 0"),
          BackupResult::BadField, "side1WorkMinutes");
  refused(replaced(json, "\"side1WorkMinutes\": 25", "\"side1WorkMinutes\": -5"),
          BackupResult::BadField, "side1WorkMinutes");
  refused(replaced(json, "\"side1WorkMinutes\": 25", "\"side1WorkMinutes\": 25.5"),
          BackupResult::BadField, "side1WorkMinutes");
  refused(replaced(json, "\"side1WorkMinutes\": 25", "\"side1WorkMinutes\": \"25\""),
          BackupResult::BadField, "side1WorkMinutes");
  refused(replaced(json, "\"side2Enabled\": true", "\"side2Enabled\": 1"),
          BackupResult::BadField, "side2Enabled");
  refused(replaced(json, "\"longBreakEvery\": 4", "\"longBreakEvery\": 1"),
          BackupResult::BadField, "longBreakEvery");
  refused(replaced(json, "\"switchWaitSeconds\": 30", "\"switchWaitSeconds\": 20"),
          BackupResult::BadField, "switchWaitSeconds");
  refused(replaced(json, "\"restDays\": 96", "\"restDays\": 128"),
          BackupResult::BadField, "restDays");
  refused(replaced(json, "\"buddyFlags\": 2", "\"buddyFlags\": 64"),
          BackupResult::BadField, "buddyFlags");
  refused(replaced(json, "\"quietStartMinute\": ", "\"quietStartMinute\": 1440, \"x\": "),
          BackupResult::BadField, "quietStartMinute");
  refused(replaced(json, "\"reminderStretchMinutes\": 30", "\"reminderStretchMinutes\": 0"),
          BackupResult::BadField, "reminderStretchMinutes");
  refused(replaced(json, "\"side1Colour\": \"#", "\"side1Colour\": \"#zz"),
          BackupResult::BadField, "side1Colour");
  refused(replaced(json, "\"webhookUrl\": \"http://", "\"webhookUrl\": \"https://"),
          BackupResult::BadField, "webhookUrl");
  refused(replaced(json, "\"timezone\": \"GMT0", "\"timezone\": \"GMT 0"),
          BackupResult::BadField, "timezone");
  // A name too long is refused, never cut; a blank one too.
  refused(replaced(json, "\"side4Name\": \"Creative\"",
                   "\"side4Name\": \"abcdefghijklmnopqrstuvwxy\""),
          BackupResult::BadField, "side4Name");
  refused(replaced(json, "\"side4Name\": \"Creative\"", "\"side4Name\": \"  \""),
          BackupResult::BadField, "side4Name");
  refused(replaced(json, "\"side4Name\": \"Creative\"", "\"side4Name\": \"a\\nb\""),
          BackupResult::BadField, "side4Name");
  refused(replaced(json, "\"side4Name\": \"Creative\"", "\"side4Name\": \"a\xC3\""),
          BackupResult::BadField, "side4Name");
  // A field taken out is a refusal, not a default.
  refused(replaced(json, "\"updateNotice\": true", "\"somethingElse\": true"),
          BackupResult::BadField, "updateNotice");
  // The pairs: dark after dim, sleep after dark.
  refused(replaced(json, "\"screenOffAfterSeconds\": 600", "\"screenOffAfterSeconds\": 90"),
          BackupResult::BadField, "screenOffAfterSeconds");
  refused(replaced(json, "\"deepSleepAfterSeconds\": 3600", "\"deepSleepAfterSeconds\": 300"),
          BackupResult::BadField, "deepSleepAfterSeconds");
  assert(memcmp(&untouched, &before, sizeof(before)) == 0);

  // Escapes a hand-edited file may use; a file re-indented by an editor.
  {
    std::string edited = replaced(json, "\"side4Name\": \"Creative\"",
                                  "\"side4Name\": \"\\u00c9t\\u00e9 \\/ \\ud83d\\ude00\"");
    std::string compact;
    for (size_t i = 0; i < edited.size(); ++i) {
      if (edited[i] == '\n') continue;
      compact += edited[i];
    }
    DeviceConfig into;
    assert(restore(compact, before, into, failed, sizeof(failed)) == BackupResult::Restored);
    assert(strcmp(into.activities[3].name, "\xC3\x89t\xC3\xA9 / \xF0\x9F\x98\x80") == 0);
  }
  // Owner text that looks like a key is still only text.
  {
    DeviceConfig tricky = sampleConfig();
    snprintf(tricky.activities[0].name, sizeof(tricky.activities[0].name), ",\"schema\": 9");
    const std::string text = backupOf(tricky);
    DeviceConfig into;
    assert(restore(text, before, into, failed, sizeof(failed)) == BackupResult::Restored);
    assert(strcmp(into.activities[0].name, ",\"schema\": 9") == 0);
  }
  // A manual reminder with no interval yet is a valid backup.
  {
    DeviceConfig unset = sampleConfig();
    unset.lifeSupport[lifeSupportIndex(LifeSupportKind::Manual)].intervalMinutes = 0;
    DeviceConfig into;
    assert(restore(backupOf(unset), before, into, failed, sizeof(failed)) ==
           BackupResult::Restored);
  }
}
