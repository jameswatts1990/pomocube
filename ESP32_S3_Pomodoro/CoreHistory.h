#pragma once

// History records and summaries: daily statistics, the day ring, session
// strips, streaks, storage, record version 5 and its amendments, export and
// import, and the summaries built from them.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreSides.h"
#include "CoreTime.h"

// How far back a streak may reach. This used to be the retention period plus
// slack, because a record older than ninety days did not exist to be counted.
// With history kept until the partition fills, the bound is no longer the file
// but the day array the scan fills: one uint32_t per day, which is why the
// window is a deliberate figure rather than "all of it". A year and five weeks
// outlasts any streak an owner is realistically holding, and the array it
// implies is 1.6 KB - small enough to keep, too large to leave on the loop
// task's stack, so focusSummary() holds it statically.
constexpr uint16_t STREAK_WINDOW_DAYS = 400;

// A day joins the streak once it holds a minute of tracked work. Without a
// floor, a cube knocked onto a side for twenty seconds would carry a streak
// through a day with no focus in it at all.
constexpr uint32_t STREAK_MIN_SECONDS = 60;

// Rest days (ROADMAP_V2.md C1): the weekdays the owner has said are not
// working days, one bit per weekday in struct tm's numbering - Sunday in bit 0
// - as schema 22 stores them. A rest day with no work is neither a day kept
// nor a day missed: it does not break a streak, it is not counted in one, and
// it is left out of "N of last 7 days". Work done on one still counts, towards
// the totals and towards the streak, because the minutes were real.
constexpr bool restDayOn(uint8_t mask, uint8_t weekday) {
  return weekday < 7 && ((mask >> weekday) & 1U) != 0;
}

// The weekday `back` days before a day whose weekday is `weekday`.
constexpr uint8_t weekdayBefore(uint8_t weekday, uint32_t back) {
  return static_cast<uint8_t>((weekday % 7 + 7 - back % 7) % 7);
}

// The rest days as the day arrays below need them: indexed by days before
// today, so today's weekday is the anchor.
struct RestDays {
  uint8_t mask = 0;
  uint8_t todayWeekday = 0;
  constexpr bool at(uint32_t back) const {
    return mask != 0 && restDayOn(mask, weekdayBefore(todayWeekday, back));
  }
};

// daySeconds[0] is today, [1] yesterday, and so on. The count starts at today
// when today already qualifies and at yesterday when it does not: a streak that
// reset to zero every midnight would read "no streak" all morning, which is the
// hour it is least true. A rest day with no work is stepped over: the run goes
// on past it, one day no longer.
inline uint16_t streakLength(const uint32_t* daySeconds, uint16_t count,
                             const RestDays& rest,
                             uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr || count == 0) return 0;
  uint16_t index = daySeconds[0] >= minimum ? 0 : 1;
  uint16_t days = 0;
  while (index < count) {
    if (daySeconds[index] >= minimum) {
      ++days;
    } else if (!rest.at(index)) {
      break;
    }
    ++index;
  }
  return days;
}

inline uint16_t streakLength(const uint32_t* daySeconds, uint16_t count,
                             uint32_t minimum = STREAK_MIN_SECONDS) {
  return streakLength(daySeconds, count, RestDays{}, minimum);
}

// summary.json's per-side figures (A05), tallied inside focusSummary()'s own
// day-share callback so they come out of the pass that makes the streak and
// the glass's "today": one fold, one set of day boundaries, and a side's
// minutes can never disagree with the day they are part of. back is days
// before today, as in daySeconds; weekBack is how many days of this week have
// gone before today (daysIntoWeek()), so the week reaches back to its own
// first day, Monday or Sunday as the owner chose. Sides outside 1-4 carry no
// activity and are not tallied.
//
// lastWeek is the week before this one, day by day from its first day, for
// Today's weekly review (C5): the same pass, so the review costs no read of its
// own and cannot disagree with the streak printed beside it.
struct SideWorkTally {
  uint32_t today[4] = {0, 0, 0, 0};
  uint32_t week[4] = {0, 0, 0, 0};
  uint32_t lastWeek[7][4] = {};
};

inline void tallySideWork(SideWorkTally& tally, int64_t side, int32_t back,
                          uint8_t weekBack, uint32_t seconds) {
  if (side < 1 || side > 4 || back < 0) return;
  const uint8_t i = static_cast<uint8_t>(side - 1);
  if (back == 0) tally.today[i] += seconds;
  if (back <= static_cast<int32_t>(weekBack)) {
    tally.week[i] += seconds;
  } else if (back <= static_cast<int32_t>(weekBack) + 7) {
    tally.lastWeek[weekBack + 7 - back][i] += seconds;
  }
}

// This week's tracked work from the same day array: today and the weekBack
// days before it.
inline uint32_t weekSecondsFromDays(const uint32_t* daySeconds, uint16_t count,
                                    uint8_t weekBack) {
  if (daySeconds == nullptr) return 0;
  uint64_t total = 0;
  for (uint16_t i = 0; i < count && i <= weekBack; ++i) total += daySeconds[i];
  return total > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(total);
}

// Room for the widest line either helper below can produce.
constexpr size_t STAT_TEXT_SIZE = 28;

// The wording of the two stat rows, kept here rather than inline in the
// renderer so the host tests cover the boundaries the eye would miss: the hour
// that has no minutes with it, and the day with nothing on it yet.
inline void focusTodayText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const unsigned long minutes = seconds / 60UL;
  if (minutes == 0) {
    snprintf(out, size, "No focus yet today");
  } else if (minutes < 60) {
    snprintf(out, size, "%lum focused today", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh focused today", minutes / 60);
  } else {
    snprintf(out, size, "%luh %lum focused today", minutes / 60, minutes % 60);
  }
}

// The same figure in the shorter wording larger text uses. "focused today" at
// 12 pt is wider than any row of the circle can give (256 px for the widest
// day), so the larger face says "today" and leaves the rest to the eye: the
// row it sits in is still the figure under the clock.
inline void focusTodayShortText(uint32_t seconds, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const unsigned long minutes = seconds / 60UL;
  if (minutes == 0) {
    snprintf(out, size, "None yet today");
  } else if (minutes < 60) {
    snprintf(out, size, "%lum today", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh today", minutes / 60);
  } else {
    snprintf(out, size, "%luh %lum today", minutes / 60, minutes % 60);
  }
}

// ---------------------------------------------------------------------------
// The day ring: today's work against the daily targets (schema 20)
// ---------------------------------------------------------------------------
// The standby rim, the menu's Today entry and the Sides page all read the day
// the same way, so the arithmetic is here and host-tested once.
//
// Only a COUNTED side takes part: one that is enabled and whose daily target is
// switched on. A disabled side can never move its target, and a side whose
// target is off has asked to be left out of the day; counting either would
// keep the ring from ever closing.
//
// Each counted side owns the quarter of the ring beside its own wall - side 2's
// at twelve in the reference pose, side 3's at three, side 4's at six and side
// 1's at nine - and fills it clockwise from the quarter's start with its work
// today against its own target, capped at the quarter's end. Quarters rather
// than slots in proportion to the targets (as before 1.2.1), because the
// colour then sits next to the face that earns it: a glance at the orange
// stretch is a glance at the orange wall. The proportions are the Sides page's
// to show. Work past one side's target does not spill into the next quarter: a
// closed quarter says that side's target was met, which is the meaning
// DESIGN.md 6 gives a filled ring. A side not counted leaves its quarter as bare track.
//
// topSide is the side whose wall is above the glass as the screen is drawn -
// sideAtGlassTop() works it out from the panel's turn - so the quarters stay
// beside their walls whichever wall the cube stands on.
//
// Fractions of a whole turn, from twelve clockwise. The quarter at twelve
// starts before it, at -0.125. filled == start is a quarter with nothing in it
// yet.
struct DayRing {
  uint8_t counted = 0;       // sides with a target in the day
  uint8_t met = 0;           // of those, sides at or past their target
  uint32_t targetMinutes = 0;
  // Work on the counted sides, NOT capped: the menu says "5h 10m of 4h" when
  // the day ran over, which is the truth the owner asked for.
  uint32_t countedSeconds = 0;
  float start[4] = {0, 0, 0, 0};
  float end[4] = {0, 0, 0, 0};
  float filled[4] = {0, 0, 0, 0};
};

constexpr bool dailyTargetCounted(bool enabled, uint32_t offMask,
                                  uint8_t side) {
  return enabled && side >= 1 && side <= 4 &&
         ((offMask >> (side - 1)) & 1U) == 0;
}

inline DayRing dayRing(const uint32_t todaySeconds[4],
                       const uint16_t targetMinutes[4], uint8_t countedMask,
                       uint8_t topSide = 2) {
  DayRing ring;
  if (topSide < 1 || topSide > 4) topSide = 2;
  for (uint8_t i = 0; i < 4; ++i) {
    if (((countedMask >> i) & 1U) == 0 || targetMinutes[i] == 0) continue;
    ++ring.counted;
    ring.targetMinutes += targetMinutes[i];
    ring.countedSeconds += todaySeconds[i];
    const uint32_t slotSeconds = static_cast<uint32_t>(targetMinutes[i]) * 60UL;
    const bool met = todaySeconds[i] >= slotSeconds;
    if (met) ++ring.met;
    const uint8_t place = static_cast<uint8_t>(
        (wallClockPlace(static_cast<uint8_t>(i + 1)) + 4 -
         wallClockPlace(topSide)) & 0x03);
    ring.start[i] = place * 0.25f - 0.125f;
    ring.end[i] = ring.start[i] + 0.25f;
    // Met is the quarter's end exactly, so rounding cannot leave a hairline of
    // track showing on a ring whose every target is met.
    ring.filled[i] =
        met ? ring.end[i]
            : ring.start[i] + 0.25f * static_cast<float>(todaySeconds[i]) /
                                  static_cast<float>(slotSeconds);
  }
  return ring;
}

// A side's share of the day's total target, as a whole percentage: the figure
// beside each side's ring on the Sides page. Rounded to nearest, so three
// equal targets read 33% each rather than one of them owning the remainder.
constexpr uint8_t targetSharePercent(uint32_t minutes, uint32_t totalMinutes) {
  return totalMinutes == 0 || minutes > totalMinutes
             ? 0
             : static_cast<uint8_t>((minutes * 200UL + totalMinutes) /
                                    (totalMinutes * 2UL));
}

// Minutes as the glass writes a span: "45m", "2h", "3h 10m".
inline void minutesSpanText(uint32_t minutes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  if (minutes < 60) {
    snprintf(out, size, "%lum", static_cast<unsigned long>(minutes));
  } else if (minutes % 60 == 0) {
    snprintf(out, size, "%luh", static_cast<unsigned long>(minutes / 60));
  } else {
    snprintf(out, size, "%luh %lum", static_cast<unsigned long>(minutes / 60),
             static_cast<unsigned long>(minutes % 60));
  }
}

// The menu's Today entry: the value row and the hint row under it. With
// targets counted it is today's work on those sides against their total and
// how many were met; with none, the day's work alone - the entry still answers
// the question its name asks.
constexpr size_t TODAY_TEXT_SIZE = 28;

//
// On a rest day (C1) no target is set, whatever the Sides page holds: the
// caller passes an empty ring and restDay, and the hint says why there is no
// target rather than suggesting none was ever set.
inline void todayMenuText(const DayRing& ring, uint32_t allSeconds,
                          char* value, size_t valueSize, char* hint,
                          size_t hintSize, bool restDay = false) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  char work[12] = {};
  if (ring.counted == 0) {
    minutesSpanText(allSeconds / 60UL, work, sizeof(work));
    snprintf(value, valueSize, "%s today", work);
    snprintf(hint, hintSize, restDay ? "Rest day" : "No daily targets");
    return;
  }
  char target[12] = {};
  minutesSpanText(ring.countedSeconds / 60UL, work, sizeof(work));
  minutesSpanText(ring.targetMinutes, target, sizeof(target));
  snprintf(value, valueSize, "%s of %s", work, target);
  if (ring.counted == 1) {
    snprintf(hint, hintSize, ring.met ? "Target met" : "Target not met yet");
  } else {
    snprintf(hint, hintSize, "%u of %u targets met",
             static_cast<unsigned>(ring.met),
             static_cast<unsigned>(ring.counted));
  }
}

// A press on Today steps through the work sides, one at a time, and back to
// the day: page 0 is the day as todayMenuText() reads it, and pages 1 to 4 are
// the sides of those numbers. Only the enabled sides are visited - a disabled
// side has no work to report - and a counted side reads against its own
// target, so the owner can see which of "2 of 3 targets met" is the one still
// open. A side with no target says so rather than being skipped: its time is
// still the day's work.
//
// The next page after `page`, wrapping to the day after the last enabled side.
// With none enabled there is nothing to step to, and the day stays.
constexpr uint8_t TODAY_DAY_PAGE = 0;

inline uint8_t nextTodayPage(uint8_t page, uint8_t enabledMask) {
  for (uint8_t side = page + 1; side <= 4; ++side) {
    if ((enabledMask >> (side - 1)) & 1U) return side;
  }
  return TODAY_DAY_PAGE;
}

// One side's page: its work today, against its target when it is counted, and
// whether that target is met.
inline void todaySideText(uint32_t seconds, uint16_t targetMinutes,
                          bool counted, char* value, size_t valueSize,
                          char* hint, size_t hintSize, bool restDay = false) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  char work[12] = {};
  minutesSpanText(seconds / 60UL, work, sizeof(work));
  if (restDay || !counted || targetMinutes == 0) {
    snprintf(value, valueSize, "%s today", work);
    snprintf(hint, hintSize, restDay ? "Rest day" : "No daily target");
    return;
  }
  char target[12] = {};
  minutesSpanText(targetMinutes, target, sizeof(target));
  snprintf(value, valueSize, "%s of %s", work, target);
  snprintf(hint, hintSize, "%s",
           seconds >= static_cast<uint32_t>(targetMinutes) * 60UL
               ? "Target met"
               : "Target not met yet");
}

