// History at /history: the charts, the printed week, the exports, the import,
// and history editing.
//
// One of the files Connectivity is split across, one per page or route
// family; see Connectivity.h for the class and ConnectivityPages.h for the
// few file-local helpers more than one page uses.

#include "Connectivity.h"
#include "Theme.h"

#include <string.h>
#include <time.h>

namespace {

// Seconds as an axis tick: hours once the step is an hour or more, minutes
// below that. The axis carries the values no bar is directly labelled with, so
// the unit has to be legible at 12 px rather than exact.
String tickLabel(uint32_t seconds) {
  if (seconds == 0) return "0";
  if (seconds >= 3600) {
    const uint32_t hours = seconds / 3600;
    const uint32_t remainder = (seconds % 3600) / 60;
    if (remainder == 0) return String(hours) + "h";
    return String(hours) + "h" + String(remainder);
  }
  return String(seconds / 60) + "m";
}

// The donut's hole is 138 units across and the figure inside it is set at 27,
// so the centre gets a SHORT form: "52 h 30 min" is eleven characters and ran
// out over the ring it was meant to sit inside. One decimal of an hour says the
// same thing about a window this long in six.
String compactLabel(uint32_t seconds) {
  if (seconds < 60) return "0 min";
  if (seconds < 3600) return String(seconds / 60) + " min";
  return String(seconds / 3600.0f, 1) + " h";
}

// The same figure in the register the rest of the site reads in.
String spanLabel(uint32_t seconds) {
  if (seconds == 0) return "0 min";
  if (seconds < 60) return "<1 min";
  const uint32_t minutes = seconds / 60;
  if (minutes < 60) return String(minutes) + " min";
  const uint32_t remainder = minutes % 60;
  String text = String(minutes / 60) + " h";
  if (remainder) text += " " + String(remainder) + " min";
  return text;
}

// A round number at or above the tallest bar, from a fixed ladder rather than
// from arithmetic on the maximum. An axis that tops out at "2h37" is an axis
// nobody reads a bar against; every rung here divides into four clean ticks.
uint32_t niceCeiling(uint32_t seconds) {
  static const uint32_t LADDER[] = {1200,  2400,  3600,  7200,   10800,  14400,
                                    21600, 28800, 43200, 57600,  86400,  144000,
                                    216000, 288000, 432000, 604800};
  for (uint32_t rung : LADDER) {
    if (seconds <= rung) return rung;
  }
  return seconds;
}

// A bar with a rounded data end and a square baseline, as one path. The radius
// collapses on a bar shorter than it is round, so a two-minute bar is a sliver
// rather than a circle.
String barPath(float x, float y, float width, float height) {
  float radius = 4.0f;
  if (radius > width / 2.0f) radius = width / 2.0f;
  if (radius > height) radius = height;
  const float bottom = y + height;
  String path = "M" + String(x, 1) + " " + String(bottom, 1);
  path += "V" + String(y + radius, 1);
  path += "Q" + String(x, 1) + " " + String(y, 1) + " " + String(x + radius, 1) + " " + String(y, 1);
  path += "H" + String(x + width - radius, 1);
  path += "Q" + String(x + width, 1) + " " + String(y, 1) + " " + String(x + width, 1) + " " +
          String(y + radius, 1);
  path += "V" + String(bottom, 1) + "Z";
  return path;
}

}  // namespace

// A series is one side under one name (D10). The current name for a side is
// drawn solid; a name the side has since been renamed from keeps the side's
// colour, drawn lighter, and is labelled as an earlier name. A series that had
// more names folded into it than the chart has room for says so.
namespace {
bool seriesIsCurrent(const SeriesKey& key, const DeviceConfig& config) {
  return key.side >= 1 && key.side <= 4 &&
         strncmp(key.name, config.activities[key.side - 1].name, sizeof(key.name)) == 0;
}
}  // namespace

String Connectivity::seriesLabel(const SeriesKey& key) const {
  String label = htmlEscape(String(key.name));
  if (!seriesIsCurrent(key, config_->data())) label += " (earlier name)";
  if (key.merged) label += " and other names";
  return label;
}

