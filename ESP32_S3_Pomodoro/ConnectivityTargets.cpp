// Time and targets (ROADMAP_V2.md C, release 1.7): the pieces of Today and
// History built on the rest days and the weekly targets - the week tile's
// rings, the weekly review, the year at a glance and the patterns card.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses. The arithmetic is in
// CoreTargets.h, with host tests; these only write it out. Built with +=
// throughout (CLAUDE.md, operator+).

#include "Connectivity.h"
#include "Theme.h"

#include <time.h>

namespace {

// Minutes as the glass writes a span: "45m", "2h", "3h 10m".
String spanText(uint64_t seconds) {
  char text[16] = {};
  minutesSpanText(static_cast<uint32_t>(seconds / 60ULL), text, sizeof(text));
  return String(text);
}

String civilDayText(int32_t day, const TimeLocale& locale, DateStyle style) {
  const CivilDate date = civilDateOf(day);
  char text[24] = {};
  formatDate(date.year, date.month, date.day, weekdayOfCivilDay(day), locale.dateOrder,
             style, text, sizeof(text));
  return String(text);
}

String hourText(uint8_t hour, const TimeLocale& locale) {
  char text[12] = {};
  formatClock(static_cast<uint8_t>(hour % 24), 0, locale.clockFormat, text, sizeof(text));
  return String(text);
}

// YYYY-MM-DD, as History's ?day= and an <input type=date> read it.
String isoDay(int32_t day) {
  const CivilDate date = civilDateOf(day);
  char text[12] = {};
  snprintf(text, sizeof(text), "%04ld-%02u-%02u", static_cast<long>(date.year),
           static_cast<unsigned>(date.month), static_cast<unsigned>(date.day));
  return String(text);
}

}  // namespace

// The daily targets as they are set now, for the year and the review.
void Connectivity::dailyTargets(uint16_t minutes[4], uint8_t& counted) const {
  const DeviceConfig& c = config_->data();
  counted = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    minutes[i] = c.activities[i].dailyTargetMinutes;
    if (dailyTargetCounted(c.activities[i].enabled, c.dailyTargetOffMask, i + 1)) {
      counted = static_cast<uint8_t>(counted | (1U << i));
    }
  }
}

String Connectivity::sideName(uint8_t side) const {
  const DeviceConfig& c = config_->data();
  if (side < 1 || side > 4) return String();
  if (c.activities[side - 1].name[0] == '\0') {
    String fallback = "Side ";
    fallback += String(side);
    return fallback;
  }
  return htmlEscape(c.activities[side - 1].name);
}

// The week tile's weekly targets (C2): a small ring per side whose weekly
// target is on, filled by this week's work. Each carries data-ring, as the day's
// rings do, so the dashboard script adds the running timer between polls - the
// part of it since midnight, which is this week's too. Empty with no weekly
// target on, and the tile reads as it always did.
String Connectivity::weekRingsHtml(const uint32_t weekSeconds[4], uint8_t liveSide,
                                   uint32_t liveSeconds) const {
  const DeviceConfig& c = config_->data();
  String rings;
  for (uint8_t side = 1; side <= 4; ++side) {
    const ActivityConfig& a = c.activities[side - 1];
    if (!weeklyTargetCounted(a.enabled, c.ext.weeklyTargetOnMask, side)) continue;
    const uint16_t target = c.ext.weeklyTargetMinutes[side - 1];
    const uint32_t closed = weekSeconds[side - 1];
    const uint64_t total = static_cast<uint64_t>(closed) + (liveSide == side ? liveSeconds : 0);
    const uint8_t percent = targetPercent(total, target);
    const uint32_t minutes = static_cast<uint32_t>(total / 60ULL);
    rings += "<div class='week-ring' data-ring='side' data-side='";
    rings += String(side);
    rings += "' data-target='";
    rings += String(target);
    rings += "' data-base='";
    rings += String(closed);
    rings += "'><div class='rhythm-dial week-dial' style='--side-accent:";
    rings += colourHex(a.colour);
    rings += ";--fill:";
    rings += String(static_cast<uint32_t>(percent) * 36U / 10U);
    rings += "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='";
    rings += String(percent);
    rings += "' aria-valuetext='";
    rings += String(minutes);
    rings += " of ";
    rings += String(target);
    rings += " minutes' aria-label='";
    rings += sideName(side);
    rings += ", this week against a weekly target of ";
    rings += spanText(static_cast<uint64_t>(target) * 60ULL);
    rings += "'><span class='rhythm-pct'>";
    rings += String(percent);
    rings += "<small>%</small></span></div><span>";
    rings += sideName(side);
    rings += "</span><span class='rhythm-figure'>";
    rings += String(minutes);
    rings += " / ";
    rings += String(target);
    rings += "m</span></div>";
  }
  if (rings.length() == 0) return rings;
  String out = "<div class='week-rings'>";
  out += rings;
  out += "</div>";
  return out;
}

