#pragma once

// Updates without a cable (ROADMAP_V2.md F1, F2): what the updater checks in
// an image before it writes a byte, when it refuses to start, how a new image
// decides to keep itself, and how two release versions compare. The flash
// writes, the partition calls and the restart are in ConnectivityUpdate.cpp
// and UpdateGuard.cpp; everything here is pure so the host tests can hold it.
//
// What protects the owner, in order (docs/HARDWARE_NOTES.md, Updates):
//   1. this header's check of the first bytes, so a wrong file is refused
//      before the idle slot is erased;
//   2. the ESP-IDF image check inside esp_ota_set_boot_partition(), which
//      reads the whole written image back and verifies its checksum and the
//      SHA-256 the build appends, so a torn or corrupted upload never becomes
//      the boot slot;
//   3. the bootloader's app rollback, which core 3.3.11's prebuilt bootloader
//      has on (CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE): a new image that resets
//      before it confirms itself is marked aborted and the previous slot boots.
// Images are not signed (ROADMAP_V2.md Q4): anyone signed in with the PIN
// can install any image that passes 1 and 2.

// ---------------------------------------------------------------- The image
// The first bytes of an ESP-IDF app image, as the release's -app.bin carries
// them: a 24-byte image header, an 8-byte header for the first segment, and
// that segment opens with the app description (esp_app_desc_t).
constexpr uint8_t UPDATE_IMAGE_MAGIC = 0xE9;
constexpr size_t UPDATE_CHIP_ID_OFFSET = 12;
// esp_chip_id_t: ESP_CHIP_ID_ESP32S3.
constexpr uint16_t UPDATE_CHIP_ID_ESP32S3 = 0x0009;
constexpr size_t UPDATE_APP_DESC_OFFSET = 24 + 8;
// ESP_APP_DESC_MAGIC_WORD, little-endian in the file.
constexpr uint32_t UPDATE_APP_DESC_MAGIC = 0xABCD5432;
// Bytes the check needs before it can say anything.
constexpr size_t UPDATE_HEAD_BYTES = UPDATE_APP_DESC_OFFSET + 4;
// Where the app sits inside the -full.bin the installer writes from offset 0:
// bootloader at 0, partition table at 0x8000, the app at 0x10000. The browser
// looks for the table's magic at 0x8000 to name the full image before upload.
constexpr uint32_t UPDATE_FULL_IMAGE_TABLE_OFFSET = 0x8000;
constexpr uint32_t UPDATE_FULL_IMAGE_APP_OFFSET = 0x10000;
// An app image smaller than this is not a Pomocube build; 1.9.0 was 2 MB.
constexpr uint32_t UPDATE_MIN_IMAGE_BYTES = 64UL * 1024UL;

enum class UpdateImageCheck : uint8_t {
  Ok,
  // Fewer than UPDATE_HEAD_BYTES arrived: the file is empty or cut short.
  TooShort,
  // Not an ESP32 image at all - no 0xE9 at the start.
  NotAnImage,
  // An ESP32 image whose first segment carries no app description: the
  // bootloader, which is what the -full.bin starts with.
  FullImage,
  // An app built for another chip.
  WrongChip,
  // Larger than the idle slot, or too small to be the firmware.
  WrongSize,
};

inline uint32_t updateReadLe32(const uint8_t* bytes) {
  return static_cast<uint32_t>(bytes[0]) |
         (static_cast<uint32_t>(bytes[1]) << 8) |
         (static_cast<uint32_t>(bytes[2]) << 16) |
         (static_cast<uint32_t>(bytes[3]) << 24);
}

// head: the first bytes of the upload. declaredSize: the file's size as the
// browser stated it, 0 when unknown. slotSize: the idle slot's size.
inline UpdateImageCheck checkUpdateImage(const uint8_t* head, size_t length,
                                         uint32_t declaredSize,
                                         uint32_t slotSize) {
  if (!head || length < UPDATE_HEAD_BYTES) return UpdateImageCheck::TooShort;
  if (head[0] != UPDATE_IMAGE_MAGIC) return UpdateImageCheck::NotAnImage;
  const uint16_t chip = static_cast<uint16_t>(head[UPDATE_CHIP_ID_OFFSET] |
                                              (head[UPDATE_CHIP_ID_OFFSET + 1] << 8));
  // The bootloader names its chip too, so the app description is what tells
  // the two apart; checked first because "this is the full image" is the
  // mistake an owner makes, and the more useful thing to be told.
  if (updateReadLe32(head + UPDATE_APP_DESC_OFFSET) != UPDATE_APP_DESC_MAGIC) {
    return UpdateImageCheck::FullImage;
  }
  if (chip != UPDATE_CHIP_ID_ESP32S3) return UpdateImageCheck::WrongChip;
  if (declaredSize != 0 &&
      (declaredSize > slotSize || declaredSize < UPDATE_MIN_IMAGE_BYTES)) {
    return UpdateImageCheck::WrongSize;
  }
  return UpdateImageCheck::Ok;
}