// A week on paper (A16), for a supervisor or a timesheet: the week by day and
// activity, then the eight-week chart with its numbers. Charts and tables
// only - no forms, no session cards, no exports - and in the light palette
// whatever the owner's appearance, because paper is light. The table comes
// from the daily summary's rows, so it is the same amended history as the
// summary CSV: an excluded timer is not in it, a trimmed one counts to its new
// end, a timer across midnight gives each day its own minutes, and the week
// starts on the owner's week start. week=last shows the week before.
void Connectivity::handleHistoryPrintWeek() {
  const time_t now = epochNow();
  const bool last = server_.arg("week") == "last";
  const TimeLocale locale = timeLocale();
  String body;
  body.reserve(9000);
  body += "<main class='paper'>";
  if (now <= 0) {
    body += "<div class='page-intro'><h1>Weekly report.</h1><p class='lede'>The "
            "cube's clock has not been set, so it cannot tell which week this is. "
            "Connect it to Wi-Fi, or use <b>Sync time now</b> on the Device "
            "page.</p></div><p class='actions no-print'><a class='button "
            "secondary' href='/history'>Back to history</a></p></main>";
    sendPage(200, "Weekly report", body, "paper");
    return;
  }
  // The week's seven local dates, stepped on the calendar fields so a clock
  // change inside the week does not move a day.
  struct tm local{};
  localtime_r(&now, &local);
  local.tm_hour = 12;  // Noon: no clock change lands there.
  local.tm_min = local.tm_sec = 0;
  local.tm_isdst = -1;
  local.tm_mday -= daysIntoWeek(static_cast<uint8_t>(local.tm_wday), locale.weekStart) +
                   (last ? 7 : 0);
  mktime(&local);
  struct tm days[WeekGrid::DAYS];
  for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
    days[d] = local;
    days[d].tm_mday += d;
    mktime(&days[d]);
  }
  WeekGrid* grid = new (std::nothrow) WeekGrid();
  if (grid == nullptr) {
    server_.send(503, "text/plain; charset=utf-8",
                 "The cube is short of memory for the report just now. Try again in a minute.");
    return;
  }
  grid->firstDay = civilDayNumber(days[0].tm_year + 1900, days[0].tm_mon + 1, days[0].tm_mday);
  DayRange range;
  range.first = grid->firstDay;
  range.last = grid->firstDay + WeekGrid::DAYS - 1;
  const bool read = history_->daySummaryRows(range, []() {}, [&](const DaySummaryRow& row) {
    weekGridAdd(*grid, row.day, row.side, row.name, row.workSeconds, row.pomodoros);
  });
  weekGridSort(*grid);

  auto dateText = [&](const struct tm& t, DateStyle style) {
    char text[24];
    formatDate(t.tm_year + 1900, static_cast<uint8_t>(t.tm_mon + 1),
               static_cast<uint8_t>(t.tm_mday), static_cast<uint8_t>(t.tm_wday),
               locale.dateOrder, style, text, sizeof(text));
    return String(text);
  };
  body += "<div class='page-intro'><p class='eyebrow'>Weekly report</p><h1>Week of ";
  body += dateText(days[0], DateStyle::Long);
  body += ".</h1><p class='lede'>Tracked focus from ";
  body += dateText(days[0], DateStyle::Weekday);
  body += " to ";
  body += dateText(days[WeekGrid::DAYS - 1], DateStyle::Weekday);
  body += ". Breaks, pauses and movement are not counted. Removed timers are "
          "left out, and edited ones count only the times they kept.</p></div>";
  body += "<p class='actions no-print'><button type='button' onclick='print()'>Print"
          "</button><a class='button secondary' href='/history?print=week";
  body += last ? "'>This week" : "&amp;week=last'>Last week";
  body += "</a><a class='button secondary' href='/history'>Back to history</a></p>";

  // The weekly review's card at the head (C5), for the week printed: its days
  // by side from the table's own rows, against the targets as set now, with
  // the streak and the marks from the summary pass - one more read of the
  // store, on a page fetched to be printed.
  if (read) {
    const DeviceConfig& c = config_->data();
    uint32_t bySide[WeekGrid::DAYS][4] = {};
    for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
      for (uint8_t i = 0; i < grid->seriesCount; ++i) {
        const uint8_t side = grid->series[i].side;
        if (side >= 1 && side <= 4) bySide[d][side - 1] += grid->seconds[d][i];
      }
    }
    uint16_t daily[4];
    uint8_t dailyCounted = 0;
    dailyTargets(daily, dailyCounted);
    uint8_t enabled = 0, weeklyCounted = 0;
    for (uint8_t side = 1; side <= 4; ++side) {
      const ActivityConfig& a = c.activities[side - 1];
      if (a.enabled) enabled = static_cast<uint8_t>(enabled | (1U << (side - 1)));
      if (weeklyTargetCounted(a.enabled, c.ext.weeklyTargetOnMask, side)) {
        weeklyCounted = static_cast<uint8_t>(weeklyCounted | (1U << (side - 1)));
      }
    }
    const WeekReview review =
        weekReview(bySide, weekdayOfCivilDay(grid->firstDay), enabled, daily, dailyCounted,
                   c.ext.weeklyTargetMinutes, weeklyCounted, c.ext.restDayMask);
    const HistoryStore::FocusSummary summary =
        history_->focusSummary(now, locale.weekStart, c.ext.restDayMask);
    struct tm from = days[0];
    struct tm to = days[WeekGrid::DAYS - 1];
    from.tm_hour = to.tm_hour = 0;
    to.tm_mday += 1;
    from.tm_isdst = to.tm_isdst = -1;
    body += weekReviewHtml(review, grid->firstDay, summary.streakDays,
                           marksEarnedBetween(summary.marks, mktime(&from), mktime(&to)),
                           true);
  }

  body += "<section class='chart-card paper-table'><h2>Day by day</h2>";
  if (!read) {
    body += "<p class='error' role='alert'>The cube was short of memory for the "
            "table. Reload to try again.</p>";
  } else if (grid->seriesCount == 0) {
    body += "<p class='chart-empty'>No tracked work this week.</p>";
  } else {
    body += "<div class='chart-table' style='overflow-x:auto'><table><thead><tr><th>Day</th>";
    for (uint8_t i = 0; i < grid->seriesCount; ++i) {
      body += "<th>";
      body += seriesLabel(grid->series[i]);
      body += "</th>";
    }
    body += "<th>Total</th><th>Pomodoros</th></tr></thead><tbody>";
    uint32_t columnTotals[WeekGrid::MAX_SERIES] = {};
    uint32_t weekTotal = 0, weekPomodoros = 0;
    for (uint8_t d = 0; d < WeekGrid::DAYS; ++d) {
      uint32_t dayTotal = 0;
      body += "<tr><td>";
      body += dateText(days[d], DateStyle::Weekday);
      body += "</td>";
      for (uint8_t i = 0; i < grid->seriesCount; ++i) {
        const uint32_t seconds = grid->seconds[d][i];
        dayTotal += seconds;
        columnTotals[i] += seconds;
        body += "<td>";
        body += seconds / 60;
        body += " min</td>";
      }
      weekTotal += dayTotal;
      weekPomodoros += grid->pomodoros[d];
      body += "<td><b>";
      body += dayTotal / 60;
      body += " min</b></td><td>";
      body += grid->pomodoros[d];
      body += "</td></tr>";
    }
    body += "</tbody><tfoot><tr><th>Week</th>";
    for (uint8_t i = 0; i < grid->seriesCount; ++i) {
      body += "<th>";
      body += columnTotals[i] / 60;
      body += " min</th>";
    }
    body += "<th>";
    body += weekTotal / 60;
    body += " min</th><th>";
    body += weekPomodoros;
    body += "</th></tr></tfoot></table></div>";
    if (grid->unplacedSeconds) {
      body += "<p class='muted'>";
      body += grid->unplacedSeconds / 60;
      body += " min under further names have no column of their own. The daily "
              "summary export lists every one.</p>";
    }
  }
  body += "</section>";
  delete grid;

  // The eight weeks around it, as the history page draws them, with the
  // numbers shown rather than folded: a printout cannot open a disclosure.
  const HistoryStore::FocusBuckets buckets = history_->focusBuckets(now, false, locale);
  if (buckets.valid) {
    body += "<section class='chart-card'><h2>The last eight weeks</h2>";
    body += focusBarChart(buckets, false);
    // Every name the chart draws, with its colour and its eight-week minutes,
    // earlier names lighter as on the history page.
    body += "<ul class='chart-legend'>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<li><i aria-hidden='true' style='--side-accent:";
      body += sideAccent(buckets.series[i].side);
      if (!seriesIsCurrent(buckets.series[i], config_->data())) body += ";opacity:.5";
      body += "'></i><span>";
      body += seriesLabel(buckets.series[i]);
      body += "</span><b>";
      body += buckets.windowSeriesSeconds[i] / 60;
      body += " min</b></li>";
    }
    body += "</ul>";
    body += "<div class='chart-table' style='overflow-x:auto'><table><thead><tr><th>Week of</th>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<th>";
      body += seriesLabel(buckets.series[i]);
      body += "</th>";
    }
    body += "<th>Breaks</th></tr></thead><tbody>";
    for (uint8_t b = 0; b < buckets.count; ++b) {
      body += "<tr><td>";
      body += buckets.labels[b];
      body += "</td>";
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        body += "<td>";
        body += buckets.seriesSeconds[b][i] / 60;
        body += " min</td>";
      }
      body += "<td>";
      body += buckets.breakSeconds[b] / 60;
      body += " min</td></tr>";
    }
    body += "</tbody></table></div></section>";
  }
  body += "</main>";
  sendPage(200, "Weekly report", body, "paper");
}

// Tracked work per side and name, per calendar week or month.
//
// Grouped columns, in side order, one group per bucket. Server-rendered SVG
// because the site may load no script from anywhere (DESIGN.md 18) and the
// device is the only thing that can read the file being described - which also
// makes the chart free of the one failure a client-side chart has, where the
// page arrives and the data does not.
String Connectivity::focusBarChart(const HistoryStore::FocusBuckets& buckets,
                                   bool monthly) const {
  uint32_t tallest = 0;
  for (uint8_t b = 0; b < buckets.count; ++b) {
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      if (buckets.seriesSeconds[b][i] > tallest) tallest = buckets.seriesSeconds[b][i];
    }
  }
  if (tallest == 0) {
    return "<p class='chart-empty'>No tracked work in this window yet. Rest a "
           "numbered side on the desk and the first bar appears here.</p>";
  }

  const uint32_t ceiling = niceCeiling(tallest);
  // The plot box. A fixed viewBox scaled by CSS rather than a measured width:
  // the page has no script to measure with, and letting the browser scale the
  // whole drawing keeps the type and the marks in proportion at every width.
  const float VIEW_W = 720.0f, VIEW_H = 288.0f;
  const float PAD_L = 48.0f, PAD_R = 8.0f, PAD_T = 16.0f, PAD_B = 36.0f;
  const float plotW = VIEW_W - PAD_L - PAD_R;
  const float plotH = VIEW_H - PAD_T - PAD_B;
  const float baseline = PAD_T + plotH;
  const float bandW = plotW / buckets.count;

  String svg;
  svg.reserve(3400);
  svg = "<svg class='chart-svg' viewBox='0 0 720 288' role='img' aria-label='Tracked "
        "work per activity, by ";
  svg += monthly ? "month" : "week";
  svg += ". The figures are in the table below the chart.'>";

  // Gridlines first, so every mark is drawn over them. Hairline, one step off
  // the ground, and solid - a gridline is scaffolding, not data.
  for (uint8_t t = 0; t <= 4; ++t) {
    const float y = baseline - (plotH * t) / 4.0f;
    const uint32_t value = (ceiling / 4) * t;
    svg += "<line x1='" + String(PAD_L, 1) + "' y1='" + String(y, 1) + "' x2='" +
           String(VIEW_W - PAD_R, 1) + "' y2='" + String(y, 1) +
           "' stroke='#2b322d' stroke-width='1'/>";
    svg += "<text x='" + String(PAD_L - 10.0f, 1) + "' y='" + String(y + 4.0f, 1) +
           "' text-anchor='end' font-size='12' font-weight='700' fill='#aeb6af'>" +
           tickLabel(value) + "</text>";
  }

  for (uint8_t b = 0; b < buckets.count; ++b) {
    // Four bars, 2 px apart. The gap is what separates them: the accents are
    // owner-configurable and two sides can legitimately be set to neighbouring
    // colours, so touching fills would merge into one bar. A stroke around each
    // would add ink that is not data - the gap does the same work with none.
    const float GAP = 2.0f;
    const uint8_t bars = buckets.seriesCount ? buckets.seriesCount : 1;
    float barW = (bandW - 20.0f - (bars - 1) * GAP) / bars;
    if (barW > 24.0f) barW = 24.0f;  // Never fill the slot; the leftover is air.
    if (barW < 3.0f) barW = 3.0f;
    const float groupW = barW * bars + GAP * (bars - 1);
    const float x0 = PAD_L + bandW * b + (bandW - groupW) / 2.0f;

    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      const uint32_t value = buckets.seriesSeconds[b][i];
      if (value == 0) continue;  // No mark for no data.
      const SeriesKey& key = buckets.series[i];
      const float height = (plotH * value) / static_cast<float>(ceiling);
      const float x = x0 + i * (barW + GAP);
      svg += "<path d='" + barPath(x, baseline - height, barW, height) + "' fill='" +
             sideAccent(key.side) + "'";
      // An earlier name keeps its side's colour, lighter, so the side reads as
      // one family and the rename as a change within it. The tooltip and the
      // table below name it; the lightness is never the only cue.
      if (!seriesIsCurrent(key, config_->data())) svg += " fill-opacity='0.5'";
      svg += ">";
      // The hover layer, and it costs nothing: a native SVG tooltip needs no
      // script, no library and no CDN, which is the only kind this site can
      // have. It is also the only place a single bar's exact figure is named -
      // 32 printed values would bury the shape the chart exists to show.
      svg += "<title>" + seriesLabel(key) + " · " + String(buckets.labels[b]) + " · " +
             spanLabel(value) + "</title></path>";
    }

    svg += "<text x='" + String(PAD_L + bandW * b + bandW / 2.0f, 1) + "' y='" +
           String(baseline + 22.0f, 1) +
           "' text-anchor='middle' font-size='12' font-weight='700' fill='#aeb6af'>" +
           String(buckets.labels[b]) + "</text>";
  }
  return "<div class='chart-scroll'>" + svg + "</svg></div>";
}