// History's week table (C2): one small ring per side with a weekly target, for
// one week's work by side. The ink card's mark, with the figure beside it so
// the colour is never the only channel (DESIGN.md 4a).
String Connectivity::weeklyTargetCell(const uint32_t sideSeconds[4]) const {
  const DeviceConfig& c = config_->data();
  const float circumference = 2.0f * 3.14159265f * 7.0f;
  String out;
  for (uint8_t side = 1; side <= 4; ++side) {
    const ActivityConfig& a = c.activities[side - 1];
    if (!weeklyTargetCounted(a.enabled, c.ext.weeklyTargetOnMask, side)) continue;
    const uint16_t target = c.ext.weeklyTargetMinutes[side - 1];
    const uint8_t percent = targetPercent(sideSeconds[side - 1], target);
    if (out.length()) out += "<br>";
    out += "<svg class='mini-ring' viewBox='0 0 18 18' aria-hidden='true'>"
           "<circle cx='9' cy='9' r='7'/>";
    if (percent > 0) {
      out += "<circle class='mr-";
      out += String(side);
      out += "' cx='9' cy='9' r='7' stroke-dasharray='";
      out += String(circumference * percent / 100.0f, 1);
      out += " ";
      out += String(circumference, 1);
      out += "'/>";
    }
    out += "</svg>";
    out += sideName(side);
    out += " ";
    out += spanText(sideSeconds[side - 1]);
    out += " of ";
    out += spanText(static_cast<uint64_t>(target) * 60ULL);
  }
  return out;
}

