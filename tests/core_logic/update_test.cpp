// Host tests for CoreUpdate.h, one of the topic headers CoreLogic.h includes.
// Called from main() in ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "../core_logic_test.h"

namespace {

constexpr uint32_t SLOT = 0x300000;

// The first bytes of an app image as the release's -app.bin opens: the image
// header, the first segment's header, then esp_app_desc_t's magic word.
void appHead(uint8_t* head) {
  memset(head, 0, UPDATE_HEAD_BYTES);
  head[0] = UPDATE_IMAGE_MAGIC;
  head[1] = 6;  // segments
  head[UPDATE_CHIP_ID_OFFSET] = 0x09;
  head[UPDATE_CHIP_ID_OFFSET + 1] = 0x00;
  head[UPDATE_APP_DESC_OFFSET + 0] = 0x32;
  head[UPDATE_APP_DESC_OFFSET + 1] = 0x54;
  head[UPDATE_APP_DESC_OFFSET + 2] = 0xCD;
  head[UPDATE_APP_DESC_OFFSET + 3] = 0xAB;
}

UpdateRecord pending(uint8_t slot, uint32_t schema) {
  UpdateRecord r{};
  r.layout = UPDATE_RECORD_LAYOUT;
  r.state = static_cast<uint8_t>(UpdateState::Pending);
  r.targetSlot = slot;
  r.fromSchema = schema;
  return r;
}

}  // namespace