// Where the tracked time went, as a share of the whole.
//
// A donut rather than a flat pie: the hole is where the total goes, and a ring
// carrying a figure is the mark this product already makes on the glass and on
// the live panel. Five segments is inside what a part-to-whole reads at a
// glance; past that it would owe the reader a bar chart instead.
String Connectivity::focusDonutChart(const HistoryStore::FocusBuckets& buckets) const {
  uint32_t total = buckets.windowBreakSeconds;
  for (uint8_t i = 0; i < buckets.seriesCount; ++i) total += buckets.windowSeriesSeconds[i];
  if (total == 0) {
    return "<p class='chart-empty'>Nothing tracked in this window yet, so there is "
           "no split to show.</p>";
  }

  const float RADIUS = 84.0f, WIDTH = 30.0f;
  const float circumference = 2.0f * 3.14159265f * RADIUS;
  // 3 units of arc between segments, in the card's own ground. Same rule as the
  // bars: the separation is a gap, never a stroke.
  const float GAP = 3.0f;

  String svg;
  svg.reserve(2600);
  svg = "<svg class='chart-svg' viewBox='0 0 240 240' role='img' aria-label='Share of "
        "tracked time by side, with breaks counted together. The figures are in the "
        "list beside the chart.'>";
  // A break is mint, and an owner may give a side mint, or a colour close to
  // it. The hatch is what tells the
  // break apart whatever the sides are, and it keeps working in greyscale, on
  // paper, and for a reader who cannot separate the two hues at all.
  svg += "<defs><pattern id='breakhatch' width='7' height='7' patternUnits='userSpaceOnUse' "
         "patternTransform='rotate(45)'><rect width='7' height='7' fill='" +
         colourHex(T_ACCENT_BREAK) + "'/><line x1='0' y1='0' x2='0' y2='7' stroke='#141916' "
         "stroke-width='2.6'/></pattern></defs>";
  // -90 so the first segment starts at twelve o'clock, where a reader starts.
  svg += "<g transform='rotate(-90 120 120)' fill='none' stroke-width='" + String(WIDTH, 0) + "'>";

  float offset = 0.0f;
  const uint8_t breakSlot = buckets.seriesCount;
  for (uint8_t i = 0; i <= breakSlot; ++i) {
    const bool isBreak = i == breakSlot;
    const uint32_t value = isBreak ? buckets.windowBreakSeconds : buckets.windowSeriesSeconds[i];
    if (value == 0) continue;
    const float share = static_cast<float>(value) / static_cast<float>(total);
    float length = share * circumference - GAP;
    // A segment thinner than the gap would render as nothing at all, which
    // reads as "this side did not run" rather than "this side barely ran".
    if (length < 1.5f) length = 1.5f;
    svg += "<circle cx='120' cy='120' r='" + String(RADIUS, 0) + "' stroke='" +
           (isBreak ? String("url(#breakhatch)") : sideAccent(buckets.series[i].side)) + "'";
    if (!isBreak && !seriesIsCurrent(buckets.series[i], config_->data())) {
      svg += " stroke-opacity='0.5'";
    }
    svg += " stroke-dasharray='" + String(length, 2) + " " +
           String(circumference - length, 2) + "' stroke-dashoffset='" +
           String(-offset, 2) + "'><title>" +
           (isBreak ? String("Breaks") : seriesLabel(buckets.series[i])) +
           " · " + spanLabel(value) + " · " +
           String(static_cast<uint32_t>(share * 100.0f + 0.5f)) + "%</title></circle>";
    offset += share * circumference;
  }
  svg += "</g>";
  // The hole carries the total, which is the one figure the segments cannot
  // show: a share of an unstated whole is not a quantity.
  svg += "<text x='120' y='114' text-anchor='middle' font-size='27' font-weight='800' "
         "letter-spacing='-1' fill='#ffffff'>" + compactLabel(total) + "</text>";
  svg += "<text x='120' y='136' text-anchor='middle' font-size='11' font-weight='800' "
         "letter-spacing='1.4' fill='#aeb6af'>TRACKED</text>";
  svg += "</svg>";

  // The legend, which is the dependable half of the identity. Every segment is
  // named, with its figure and its share, so nothing on this chart is carried
  // by colour alone.
  String legend = "<ul class='chart-legend'>";
  for (uint8_t i = 0; i <= breakSlot; ++i) {
    const bool isBreak = i == breakSlot;
    const uint32_t value = isBreak ? buckets.windowBreakSeconds : buckets.windowSeriesSeconds[i];
    if (value == 0) continue;
    const uint32_t percent = static_cast<uint32_t>(
        (static_cast<float>(value) / static_cast<float>(total)) * 100.0f + 0.5f);
    legend += "<li><i aria-hidden='true'";
    if (isBreak) {
      legend += " style='background:repeating-linear-gradient(45deg," +
                colourHex(T_ACCENT_BREAK) + " 0 4px,#141916 4px 6px)'";
    } else {
      legend += " style='--side-accent:" + sideAccent(buckets.series[i].side);
      if (!seriesIsCurrent(buckets.series[i], config_->data())) legend += ";opacity:.5";
      legend += "'";
    }
    legend += "></i><span>" +
              (isBreak ? String("Breaks") : seriesLabel(buckets.series[i])) +
              "</span><b>" + spanLabel(value) + " · " + String(percent) + "%</b></li>";
  }
  return "<div class='donut-wrap'>" + svg + legend + "</ul></div>";
}