// The weekly review (C5): a week in one card. On Today it is last week, on the
// first day of the owner's week; on the printed week it heads whichever week
// is printed. Sentences first, then each side against its daily and weekly
// targets, then the way to change them. Done hides Today's card until the next
// week, remembered in the browser (localStorage), never on the cube: the
// review is the browser's to have read.
String Connectivity::weekReviewHtml(const WeekReview& r, int32_t firstDay, uint16_t streak,
                                    uint8_t marks, bool printed) const {
  const DeviceConfig& c = config_->data();
  const TimeLocale locale = timeLocale();
  String out;
  out.reserve(2400);
  out += "<section class='week-review' id='week-review' aria-labelledby='week-review-title'";
  if (!printed) {
    out += " data-week='";
    out += String(firstDay);
    out += "'";
  }
  out += "><p class='eyebrow'>";
  out += printed ? "The week in one card" : "Last week";
  out += "</p><h2 id='week-review-title'>Week of ";
  out += civilDayText(firstDay, locale, DateStyle::Long);
  out += ".</h2><p>";
  if (r.seconds == 0) {
    out += "No tracked work this week.";
  } else {
    out += "<b>";
    out += spanText(r.seconds);
    out += "</b> of focus over ";
    out += String(r.daysWorked);
    out += r.daysWorked == 1 ? " day." : " days.";
    if (r.bestDay >= 0) {
      out += " Your best day was ";
      out += weekdayName(weekdayOfCivilDay(firstDay + r.bestDay));
      out += ", with ";
      out += spanText(r.bestDaySeconds);
      out += ".";
    }
  }
  if (streak >= STREAK_NAMED_FROM) {
    out += " Your streak stands at ";
    out += String(streak);
    out += " days.";
  }
  if (marks > 0) {
    out += marks == 1 ? " You earned a mark." : " You earned ";
    if (marks > 1) {
      out += String(marks);
      out += " marks.";
    }
  }
  if (r.restDays > 0) {
    out += " ";
    out += String(r.restDays);
    out += r.restDays == 1 ? " rest day." : " rest days.";
  }
  out += "</p><ul class='review-sides'>";
  for (uint8_t side = 1; side <= 4; ++side) {
    const WeekReviewSide& s = r.sides[side - 1];
    if (!s.shown) continue;
    const ActivityConfig& a = c.activities[side - 1];
    // The ring is the weekly target where there is one, and the share of the
    // days whose daily target was met where there is not; a side with neither
    // has its colour as a dot, and its figure alone.
    const bool ring = s.weekly || s.daily;
    const uint8_t percent =
        s.weekly ? targetPercent(s.seconds, s.weeklyMinutes)
        : s.daily ? static_cast<uint8_t>(s.daysMet * 100U / s.daysTargeted)
                  : 0;
    out += "<li>";
    if (ring) {
      out += "<div class='rhythm-dial week-dial' style='--side-accent:";
      out += colourHex(a.colour);
      out += ";--fill:";
      out += String(static_cast<uint32_t>(percent) * 36U / 10U);
      out += "' aria-hidden='true'><span class='rhythm-pct'>";
      out += String(percent);
      out += "<small>%</small></span></div>";
    } else {
      out += "<span class='side-dot side-dot-";
      out += String(side);
      out += "' aria-hidden='true'></span>";
    }
    out += "<p><b>";
    out += sideName(side);
    out += "</b> ";
    out += spanText(s.seconds);
    out += "<small>";
    bool said = false;
    if (s.daily) {
      out += "Daily target met on ";
      out += String(s.daysMet);
      out += " of ";
      out += String(s.daysTargeted);
      out += s.daysTargeted == 1 ? " day" : " days";
      said = true;
    }
    if (s.weekly) {
      if (said) out += " &middot; ";
      out += "Weekly target of ";
      out += spanText(static_cast<uint64_t>(s.weeklyMinutes) * 60ULL);
      if (s.weeklyMet) {
        out += " met";
      } else {
        out += ": ";
        out += spanText(static_cast<uint64_t>(s.weeklyMinutes) * 60ULL - s.seconds);
        out += " short";
      }
      said = true;
    }
    if (!said) out += "No target";
    out += "</small></p></li>";
  }
  out += "</ul>";
  if (!printed) {
    out += "<p class='muted'>Targets are read as they are set now.</p>"
           "<p class='actions'><a class='button secondary' href='/sides'>Change your "
           "targets</a><button type='button' class='review-done' hidden>Done</button></p>";
  }
  out += "</section>";
  if (!printed) {
    // Hidden before it is painted where this browser has already said Done
    // for this week; the button appears only where the script runs, so a page
    // with no script shows the card for the day and nothing that does nothing.
    out += "<script>(function(){var card=document.getElementById('week-review');"
           "if(!card)return;var key='pomo-review',week=card.dataset.week,seen=null;"
           "try{seen=localStorage.getItem(key);}catch(e){}"
           "if(seen===week){card.remove();return;}"
           "var done=card.querySelector('.review-done');done.hidden=false;"
           "done.addEventListener('click',function(){"
           "try{localStorage.setItem(key,week);}catch(e){}card.remove();});"
           "})();</script>";
  }
  return out;
}

