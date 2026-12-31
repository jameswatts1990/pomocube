#pragma once

// Time and targets (ROADMAP_V2.md C, release 1.7): weekly targets beside the
// daily ones, the year at a glance, the patterns card and the weekly review.
// The rest days themselves, and the streak that steps over them, live with the
// streak in CoreHistory.h; this header is everything built on top.
//
// Nothing here is stored. Every figure is read from the history the cube
// already keeps, against the targets and rest days as they are set now - the
// history does not record what a target was on the day, as the day headings on
// History already say.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "CoreSettings.h"
#include "CoreTime.h"
#include "CoreHistory.h"
#include "CoreMarks.h"

// ---------------------------------------------------------------------------
// Weekly targets (C2)
// ---------------------------------------------------------------------------
// A side's weekly target counts when the side is enabled and its weekly switch
// is on: schema 22's weeklyTargetOnMask, one bit per side, SET for on - the
// opposite sense to dailyTargetOffMask, because a weekly target is the
// exception and a new cube has none.
constexpr bool weeklyTargetCounted(bool enabled, uint8_t onMask, uint8_t side) {
  return enabled && side >= 1 && side <= 4 && ((onMask >> (side - 1)) & 1U) != 0;
}

// Work against a target, as the whole percentage a ring is drawn to: floored,
// so a ring never reads 100 until the target is met, and held at 100 past it.
constexpr uint8_t targetPercent(uint64_t seconds, uint32_t minutes) {
  return minutes == 0 ? 0
         : seconds >= static_cast<uint64_t>(minutes) * 60ULL
             ? 100
             : static_cast<uint8_t>(seconds * 100ULL /
                                    (static_cast<uint64_t>(minutes) * 60ULL));
}

// The daily targets as a day reads them: none at all on a rest day (C1), which
// is how the standby rim, Today on the glass, the day headings and the year's
// cells all come to show no target on one.
constexpr uint8_t dailyCountedOn(uint8_t countedMask, uint8_t restMask,
                                 uint8_t weekday) {
  return restDayOn(restMask, weekday) ? 0 : countedMask;
}

// ---------------------------------------------------------------------------
// The year at a glance (C3)
// ---------------------------------------------------------------------------
// Fifty-three weeks, in columns from the owner's week start, the last column
// this week: twelve months whole, whichever day today is. 371 days, inside the
// 400 the history window already reaches, so nothing new is kept.
constexpr uint8_t YEAR_WEEKS = 53;
constexpr uint16_t YEAR_DAYS = YEAR_WEEKS * 7;
static_assert(YEAR_DAYS <= STREAK_WINDOW_DAYS,
              "the year must sit inside the window the store is read over");

// The civil day of the first cell: the first day of the week 52 weeks before
// this one.
constexpr int32_t yearFirstDay(int32_t today, uint8_t todayWeekday,
                               uint8_t weekStart) {
  return today - daysIntoWeek(todayWeekday, weekStart) -
         static_cast<int32_t>(YEAR_WEEKS - 1) * 7;
}

// A day's shade: how much of that day's targets its work met, as the year's
// cell draws it. Four steps rather than a gradient, because a cell is a few
// pixels across and nobody can read a fifth.
//   0  no work
//   1  under a third of the day's targets
//   2  under two thirds - or work on a day with no target (a rest day, or no
//      side counted), which is shaded half way: real work, nothing to meet
//   3  two thirds or more
//   4  every target met
// The share is each side's work capped at its own target, over the sum of the
// targets - the reading the day ring makes, where work past one side's target
// does not close another's quarter.
// side is the side with the most work, whose colour the cell takes; 0 for none.
struct DayShade {
  uint8_t level = 0;
  uint8_t side = 0;
  bool rest = false;
  bool targeted = false;  // the day had a target to meet
};