// ------------------------------------------------------- When it is refused
// Below this the cube is not allowed to start writing on battery alone. A
// write and the first start take about a minute at most; the floor is set
// well above the Low level so a reading that drops under load is still clear
// of the point where the cube saves and ends a session.
constexpr uint8_t UPDATE_MIN_BATTERY_PERCENT = 30;
// Free heap the write needs: the Update library's 4 KB sector buffer, the
// web server's upload buffer, the response, and headroom for the network
// stack while the radio is busy. Checked as the largest single block.
constexpr uint32_t UPDATE_MIN_FREE_BLOCK_BYTES = 32UL * 1024UL;

enum class UpdateRefusal : uint8_t {
  None,
  // A focus session is open: an update would end it mid-count.
  SessionOpen,
  // On battery and below UPDATE_MIN_BATTERY_PERCENT.
  BatteryLow,
  // The battery has not been read yet since the start.
  BatteryUnknown,
  // Too little memory for the write.
  LowMemory,
  // The last update has not confirmed itself yet, so the idle slot is the
  // way back and must not be written over.
  Confirming,
  // Another upload is already being written.
  Busy,
};

inline UpdateRefusal updateRefusal(bool sessionOpen, bool batteryValid,
                                   uint8_t batteryPercent, bool charging,
                                   uint32_t largestFreeBlock, bool confirming,
                                   bool busy) {
  if (busy) return UpdateRefusal::Busy;
  if (confirming) return UpdateRefusal::Confirming;
  if (sessionOpen) return UpdateRefusal::SessionOpen;
  if (!batteryValid) return UpdateRefusal::BatteryUnknown;
  if (!charging && batteryPercent < UPDATE_MIN_BATTERY_PERCENT) {
    return UpdateRefusal::BatteryLow;
  }
  if (largestFreeBlock < UPDATE_MIN_FREE_BLOCK_BYTES) return UpdateRefusal::LowMemory;
  return UpdateRefusal::None;
}

// ------------------------------------------------ The record of an update
// Kept in NVS, in its own namespace beside the settings and outside their
// schema, by the firmware that writes the update. The new image reads it at
// its first start to learn the settings schema of the image it left (Q3),
// and whichever image is running afterwards reads it to say on Device what
// happened.
enum class UpdateState : uint8_t {
  // No update recorded.
  None = 0,
  // Written, set to boot and restarted into; not yet confirmed.
  Pending = 1,
  // The new image started, read its settings, reached the network and kept
  // itself.
  Confirmed = 2,
  // The new image did not confirm itself and the previous one is running.
  RolledBack = 3,
  // The new image moved the settings schema, so it kept itself at once
  // rather than leave a way back to firmware that cannot read its settings.
  KeptAcrossSchema = 4,
};

constexpr uint8_t UPDATE_RECORD_LAYOUT = 1;
constexpr size_t UPDATE_VERSION_TEXT = 16;

struct UpdateRecord {
  uint8_t layout;
  uint8_t state;
  // The slot written, by partition subtype index: 0 for app0, 1 for app1.
  uint8_t targetSlot;
  uint8_t reserved;
  uint32_t fromSchema;
  char fromVersion[UPDATE_VERSION_TEXT];
  // Filled in by the new image once it runs; empty until then.
  char toVersion[UPDATE_VERSION_TEXT];
};

// What the image now running makes of the record at its start.
enum class UpdateStartView : uint8_t {
  // Nothing to do: no record, or one already settled.
  Settled,
  // This is the new image, on its first start, waiting to confirm itself.
  AwaitConfirm,
  // This is the new image and the schema moved: keep it at once.
  KeepAcrossSchema,
  // This is the new image, but the bootloader no longer holds it pending -
  // it was confirmed already, or the bootloader has no rollback. Settled as
  // confirmed.
  AlreadyValid,
  // The record says an update was pending, but the slot running is not the
  // one written: the bootloader rolled back.
  RolledBack,
};