// The history page's day heading says the same thing as the Today entry, in a
// sentence's lower case because it follows the day's figure after a dot. A
// past day is over, so its unmet target is "not met" rather than "not met
// yet"; today's still has time, and says so.
inline void dayTargetsText(const DayRing& ring, bool today, char* out,
                           size_t size) {
  if (out == nullptr || size == 0) return;
  out[0] = '\0';
  if (ring.counted == 0) return;
  if (ring.counted == 1) {
    snprintf(out, size, "%s", ring.met ? "target met"
                              : today  ? "target not met yet"
                                       : "target not met");
  } else if (ring.met == ring.counted) {
    snprintf(out, size, "all %u targets met", static_cast<unsigned>(ring.counted));
  } else {
    snprintf(out, size, "%u of %u targets met%s", static_cast<unsigned>(ring.met),
             static_cast<unsigned>(ring.counted), today ? " so far" : "");
  }
}

// A session's strip on the history page: its span from start to end, with
// each timer where it ran. Sessions get a strip rather than a ring because a
// ring is a target filling (DESIGN.md 6) and a session has no target - a
// session ring would read "finished" at its end whatever happened in it.
//
// The timers are kept as they stream past, before the session record that
// gives the span arrives, so they are held as absolute times and placed only
// once the span is known. The array is fixed: sixteen is eight Pomodoros and
// their breaks, four hours of the commonest shape, and past that the two
// neighbours whose joined span is shortest are merged - the least visible
// change to the drawing - taking the kind of the longer. Nothing is dropped,
// so the strip's ends stay where the session's first and last timers were.
constexpr uint8_t SESSION_STRIP_MAX = 16;

constexpr uint8_t STRIP_BREAK = 0;  // kind for a break; 1 to 4 are sides

struct StripSegment {
  int64_t start = 0;
  uint32_t duration = 0;
  uint8_t kind = STRIP_BREAK;
};

struct SessionStrip {
  uint8_t count = 0;
  StripSegment segment[SESSION_STRIP_MAX];
};

inline void addStripSegment(SessionStrip& strip, int64_t start,
                            uint32_t duration, uint8_t kind) {
  if (start <= 0 || duration == 0) return;  // Nowhere to draw it.
  if (strip.count == SESSION_STRIP_MAX) {
    uint8_t best = 0;
    int64_t bestSpan = INT64_MAX;
    for (uint8_t i = 0; i + 1 < strip.count; ++i) {
      const StripSegment& a = strip.segment[i];
      const StripSegment& b = strip.segment[i + 1];
      const int64_t from = a.start < b.start ? a.start : b.start;
      const int64_t aEnd = a.start + a.duration, bEnd = b.start + b.duration;
      const int64_t span = (aEnd > bEnd ? aEnd : bEnd) - from;
      if (span < bestSpan) {
        bestSpan = span;
        best = i;
      }
    }
    StripSegment& a = strip.segment[best];
    const StripSegment& b = strip.segment[best + 1];
    const int64_t from = a.start < b.start ? a.start : b.start;
    const int64_t aEnd = a.start + a.duration, bEnd = b.start + b.duration;
    const int64_t to = aEnd > bEnd ? aEnd : bEnd;
    if (b.duration > a.duration) a.kind = b.kind;
    a.start = from;
    a.duration = static_cast<uint32_t>(to - from);
    for (uint8_t i = best + 1; i + 1 < strip.count; ++i) {
      strip.segment[i] = strip.segment[i + 1];
    }
    --strip.count;
  }
  StripSegment& added = strip.segment[strip.count++];
  added.start = start;
  added.duration = duration;
  added.kind = kind;
}

// Where a segment sits along its session, in thousandths of the span, clamped
// to it: a recovered timer can be stamped a second either side of its session.
struct StripSpan {
  uint16_t left = 0;
  uint16_t width = 0;
};

inline StripSpan stripSpan(int64_t sessionStart, uint32_t sessionDuration,
                           const StripSegment& segment) {
  StripSpan span;
  if (sessionStart <= 0 || sessionDuration == 0) return span;
  const int64_t end = sessionStart + sessionDuration;
  int64_t from = segment.start, to = segment.start + segment.duration;
  if (from < sessionStart) from = sessionStart;
  if (to > end) to = end;
  if (to <= from) return span;
  span.left = static_cast<uint16_t>((from - sessionStart) * 1000 / sessionDuration);
  // From the rounded ends rather than the rounded length, so two timers that
  // touch are drawn touching.
  const uint16_t right =
      static_cast<uint16_t>((to - sessionStart) * 1000 / sessionDuration);
  span.width = right > span.left ? static_cast<uint16_t>(right - span.left) : 1;
  return span;
}

// How many of the last `window` days, today included, cleared the floor. The
// gentler half of the streak row: a streak is all or nothing, so one missed
// Saturday used to turn "9 day streak" into "No streak yet" on Monday morning -
// a line that scolds the owner who just had their best fortnight.
constexpr uint8_t STREAK_WEEK_DAYS = 7;

constexpr uint8_t daysWithFocus(const uint32_t* daySeconds, uint16_t count,
                                uint8_t window = STREAK_WEEK_DAYS,
                                uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr) return 0;
  uint8_t days = 0;
  for (uint16_t index = 0; index < count && index < window; ++index) {
    if (daySeconds[index] >= minimum) ++days;
  }
  return days;
}

// The same with the rest days left out (C1): `window` is how many of the last
// STREAK_WEEK_DAYS days count at all - every day but a rest day with no work in
// it - and `worked` how many of those cleared the floor. A week with Saturday
// and Sunday as rest days reads "5 of last 5 days" on Monday morning rather
// than "5 of last 7 days", which scolded the owner for two days off they had
// planned. A rest day with work in it is in both figures.
struct RecentDays {
  uint8_t worked = 0;
  uint8_t window = STREAK_WEEK_DAYS;
};

inline RecentDays recentFocusDays(const uint32_t* daySeconds, uint16_t count,
                                  const RestDays& rest,
                                  uint32_t minimum = STREAK_MIN_SECONDS) {
  RecentDays recent;
  recent.window = 0;
  if (daySeconds == nullptr) return recent;
  for (uint16_t index = 0; index < count && index < STREAK_WEEK_DAYS; ++index) {
    const bool worked = daySeconds[index] >= minimum;
    if (!worked && rest.at(index)) continue;
    ++recent.window;
    if (worked) ++recent.worked;
  }
  return recent;
}

// A streak is only named once it is long enough to be worth protecting. Below
// that the row reports the week instead, which says the same thing for a new
// owner ("2 of last 7 days") and something kinder after a gap ("6 of last 7
// days" rather than "No streak yet").
constexpr uint16_t STREAK_NAMED_FROM = 3;

inline void focusStreakText(uint16_t streak, uint8_t week, char* out,
                            size_t size, uint8_t window = STREAK_WEEK_DAYS) {
  if (out == nullptr || size == 0) return;
  if (streak >= STREAK_NAMED_FROM) {
    snprintf(out, size, "%u day streak", static_cast<unsigned>(streak));
  } else if (week > 0) {
    snprintf(out, size, "%u of last %u days", static_cast<unsigned>(week),
             static_cast<unsigned>(window > STREAK_WEEK_DAYS ? STREAK_WEEK_DAYS
                                   : window < week          ? week
                                                            : window));
  } else {
    snprintf(out, size, "No focus this week");
  }
}

// How full the history partition may get before the cube starts asking for a
// backup. History is no longer dropped at ninety days, which removes a silent
// and undated loss of the oldest records but gives the store an end it did not
// have before. An end that arrives unannounced is the worse failure of the two,
// so the warning is deliberately early: at 80% a daily owner still has weeks to
// export, where a threshold set at 95% would leave days.
constexpr uint8_t STORAGE_WARN_PERCENT = 80;

// Floored, so the figure never claims ground the store has not lost yet, and
// 100 is reserved for a partition with genuinely nothing left: a reading that
// rounded 99.6% up to full would present a working cube as a stopped one.
constexpr uint8_t storagePercentUsed(uint32_t usedBytes, uint32_t totalBytes) {
  if (totalBytes == 0) return 0;
  if (usedBytes >= totalBytes) return 100;
  return static_cast<uint8_t>((static_cast<uint64_t>(usedBytes) * 100ULL) /
                              totalBytes);
}

// A store whose size could not be read is not near full - it is unknown, and
// the caller reports that as a fault rather than as room to spare. Deciding it
// here would turn an unreadable partition into a reassuring 0%.
constexpr bool storageNearFull(uint32_t usedBytes, uint32_t totalBytes) {
  return totalBytes != 0 &&
         storagePercentUsed(usedBytes, totalBytes) >= STORAGE_WARN_PERCENT;
}

// Frames whole {...} objects out of a byte stream, for importing an export back
// onto a cube.
//
// It has to be a state machine rather than a split on newlines, for two
// reasons. The JSON export is one long line, so there are no newlines to split
// on; and the browser hands the file over in chunks whose boundaries fall
// wherever the network put them, so a record is routinely cut in half between
// two calls. Counting braces survives both.
//
// String-aware, and that is the part worth testing rather than eyeballing: an
// activity name is the owner's own text, so a name containing a brace must not
// be read as structure, a quote inside one must not end the string early, and a
// backslash before that quote must not be read as escaping it when it was
// itself escaped.
enum class FrameStep : uint8_t {
  Skip,    // Between records. The caller is holding nothing.
  Begin,   // Opened a record: start the buffer with this byte.
  Inside,  // Part of the record: append this byte.
  End      // Closed the record: append this byte, then take the buffer.
};

struct JsonObjectFramer {
  uint16_t depth = 0;
  bool inString = false;
  bool escaped = false;

  void reset() {
    depth = 0;
    inString = false;
    escaped = false;
  }

  constexpr FrameStep feed(char c) {
    if (depth == 0) {
      if (c != '{') return FrameStep::Skip;
      depth = 1;
      inString = false;
      escaped = false;
      return FrameStep::Begin;
    }
    if (escaped) {
      // Whatever this byte is, it was spoken for by the backslash before it -
      // including a backslash, which is why the flag is cleared rather than
      // toggled.
      escaped = false;
      return FrameStep::Inside;
    }
    if (c == '\\') {
      escaped = true;
      return FrameStep::Inside;
    }
    if (c == '"') {
      inString = !inString;
      return FrameStep::Inside;
    }
    if (inString) return FrameStep::Inside;
    if (c == '{') {
      ++depth;
      return FrameStep::Inside;
    }
    if (c == '}') {
      --depth;
      return depth == 0 ? FrameStep::End : FrameStep::Inside;
    }
    return FrameStep::Inside;
  }
};

// ---------------------------------------------------------------------------
// History records and the export (batch B of the second user-journey review)
// ---------------------------------------------------------------------------

// The history line, version 5, and the only version read (the clean cut, 1.6:
// docs/ROADMAP_V2.md B3; a store written before it is formatted once, by the
// owner's choice). Each line carries "v":5 and a "record" kind. A timer or a
// session carries its UTC offset ("tz", in minutes, so a past day stays where
// it fell after the owner changes zone) unless nobody could vouch for one, and
// "tzEnd" when its end fell in another offset: a timer across a clock change.
// A timer's mode is pomodoro, open or extension (+5); its status says how it
// closed; "unconfirmed" marks one the idle guard closed with nobody there to
// answer. The amendment lines - exclude, restore, trim and note - make history
// amendable without rewriting it (see "History record version 5" below). A
// line of any other version is in no figure, and the import refuses it.
constexpr uint8_t HISTORY_RECORD_VERSION = 5;

// How a timer closed. Owner choices and the cube's own decisions are kept
// apart, because a timesheet reads "interrupted" as something going wrong.
enum class TimerOutcome : uint8_t {
  Completed,    // A countdown reached its target.
  Switched,     // The owner turned to another activity.
  Ended,        // The owner ended the timer or the session.
  Kept,         // Overtime after the bell, filed by Keep.
  Interrupted,  // The cube closed it: timeout, battery, restart, nobody there.
};

constexpr const char* timerOutcomeName(TimerOutcome outcome) {
  return outcome == TimerOutcome::Completed  ? "completed"
         : outcome == TimerOutcome::Switched ? "switched"
         : outcome == TimerOutcome::Ended    ? "ended"
         : outcome == TimerOutcome::Kept     ? "kept"
                                             : "interrupted";
}

// A +5 extension is a countdown but not a Pomodoro: written as one, it was
// tallied as a finished Pomodoro on the dashboard and in every export (D3).
constexpr const char* timerModeName(bool pomodoro, bool extension) {
  return extension ? "extension" : (pomodoro ? "pomodoro" : "open");
}

inline bool countsAsPomodoro(const char* kind, const char* mode) {
  return kind && mode && strcmp(kind, "work") == 0 &&
         strcmp(mode, "pomodoro") == 0;
}

// seconds / unitSeconds to exactly four decimal places, rounded half up in
// integer arithmetic. Two places per row was the D1 bug: 25 minutes is 0.4167
// h, written as 0.42, and a column of them summed to a figure nobody worked.
inline void fixed4Text(uint64_t seconds, uint32_t unitSeconds, char* out,
                       size_t size) {
  if (out == nullptr || size == 0) return;
  if (unitSeconds == 0) {
    snprintf(out, size, "0.0000");
    return;
  }
  const uint64_t scaled = (seconds * 10000ULL + unitSeconds / 2) / unitSeconds;
  snprintf(out, size, "%llu.%04llu",
           static_cast<unsigned long long>(scaled / 10000ULL),
           static_cast<unsigned long long>(scaled % 10000ULL));
}