inline DayShade dayShade(const uint32_t seconds[4], const uint16_t targetMinutes[4],
                         uint8_t countedMask, uint8_t restMask, uint8_t weekday) {
  DayShade shade;
  shade.rest = restDayOn(restMask, weekday);
  const uint8_t counted = dailyCountedOn(countedMask, restMask, weekday);
  uint64_t total = 0, met = 0, target = 0;
  uint32_t most = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    total += seconds[i];
    if (seconds[i] > most) {
      most = seconds[i];
      shade.side = static_cast<uint8_t>(i + 1);
    }
    if (((counted >> i) & 1U) == 0 || targetMinutes[i] == 0) continue;
    const uint64_t slot = static_cast<uint64_t>(targetMinutes[i]) * 60ULL;
    target += slot;
    met += seconds[i] < slot ? seconds[i] : slot;
  }
  shade.targeted = target > 0;
  if (total == 0) return shade;
  if (target == 0) {
    shade.level = 2;
  } else if (met >= target) {
    shade.level = 4;
  } else if (met * 3 >= target * 2) {
    shade.level = 3;
  } else if (met * 3 >= target) {
    shade.level = 2;
  } else {
    shade.level = 1;
  }
  return shade;
}

// ---------------------------------------------------------------------------
// Patterns (C4)
// ---------------------------------------------------------------------------
// Read over the last four weeks, today included: long enough to be a habit,
// short enough to be this habit rather than last spring's. The card stays away
// until the history reaches back two weeks, because a pattern read off three
// days is a coincidence said with confidence.
constexpr uint8_t PATTERN_DAYS = 28;
constexpr uint8_t PATTERN_MIN_DAYS = 14;

// The one pass the year and the patterns are both read from. Held on the heap
// by the caller - at 6 KB it does not belong on the loop task's stack - and
// filled by yearScanAdd() once per work record.
struct YearScan {
  int32_t today = 0;
  int32_t firstDay = 0;  // the first cell, yearFirstDay()
  uint8_t weekBack = 0;  // days of this week before today, daysIntoWeek()
  // The oldest day any work record starts on, for the two-week rule.
  int32_t oldestDay = INT32_MAX;
  uint32_t seconds[YEAR_DAYS][4] = {};
  // Inside the pattern window only.
  uint32_t hourSeconds[4][24] = {};
  uint32_t runSeconds[4] = {};
  uint32_t runs[4] = {};
  uint16_t pomodoros[4] = {};
  uint16_t stoppedEarly[4] = {};
};

inline void yearScanBegin(YearScan& scan, int32_t today, uint8_t todayWeekday,
                          uint8_t weekStart) {
  scan.today = today;
  scan.weekBack = daysIntoWeek(todayWeekday, weekStart);
  scan.firstDay = yearFirstDay(today, todayWeekday, weekStart);
  scan.oldestDay = INT32_MAX;
}

// One work record: its side, its start on the local wall clock (as
// HistoryStore::localStartOf() gives it), its tracked seconds, and, for a
// Pomodoro, whether it ran to the end. Tracked time is taken as running from
// the start without a break, the reading forEachLocalDayShare() makes, so the
// hour a minute is filed under is the hour the day figures put it in.
//
// A record is one unbroken run: the cube closes a timer at every pause it does
// not resume, every turn to another side and every break, so the average run is
// the average record. Records outside sides 1 to 4 carry no activity.
inline void yearScanAdd(YearScan& scan, int64_t side, int64_t localStart,
                        uint32_t duration, bool pomodoro, bool completed) {
  if (side < 1 || side > 4 || duration == 0) return;
  const uint8_t s = static_cast<uint8_t>(side - 1);
  const int32_t startDay = localDayOf(localStart);
  if (startDay < scan.oldestDay) scan.oldestDay = startDay;
  forEachLocalDayShare(localStart, duration, [&](int32_t day, uint32_t share) {
    const int32_t index = day - scan.firstDay;
    if (index < 0 || index >= static_cast<int32_t>(YEAR_DAYS) || day > scan.today) {
      return;
    }
    scan.seconds[index][s] += share;
  });
  if (startDay > scan.today || startDay <= scan.today - PATTERN_DAYS) return;
  scan.runSeconds[s] += duration;
  ++scan.runs[s];
  if (pomodoro) {
    ++scan.pomodoros[s];
    if (!completed) ++scan.stoppedEarly[s];
  }
  int64_t cursor = localStart;
  uint32_t left = duration;
  while (left > 0) {
    const int64_t intoHour = ((cursor % 3600) + 3600) % 3600;
    const uint32_t room = static_cast<uint32_t>(3600 - intoHour);
    const uint32_t share = room < left ? room : left;
    const int64_t ofDay = ((cursor % 86400) + 86400) % 86400;
    scan.hourSeconds[s][ofDay / 3600] += share;
    left -= share;
    cursor += share;
  }
}