void Connectivity::handleHistory() {
  if (!authenticated()) return requireLogin();
  if (server_.arg("print") == "week") return handleHistoryPrintWeek();
  const String del = server_.arg("del");
  // Week or month as a link rather than a control: the choice survives a
  // reload, it can be bookmarked, and the page needs no script to change what
  // it is showing.
  const bool monthly = server_.arg("span") == "month";
  const time_t now = timeValid() ? time(nullptr) : 0;
  String body = "<main><div class='page-intro'>"
                "<h1>Focus history.</h1><p class='lede'>Every session, by day and by activity, with exports.</p></div>";
  String notice = historyNotice(del);
  if (notice.length() == 0) {
    notice = importNotice(server_.arg("imp"),
                          server_.arg("n").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(server_.arg("n").toInt()),
                          server_.arg("bad").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(
                                    server_.arg("bad").toInt()),
                          server_.arg("orph").toInt() < 0
                              ? 0
                              : static_cast<uint32_t>(
                                    server_.arg("orph").toInt()));
  }
  // role=alert rather than a bare paragraph: the outcome arrives on a fresh
  // page load, so a screen reader that is not told about it never reads it.
  if (notice.length()) {
    body += "<p class='error' role='alert'>";
    body += notice;
    body += "</p>";
  }
  // An amendment's outcome (B11), said on the page it was made from. Success
  // is a status rather than an alert, in the register of the delete above.
  if (server_.hasArg("amend")) {
    bool ok = false;
    const String said = amendNotice(server_.arg("amend"), server_.arg("at"), ok);
    if (said.length()) {
      body += ok ? "<p class='cal-live ready' role='status'>" : "<p class='error' role='alert'>";
      body += said;
      body += "</p>";
    }
  }
  const long reopen = server_.arg("s").toInt();
  const uint32_t openSession = reopen > 0 ? static_cast<uint32_t>(reopen) : 0;
  if (del == "done") {
    body += "<p class='cal-live ready' role='status'>Every stored session has been "
            "deleted from the cube.</p>";
  }
  // After the outcome of whatever the owner just did, which is the one thing on
  // this page more urgent than how full the store is.
  const String banner = storageBanner();
  body += banner;
  // Which of the folded errands below arrive open: the one just attempted, so
  // its outcome and its form stay together, and export whenever the banner is
  // asking for one.
  const String summaryRefused = server_.arg("summary");
  const bool exportOpen = banner.length() > 0 || summaryRefused.length() > 0;
  const bool importOpen = server_.hasArg("imp");
  const bool deleteOpen = del.length() > 0 && del != "done";

  const HistoryStore::FocusBuckets buckets = history_->focusBuckets(now, monthly, timeLocale());

  body += "<section class='chart-card'><div class='chart-head'><div>"
          "<p class='eyebrow'>Where the hours went</p><h2>Focus by activity</h2>"
          "<p class='chart-sub'>Tracked work only — pauses, movement and idle time "
          "never reach a side. Each name a side has carried is its own bar, in side "
          "order, so a renamed side keeps its old hours under its old name. Bars run "
          "within each ";
  body += monthly ? "month" : "week";
  body += ".</p></div><div class='seg'><a href='/history?span=week'";
  if (!monthly) body += " aria-current='true'";
  body += ">Weekly</a><a href='/history?span=month'";
  if (monthly) body += " aria-current='true'";
  body += ">Monthly</a></div></div>";

  if (!buckets.valid) {
    // A clock that has never synchronised is reported as unset, never as a
    // history with no work in it.
    body += "<p class='chart-empty'>The cube's clock has not been set, so it cannot "
            "sort your work into weeks yet. Connect it to Wi-Fi, or use <b>Sync time "
            "now</b> on the Device page.</p>";
  } else {
    body += focusBarChart(buckets, monthly);
    // The legend names every side whether or not it drew a bar this window: a
    // side missing from the legend reads as a side that does not exist, rather
    // than as one that recorded nothing.
    //
    // Each side under its current name first, recorded or not, then any
    // earlier name a side carried in this window (D10).
    body += "<ul class='chart-legend'>";
    for (uint8_t side = 1; side <= 4; ++side) {
      uint32_t seconds = 0;
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        if (buckets.series[i].side == side &&
            seriesIsCurrent(buckets.series[i], config_->data())) {
          seconds = buckets.windowSeriesSeconds[i];
        }
      }
      body += "<li><i aria-hidden='true' style='--side-accent:" + sideAccent(side) +
              "'></i><span>" + htmlEscape(config_->data().activities[side - 1].name) +
              "</span><b>" + String(seconds / 60) + " min</b></li>";
    }
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      if (seriesIsCurrent(buckets.series[i], config_->data())) continue;
      body += "<li><i aria-hidden='true' style='--side-accent:" +
              sideAccent(buckets.series[i].side) + ";opacity:.5'></i><span>" +
              seriesLabel(buckets.series[i]) + "</span><b>" +
              String(buckets.windowSeriesSeconds[i] / 60) + " min</b></li>";
    }
    body += "</ul>";
    if (buckets.unplacedSeconds) {
      body += "<p class='muted'>" + String(buckets.unplacedSeconds / 60) +
              " min of work under further names are not drawn: this window "
              "holds more names than the chart has room for. The daily summary "
              "export lists every one.</p>";
    }

    // Every figure the chart draws, as numbers. The accents are owner-set, so
    // two sides can be given colours no reader can separate, and the per-bar
    // tooltips are invisible to a keyboard and to a printout. This is the
    // channel that always works.
    body += "<details class='chart-table'><summary>Show the numbers</summary>"
            "<div style='overflow-x:auto'><table><thead><tr><th>";
    body += monthly ? "Month" : "Week of";
    body += "</th>";
    for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
      body += "<th>" + seriesLabel(buckets.series[i]) + "</th>";
    }
    body += "<th>Breaks</th>";
    // A ring per side with a weekly target (C2), for each week: the side's
    // work under every name it carried that week, against the target as set
    // now. Weeks only - a weekly target says nothing about a month.
    bool weeklyColumn = false;
    if (!monthly) {
      for (uint8_t side = 1; side <= 4; ++side) {
        if (weeklyTargetCounted(config_->data().activities[side - 1].enabled,
                                config_->data().ext.weeklyTargetOnMask, side)) {
          weeklyColumn = true;
        }
      }
    }
    if (weeklyColumn) body += "<th>Weekly targets</th>";
    body += "</tr></thead><tbody>";
    for (uint8_t b = 0; b < buckets.count; ++b) {
      body += "<tr><td>";
      body += buckets.labels[b];
      body += "</td>";
      uint32_t bySide[4] = {0, 0, 0, 0};
      for (uint8_t i = 0; i < buckets.seriesCount; ++i) {
        body += "<td>";
        body += String(buckets.seriesSeconds[b][i] / 60);
        body += " min</td>";
        const uint8_t side = buckets.series[i].side;
        if (side >= 1 && side <= 4) bySide[side - 1] += buckets.seriesSeconds[b][i];
      }
      body += "<td>";
      body += String(buckets.breakSeconds[b] / 60);
      body += " min</td>";
      if (weeklyColumn) {
        body += "<td class='week-target-cell'>";
        body += weeklyTargetCell(bySide);
        body += "</td>";
      }
      body += "</tr>";
    }
    body += "</tbody></table></div></details></section>";

    body += "<section class='chart-card'><div class='chart-head'><div>"
            "<p class='eyebrow'>The balance</p><h2>Work and recovery</h2>"
            "<p class='chart-sub'>The same ";
    body += monthly ? "six months" : "eight weeks";
    body += ", as a share of everything the cube timed. Every break counts as a "
            "break, including the one a Pomodoro offers when it finishes.</p></div></div>";
    body += focusDonutChart(buckets);
    body += "</section>";
  }

  // The shelf, after the charts: the same record read over the cube's whole
  // life rather than a window of it. Needs no clock - a total is a total.
  //
  // The year and the patterns come first, in a piece of their own: the
  // calendar is the largest fragment the page carries, and sending the page in
  // three pieces keeps any one of them from holding the rest (sendSplitPage).
  String middle;
  {
    YearScan* scan = new (std::nothrow) YearScan();
    if (scan == nullptr) {
      middle += "<p class='error' role='alert'>The cube was short of memory for the "
                "year and the patterns. Reload to try again.</p>";
    } else {
      // One more read of the store, for both: every work record's day, side,
      // hour and length over the last 53 weeks.
      if (history_->yearScan(now, timeLocale().weekStart, *scan)) {
        int32_t selected = INT32_MIN;
        const String dayArg = server_.arg("day");
        if (dayArg.length() && !parseIsoDay(dayArg.c_str(), selected)) selected = INT32_MIN;
        middle += yearHtml(*scan, selected);
        middle += patternsHtml(readPatterns(*scan));
        if (selected != INT32_MIN) middle += daySessionsHtml(selected, now, openSession);
      }
      delete scan;
    }
  }
  String tail;
  {
    const HistoryStore::FocusSummary marks = history_->focusSummary(
        now, timeLocale().weekStart, config_->data().ext.restDayMask);
    tail += marksShelfHtml(marks, server_.arg("marks") == "open");
  }

  // A16: the week on paper, for a supervisor or a timesheet.
  if (buckets.valid) {
    tail += "<p class='actions'><a class='button secondary' href='/history?print=week'>"
            "This week, ready to print</a></p>";
  }
  // Each piece appended on its own: the session list is the largest fragment
  // on the page, and a chain of operator+ around it would hold it twice and
  // empty the lot on a failed reallocation.
  // "View history" led here from the dashboard, so the page owes the reader
  // the fact that it is also a window rather than the whole file - said
  // before the list now, so it is read before twenty sessions rather than
  // after them. The rings are today's targets laid over every day, as the
  // glass lays them; the history does not record what a target was.
  tail += "<h2>Recent sessions</h2>";
  tail += "<p class='muted'>The twenty most recent sessions, newest first, with "
          "each day's work against your daily targets as they are set now. Show "
          "a day's sessions to edit or remove a timer you forgot to stop, or to "
          "add a note. Export below for the full record the cube is holding.</p>";
  {
    const HistoryStore::SessionDays days = sessionDays(now);
    tail += history_->sessionsHtml(0, 20, false, timeLocale(), true, openSession,
                                   &days);
  }
  // Export, import and delete are each folded away. They are the page's
  // rarest errands and were its longest stretch: four headings and three
  // forms under the sessions, more reading than the record above them. Each
  // opens on its own when the owner has just used it, or when the storage
  // banner is asking them to.
  tail += "<h2>Your data</h2><details class='fold' id='export'";
  if (exportOpen) tail += " open";
  tail += "><summary>Export your history</summary><div class='fold-body'>"
          "<p class='muted'>Nothing here expires by date, but the cube's storage is finite: once it fills, the oldest sessions are deleted to make room for new ones, and this page says so well before that starts. An export is the only copy that neither expires nor outgrows the cube.</p>"
          "<p class='actions'><a class='button' href='/export.csv'>Export CSV</a><a class='button' href='/export.json'>Export JSON</a></p>"
          // Item 4. The two files built for an invoice rather than for a
          // backup, said as such: neither is a copy of the whole history, so
          // neither counts as an export for the delete form below.
          "<h3>For invoices and timesheets</h3><p class='muted'><b>Work only</b> has one row per stretch of work and nothing else, so the <code>duration_hours</code> column sums to the hours worked. <b>Daily summary</b> has one row per day and activity, keyed by name and side, so a renamed side keeps its clients apart. Both give exact minutes and hours to four places, the time zone of each row, and open cleanly in Excel. Neither is a backup: use the CSV or JSON above for that.</p>"
          "<p class='actions'><a class='button' href='/export-work.csv'>Work only</a></p>";
  // A12: the daily summary for an invoice period. A GET form, so the period is
  // in the address and a bookmark fetches next month's file the same way.
  if (summaryRefused == "baddates") {
    tail += "<p class='error' role='alert'>Those dates did not make a range. Use "
            "real dates, with the first no later than the last.</p>";
  } else if (summaryRefused == "noclock") {
    tail += "<p class='error' role='alert'>The cube does not know today's date yet, "
            "so it cannot tell which month this is. Choose all history or dates of "
            "your own.</p>";
  }
  tail += "<form method='get' action='/export-summary.csv'>"
          "<label>Daily summary for<select name='range'>"
          "<option value='all'>All history</option>"
          "<option value='this-month'>This month</option>"
          "<option value='last-month'>Last month</option>"
          "<option value='custom'>These dates</option></select></label>"
          "<label>From<input type='date' name='from'></label>"
          "<label>To<input type='date' name='to'></label>"
          "<p class='muted'>From and To are read only with <b>These dates</b>; leave "
          "either empty to run from the first record or to today. Both days are "
          "included.</p><button>Daily summary</button></form>";
  tail += "</div></details><details class='fold'";
  if (importOpen) tail += " open";
  tail += "><summary>Move your history to a new cube</summary><div class='fold-body'>";
  if (history_->isEmpty()) {
    tail += "<p class='muted'>Upload a <b>JSON</b> export to restore it here. "
            "Every record carries a checksum, so the cube verifies each one and "
            "refuses any that were altered on the way — which also means the CSV "
            "cannot be imported, as it has no checksum to check. Records kept "
            "before firmware 1.0 are refused too.</p>"
            "<form method='post' action='/import' enctype='multipart/form-data'>"
            // accept is a hint to the file picker, not a check. The cube
            // decides what it will take from the contents, not the extension.
            "<label>History file<input type='file' name='history' accept='.json,application/json' required></label>"
            "<button>Import history</button></form>";
  } else {
    // Said before it can be attempted rather than after: the button would
    // otherwise be a control whose only outcome is a refusal.
    tail += "<p class='muted'>An import has to be the oldest history on the cube, "
            "so it can only go onto an empty one. This cube already holds "
            "sessions — export them first if you want to keep them, then use "
            "<b>Delete history</b> below, and the import form will appear here.</p>";
  }
  tail += "</div></details><details class='fold'" + String(deleteOpen ? " open" : "") +
          "><summary>Delete history</summary><div class='fold-body'>"
          "<form method='post' action='/history/delete'>";
  // What is about to be lost, in the one place it can still be prevented.
  // "Export first if you want to keep it" said the same thing to an owner who
  // exported an hour ago and to one who never has; this says which they are.
  {
    const ExportMark mark = history_->exportMark();
    const bool everExported = mark.positional;
    const uint32_t unexported = everExported ? history_->recordsAfterMark(mark) : 0;
    // When the export was TAKEN, which is what "taken" says. The old mark
    // could only offer the newest record's start (D12).
    const String taken = mark.positional && mark.takenAt > 0
                             ? stampText(static_cast<time_t>(mark.takenAt))
                             : String("on a date the cube did not record");
    if (history_->isEmpty()) {
      tail += "<p class='muted'>There is nothing stored to delete.</p>";
    } else if (!everExported) {
      tail += "<p class='error'>This cube has not been exported. Deleting now "
              "loses every session on it permanently — take an export above "
              "first.</p>";
    } else if (unexported == 0) {
      tail += "<p class='muted'>Everything on this cube was included in your "
              "last export, taken " +
              taken +
              ". Deleting now frees the space without losing anything you do "
              "not already have in a file.</p>";
    } else {
      tail += "<p class='error'>" + String(unexported) +
              (unexported == 1 ? " record has" : " records have") +
              " been added since your last export, taken " +
              taken +
              ". Deleting now loses them permanently. Export again above "
              "first.</p>";
    }
  }
  tail +=
          "<p class='muted'>This permanently removes every stored session from the cube, including every sealed segment.</p>"
          // required and pattern stop the wrong word at the browser rather than
          // spending a round trip to say nothing happened.
          "<label>Type DELETE to confirm<input name='confirm' autocomplete='off' autocapitalize='off' spellcheck='false' required pattern='DELETE' title='Type DELETE in capitals'></label>"
          "<button class='danger'>Delete all history</button></form></div></details></main>";
  sendSplitPage(200, "History", body, middle, tail);
}