// ISO 8601 offset, "+01:00". Half- and three-quarter-hour zones exist.
inline void utcOffsetText(int32_t minutes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const char sign = minutes < 0 ? '-' : '+';
  // Real offsets stay within a day. The clamp holds a corrupt record's figure
  // to two hour digits, which also lets GCC prove the text fits the caller's
  // 12-byte buffer (-Wformat-truncation), and keeps INT32_MIN from overflowing
  // on negation.
  const int64_t wide = minutes < 0 ? -static_cast<int64_t>(minutes) : minutes;
  const unsigned magnitude = static_cast<unsigned>(wide > 5999 ? 5999 : wide);
  snprintf(out, size, "%c%02u:%02u", sign, magnitude / 60u, magnitude % 60u);
}

// localCivilSeconds is the local wall clock read as if it were UTC (days from
// civilDayNumber times 86400 plus the time of day). newlib's struct tm has no
// tm_gmtoff, so this is how the offset is recovered from localtime_r().
constexpr int32_t utcOffsetMinutesFor(int64_t localCivilSeconds, int64_t utc) {
  return static_cast<int32_t>((localCivilSeconds - utc) / 60);
}

// The zone a record's end fell in, worked out from the zone installed now.
// That zone is trusted only if it gives the record's start the offset the
// record holds: a line written in Tokyo and read in London learns nothing
// about Tokyo's clocks from London's, and keeps its start's offset.
constexpr int32_t endOffsetMinutes(int32_t startOffset, int32_t installedAtStart,
                                   int32_t installedAtEnd) {
  return installedAtStart == startOffset ? installedAtEnd : startOffset;
}

// The offset a record's end is shown in. hasEnd is a "tzEnd" on the line;
// zoned is a "tz". A line with no zone - a timer recovered at boot before the
// zone was installed - is shown wholly in the zone installed now. A zoned line
// without "tzEnd" ended in its start's zone, unless its end was trimmed, which
// is not the end the line describes: then it is worked out afresh.
constexpr int32_t recordEndOffset(bool zoned, int32_t startOffset, bool hasEnd,
                                  int32_t endOffset, bool trimmed,
                                  int32_t installedAtStart,
                                  int32_t installedAtEnd) {
  return trimmed   ? (zoned ? endOffsetMinutes(startOffset, installedAtStart,
                                                installedAtEnd)
                            : installedAtEnd)
         : hasEnd  ? endOffset
         : !zoned  ? installedAtEnd
                   : startOffset;
}

// A timer's tracked seconds shared out across the local days they fall on
// (D11). Tracked time is taken as running from the start without a break: a
// record holds its start and its total, not where its pauses were, so this is
// the reading that needs nothing the record does not have - and it is the one
// that puts 23:40 to 00:05 as twenty minutes yesterday and five today.
template <typename Fn>
inline void forEachLocalDayShare(int64_t localStart, uint32_t duration, Fn&& fn) {
  int64_t cursor = localStart;
  uint32_t left = duration;
  while (left > 0) {
    const int32_t day = localDayOf(cursor);
    const int64_t nextMidnight = static_cast<int64_t>(day + 1) * 86400;
    const int64_t room = nextMidnight - cursor;
    const uint32_t share =
        room < static_cast<int64_t>(left) ? static_cast<uint32_t>(room) : left;
    fn(day, share);
    left -= share;
    cursor = nextMidnight;
  }
}

// The same reading against an instant rather than a day, for the browser's
// "today": the part of [start, start + duration) at or after since.
constexpr uint32_t secondsAtOrAfter(int64_t start, uint32_t duration,
                                    int64_t since) {
  return start >= since ? duration
         : start + static_cast<int64_t>(duration) <= since
             ? 0
             : static_cast<uint32_t>(start + static_cast<int64_t>(duration) - since);
}

// How many bytes of text fit in maxBytes without cutting a UTF-8 sequence. An
// activity name was copied with strlcpy into 25 bytes, so a name whose 24th
// byte fell inside an accented letter was stored, shown and exported with half
// a character on the end (D8).
inline size_t utf8FitLength(const char* text, size_t maxBytes) {
  if (text == nullptr) return 0;
  size_t length = strnlen(text, maxBytes + 1);
  if (length <= maxBytes) return length;
  length = maxBytes;
  // Back off any continuation bytes, then the lead byte they belonged to.
  while (length > 0 &&
         (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) {
    --length;
  }
  return length;
}

inline void utf8Copy(char* dst, const char* src, size_t size) {
  if (dst == nullptr || size == 0) return;
  const size_t length = utf8FitLength(src, size - 1);
  if (length) memcpy(dst, src, length);
  dst[length] = '\0';
}

// How far the last export reached (D12). It used to be the newest record's
// start time, which a record written before the clock was set (start 0) can
// never be behind - so "N added since your last export" never cleared - and
// whose date was offered as the day the export was taken. Now it is a place
// in the store: the segment the active file will be sealed as, and how far
// into it the export read. Appends only ever land after it, and trimming only
// removes segments before it, so the comparison stays true for both.
struct ExportMark {
  bool positional = false;
  uint16_t segment = 0;
  uint32_t offset = 0;
  int64_t takenAt = 0;  // When the export was served; 0 if the clock was unset.
};

inline bool parseExportMark(const char* text, ExportMark& out) {
  out = ExportMark{};
  if (text == nullptr || *text == '\0') return false;
  if (text[0] == 'P') {
    unsigned long segment = 0, offset = 0;
    long long taken = 0;
    if (sscanf(text, "P %lu %lu %lld", &segment, &offset, &taken) != 3) {
      return false;
    }
    if (segment > 65535UL) return false;
    out.positional = true;
    out.segment = static_cast<uint16_t>(segment);
    out.offset = static_cast<uint32_t>(offset);
    out.takenAt = static_cast<int64_t>(taken);
    return true;
  }
  return false;
}

inline void exportMarkText(const ExportMark& mark, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "P %u %lu %lld", static_cast<unsigned>(mark.segment),
           static_cast<unsigned long>(mark.offset),
           static_cast<long long>(mark.takenAt));
}

constexpr bool afterExportMark(const ExportMark& mark, uint16_t segment,
                               uint32_t offset) {
  return segment > mark.segment ||
         (segment == mark.segment && offset >= mark.offset);
}

// Item 21 (D9). The checkpoint is rewritten after every finish so it no longer
// carries the timer just written; if that write failed, the next boot would
// recover the same timer again. A recovered timer is skipped when the newest
// record is that timer: same session, side and start, and at least as long as
// the checkpoint says it was. The length is what separates it from a later
// timer on the same side while the clock was unset, when both starts read 0.
constexpr bool recoveredTimerAlreadyRecorded(
    uint32_t checkpointSession, uint8_t checkpointSide, int64_t checkpointStart,
    uint32_t checkpointSeconds, uint32_t recordSession, uint8_t recordSide,
    int64_t recordStart, uint32_t recordSeconds) {
  return checkpointSession == recordSession && checkpointSide == recordSide &&
         checkpointStart == recordStart && recordSeconds >= checkpointSeconds;
}

// ---------------------------------------------------------------------------
// History record version 5: amendments (B4, decision D1)
// ---------------------------------------------------------------------------
//
// History is append-only and amendable. A timer the owner forgot to stop is
// not corrected by rewriting its line - the store never rewrites a record, and
// a rewrite needs exactly the free space a full store does not have - but by
// appending a second line that says what to make of the first:
//
//   exclude  the timer counts towards nothing from here on
//   restore  the timer counts as it was recorded again, undoing both of these
//   trim     the timer ended earlier than recorded; never later
//   note     a short note on a session; the newest replaces any before it
//
// Each is a line like any other, sealed with the store's checksum, so a torn or
// altered amendment is skipped exactly as a torn record is. The original line
// is never touched: every amendment can be undone, and an export carries the
// record and what was later decided about it as two separate lines.
//
// A target is named by its place in the store, which is fixed for the life of
// the line: segments are numbered upwards and never reused, and a line never
// moves within its file (repair() pads a damaged line rather than closing the
// gap). The segment is written relative to the amendment's own - "segBack"
// segments earlier, 0 being its own file - so the place survives an import,
// which renumbers segments from 1 but keeps their spacing and every offset,
// and an imported amendment is byte for byte the one exported, checksum
// included. The target's own checksum rides along as "target", so a place
// that no longer holds that line - a segment trimmed away, a line lost to
// damage - names nothing rather than naming the wrong timer.
//
// None of the amendment lines carries "start", "end", "duration", "side" or
// "kind". Firmware that predates them reads every figure from those fields, so
// on a downgrade an amendment adds nothing to any total.

static_assert(HISTORY_RECORD_VERSION == 5, "amendments are record version 5");

inline uint32_t historyCrc32Update(uint32_t crc, const char* text, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    crc ^= static_cast<uint8_t>(text[i]);
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0U - (crc & 1U)));
    }
  }
  return crc;
}

// The store's checksum: CRC-32 of the line without its crc field, closing
// brace kept. One implementation, so a line the tests seal is a line the cube
// accepts.
inline uint32_t historyCrc32(const char* text, size_t length) {
  return ~historyCrc32Update(0xFFFFFFFFUL, text, length);
}

// Where the line's ",\"crc\":\"" field starts. The last one: a field of that
// shape inside owner text would be escaped, so only the real one is unquoted,
// and the real one is always last.
inline long historyCrcMarker(const char* line, size_t length) {
  static const char MARKER[] = ",\"crc\":\"";
  const size_t width = sizeof(MARKER) - 1;
  if (line == nullptr || length < width) return -1;
  for (size_t i = length - width + 1; i-- > 0;) {
    if (memcmp(line + i, MARKER, width) == 0) return static_cast<long>(i);
  }
  return -1;
}

inline int8_t hexDigitValue(char c) {
  if (c >= '0' && c <= '9') return static_cast<int8_t>(c - '0');
  if (c >= 'A' && c <= 'F') return static_cast<int8_t>(c - 'A' + 10);
  if (c >= 'a' && c <= 'f') return static_cast<int8_t>(c - 'a' + 10);
  return -1;
}

inline bool parseHex8(const char* text, uint32_t& out) {
  uint32_t value = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    const int8_t digit = text ? hexDigitValue(text[i]) : -1;
    if (digit < 0) return false;
    value = (value << 4) | static_cast<uint32_t>(digit);
  }
  out = value;
  return true;
}

// The checksum a line carries, read rather than recomputed. This is the
// line's identity in an amendment's "target".
inline bool historyLineCrc(const char* line, size_t length, uint32_t& out) {
  const long marker = historyCrcMarker(line, length);
  if (marker < 0) return false;
  const size_t value = static_cast<size_t>(marker) + 8;
  if (value + 8 > length) return false;
  return parseHex8(line + value, out);
}

inline bool historyLineValid(const char* line, size_t length) {
  if (line == nullptr || length < 2 || line[0] != '{' || line[length - 1] != '}') {
    return false;
  }
  uint32_t expected = 0;
  if (!historyLineCrc(line, length, expected)) return false;
  // Exactly ,"crc":"XXXXXXXX"} to the end, as every writer leaves it. The
  // reader this replaced checked the eight digits and the final brace but not
  // the quote between them, so that byte could be anything.
  const long marker = historyCrcMarker(line, length);
  if (static_cast<size_t>(marker) + 18 != length || line[length - 2] != '"') return false;
  uint32_t crc = historyCrc32Update(0xFFFFFFFFUL, line, static_cast<size_t>(marker));
  crc = historyCrc32Update(crc, "}", 1);
  return ~crc == expected;
}

// payload is a whole object with no crc yet. Writes it sealed, the crc field
// before the closing brace. Returns the sealed length; 0 if it did not fit.
inline size_t historySeal(const char* payload, size_t length, char* out, size_t size) {
  if (payload == nullptr || out == nullptr || length < 2 ||
      payload[length - 1] != '}') {
    return 0;
  }
  const size_t sealed = length - 1 + 17 + 1;  // ,"crc":"XXXXXXXX"}
  if (sealed + 1 > size) return 0;
  const uint32_t crc = historyCrc32(payload, length);
  memmove(out, payload, length - 1);
  snprintf(out + length - 1, size - (length - 1), ",\"crc\":\"%08lX\"}",
           static_cast<unsigned long>(crc));
  return sealed;
}

// ---- Reading fields ---------------------------------------------------------
//
// The first `"key":` on the line that is really a key: the store writes
// compact JSON, so a key's opening quote always follows '{' or ','. A quote
// inside owner text is escaped, so `\"start\":` in an activity name cannot pass
// for the field. Amendment lines go further and keep no quote in a note at
// all (encodeHistoryNote).
inline const char* jsonFieldValue(const char* line, const char* key) {
  if (line == nullptr || key == nullptr) return nullptr;
  const size_t keyLength = strlen(key);
  for (const char* p = strchr(line, '"'); p != nullptr; p = strchr(p + 1, '"')) {
    if (p > line && (p[-1] == '{' || p[-1] == ',') &&
        strncmp(p + 1, key, keyLength) == 0 && p[1 + keyLength] == '"' &&
        p[2 + keyLength] == ':') {
      return p + 3 + keyLength;
    }
  }
  return nullptr;
}

inline bool jsonFieldIntFound(const char* line, const char* key, int64_t& out) {
  const char* value = jsonFieldValue(line, key);
  if (value == nullptr) return false;
  const char* end = value;
  while ((*end >= '0' && *end <= '9') || *end == '-') ++end;
  if (end == value) return false;
  char digits[24];
  const size_t length = static_cast<size_t>(end - value);
  if (length >= sizeof(digits)) return false;
  memcpy(digits, value, length);
  digits[length] = '\0';
  out = static_cast<int64_t>(strtoll(digits, nullptr, 10));
  return true;
}