// A day's four sides, or null outside the year.
inline const uint32_t* yearDay(const YearScan& scan, int32_t day) {
  const int32_t index = day - scan.firstDay;
  return index < 0 || index >= static_cast<int32_t>(YEAR_DAYS) ? nullptr
                                                               : scan.seconds[index];
}

struct SidePattern {
  uint32_t seconds = 0;          // work in the pattern window
  uint8_t halfBy = 0;            // half the work is done before this hour, 1..24
  uint32_t averageRun = 0;       // seconds
  uint16_t pomodoros = 0;
  uint16_t stoppedEarly = 0;
  uint32_t thisWeek = 0;         // seconds, this week so far
  // The same days of the week, averaged over the four weeks before this one,
  // so a Tuesday is measured against an average Monday and Tuesday rather than
  // an average whole week.
  uint32_t averageSoFar = 0;
};

struct Patterns {
  bool ready = false;  // two weeks of history
  uint8_t peakHour = 0;
  uint32_t peakSeconds = 0;
  uint32_t seconds = 0;
  SidePattern sides[4];
};

inline Patterns readPatterns(const YearScan& scan) {
  Patterns p;
  p.ready = scan.oldestDay != INT32_MAX &&
            scan.today - scan.oldestDay >= static_cast<int32_t>(PATTERN_MIN_DAYS);
  uint32_t hours[24] = {};
  const int32_t weekFirst = scan.today - scan.weekBack;
  for (uint8_t s = 0; s < 4; ++s) {
    SidePattern& side = p.sides[s];
    for (uint8_t h = 0; h < 24; ++h) {
      side.seconds += scan.hourSeconds[s][h];
      hours[h] += scan.hourSeconds[s][h];
    }
    if (side.seconds > 0) {
      uint64_t before = 0;
      for (uint8_t h = 0; h < 24; ++h) {
        before += scan.hourSeconds[s][h];
        if (before * 2 >= side.seconds) {
          side.halfBy = static_cast<uint8_t>(h + 1);
          break;
        }
      }
    }
    side.averageRun = scan.runs[s] ? scan.runSeconds[s] / scan.runs[s] : 0;
    side.pomodoros = scan.pomodoros[s];
    side.stoppedEarly = scan.stoppedEarly[s];
    uint64_t earlier = 0;
    for (int32_t day = weekFirst; day <= scan.today; ++day) {
      const uint32_t* now = yearDay(scan, day);
      if (now) side.thisWeek += now[s];
      for (uint8_t w = 1; w <= 4; ++w) {
        const uint32_t* then = yearDay(scan, day - 7 * w);
        if (then) earlier += then[s];
      }
    }
    side.averageSoFar = static_cast<uint32_t>(earlier / 4);
  }
  for (uint8_t h = 0; h < 24; ++h) {
    p.seconds += hours[h];
    if (hours[h] > p.peakSeconds) {
      p.peakSeconds = hours[h];
      p.peakHour = h;
    }
  }
  return p;
}

// How this week compares, in the card's three words: within a tenth of the
// average either way is "about the same", because a few minutes' difference
// is not a change anyone should act on.
enum class WeekTrend : uint8_t { None, Ahead, Behind, Level };

constexpr WeekTrend weekTrend(uint32_t thisWeek, uint32_t average) {
  return thisWeek == 0 && average == 0 ? WeekTrend::None
         : static_cast<uint64_t>(thisWeek) * 10 > static_cast<uint64_t>(average) * 11
             ? WeekTrend::Ahead
         : static_cast<uint64_t>(thisWeek) * 10 < static_cast<uint64_t>(average) * 9
             ? WeekTrend::Behind
             : WeekTrend::Level;
}

