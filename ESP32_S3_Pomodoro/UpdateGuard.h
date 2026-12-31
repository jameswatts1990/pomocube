#pragma once

// The firmware's side of an update after the write: the record of what was
// written, the new image keeping itself once it has proved it can run, and
// saying on Device what happened. The decisions are CoreUpdate.h's; this
// holds the partition and NVS calls around them.
//
// The bootloader does the rollback itself. Core 3.3.11's prebuilt bootloader
// is built with CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE, so a slot set to boot
// by esp_ota_set_boot_partition() starts as NEW, is marked PENDING_VERIFY on
// its first start, and if the chip resets before the app marks it valid - a
// crash, the loop watchdog, a power cut, a restart - the bootloader marks it
// aborted and starts the previous slot. The Arduino core would mark every new
// image valid in initArduino(), before setup() runs; verifyRollbackLater(),
// defined in UpdateGuard.cpp, stops it, and confirm() here does it instead.
// See docs/HARDWARE_NOTES.md, Updates. None of this has run on a board yet.

#include <stdint.h>

#include "CoreLogic.h"

class UpdateGuard {
 public:
  // First thing in setup(), before the settings are read: a new image that
  // moves the schema must keep itself before ConfigStore writes a record the
  // old firmware cannot read (ROADMAP_V2.md Q3).
  void beginAtBoot(uint32_t now);
  // Every pass until settled: confirms or rolls back (updateConfirmAction()).
  void loop(uint32_t now, bool settingsRead, bool networkReached,
            bool radioOffByOwner);
  // The running image is new and not yet kept. Deep sleep is refused while
  // this is true - waking from it is a reset, which the bootloader would read
  // as a failed start - and so is another update, whose write would erase
  // the way back.
  bool confirming() const { return confirming_; }
  // Written by the updater once the image is in the idle slot and set to
  // boot, before the restart.
  bool recordWritten(uint8_t targetSlot);
  const UpdateRecord& record() const { return record_; }
  // The slot running now, 0 or 1; 0xFF when not an OTA slot.
  uint8_t runningSlot() const { return runningSlot_; }

 private:
  void save();
  void confirm(UpdateState state);
  UpdateRecord record_{};
  uint8_t runningSlot_ = 0xFF;
  bool confirming_ = false;
  uint32_t bootAt_ = 0;
};

extern UpdateGuard Updates;