inline int64_t jsonFieldInt(const char* line, const char* key, int64_t fallback = 0) {
  int64_t value = 0;
  return jsonFieldIntFound(line, key, value) ? value : fallback;
}

// A string field's raw text, escapes kept, cut at size - 1. False if absent.
inline bool jsonFieldText(const char* line, const char* key, char* out, size_t size) {
  if (out == nullptr || size == 0) return false;
  out[0] = '\0';
  const char* value = jsonFieldValue(line, key);
  if (value == nullptr || *value != '"') return false;
  ++value;
  size_t written = 0;
  bool escaped = false;
  for (; *value; ++value) {
    if (!escaped && *value == '"') break;
    escaped = !escaped && *value == '\\';
    if (written + 1 < size) out[written++] = *value;
  }
  out[written] = '\0';
  return true;
}

// ---- Record kinds -----------------------------------------------------------

enum class HistoryRecordKind : uint8_t {
  Activity,  // A timer.
  Session,
  Exclude,
  Restore,
  Trim,
  Note,
  // Another version, or a kind from newer firmware: in no figure, and never
  // a guess.
  Unknown,
};

inline HistoryRecordKind historyRecordKind(const char* line) {
  if (jsonFieldInt(line, "v") != HISTORY_RECORD_VERSION) return HistoryRecordKind::Unknown;
  char value[12];
  if (!jsonFieldText(line, "record", value, sizeof(value))) {
    return HistoryRecordKind::Unknown;
  }
  if (strcmp(value, "activity") == 0) return HistoryRecordKind::Activity;
  if (strcmp(value, "session") == 0) return HistoryRecordKind::Session;
  if (strcmp(value, "exclude") == 0) return HistoryRecordKind::Exclude;
  if (strcmp(value, "restore") == 0) return HistoryRecordKind::Restore;
  if (strcmp(value, "trim") == 0) return HistoryRecordKind::Trim;
  if (strcmp(value, "note") == 0) return HistoryRecordKind::Note;
  return HistoryRecordKind::Unknown;
}

constexpr bool historyAmendmentKind(HistoryRecordKind kind) {
  return kind == HistoryRecordKind::Exclude || kind == HistoryRecordKind::Restore ||
         kind == HistoryRecordKind::Trim || kind == HistoryRecordKind::Note;
}

constexpr const char* historyRecordKindName(HistoryRecordKind kind) {
  return kind == HistoryRecordKind::Activity  ? "activity"
         : kind == HistoryRecordKind::Session ? "session"
         : kind == HistoryRecordKind::Exclude ? "exclude"
         : kind == HistoryRecordKind::Restore ? "restore"
         : kind == HistoryRecordKind::Trim    ? "trim"
         : kind == HistoryRecordKind::Note    ? "note"
                                              : "";
}

// ---- Trim -------------------------------------------------------------------
//
// Earlier only. A later end would count time the cube never tracked, so it is
// refused rather than clamped, here and again wherever a trim is read. A timer
// written before the clock was set has no end to move.
constexpr bool trimAllowed(int64_t start, int64_t end, int64_t until) {
  return start > 0 && end > start && until >= start && until < end;
}

// The same rule for both ends at once, as the history page's Edit sends them:
// a timer can be shortened from either side and never lengthened past what
// the cube recorded. from <= until, so a timer can be cut down to nothing, and
// at least one end has to move, or it is not a change.
constexpr bool trimRangeAllowed(int64_t start, int64_t end, int64_t from, int64_t until) {
  return start > 0 && end > start && from >= start && until <= end && from <= until &&
         (from > start || until < end);
}

// The record holds a total and its two ends, not where its pauses fell, so
// the seconds after the new end are taken to have all been tracked: the
// smaller reading, and the one that can never count a paused minute as work.
// For the timer left running by mistake - the case trim is for - it is exact.
constexpr uint32_t trimmedSeconds(int64_t end, uint32_t duration, int64_t until) {
  return end - until >= static_cast<int64_t>(duration)
             ? 0
             : static_cast<uint32_t>(duration - static_cast<uint32_t>(end - until));
}

// And from both ends: the seconds cut from the start are taken as tracked too,
// for the same reason - the smaller reading, never a paused minute as work.
constexpr uint32_t rangeTrimmedSeconds(int64_t start, int64_t end, uint32_t duration,
                                       int64_t from, int64_t until) {
  return (from - start) + (end - until) >= static_cast<int64_t>(duration)
             ? 0
             : static_cast<uint32_t>(duration -
                                     static_cast<uint32_t>((from - start) + (end - until)));
}

// ---- Amending from a page (B11) ---------------------------------------------
//
// The history page names a record by one form field, "segment.offset.crc" -
// the place an amendment is written against, and the checksum of the line the
// owner was looking at. One token rather than three fields because every timer
// row carries it, and the page holds up to twenty cards of twenty rows.
//
// The token arrives from a form, so it is read as hostile: decimal digits and
// eight hex digits exactly, nothing before or after, segment 0 (no segment)
// refused. A token that parses still names nothing until the store has found
// that checksum at that place.

inline size_t historyPlaceToken(uint16_t segment, uint32_t offset, uint32_t crc,
                                char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  const int written = snprintf(out, size, "%u.%lu.%08lx", static_cast<unsigned>(segment),
                               static_cast<unsigned long>(offset),
                               static_cast<unsigned long>(crc));
  if (written <= 0 || static_cast<size_t>(written) >= size) {
    out[0] = '\0';
    return 0;
  }
  return static_cast<size_t>(written);
}

inline bool parseHistoryPlaceToken(const char* text, uint16_t& segment, uint32_t& offset,
                                   uint32_t& crc) {
  if (text == nullptr) return false;
  auto decimal = [&](const char*& p, uint64_t limit, uint64_t& value) {
    value = 0;
    const char* first = p;
    while (*p >= '0' && *p <= '9') {
      value = value * 10u + static_cast<uint64_t>(*p - '0');
      if (value > limit || p - first >= 10) return false;
      ++p;
    }
    return p != first;
  };
  const char* p = text;
  uint64_t seg = 0, off = 0;
  if (!decimal(p, UINT16_MAX, seg) || seg == 0 || *p++ != '.') return false;
  if (!decimal(p, UINT32_MAX, off) || *p++ != '.') return false;
  uint32_t value = 0;
  if (!parseHex8(p, value) || p[8] != '\0') return false;
  segment = static_cast<uint16_t>(seg);
  offset = static_cast<uint32_t>(off);
  crc = value;
  return true;
}

// An <input type=time> value: "HH:MM", or "HH:MM:SS" from a browser that
// shows seconds. Whatever the page displays, the value is always 24-hour.
inline bool parseClockInput(const char* text, uint8_t& hour, uint8_t& minute) {
  if (text == nullptr) return false;
  auto two = [](const char* p, uint8_t limit, uint8_t& out) {
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return false;
    out = static_cast<uint8_t>((p[0] - '0') * 10 + (p[1] - '0'));
    return out <= limit;
  };
  uint8_t h = 0, m = 0, s = 0;
  if (!two(text, 23, h) || text[2] != ':' || !two(text + 3, 59, m)) return false;
  if (text[5] == ':') {
    if (!two(text + 6, 59, s) || text[8] != '\0') return false;
  } else if (text[5] != '\0') {
    return false;
  }
  hour = h;
  minute = m;
  return true;
}

// The new end an owner means by a clock time: the first moment at that time
// of day on or after the timer started, on the wall clock the timer was
// written under (localStart is its start read that way, as localStartOf gives
// it). A timer left running past midnight is trimmed to the next morning's
// time if that is what follows its start. False for any time that is not
// strictly inside the timer - trim only ever moves an end earlier.
inline bool trimUntilFromClock(int64_t start, int64_t end, int64_t localStart,
                               uint8_t hour, uint8_t minute, int64_t& until) {
  if (start <= 0 || end <= start || hour > 23 || minute > 59) return false;
  const int64_t offset = localStart - start;
  int64_t day = localStart - (((localStart % 86400) + 86400) % 86400);
  int64_t local = day + static_cast<int64_t>(hour) * 3600 + static_cast<int64_t>(minute) * 60;
  if (local < localStart) local += 86400;
  const int64_t candidate = local - offset;
  if (!trimAllowed(start, end, candidate)) return false;
  until = candidate;
  return true;
}

// Edit's two clock times turned into a new start and end. Each field that
// still reads the minute the cube recorded means "leave this end alone" - the
// form shows a time to the minute, and a start of 15:57:23 sent back as 15:57
// is not a request to move it 23 seconds earlier, which would be refused as
// lengthening the timer. A time that does move is placed as Trim end places
// one: the first moment at that time of day on or after the timer started, on
// the wall clock it was written under. hour > 23 is a field that was not sent.
enum class TrimClock : uint8_t { Changed, Unchanged, OutOfRange };

inline TrimClock trimRangeFromClock(int64_t start, int64_t end, int64_t localStart,
                                    uint8_t fromHour, uint8_t fromMinute,
                                    uint8_t untilHour, uint8_t untilMinute,
                                    int64_t& from, int64_t& until) {
  if (start <= 0 || end <= start || fromMinute > 59 || untilMinute > 59) {
    return TrimClock::OutOfRange;
  }
  const int64_t offset = localStart - start;
  const int64_t day = localStart - (((localStart % 86400) + 86400) % 86400);
  auto minuteOf = [](int64_t local) {
    return static_cast<int32_t>((((local % 86400) + 86400) % 86400) / 60);
  };
  auto place = [&](uint8_t hour, uint8_t minute, int64_t recorded) {
    if (hour > 23) return recorded;
    if (minuteOf(recorded + offset) == hour * 60 + minute) return recorded;
    int64_t local = day + static_cast<int64_t>(hour) * 3600 + static_cast<int64_t>(minute) * 60;
    if (local < localStart) local += 86400;
    return local - offset;
  };
  from = place(fromHour, fromMinute, start);
  until = place(untilHour, untilMinute, end);
  if (from == start && until == end) return TrimClock::Unchanged;
  return trimRangeAllowed(start, end, from, until) ? TrimClock::Changed
                                                   : TrimClock::OutOfRange;
}

// ---- Notes ------------------------------------------------------------------

constexpr size_t HISTORY_NOTE_MAX_CHARS = 140;

constexpr size_t HISTORY_NOTE_MAX_BYTES = HISTORY_NOTE_MAX_CHARS * 4;

// Every character escaped to six bytes, the worst an encoded note can be.
constexpr size_t HISTORY_NOTE_MAX_ENCODED = HISTORY_NOTE_MAX_CHARS * 6;

// The buffer an amendment is prepared in, terminator included: the note at its
// worst plus every other field an amendment carries.
constexpr size_t HISTORY_AMENDMENT_PAYLOAD_MAX = HISTORY_NOTE_MAX_ENCODED + 200;

// ---- Segment size -------------------------------------------------------------
//
// The longest line an append can write. The amendment payload is the longest
// thing the cube writes, and an imported record is bounded below it (1 KB in
// Connectivity::importFeed). To that the store adds ,"crc":"XXXXXXXX" (17
// bytes), its own line ending, and the line ending that closes a torn line
// before it (two each).
constexpr uint32_t HISTORY_LINE_MAX_BYTES =
    static_cast<uint32_t>(HISTORY_AMENDMENT_PAYLOAD_MAX) - 1u + 17u + 4u;

// LittleFS on this core erases and allocates in the flash's 4 KB sectors.
constexpr uint32_t LITTLEFS_BLOCK_BYTES = 4096;

// How many bytes of file data `blocks` blocks can hold. LittleFS keeps a file
// as a CTZ skip-list: block n of the file, counting from 0, opens with
// ctz(n) + 1 four-byte pointers back to earlier blocks, and block 0 with none.
// So twelve blocks hold not 49152 bytes but 49076, and a file that is exactly
// 48 KB already needs a thirteenth.
constexpr uint32_t littlefsFileCapacity(uint32_t blocks, uint32_t blockBytes) {
  uint32_t data = 0;
  for (uint32_t n = 0; n < blocks; ++n) {
    uint32_t pointers = 0;
    if (n > 0) {
      uint32_t m = n;
      while ((m & 1u) == 0) {
        ++pointers;
        m >>= 1;
      }
      ++pointers;
    }
    data += blockBytes - pointers * 4u;
  }
  return data;
}

// A segment is sealed once the active file reaches HISTORY_SEGMENT_BYTES, which
// it can pass by at most one line. Up to 1.1.0 the threshold was 48 KB
// exactly, which meant every sealed segment ran a few hundred bytes into a
// thirteenth block: 4 KB of flash out of every 52 was spent holding the line
// that crossed the threshold. Leaving one longest line's room below twelve
// blocks seals every segment inside them, so the same partition keeps about a
// tenth more history.
constexpr uint32_t HISTORY_SEGMENT_BLOCKS = 12;

constexpr uint32_t HISTORY_SEGMENT_BYTES =
    littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS, LITTLEFS_BLOCK_BYTES) -
    HISTORY_LINE_MAX_BYTES + 1u;

static_assert(littlefsFileCapacity(1, 4096) == 4096 &&
                  littlefsFileCapacity(2, 4096) == 4096 + 4092 &&
                  littlefsFileCapacity(4, 4096) == 4096 * 4 - 4 * (1 + 2 + 1) &&
                  littlefsFileCapacity(12, 4096) == 49076,
              "LittleFS CTZ capacity: block n carries ctz(n) + 1 pointers");

