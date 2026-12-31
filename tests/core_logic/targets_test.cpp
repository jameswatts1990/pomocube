// Host tests for CoreTargets.h and the rest-day streak in CoreHistory.h and
// CoreMarks.h (ROADMAP_V2.md C, release 1.7). Called from main() in
// ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <memory>

#include "../core_logic_test.h"

namespace {

// Weekdays in struct tm's numbering, for readability.
constexpr uint8_t SUN = 0, MON = 1, TUE = 2, WED = 3, THU = 4, FRI = 5, SAT = 6;
constexpr uint8_t WEEKEND = static_cast<uint8_t>((1U << SAT) | (1U << SUN));

void testCivilDates() {
  const int32_t days[] = {civilDayNumber(1970, 1, 1), civilDayNumber(2000, 2, 29),
                          civilDayNumber(2026, 12, 31), civilDayNumber(2027, 1, 1),
                          civilDayNumber(2028, 3, 1), civilDayNumber(1969, 12, 31)};
  const int32_t want[][3] = {{1970, 1, 1}, {2000, 2, 29}, {2026, 12, 31},
                             {2027, 1, 1}, {2028, 3, 1}, {1969, 12, 31}};
  for (uint8_t i = 0; i < 6; ++i) {
    const CivilDate date = civilDateOf(days[i]);
    assert(date.year == want[i][0] && date.month == want[i][1] && date.day == want[i][2]);
  }
  for (int32_t day = civilDayNumber(2024, 1, 1); day < civilDayNumber(2029, 1, 1); ++day) {
    const CivilDate date = civilDateOf(day);
    assert(civilDayNumber(date.year, date.month, date.day) == day);
  }
  assert(weekdayOfCivilDay(civilDayNumber(2026, 12, 31)) == THU);
}

void testRestDays() {
  assert(restDayOn(WEEKEND, SAT) && restDayOn(WEEKEND, SUN));
  assert(!restDayOn(WEEKEND, MON) && !restDayOn(WEEKEND, 7));
  assert(weekdayBefore(MON, 1) == SUN && weekdayBefore(MON, 2) == SAT);
  assert(weekdayBefore(SUN, 7) == SUN && weekdayBefore(WED, 10) == SUN);
  RestDays rest{WEEKEND, MON};
  assert(!rest.at(0) && rest.at(1) && rest.at(2) && !rest.at(3));
  assert(rest.at(8) && rest.at(9));
  RestDays none{};
  assert(!none.at(1));
}

void testStreakAcrossWeekend() {
  // Today is Monday; Saturday and Sunday are rest days with nothing on them.
  // Monday, then Friday, Thursday, Wednesday back: four working days running.
  const uint32_t days[] = {1800, 0, 0, 3600, 3600, 3600, 0, 0, 0};
  const RestDays weekend{WEEKEND, MON};
  assert(streakLength(days, 9, weekend) == 4);
  // Under the old rule the empty Sunday ends it at Monday alone.
  assert(streakLength(days, 9) == 1);
  // Monday morning before any work: the run still stands from Friday back,
  // across the weekend - "no streak" before the first Pomodoro was the bug the
  // yesterday rule exists for, and a weekend must not bring it back.
  uint32_t morning[9];
  memcpy(morning, days, sizeof(morning));
  morning[0] = 0;
  assert(streakLength(morning, 9, weekend) == 3);
  // Work on a rest day counts towards the streak.
  uint32_t saturday[9];
  memcpy(saturday, days, sizeof(saturday));
  saturday[2] = 600;
  assert(streakLength(saturday, 9, weekend) == 5);
  // A working day missed still breaks it: Tuesday last week was empty.
  const uint32_t broken[] = {1800, 0, 0, 3600, 0, 3600, 3600};
  assert(streakLength(broken, 7, weekend) == 2);
  // Below the floor on a rest day is no work: stepped over, not counted.
  uint32_t brief[9];
  memcpy(brief, days, sizeof(brief));
  brief[1] = STREAK_MIN_SECONDS - 1;
  assert(streakLength(brief, 9, weekend) == 4);
  // Every day a rest day and nothing worked: no streak, and the walk ends.
  const uint32_t idle[14] = {};
  assert(streakLength(idle, 14, RestDays{REST_DAY_MASK_ALL, MON}) == 0);
}

void testLongestStreakWithRest() {
  // Back from today (Monday): Mon, [Sun, Sat rest], Fri, Thu, [Wed missed],
  // Tue, Mon, [Sun, Sat rest], Fri, Thu, Wed.
  const uint32_t days[] = {60, 0, 0, 60, 60, 0, 60, 60, 0, 0, 60, 60, 60};
  const RestDays weekend{WEEKEND, MON};
  assert(longestStreak(days, 13, weekend) == 5);
  assert(longestStreak(days, 13) == 3);
  assert(longestStreak(days, 13, RestDays{}) == 3);
}

void testRecentDays() {
  // Monday with a weekend of rest: today and Friday back to Tuesday worked.
  const uint32_t days[] = {900, 0, 0, 900, 900, 900, 900, 900};
  RecentDays recent = recentFocusDays(days, 8, RestDays{WEEKEND, MON});
  assert(recent.worked == 5 && recent.window == 5);
  // Today is not a rest day, so it is in the window before any work.
  const uint32_t monday[] = {0, 0, 0, 900, 900, 900, 900};
  recent = recentFocusDays(monday, 7, RestDays{WEEKEND, MON});
  assert(recent.worked == 4 && recent.window == 5);
  // Work on Saturday puts Saturday back in both figures.
  const uint32_t saturday[] = {0, 0, 900, 900, 900, 900, 900};
  recent = recentFocusDays(saturday, 7, RestDays{WEEKEND, MON});
  assert(recent.worked == 5 && recent.window == 6);
  // No rest days: the old figure exactly.
  recent = recentFocusDays(days, 8, RestDays{});
  assert(recent.worked == daysWithFocus(days, 8) && recent.window == 7);

  char text[STAT_TEXT_SIZE];
  focusStreakText(2, 4, text, sizeof(text), 5);
  assert(strcmp(text, "4 of last 5 days") == 0);
  focusStreakText(2, 4, text, sizeof(text));
  assert(strcmp(text, "4 of last 7 days") == 0);
  focusStreakText(0, 0, text, sizeof(text), 0);
  assert(strcmp(text, "No focus this week") == 0);
  focusStreakText(5, 4, text, sizeof(text), 5);
  assert(strcmp(text, "5 day streak") == 0);
}

void testRestDayText() {
  char value[TODAY_TEXT_SIZE], hint[TODAY_TEXT_SIZE];
  todayMenuText(DayRing{}, 95 * 60, value, sizeof(value), hint, sizeof(hint), true);
  assert(strcmp(value, "1h 35m today") == 0 && strcmp(hint, "Rest day") == 0);
  todayMenuText(DayRing{}, 0, value, sizeof(value), hint, sizeof(hint));
  assert(strcmp(hint, "No daily targets") == 0);
  todaySideText(30 * 60, 60, true, value, sizeof(value), hint, sizeof(hint), true);
  assert(strcmp(value, "30m today") == 0 && strcmp(hint, "Rest day") == 0);
  todaySideText(30 * 60, 60, true, value, sizeof(value), hint, sizeof(hint));
  assert(strcmp(value, "30m of 1h") == 0);
  assert(dailyCountedOn(0x0F, WEEKEND, SAT) == 0);
  assert(dailyCountedOn(0x0F, WEEKEND, FRI) == 0x0F);
}

void testLastWeekTally() {
  // Wednesday on a Monday week: weekBack is 2. Back 3 is last Sunday, the last
  // day of last week; back 9 is last Monday, its first.
  SideWorkTally tally;
  tallySideWork(tally, 1, 0, 2, 100);
  tallySideWork(tally, 1, 2, 2, 50);
  tallySideWork(tally, 2, 3, 2, 70);
  tallySideWork(tally, 3, 9, 2, 30);
  tallySideWork(tally, 3, 10, 2, 999);  // the week before that: in neither
  assert(tally.today[0] == 100 && tally.week[0] == 150);
  assert(tally.week[1] == 0 && tally.lastWeek[6][1] == 70);
  assert(tally.lastWeek[0][2] == 30);
  uint32_t all = 0;
  for (uint8_t d = 0; d < 7; ++d) {
    for (uint8_t s = 0; s < 4; ++s) all += tally.lastWeek[d][s];
  }
  assert(all == 100);
}

void testWeeklyTargets() {
  assert(weeklyTargetCounted(true, 0x02, 2));
  assert(!weeklyTargetCounted(true, 0x02, 1));
  assert(!weeklyTargetCounted(false, 0x02, 2));
  assert(!weeklyTargetCounted(true, 0x0F, 5));
  assert(targetPercent(0, 120) == 0);
  assert(targetPercent(59 * 60, 60) == 98);
  assert(targetPercent(119 * 60 + 59, 120) == 99);
  assert(targetPercent(120 * 60, 120) == 100);
  assert(targetPercent(500 * 60, 120) == 100);
  assert(targetPercent(500, 0) == 0);
}

void testDayShade() {
  const uint16_t targets[4] = {60, 120, 30, 30};
  // Sides 1 and 2 counted: 180 minutes between them.
  uint32_t seconds[4] = {0, 0, 0, 0};
  DayShade shade = dayShade(seconds, targets, 0x03, WEEKEND, MON);
  assert(shade.level == 0 && shade.side == 0 && shade.targeted && !shade.rest);
  seconds[1] = 30 * 60;  // 30 of 180
  shade = dayShade(seconds, targets, 0x03, WEEKEND, MON);
  assert(shade.level == 1 && shade.side == 2);
  seconds[0] = 90 * 60;  // side 1 over its 60: counts 60, so 90 of 180
  shade = dayShade(seconds, targets, 0x03, WEEKEND, MON);
  assert(shade.level == 2 && shade.side == 1);
  seconds[1] = 60 * 60;  // 120 of 180: two thirds exactly
  shade = dayShade(seconds, targets, 0x03, WEEKEND, MON);
  assert(shade.level == 3);
  seconds[1] = 120 * 60;
  shade = dayShade(seconds, targets, 0x03, WEEKEND, MON);
  assert(shade.level == 4);
  // A side not counted adds nothing to the share, however long it ran.
  const uint32_t uncounted[4] = {0, 0, 600 * 60, 0};
  shade = dayShade(uncounted, targets, 0x03, WEEKEND, TUE);
  assert(shade.level == 1 && shade.side == 3);
  // A rest day has no target: work on it is shaded half way, and marked.
  shade = dayShade(seconds, targets, 0x03, WEEKEND, SAT);
  assert(shade.level == 2 && shade.rest && !shade.targeted);
  const uint32_t nothing[4] = {0, 0, 0, 0};
  shade = dayShade(nothing, targets, 0x03, WEEKEND, SUN);
  assert(shade.level == 0 && shade.rest);
  // No side counted at all reads as a day with no target.
  shade = dayShade(seconds, targets, 0, 0, WED);
  assert(shade.level == 2 && !shade.targeted && !shade.rest);
}

void testYearScan() {
  const int32_t today = civilDayNumber(2026, 12, 31);  // a Thursday
  std::unique_ptr<YearScan> scan(new YearScan());
  yearScanBegin(*scan, today, THU, WEEK_START_MONDAY);
  assert(scan->weekBack == 3);
  // The first cell is a Monday, 52 weeks before this week's Monday.
  assert(scan->firstDay == civilDayNumber(2026, 12, 28) - 52 * 7);
  assert(yearFirstDay(today, THU, WEEK_START_SUNDAY) ==
         civilDayNumber(2026, 12, 27) - 52 * 7);
  // A Pomodoro on side 2 at 09:30 today for 25 minutes, completed.
  const int64_t todayLocal = static_cast<int64_t>(today) * 86400;
  yearScanAdd(*scan, 2, todayLocal + 9 * 3600 + 1800, 1500, true, true);
  // A run across midnight from yesterday at 23:50, 20 minutes, stopped early.
  yearScanAdd(*scan, 2, todayLocal - 600, 1200, true, false);
  // Open work on side 1 three weeks ago at 14:00, for two hours.
  yearScanAdd(*scan, 1, todayLocal - 21 * 86400 + 14 * 3600, 7200, false, false);
  // Side 3 five weeks ago: in the year, outside the pattern window.
  yearScanAdd(*scan, 3, todayLocal - 35 * 86400 + 8 * 3600, 3600, true, true);
  // Long before the year began: only the oldest day notices it.
  yearScanAdd(*scan, 4, todayLocal - 500 * 86400, 3600, false, false);
  // Not a side.
  yearScanAdd(*scan, 5, todayLocal, 3600, false, false);

  const uint32_t* day = yearDay(*scan, today);
  assert(day && day[1] == 1500 + 600);
  assert(yearDay(*scan, today - 1)[1] == 600);
  assert(yearDay(*scan, today - 35)[2] == 3600);
  assert(yearDay(*scan, scan->firstDay - 1) == nullptr);
  assert(scan->oldestDay == today - 500);
  // The run across midnight is filed by its start: yesterday, inside the
  // window. Hours: 09:30-09:55 and 23:50-00:10 split across two hours.
  assert(scan->runs[1] == 2 && scan->runSeconds[1] == 2700);
  assert(scan->pomodoros[1] == 2 && scan->stoppedEarly[1] == 1);
  assert(scan->hourSeconds[1][9] == 1500);
  assert(scan->hourSeconds[1][23] == 600 && scan->hourSeconds[1][0] == 600);
  assert(scan->hourSeconds[0][14] == 3600 && scan->hourSeconds[0][15] == 3600);
  assert(scan->runs[2] == 0 && scan->pomodoros[2] == 0);

  const Patterns p = readPatterns(*scan);
  assert(p.ready);
  assert(p.seconds == 2700 + 7200);
  assert(p.peakHour == 14 && p.peakSeconds == 3600);
  // Side 2: 600 s before 01:00 of 2700 is not half; by 10:00 it is.
  assert(p.sides[1].halfBy == 10);
  assert(p.sides[0].halfBy == 15);
  assert(p.sides[1].averageRun == 1350);
  // Today and yesterday are both this week.
  assert(p.sides[1].thisWeek == 2700);
  // Side 1's two hours were three weeks ago on a Thursday, inside the same
  // days of the week: averaged over four weeks.
  assert(p.sides[0].thisWeek == 0 && p.sides[0].averageSoFar == 1800);
  assert(weekTrend(p.sides[0].thisWeek, p.sides[0].averageSoFar) == WeekTrend::Behind);
  assert(weekTrend(0, 0) == WeekTrend::None);
  assert(weekTrend(105, 100) == WeekTrend::Level);
  assert(weekTrend(111, 100) == WeekTrend::Ahead);

  // Under two weeks of history the card waits.
  std::unique_ptr<YearScan> young(new YearScan());
  yearScanBegin(*young, today, THU, WEEK_START_MONDAY);
  yearScanAdd(*young, 1, todayLocal - 13 * 86400, 600, false, false);
  assert(!readPatterns(*young).ready);
  yearScanAdd(*young, 1, todayLocal - 14 * 86400, 600, false, false);
  assert(readPatterns(*young).ready);
  std::unique_ptr<YearScan> empty(new YearScan());
  yearScanBegin(*empty, today, THU, WEEK_START_MONDAY);
  assert(!readPatterns(*empty).ready);
}

void testWeekReview() {
  // A Monday week with the weekend at rest. Side 1 has a daily target of 60;
  // side 2 a weekly one of 300; side 3 is enabled with neither; side 4 off.
  uint32_t days[7][4] = {};
  days[0][0] = 3600;  // Monday: target met
  days[1][0] = 1800;  // Tuesday: not
  days[2][0] = 3600;
  days[3][0] = 4000;
  days[4][1] = 18000;  // Friday: five hours on side 2
  days[5][0] = 600;    // Saturday: rest day, still worked
  const uint16_t daily[4] = {60, 60, 60, 60};
  const uint16_t weekly[4] = {300, 300, 300, 300};
  const WeekReview r = weekReview(days, MON, 0x07, daily, 0x01, weekly, 0x02, WEEKEND);
  assert(r.restDays == 2);
  assert(r.sides[0].shown && r.sides[0].daily && r.sides[0].daysTargeted == 5);
  assert(r.sides[0].daysMet == 3 && !r.sides[0].weekly);
  assert(r.sides[0].seconds == 3600 + 1800 + 3600 + 4000 + 600);
  assert(r.sides[1].weekly && r.sides[1].weeklyMet && r.sides[1].weeklyMinutes == 300);
  assert(!r.sides[1].daily);
  assert(r.sides[2].shown && !r.sides[2].daily && !r.sides[2].weekly);
  assert(!r.sides[3].shown);
  assert(r.bestDay == 4 && r.bestDaySeconds == 18000);
  assert(r.daysWorked == 6);
  assert(r.seconds == 13600 + 18000);
  const uint32_t none[7][4] = {};
  const WeekReview empty = weekReview(none, SUN, 0x0F, daily, 0x0F, weekly, 0, 0);
  assert(empty.bestDay == -1 && empty.seconds == 0 && empty.restDays == 0);
  assert(empty.sides[0].daysTargeted == 7 && empty.sides[0].daysMet == 0);

  assert(weekReviewDay(MON, WEEK_START_MONDAY) && !weekReviewDay(SUN, WEEK_START_MONDAY));
  assert(weekReviewDay(SUN, WEEK_START_SUNDAY) && !weekReviewDay(MON, WEEK_START_SUNDAY));

  MarkTally tally;
  tally.hourAt[0] = 1000;
  tally.hourAt[1] = 2000;
  tally.pomodoroAt[0] = 1500;
  tally.pomodoroAt[1] = 0;  // never crossed
  assert(marksEarnedBetween(tally, 1000, 2000) == 2);
  assert(marksEarnedBetween(tally, 0, 999) == 0);
  assert(marksEarnedBetween(tally, 0, 5000) == 3);
}

}  // namespace

void testTargets() {
  testCivilDates();
  testRestDays();
  testStreakAcrossWeekend();
  testLongestStreakWithRest();
  testRecentDays();
  testRestDayText();
  testLastWeekTally();
  testWeeklyTargets();
  testDayShade();
  testYearScan();
  testWeekReview();
  printf("targets: ok\n");
}