void testUpdate() {
  // ---- The image check, before a byte is written.
  {
    uint8_t head[UPDATE_HEAD_BYTES];
    appHead(head);
    assert(checkUpdateImage(head, sizeof(head), 2090238, SLOT) == UpdateImageCheck::Ok);
    // Size unknown is not a reason to refuse; the slot's end still is.
    assert(checkUpdateImage(head, sizeof(head), 0, SLOT) == UpdateImageCheck::Ok);
    assert(checkUpdateImage(head, sizeof(head), SLOT, SLOT) == UpdateImageCheck::Ok);
    assert(checkUpdateImage(head, sizeof(head), SLOT + 1, SLOT) == UpdateImageCheck::WrongSize);
    assert(checkUpdateImage(head, sizeof(head), 1024, SLOT) == UpdateImageCheck::WrongSize);
    // Cut short, or nothing at all.
    assert(checkUpdateImage(head, UPDATE_HEAD_BYTES - 1, 0, SLOT) == UpdateImageCheck::TooShort);
    assert(checkUpdateImage(nullptr, 0, 0, SLOT) == UpdateImageCheck::TooShort);
    // A settings backup or a history export chosen by mistake.
    uint8_t json[UPDATE_HEAD_BYTES];
    memset(json, ' ', sizeof(json));
    json[0] = '{';
    assert(checkUpdateImage(json, sizeof(json), 4000, SLOT) == UpdateImageCheck::NotAnImage);
    // Another chip's app.
    uint8_t other[UPDATE_HEAD_BYTES];
    appHead(other);
    other[UPDATE_CHIP_ID_OFFSET] = 0x05;  // ESP32-C3
    assert(checkUpdateImage(other, sizeof(other), 0, SLOT) == UpdateImageCheck::WrongChip);
    // The -full.bin opens with the bootloader: an image, the right chip, and
    // no app description. It is named as the full image, not as rubbish.
    uint8_t boot[UPDATE_HEAD_BYTES];
    appHead(boot);
    boot[UPDATE_APP_DESC_OFFSET] = 0x50;
    boot[UPDATE_APP_DESC_OFFSET + 1] = 0x00;
    boot[UPDATE_APP_DESC_OFFSET + 2] = 0x00;
    boot[UPDATE_APP_DESC_OFFSET + 3] = 0x00;
    assert(checkUpdateImage(boot, sizeof(boot), 2150000, SLOT) == UpdateImageCheck::FullImage);
    // The full image's app sits where the installer writes it, inside the
    // file, and the slot the updater writes starts at that offset.
    assert(UPDATE_FULL_IMAGE_APP_OFFSET == 0x10000);
    assert(UPDATE_FULL_IMAGE_TABLE_OFFSET < UPDATE_FULL_IMAGE_APP_OFFSET);
  }

  // ---- When the updater refuses to start.
  {
    const uint32_t roomy = 80 * 1024;
    assert(updateRefusal(false, true, 80, false, roomy, false, false) == UpdateRefusal::None);
    assert(updateRefusal(true, true, 80, false, roomy, false, false) == UpdateRefusal::SessionOpen);
    // The floor applies on battery alone, at and under it.
    assert(updateRefusal(false, true, UPDATE_MIN_BATTERY_PERCENT, false, roomy, false, false) ==
           UpdateRefusal::None);
    assert(updateRefusal(false, true, UPDATE_MIN_BATTERY_PERCENT - 1, false, roomy, false, false) ==
           UpdateRefusal::BatteryLow);
    // Plugged in, a low cell is not a reason.
    assert(updateRefusal(false, true, 5, true, roomy, false, false) == UpdateRefusal::None);
    assert(updateRefusal(false, false, 0, false, roomy, false, false) ==
           UpdateRefusal::BatteryUnknown);
    assert(updateRefusal(false, true, 80, false, UPDATE_MIN_FREE_BLOCK_BYTES - 1, false, false) ==
           UpdateRefusal::LowMemory);
    // The way back is never written over, and one write at a time.
    assert(updateRefusal(false, true, 80, false, roomy, true, false) == UpdateRefusal::Confirming);
    assert(updateRefusal(true, false, 0, false, 0, false, true) == UpdateRefusal::Busy);
    // The floor stays above the point where the cube itself gives up.
    static_assert(UPDATE_MIN_BATTERY_PERCENT >= 20, "floor too low for a write and a start");
  }

  // ---- What the image running makes of the record at its start.
  {
    const uint32_t schema = POMO_CONFIG_SCHEMA_VERSION;
    UpdateRecord none{};
    assert(updateStartView(none, 0, false, schema) == UpdateStartView::Settled);
    // The new image on its first start, held pending by the bootloader.
    assert(updateStartView(pending(1, schema), 1, true, schema) == UpdateStartView::AwaitConfirm);
    // The bootloader went back to the slot that wrote it.
    assert(updateStartView(pending(1, schema), 0, false, schema) == UpdateStartView::RolledBack);
    assert(updateStartView(pending(1, schema), 0, true, schema) == UpdateStartView::RolledBack);
    // Q3: a new schema keeps itself at once; there is no way back to firmware
    // that would read these settings as a new cube.
    assert(updateStartView(pending(0, schema - 1), 0, true, schema) ==
           UpdateStartView::KeepAcrossSchema);
    assert(updateStartView(pending(0, schema + 1), 0, true, schema) ==
           UpdateStartView::KeepAcrossSchema);
    // Already valid: settled as confirmed, whatever the schema.
    assert(updateStartView(pending(0, schema), 0, false, schema) == UpdateStartView::AlreadyValid);
    // A record already settled is not read again.
    UpdateRecord done = pending(0, schema);
    done.state = static_cast<uint8_t>(UpdateState::Confirmed);
    assert(updateStartView(done, 1, true, schema) == UpdateStartView::Settled);
    done.state = static_cast<uint8_t>(UpdateState::RolledBack);
    assert(updateStartView(done, 1, true, schema) == UpdateStartView::Settled);
    // A record of another layout is ignored, not guessed at.
    UpdateRecord odd = pending(1, schema);
    odd.layout = UPDATE_RECORD_LAYOUT + 1;
    assert(updateStartView(odd, 1, true, schema) == UpdateStartView::Settled);
  }

  // ---- Confirming.
  {
    using A = UpdateConfirmAction;
    assert(updateConfirmAction(true, true, false, false) == A::Confirm);
    assert(updateConfirmAction(true, false, false, false) == A::Wait);
    assert(updateConfirmAction(false, true, false, false) == A::Wait);
    // Past the bound with no network: unreachable without a cable, so back.
    assert(updateConfirmAction(true, false, false, true) == A::RollBack);
    assert(updateConfirmAction(false, false, false, true) == A::RollBack);
    // The owner switched the radio off: nothing to reach, so it stays.
    assert(updateConfirmAction(true, false, true, true) == A::Confirm);
    assert(updateConfirmAction(true, false, true, false) == A::Wait);
    // Network on the last pass still confirms rather than rolls back.
    assert(updateConfirmAction(true, true, false, true) == A::Confirm);
    static_assert(UPDATE_CONFIRM_DEADLINE_MS < LOOP_WATCHDOG_MS * 10,
                  "the bound should be minutes, not hours");
  }

  // ---- Versions.
  {
    ReleaseVersion v{};
    assert(parseReleaseVersion("v2.0.0", v) && v.major == 2 && v.minor == 0 && v.patch == 0);
    assert(!v.preRelease);
    assert(parseReleaseVersion("2.10.3", v) && v.minor == 10 && v.patch == 3);
    assert(parseReleaseVersion("v2.1.0-rc1", v) && v.preRelease);
    assert(!parseReleaseVersion("", v));
    assert(!parseReleaseVersion("v2.0", v));
    assert(!parseReleaseVersion("2.0.0.1", v));
    assert(!parseReleaseVersion("latest", v));
    assert(!parseReleaseVersion("2.0.x", v));
    assert(!parseReleaseVersion("99999.0.0", v));
    assert(!parseReleaseVersion(nullptr, v));

    assert(compareReleaseVersions("v2.0.1", "2.0.0") == 1);
    assert(compareReleaseVersions("2.0.0", "v2.0.0") == 0);
    assert(compareReleaseVersions("1.9.0", "2.0.0") == -1);
    // Numerically, not as text.
    assert(compareReleaseVersions("2.10.0", "2.9.0") == 1);
    assert(compareReleaseVersions("2.1.0-rc1", "2.1.0") == -1);
    assert(compareReleaseVersions("2.1.0-rc1", "2.0.9") == 1);
    // A malformed tag never reads as newer.
    assert(compareReleaseVersions("nightly", POMO_FIRMWARE_VERSION) == 0);
    // This firmware's own version is one the notice can read.
    assert(parseReleaseVersion(POMO_FIRMWARE_VERSION, v) && !v.preRelease);
  }
}
