#include "DiagnosticLog.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <esp_core_dump.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>

#include "AppTypes.h"
#include "FirmwareInfo.h"

DiagnosticLog Log;

// CoreLogic.h numbers the causes itself so the host tests can read them; this
// is where that numbering is held to ESP-IDF's.
static_assert(ResetCause::Unknown == ESP_RST_UNKNOWN, "reset cause numbering");
static_assert(ResetCause::PowerOn == ESP_RST_POWERON, "reset cause numbering");
static_assert(ResetCause::ExternalPin == ESP_RST_EXT, "reset cause numbering");
static_assert(ResetCause::Software == ESP_RST_SW, "reset cause numbering");
static_assert(ResetCause::Panic == ESP_RST_PANIC, "reset cause numbering");
static_assert(ResetCause::InterruptWatchdog == ESP_RST_INT_WDT, "reset cause numbering");
static_assert(ResetCause::TaskWatchdog == ESP_RST_TASK_WDT, "reset cause numbering");
static_assert(ResetCause::OtherWatchdog == ESP_RST_WDT, "reset cause numbering");
static_assert(ResetCause::DeepSleep == ESP_RST_DEEPSLEEP, "reset cause numbering");
static_assert(ResetCause::Brownout == ESP_RST_BROWNOUT, "reset cause numbering");
static_assert(ResetCause::Sdio == ESP_RST_SDIO, "reset cause numbering");
static_assert(ResetCause::Usb == ESP_RST_USB, "reset cause numbering");
static_assert(ResetCause::Jtag == ESP_RST_JTAG, "reset cause numbering");
static_assert(ResetCause::Efuse == ESP_RST_EFUSE, "reset cause numbering");
static_assert(ResetCause::PowerGlitch == ESP_RST_PWR_GLITCH, "reset cause numbering");
static_assert(ResetCause::CpuLockup == ESP_RST_CPU_LOCKUP, "reset cause numbering");

namespace {
constexpr uint32_t RTC_MAGIC = 0x50434447;  // "PCDG"
// Bumped whenever RtcState changes shape, so a firmware update never reads an
// older layout's bytes as its own. The rings are lost on that one boot.
constexpr uint32_t RTC_LAYOUT = 2;
constexpr uint32_t TICK_MS = 5000;
constexpr char PREFS_NAMESPACE[] = "pomodiag";
constexpr char PREFS_KEY[] = "boots";
constexpr uint16_t HISTORY_LAYOUT = 1;
constexpr char CRASH_LOG_PATH[] = "/diag-crash.txt";

struct RtcRun {
  uint16_t head;
  uint16_t used;
  char data[DiagnosticLog::RING_BYTES];
};

struct RtcState {
  uint32_t magic;
  uint32_t layout;
  uint32_t active;
  // Seconds awake before the latest wake from sleep, and the running total.
  uint32_t awakeBase;
  uint32_t awake;
  uint32_t lowestHeap;
  uint32_t lowestBlock;
  // Where the loop was (DiagnosticLog::step()): the packed step, screen and
  // view, when the step began and when the last whole pass ended, in ms awake
  // since this start. A hang leaves the step it stopped in and a pass time
  // that has stopped moving.
  uint16_t where;
  uint16_t whereReserved;
  uint32_t stepAt;
  uint32_t passAt;
  RtcRun run[2];
};

RTC_NOINIT_ATTR RtcState rtc;
portMUX_TYPE ringLock = portMUX_INITIALIZER_UNLOCKED;

struct BootRecord {
  uint32_t number;
  // The run this start ended: how long it was awake and how low the heap went.
  uint32_t previousAwake;
  uint32_t previousLowestHeap;
  char version[12];
  uint8_t cause;
  uint8_t previousKnown;
  // loopWherePack() of where the run before was when it ended, little-endian:
  // two bytes that layout 1 left reserved and zero, which unpack as unknown.
  uint8_t previousWhere[2];
};

struct BootHistory {
  uint16_t layout;
  uint8_t count;
  uint8_t reserved;
  uint32_t boots;
  uint32_t crashes;
  uint32_t powerFaults;
  BootRecord records[DiagnosticLog::BOOT_RECORDS];  // newest first
};

bool loadHistory(BootHistory& history) {
  memset(&history, 0, sizeof(history));
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, true)) return false;
  const size_t length = prefs.getBytesLength(PREFS_KEY);
  bool ok = false;
  if (length == sizeof(history)) {
    ok = prefs.getBytes(PREFS_KEY, &history, sizeof(history)) == sizeof(history) &&
         history.layout == HISTORY_LAYOUT &&
         history.count <= DiagnosticLog::BOOT_RECORDS;
  }
  prefs.end();
  if (!ok) memset(&history, 0, sizeof(history));
  return ok;
}