HistoryStore::SessionDays Connectivity::sessionDays(time_t now) const {
  HistoryStore::SessionDays days;
  days.now = now;
  const DeviceConfig& c = config_->data();
  for (uint8_t i = 0; i < 4; ++i) {
    days.targetMinutes[i] = c.activities[i].dailyTargetMinutes;
    days.names[i] = c.activities[i].name;
    if (dailyTargetCounted(c.activities[i].enabled, c.dailyTargetOffMask, i + 1)) {
      days.countedMask = static_cast<uint8_t>(days.countedMask | (1U << i));
    }
  }
  days.restMask = c.ext.restDayMask;
  return days;
}

// One day's sessions, from a tap on the year (C3) or its date field: the same
// editable cards the recent list carries, bounded to the day's two local
// midnights, under the day's own heading and ring.
String Connectivity::daySessionsHtml(int32_t day, time_t now, uint32_t openSession) const {
  const CivilDate date = civilDateOf(day);
  struct tm bound{};
  bound.tm_year = date.year - 1900;
  bound.tm_mon = date.month - 1;
  bound.tm_mday = date.day;
  bound.tm_isdst = -1;
  struct tm next = bound;
  const time_t from = mktime(&bound);
  next.tm_mday += 1;
  next.tm_isdst = -1;
  const time_t until = mktime(&next);
  char title[24] = {};
  formatDate(date.year, date.month, date.day, weekdayOfCivilDay(day),
             timeLocale().dateOrder, DateStyle::Weekday, title, sizeof(title));
  String out = "<section id='day' aria-labelledby='day-title'><h2 id='day-title'>Sessions on ";
  out += title;
  out += "</h2>";
  const HistoryStore::SessionDays days = sessionDays(now);
  out += history_->sessionsHtml(from, 20, true, timeLocale(), true, openSession, &days, until);
  out += "</section>";
  return out;
}