// The year at a glance (C3), on its ink card (DESIGN.md 4b): 53 weeks in
// columns from the owner's week start, a cell a day. Each is shaded in four
// steps by its work against that day's targets - as they are set now, as the
// day headings below read them - in the colour of the side that did the most,
// and a rest day is ringed. A cell with work is a link that lists the day's
// sessions under the card.
//
// The cells are hidden from a screen reader and kept out of the tab order:
// 371 stops would be a trap, not a calendar. The same figures are in the
// table beneath, month by month, and the date field under the grid reaches
// any day without a pointer.
String Connectivity::yearHtml(const YearScan& scan, int32_t selected) const {
  const DeviceConfig& c = config_->data();
  const TimeLocale locale = timeLocale();
  uint16_t targets[4];
  uint8_t counted = 0;
  dailyTargets(targets, counted);
  String out;
  out.reserve(36000);
  out += "<section class='chart-card' id='year' aria-labelledby='year-title'>"
         "<div class='chart-head'><div><p class='eyebrow'>The last twelve months</p>"
         "<h2 id='year-title'>The year at a glance</h2><p class='chart-sub'>A square a "
         "day, shaded by its work against that day's targets as they are set now, in "
         "the colour of the side that did the most. A ringed square is a rest day. "
         "Choose a day to list its sessions.</p></div></div>"
         "<div class='year-scroll'><div class='year-wrap' aria-hidden='true'><span></span>"
         "<div class='year-months'>";
  // A month's name over the column holding its first day.
  for (uint8_t w = 0; w < YEAR_WEEKS; ++w) {
    for (uint8_t d = 0; d < 7; ++d) {
      const int32_t day = scan.firstDay + w * 7 + d;
      if (day > scan.today) break;
      const CivilDate date = civilDateOf(day);
      if (date.day != 1) continue;
      out += "<span style='grid-column:";
      out += String(w + 1);
      out += "'>";
      out += monthAbbrev(date.month);
      out += "</span>";
    }
  }
  out += "</div><div class='year-days'>";
  for (uint8_t d = 0; d < 7; ++d) {
    out += "<span>";
    // Every other row named, as a printed calendar's margin is.
    if (d % 2 == 0) out += weekdayAbbrev(weekdayOfCivilDay(scan.firstDay + d));
    out += "</span>";
  }
  out += "</div><div class='year-grid'>";
  for (uint16_t i = 0; i < YEAR_DAYS; ++i) {
    const int32_t day = scan.firstDay + i;
    if (day > scan.today) {
      out += "<i class='gone'></i>";
      continue;
    }
    const uint8_t weekday = weekdayOfCivilDay(day);
    const DayShade shade =
        dayShade(scan.seconds[i], targets, counted, c.ext.restDayMask, weekday);
    uint64_t worked = 0;
    for (uint8_t s = 0; s < 4; ++s) worked += scan.seconds[i][s];
    out += shade.level ? "<a" : "<i";
    String cls;
    if (shade.level) {
      cls += "l";
      cls += String(shade.level);
      cls += " c";
      cls += String(shade.side);
    }
    if (shade.rest) cls += cls.length() ? " r" : "r";
    if (day == scan.today || day == selected) cls += cls.length() ? " t" : "t";
    if (cls.length()) {
      out += " class='";
      out += cls;
      out += "'";
    }
    if (shade.level) {
      out += " tabindex='-1' href='?day=";
      out += isoDay(day);
      out += "#day'";
    }
    out += " title='";
    out += civilDayText(day, locale, DateStyle::Weekday);
    if (worked) {
      out += ": ";
      out += spanText(worked);
    }
    if (shade.rest) out += ", rest day";
    out += "'></";
    out += shade.level ? "a>" : "i>";
  }
  out += "</div></div></div>";
  out += "<p class='year-key' aria-hidden='true'><span><i></i>No work</span><span><i "
         "class='l2'></i>Part of the day's targets, or a day with none</span><span><i "
         "class='l4'></i>Every target met</span><span><i class='r'></i>Rest day</span></p>";
  out += "<form class='year-pick' method='get' action='/history#day'><label>Show a "
         "day<input type='date' name='day' min='";
  out += isoDay(scan.firstDay);
  out += "' max='";
  out += isoDay(scan.today);
  out += "' value='";
  out += isoDay(selected != INT32_MIN ? selected : scan.today);
  out += "'></label><button class='secondary'>Show sessions</button></form>";

  // The numbers: a month a row, a day a column, minutes of work in each. A
  // rest day with nothing on it reads "rest"; the year's first partial month
  // and the days still to come are blank.
  out += "<details class='chart-table'><summary>Show the numbers</summary><div "
         "style='overflow-x:auto'><table><thead><tr><th>Month</th>";
  for (uint8_t d = 1; d <= 31; ++d) {
    out += "<th>";
    out += String(d);
    out += "</th>";
  }
  out += "<th>Total</th></tr></thead><tbody>";
  int32_t day = scan.firstDay;
  while (day <= scan.today) {
    const CivilDate first = civilDateOf(day);
    out += "<tr><td>";
    out += monthAbbrev(first.month);
    out += " ";
    out += String(first.year);
    out += "</td>";
    for (uint8_t d = 1; d < first.day; ++d) out += "<td></td>";
    uint64_t month = 0;
    uint8_t cells = static_cast<uint8_t>(first.day - 1);
    while (day <= scan.today && civilDateOf(day).month == first.month) {
      const uint32_t* sides = yearDay(scan, day);
      uint64_t worked = 0;
      for (uint8_t s = 0; s < 4 && sides; ++s) worked += sides[s];
      month += worked;
      out += "<td>";
      if (worked) {
        out += String(static_cast<uint32_t>(worked / 60ULL));
      } else if (restDayOn(c.ext.restDayMask, weekdayOfCivilDay(day))) {
        out += "rest";
      } else {
        out += "0";
      }
      out += "</td>";
      ++cells;
      ++day;
    }
    for (; cells < 31; ++cells) out += "<td></td>";
    out += "<td><b>";
    out += spanText(month);
    out += "</b></td></tr>";
  }
  out += "</tbody></table></div><p class='chart-sub'>Minutes of tracked work a day."
         "</p></details></section>";
  return out;
}