bool runValid(const RtcRun& run) {
  return logRingValid(DiagnosticLog::RING_BYTES, run.head, run.used);
}

void clearRun(RtcRun& run) {
  run.head = 0;
  run.used = 0;
}

// Out of a printf so it can run inside the ring's critical section.
size_t formatStamp(uint32_t ms, char* out) {
  char digits[12];
  size_t n = 0;
  uint32_t seconds = ms / 1000UL;
  do {
    digits[n++] = static_cast<char>('0' + seconds % 10);
    seconds /= 10;
  } while (seconds && n < sizeof(digits));
  size_t length = 0;
  while (n) out[length++] = digits[--n];
  const uint32_t frac = ms % 1000UL;
  out[length++] = '.';
  out[length++] = static_cast<char>('0' + frac / 100);
  out[length++] = static_cast<char>('0' + (frac / 10) % 10);
  out[length++] = static_cast<char>('0' + frac % 10);
  out[length++] = ' ';
  return length;
}

void kilobytes(Print& out, uint32_t bytes) {
  out.print(bytes / 1024UL);
  out.print(" KB");
}
}  // namespace

void DiagnosticLog::begin(unsigned long baud) {
  Serial.begin(baud);
  cause_ = static_cast<uint8_t>(esp_reset_reason());
  const bool valid = rtc.magic == RTC_MAGIC && rtc.layout == RTC_LAYOUT &&
                     rtc.active < 2 && runValid(rtc.run[0]) && runValid(rtc.run[1]);
  if (!valid) {
    // Power was off, or an older layout: nothing in RTC memory is ours.
    memset(&rtc, 0, sizeof(rtc));
    rtc.magic = RTC_MAGIC;
    rtc.layout = RTC_LAYOUT;
    rtc.lowestHeap = UINT32_MAX;
    rtc.lowestBlock = UINT32_MAX;
  } else if (cause_ == ResetCause::DeepSleep) {
    // The same run, resumed: the ring and the low-water marks carry on.
    rtc.awakeBase = rtc.awake;
  } else {
    previousKnown_ = true;
    previousAwake_ = rtc.awake;
    previousLowestHeap_ = rtc.lowestHeap;
    previousWhere_ = rtc.where;
    previousStepAt_ = rtc.stepAt;
    previousPassAt_ = rtc.passAt;
    rtc.where = 0;
    rtc.stepAt = 0;
    rtc.passAt = 0;
    rtc.active ^= 1U;
    clearRun(rtc.run[rtc.active]);
    rtc.awakeBase = 0;
    rtc.awake = 0;
    rtc.lowestHeap = UINT32_MAX;
    rtc.lowestBlock = UINT32_MAX;
  }
  lineStart_ = true;
}

