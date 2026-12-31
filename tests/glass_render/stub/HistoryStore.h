#pragma once
// Host stand-in for HistoryStore: nothing is stored, and the two figures the
// standby face reads come from fields a scenario sets, and so do the marks.
#include "AppTypes.h"
class HistoryStore {
 public:
  struct FocusSummary { uint32_t todaySeconds = 0; uint16_t streakDays = 0; uint8_t weekDays = 0; uint8_t weekWindow = 7; bool restToday = false; bool valid = false; uint32_t weekSeconds = 0; SideWorkTally sides; MarkTally marks; uint16_t bestStreakDays = 0; bool marksPartial = false; };
  struct MarksSeen { uint8_t hours = 0; uint8_t pomodoros = 0; };
  MarksSeen marksSeen() const { return seen_; }
  void saveMarksSeen(const MarksSeen& seen) { seen_ = seen; }
  struct StorageUsage { uint32_t usedBytes = 0, totalBytes = 0, historyBytes = 0, droppedRecords = 0, trimmedSegments = 0; uint8_t percent = 0; bool nearFull = false, trimmed = false, dropping = false, valid = false; };
  bool append(const SessionRecord&) { return true; }
  bool appendFocusSession(const FocusSessionRecord&) { return true; }
  bool saveCheckpoint(const TimerCheckpoint&) { return true; }
  void clearCheckpoint() {}
  uint32_t workSecondsForSession(uint32_t) const { return 0; }
  StorageUsage usage() const { return usage_; }
  time_t oldestStart() const { return 0; }
  FocusSummary focusSummary(time_t, uint8_t, uint8_t) const { return summary_; }
  static bool localOffsetMinutes(time_t, int16_t& o) { o = 0; return true; }
  void rememberBestStreak(uint16_t) {}
  FocusSummary summary_; StorageUsage usage_; MarksSeen seen_;
};