// The line that crosses the threshold starts at most one byte below it.
static_assert(HISTORY_SEGMENT_BYTES - 1u + HISTORY_LINE_MAX_BYTES <=
                  littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS, LITTLEFS_BLOCK_BYTES),
              "a sealed segment must fit its blocks with the longest line included");

// Marked imports accept offsets up to twice the segment size. Exports from
// firmware that sealed at 48 KB carry offsets up to 48 KB plus one line, and
// must still be followed.
static_assert(2u * HISTORY_SEGMENT_BYTES > 48u * 1024u + HISTORY_LINE_MAX_BYTES,
              "older exports' segment offsets must stay inside the import's bound");

// The length of the well-formed UTF-8 sequence at p, or 0. Overlong forms,
// surrogates and anything past U+10FFFF are not well formed.
inline uint8_t utf8SequenceLength(const char* p, size_t left) {
  if (p == nullptr || left == 0) return 0;
  const uint8_t lead = static_cast<uint8_t>(p[0]);
  auto cont = [&](size_t i) {
    return i < left && (static_cast<uint8_t>(p[i]) & 0xC0) == 0x80;
  };
  if (lead < 0x80) return 1;
  if (lead >= 0xC2 && lead <= 0xDF) return cont(1) ? 2 : 0;
  if (lead >= 0xE0 && lead <= 0xEF) {
    if (!cont(1) || !cont(2)) return 0;
    const uint8_t second = static_cast<uint8_t>(p[1]);
    if (lead == 0xE0 && second < 0xA0) return 0;
    if (lead == 0xED && second > 0x9F) return 0;
    return 3;
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    if (!cont(1) || !cont(2) || !cont(3)) return 0;
    const uint8_t second = static_cast<uint8_t>(p[1]);
    if (lead == 0xF0 && second < 0x90) return 0;
    if (lead == 0xF4 && second > 0x8F) return 0;
    return 4;
  }
  return 0;
}

// Owner text made fit to keep: one line (any run of control characters and
// spaces becomes one space), no ill-formed bytes, no leading or trailing
// space, and at most HISTORY_NOTE_MAX_CHARS characters, cut between
// characters. Run on the way in and again on the way out, so a note that
// arrived in an import is held to the same rule as one typed on this cube.
inline size_t boundHistoryNote(const char* in, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  if (in == nullptr) {
    out[0] = '\0';
    return 0;
  }
  const size_t inLength = strlen(in);
  size_t written = 0, chars = 0;
  bool space = false;
  for (size_t i = 0; i < inLength && chars < HISTORY_NOTE_MAX_CHARS;) {
    const uint8_t c = static_cast<uint8_t>(in[i]);
    if (c < 0x20 || c == 0x7F || c == ' ') {
      space = written > 0;
      ++i;
      continue;
    }
    const uint8_t length = utf8SequenceLength(in + i, inLength - i);
    if (length == 0) {
      ++i;
      continue;
    }
    const size_t need = length + (space ? 1u : 0u);
    if (written + need + 1 > size) break;
    if (space) {
      if (chars + 1 >= HISTORY_NOTE_MAX_CHARS) break;
      out[written++] = ' ';
      ++chars;
      space = false;
    }
    memmove(out + written, in + i, length);  // In place is allowed: out never passes in.
    written += length;
    ++chars;
    i += length;
  }
  out[written] = '\0';
  return written;
}

// Into the line. A quote or a backslash would let a note forge a field the
// readers trust, so neither is ever written as itself; the markup characters
// go the same way so the stored text is inert wherever it lands. Every page
// and file still escapes the note for itself.
inline size_t encodeHistoryNote(const char* text, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  out[0] = '\0';
  size_t written = 0;
  for (const char* p = text ? text : ""; *p; ++p) {
    const char c = *p;
    const bool escape = c == '"' || c == '\\' || c == '<' || c == '>' ||
                        c == '&' || c == '\'';
    const size_t need = escape ? 6 : 1;
    if (written + need + 1 > size) return 0;
    if (escape) {
      snprintf(out + written, size - written, "\\u%04x", static_cast<unsigned>(c));
    } else {
      out[written] = c;
    }
    written += need;
  }
  out[written] = '\0';
  return written;
}

// Out of the line: the field's raw text, from its first byte to its closing
// quote, back to the owner's words and then bounded again. Only ASCII escapes
// are honoured; anything else came from somewhere other than this firmware and
// is dropped rather than guessed at. Decoded straight into out, which is then
// bounded in place - the text only ever gets shorter - so a page reading a
// note holds no second copy of it on the loop task's stack.
inline size_t decodeHistoryNote(const char* raw, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  size_t written = 0;
  for (const char* p = raw ? raw : ""; *p && *p != '"' && written + 1 < size; ++p) {
    if (*p != '\\') {
      out[written++] = *p;
      continue;
    }
    ++p;
    if (*p == '\0') break;
    if (*p == 'u') {
      uint32_t code = 0;
      bool ok = true;
      for (uint8_t i = 1; i <= 4; ++i) {
        const int8_t digit = hexDigitValue(p[i]);
        if (digit < 0) {
          ok = false;
          break;
        }
        code = (code << 4) | static_cast<uint32_t>(digit);
      }
      if (!ok) break;
      p += 4;
      if (code >= 0x20 && code < 0x7F) out[written++] = static_cast<char>(code);
      else if (code < 0x20) out[written++] = ' ';
    } else if (*p == 'n' || *p == 'r' || *p == 't') {
      out[written++] = ' ';
    } else {
      out[written++] = *p;
    }
  }
  out[written] = '\0';
  return boundHistoryNote(out, out, size);
}

// Whether a note has anything left once bounded: an empty one clears.
inline bool historyNoteHasText(const char* note) {
  if (note == nullptr) return false;
  const size_t length = strlen(note);
  for (size_t i = 0; i < length;) {
    const uint8_t c = static_cast<uint8_t>(note[i]);
    if (c <= ' ' || c == 0x7F) {
      ++i;
      continue;
    }
    if (utf8SequenceLength(note + i, length - i)) return true;
    ++i;
  }
  return false;
}

// ---- Amendment lines ----------------------------------------------------------

struct HistoryAmendment {
  HistoryRecordKind kind = HistoryRecordKind::Unknown;
  uint16_t segBack = 0;   // Segments before the amendment's own; 0 is its own.
  uint32_t offset = 0;    // The target line's byte offset in its segment.
  uint32_t target = 0;    // The target line's checksum.
  int64_t until = 0;      // Trim: the new end (the recorded one if only the start moved).
  int64_t from = 0;       // Trim: the new start, or 0 to keep the recorded one.
  uint32_t sessionId = 0; // Note: the session it is written on.
  bool hasText = false;   // Note: false clears the session's note.
};

// The line before it is sealed. The note is the owner's plain text, bounded
// here whatever the caller did. Returns the payload length; 0 if refused.
inline size_t formatHistoryAmendment(const HistoryAmendment& a, const char* note,
                                     char* out, size_t size) {
  if (out == nullptr || size == 0 || !historyAmendmentKind(a.kind)) return 0;
  out[0] = '\0';
  int length = snprintf(out, size,
                        "{\"v\":%u,\"record\":\"%s\",\"segBack\":%u,\"offset\":%lu,"
                        "\"target\":\"%08lX\"",
                        static_cast<unsigned>(HISTORY_RECORD_VERSION),
                        historyRecordKindName(a.kind), static_cast<unsigned>(a.segBack),
                        static_cast<unsigned long>(a.offset),
                        static_cast<unsigned long>(a.target));
  if (length < 0 || static_cast<size_t>(length) >= size) return 0;
  size_t used = static_cast<size_t>(length);
  if (a.kind == HistoryRecordKind::Trim) {
    if (a.until <= 0 || a.until > static_cast<int64_t>(UINT32_MAX)) return 0;
    length = snprintf(out + used, size - used, ",\"until\":%lld",
                      static_cast<long long>(a.until));
    if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
    used += static_cast<size_t>(length);
    // Written only when the start moved, so a trim of the end alone carries
    // no "from".
    if (a.from != 0) {
      if (a.from < 0 || a.from > static_cast<int64_t>(UINT32_MAX)) return 0;
      length = snprintf(out + used, size - used, ",\"from\":%lld",
                        static_cast<long long>(a.from));
      if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
      used += static_cast<size_t>(length);
    }
  } else if (a.kind == HistoryRecordKind::Note) {
    if (a.sessionId == 0) return 0;
    length = snprintf(out + used, size - used, ",\"sessionId\":%lu,\"text\":\"",
                      static_cast<unsigned long>(a.sessionId));
    if (length < 0 || used + static_cast<size_t>(length) >= size) return 0;
    used += static_cast<size_t>(length);
    char bounded[HISTORY_NOTE_MAX_BYTES + 1];
    if (boundHistoryNote(note, bounded, sizeof(bounded)) > 0) {
      const size_t encoded = encodeHistoryNote(bounded, out + used, size - used);
      if (encoded == 0) return 0;
      used += encoded;
    }
    if (used + 2 > size) return 0;
    out[used++] = '"';
  }
  if (used + 2 > size) return 0;
  out[used++] = '}';
  out[used] = '\0';
  return used;
}

// Every field checked, not just found: a line with a valid checksum can still
// have been written by hand.
inline bool parseHistoryAmendment(const char* line, HistoryAmendment& out) {
  out = HistoryAmendment{};
  const HistoryRecordKind kind = historyRecordKind(line);
  if (!historyAmendmentKind(kind)) return false;
  int64_t segBack = 0, offset = 0;
  if (!jsonFieldIntFound(line, "segBack", segBack) || segBack < 0 || segBack > 65535) {
    return false;
  }
  if (!jsonFieldIntFound(line, "offset", offset) || offset < 0 || offset > 0x7FFFFFFFLL) {
    return false;
  }
  char target[12];
  if (!jsonFieldText(line, "target", target, sizeof(target)) || strlen(target) != 8 ||
      !parseHex8(target, out.target)) {
    return false;
  }
  out.kind = kind;
  out.segBack = static_cast<uint16_t>(segBack);
  out.offset = static_cast<uint32_t>(offset);
  if (kind == HistoryRecordKind::Trim) {
    if (!jsonFieldIntFound(line, "until", out.until) || out.until <= 0 ||
        out.until > static_cast<int64_t>(UINT32_MAX)) {
      return false;
    }
    if (jsonFieldIntFound(line, "from", out.from) &&
        (out.from <= 0 || out.from > static_cast<int64_t>(UINT32_MAX))) {
      return false;
    }
  } else if (kind == HistoryRecordKind::Note) {
    int64_t session = 0;
    if (!jsonFieldIntFound(line, "sessionId", session) || session <= 0 ||
        session > static_cast<int64_t>(UINT32_MAX)) {
      return false;
    }
    out.sessionId = static_cast<uint32_t>(session);
    char first[2];
    if (!jsonFieldText(line, "text", first, sizeof(first))) return false;
    out.hasText = first[0] != '\0';
  }
  return true;
}

// A note line's text, back to the owner's words.
inline size_t historyNoteText(const char* line, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  out[0] = '\0';
  if (historyRecordKind(line) != HistoryRecordKind::Note) return 0;
  const char* value = jsonFieldValue(line, "text");
  if (value == nullptr || *value != '"') return 0;
  return decodeHistoryNote(value + 1, out, size);
}

// Whether the line at the place an amendment names is the one it was written
// about: the same checksum, the right kind of record, and for a trim an end
// that really is earlier. Asked when an amendment is written and when one is
// imported; a fold asks the checksum again as it passes, which is all a place
// that has not moved needs.
inline bool amendmentTargetMatches(const HistoryAmendment& a, const char* line,
                                   size_t length) {
  if (!historyLineValid(line, length)) return false;
  uint32_t crc = 0;
  if (!historyLineCrc(line, length, crc) || crc != a.target) return false;
  const HistoryRecordKind kind = historyRecordKind(line);
  switch (a.kind) {
    case HistoryRecordKind::Exclude:
    case HistoryRecordKind::Restore:
      return kind == HistoryRecordKind::Activity;
    case HistoryRecordKind::Trim:
      return kind == HistoryRecordKind::Activity &&
             trimRangeAllowed(jsonFieldInt(line, "start"), jsonFieldInt(line, "end"),
                              a.from ? a.from : jsonFieldInt(line, "start"), a.until);
    case HistoryRecordKind::Note:
      return kind == HistoryRecordKind::Session &&
             jsonFieldInt(line, "sessionId") == static_cast<int64_t>(a.sessionId);
    default:
      return false;
  }
}

// ---- What the amendments add up to --------------------------------------------
//
// Held in RAM rather than worked out per figure: the amendment comes after its
// target, so a fold reading forwards has to know about it before it reaches
// the target. Built in one pass and kept, so a figure still costs one read of
// the store. Sized by what the owner has amended - nothing at all for a store
// with no amendments - and grown on the heap, because a sum that quietly
// ignored the amendment that would not fit is the one failure here that
// nobody would see.

constexpr uint8_t AMEND_EXCLUDED = 0x01;

constexpr uint8_t AMEND_TRIMMED = 0x02;

struct AmendmentEffect {
  uint32_t offset = 0;
  uint32_t target = 0;
  uint32_t until = 0;
  uint32_t from = 0;  // 0: the recorded start stands.
  uint16_t segment = 0;
  uint8_t flags = 0;
};

template <typename T>
class HeapRun {
 public:
  HeapRun() = default;
  HeapRun(const HeapRun&) = delete;
  HeapRun& operator=(const HeapRun&) = delete;
  ~HeapRun() { free(items_); }

  uint16_t count() const { return count_; }
  T& operator[](uint16_t i) { return items_[i]; }
  const T& operator[](uint16_t i) const { return items_[i]; }