inline UpdateStartView updateStartView(const UpdateRecord& record,
                                       uint8_t runningSlot, bool pendingVerify,
                                       uint32_t runningSchema) {
  if (record.layout != UPDATE_RECORD_LAYOUT) return UpdateStartView::Settled;
  if (record.state != static_cast<uint8_t>(UpdateState::Pending)) {
    return UpdateStartView::Settled;
  }
  if (runningSlot != record.targetSlot) return UpdateStartView::RolledBack;
  if (!pendingVerify) return UpdateStartView::AlreadyValid;
  if (record.fromSchema != runningSchema) return UpdateStartView::KeepAcrossSchema;
  return UpdateStartView::AwaitConfirm;
}

// ------------------------------------------------- Confirming the new image
// The bound on confirming (docs/HARDWARE_NOTES.md, Updates). The new image
// keeps itself once it has read its settings and its web server is answering
// on a live interface - the home network, or the setup network the cube
// raises when the home one is not there. Either is a way to send it another
// update. If neither comes within this long, the image cannot be reached
// without a cable and it rolls itself back. Five minutes covers a slow router
// and the station's first attempts; a cube whose owner switched the radio off
// has no network to reach, so it keeps itself at the bound instead.
constexpr uint32_t UPDATE_CONFIRM_DEADLINE_MS = 5UL * 60UL * 1000UL;

enum class UpdateConfirmAction : uint8_t { Wait, Confirm, RollBack };

inline UpdateConfirmAction updateConfirmAction(bool settingsRead,
                                               bool networkReached,
                                               bool radioOffByOwner,
                                               bool deadlinePassed) {
  if (settingsRead && networkReached) return UpdateConfirmAction::Confirm;
  if (!deadlinePassed) return UpdateConfirmAction::Wait;
  if (settingsRead && radioOffByOwner) return UpdateConfirmAction::Confirm;
  return UpdateConfirmAction::RollBack;
}

// ---------------------------------------------------------------- Versions
// Release versions are MAJOR.MINOR.PATCH, tagged with a leading v on GitHub.
// A suffix after a hyphen (2.1.0-rc1) is a pre-release and sorts before the
// release it leads to. The Device page's notice compares with the same rules
// in its script (ConnectivityDevice.cpp); the cube itself never fetches one.
struct ReleaseVersion {
  uint16_t major;
  uint16_t minor;
  uint16_t patch;
  bool preRelease;
};

inline bool parseReleaseVersion(const char* text, ReleaseVersion& out) {
  if (!text) return false;
  if (*text == 'v' || *text == 'V') ++text;
  uint32_t parts[3] = {0, 0, 0};
  for (uint8_t i = 0; i < 3; ++i) {
    if (*text < '0' || *text > '9') return false;
    uint32_t value = 0;
    while (*text >= '0' && *text <= '9') {
      value = value * 10 + static_cast<uint32_t>(*text - '0');
      if (value > 65535) return false;
      ++text;
    }
    parts[i] = value;
    if (i < 2) {
      if (*text != '.') return false;
      ++text;
    }
  }
  if (*text != '\0' && *text != '-') return false;
  out.major = static_cast<uint16_t>(parts[0]);
  out.minor = static_cast<uint16_t>(parts[1]);
  out.patch = static_cast<uint16_t>(parts[2]);
  out.preRelease = *text == '-';
  return true;
}

// -1, 0 or 1 as a is older than, the same as or newer than b. Unreadable
// versions compare as the same, so a malformed tag never announces itself as
// an update.
inline int compareReleaseVersions(const char* a, const char* b) {
  ReleaseVersion va{};
  ReleaseVersion vb{};
  if (!parseReleaseVersion(a, va) || !parseReleaseVersion(b, vb)) return 0;
  if (va.major != vb.major) return va.major < vb.major ? -1 : 1;
  if (va.minor != vb.minor) return va.minor < vb.minor ? -1 : 1;
  if (va.patch != vb.patch) return va.patch < vb.patch ? -1 : 1;
  if (va.preRelease != vb.preRelease) return va.preRelease ? -1 : 1;
  return 0;
}