// Three registers, and the middle one is the point of the feature: history is
// no longer dropped at ninety days, so the store has an end, and the whole
// value of naming it at 80% is that the owner acts while acting is still free.
//
// The figure is the partition rather than the record file: settings and the
// repair copy share the space, and a warning that quoted only the records would
// under-report the room actually left.
// When the last export was taken: the mark's own time, which is zero when the
// clock was not set at the export (D12).
String Connectivity::lastExportText() const {
  const ExportMark mark = history_->exportMark();
  if (mark.positional && mark.takenAt > 0) {
    return "Last exported " + stampText(static_cast<time_t>(mark.takenAt)) + ".";
  }
  if (mark.positional) {
    return String("Exported before, on a date the cube did not record.");
  }
  return String("Never exported from this cube.");
}

// The battery, said on the dashboard when it needs doing something about, in
// the three states the glass already has (B1, A50): low below 20%, critical at
// the cut-off, and the notice that the battery closed a session. Low is a
// tip card, calm and coral, because it arrives hours before it matters and a
// warning that shouts that early is one the owner learns to scroll past;
// critical and closed are the danger register, as on the glass. Every one
// carries its remedy, which is the rule storageBanner() follows too.
String Connectivity::batteryBanner() const {
  const BatteryReading& cell = hardware_->battery();
  String banner;
  if (live_.batteryClosedAt != 0) {
    banner += "<p class='error'>The battery closed your last session";
    if (live_.batteryClosedAt > 1) {
      banner += " at ";
      banner += clockTextAt(live_.batteryClosedAt);
    }
    banner += " and saved it, so nothing you tracked was lost. "
              "<a href='/history'>See it in History</a>. Plug the cube in to "
              "start another.</p>";
    return banner;
  }
  if (!cell.valid) return banner;
  const BatteryLevel level = batteryLevelFor(cell.millivolts, cell.percent, cell.charging);
  if (level == BatteryLevel::Critical) {
    banner += "<p class='error'>";
    banner += live_.sessionActive
                  ? "The battery is nearly flat. Within a minute the cube saves "
                    "this session and ends it. Plug it in to keep going."
                  : "The battery is nearly flat, so the cube will not start a "
                    "session. Plug it in to start one.";
    banner += "</p>";
    return banner;
  }
  if (level != BatteryLevel::Low) return banner;
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(cell.minutesRemaining, false, remaining, sizeof(remaining));
  banner += "<section class='tip-card battery-tip'><div><h2>Battery is low: ";
  banner += static_cast<unsigned>(cell.percent);
  banner += '%';
  if (cell.minutesRemaining > 0) {
    banner += ", ";
    remaining[0] = static_cast<char>(tolower(remaining[0]));
    banner += remaining;
    banner += " left";
  }
  banner += "</h2><p>";
  banner += live_.sessionActive
                ? "Plug the cube in when this session ends. It keeps timing while it charges."
                : "Plug the cube in before you start a long session. It keeps timing while it charges.";
  banner += "</p></div><a class='button secondary' href='/status#battery'>Battery details</a></section>";
  return banner;
}

String Connectivity::storageBanner() const {
  String banner = storageBannerText();
  if (banner.length() == 0) return banner;
  // Every warning carries its remedy and the one fact that decides whether it
  // is urgent (item 12): when the owner last took a copy.
  banner += "<p class='actions'><span class='muted'>" + lastExportText() +
            "</span> <a class='button' href='/export.csv'>Export now</a></p>";
  return banner;
}

String Connectivity::storageBannerText() const {
  const HistoryStore::StorageUsage usage = history_->usage();
  if (!usage.valid) {
    // A store that cannot be measured is a fault, not a store with room.
    return "<p class='error'>The cube cannot read its storage, so it cannot say "
           "how much history it is holding or whether new sessions are being "
           "saved. Export what you can and restart the cube.</p>";
  }
  if (usage.dropping) {
    // A refused write, which trimming is meant to prevent - so unlike the two
    // messages below this is a fault, and it asks for the deletion rather than
    // only the backup: an export alone leaves the cube unable to record
    // tomorrow.
    return "<p class='error'>Storage is full and the cube could not free any, so " +
           String(usage.droppedRecords) +
           (usage.droppedRecords == 1 ? " session has" : " sessions have") +
           " not been saved since it started. Export your history below, then "
           "delete it from the cube to start recording again.</p>";
  }
  if (usage.trimmed) {
    // Not a threshold but something that has already happened, and it will keep
    // happening - so the message is in the present tense and stays for the life
    // of the store. It does not ask for a deletion: the cube is making its own
    // room and is recording normally.
    return "<p class='error'>Storage is full, so the cube is deleting your "
           "oldest sessions to keep recording. Recent history is safe and "
           "nothing has stopped working, but the earliest weeks are going. "
           "Export below to keep a copy that does not expire.</p>";
  }
  if (usage.nearFull) {
    return "<p class='error'>Storage is " + String(usage.percent) +
           "% full. Nothing has been lost yet, but when it fills the cube will "
           "start deleting your oldest sessions to keep recording. Export now "
           "if you want to keep them.</p>";
  }
  return "";
}

void Connectivity::handleJsonExport() {
  if (!authenticated()) return requireLogin();
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.sendHeader("Content-Disposition", "attachment; filename=pomocube-history.json");
  server_.send(200, "application/json", "");
  server_.sendContent("[");
  bool first = true;
  // Across every segment, oldest first, and CRC-checked on the way past. The
  // old loop admitted any line beginning with a brace, which would have written
  // a torn record into the one copy of this history that outlives the cube.
  //
  // Amendments travel as the lines they are, checksums and all, and between
  // the lines go the place markers that let an import put each one back at
  // the offset its amendments name (version 5).
  history_->forEachExportObject([&](const char* object, size_t length) {
    // The whole store goes out in one turn of the web server, and a long
    // history on a slow link is more than the loop watchdog (LOOP_WATCHDOG_MS)
    // would wait for. Fed per record, as the updater feeds it per chunk.
    feedLoopWDT();
    if (!first) server_.sendContent(",");
    server_.sendContent(object, length);
    first = false;
    // A browser that has gone is not read the rest of the store for nothing.
    return server_.client().connected();
  });
  server_.sendContent("]");
  // Marked after the last record is on the wire, not before, and only if the
  // browser was still there to take it (D13): a stream that failed part way
  // through has not exported anything the delete form should reassure anyone
  // about.
  if (streamDelivered()) history_->markExported(timeValid() ? time(nullptr) : 0);
}

// A record is about 235 bytes at its widest. The cap is generous enough that no
// genuine record approaches it and tight enough that a file of anything else
// cannot grow a String until the heap gives out.
static constexpr size_t IMPORT_MAX_RECORD = 1024;

void Connectivity::importResetParser() {
  importBuffer_ = "";
  importFramer_.reset();
}

void Connectivity::importFeed(const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = static_cast<char>(data[i]);
    switch (importFramer_.feed(c)) {
      case FrameStep::Skip:
        // The array's brackets, the commas and any whitespace between records.
        break;
      case FrameStep::Begin:
        importBuffer_ = c;
        break;
      case FrameStep::Inside:
        importBuffer_ += c;
        // Bounded here rather than in the framer, which holds no buffer of its
        // own. A run of bytes that never closes is the one way a hostile file
        // could grow a String until the heap gives out.
        if (importBuffer_.length() > IMPORT_MAX_RECORD) {
          ++importMalformed_;
          importResetParser();
        }
        break;
      case FrameStep::End:
        importBuffer_ += c;
        history_->importObject(importBuffer_);
        importBuffer_ = "";
        break;
    }
  }
}

void Connectivity::handleImportUpload() {
  HTTPUpload& upload = server_.upload();
  if (upload.status == UPLOAD_FILE_START) {
    // countsAsActivity is false: this is a file arriving, not someone reading a
    // page, and deferring sleep for it would be deferring it for a machine.
    importAuthorised_ = authenticated(false);
    importOpen_ = importAuthorised_ && history_->importBegin();
    importMalformed_ = 0;
    importResetParser();
    return;
  }
  if (!importOpen_) return;  // Refused: the bytes are read and dropped.
  if (upload.status == UPLOAD_FILE_WRITE) {
    // One turn of the web server for the whole file, with a flash write and a
    // storage check per record: fed per chunk, as the updater is.
    feedLoopWDT();
    importFeed(upload.buf, upload.currentSize);
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    // Whatever landed is kept and the store is closed properly. An abandoned
    // upload leaves a shorter history, not a broken one - every record that
    // arrived was checksummed and sealed before the next was read.
    history_->importFinish();
    importOpen_ = false;
  }
}

