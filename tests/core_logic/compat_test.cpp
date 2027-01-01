// Host tests that what firmware 2.1.1 left behind is still read: its settings
// record, its settings backup, the record an update from it leaves, its marks
// ledger and its export mark. The files in tests/compat/v2.1.1 were written by
// the v2.1.1 tag's own code and are never regenerated (tests/compat/README.md),
// so a change that stops a later build reading any of them fails here rather
// than on an owner's cube after an update (PRODUCT_GUIDELINES.md, Every format
// from 2.1.1 on is read). Its history store and export are read in
// history_amendment_test.cpp, beside the store simulation they need.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include <assert.h>
#include <string.h>

#include <fstream>
#include <iterator>
#include <string>

#include "../core_logic_test.h"

namespace {

// Found beside this file, so the tests run from any working directory.
std::string compatFile(const char* name) {
  std::string dir = __FILE__;
  dir = dir.substr(0, dir.find_last_of("/\\") + 1);
  std::ifstream in(dir + "../compat/v2.1.1/" + name, std::ios::binary);
  assert(in && "a file from tests/compat/v2.1.1 is missing");
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The four sides as 2.1.1's sample has them, the owner's choices a restore
// must carry.
void assertSides(const DeviceConfig& c) {
  const char* names[] = {"Deep \"work\"", "Admin\\desk", "Caf\xC3\xA9 notes", "Creative"};
  const uint16_t colours[] = {0x8204, 0x9286, 0xA308, 0xB38A};
  for (uint8_t i = 0; i < 4; ++i) {
    const ActivityConfig& a = c.activities[i];
    assert(strcmp(a.name, names[i]) == 0);
    assert(a.colour == colours[i]);
    assert(a.enabled == (i != 3) && a.pomodoro == (i != 1));
    assert(a.workMinutes == 25 + i && a.breakMinutes == 5 + i);
    assert(a.dailyTargetMinutes == 60 * (i + 1) && a.side == i + 1);
  }
  assert(c.ext.restDayMask == 0x60 && c.ext.weeklyTargetOnMask == 0x09);
  assert(c.ext.weeklyTargetMinutes[2] == 600 && c.dailyTargetOffMask == 0x02);
}

}  // namespace

void testCompat() {
  // Settings: the NVS record, read the way ConfigStore::begin reads it on the
  // first start after an update from 2.1.1.
  DeviceConfig fromNvs;
  {
    const std::string bytes = compatFile("settings.bin");
    assert(bytes.size() == 952);
    memset(&fromNvs, 0, sizeof(fromNvs));
    assert(loadStoredConfig(bytes.data(), bytes.size(), POMO_CONFIG_SCHEMA_VERSION, fromNvs));
    const DeviceConfig& c = fromNvs;
    assert(c.version == POMO_CONFIG_SCHEMA_VERSION);
    assertSides(c);
    const uint16_t presets[] = {5, 10, 15, 20};
    for (uint8_t i = 0; i < 4; ++i) assert(c.breakPresets[i] == presets[i]);
    assert(c.provisionalSeconds == 3 && c.stableOrientationMs == 800);
    assert(c.resumeWindowSeconds == 300 && c.sessionInactivityMinutes == 30);
    assert(c.activeBrightness == 60 && c.standbyBrightness == 3 && c.timerBrightness == 30);
    assert(c.timerDimAfterSeconds == 60 && c.dimAfterSeconds == 120);
    assert(c.screenOffAfterSeconds == 600 && c.deepSleepAfterSeconds == 3600);
    assert(c.deepSleepEnabled);
    assert(strcmp(c.timezone, "GMT0BST,M3.5.0/1,M10.5.0") == 0);
    // The networks and secrets an update must never lose: losing them is a
    // cube that cannot be reached.
    assert(strcmp(c.wifiSsid, "HomeNet") == 0 && strcmp(c.wifiPassword, "wifi-secret-1") == 0);
    assert(strcmp(c.wifiPassword2, "wifi-secret-2") == 0);
    assert(strcmp(c.ext.wifiPassword3, "wifi-secret-3") == 0);
    assert(strcmp(c.devicePin, "482913") == 0);
    assert(strcmp(c.setupPassword, "setup-secret-pw") == 0);
    assert(strcmp(c.focusToken, "focustokenAAAAAA") == 0);
    assert(strcmp(c.controlToken, "controltokenBBBB") == 0);
    assert(c.lifeSupportEnabled);
    const bool lsOn[] = {true, false, true, false};
    const uint16_t lsMinutes[] = {30, 30, 20, 0};
    for (uint8_t i = 0; i < 4; ++i) {
      assert(c.lifeSupport[i].enabled == lsOn[i]);
      assert(c.lifeSupport[i].intervalMinutes == lsMinutes[i]);
    }
    assert(c.manualLifeSupportColour == 0x3333 && strcmp(c.manualLifeSupportName, "Post") == 0);
    assert(c.lifeSupportShowSeconds == 10 && c.longBreakEvery == 4 && c.longBreakMinutes == 15);
    assert(c.idleGuardMinutes == 90 && c.hyperfocusMinutes == 0 && c.timerLevel == 2);
    assert(c.switchWaitSeconds == 30 && c.gentleStartMask == 0x05 && c.buddyFlags == 2);
    assert(strcmp(c.webhookUrl, "http://lamp.local/hook") == 0);
    assert(c.ext.networkJoinOrder == 1 && c.ext.quietHoursEnabled);
    assert(c.ext.quietStartMinute == 1320 && c.ext.quietEndMinute == 420);
    assert(c.ext.travelQuiet && !c.ext.remindOutsideSessions);
    assert(c.ext.workdayStartMinute == 540 && c.ext.workdayEndMinute == 1050);
    assert(c.ext.screenBreakShowSeconds == 10 && c.ext.appearanceMode == 2);
    assert(c.ext.lightFromMinute == 420 && c.ext.darkFromMinute == 1140);
    assert(c.ext.nightScalePercent == 50 && c.ext.updateNotice);
  }

  // The settings backup 2.1.1's Device page downloads, restored onto a cube
  // on this firmware: every choice in it lands, and the cube keeps its own
  // networks and PIN.
  {
    const std::string json = compatFile("settings-backup.json");
    DeviceConfig here = fromNvs;
    for (uint8_t i = 0; i < 4; ++i) {
      snprintf(here.activities[i].name, sizeof(here.activities[i].name), "x");
      here.activities[i].workMinutes = 50;
    }
    here.ext.restDayMask = 0;
    snprintf(here.devicePin, sizeof(here.devicePin), "111111");
    snprintf(here.wifiSsid, sizeof(here.wifiSsid), "Office");
    DeviceConfig restored;
    char failed[48];
    assert(readSettingsBackup(json.c_str(), json.size(), POMO_CONFIG_SCHEMA_VERSION, here,
                              restored, failed, sizeof(failed)) == BackupResult::Restored);
    assertSides(restored);
    assert(strcmp(restored.devicePin, "111111") == 0);
    assert(strcmp(restored.wifiSsid, "Office") == 0);
  }

  // The record 2.1.1 leaves when it restarts into an update. The new image
  // must see itself as the update and confirm itself: read as anything else,
  // the bootloader takes the cube back to 2.1.1 at its next restart, and no
  // update from 2.1.1 could ever stay.
  {
    const std::string bytes = compatFile("update-record.bin");
    assert(bytes.size() == sizeof(UpdateRecord));  // UpdateGuard reads only this size
    UpdateRecord record;
    memcpy(&record, bytes.data(), sizeof(record));
    assert(strcmp(record.fromVersion, "2.1.1") == 0 && record.targetSlot == 1);
    const UpdateStartView view =
        updateStartView(record, 1, true, POMO_CONFIG_SCHEMA_VERSION);
    assert(view == UpdateStartView::AwaitConfirm || view == UpdateStartView::KeepAcrossSchema);
    assert(updateStartView(record, 0, false, POMO_CONFIG_SCHEMA_VERSION) ==
           UpdateStartView::RolledBack);
  }

  // The marks ledger (/marks): the hour and Pomodoro marks already earned in
  // history the store has since trimmed away.
  {
    const std::string text = compatFile("marks");
    MarkLedger ledger;
    assert(parseMarkLedger(text.c_str(), ledger));
    assert(ledger.carried.workSeconds == 456789 && ledger.carried.pomodoros == 203);
    assert(ledger.bestStreak == 17 && ledger.throughSegment == 2 && !ledger.partial);
    assert(ledger.carried.hourAt[0] == 1763798400 && ledger.carried.hourAt[5] == 1764230400);
    assert(ledger.carried.hourAt[6] == 0 && ledger.carried.hourAt[7] == 0);
    assert(ledger.carried.pomodoroAt[0] == 1764662400 && ledger.carried.pomodoroAt[4] == 1765008000);
    assert(ledger.carried.pomodoroAt[5] == 0 && ledger.carried.pomodoroAt[6] == 0);
  }

  // The export mark (/exported): what the delete form tells the owner is
  // already saved elsewhere.
  {
    ExportMark mark;
    assert(parseExportMark(compatFile("exported").c_str(), mark));
    assert(mark.positional && mark.segment == 2 && mark.offset == 0);
    assert(mark.takenAt == 1792895400);
  }
}