void DiagnosticLog::recordBoot() {
  BootHistory history;
  loadHistory(history);
  if (cause_ == ResetCause::DeepSleep) {
    // A wake is not a start. Writing NVS on every one would add a record each
    // time the cube is picked up and push the crashes out of the window.
    bootNumber_ = history.boots;
    return;
  }
  history.layout = HISTORY_LAYOUT;
  ++history.boots;
  if (resetCauseIsCrash(cause_)) ++history.crashes;
  if (resetCauseIsPowerFault(cause_)) ++history.powerFaults;
  memmove(&history.records[1], &history.records[0],
          sizeof(BootRecord) * (BOOT_RECORDS - 1));
  BootRecord& record = history.records[0];
  memset(&record, 0, sizeof(record));
  record.number = history.boots;
  record.cause = cause_;
  record.previousKnown = previousKnown_ ? 1 : 0;
  record.previousAwake = previousAwake_;
  record.previousLowestHeap = previousLowestHeap_;
  record.previousWhere[0] = static_cast<uint8_t>(previousWhere_ & 0xFF);
  record.previousWhere[1] = static_cast<uint8_t>(previousWhere_ >> 8);
  strlcpy(record.version, POMO_FIRMWARE_VERSION, sizeof(record.version));
  if (history.count < BOOT_RECORDS) ++history.count;
  bootNumber_ = history.boots;

  Preferences prefs;
  if (prefs.begin(PREFS_NAMESPACE, false)) {
    prefs.putBytes(PREFS_KEY, &history, sizeof(history));
    prefs.end();
  }
  printf("[diag] start #%lu: %s\n", static_cast<unsigned long>(bootNumber_),
         resetCauseText(cause_));
  const LoopWhere before = previousWhere();
  if (previousKnown_ && before.known) {
    // Said at every start, not only after a crash: an owner who pressed RESET
    // on a frozen cube made it look like a plain restart.
    printf("[diag] the run before ended %s, on %s, %s; step began %lu.%03lu s "
           "awake, last whole pass %lu.%03lu s\n",
           loopStepName(before.step), deviceStateName(before.state),
           glassViewName(before.view),
           static_cast<unsigned long>(previousStepAt_ / 1000UL),
           static_cast<unsigned long>(previousStepAt_ % 1000UL),
           static_cast<unsigned long>(previousPassAt_ / 1000UL),
           static_cast<unsigned long>(previousPassAt_ % 1000UL));
  }
}

LoopStep DiagnosticLog::step(LoopStep next) {
  const uint32_t nowUs = micros();
  const uint32_t spent = nowUs - stepStartedUs_;
  if (spent > longestUs_) {
    longestUs_ = spent;
    longestStep_ = step_;
  }
  const LoopStep was = step_;
  step_ = next;
  stepStartedUs_ = nowUs;
  rtc.where = loopWherePack(next, state_, view_);
  rtc.stepAt = rtc.awakeBase * 1000UL + millis();
  return was;
}

void DiagnosticLog::where(uint8_t state, uint8_t view) {
  state_ = state;
  view_ = view;
  rtc.where = loopWherePack(step_, state_, view_);
}

void DiagnosticLog::beginPass() {
  passStartedUs_ = stepStartedUs_ = micros();
  longestUs_ = 0;
  longestStep_ = LoopStep::None;
}

void DiagnosticLog::endPass(uint32_t now) {
  step(LoopStep::Idle);
  rtc.passAt = rtc.awakeBase * 1000UL + now;
  const uint32_t passMs = (micros() - passStartedUs_) / 1000UL;
  if (passMs < LOOP_SLOW_PASS_MS) return;
  if (!loopSlowPassLogged(passMs, slowLogged_, now - slowLoggedAt_)) {
    ++slowHeldBack_;
    return;
  }
  printf("[loop] slow pass %lu ms, longest %s %lu ms, on %s, %s",
         static_cast<unsigned long>(passMs), loopStepName(longestStep_),
         static_cast<unsigned long>(longestUs_ / 1000UL), deviceStateName(state_),
         glassViewName(view_));
  if (slowHeldBack_) {
    printf(" (%lu more since the last)", static_cast<unsigned long>(slowHeldBack_));
  }
  println();
  slowLogged_ = true;
  slowLoggedAt_ = now;
  slowHeldBack_ = 0;
}