  // Releases the memory too: an owner who restores everything gets it back.
  void release() {
    free(items_);
    items_ = nullptr;
    count_ = capacity_ = 0;
  }

  bool insertAt(uint16_t at, const T& value, uint16_t limit) {
    if (count_ >= capacity_) {
      if (capacity_ >= limit) return false;
      uint32_t grown = capacity_ ? capacity_ * 2u : 8u;
      if (grown > limit) grown = limit;
      T* next = static_cast<T*>(realloc(items_, grown * sizeof(T)));
      if (next == nullptr) return false;
      items_ = next;
      capacity_ = static_cast<uint16_t>(grown);
    }
    memmove(items_ + at + 1, items_ + at, (count_ - at) * sizeof(T));
    items_[at] = value;
    ++count_;
    return true;
  }

  void eraseAt(uint16_t at) {
    memmove(items_ + at, items_ + at + 1, (count_ - at - 1) * sizeof(T));
    --count_;
    if (count_ == 0) release();
  }

 private:
  T* items_ = nullptr;
  uint16_t count_ = 0;
  uint16_t capacity_ = 0;
};

// The amended timers, sorted by place. Keyed on the checksum as well as the
// place, so a line that is not the one an amendment named is never folded by
// it.
class AmendmentEffects {
 public:
  // Far past anything an owner would correct by hand - one a day for a decade
  // - and 80 KB at the most.
  static constexpr uint16_t LIMIT = 4096;

  uint16_t count() const { return items_.count(); }
  const AmendmentEffect& at(uint16_t i) const { return items_[i]; }
  bool incomplete() const { return incomplete_; }
  void clear() {
    items_.release();
    incomplete_ = false;
  }

  const AmendmentEffect* find(uint16_t segment, uint32_t offset, uint32_t target) const {
    const uint16_t i = lowerBound(segment, offset, target);
    if (i < items_.count() && same(items_[i], segment, offset, target)) return &items_[i];
    return nullptr;
  }

  // In store order, so the newest amendment of a timer is the one that holds.
  void apply(HistoryRecordKind kind, uint16_t segment, uint32_t offset, uint32_t target,
             int64_t until, int64_t from = 0) {
    const uint16_t i = lowerBound(segment, offset, target);
    const bool found = i < items_.count() && same(items_[i], segment, offset, target);
    if (kind == HistoryRecordKind::Restore) {
      if (found) items_.eraseAt(i);
      return;
    }
    AmendmentEffect effect;
    if (found) effect = items_[i];
    effect.segment = segment;
    effect.offset = offset;
    effect.target = target;
    if (kind == HistoryRecordKind::Exclude) {
      effect.flags |= AMEND_EXCLUDED;
    } else if (kind == HistoryRecordKind::Trim) {
      effect.flags |= AMEND_TRIMMED;
      // Each trim states the whole range it keeps, so a later one that moves
      // only the end puts the start back as recorded.
      effect.until = static_cast<uint32_t>(until);
      effect.from = static_cast<uint32_t>(from);
    } else {
      return;
    }
    if (found) {
      items_[i] = effect;
    } else if (!items_.insertAt(i, effect, LIMIT)) {
      incomplete_ = true;
    }
  }

  // Targets in segments that are gone. Their amendments stay on disk until
  // their own segment goes, naming nothing.
  void dropBefore(uint16_t oldest) {
    while (items_.count() && items_[0].segment < oldest) items_.eraseAt(0);
  }

 private:
  static bool less(const AmendmentEffect& e, uint16_t segment, uint32_t offset,
                   uint32_t target) {
    if (e.segment != segment) return e.segment < segment;
    if (e.offset != offset) return e.offset < offset;
    return e.target < target;
  }
  static bool same(const AmendmentEffect& e, uint16_t segment, uint32_t offset,
                   uint32_t target) {
    return e.segment == segment && e.offset == offset && e.target == target;
  }
  uint16_t lowerBound(uint16_t segment, uint32_t offset, uint32_t target) const {
    uint16_t low = 0, high = items_.count();
    while (low < high) {
      const uint16_t mid = static_cast<uint16_t>((low + high) / 2);
      if (less(items_[mid], segment, offset, target)) low = static_cast<uint16_t>(mid + 1);
      else high = mid;
    }
    return low;
  }

  HeapRun<AmendmentEffect> items_;
  bool incomplete_ = false;
};

// Where each session's newest note line sits. The text stays on flash and is
// read by place when a file asks for it, so a thousand notes cost twelve
// bytes each here rather than their words.
struct SessionNoteRef {
  uint32_t sessionId = 0;
  uint32_t offset = 0;         // The note line's own place.
  uint16_t segment = 0;
  uint16_t targetSegment = 0;  // Where the session record it names sits.
};

class SessionNotes {
 public:
  static constexpr uint16_t LIMIT = 8192;

  uint16_t count() const { return items_.count(); }
  bool incomplete() const { return incomplete_; }
  void clear() {
    items_.release();
    incomplete_ = false;
  }

  const SessionNoteRef* find(uint32_t sessionId) const {
    const uint16_t i = lowerBound(sessionId);
    if (i < items_.count() && items_[i].sessionId == sessionId) return &items_[i];
    return nullptr;
  }

  void set(const SessionNoteRef& note, bool hasText) {
    const uint16_t i = lowerBound(note.sessionId);
    const bool found = i < items_.count() && items_[i].sessionId == note.sessionId;
    if (!hasText) {
      if (found) items_.eraseAt(i);
      return;
    }
    if (found) items_[i] = note;
    else if (!items_.insertAt(i, note, LIMIT)) incomplete_ = true;
  }

  void dropBefore(uint16_t oldest) {
    for (uint16_t i = 0; i < items_.count();) {
      if (items_[i].segment < oldest || items_[i].targetSegment < oldest) items_.eraseAt(i);
      else ++i;
    }
  }

 private:
  uint16_t lowerBound(uint32_t sessionId) const {
    uint16_t low = 0, high = items_.count();
    while (low < high) {
      const uint16_t mid = static_cast<uint16_t>((low + high) / 2);
      if (items_[mid].sessionId < sessionId) low = static_cast<uint16_t>(mid + 1);
      else high = mid;
    }
    return low;
  }

  HeapRun<SessionNoteRef> items_;
  bool incomplete_ = false;
};

struct AmendmentIndex {
  AmendmentEffects effects;
  SessionNotes notes;
  // Amendments naming a place before the oldest segment the store still has.
  uint32_t orphaned = 0;
  void clear() {
    effects.clear();
    notes.clear();
    orphaned = 0;
  }
  void dropBefore(uint16_t oldest) {
    effects.dropBefore(oldest);
    notes.dropBefore(oldest);
  }
  bool incomplete() const { return effects.incomplete() || notes.incomplete(); }
};

// One line into the index. segment and offset are the amendment line's own
// place; oldest is the lowest segment the store still holds. Returns true if
// the line was an amendment that names a place the store still has.
inline bool applyAmendmentLine(AmendmentIndex& index, const char* line, uint16_t segment,
                               uint32_t offset, uint16_t oldest) {
  HistoryAmendment a;
  if (!parseHistoryAmendment(line, a)) return false;
  if (a.segBack > segment) {
    ++index.orphaned;
    return false;
  }
  const uint16_t targetSegment = static_cast<uint16_t>(segment - a.segBack);
  // A target comes before the amendment written about it, always.
  if (a.segBack == 0 && a.offset >= offset) return false;
  if (targetSegment < oldest) {
    ++index.orphaned;
    return false;
  }
  if (a.kind == HistoryRecordKind::Note) {
    SessionNoteRef note;
    note.sessionId = a.sessionId;
    note.segment = segment;
    note.offset = offset;
    note.targetSegment = targetSegment;
    index.notes.set(note, a.hasText);
  } else {
    index.effects.apply(a.kind, targetSegment, a.offset, a.target, a.until, a.from);
  }
  return true;
}

// walk(visit) hands visit(line, text, length, segment, offset) every valid
// line, oldest first; line is whatever the caller reads lines as, passed
// through untouched.
template <typename Walk>
inline void buildAmendmentIndex(Walk&& walk, AmendmentIndex& index) {
  index.clear();
  bool first = true;
  uint16_t oldest = 0;
  walk([&](const auto&, const char* text, size_t, uint16_t segment, uint32_t offset) {
    if (first) {
      oldest = segment;
      first = false;
    }
    applyAmendmentLine(index, text, segment, offset, oldest);
    return true;
  });
}

// A timer or a session as every figure should see it.
struct FoldedRecord {
  HistoryRecordKind kind = HistoryRecordKind::Activity;
  uint16_t segment = 0;
  uint32_t offset = 0;
  int64_t start = 0;        // Amended: a trimmed start is the start it keeps.
  int64_t end = 0;          // Amended.
  uint32_t duration = 0;    // Amended: tracked seconds for a timer, wall for a session.
  bool trimmed = false;
};

inline uint32_t recordSeconds(int64_t value) {
  return value <= 0 ? 0u
         : value > static_cast<int64_t>(UINT32_MAX) ? UINT32_MAX
                                                    : static_cast<uint32_t>(value);
}

// The record a figure folds, or false for one that is in no figure: an
// excluded timer, an amendment, a kind this firmware does not know.
inline bool foldHistoryLine(const char* text, size_t length, uint16_t segment,
                            uint32_t offset, const AmendmentIndex& index,
                            FoldedRecord& out) {
  out = FoldedRecord{};
  out.kind = historyRecordKind(text);
  if (out.kind != HistoryRecordKind::Activity && out.kind != HistoryRecordKind::Session) {
    return false;
  }
  out.segment = segment;
  out.offset = offset;
  out.start = jsonFieldInt(text, "start");
  out.end = jsonFieldInt(text, "end");
  out.duration = recordSeconds(jsonFieldInt(text, "duration"));
  if (out.kind != HistoryRecordKind::Activity || index.effects.count() == 0) return true;
  uint32_t crc = 0;
  if (!historyLineCrc(text, length, crc)) return true;
  const AmendmentEffect* effect = index.effects.find(segment, offset, crc);
  if (effect == nullptr) return true;
  if (effect->flags & AMEND_EXCLUDED) return false;
  if (effect->flags & AMEND_TRIMMED) {
    const int64_t from = effect->from ? static_cast<int64_t>(effect->from) : out.start;
    if (trimRangeAllowed(out.start, out.end, from, effect->until)) {
      out.duration = rangeTrimmedSeconds(out.start, out.end, out.duration, from, effect->until);
      out.start = from;
      out.end = effect->until;
      out.trimmed = true;
    }
  }
  return true;
}

// Every record a figure should see, oldest first, with fn(line, folded). The
// walk is the same as buildAmendmentIndex's.
template <typename Walk, typename Fn>
inline void forEachFoldedRecord(Walk&& walk, const AmendmentIndex& index, Fn&& fn) {
  walk([&](const auto& line, const char* text, size_t length, uint16_t segment,
           uint32_t offset) -> bool {
    FoldedRecord record;
    if (!foldHistoryLine(text, length, segment, offset, index, record)) return true;
    return fn(line, record);
  });
}

// ---- Export and import keep every place -------------------------------------
//
// The JSON export is the store's own lines in order. Between them it says
// where the next line sat - {"seg":S,"offset":O} - wherever that cannot be
// worked out from the line before: the first line, the first of each segment,
// and after a gap where a damaged line was skipped. A marker has no checksum
// and is not a record.
//
// The importer follows the markers: a new source segment starts a new import
// segment the same distance on, and a gap is filled with a blank line of the
// same length. Every line lands at the offset it had, so every amendment's
// place still names its target with nothing rewritten.

struct ExportCursor {
  bool started = false;
  uint16_t segment = 0;
  uint32_t next = 0;
  bool needsMarker(uint16_t lineSegment, uint32_t lineOffset) const {
    return !started || lineSegment != segment || lineOffset != next;
  }
  // Lines are written with println, so each takes two bytes past its text.
  void passed(uint16_t lineSegment, uint32_t lineOffset, size_t length) {
    started = true;
    segment = lineSegment;
    next = lineOffset + static_cast<uint32_t>(length) + 2u;
  }
};

inline size_t historyMarkerText(uint16_t segment, uint32_t offset, char* out, size_t size) {
  if (out == nullptr || size == 0) return 0;
  const int length = snprintf(out, size, "{\"seg\":%u,\"offset\":%lu}",
                              static_cast<unsigned>(segment),
                              static_cast<unsigned long>(offset));
  return length < 0 || static_cast<size_t>(length) >= size ? 0
                                                            : static_cast<size_t>(length);
}

// Exactly the shape historyMarkerText writes, and nothing else.
inline bool parseHistoryMarker(const char* object, size_t length, uint16_t& segment,
                               uint32_t& offset) {
  if (object == nullptr || length < 20 || length > 40) return false;
  unsigned long s = 0, o = 0;
  int used = 0;
  char copy[41];
  memcpy(copy, object, length);
  copy[length] = '\0';
  if (sscanf(copy, "{\"seg\":%lu,\"offset\":%lu}%n", &s, &o, &used) != 2 ||
      static_cast<size_t>(used) != length || s == 0 || s > 65535UL ||
      o > 0x7FFFFFFFUL) {
    return false;
  }
  char check[41];
  if (historyMarkerText(static_cast<uint16_t>(s), static_cast<uint32_t>(o), check,
                        sizeof(check)) != length ||
      memcmp(check, copy, length) != 0) {
    return false;
  }
  segment = static_cast<uint16_t>(s);
  offset = static_cast<uint32_t>(o);
  return true;
}

// Where the importer writes. A step is carried out in order: seal the open
// segment and open sealTo (if not 0), then write pad bytes of filler.
struct ImportPlacement {
  struct Step {
    uint16_t sealTo = 0;
    uint32_t pad = 0;
    bool full = false;
  };