void Connectivity::handleImportDone() {
  if (!authenticated()) return requireLogin();
  String code;
  if (!importOpen_) {
    // importBegin() refuses a store that is not empty, which is the one outcome
    // worth its own message: the owner has to be told what to do about it
    // rather than shown a count of nothing.
    code = history_->isEmpty() ? "importfailed" : "notempty";
  } else {
    const HistoryStore::ImportResult result = history_->importFinish();
    importOpen_ = false;
    if (result.full) {
      code = "importfull";
    } else if (result.accepted == 0) {
      code = "importnone";
    } else if (result.rejected || importMalformed_ || result.unmatched) {
      code = "importsome";
    } else {
      code = "importdone";
    }
    // The counts belong in the message, and the message is rebuilt on the next
    // page load - so they travel in the redirect rather than in a member that
    // would go stale behind a refresh.
    code += "&n=" + String(result.accepted);
    code += "&bad=" + String(result.rejected + importMalformed_);
    code += "&orph=";
    code += String(result.unmatched);
  }
  server_.sendHeader("Location", "/history?imp=" + code);
  server_.send(302);
}

bool Connectivity::streamDelivered() {
  return server_.client().connected();
}

// UTF-8 with a byte-order mark (D8). Without it Excel opens the file in the
// system code page and an accented client name arrives as mojibake.
void Connectivity::beginCsv(const char* filename, const String& header) {
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.sendHeader("Content-Disposition", String("attachment; filename=") + filename);
  server_.send(200, "text/csv; charset=utf-8", "");
  server_.sendContent("\xEF\xBB\xBF");
  server_.sendContent(header);
}

void Connectivity::handleCsvExport() {
  if (!authenticated()) return requireLogin();
  beginCsv("pomocube-history.csv", HistoryStore::csvHeader());
  const TimeLocale locale = timeLocale();
  history_->csvRows(false, locale, [&](const String& csv) {
    feedLoopWDT();  // as the JSON export: one turn of the server for the store
    server_.sendContent(csv);
    return server_.client().connected();
  });
  // The CSV cannot be imported, but it is still a copy the owner now holds, so
  // it moves the watermark exactly as the JSON does. Refusing to count it would
  // be the cube telling someone who has their data that they do not. Only once
  // it has all arrived, though (D13).
  if (streamDelivered()) history_->markExported(timeValid() ? time(nullptr) : 0);
}

// Work rows only: no session wall time, no breaks. The one file where every
// row is billable-shaped and SUM(duration_hours) is the hours worked (D2).
void Connectivity::handleWorkCsvExport() {
  if (!authenticated()) return requireLogin();
  beginCsv("pomocube-work.csv", HistoryStore::csvHeader());
  const TimeLocale locale = timeLocale();
  history_->csvRows(true, locale, [&](const String& csv) {
    feedLoopWDT();  // as the JSON export: one turn of the server for the store
    server_.sendContent(csv);
    return server_.client().connected();
  });
}

// One row per local day, side and name. Already the pivot an accountant would
// build, and keyed by name so a renamed side keeps its clients apart (D10).
// The summary holds its rows on the heap; if there is no room for them the
// owner is told so plainly, before any of the file has been sent.
//
// A12: range=this-month, last-month or custom (with from and to, YYYY-MM-DD,
// either of which may be left empty) narrows it to an invoice period, and the
// file is named after the period so a month's download does not overwrite the
// last. A range that needs a date the cube does not have, or a custom one that
// does not parse, goes back to the form with the reason rather than quietly
// exporting everything.
void Connectivity::handleSummaryCsvExport() {
  if (!authenticated()) return requireLogin();
  const String period = server_.arg("range");
  const String from = server_.arg("from");
  const String to = server_.arg("to");
  SummaryPeriod which = SummaryPeriod::All;
  if (period == "this-month") which = SummaryPeriod::ThisMonth;
  else if (period == "last-month") which = SummaryPeriod::LastMonth;
  else if (period == "custom") which = SummaryPeriod::Custom;
  int32_t year = 0, month = 0;
  const time_t now = epochNow();
  if (now > 0) {
    struct tm local{};
    localtime_r(&now, &local);
    year = local.tm_year + 1900;
    month = local.tm_mon + 1;
  }
  DayRange range;
  const char* refused = nullptr;
  if ((which == SummaryPeriod::ThisMonth || which == SummaryPeriod::LastMonth) &&
      now <= 0) {
    refused = "noclock";
  } else if (!summaryRange(which, year, month, from.c_str(), to.c_str(), range)) {
    refused = "baddates";
  }
  if (refused) {
    server_.sendHeader("Location", String("/history?summary=") + refused + "#export");
    server_.send(303);
    return;
  }
  String filename = "pomocube-daily-summary";
  if (which == SummaryPeriod::ThisMonth || which == SummaryPeriod::LastMonth) {
    if (which == SummaryPeriod::LastMonth && --month == 0) {
      month = 12;
      --year;
    }
    char label[12];
    snprintf(label, sizeof(label), "-%04d-%02d", static_cast<int>(year),
             static_cast<int>(month));
    filename += label;
  } else if (which == SummaryPeriod::Custom) {
    // Validated by summaryRange(), so only digits and hyphens reach the header.
    filename += '-';
    filename += from.length() ? from : String("start");
    filename += "-to-";
    filename += to.length() ? to : String("now");
  }
  filename += ".csv";
  const bool sent = history_->daySummaryCsv(
      timeLocale(),
      [&]() { beginCsv(filename.c_str(), HistoryStore::summaryCsvHeader()); },
      [&](const String& row) { server_.sendContent(row); }, range);
  if (!sent) {
    server_.send(503, "text/plain; charset=utf-8",
                 "The cube is short of memory for the daily summary just now. "
                 "Try again in a minute.");
  }
}

// Every outcome is named. This used to redirect to an unchanged page whether
// the word was wrong, the word was right and the erase failed, or the erase
// succeeded on an already-empty store - three very different things that all
// looked like a broken button.
void Connectivity::handleDeleteHistory() {
  if (!authenticated()) return requireLogin();
  String code;
  if (server_.arg("confirm") != "DELETE") {
    code = "mismatch";
  } else {
    code = history_->clear() ? "done" : "failed";
  }
  server_.sendHeader("Location", "/history?del=" + code);
  server_.send(303);
}

// ---------------------------------------------------------------------------
// History editing (B11)
// ---------------------------------------------------------------------------
// Four small routes rather than one with an action field: each does one thing,
// and a form that names its route is a form whose outcome can be said in one
// sentence. Every one appends an amendment and never rewrites a record, so
// every one can be undone from the row it changed.
//
// The place comes from a hidden field the page wrote, which makes it owner
// input like any other: parsed strictly here, then matched against the
// checksum of the line actually at that place before anything is written.

bool Connectivity::amendPlace(HistoryStore::Place& place) {
  const String token = server_.arg("p");
  if (token.length() == 0 || token.length() > 30) return false;
  return parseHistoryPlaceToken(token.c_str(), place.segment, place.offset, place.crc);
}

void Connectivity::amendRedirect(const char* code, const HistoryStore::Place& place,
                                 HistoryStore::AmendResult result, const char* extra) {
  const char* outcome = code;
  if (result == HistoryStore::AmendResult::NotFound) outcome = "notfound";
  else if (result == HistoryStore::AmendResult::Failed) outcome = "failed";
  String location;
  location.reserve(64);
  location += "/history?amend=";
  location += outcome;
  if (extra && result == HistoryStore::AmendResult::Done) {
    location += "&at=";
    location += extra;
  }
  const uint32_t session = place.segment ? history_->sessionIdAt(place) : 0;
  if (session) {
    location += "&s=";
    location += String(session);
    location += "#session-";
    location += String(session);
  }
  server_.sendHeader("Location", location);
  server_.send(303);
}

void Connectivity::handleHistoryExclude() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  const HistoryStore::AmendResult result = history_->exclude(place);
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "refused" : "excluded", place,
                result);
}