void DiagnosticLog::keepCrashLog() {
  if (!resetCauseKeepsLog(cause_) || !previousKnown_) return;
  File file = LittleFS.open(CRASH_LOG_PATH, FILE_WRITE);
  if (!file) {
    println("[diag] could not keep the log from before the fault");
    return;
  }
  char awake[16];
  durationShortText(previousAwake_, awake, sizeof(awake));
  file.printf("Kept at start #%lu, firmware v%s, after: %s.\n",
              static_cast<unsigned long>(bootNumber_), POMO_FIRMWARE_VERSION,
              resetCauseText(cause_));
  file.printf("The run before it was awake for %s; lowest free memory %lu KB.\n",
              awake, static_cast<unsigned long>(previousLowestHeap_ / 1024UL));
  writeRun(file, rtc.active ^ 1U);
  file.close();
  println("[diag] kept the log from before the fault");
}

void DiagnosticLog::tick(uint32_t now) {
  if (!elapsedMs(now, lastTick_, TICK_MS) && lastTick_ != 0) return;
  lastTick_ = now == 0 ? 1 : now;
  rtc.awake = rtc.awakeBase + now / 1000UL;
  // The core's own low-water mark sees every dip, not only the ones a tick
  // happens to land on. The largest block has no such mark, so it is sampled.
  const uint32_t lowest = ESP.getMinFreeHeap();
  if (lowest < rtc.lowestHeap) rtc.lowestHeap = lowest;
  const uint32_t block = ESP.getMaxAllocHeap();
  if (block < rtc.lowestBlock) rtc.lowestBlock = block;
}

uint32_t DiagnosticLog::awakeSeconds() const {
  return rtc.awakeBase + millis() / 1000UL;
}

uint32_t DiagnosticLog::lowestFreeHeap() const {
  const uint32_t now = ESP.getMinFreeHeap();
  return now < rtc.lowestHeap ? now : rtc.lowestHeap;
}

uint32_t DiagnosticLog::lowestLargestBlock() const {
  return rtc.lowestBlock == UINT32_MAX ? ESP.getMaxAllocHeap() : rtc.lowestBlock;
}

size_t DiagnosticLog::write(uint8_t c) {
  return write(&c, 1);
}

size_t DiagnosticLog::write(const uint8_t* data, size_t size) {
  Serial.write(data, size);
  ringWrite(reinterpret_cast<const char*>(data), size);
  return size;
}

void DiagnosticLog::hide(const char* value, const char* placeholder) {
  Serial.print(value ? value : "");
  ringWrite(placeholder, strlen(placeholder));
}

// Each line in the ring starts with the seconds awake, which the UART does not
// carry: a report read days later has no other way to say how far apart two
// lines were. Blank lines and carriage returns are dropped.
void DiagnosticLog::ringWrite(const char* data, size_t size) {
  const uint32_t ms = rtc.awakeBase * 1000UL + millis();
  char stamp[20];
  const size_t stampLength = formatStamp(ms, stamp);
  portENTER_CRITICAL(&ringLock);
  RtcRun& run = rtc.run[rtc.active & 1U];
  for (size_t i = 0; i < size; ++i) {
    const char c = data[i];
    if (c == '\r') continue;
    if (lineStart_) {
      if (c == '\n') continue;
      logRingAppend(run.data, RING_BYTES, run.head, run.used, stamp, stampLength);
      lineStart_ = false;
    }
    logRingAppend(run.data, RING_BYTES, run.head, run.used, &c, 1);
    if (c == '\n') lineStart_ = true;
  }
  portEXIT_CRITICAL(&ringLock);
}

