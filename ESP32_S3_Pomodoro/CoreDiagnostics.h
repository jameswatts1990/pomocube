#pragma once

// Diagnostics: reset causes, the board verdict, and the log ring the Device
// page's report reads.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- diagnostics
// Why the chip last started, numbered exactly as ESP-IDF's esp_reset_reason_t
// numbers it (DiagnosticLog.cpp static_asserts each value against the real
// enum). Mirrored here rather than included so the host tests can read it, and
// so the wording an owner pastes into an issue is fixed in one place.
namespace ResetCause {
constexpr uint8_t Unknown = 0;
constexpr uint8_t PowerOn = 1;
constexpr uint8_t ExternalPin = 2;
constexpr uint8_t Software = 3;
constexpr uint8_t Panic = 4;
constexpr uint8_t InterruptWatchdog = 5;
constexpr uint8_t TaskWatchdog = 6;
constexpr uint8_t OtherWatchdog = 7;
constexpr uint8_t DeepSleep = 8;
constexpr uint8_t Brownout = 9;
constexpr uint8_t Sdio = 10;
constexpr uint8_t Usb = 11;
constexpr uint8_t Jtag = 12;
constexpr uint8_t Efuse = 13;
constexpr uint8_t PowerGlitch = 14;
constexpr uint8_t CpuLockup = 15;
}  // namespace ResetCause

// Plain words for the report. "Power-on" covers the RESET button as well: on
// the S3 the button pulls the chip's enable line, which the chip cannot tell
// apart from power arriving (an assumption the bench test plan checks).
inline const char* resetCauseText(uint8_t cause) {
  switch (cause) {
    case ResetCause::PowerOn: return "power-on or RESET button";
    case ResetCause::ExternalPin: return "external reset pin";
    case ResetCause::Software: return "restarted by the firmware";
    case ResetCause::Panic: return "crash (panic)";
    case ResetCause::InterruptWatchdog: return "crash (interrupt watchdog)";
    case ResetCause::TaskWatchdog: return "crash (task watchdog)";
    case ResetCause::OtherWatchdog: return "crash (watchdog)";
    case ResetCause::DeepSleep: return "woke from sleep";
    case ResetCause::Brownout: return "supply voltage dropped (brownout)";
    case ResetCause::Sdio: return "SDIO reset";
    case ResetCause::Usb: return "USB reset";
    case ResetCause::Jtag: return "JTAG reset";
    case ResetCause::Efuse: return "eFuse error";
    case ResetCause::PowerGlitch: return "power glitch";
    case ResetCause::CpuLockup: return "crash (CPU lock-up)";
    default: return "unknown";
  }
}

// The firmware stopped itself without being asked: a fault worth a bug report.
inline bool resetCauseIsCrash(uint8_t cause) {
  return cause == ResetCause::Panic || cause == ResetCause::InterruptWatchdog ||
         cause == ResetCause::TaskWatchdog || cause == ResetCause::OtherWatchdog ||
         cause == ResetCause::CpuLockup;
}

// The supply failed under the chip. Not a firmware fault, but the log from
// before it is the only account of what the cube was doing when it happened -
// a radio transmitting on a tired cell, say - so it is kept like a crash's.
inline bool resetCauseIsPowerFault(uint8_t cause) {
  return cause == ResetCause::Brownout || cause == ResetCause::PowerGlitch;
}

inline bool resetCauseKeepsLog(uint8_t cause) {
  return resetCauseIsCrash(cause) || resetCauseIsPowerFault(cause);
}

// Whether the board answering is the one the firmware is written for. The
// installer refuses any chip but an ESP32-S3 before it writes a byte, so a
// firmware that is running at all is on an S3; what it cannot know is whose.
// The two I2C devices on Waveshare's board are the only parts the firmware can
// ask - the GC9A01 panel is driven write-only and says nothing back - so the
// verdict is read from them alone, and both silent is the one case that is
// almost certainly another board rather than a fault on this one.
enum class BoardVerdict : uint8_t { Supported, NoTouch, NoMotion, Unrecognised };