  uint16_t index = 1;        // The import segment open now.
  uint32_t bytes = 0;        // Bytes already in it.
  bool positioned = false;   // The file has said where its lines sat.
  uint16_t source = 0;       // The source segment that index stands for.
  uint32_t lost = 0;         // Markers that could not be followed.

  // A marker can only move forwards, by a bounded amount. Anything else is a
  // file that was edited, and is not followed: the amendments after it then
  // fail their check and are refused, which is the safe way to be wrong.
  Step atMarker(uint16_t segment, uint32_t offset, uint32_t segmentBytes,
                uint16_t maxIndex, uint8_t maxJump) {
    Step step;
    if (offset > 2u * segmentBytes) {
      ++lost;
      return step;
    }
    if (!positioned) {
      positioned = true;
      if (bytes > 0) {
        if (index >= maxIndex) {
          step.full = true;
          return step;
        }
        step.sealTo = static_cast<uint16_t>(index + 1);
        index = step.sealTo;
        bytes = 0;
      }
      source = segment;
      step.pad = offset;
      bytes = offset;
      return step;
    }
    if (segment > source) {
      const uint32_t jump = static_cast<uint32_t>(segment - source);
      const uint32_t to = index + (jump <= maxJump ? jump : 1u);
      if (jump > maxJump) ++lost;
      if (to > maxIndex) {
        step.full = true;
        return step;
      }
      step.sealTo = static_cast<uint16_t>(to);
      index = step.sealTo;
      source = segment;
      step.pad = offset;
      bytes = offset;
      return step;
    }
    if (segment == source && offset >= bytes) {
      step.pad = offset - bytes;
      bytes = offset;
      return step;
    }
    ++lost;
    return step;
  }

  // Before a line. A file with no markers is sealed by size exactly as the
  // cube's own rotation seals. A marked file
  // that runs on far past any real segment is sealed too, and its places
  // given up.
  Step beforeLine(uint32_t segmentBytes, uint16_t maxIndex) {
    Step step;
    const bool due = positioned ? bytes >= 2u * segmentBytes : bytes >= segmentBytes;
    if (!due) return step;
    if (index >= maxIndex) {
      step.full = true;
      return step;
    }
    if (positioned) {
      ++lost;
      ++source;
    }
    step.sealTo = static_cast<uint16_t>(index + 1);
    index = step.sealTo;
    bytes = 0;
    return step;
  }

  void wrote(uint32_t count) { bytes += count; }
};

// A blank line of exactly `bytes`, for the place a refused or damaged line
// held. Spaces and a line ending: every reader trims it to nothing and skips
// it, and repair() does not count it as damage.
constexpr char historyFillerChar(uint32_t bytes, uint32_t i) {
  return bytes == 1 ? '\n' : i + 2 < bytes ? ' ' : i + 1 < bytes ? '\r' : '\n';
}

// repair() keeps every later line where it was. A damaged line is replaced by
// filler of its own length - but only once a good line turns up after it. A
// run of damage at the very end, a torn last append, is simply dropped: no
// line follows it, so nothing moves.
struct RepairPadding {
  uint32_t pending = 0;
  void damaged(uint32_t rawBytes) { pending += rawBytes; }
  uint32_t beforeGoodLine() {
    const uint32_t bytes = pending;
    pending = 0;
    return bytes;
  }
};

// ---- The three things that write or carry amendments ----------------------
//
// Templates over the file operations, so the host tests drive the same code
// the cube runs against an in-memory store rather than a copy of it.

// An amendment ready to append: checked against the line at its target's
// place, and addressed from the segment it is about to be written into.
// Returns the payload length, unsealed; 0 if the target is not what the
// caller thought it was or the change is not allowed (a later end, a session
// excluded, a timer noted).
inline size_t prepareHistoryAmendment(HistoryAmendment a, const char* note,
                                      const char* targetLine, size_t targetLength,
                                      uint16_t ownSegment, uint16_t targetSegment,
                                      char* out, size_t size) {
  if (targetSegment == 0 || targetSegment > ownSegment) return 0;
  a.segBack = static_cast<uint16_t>(ownSegment - targetSegment);
  if (a.kind == HistoryRecordKind::Note) a.hasText = historyNoteHasText(note);
  if (!amendmentTargetMatches(a, targetLine, targetLength)) return 0;
  return formatHistoryAmendment(a, note, out, size);
}

// The JSON export's objects in order: emit(text, length, isMarker). walk is as
// for buildAmendmentIndex. emit returns false to stop.
template <typename Walk, typename Emit>
inline void exportHistoryObjects(Walk&& walk, Emit&& emit) {
  ExportCursor cursor;
  walk([&](const auto&, const char* text, size_t length, uint16_t segment,
           uint32_t offset) -> bool {
    if (cursor.needsMarker(segment, offset)) {
      char marker[40];
      const size_t markerLength = historyMarkerText(segment, offset, marker, sizeof(marker));
      if (markerLength && !emit(marker, markerLength, true)) return false;
    }
    cursor.passed(segment, offset, length);
    return emit(text, length, false);
  });
}

struct ImportCounts {
  uint32_t accepted = 0;
  // Failed its checksum, or was not a record at all.
  uint32_t rejected = 0;
  // An amendment whose target is not in the file, or not where it says.
  uint32_t unmatched = 0;
  bool full = false;
};

// One object of an import. ops provides:
//   bool seal(uint16_t index)   close the open segment and open this one
//   bool pad(uint32_t bytes)    write that many bytes of filler
//   bool room()                 whether the store is inside its budget
//   bool write(text, length)    println the line
//   bool readAt(uint16_t index, uint32_t offset, char* out, size_t size,
//               size_t& length) the trimmed line at a place already written
// Any false from seal, pad or write ends the import as full.
template <typename Ops>
inline void importHistoryObject(ImportPlacement& place, ImportCounts& counts,
                                const char* object, size_t length,
                                uint32_t segmentBytes, uint16_t maxIndex,
                                uint8_t maxJump, Ops& ops) {
  // Every byte the import writes is measured against the budget, filler
  // included: a file of markers, or a long run of refused lines, would
  // otherwise pad the partition to the last block, past the point where the
  // cube can record or trim at all.
  auto carryOut = [&](const ImportPlacement::Step& step) {
    if (step.full || ((step.sealTo || step.pad) && !ops.room())) {
      counts.full = true;
      return false;
    }
    if (step.sealTo && !ops.seal(step.sealTo)) {
      counts.full = true;
      return false;
    }
    if (step.pad && !ops.pad(step.pad)) {
      counts.full = true;
      return false;
    }
    return true;
  };
  // A refused line still held a place in the file it came from, and later
  // lines in its segment are addressed past it.
  auto holdPlace = [&]() {
    if (counts.full) return;
    const uint32_t bytes = static_cast<uint32_t>(length) + 2u;
    if (!ops.room() || !ops.pad(bytes)) {
      counts.full = true;
      return;
    }
    place.wrote(bytes);
  };

  uint16_t markerSegment = 0;
  uint32_t markerOffset = 0;
  if (parseHistoryMarker(object, length, markerSegment, markerOffset)) {
    if (counts.full) return;
    carryOut(place.atMarker(markerSegment, markerOffset, segmentBytes, maxIndex, maxJump));
    return;
  }
  // The exported checksum is the only thing standing between the store and
  // whatever a spreadsheet did on the way round, so it is checked before
  // anything reaches the filesystem.
  // Version 5 only (the clean cut): an older line is refused as a damaged one
  // is, its place held so the amendments after it still find their targets.
  if (!historyLineValid(object, length) ||
      jsonFieldInt(object, "v") != HISTORY_RECORD_VERSION) {
    ++counts.rejected;
    if (place.positioned) holdPlace();
    return;
  }
  if (counts.full) return;
  if (!carryOut(place.beforeLine(segmentBytes, maxIndex))) return;
  // Measured against the store's budget and refused rather than trimmed:
  // trimming here would delete the beginning of the history being restored.
  if (!ops.room()) {
    counts.full = true;
    return;
  }
  if (historyAmendmentKind(historyRecordKind(object))) {
    HistoryAmendment a;
    bool matched = parseHistoryAmendment(object, a) && a.segBack < place.index &&
                   (a.segBack > 0 || a.offset < place.bytes);
    if (matched) {
      char target[512];
      size_t targetLength = 0;
      matched = ops.readAt(static_cast<uint16_t>(place.index - a.segBack), a.offset,
                           target, sizeof(target), targetLength) &&
                amendmentTargetMatches(a, target, targetLength);
    }
    if (!matched) {
      ++counts.unmatched;
      holdPlace();
      return;
    }
  }
  if (!ops.write(object, length)) {
    counts.full = true;
    return;
  }
  place.wrote(static_cast<uint32_t>(length) + 2u);
  ++counts.accepted;
}

// One row of the per-day, per-activity summary export: what an accountant
// pivots on, already pivoted. Keyed by day, side AND name, so renaming side 2
// from "Client A" to "Client B" leaves A's hours under A (D10).
struct DaySummaryRow {
  int32_t day = 0;
  uint8_t side = 0;
  char name[25] = {};
  uint32_t workSeconds = 0;
  uint16_t pomodoros = 0;
  uint16_t extensions = 0;
  uint16_t timers = 0;
  uint16_t unconfirmed = 0;
  uint16_t order = 0;  // First seen, so names on one side keep their order.
  // The sessions with a note that gave this row work, by id: the text stays on
  // flash until the row is written. A row with more than NOTES of them says so
  // rather than dropping the rest silently.
  static constexpr uint8_t NOTES = 4;
  uint32_t noteSessions[NOTES] = {};
  uint8_t noteCount = 0;
  bool moreNotes = false;

  void addNoteSession(uint32_t sessionId) {
    if (sessionId == 0) return;
    for (uint8_t i = 0; i < noteCount; ++i) {
      if (noteSessions[i] == sessionId) return;
    }
    if (noteCount < NOTES) noteSessions[noteCount++] = sessionId;
    else moreNotes = true;
  }
};

// The table holds only a few days of rows. Records arrive nearly in day order
// - a timer recovered at boot is written a little late - so the caller
// flushes days older than the one before the newest it has seen. A row that
// arrives after its day was flushed would start a second row for that day;
// add() says so, and buildDaySummary() below uses that to hold such days back.
template <uint8_t N>
struct DaySummaryTable {
  DaySummaryRow rows[N];
  uint8_t count = 0;
  uint16_t nextOrder = 0;
  // Every day before this has been written out. Flushes are only ever "all
  // days before d", so one number describes everything emitted.
  int32_t flushedBefore = INT32_MIN;

  // In place, rather than assigning a fresh table: that would build a
  // kilobyte temporary on the loop task's stack.
  void reset() {
    count = 0;
    nextOrder = 0;
    flushedBefore = INT32_MIN;
  }

  bool holds(int32_t day, uint8_t side, const char* name) const {
    for (uint8_t i = 0; i < count; ++i) {
      if (rows[i].day == day && rows[i].side == side &&
          strncmp(rows[i].name, name ? name : "", sizeof(rows[i].name)) == 0) {
        return true;
      }
    }
    return false;
  }

  // Drops a day's rows unwritten.
  void forget(int32_t day) {
    for (uint8_t i = 0; i < count;) {
      if (rows[i].day == day) {
        rows[i] = rows[count - 1];
        --count;
      } else {
        ++i;
      }
    }
  }

  // True when this started a row for a day already written out: the day will
  // appear twice in what was emitted.
  // noteSession is the timer's session if that session has a note, else 0.
  template <typename Emit>
  bool add(int32_t day, uint8_t side, const char* name, uint32_t seconds,
           bool pomodoroCompleted, bool extension, bool unconfirmed,
           uint32_t noteSession, Emit&& emit) {
    DaySummaryRow* row = nullptr;
    bool late = false;
    for (uint8_t i = 0; i < count; ++i) {
      if (rows[i].day == day && rows[i].side == side &&
          strncmp(rows[i].name, name ? name : "", sizeof(rows[i].name)) == 0) {
        row = &rows[i];
        break;
      }
    }
    if (row == nullptr) {
      if (count >= N) {
        // Make room by emitting the oldest day, never by dropping time.
        int32_t oldest = rows[0].day;
        for (uint8_t i = 1; i < count; ++i) {
          if (rows[i].day < oldest) oldest = rows[i].day;
        }
        flushBefore(oldest + 1, emit);
      }
      late = day < flushedBefore;
      row = &rows[count++];
      *row = DaySummaryRow{};
      row->day = day;
      row->side = side;
      utf8Copy(row->name, name ? name : "", sizeof(row->name));
      row->order = nextOrder++;
    }
    row->workSeconds += seconds;
    if (pomodoroCompleted) ++row->pomodoros;
    if (extension) ++row->extensions;
    if (unconfirmed) ++row->unconfirmed;
    row->addNoteSession(noteSession);
    ++row->timers;
    return late;
  }

  // Emits every row before day, in day, side and first-seen order.
  template <typename Emit>
  void flushBefore(int32_t day, Emit&& emit) {
    if (day > flushedBefore) flushedBefore = day;
    for (;;) {
      int8_t best = -1;
      for (uint8_t i = 0; i < count; ++i) {
        if (rows[i].day >= day) continue;
        if (best < 0 || rows[i].day < rows[best].day ||
            (rows[i].day == rows[best].day &&
             (rows[i].side < rows[best].side ||
              (rows[i].side == rows[best].side &&
               rows[i].order < rows[best].order)))) {
          best = static_cast<int8_t>(i);
        }
      }
      if (best < 0) return;
      emit(rows[best]);
      rows[best] = rows[count - 1];
      --count;
    }
  }