// ---------------------------------------------------------------------------
// The weekly review (C5)
// ---------------------------------------------------------------------------
// Today opens with it on the first day of the owner's week.
constexpr bool weekReviewDay(uint8_t weekday, uint8_t weekStart) {
  return daysIntoWeek(weekday, weekStart) == 0;
}

struct WeekReviewSide {
  bool shown = false;  // enabled, or worked on during the week
  uint32_t seconds = 0;
  bool daily = false;  // a daily target counted
  uint8_t daysMet = 0;
  uint8_t daysTargeted = 0;  // the week's days that had the target: not rest days
  bool weekly = false;
  uint16_t weeklyMinutes = 0;
  bool weeklyMet = false;
};

struct WeekReview {
  WeekReviewSide sides[4];
  uint32_t seconds = 0;
  uint8_t daysWorked = 0;  // days clearing the streak's floor
  int8_t bestDay = -1;     // 0..6 from the week's first day; -1 for an empty week
  uint32_t bestDaySeconds = 0;
  uint8_t restDays = 0;
};

// days[d][s] is day d of the week (from its first day, whose weekday is
// firstWeekday) and side s + 1. The targets are as set now.
inline WeekReview weekReview(const uint32_t days[7][4], uint8_t firstWeekday,
                             uint8_t enabledMask, const uint16_t dailyMinutes[4],
                             uint8_t dailyCountedMask,
                             const uint16_t weeklyMinutes[4],
                             uint8_t weeklyCountedMask, uint8_t restMask) {
  WeekReview r;
  for (uint8_t d = 0; d < 7; ++d) {
    const uint8_t weekday = static_cast<uint8_t>((firstWeekday + d) % 7);
    const bool rest = restDayOn(restMask, weekday);
    if (rest) ++r.restDays;
    uint32_t day = 0;
    for (uint8_t s = 0; s < 4; ++s) {
      day += days[d][s];
      WeekReviewSide& side = r.sides[s];
      side.seconds += days[d][s];
      if (rest || ((dailyCountedMask >> s) & 1U) == 0 || dailyMinutes[s] == 0) continue;
      ++side.daysTargeted;
      if (days[d][s] >= static_cast<uint32_t>(dailyMinutes[s]) * 60UL) ++side.daysMet;
    }
    r.seconds += day;
    if (day >= STREAK_MIN_SECONDS) ++r.daysWorked;
    if (day > r.bestDaySeconds) {
      r.bestDaySeconds = day;
      r.bestDay = static_cast<int8_t>(d);
    }
  }
  for (uint8_t s = 0; s < 4; ++s) {
    WeekReviewSide& side = r.sides[s];
    side.shown = ((enabledMask >> s) & 1U) != 0 || side.seconds > 0;
    side.daily = side.daysTargeted > 0;
    side.weekly = ((weeklyCountedMask >> s) & 1U) != 0 && weeklyMinutes[s] > 0;
    side.weeklyMinutes = side.weekly ? weeklyMinutes[s] : 0;
    side.weeklyMet =
        side.weekly && side.seconds >= static_cast<uint32_t>(weeklyMinutes[s]) * 60UL;
  }
  return r;
}

// The marks crossed in [from, to), epoch seconds: the hours and Pomodoros
// marks the week earned. A mark crossed before the clock was set carries no
// date and is in no week.
inline uint8_t marksEarnedBetween(const MarkTally& tally, int64_t from, int64_t to) {
  uint8_t earned = 0;
  for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
    if (tally.hourAt[i] > 0 && tally.hourAt[i] >= from && tally.hourAt[i] < to) ++earned;
  }
  for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i) {
    if (tally.pomodoroAt[i] > 0 && tally.pomodoroAt[i] >= from && tally.pomodoroAt[i] < to) {
      ++earned;
    }
  }
  return earned;
}