// Oldest first, in pieces small enough for the stack, each copied out under
// the lock so a line written meanwhile cannot tear the piece being read.
void DiagnosticLog::writeRun(Print& out, uint8_t which) {
  const RtcRun& run = rtc.run[which & 1U];
  portENTER_CRITICAL(&ringLock);
  const uint16_t head = run.head;
  const uint16_t used = run.used;
  portEXIT_CRITICAL(&ringLock);
  if (used == 0) {
    out.println("(empty)");
    return;
  }
  // A ring that has wrapped starts part-way through a line; skip to the next.
  bool skipping = used == RING_BYTES;
  char piece[128];
  size_t offset = 0;
  for (;;) {
    portENTER_CRITICAL(&ringLock);
    const size_t got = logRingRead(run.data, RING_BYTES, head, used, offset,
                                   piece, sizeof(piece));
    portEXIT_CRITICAL(&ringLock);
    if (got == 0) break;
    offset += got;
    size_t start = 0;
    if (skipping) {
      while (start < got && piece[start] != '\n') ++start;
      if (start == got) continue;
      ++start;
      skipping = false;
    }
    for (size_t i = start; i < got; ++i) piece[i] = reportSafeChar(piece[i]);
    out.write(reinterpret_cast<const uint8_t*>(piece + start), got - start);
  }
  out.println();
}

void DiagnosticLog::writeBootHistory(Print& out) {
  BootHistory history;
  const bool stored = loadHistory(history);
  char text[16];
  out.print("This start: #");
  out.print(bootNumber_);
  out.print(", ");
  out.println(resetCauseText(cause_));
  if (previousKnown_) {
    durationShortText(previousAwake_, text, sizeof(text));
    out.print("The run before it: awake ");
    out.print(text);
    out.print(", lowest free memory ");
    kilobytes(out, previousLowestHeap_);
    out.println();
    const LoopWhere before = previousWhere();
    if (before.known) {
      out.printf("It ended %s, on %s, %s. That step began %lu.%03lu s awake; "
                 "the last whole pass ended %lu.%03lu s awake.\n",
                 loopStepName(before.step), deviceStateName(before.state),
                 glassViewName(before.view),
                 static_cast<unsigned long>(previousStepAt_ / 1000UL),
                 static_cast<unsigned long>(previousStepAt_ % 1000UL),
                 static_cast<unsigned long>(previousPassAt_ / 1000UL),
                 static_cast<unsigned long>(previousPassAt_ % 1000UL));
    }
  }
  durationShortText(awakeSeconds(), text, sizeof(text));
  out.print("Awake since: ");
  out.println(text);
  if (!stored) {
    out.println("No start history stored yet.");
    return;
  }
  out.print("Starts recorded since installed or last cleared: ");
  out.print(history.boots);
  out.print(", of which crashes: ");
  out.print(history.crashes);
  out.print(", power faults: ");
  out.println(history.powerFaults);
  out.println("Recent starts, newest first:");
  for (uint8_t i = 0; i < history.count; ++i) {
    const BootRecord& record = history.records[i];
    char version[sizeof(record.version)];
    memcpy(version, record.version, sizeof(version));
    version[sizeof(version) - 1] = '\0';
    for (char& c : version) c = c ? reportSafeChar(c) : c;
    out.printf("  #%lu  v%s  %s", static_cast<unsigned long>(record.number),
               version, resetCauseText(record.cause));
    if (record.previousKnown) {
      durationShortText(record.previousAwake, text, sizeof(text));
      out.printf("; run before: %s awake, lowest %lu KB", text,
                 static_cast<unsigned long>(record.previousLowestHeap / 1024UL));
      const LoopWhere ended = loopWhereUnpack(static_cast<uint16_t>(
          record.previousWhere[0] | (record.previousWhere[1] << 8)));
      if (ended.known) {
        out.printf(", ended %s on %s, %s", loopStepName(ended.step),
                   deviceStateName(ended.state), glassViewName(ended.view));
      }
    }
    out.println();
  }
}