  template <typename Emit>
  void flushAll(Emit&& emit) {
    flushBefore(INT32_MAX, emit);
  }
};

// One timer's seconds on one local day, as the summary is fed them.
// The daily summary's date range (A12): an invoice is a month, so the file can
// be the month and nothing else. Days are civil day numbers, local, as the
// summary's own rows are, and both ends are included.
struct DayRange {
  int32_t first = INT32_MIN;
  int32_t last = INT32_MAX;
  constexpr bool contains(int32_t day) const { return day >= first && day <= last; }
  constexpr bool bounded() const { return first != INT32_MIN || last != INT32_MAX; }
};

enum class SummaryPeriod : uint8_t { All, ThisMonth, LastMonth, Custom };

// YYYY-MM-DD, as an <input type="date"> sends it, and nothing looser: a date
// that does not exist (31 April) is refused rather than rolled into May.
inline bool parseIsoDay(const char* text, int32_t& day) {
  if (text == nullptr || strlen(text) != 10 || text[4] != '-' || text[7] != '-') {
    return false;
  }
  int32_t parts[3] = {0, 0, 0};
  const uint8_t starts[3] = {0, 5, 8};
  const uint8_t lengths[3] = {4, 2, 2};
  for (uint8_t p = 0; p < 3; ++p) {
    for (uint8_t i = 0; i < lengths[p]; ++i) {
      const char c = text[starts[p] + i];
      if (c < '0' || c > '9') return false;
      parts[p] = parts[p] * 10 + (c - '0');
    }
  }
  const int32_t year = parts[0], month = parts[1], dom = parts[2];
  if (year < 1970 || month < 1 || month > 12 || dom < 1) return false;
  const int32_t nextMonth = month == 12 ? civilDayNumber(year + 1, 1, 1)
                                        : civilDayNumber(year, month + 1, 1);
  const int32_t length = nextMonth - civilDayNumber(year, month, 1);
  if (dom > length) return false;
  day = civilDayNumber(year, month, dom);
  return true;
}

// The range a period names, from today's local year and month (month 1-12).
// Custom takes from and to as YYYY-MM-DD; either may be empty for an open
// end. False for a custom range that does not parse or runs backwards, which
// the page reports rather than exporting something the owner did not ask for.
inline bool summaryRange(SummaryPeriod period, int32_t year, int32_t month,
                         const char* from, const char* to, DayRange& out) {
  out = DayRange{};
  switch (period) {
    case SummaryPeriod::All:
      return true;
    case SummaryPeriod::ThisMonth:
    case SummaryPeriod::LastMonth: {
      if (period == SummaryPeriod::LastMonth) {
        month -= 1;
        if (month == 0) {
          month = 12;
          year -= 1;
        }
      }
      out.first = civilDayNumber(year, month, 1);
      out.last = (month == 12 ? civilDayNumber(year + 1, 1, 1)
                              : civilDayNumber(year, month + 1, 1)) - 1;
      return true;
    }
    case SummaryPeriod::Custom: {
      const bool hasFrom = from != nullptr && from[0] != '\0';
      const bool hasTo = to != nullptr && to[0] != '\0';
      if (hasFrom && !parseIsoDay(from, out.first)) return false;
      if (hasTo && !parseIsoDay(to, out.last)) return false;
      return out.first <= out.last;
    }
  }
  return false;
}

struct DaySummaryShare {
  int32_t day;
  uint8_t side;
  const char* name;
  uint32_t seconds;
  bool pomodoroCompleted;
  bool extension;
  bool unconfirmed;
  uint32_t noteSession;  // The timer's session, if it has a note; else 0.
};

// How many late days one export can hold back. A late day comes from a timer
// recovered at boot or a clock stepped back, so a handful is generous; past
// this, a day repeats as it did before, its seconds still all counted.
constexpr uint8_t DAY_SUMMARY_LATE_DAYS = 16;

// Everything the summary holds while it runs: the streaming table, the late
// days' rows, and which days are late. A few kilobytes, so the caller puts it
// on the heap rather than the loop task's stack.
template <uint8_t N, uint8_t H>
struct DaySummaryWork {
  DaySummaryTable<N> table;
  DaySummaryTable<H> held;
  int32_t lateDays[DAY_SUMMARY_LATE_DAYS] = {};
  uint8_t lateCount = 0;

  bool isLate(int32_t day) const {
    for (uint8_t i = 0; i < lateCount; ++i) {
      if (lateDays[i] == day) return true;
    }
    return false;
  }
  void noteLate(int32_t day) {
    if (!isLate(day) && lateCount < DAY_SUMMARY_LATE_DAYS) lateDays[lateCount++] = day;
  }
  void forgetLate(int32_t day) {
    for (uint8_t i = 0; i < lateCount; ++i) {
      if (lateDays[i] == day) {
        lateDays[i] = lateDays[--lateCount];
        return;
      }
    }
  }
};

// The per-day summary with one row per day, side and name, however late a
// record for a day arrives, without holding the store. replay(onShare) walks
// the store from the start, handing onShare every DaySummaryShare in store
// order; it is called two or three times:
//
// 1. A dry run of the streaming table, which notes every day that would be
//    written out and then receive another row.
// 2. Only if there were any: those days alone, totalled into the held table.
// 3. The stream itself, with the late days' shares skipped there and their
//    held rows slotted in, in day order, as the stream passes them.
//
// Pass 3 flushes on the same newest day as pass 1 and holds a subset of its
// rows, so it never writes out a day sooner than pass 1 did: a day pass 1 did
// not find late is not late in pass 3. A late day whose rows do not fit in the
// held table is given up and streamed as in pass 1, repeated but complete.
// Returns how many passes it took.
template <uint8_t N, uint8_t H, typename Replay, typename Emit>
inline uint8_t buildDaySummary(DaySummaryWork<N, H>& work, Replay&& replay,
                               Emit&& emit) {
  work.table.reset();
  work.held.reset();
  work.lateCount = 0;
  auto discard = [](const DaySummaryRow&) {};

  int32_t newestDay = INT32_MIN;
  replay([&](const DaySummaryShare& s) {
    if (work.table.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                       s.extension, s.unconfirmed, s.noteSession, discard)) {
      work.noteLate(s.day);
    }
    if (s.day > newestDay) newestDay = s.day;
    work.table.flushBefore(newestDay - 1, discard);
  });
  uint8_t passes = 1;

  if (work.lateCount > 0) {
    replay([&](const DaySummaryShare& s) {
      if (!work.isLate(s.day)) return;
      if (!work.held.holds(s.day, s.side, s.name) && work.held.count >= H) {
        work.held.forget(s.day);
        work.forgetLate(s.day);
        return;
      }
      work.held.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                    s.extension, s.unconfirmed, s.noteSession, discard);
    });
    ++passes;
  }

  work.table.reset();
  auto merged = [&](const DaySummaryRow& row) {
    work.held.flushBefore(row.day, emit);
    emit(row);
  };
  newestDay = INT32_MIN;
  replay([&](const DaySummaryShare& s) {
    if (s.day > newestDay) newestDay = s.day;
    if (!work.isLate(s.day)) {
      work.table.add(s.day, s.side, s.name, s.seconds, s.pomodoroCompleted,
                     s.extension, s.unconfirmed, s.noteSession, merged);
    }
    work.table.flushBefore(newestDay - 1, merged);
  });
  work.table.flushAll(merged);
  work.held.flushAll(emit);
  return passes + 1;
}

// A chart series: one side under one name (D10). The charts used to bucket by
// side and label with today's names, so a rename relabelled eight weeks of the
// old client's hours as the new one's.
struct SeriesKey {
  uint8_t side = 0;
  char name[25] = {};
  // More names than the chart has room for, folded into this one. Said on the
  // chart rather than hidden.
  bool merged = false;
};

constexpr uint8_t SERIES_NONE = 0xFF;

inline uint8_t seriesSlot(SeriesKey* keys, uint8_t capacity, uint8_t& count,
                          uint8_t side, const char* name) {
  const char* text = name ? name : "";
  for (uint8_t i = 0; i < count; ++i) {
    if (keys[i].side == side &&
        strncmp(keys[i].name, text, sizeof(keys[i].name)) == 0) {
      return i;
    }
  }
  if (count < capacity) {
    keys[count].side = side;
    utf8Copy(keys[count].name, text, sizeof(keys[count].name));
    keys[count].merged = false;
    return count++;
  }
  for (uint8_t i = 0; i < count; ++i) {
    if (keys[i].side == side) {
      keys[i].merged = true;
      return i;
    }
  }
  return SERIES_NONE;
}

// The printable week (A16): seven local days across, one column per side and
// name, filled from the daily summary's rows so it reads the same amended
// history the summary CSV does. A row outside the week is ignored, and a day
// the summary repeats (a late record past its limits) simply adds again, as
// the CSV's figures do. Names past the column limit fold into their side's
// first column, as the charts fold them, and only work with no column at all
// is counted aside.
struct WeekGrid {
  static const uint8_t DAYS = 7;
  static const uint8_t MAX_SERIES = 8;
  int32_t firstDay = 0;  // Civil day number of the week's first day.
  SeriesKey series[MAX_SERIES];
  uint8_t seriesCount = 0;
  uint32_t seconds[DAYS][MAX_SERIES] = {};
  uint16_t pomodoros[DAYS] = {};
  uint32_t unplacedSeconds = 0;
};

inline void weekGridAdd(WeekGrid& grid, int32_t day, uint8_t side,
                        const char* name, uint32_t seconds, uint16_t pomodoros) {
  const int32_t index = day - grid.firstDay;
  if (index < 0 || index >= WeekGrid::DAYS) return;
  grid.pomodoros[index] = static_cast<uint16_t>(grid.pomodoros[index] + pomodoros);
  const uint8_t slot = seriesSlot(grid.series, WeekGrid::MAX_SERIES,
                                  grid.seriesCount, side, name);
  if (slot == SERIES_NONE) {
    grid.unplacedSeconds += seconds;
    return;
  }
  grid.seconds[index][slot] += seconds;
}

// Side order, and within a side the order the names first appeared, as the
// history chart orders its series.
inline void weekGridSort(WeekGrid& grid) {
  for (uint8_t i = 1; i < grid.seriesCount; ++i) {
    for (uint8_t j = i; j > 0 && grid.series[j - 1].side > grid.series[j].side; --j) {
      const SeriesKey key = grid.series[j];
      grid.series[j] = grid.series[j - 1];
      grid.series[j - 1] = key;
      for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
        const uint32_t value = grid.seconds[d][j];
        grid.seconds[d][j] = grid.seconds[d][j - 1];
        grid.seconds[d][j - 1] = value;
      }
    }
  }
}

// Free space as the menu's second row writes it: whole kilobytes, or megabytes
// to one place from a whole megabyte up. Floored, so the row never promises
// room the partition does not have.
inline void storageFreeText(uint32_t freeBytes, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const uint32_t kb = freeBytes / 1024UL;
  if (kb < 1024UL) {
    snprintf(out, size, "%lu KB free", static_cast<unsigned long>(kb));
  } else {
    const uint32_t tenths = freeBytes / (1024UL * 1024UL / 10UL);
    snprintf(out, size, "%lu.%lu MB free", static_cast<unsigned long>(tenths / 10UL),
             static_cast<unsigned long>(tenths % 10UL));
  }
}

// The device menu's Storage entry: the value row and the muted row under it,
// the words behind the caution mark on the standby face, which is a symbol and
// cannot say which state it means. Kept here with the other stat wordings so
// the host tests cover the boundaries the eye would miss.
//
// The value row is how full. The percentage floors, so a young store - most of
// them, for months - reads "Under 1% full" rather than 0%. That 0 used to be
// read as "not measured", and the entry said so on every cube with room to
// spare.
//
// The second row is the state, or failing one the space left: whether the
// store has stopped saving, how far back history now reaches once it has
// trimmed (item 12; keptFrom is a short date such as "3 Mar"), or how much
// room is left. Larger text gives that row up, so `folded` puts the state on
// the value row instead - the one fact the caution mark stands for may not go
// with it - and leaves the space left unsaid.
//
// ASCII only. The generated faces are subset and carry no en or em dash.
inline void storageMenuLines(bool valid, uint32_t usedBytes, uint32_t totalBytes,
                             bool trimmed, bool dropping, const char* keptFrom,
                             bool folded, char* value, size_t valueSize,
                             char* hint, size_t hintSize) {
  if (value == nullptr || valueSize == 0 || hint == nullptr || hintSize == 0) {
    return;
  }
  if (!valid || totalBytes == 0) {
    // Unreadable, not empty: an unmeasured store may not be shown as room to
    // spare. The Device page in the browser says what was tried.
    snprintf(value, valueSize, "Cannot be read");
    snprintf(hint, hintSize, "See Device page");
    return;
  }
  const uint8_t percent = storagePercentUsed(usedBytes, totalBytes);
  const char* state = !folded   ? ""
                      : dropping ? ", not saving"
                      : trimmed  ? ", oldest deleted"
                                 : "";
  if (percent == 0) {
    snprintf(value, valueSize, "Under 1%% full%s", state);
  } else {
    snprintf(value, valueSize, "%u%% full%s", static_cast<unsigned>(percent),
             state);
  }
  if (dropping) {
    snprintf(hint, hintSize, "Not saving sessions");
  } else if (trimmed && keptFrom && *keptFrom) {
    snprintf(hint, hintSize, "Kept from %s", keptFrom);
  } else if (trimmed) {
    snprintf(hint, hintSize, "Oldest deleted");
  } else {
    storageFreeText(usedBytes >= totalBytes ? 0 : totalBytes - usedBytes, hint,
                    hintSize);
  }
}
