#pragma once

#include <Arduino.h>

#include "CoreLogic.h"

// The serial log, kept. Every line the firmware writes goes to the UART as it
// always did and into a ring in RTC memory, which a crash, a watchdog, a
// software restart, the RESET button and deep sleep all leave alone - so the
// lines from just before a fault are still there after the restart it caused,
// which is the moment they matter and the moment the console has lost them.
// Only taking the power away clears it.
//
// Two rings: the run in progress and the one before it. A boot that follows a
// crash or a brownout also copies the earlier ring to LittleFS, because the
// next restart would otherwise overwrite it before anyone thought to look.
//
// The report this feeds is meant to be pasted into a public issue, so the ring
// keeps no network names, MAC address or activity names: a caller writes those
// through hide(), which sends the value to the UART and a placeholder to the
// ring. The developer at a console still sees everything.
class DiagnosticLog : public Print {
 public:
  // RTC slow memory is 8 KB on the S3. Two rings of this size and the header
  // leave room for what the core and the sleep code keep there.
  static constexpr uint16_t RING_BYTES = 2560;
  static constexpr uint8_t BOOT_RECORDS = 10;

  // Instead of Serial.begin(): starts the UART, then adopts the rings.
  void begin(unsigned long baud);
  // Once Preferences can be opened: the boot history in NVS.
  void recordBoot();
  // Once LittleFS is mounted: the copy of a crash's log.
  void keepCrashLog();
  // Every loop pass. Cheap; the RTC figures move every few seconds.
  void tick(uint32_t now);

  size_t write(uint8_t c) override;
  size_t write(const uint8_t* data, size_t size) override;
  using Print::write;

  // value to the UART, placeholder to the ring.
  void hide(const char* value, const char* placeholder);

  uint8_t resetCause() const { return cause_; }
  // Awake time since the chip last started properly: deep sleep pauses the
  // count rather than restarting it, since a wake is not a new run.
  uint32_t awakeSeconds() const;
  uint32_t lowestFreeHeap() const;
  uint32_t lowestLargestBlock() const;
  uint32_t bootNumber() const { return bootNumber_; }

  // Where the loop is (LoopStep, CoreLogic.h). Each part of a pass names itself
  // as it starts; the record sits in RTC memory beside the rings, so the start
  // after a hang - a watchdog restart or a RESET - can say what the run before
  // was doing. step() returns the step it replaces, so a part called from
  // inside another (a flush inside a render) hands the loop back to it.
  LoopStep step(LoopStep next);
  // The screen (DeviceState) and the view the loop is on, kept with the step.
  void where(uint8_t state, uint8_t view);
  // Around every pass, not its pause: a pass past LOOP_SLOW_PASS_MS is logged
  // with the step that took longest.
  void beginPass();
  void endPass(uint32_t now);
  // What the run before was doing when it ended. Unknown after power loss.
  LoopWhere previousWhere() const { return loopWhereUnpack(previousWhere_); }

  // The sections of the report the log owns: restarts, the crash dump, the
  // kept log and both rings. Written through out in pieces.
  void writeReport(Print& out);
  // Boot history, the kept crash log and the core dump. The rings are left:
  // they are this run's and the last, and go by themselves.
  void clearRecords();
  // The factory reset: the records above and both rings, which the restart
  // that follows would otherwise carry into the new owner's first report.
  void forgetEverything();

 private:
  void ringWrite(const char* data, size_t size);
  void ringWriteRaw(const char* data, size_t size);
  void writeRun(Print& out, uint8_t which);
  void writeBootHistory(Print& out);
  void writeCrashDump(Print& out);
  void writeKeptLog(Print& out);

  uint8_t cause_ = 0;
  bool hiding_ = false;
  bool lineStart_ = true;
  bool previousKnown_ = false;
  uint32_t previousAwake_ = 0;
  uint32_t previousLowestHeap_ = 0;
  uint32_t bootNumber_ = 0;
  uint32_t lastTick_ = 0;

  uint16_t previousWhere_ = 0;
  uint32_t previousStepAt_ = 0;
  uint32_t previousPassAt_ = 0;
  LoopStep step_ = LoopStep::None;
  uint8_t state_ = 0;
  uint8_t view_ = 0;
  uint32_t passStartedUs_ = 0;
  uint32_t stepStartedUs_ = 0;
  uint32_t longestUs_ = 0;
  LoopStep longestStep_ = LoopStep::None;
  bool slowLogged_ = false;
  uint32_t slowLoggedAt_ = 0;
  uint32_t slowHeldBack_ = 0;
};

extern DiagnosticLog Log;

// A part of the pass that runs inside another: names itself for as long as it
// is in scope and hands the loop back to the part that called it, on every
// return path.
class LoopStepScope {
 public:
  explicit LoopStepScope(LoopStep step) : was_(Log.step(step)) {}
  ~LoopStepScope() { Log.step(was_); }
  LoopStepScope(const LoopStepScope&) = delete;
  LoopStepScope& operator=(const LoopStepScope&) = delete;

 private:
  LoopStep was_;
};