void Connectivity::handleHistoryRestore() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  const HistoryStore::AmendResult result = history_->restore(place);
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "refused" : "restored", place,
                result);
}

void Connectivity::handleHistoryTrim() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  // Edit sends both ends; a form from before it sent only "until". A field
  // that is absent leaves its end as recorded (hour 24 says so), but one that
  // is present has to be a time - an empty end is not "keep the end".
  uint8_t fromHour = 24, fromMinute = 0, untilHour = 24, untilMinute = 0;
  const bool hasFrom = server_.hasArg("from");
  const String fromClock = server_.arg("from");
  const String untilClock = server_.arg("until");
  if ((hasFrom && (fromClock.length() > 8 ||
                   !parseClockInput(fromClock.c_str(), fromHour, fromMinute))) ||
      untilClock.length() > 8 ||
      !parseClockInput(untilClock.c_str(), untilHour, untilMinute)) {
    // Not an amendment that failed but one that was never asked for properly;
    // the page reopens on the row with the time fields still there.
    return amendRedirect("badtime", place, HistoryStore::AmendResult::Refused);
  }
  int64_t from = 0, until = 0;
  const HistoryStore::AmendResult result =
      history_->trimTo(place, fromHour, fromMinute, untilHour, untilMinute, from, until);
  if (result == HistoryStore::AmendResult::Unchanged) {
    return amendRedirect("unchanged", place, HistoryStore::AmendResult::Done);
  }
  // The kept times as "HHMM-HHMM", for the sentence that says what was done.
  char at[12] = "";
  if (result == HistoryStore::AmendResult::Done) {
    auto minuteOfDay = [](int64_t local) {
      return static_cast<unsigned>((((local % 86400) + 86400) % 86400) / 60);
    };
    const unsigned a = minuteOfDay(from), b = minuteOfDay(until);
    snprintf(at, sizeof(at), "%02u%02u-%02u%02u", a / 60, a % 60, b / 60, b % 60);
  }
  amendRedirect(result == HistoryStore::AmendResult::Refused ? "trimrange" : "trimmed", place,
                result, at);
}

void Connectivity::handleHistoryNote() {
  if (!authenticated()) return requireLogin();
  HistoryStore::Place place;
  if (!amendPlace(place)) return amendRedirect("notfound", place, HistoryStore::AmendResult::NotFound);
  String text = server_.arg("note");
  text.trim();
  // Bounded again in note(), to characters rather than bytes; this only keeps
  // a pasted essay from being carried any further than the handler.
  if (text.length() > HISTORY_NOTE_MAX_BYTES) text.remove(HISTORY_NOTE_MAX_BYTES);
  const uint32_t session = history_->sessionIdAt(place);
  if (text.length() == 0 && session && history_->noteFor(session).length() == 0) {
    // Clearing a note that is not there writes nothing, and says so.
    return amendRedirect("noteempty", place, HistoryStore::AmendResult::Done);
  }
  const HistoryStore::AmendResult result = history_->note(place, text.c_str());
  amendRedirect(result == HistoryStore::AmendResult::Refused
                    ? "refused"
                    : (text.length() ? "noted" : "unnoted"),
                place, result);
}

String Connectivity::amendNotice(const String& code, const String& at, bool& ok) const {
  ok = true;
  if (code == "excluded") {
    return "Timer removed. It counts towards no total and no export now; "
           "<b>Undo</b> on its row brings it back.";
  }
  if (code == "restored") {
    return "Timer restored. It counts exactly as it was recorded again.";
  }
  if (code == "trimmed") {
    String text = "Timer changed";
    // "HHMM-HHMM", digits only, so nothing from the address reaches the page.
    bool digits = at.length() == 9 && at[4] == '-';
    for (uint8_t i = 0; digits && i < 9; ++i) {
      if (i != 4 && (at[i] < '0' || at[i] > '9')) digits = false;
    }
    if (digits) {
      const unsigned values[4] = {
          static_cast<unsigned>(at.substring(0, 2).toInt()),
          static_cast<unsigned>(at.substring(2, 4).toInt()),
          static_cast<unsigned>(at.substring(5, 7).toInt()),
          static_cast<unsigned>(at.substring(7, 9).toInt())};
      if (values[0] < 24 && values[1] < 60 && values[2] < 24 && values[3] < 60) {
        char clock[12];
        text += " to ";
        formatClock(static_cast<uint8_t>(values[0]), static_cast<uint8_t>(values[1]),
                    timeLocale().clockFormat, clock, sizeof(clock));
        text += clock;
        text += " &ndash; ";
        formatClock(static_cast<uint8_t>(values[2]), static_cast<uint8_t>(values[3]),
                    timeLocale().clockFormat, clock, sizeof(clock));
        text += clock;
      }
    }
    text += ". The minutes cut from it count towards nothing; <b>Restore recorded "
            "times</b> under its <b>Edit</b> puts them back.";
    return text;
  }
  if (code == "unchanged") {
    return "Nothing was changed: the start and end were already as recorded.";
  }
  if (code == "noted") return "Note saved. It shows on the session and in the CSV exports.";
  if (code == "unnoted") return "Note removed from the session.";
  if (code == "noteempty") return "Nothing was saved: the note was empty.";
  ok = false;
  if (code == "badtime") {
    return "Nothing was changed. Give the start and end as times of day, such as 17:00.";
  }
  if (code == "trimrange") {
    return "Nothing was changed. A timer can only be shortened: its start and end "
           "have to fall inside the times the cube recorded, with the start first.";
  }
  if (code == "refused") {
    return "Nothing was changed. That change cannot be made to this record.";
  }
  if (code == "notfound") {
    return "Nothing was changed. That record is not where this page last saw it — "
           "the history has changed since the page was loaded. The list below is "
           "current; try again from it.";
  }
  if (code == "failed") {
    return "Nothing was changed: the cube could not write to its history. Try "
           "again, and restart the cube from its menu if it keeps failing.";
  }
  return String();
}

String Connectivity::historyNotice(const String& code) {
  if (code == "mismatch") {
    return "Nothing was deleted. The confirmation has to be the word DELETE in "
           "capitals, on its own.";
  }
  if (code == "failed") {
    return "The cube could not erase its history file. Nothing was removed. "
           "Try again, and restart the cube from its menu if it keeps failing.";
  }
  return String();
}

// Every outcome names what is now on the cube, because an import is the one
// action here whose result the owner cannot see by looking at the page it
// returns to - a restored history looks exactly like a recorded one.
String Connectivity::importNotice(const String& code, uint32_t accepted,
                                  uint32_t bad, uint32_t unmatched) {
  if (code == "notempty") {
    return "Nothing was imported. An import has to be the oldest history on the "
           "cube, so it can only go onto an empty one — export what is here if "
           "you have not already, then use Delete history below and import "
           "again.";
  }
  if (code == "importfailed") {
    return "The cube could not open its history store to import into. Nothing "
           "was changed. Restart the cube (Device, Restart) and try again.";
  }
  if (code == "importnone") {
    return bad ? "Nothing was imported: all " + String(bad) +
                     " records in that file were refused. A record is refused "
                     "when it fails its checksum, which usually means the file "
                     "was edited or is not a cube export, or when it was "
                     "recorded before firmware 1.0, which this cube no longer "
                     "reads."
               : String("Nothing was imported. That file contained no records "
                        "the cube recognised — it needs the JSON export, not "
                        "the CSV.");
  }
  if (code == "importfull") {
    return "The cube filled up part way through, so " + String(accepted) +
           " records were imported and the rest of the file was not. What "
           "landed is the oldest part of the history, and it is intact.";
  }
  if (code == "importsome") {
    String notice = String(accepted);
    notice += " records imported.";
    if (bad) {
      notice += " ";
      notice += String(bad);
      notice += " were refused because they failed their checksum or were "
                "recorded before firmware 1.0 — those are skipped rather than "
                "guessed at, so what is on the cube is only what it could verify.";
    }
    // An exclusion, trim or note that names a record the file does not hold -
    // usually one the old cube had already deleted to make room. Refused
    // rather than applied to whatever is there instead.
    if (unmatched) {
      notice += " ";
      notice += String(unmatched);
      notice += unmatched == 1 ? " edit was" : " edits were";
      notice += " left out because the record it changes is not in the file, "
                "so nothing else was changed in its place.";
    }
    return notice;
  }
  if (code == "importdone") {
    return String(accepted) +
           " records imported and every one verified. Your history is on this "
           "cube.";
  }
  return String();
}
