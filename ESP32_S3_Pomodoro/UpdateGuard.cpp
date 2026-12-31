#include "UpdateGuard.h"

#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <string.h>

#include "DiagnosticLog.h"
#include "FirmwareInfo.h"

UpdateGuard Updates;

namespace {
// Its own namespace: the record is about the firmware, not a setting, and
// sits outside the settings schema so a schema change cannot hide it from
// the image that has to read it.
constexpr char UPDATE_NAMESPACE[] = "pomo-ota";
constexpr char UPDATE_KEY[] = "record";

uint8_t slotOf(const esp_partition_t* partition) {
  if (!partition || partition->type != ESP_PARTITION_TYPE_APP) return 0xFF;
  if (partition->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
      partition->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX) {
    return 0xFF;
  }
  return static_cast<uint8_t>(partition->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
}

void copyVersion(char* into, const char* from) {
  strncpy(into, from, UPDATE_VERSION_TEXT - 1);
  into[UPDATE_VERSION_TEXT - 1] = '\0';
}
}  // namespace

// Overrides the core's weak definition (esp32-hal-misc.c), which returns
// false and lets initArduino() mark a pending image valid before setup()
// runs - before it has proved anything. Returning true leaves the image
// pending for UpdateGuard to judge. extern "C" because the weak original is
// C and declared in no header: a C++ definition would be a different symbol,
// link cleanly, and change nothing.
extern "C" bool verifyRollbackLater() { return true; }

void UpdateGuard::beginAtBoot(uint32_t now) {
  bootAt_ = now;
  const esp_partition_t* running = esp_ota_get_running_partition();
  runningSlot_ = slotOf(running);
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  const bool pending = running &&
                       esp_ota_get_state_partition(running, &state) == ESP_OK &&
                       state == ESP_OTA_IMG_PENDING_VERIFY;

  Preferences prefs;
  if (prefs.begin(UPDATE_NAMESPACE, true)) {
    if (prefs.getBytesLength(UPDATE_KEY) == sizeof(record_)) {
      prefs.getBytes(UPDATE_KEY, &record_, sizeof(record_));
    }
    prefs.end();
  }
  record_.fromVersion[UPDATE_VERSION_TEXT - 1] = '\0';
  record_.toVersion[UPDATE_VERSION_TEXT - 1] = '\0';

  switch (updateStartView(record_, runningSlot_, pending, POMO_CONFIG_SCHEMA_VERSION)) {
    case UpdateStartView::AwaitConfirm:
      copyVersion(record_.toVersion, POMO_FIRMWARE_VERSION);
      save();
      confirming_ = true;
      Log.printf("[update] new image %s on slot %u; confirming within %lu s\n",
                 POMO_FIRMWARE_VERSION, static_cast<unsigned>(runningSlot_),
                 static_cast<unsigned long>(UPDATE_CONFIRM_DEADLINE_MS / 1000UL));
      return;
    case UpdateStartView::KeepAcrossSchema:
      copyVersion(record_.toVersion, POMO_FIRMWARE_VERSION);
      Log.printf("[update] settings schema %lu -> %lu: keeping this image, no "
                 "way back\n",
                 static_cast<unsigned long>(record_.fromSchema),
                 static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION));
      confirm(UpdateState::KeptAcrossSchema);
      return;
    case UpdateStartView::AlreadyValid:
      copyVersion(record_.toVersion, POMO_FIRMWARE_VERSION);
      record_.state = static_cast<uint8_t>(UpdateState::Confirmed);
      save();
      return;
    case UpdateStartView::RolledBack:
      record_.state = static_cast<uint8_t>(UpdateState::RolledBack);
      save();
      Log.printf("[update] rolled back: slot %u did not confirm, running slot %u\n",
                 static_cast<unsigned>(record_.targetSlot),
                 static_cast<unsigned>(runningSlot_));
      return;
    case UpdateStartView::Settled:
      break;
  }
  // Pending with no record of ours: written by something other than the
  // Device page (a tool over USB that uses the OTA API). It is judged the
  // same way, with nothing to say on Device afterwards.
  if (pending) {
    confirming_ = true;
    Log.println("[update] image pending with no record; confirming");
  }
}

void UpdateGuard::loop(uint32_t now, bool settingsRead, bool networkReached,
                       bool radioOffByOwner) {
  if (!confirming_) return;
  const bool late = elapsedMs(now, bootAt_, UPDATE_CONFIRM_DEADLINE_MS);
  switch (updateConfirmAction(settingsRead, networkReached, radioOffByOwner, late)) {
    case UpdateConfirmAction::Wait:
      return;
    case UpdateConfirmAction::Confirm:
      Log.printf("[update] %s confirmed itself after %lu s\n", POMO_FIRMWARE_VERSION,
                 static_cast<unsigned long>((now - bootAt_) / 1000UL));
      confirm(UpdateState::Confirmed);
      return;
    case UpdateConfirmAction::RollBack:
      // The record stays Pending: the previous image reads it at its start,
      // sees it is not the slot that was written, and says so on Device.
      Log.println("[update] no network within the bound; rolling back");
      Log.flush();
      if (esp_ota_mark_app_invalid_rollback_and_reboot() != ESP_OK) {
        // Nothing to go back to: keeping the only image that runs is safer
        // than leaving it pending for the next reset to throw away.
        Log.println("[update] rollback not possible; keeping this image");
        confirm(UpdateState::Confirmed);
      }
      return;
  }
}

void UpdateGuard::confirm(UpdateState state) {
  const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
  if (result != ESP_OK) {
    Log.printf("[update] marking the image valid failed (%d)\n", static_cast<int>(result));
  }
  record_.state = static_cast<uint8_t>(state);
  save();
  confirming_ = false;
}

bool UpdateGuard::recordWritten(uint8_t targetSlot) {
  record_ = UpdateRecord{};
  record_.layout = UPDATE_RECORD_LAYOUT;
  record_.state = static_cast<uint8_t>(UpdateState::Pending);
  record_.targetSlot = targetSlot;
  record_.fromSchema = POMO_CONFIG_SCHEMA_VERSION;
  copyVersion(record_.fromVersion, POMO_FIRMWARE_VERSION);
  Preferences prefs;
  if (!prefs.begin(UPDATE_NAMESPACE, false)) return false;
  const bool ok = prefs.putBytes(UPDATE_KEY, &record_, sizeof(record_)) == sizeof(record_);
  prefs.end();
  return ok;
}

void UpdateGuard::save() {
  Preferences prefs;
  if (!prefs.begin(UPDATE_NAMESPACE, false)) return;
  prefs.putBytes(UPDATE_KEY, &record_, sizeof(record_));
  prefs.end();
}