inline BoardVerdict boardVerdict(bool touchSeen, bool motionSeen) {
  if (touchSeen && motionSeen) return BoardVerdict::Supported;
  if (motionSeen) return BoardVerdict::NoTouch;
  if (touchSeen) return BoardVerdict::NoMotion;
  return BoardVerdict::Unrecognised;
}

inline const char* boardVerdictText(BoardVerdict verdict) {
  switch (verdict) {
    case BoardVerdict::Supported:
      return "matches the Waveshare ESP32-S3-Touch-LCD-1.28";
    case BoardVerdict::NoTouch:
      return "touch controller not found - a board without a touch panel, "
             "or its connection";
    case BoardVerdict::NoMotion:
      return "motion sensor not found - the sensor or its connection";
    default:
      return "not recognised - neither the touch controller nor the motion "
             "sensor answered, so this is probably not a Waveshare "
             "ESP32-S3-Touch-LCD-1.28";
  }
}

// The log ring kept in RTC memory. head is where the next byte goes and used
// how many bytes are held, so the oldest is used bytes behind head. Written
// out here because the ring survives a crash: its indexes come back from
// memory nobody initialised, and must be checked before they are trusted.
inline bool logRingValid(uint16_t capacity, uint16_t head, uint16_t used) {
  return capacity > 0 && head < capacity && used <= capacity;
}

inline void logRingAppend(char* data, uint16_t capacity, uint16_t& head,
                          uint16_t& used, const char* source, size_t length) {
  if (capacity == 0) return;
  // Only the last capacity bytes of a long write can survive it anyway.
  if (length > capacity) {
    source += length - capacity;
    length = capacity;
  }
  for (size_t i = 0; i < length; ++i) {
    data[head] = source[i];
    head = static_cast<uint16_t>((head + 1) % capacity);
  }
  const size_t total = static_cast<size_t>(used) + length;
  used = static_cast<uint16_t>(total > capacity ? capacity : total);
}

// Copies up to size bytes, oldest first, starting offset bytes into what is
// held. Returns how many were copied; zero once offset reaches the end.
inline size_t logRingRead(const char* data, uint16_t capacity, uint16_t head,
                          uint16_t used, size_t offset, char* out, size_t size) {
  if (!logRingValid(capacity, head, used) || offset >= used) return 0;
  const size_t oldest = (static_cast<size_t>(head) + capacity - used) % capacity;
  size_t copied = 0;
  while (copied < size && offset + copied < used) {
    out[copied] = data[(oldest + offset + copied) % capacity];
    ++copied;
  }
  return copied;
}

// What a report may carry of a byte read back from the ring. A brownout can
// leave RTC memory half-written, and the report is pasted into a web form, so
// anything but printable ASCII and line breaks comes out as '?'.
inline char reportSafeChar(char c) {
  if (c == '\n' || c == '\t') return c;
  return (c >= 0x20 && c < 0x7F) ? c : '?';
}

// "3d 4h", "2h 10m", "5m 12s", "40s": two units, enough to tell a crash a
// minute in from one after a week, and short enough for a table row.
inline void durationShortText(uint32_t seconds, char* out, size_t size) {
  if (size == 0) return;
  const uint32_t days = seconds / 86400UL;
  const uint32_t hours = (seconds / 3600UL) % 24UL;
  const uint32_t minutes = (seconds / 60UL) % 60UL;
  const uint32_t secs = seconds % 60UL;
  if (days > 0) {
    snprintf(out, size, "%lud %luh", static_cast<unsigned long>(days),
             static_cast<unsigned long>(hours));
  } else if (hours > 0) {
    snprintf(out, size, "%luh %lum", static_cast<unsigned long>(hours),
             static_cast<unsigned long>(minutes));
  } else if (minutes > 0) {
    snprintf(out, size, "%lum %lus", static_cast<unsigned long>(minutes),
             static_cast<unsigned long>(secs));
  } else {
    snprintf(out, size, "%lus", static_cast<unsigned long>(secs));
  }
}