// Patterns (C4): what the last four weeks say, in sentences first - plain ones,
// a side at a time - and the figures under them in a table. Nothing until the
// history reaches back two weeks.
String Connectivity::patternsHtml(const Patterns& p) const {
  const DeviceConfig& c = config_->data();
  const TimeLocale locale = timeLocale();
  String out;
  out.reserve(3200);
  out += "<section class='patterns' aria-labelledby='patterns-title'><p class='eyebrow'>"
         "The last four weeks</p><h2 id='patterns-title'>Patterns</h2>";
  if (!p.ready) {
    out += "<p class='muted'>Patterns appear once the cube holds two weeks of "
           "history.</p></section>";
    return out;
  }
  if (p.seconds == 0) {
    out += "<p class='muted'>No tracked work in the last four weeks.</p></section>";
    return out;
  }
  out += "<ul class='pattern-lines'><li>You focus most between ";
  out += hourText(p.peakHour, locale);
  out += " and ";
  out += hourText(static_cast<uint8_t>(p.peakHour + 1), locale);
  out += ".</li>";
  for (uint8_t side = 1; side <= 4; ++side) {
    const SidePattern& s = p.sides[side - 1];
    if (s.seconds == 0 && s.thisWeek == 0 && s.averageSoFar == 0) continue;
    const String name = sideName(side);
    if (s.seconds > 0) {
      out += "<li>Half your ";
      out += name;
      out += " is done by ";
      out += hourText(s.halfBy, locale);
      out += ", and a stretch of it lasts ";
      out += spanText(s.averageRun);
      out += " on average.";
      if (s.pomodoros > 0) {
        out += " You stopped ";
        out += String(s.stoppedEarly);
        out += " of ";
        out += String(s.pomodoros);
        out += s.pomodoros == 1 ? " Pomodoro early." : " Pomodoros early.";
      }
      out += "</li>";
    }
    const WeekTrend trend = weekTrend(s.thisWeek, s.averageSoFar);
    if (trend != WeekTrend::None) {
      out += "<li>";
      out += name;
      out += " this week: ";
      out += spanText(s.thisWeek);
      out += " so far, ";
      out += trend == WeekTrend::Ahead    ? "ahead of"
             : trend == WeekTrend::Behind ? "behind"
                                          : "about level with";
      out += " the ";
      out += spanText(s.averageSoFar);
      out += " of an average week by this point.</li>";
    }
  }
  out += "</ul><div style='overflow-x:auto'><table><thead><tr><th>Side</th><th>Work, four "
         "weeks</th><th>Half done by</th><th>Average stretch</th><th>Pomodoros</th>"
         "<th>Stopped early</th><th>This week so far</th><th>Average by now</th></tr>"
         "</thead><tbody>";
  for (uint8_t side = 1; side <= 4; ++side) {
    const SidePattern& s = p.sides[side - 1];
    if (!c.activities[side - 1].enabled && s.seconds == 0) continue;
    out += "<tr><td>";
    out += sideName(side);
    out += "</td><td>";
    out += spanText(s.seconds);
    out += "</td><td>";
    out += s.seconds ? hourText(s.halfBy, locale) : String("-");
    out += "</td><td>";
    out += s.seconds ? spanText(s.averageRun) : String("-");
    out += "</td><td>";
    out += String(s.pomodoros);
    out += "</td><td>";
    out += String(s.stoppedEarly);
    out += "</td><td>";
    out += spanText(s.thisWeek);
    out += "</td><td>";
    out += spanText(s.averageSoFar);
    out += "</td></tr>";
  }
  out += "</tbody></table></div><p class='muted'>A stretch is one timer of work, from "
         "its start to a pause, a turn or a break. The average by now is the same days "
         "of the week, over the four weeks before this one.</p></section>";
  return out;
}