void DiagnosticLog::writeCrashDump(Print& out) {
  if (esp_core_dump_image_check() != ESP_OK) {
    out.println("None stored.");
    return;
  }
  esp_core_dump_summary_t summary;
  memset(&summary, 0, sizeof(summary));
  if (esp_core_dump_get_summary(&summary) != ESP_OK) {
    out.println("A dump is stored but its summary could not be read.");
    return;
  }
  char reason[96] = "";
  if (esp_core_dump_get_panic_reason(reason, sizeof(reason)) != ESP_OK) {
    strlcpy(reason, "not recorded", sizeof(reason));
  }
  for (char* c = reason; *c; ++c) *c = reportSafeChar(*c);
  char build[sizeof(summary.app_elf_sha256) + 1];
  memcpy(build, summary.app_elf_sha256, sizeof(summary.app_elf_sha256));
  build[sizeof(build) - 1] = '\0';
  for (char* c = build; *c; ++c) *c = reportSafeChar(*c);
  // The dump keeps only the first eight hex digits of the build's SHA-256,
  // so the running build is compared on that many.
  char current[24] = "";
  esp_app_get_elf_sha256(current, sizeof(current));
  const size_t idLength = strlen(build);
  const bool sameBuild = idLength > 0 && strncmp(build, current, idLength) == 0;
  char task[sizeof(summary.exc_task) + 1];
  memcpy(task, summary.exc_task, sizeof(summary.exc_task));
  task[sizeof(task) - 1] = '\0';
  for (char* c = task; *c; ++c) *c = reportSafeChar(*c);

  out.print("Reason: ");
  out.println(reason);
  out.printf("Task: %s, PC 0x%08lx, cause %lu, address 0x%08lx\n", task,
             static_cast<unsigned long>(summary.exc_pc),
             static_cast<unsigned long>(summary.ex_info.exc_cause),
             static_cast<unsigned long>(summary.ex_info.exc_vaddr));
  out.print("Backtrace:");
  const uint32_t depth = summary.exc_bt_info.depth < 16 ? summary.exc_bt_info.depth : 16;
  for (uint32_t i = 0; i < depth; ++i) {
    out.printf(" 0x%08lx", static_cast<unsigned long>(summary.exc_bt_info.bt[i]));
  }
  out.println(summary.exc_bt_info.corrupted ? " (corrupted)" : "");
  out.print("Crashed build: ");
  out.print(build);
  out.println(sameBuild ? " (this firmware)"
                        : " (not this firmware: it crashed before an update)");
}

void DiagnosticLog::writeKeptLog(Print& out) {
  File file = LittleFS.open(CRASH_LOG_PATH, FILE_READ);
  if (!file) {
    out.println("None kept.");
    return;
  }
  uint8_t piece[128];
  for (;;) {
    const int got = file.read(piece, sizeof(piece));
    if (got <= 0) break;
    for (int i = 0; i < got; ++i) piece[i] = static_cast<uint8_t>(reportSafeChar(static_cast<char>(piece[i])));
    out.write(piece, static_cast<size_t>(got));
  }
  file.close();
}

void DiagnosticLog::writeReport(Print& out) {
  out.println("\n== Restarts ==");
  writeBootHistory(out);
  out.println("\n== Crash dump ==");
  writeCrashDump(out);
  out.println("\n== Log kept from the last crash or power fault ==");
  writeKeptLog(out);
  // After a wake from sleep the earlier ring is still the run before this
  // start's, but what ended that run was learned on a boot since forgotten.
  out.print("\n== Log from the run before this start");
  if (previousKnown_) {
    out.print(" (ended by: ");
    out.print(resetCauseText(cause_));
    out.print(")");
  }
  out.println(" ==");
  writeRun(out, rtc.active ^ 1U);
  out.println("\n== Log since this start ==");
  writeRun(out, rtc.active);
}

void DiagnosticLog::clearRecords() {
  Preferences prefs;
  if (prefs.begin(PREFS_NAMESPACE, false)) {
    prefs.remove(PREFS_KEY);
    prefs.end();
  }
  LittleFS.remove(CRASH_LOG_PATH);
  esp_core_dump_image_erase();
  println("[diag] crash records cleared");
}

// The magic, not the rings themselves: begin() already treats a missing magic
// as a ring that was never written, and lines logged between here and the
// restart then go with the rest. The NVS half went with the factory reset's
// own erase; removing it here as well keeps this whole on its own.
void DiagnosticLog::forgetEverything() {
  esp_core_dump_image_erase();
  portENTER_CRITICAL(&ringLock);
  rtc.magic = 0;
  portEXIT_CRITICAL(&ringLock);
}
