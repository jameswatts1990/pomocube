// Host tests for CoreHistory.h, one of the topic headers CoreLogic.h includes.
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

void testHistory() {
  // The daily summary's date range (A12).
  {
    int32_t day = 0;
    assert(parseIsoDay("2026-12-28", day) && day == civilDayNumber(2026, 12, 28));
    assert(parseIsoDay("2028-02-29", day));          // a leap day
    assert(!parseIsoDay("2026-02-29", day));         // not this year
    assert(!parseIsoDay("2026-04-31", day));
    assert(!parseIsoDay("2026-13-01", day));
    assert(!parseIsoDay("2026-12-1", day));
    assert(!parseIsoDay("28/12/2026", day));
    assert(!parseIsoDay("2026-12-2x", day));
    assert(!parseIsoDay("", day) && !parseIsoDay(nullptr, day));

    DayRange range;
    assert(summaryRange(SummaryPeriod::All, 2026, 12, "", "", range));
    assert(!range.bounded() && range.contains(0) && range.contains(INT32_MAX));
    assert(summaryRange(SummaryPeriod::ThisMonth, 2026, 12, "", "", range));
    assert(range.first == civilDayNumber(2026, 12, 1));
    assert(range.last == civilDayNumber(2026, 12, 31));
    // Last month from January is December of the year before.
    assert(summaryRange(SummaryPeriod::LastMonth, 2027, 1, "", "", range));
    assert(range.first == civilDayNumber(2026, 12, 1));
    assert(range.last == civilDayNumber(2026, 12, 31));
    // And from March, a February of the right length.
    assert(summaryRange(SummaryPeriod::LastMonth, 2028, 3, "", "", range));
    assert(range.last - range.first == 28);
    assert(range.contains(civilDayNumber(2028, 2, 29)));
    assert(!range.contains(civilDayNumber(2028, 3, 1)));
    // Custom, both ends included; either end open; backwards or malformed refused.
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-03", "2026-11-03", range));
    assert(range.first == range.last && range.contains(civilDayNumber(2026, 11, 3)));
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-03", "", range));
    assert(range.last == INT32_MAX && range.bounded());
    assert(summaryRange(SummaryPeriod::Custom, 2026, 12, "", "2026-11-03", range));
    assert(range.first == INT32_MIN);
    assert(!summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-04", "2026-11-03", range));
    assert(!summaryRange(SummaryPeriod::Custom, 2026, 12, "2026-11-31", "", range));
  }

  // The printable week's grid (A16).
  {
    WeekGrid grid;
    grid.firstDay = civilDayNumber(2026, 12, 21);
    weekGridAdd(grid, grid.firstDay + 2, 3, "Email", 600, 0);
    weekGridAdd(grid, grid.firstDay, 1, "Writing", 1500, 1);
    weekGridAdd(grid, grid.firstDay + 2, 1, "Writing", 300, 0);
    weekGridAdd(grid, grid.firstDay + 2, 1, "Writing", 60, 0);  // a repeated day adds
    weekGridAdd(grid, grid.firstDay - 1, 1, "Writing", 999, 1); // the week before
    weekGridAdd(grid, grid.firstDay + 7, 1, "Writing", 999, 1); // the week after
    assert(grid.seriesCount == 2);
    weekGridSort(grid);
    assert(grid.series[0].side == 1 && strcmp(grid.series[0].name, "Writing") == 0);
    assert(grid.series[1].side == 3);
    assert(grid.seconds[0][0] == 1500 && grid.seconds[2][0] == 360);
    assert(grid.seconds[2][1] == 600 && grid.seconds[0][1] == 0);
    assert(grid.pomodoros[0] == 1 && grid.pomodoros[2] == 0);
    // Past eight names, a side's further names fold into its first column.
    WeekGrid full;
    full.firstDay = 0;
    const char* names[9] = {"a", "b", "c", "d", "e", "f", "g", "h", "i"};
    for (uint8_t i = 0; i < 8; ++i) weekGridAdd(full, 0, 1 + i % 4, names[i], 60, 0);
    weekGridAdd(full, 1, 2, names[8], 120, 0);
    assert(full.seriesCount == 8 && full.unplacedSeconds == 0);
    assert(full.seconds[1][1] == 120 && full.series[1].merged);
  }

  // summary.json's per-side and week figures (A05) share the streak's days.
  {
    SideWorkTally tally;
    // A Wednesday on a Monday week: two days before today are this week.
    const uint8_t weekBack = daysIntoWeek(3, WEEK_START_MONDAY);
    assert(weekBack == 2);
    tallySideWork(tally, 1, 0, weekBack, 600);   // today, side 1
    tallySideWork(tally, 1, 2, weekBack, 300);   // Monday, side 1
    tallySideWork(tally, 2, 3, weekBack, 900);   // last Sunday: not this week
    tallySideWork(tally, 5, 0, weekBack, 120);   // the break side carries none
    tallySideWork(tally, 0, 0, weekBack, 120);
    tallySideWork(tally, 3, -1, weekBack, 120);  // tomorrow: a clock set back
    assert(tally.today[0] == 600 && tally.week[0] == 900);
    assert(tally.today[1] == 0 && tally.week[1] == 0);
    assert(tally.today[2] == 0 && tally.week[2] == 0);
    const uint32_t days[5] = {600, 0, 300, 900, 50};
    assert(weekSecondsFromDays(days, 5, weekBack) == 900);
    // On a Sunday week the same Sunday opens it.
    assert(weekSecondsFromDays(days, 5, daysIntoWeek(3, WEEK_START_SUNDAY)) == 1800);
    // The first day of the week is today alone.
    assert(weekSecondsFromDays(days, 5, 0) == 600);
    assert(weekSecondsFromDays(nullptr, 5, 3) == 0);
  }

  {
    char text[STAT_TEXT_SIZE];
    focusTodayText(0, text, sizeof(text));
    assert(strcmp(text, "No focus yet today") == 0);
    // Under a minute has been tracked but cannot be shown as one.
    focusTodayText(45, text, sizeof(text));
    assert(strcmp(text, "No focus yet today") == 0);
    focusTodayText(60, text, sizeof(text));
    assert(strcmp(text, "1m focused today") == 0);
    focusTodayText(45 * 60, text, sizeof(text));
    assert(strcmp(text, "45m focused today") == 0);
    // A whole number of hours drops the minutes rather than reading "2h 0m".
    focusTodayText(2 * 3600, text, sizeof(text));
    assert(strcmp(text, "2h focused today") == 0);
    focusTodayText(2 * 3600 + 15 * 60 + 59, text, sizeof(text));
    assert(strcmp(text, "2h 15m focused today") == 0);
    // The widest wording the row can be asked to carry, which is what
    // scripts/check_layout.py measures against the chord at that row.
    focusTodayText(24 * 3600 + 59 * 60, text, sizeof(text));
    assert(strcmp(text, "24h 59m focused today") == 0);
    // Larger text's shorter wording, on the same boundaries.
    focusTodayShortText(45, text, sizeof(text));
    assert(strcmp(text, "None yet today") == 0);
    focusTodayShortText(45 * 60, text, sizeof(text));
    assert(strcmp(text, "45m today") == 0);
    focusTodayShortText(2 * 3600, text, sizeof(text));
    assert(strcmp(text, "2h today") == 0);
    focusTodayShortText(24 * 3600 + 59 * 60, text, sizeof(text));
    assert(strcmp(text, "24h 59m today") == 0);

    // The Wi-Fi mark's bars: offline is none, and a level moves only once the
    // reading is past the next threshold by the hysteresis.
    {
      assert(wifiSignalBars(false, -40, 3) == 0);
      assert(wifiSignalBars(true, -55, 0) == 3);
      assert(wifiSignalBars(true, -65, 0) == 2);
      assert(wifiSignalBars(true, -80, 0) == 1);
      // No reading yet: online, so at least one arc, and never a fake three.
      assert(wifiSignalBars(true, 0, 0) == 1);
      assert(wifiSignalBars(true, 0, 2) == 2);
      // Wandering a dB or two across -60 holds the level shown.
      assert(wifiSignalBars(true, -61, 3) == 3);
      assert(wifiSignalBars(true, -63, 3) == 3);
      assert(wifiSignalBars(true, -59, 2) == 2);
      assert(wifiSignalBars(true, -57, 2) == 2);
      // Clearly past it moves.
      assert(wifiSignalBars(true, -65, 3) == 2);
      assert(wifiSignalBars(true, -55, 2) == 3);
      assert(wifiSignalBars(true, -90, 3) == 1);
      assert(wifiSignalBars(true, -50, 1) == 3);
    }

    // The day ring. Each counted side owns the quarter beside its own wall,
    // filling clockwise from the quarter's start against its own target.
    {
      const uint16_t targets[4] = {60, 120, 60, 30};
      const uint32_t none[4] = {0, 0, 0, 0};
      // Side 4 left out. Reference pose: side 2 at twelve, 3 at three, 1 at
      // nine, and side 4's quarter at six left as bare track.
      DayRing ring = dayRing(none, targets, 0x07);
      assert(ring.counted == 3 && ring.met == 0);
      assert(ring.targetMinutes == 240);
      assert(ring.start[1] == -0.125f && ring.end[1] == 0.125f);
      assert(ring.start[2] == 0.125f && ring.end[2] == 0.375f);
      assert(ring.start[0] == 0.625f && ring.end[0] == 0.875f);
      assert(ring.filled[0] == ring.start[0] && ring.filled[2] == ring.start[2]);
      assert(ring.end[3] == 0.0f && ring.filled[3] == 0.0f);

      // Half of side 2, and side 1 well past its own: the excess stays in
      // side 1's quarter and is not lent to side 2. The menu's figure is not
      // capped. Side 4's work counts for nothing while it is left out.
      const uint32_t worked[4] = {150 * 60, 60 * 60, 0, 90 * 60};
      ring = dayRing(worked, targets, 0x07);
      assert(ring.met == 1);
      assert(ring.filled[0] == ring.end[0]);
      assert(ring.filled[1] == 0.0f);
      assert(ring.countedSeconds == 210UL * 60UL);

      // Every target met: every quarter closed exactly, with no hairline of
      // track left by rounding.
      const uint16_t odd[4] = {7, 13, 29, 1};
      const uint32_t full[4] = {7 * 60, 13 * 60, 29 * 60, 60};
      ring = dayRing(full, odd, 0x0F);
      assert(ring.met == 4);
      for (uint8_t i = 0; i < 4; ++i) assert(ring.filled[i] == ring.end[i]);

      // Standing on side 1 puts side 3 above the glass: its quarter moves to
      // twelve and the rest follow it round, so each colour stays beside its
      // own wall.
      ring = dayRing(none, targets, 0x0F, 3);
      assert(ring.start[2] == -0.125f);  // side 3 at twelve
      assert(ring.start[3] == 0.125f);   // side 4 at three
      assert(ring.start[0] == 0.375f);   // side 1 at six, on the desk
      assert(ring.start[1] == 0.625f);   // side 2 at nine

      // The wall above the glass, from the panel's turn. The reference
      // mounting's turns: 1 -> 2, 2 -> 3, 3 -> 0, 4 -> 1.
      const uint8_t turns[4] = {2, 3, 0, 1};
      assert(sideAtGlassTop(turns, 1) == 2);  // standing on 4
      assert(sideAtGlassTop(turns, 3) == 4);  // standing on 2
      assert(sideAtGlassTop(turns, 2) == 3);  // standing on 1
      assert(sideAtGlassTop(turns, 0) == 1);  // standing on 3
      // An uncalibrated cube, every turn the same: the reference pose.
      const uint8_t unset[4] = {0, 0, 0, 0};
      assert(sideAtGlassTop(unset, 0) == 2);
      assert(sideAtGlassTop(unset, 1) == 2);

      // Nothing counted, or nothing to count towards: no ring at all.
      ring = dayRing(worked, targets, 0x00);
      assert(ring.counted == 0 && ring.targetMinutes == 0);

      // Counted means enabled and not switched off.
      assert(dailyTargetCounted(true, 0x00, 1));
      assert(!dailyTargetCounted(false, 0x00, 1));
      assert(!dailyTargetCounted(true, 0x04, 3));
      assert(dailyTargetCounted(true, 0x04, 4));
      assert(!dailyTargetCounted(true, 0x00, 5));

      // Shares round to nearest, so three equal targets read 33% each.
      assert(targetSharePercent(100, 300) == 33);
      assert(targetSharePercent(100, 330) == 30);
      assert(targetSharePercent(200, 300) == 67);
      assert(targetSharePercent(60, 60) == 100);
      assert(targetSharePercent(60, 0) == 0);

      char value[TODAY_TEXT_SIZE];
      char hint[TODAY_TEXT_SIZE];
      ring = dayRing(worked, targets, 0x07);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "3h 30m of 4h") == 0);
      assert(strcmp(hint, "1 of 3 targets met") == 0);
      ring = dayRing(worked, targets, 0x01);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "2h 30m of 1h") == 0);
      assert(strcmp(hint, "Target met") == 0);
      ring = dayRing(worked, targets, 0x02);
      todayMenuText(ring, 300 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "Target not met yet") == 0);
      ring = dayRing(worked, targets, 0x00);
      todayMenuText(ring, 190 * 60, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "3h 10m today") == 0);
      assert(strcmp(hint, "No daily targets") == 0);
      // The widest the value row can be asked to carry: four full days of
      // target and almost a day of work.
      const uint16_t most[4] = {1439, 1439, 1439, 1439};
      const uint32_t long_day[4] = {86340, 0, 0, 0};
      ring = dayRing(long_day, most, 0x0F);
      todayMenuText(ring, 86340, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "23h 59m of 95h 56m") == 0);

      // A press on Today steps through the enabled sides and back to the day.
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x0F) == 1);
      assert(nextTodayPage(1, 0x0F) == 2);
      assert(nextTodayPage(4, 0x0F) == TODAY_DAY_PAGE);
      // A disabled side is passed over, and the last enabled one leads home.
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x0A) == 2);
      assert(nextTodayPage(2, 0x0A) == 4);
      assert(nextTodayPage(4, 0x0A) == TODAY_DAY_PAGE);
      assert(nextTodayPage(TODAY_DAY_PAGE, 0x00) == TODAY_DAY_PAGE);
      // A page past the sides, however it got there, goes home.
      assert(nextTodayPage(9, 0x0F) == TODAY_DAY_PAGE);

      // One side's page: against its own target, or alone without one.
      todaySideText(80 * 60, 120, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "1h 20m of 2h") == 0);
      assert(strcmp(hint, "Target not met yet") == 0);
      todaySideText(120 * 60, 120, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "Target met") == 0);
      todaySideText(0, 45, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "0m of 45m") == 0);
      todaySideText(80 * 60, 120, false, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "1h 20m today") == 0);
      assert(strcmp(hint, "No daily target") == 0);
      todaySideText(80 * 60, 0, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(hint, "No daily target") == 0);
      // The widest a side can be asked for fits the day's own budget.
      todaySideText(86340, 1439, true, value, sizeof(value), hint, sizeof(hint));
      assert(strcmp(value, "23h 59m of 23h 59m") == 0);

      // The history page's day heading: a past day is over, today is not.
      char said[40];
      ring = dayRing(worked, targets, 0x07);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "1 of 3 targets met so far") == 0);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(strcmp(said, "1 of 3 targets met") == 0);
      ring = dayRing(full, odd, 0x0F);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "all 4 targets met") == 0);
      ring = dayRing(worked, targets, 0x02);
      dayTargetsText(ring, true, said, sizeof(said));
      assert(strcmp(said, "target not met yet") == 0);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(strcmp(said, "target not met") == 0);
      ring = dayRing(worked, targets, 0x00);
      dayTargetsText(ring, false, said, sizeof(said));
      assert(said[0] == '\0');
    }

    // A session's strip: timers placed along the session's span.
    {
      const int64_t t0 = 1767000000;
      SessionStrip strip;
      addStripSegment(strip, t0, 540, 1);
      addStripSegment(strip, t0 + 600, 660, 1);
      addStripSegment(strip, 0, 300, 2);       // no clock: nowhere to draw it
      addStripSegment(strip, t0 + 1320, 0, 3); // nothing to draw
      assert(strip.count == 2);

      // A 46-minute session: the first timer from 0 to 540 of 2760 seconds.
      StripSpan span = stripSpan(t0, 2760, strip.segment[0]);
      assert(span.left == 0 && span.width == 195);
      span = stripSpan(t0, 2760, strip.segment[1]);
      assert(span.left == 217 && span.width == 456 - 217);
      // Clamped to the session at both ends, and nothing outside it at all.
      StripSegment early;
      early.start = t0 - 60;
      early.duration = 120;
      span = stripSpan(t0, 2760, early);
      assert(span.left == 0 && span.width == 21);
      early.start = t0 + 3000;
      span = stripSpan(t0, 2760, early);
      assert(span.width == 0);
      // A session with no span, or no clock, draws nothing.
      assert(stripSpan(t0, 0, strip.segment[0]).width == 0);
      assert(stripSpan(0, 2760, strip.segment[0]).width == 0);
      // A sliver keeps a width the stylesheet can widen to be seen.
      StripSegment sliver;
      sliver.start = t0 + 100;
      sliver.duration = 1;
      assert(stripSpan(t0, 7200, sliver).width == 1);

      // Past the cap, the shortest joined pair merges and nothing is lost
      // from either end. Eight Pomodoros and their breaks fill it; one more
      // timer merges a pair rather than dropping the newest.
      SessionStrip full;
      int64_t at = t0;
      for (uint8_t i = 0; i < SESSION_STRIP_MAX; ++i) {
        const bool work = i % 2 == 0;
        addStripSegment(full, at, work ? 1500 : 300, work ? 1 : STRIP_BREAK);
        at += work ? 1500 : 300;
      }
      assert(full.count == SESSION_STRIP_MAX);
      addStripSegment(full, at, 600, 2);
      assert(full.count == SESSION_STRIP_MAX);
      assert(full.segment[0].start == t0);
      const StripSegment& last = full.segment[SESSION_STRIP_MAX - 1];
      assert(last.start == at && last.duration == 600 && last.kind == 2);
      // The first pair (1500 + 300) is the shortest span; the work wins.
      assert(full.segment[0].duration == 1800 && full.segment[0].kind == 1);
    }

    focusStreakText(0, 0, text, sizeof(text));
    assert(strcmp(text, "No focus this week") == 0);
    // Too short to name: the week speaks instead.
    focusStreakText(1, 1, text, sizeof(text));
    assert(strcmp(text, "1 of last 7 days") == 0);
    focusStreakText(2, 2, text, sizeof(text));
    assert(strcmp(text, "2 of last 7 days") == 0);
    // A gap yesterday: no streak, but the week was good, and the row says so.
    focusStreakText(0, 6, text, sizeof(text));
    assert(strcmp(text, "6 of last 7 days") == 0);
    focusStreakText(3, 3, text, sizeof(text));
    assert(strcmp(text, "3 day streak") == 0);
    // The longest streak the window can name. Asserted against the constant
    // rather than a pinned string: the window is no longer a retention period
    // in disguise, so it can move, and the wording must survive three digits
    // in the buffer it shares with the storage warning.
    focusStreakText(STREAK_WINDOW_DAYS, 7, text, sizeof(text));
    char widest[STAT_TEXT_SIZE] = {};
    snprintf(widest, sizeof(widest), "%u day streak",
             static_cast<unsigned>(STREAK_WINDOW_DAYS));
    assert(strcmp(text, widest) == 0);
    assert(strlen(text) < STAT_TEXT_SIZE);
  }

  // Storage pressure. The percentage floors, so the warning never fires a day
  // early on a rounding, and an unreadable partition (total 0) is neither empty
  // nor near full - the caller reports that as a fault instead.
  {
    assert(storagePercentUsed(0, 0) == 0);
    assert(!storageNearFull(0, 0));
    assert(!storageNearFull(999999, 0));
    assert(storagePercentUsed(0, 917504) == 0);
    // The real partition: huge_app gives the store 896 KB, so the warning lands
    // at 716,800 bytes used and not a byte before.
    assert(storagePercentUsed(734003, 917504) == 79);
    assert(!storageNearFull(734003, 917504));
    assert(storagePercentUsed(734004, 917504) == 80);
    assert(storageNearFull(734004, 917504));
    // 100 is reserved for a store with nothing left, so that the figure on the
    // glass cannot read "full" while records are still being written.
    assert(storagePercentUsed(917503, 917504) == 99);
    assert(storagePercentUsed(917504, 917504) == 100);
    assert(storagePercentUsed(1000000, 917504) == 100);
    // The product of used and 100 must not wrap. A 32-bit multiply overflows
    // above ~43 MB, which a future partition table could reach.
    assert(storagePercentUsed(60000000U, 100000000U) == 60);

    // The menu readout behind the caution mark. The mark is a symbol and cannot
    // say which state it means, so the distinction between a full store, one
    // that has begun forgetting, and one that has stopped saving lives in the
    // value row - the row that survives larger text.
    char value[STAT_TEXT_SIZE] = {};
    char hint[STAT_TEXT_SIZE] = {};
    // A young store floors to 0%, which used to read as "not measured" on
    // nearly every cube. It is measured; it is under one percent.
    storageMenuLines(true, 8192, 917504, false, false, "", false, value, sizeof(value),
                     hint, sizeof(hint));
    assert(strcmp(value, "Under 1% full") == 0);
    assert(strcmp(hint, "888 KB free") == 0);
    storageMenuLines(true, 770704, 917504, false, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "143 KB free") == 0);
    // Unreadable is not empty, and says where to look.
    storageMenuLines(false, 0, 0, false, false, "", false, value, sizeof(value), hint,
                     sizeof(hint));
    assert(strcmp(value, "Cannot be read") == 0);
    assert(strcmp(hint, "See Device page") == 0);
    storageMenuLines(true, 0, 0, false, false, "", false, value, sizeof(value), hint,
                     sizeof(hint));
    assert(strcmp(value, "Cannot be read") == 0);
    // Stopped saving: the second row says so at standard size, and under
    // larger text, which has no second row, the value carries it.
    storageMenuLines(true, 1000000, 917504, false, true, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full") == 0);
    assert(strcmp(hint, "Not saving sessions") == 0);
    storageMenuLines(true, 1000000, 917504, true, true, "3 Mar", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full, not saving") == 0);
    // The widest folded form, which is the one that has to survive the buffer.
    storageMenuLines(true, 917504, 917504, true, false, "", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "100% full, oldest deleted") == 0);
    assert(strlen(value) < STAT_TEXT_SIZE);
    // Folding adds nothing to a store with no state to report.
    storageMenuLines(true, 8192, 917504, false, false, "", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "Under 1% full") == 0);
    // Over-reported use must not wrap the free figure round to gigabytes.
    storageMenuLines(true, 1000000, 917504, false, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "0 KB free") == 0);
    // A larger partition reads in megabytes, floored to the tenth.
    char text[STAT_TEXT_SIZE] = {};
    storageFreeText(1048575, text, sizeof(text));
    assert(strcmp(text, "1023 KB free") == 0);
    storageFreeText(1048576, text, sizeof(text));
    assert(strcmp(text, "1.0 MB free") == 0);
    storageFreeText(1572864, text, sizeof(text));
    assert(strcmp(text, "1.5 MB free") == 0);
  }

  // The streak window is no longer tied to a retention period, so a streak may
  // now run past the ninety days the prune used to allow. The window is the
  // only bound left.
  {
    static uint32_t days[STREAK_WINDOW_DAYS];
    for (uint16_t i = 0; i < STREAK_WINDOW_DAYS; ++i) days[i] = 3600;
    assert(streakLength(days, STREAK_WINDOW_DAYS) == STREAK_WINDOW_DAYS);
    assert(STREAK_WINDOW_DAYS > 365);
    // A day under the floor still ends it, wherever it falls.
    days[120] = STREAK_MIN_SECONDS - 1;
    assert(streakLength(days, STREAK_WINDOW_DAYS) == 120);
  }

  // Framing records out of an import upload. Driven at every chunk size from 1
  // byte upwards, because the boundary is the whole risk: the browser splits
  // the file wherever it likes, and a split inside a quoted activity name is
  // the case that would survive every hand test and fail on a real export.
  {
    // Records the framer must survive: a brace and a quote inside an owner's
    // own activity name, an escaped backslash immediately before a quote (so
    // the quote really does close the string), and the export's own wrapping.
    const char* records[] = {
        "{\"v\":2,\"name\":\"Deep work\",\"crc\":\"AAAAAAAA\"}",
        "{\"v\":2,\"name\":\"{not structure}\",\"crc\":\"BBBBBBBB\"}",
        "{\"v\":2,\"name\":\"say \\\"hi\\\"\",\"crc\":\"CCCCCCCC\"}",
        "{\"v\":2,\"name\":\"back\\\\\",\"crc\":\"DDDDDDDD\"}",
    };
    const size_t recordCount = sizeof(records) / sizeof(records[0]);

    // The stream as handleJsonExport writes it: one line, no newlines.
    std::string stream = "[";
    for (size_t i = 0; i < recordCount; ++i) {
      if (i) stream += ",";
      stream += records[i];
    }
    stream += "]";

    for (size_t chunk = 1; chunk <= stream.size(); ++chunk) {
      JsonObjectFramer framer;
      std::vector<std::string> found;
      std::string buffer;
      for (size_t at = 0; at < stream.size(); at += chunk) {
        const std::string piece = stream.substr(at, chunk);
        for (char c : piece) {
          switch (framer.feed(c)) {
            case FrameStep::Skip:
              break;
            case FrameStep::Begin:
              buffer = std::string(1, c);
              break;
            case FrameStep::Inside:
              buffer += c;
              break;
            case FrameStep::End:
              buffer += c;
              found.push_back(buffer);
              buffer.clear();
              break;
          }
        }
      }
      assert(found.size() == recordCount);
      for (size_t i = 0; i < recordCount; ++i) {
        assert(found[i] == records[i]);
      }
      // Nothing left half-read: every record the stream contained came out.
      assert(buffer.empty());
    }

    // Newline-delimited input has to frame identically - the store's own file
    // format is one record per line, and an owner may well hand that back.
    {
      JsonObjectFramer framer;
      int complete = 0;
      std::string lines;
      for (size_t i = 0; i < recordCount; ++i) {
        lines += records[i];
        lines += "\r\n";
      }
      for (char c : lines) {
        if (framer.feed(c) == FrameStep::End) ++complete;
      }
      assert(complete == static_cast<int>(recordCount));
    }

    // A record that never closes leaves the framer inside it rather than
    // emitting a truncated one. Connectivity's caller is what bounds the
    // buffer; the framer's job is only to never claim a record it did not see
    // the end of.
    {
      JsonObjectFramer framer;
      int complete = 0;
      for (char c : std::string("{\"v\":2,\"name\":\"unclosed")) {
        if (framer.feed(c) == FrameStep::End) ++complete;
      }
      assert(complete == 0);
      assert(framer.depth == 1);
      assert(framer.inString);
      // And reset really does clear it, so the next upload starts clean rather
      // than inheriting the last one's half-record.
      framer.reset();
      assert(framer.depth == 0 && !framer.inString && !framer.escaped);
    }

    // A brace outside any record is structure, not the start of one - so the
    // framer must not be fooled into opening a record by the export's brackets
    // or by trailing whitespace.
    {
      JsonObjectFramer framer;
      int complete = 0;
      for (char c : std::string("[ , \r\n ]")) {
        if (framer.feed(c) != FrameStep::Skip) ++complete;
      }
      assert(complete == 0);
    }
  }

  // ---- Batch B: history and export ------------------------------------------

  // D1. Hours to four places, rounded once per row from exact seconds. A
  // 25-minute Pomodoro used to export as 0.42 h, so a hundred of them summed to
  // 42.00 h against 41.67 h worked; at four places the drift over a hundred
  // rows stays under twenty seconds.
  {
    char text[24] = {};
    fixed4Text(1500, 3600, text, sizeof(text));
    assert(strcmp(text, "0.4167") == 0);
    fixed4Text(1500, 60, text, sizeof(text));
    assert(strcmp(text, "25.0000") == 0);
    fixed4Text(0, 3600, text, sizeof(text));
    assert(strcmp(text, "0.0000") == 0);
    fixed4Text(1, 3600, text, sizeof(text));
    assert(strcmp(text, "0.0003") == 0);
    fixed4Text(90061, 3600, text, sizeof(text));
    assert(strcmp(text, "25.0169") == 0);
    fixed4Text(59, 60, text, sizeof(text));
    assert(strcmp(text, "0.9833") == 0);
    double rowSum = 0.0;
    for (int i = 0; i < 100; ++i) {
      fixed4Text(1500, 3600, text, sizeof(text));
      rowSum += atof(text);
    }
    assert(fabs(rowSum - 100.0 * 1500.0 / 3600.0) < 0.01);
    // A zero unit cannot divide.
    fixed4Text(1500, 0, text, sizeof(text));
    assert(strcmp(text, "0.0000") == 0);
  }

  // D3, D4. The words a record carries for what kind of timer it was and how
  // it closed. An extension is its own mode so nothing tallies it as a
  // Pomodoro; owner choices read "ended" and "kept", never "interrupted".
  {
    assert(strcmp(timerModeName(true, true), "extension") == 0);
    assert(strcmp(timerModeName(true, false), "pomodoro") == 0);
    assert(strcmp(timerModeName(false, false), "open") == 0);
    assert(countsAsPomodoro("work", "pomodoro"));
    assert(!countsAsPomodoro("work", "extension"));
    assert(!countsAsPomodoro("break", "pomodoro"));
    assert(strcmp(timerOutcomeName(TimerOutcome::Completed), "completed") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Switched), "switched") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Ended), "ended") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Kept), "kept") == 0);
    assert(strcmp(timerOutcomeName(TimerOutcome::Interrupted), "interrupted") == 0);
    // The reader for lines written before version 3. An open timer the owner
    // ended was written "completed" then; it means "ended" now. Everything
    // else an old line says is kept as written, because nothing on it tells
    // an extension or a kept overtime apart from what it was filed as.
    assert(strcmp(recordStatusName(2, "open", "completed"), "ended") == 0);
    assert(strcmp(recordStatusName(2, "pomodoro", "completed"), "completed") == 0);
    assert(strcmp(recordStatusName(2, "open", "interrupted"), "interrupted") == 0);
    assert(strcmp(recordStatusName(0, "open", "completed"), "ended") == 0);
    assert(strcmp(recordStatusName(3, "open", "completed"), "completed") == 0);
    assert(strcmp(recordStatusName(3, "open", "kept"), "kept") == 0);
  }

  // D8. The offset column, and names that are never cut inside a character.
  {
    char text[12] = {};
    utcOffsetText(60, text, sizeof(text));
    assert(strcmp(text, "+01:00") == 0);
    utcOffsetText(-210, text, sizeof(text));
    assert(strcmp(text, "-03:30") == 0);
    utcOffsetText(345, text, sizeof(text));
    assert(strcmp(text, "+05:45") == 0);
    utcOffsetText(0, text, sizeof(text));
    assert(strcmp(text, "+00:00") == 0);
    // A corrupt record's figure is held to two hour digits, and the most
    // negative int32 neither overflows nor overruns the buffer.
    utcOffsetText(100000, text, sizeof(text));
    assert(strcmp(text, "+99:59") == 0);
    utcOffsetText(INT32_MIN, text, sizeof(text));
    assert(strcmp(text, "-99:59") == 0);
    assert(utcOffsetMinutesFor(1000 + 3600, 1000) == 60);
    assert(utcOffsetMinutesFor(1000 - 12600, 1000) == -210);

    // 23 ASCII bytes and then a two-byte e-acute: the old strlcpy kept the
    // first byte of the pair, leaving an invalid sequence at the end of every
    // export of the name.
    const char* name = "Client Aaaaaaaaaaaaaaaa\xC3\xA9t";
    assert(strlen(name) == 26);
    char copy[25] = {};
    utf8Copy(copy, name, sizeof(copy));
    assert(strlen(copy) == 23);
    assert(strcmp(copy, "Client Aaaaaaaaaaaaaaaa") == 0);
    // A whole character that fits is kept.
    utf8Copy(copy, "Caf\xC3\xA9", sizeof(copy));
    assert(strcmp(copy, "Caf\xC3\xA9") == 0);
    // A four-byte character straddling the limit goes as a whole.
    utf8Copy(copy, "aaaaaaaaaaaaaaaaaaaaaa\xF0\x9F\x8D\x85", sizeof(copy));
    assert(strlen(copy) == 22);
    assert(utf8FitLength("abc", 2) == 2);
    assert(utf8FitLength("", 5) == 0);
  }

  // D11, item 17. A timer's minutes split across local midnight, so work done
  // after midnight counts towards the new day and the streak.
  {
    const int64_t day = 20000;  // An arbitrary local day number.
    const int64_t midnight = day * 86400;
    assert(localDayOf(midnight) == day);
    assert(localDayOf(midnight - 1) == day - 1);
    assert(localDayOf(-1) == -1);
    // 23:40 plus 25 minutes: twenty before midnight, five after.
    struct Share { int32_t day; uint32_t seconds; };
    std::vector<Share> shares;
    forEachLocalDayShare(midnight - 1200, 1500, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 2);
    assert(shares[0].day == day - 1 && shares[0].seconds == 1200);
    assert(shares[1].day == day && shares[1].seconds == 300);
    // Inside one day, one share.
    shares.clear();
    forEachLocalDayShare(midnight + 3600, 1500, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 1 && shares[0].seconds == 1500);
    // A long open timer can span more than one midnight.
    shares.clear();
    forEachLocalDayShare(midnight - 60, 2 * 86400, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.size() == 3);
    assert(shares[0].seconds == 60 && shares[1].seconds == 86400 &&
           shares[2].seconds == 86400 - 60);
    // Nothing tracked, nothing shared.
    shares.clear();
    forEachLocalDayShare(midnight, 0, [&](int32_t d, uint32_t s) {
      shares.push_back({d, s});
    });
    assert(shares.empty());
    // The dashboard's today: the part of a timer at or after a moment.
    assert(secondsAtOrAfter(1000, 500, 1200) == 300);
    assert(secondsAtOrAfter(1000, 500, 900) == 500);
    assert(secondsAtOrAfter(1000, 500, 1600) == 0);
  }

  // D12. The export mark is a position in the store rather than the newest
  // start time, so a record written while the clock was unset is behind the
  // mark once it has been exported, instead of "added since" for ever.
  {
    ExportMark mark{};
    assert(parseExportMark("P 3 1200 1767225600", mark));
    assert(mark.positional && mark.segment == 3 && mark.offset == 1200 &&
           mark.takenAt == 1767225600);
    char text[48] = {};
    exportMarkText(mark, text, sizeof(text));
    assert(strcmp(text, "P 3 1200 1767225600") == 0);
    assert(!afterExportMark(mark, 2, 99999));
    assert(!afterExportMark(mark, 3, 1199));
    assert(afterExportMark(mark, 3, 1200));
    assert(afterExportMark(mark, 4, 0));
    // The old mark was a bare start time. Read, never rewritten, until the
    // next export replaces it.
    ExportMark legacy{};
    assert(parseExportMark("1767225600", legacy));
    assert(!legacy.positional && legacy.legacyThrough == 1767225600);
    assert(!parseExportMark("", legacy));
    assert(!parseExportMark("P x", legacy));
  }

  // D9, item 21. A recovered timer that is already the newest record is not
  // written a second time.
  {
    assert(recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 2, 1000, 1500));
    assert(recoveredTimerAlreadyRecorded(7, 2, 1000, 1440, 7, 2, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 8, 2, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 3, 1000, 1500));
    assert(!recoveredTimerAlreadyRecorded(7, 2, 1000, 1500, 7, 2, 2000, 1500));
    // The checkpoint ran on past what the record holds: a different, later
    // timer on the same side with the clock unset.
    assert(!recoveredTimerAlreadyRecorded(7, 2, 0, 1600, 7, 2, 0, 1500));
  }

  // Item 4. The per-day, per-activity summary, keyed by name AND side so a
  // renamed side keeps its old client's hours apart.
  {
    struct Row { int32_t day; uint8_t side; std::string name; uint32_t work;
                 uint16_t pomodoros; uint16_t extensions; uint16_t unconfirmed; };
    std::vector<Row> out;
    auto emit = [&](const DaySummaryRow& r) {
      out.push_back({r.day, r.side, r.name, r.workSeconds, r.pomodoros,
                     r.extensions, r.unconfirmed});
    };
    DaySummaryTable<4> table;
    table.add(10, 2, "Client A", 1500, true, false, false, 0, emit);
    table.add(10, 1, "Admin", 600, false, false, false, 0, emit);
    table.add(10, 2, "Client A", 300, false, true, false, 0, emit);
    table.add(10, 2, "Client B", 900, false, false, true, 0, emit);
    table.flushBefore(10, emit);
    assert(out.empty());
    table.add(11, 2, "Client B", 60, false, false, false, 0, emit);
    table.flushBefore(11, emit);
    // Day 10, side order, then the order the names were seen.
    assert(out.size() == 3);
    assert(out[0].side == 1 && out[0].name == "Admin" && out[0].work == 600);
    assert(out[1].name == "Client A" && out[1].work == 1800 &&
           out[1].pomodoros == 1 && out[1].extensions == 1);
    assert(out[2].name == "Client B" && out[2].unconfirmed == 1);
    // A full table makes room by emitting its oldest day rather than dropping.
    table.add(12, 1, "x", 1, false, false, false, 0, emit);
    table.add(12, 3, "y", 1, false, false, false, 0, emit);
    table.add(12, 4, "z", 1, false, false, false, 0, emit);
    table.add(13, 1, "x", 1, false, false, false, 0, emit);
    assert(out.size() == 4 && out[3].day == 11);
    table.flushAll(emit);
    assert(out.size() == 8 && out[7].day == 13);
  }

  // Batch I. A late record joins its day's row rather than starting a second
  // one. The store is replayed: once to find the late days, once to total
  // them, once to stream the rest, so no more than a few days are ever held.
  {
    struct Row { int32_t day; uint8_t side; std::string name; uint32_t work;
                 uint16_t timers; uint16_t pomodoros; uint16_t unconfirmed; };
    struct Share { int32_t day; uint8_t side; const char* name; uint32_t seconds;
                   bool pomodoro; bool unconfirmed; };
    auto run = [](const std::vector<Share>& shares, auto& work,
                  std::vector<Row>& out) {
      out.clear();
      int replays = 0;
      auto replay = [&](auto&& onShare) {
        ++replays;
        for (const Share& s : shares) {
          onShare(DaySummaryShare{s.day, s.side, s.name, s.seconds, s.pomodoro,
                                  false, s.unconfirmed, 0});
        }
      };
      buildDaySummary(work, replay, [&](const DaySummaryRow& r) {
        out.push_back({r.day, r.side, r.name, r.workSeconds, r.timers,
                       r.pomodoros, r.unconfirmed});
      });
      return replays;
    };
    auto sorted = [](const std::vector<Row>& rows) {
      for (size_t i = 1; i < rows.size(); ++i) {
        if (rows[i].day < rows[i - 1].day) return false;
      }
      return true;
    };
    auto unique = [](const std::vector<Row>& rows) {
      for (size_t i = 0; i < rows.size(); ++i) {
        for (size_t j = i + 1; j < rows.size(); ++j) {
          if (rows[i].day == rows[j].day && rows[i].side == rows[j].side &&
              rows[i].name == rows[j].name) {
            return false;
          }
        }
      }
      return true;
    };
    auto total = [](const std::vector<Row>& rows) {
      uint32_t sum = 0;
      for (const Row& r : rows) sum += r.work;
      return sum;
    };
    std::vector<Row> out;

    // In order: two passes, nothing held back.
    {
      DaySummaryWork<4, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 100, true, false}, {11, 1, "A", 200, false, false},
          {12, 2, "B", 300, false, false}};
      assert(run(shares, work, out) == 2);
      assert(out.size() == 3 && sorted(out) && unique(out));
    }
    // Day 10 arrives again after days 11 to 13 were written out.
    {
      DaySummaryWork<4, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 100, true, false}, {11, 1, "A", 200, false, false},
          {12, 1, "A", 300, false, false}, {13, 2, "B", 50, false, false},
          {10, 1, "A", 40, false, true},  {10, 2, "B", 10, false, false},
          {14, 1, "A", 5, false, false}};
      assert(run(shares, work, out) == 3);
      assert(out.size() == 6 && sorted(out) && unique(out));
      assert(out[0].day == 10 && out[0].side == 1 && out[0].work == 140 &&
             out[0].timers == 2 && out[0].pomodoros == 1 &&
             out[0].unconfirmed == 1);
      assert(out[1].day == 10 && out[1].side == 2 && out[1].work == 10);
      assert(out[2].day == 11 && out[5].day == 14);
      assert(total(out) == 705);
    }
    // A full table writes out its oldest day to make room; a later row for
    // that day is late too, and is caught the same way.
    {
      DaySummaryWork<2, 4> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 1, false, false}, {10, 2, "B", 2, false, false},
          {10, 3, "C", 4, false, false}, {10, 1, "A", 8, false, false},
          {11, 1, "A", 16, false, false}};
      run(shares, work, out);
      assert(out.size() == 4 && sorted(out) && unique(out));
      assert(out[0].day == 10 && out[0].name == "A" && out[0].work == 9);
      assert(total(out) == 31);
    }
    // More late rows than can be held: that day repeats as before, and not a
    // second is lost.
    {
      DaySummaryWork<4, 2> work;
      const std::vector<Share> shares = {
          {10, 1, "A", 1, false, false}, {11, 1, "A", 2, false, false},
          {12, 1, "A", 4, false, false}, {13, 1, "A", 8, false, false},
          {10, 2, "B", 16, false, false}, {10, 3, "C", 32, false, false},
          {10, 4, "D", 64, false, false}};
      run(shares, work, out);
      assert(total(out) == 127);
    }
    // More late days than the list can name: the rest repeat, totals hold.
    {
      DaySummaryWork<4, 24> work;
      std::vector<Share> shares;
      for (int32_t day = 100; day < 140; ++day) shares.push_back({day, 1, "A", 1, false, false});
      for (int32_t day = 100; day < 140; ++day) shares.push_back({day, 1, "A", 1, false, false});
      run(shares, work, out);
      assert(total(out) == 80);
    }
  }

  // Batch I. A record's end is shown in the zone the end fell in. Version 4
  // writes "tzEnd" when that differs from the start's; an older zoned line is
  // read through the zone installed now, but only if that zone agrees with
  // the line about the start - otherwise the start's offset is all there is.
  {
    static_assert(HISTORY_RECORD_VERSION >= 4, "tzEnd is version 4");
    // London, a timer across the October change: started in BST, ended in GMT.
    static_assert(endOffsetMinutes(60, 60, 0) == 0, "follows the installed zone");
    // Written in Tokyo, read in London: the installed zone says nothing.
    static_assert(endOffsetMinutes(540, 60, 0) == 540, "keeps the start's");
    // A version 4 line with tzEnd says it outright.
    static_assert(recordEndOffset(4, true, 60, true, 0, 0, 0) == 0, "");
    // A version 4 line without it ended in the start's zone, whatever is
    // installed now.
    static_assert(recordEndOffset(4, true, 60, false, 0, 60, 0) == 60, "");
    // A version 3 line is derived.
    static_assert(recordEndOffset(3, true, 60, false, 0, 60, 0) == 0, "");
    static_assert(recordEndOffset(3, true, 540, false, 0, 60, 0) == 540, "");
    // A line with no zone at all is shown in the zone installed now.
    static_assert(recordEndOffset(2, false, 0, false, 0, 60, 0) == 0, "");
  }

  // D10. Chart series keyed by side and name.
  {
    SeriesKey keys[3] = {};
    uint8_t count = 0;
    assert(seriesSlot(keys, 3, count, 2, "Client A") == 0);
    assert(seriesSlot(keys, 3, count, 2, "Client B") == 1);
    assert(seriesSlot(keys, 3, count, 2, "Client A") == 0);
    assert(seriesSlot(keys, 3, count, 1, "Admin") == 2);
    assert(count == 3);
    // Full: a new name folds into its side's first series, which says so.
    assert(seriesSlot(keys, 3, count, 2, "Client C") == 0);
    assert(keys[0].merged);
    // Full, with nothing on that side: not drawn rather than drawn wrongly.
    assert(seriesSlot(keys, 3, count, 4, "Reading") == SERIES_NONE);
  }

  // Item 12. After a trim the menu says how far back history goes, on the
  // second row; without a date, only that the oldest have gone.
  {
    char value[STAT_TEXT_SIZE] = {};
    char hint[STAT_TEXT_SIZE] = {};
    storageMenuLines(true, 770704, 917504, true, false, "3 Mar", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "Kept from 3 Mar") == 0);
    storageMenuLines(true, 770704, 917504, true, false, "", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "Oldest deleted") == 0);
    storageMenuLines(true, 770704, 917504, true, false, nullptr, false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(hint, "Oldest deleted") == 0);
    storageMenuLines(true, 770704, 917504, true, false, "3 Mar", true, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full, oldest deleted") == 0);
    // A date is only offered once something has been deleted.
    storageMenuLines(true, 770704, 917504, false, false, "3 Mar", false, value,
                     sizeof(value), hint, sizeof(hint));
    assert(strcmp(value, "84% full") == 0);
    assert(strcmp(hint, "143 KB free") == 0);
  }

  // History segments are sealed inside twelve LittleFS blocks, whatever line
  // crosses the threshold. At 48 KB exactly every segment spilled a few
  // hundred bytes into a thirteenth block, which the partition paid for whole.
  {
    const uint32_t capacity = littlefsFileCapacity(HISTORY_SEGMENT_BLOCKS,
                                                   LITTLEFS_BLOCK_BYTES);
    assert(capacity == 49076);
    // The old threshold could not fit: its crossing line always overflowed.
    assert(48u * 1024u > capacity);
    // A sealed segment is threshold - 1 plus one line at the most.
    for (uint32_t line : {139u, 222u, 237u, HISTORY_LINE_MAX_BYTES}) {
      uint32_t size = 0;
      while (size < HISTORY_SEGMENT_BYTES) size += line;
      assert(size <= capacity);
    }
    // The longest note the cube can write, with the store's checksum and both
    // line endings, stays inside the bound the threshold leaves.
    std::string longNote(HISTORY_NOTE_MAX_CHARS, '"');
    HistoryAmendment note;
    note.kind = HistoryRecordKind::Note;
    note.segBack = 65535;
    note.offset = UINT32_MAX;
    note.target = UINT32_MAX;
    note.sessionId = UINT32_MAX;
    char payload[HISTORY_AMENDMENT_PAYLOAD_MAX];
    const size_t length = formatHistoryAmendment(note, longNote.c_str(), payload,
                                                 sizeof(payload));
    assert(length > HISTORY_NOTE_MAX_CHARS);
    assert(length + 17 + 4 <= HISTORY_LINE_MAX_BYTES);
  }
}
