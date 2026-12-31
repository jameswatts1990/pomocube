// Host tests for CoreDiagnostics.h, one of the topic headers CoreLogic.h includes.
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

void testDiagnostics() {
  // Diagnostics. Crashes and power faults keep the log from before them; an
  // ordinary restart, a wake or a power-on does not count as either.
  assert(resetCauseIsCrash(ResetCause::Panic));
  assert(resetCauseIsCrash(ResetCause::TaskWatchdog));
  assert(resetCauseIsCrash(ResetCause::CpuLockup));
  assert(!resetCauseIsCrash(ResetCause::Software));
  assert(!resetCauseIsCrash(ResetCause::DeepSleep));
  assert(!resetCauseIsCrash(ResetCause::Brownout));
  assert(resetCauseKeepsLog(ResetCause::Brownout));
  assert(!resetCauseKeepsLog(ResetCause::PowerOn));
  assert(strcmp(resetCauseText(200), "unknown") == 0);
  for (uint8_t cause = 0; cause <= ResetCause::CpuLockup; ++cause) {
    assert(resetCauseText(cause)[0] != '\0');
  }

  // Both sensors silent is the only verdict that names another board.
  assert(boardVerdict(true, true) == BoardVerdict::Supported);
  assert(boardVerdict(false, true) == BoardVerdict::NoTouch);
  assert(boardVerdict(true, false) == BoardVerdict::NoMotion);
  assert(boardVerdict(false, false) == BoardVerdict::Unrecognised);

  // The log ring: indexes read back from uninitialised memory are refused,
  // reads come out oldest first, and a wrap keeps only the newest bytes.
  {
    assert(!logRingValid(8, 8, 0));
    assert(!logRingValid(8, 0, 9));
    assert(!logRingValid(0, 0, 0));
    assert(logRingValid(8, 7, 8));
    char ring[8] = {};
    uint16_t head = 0, used = 0;
    logRingAppend(ring, 8, head, used, "abc", 3);
    char out[16] = {};
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 3);
    assert(memcmp(out, "abc", 3) == 0);
    logRingAppend(ring, 8, head, used, "defghij", 7);  // ten bytes into eight
    assert(used == 8);
    memset(out, 0, sizeof(out));
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 8);
    assert(memcmp(out, "cdefghij", 8) == 0);
    // In pieces, from an offset, as the report streams it.
    assert(logRingRead(ring, 8, head, used, 5, out, 2) == 2);
    assert(memcmp(out, "hi", 2) == 0);
    assert(logRingRead(ring, 8, head, used, 8, out, 2) == 0);
    // A single write longer than the ring keeps its own tail.
    logRingAppend(ring, 8, head, used, "0123456789AB", 12);
    assert(logRingRead(ring, 8, head, used, 0, out, sizeof(out)) == 8);
    assert(memcmp(out, "456789AB", 8) == 0);
    // Corrupt indexes read as empty rather than out of bounds.
    assert(logRingRead(ring, 8, 9, 3, 0, out, sizeof(out)) == 0);
  }
  assert(reportSafeChar('a') == 'a');
  assert(reportSafeChar('\n') == '\n');
  assert(reportSafeChar('\x01') == '?');
  assert(reportSafeChar(static_cast<char>(0xC3)) == '?');
  {
    char text[16];
    durationShortText(40, text, sizeof(text));
    assert(strcmp(text, "40s") == 0);
    durationShortText(312, text, sizeof(text));
    assert(strcmp(text, "5m 12s") == 0);
    durationShortText(2 * 3600 + 600, text, sizeof(text));
    assert(strcmp(text, "2h 10m") == 0);
    durationShortText(3 * 86400 + 4 * 3600 + 59, text, sizeof(text));
    assert(strcmp(text, "3d 4h") == 0);
  }
}
