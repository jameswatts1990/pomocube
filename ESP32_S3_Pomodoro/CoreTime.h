#pragma once

// Time and locale: clock and date wording, time zones, local days, and the
// clock a browser offers.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreSettings.h"

// ---------------------------------------------------------------------------
// Clock and date wording (A39, A40)
// ---------------------------------------------------------------------------
// One formatter for a time of day and one for a date, and every surface - the
// glass, the pages, the CSV - goes through them. Before this each surface
// carried its own strftime pattern, and a setting honoured by four of them
// and forgotten by the fifth is the bug this section exists to make
// impossible.
//
// Months and weekdays are spelled here rather than taken from strftime's %b
// and %a: the cube has one language, and a host test that compared against the
// C library's locale would be testing the machine it ran on.
struct TimeLocale {
  uint8_t clockFormat = CLOCK_FORMAT_24H;
  uint8_t dateOrder = DATE_ORDER_DAY_MONTH;
  uint8_t weekStart = WEEK_START_MONDAY;
};

inline TimeLocale timeLocaleOf(const ExtendedSettings& s) {
  TimeLocale locale;
  locale.clockFormat = s.clockFormat == CLOCK_FORMAT_12H ? CLOCK_FORMAT_12H
                                                         : CLOCK_FORMAT_24H;
  locale.dateOrder = s.dateOrder == DATE_ORDER_MONTH_DAY ? DATE_ORDER_MONTH_DAY
                                                         : DATE_ORDER_DAY_MONTH;
  locale.weekStart =
      s.weekStart == WEEK_START_SUNDAY ? WEEK_START_SUNDAY : WEEK_START_MONDAY;
  return locale;
}

// A time of day in two parts, because the glass draws them in two faces: the
// 24 pt face carries the digits and the colon and nothing else (DESIGN.md 8),
// so "pm" is set beside it in the 9 pt face. suffix is empty on a 24-hour
// clock. The hour is not padded on a 12-hour clock - "9:05 am", as it is
// written - and always is on a 24-hour one, where "09:05" is the convention.
struct ClockText {
  char digits[9];  // "13:05", "1:05", or with seconds "1:05:09"
  char suffix[3];  // "am", "pm" or ""
};

inline ClockText clockText(uint8_t hour, uint8_t minute, uint8_t clockFormat,
                           int8_t second = -1) {
  ClockText out;
  memset(&out, 0, sizeof(out));
  hour = static_cast<uint8_t>(hour % 24);
  minute = static_cast<uint8_t>(minute % 60);
  unsigned shown = hour;
  if (clockFormat == CLOCK_FORMAT_12H) {
    // 00:xx is 12:xx am and 12:xx is 12:xx pm: there is no hour zero on a
    // 12-hour clock, which is the case a modulo alone gets wrong.
    shown = hour % 12 == 0 ? 12u : hour % 12u;
    memcpy(out.suffix, hour < 12 ? "am" : "pm", 3);
  }
  const char* pattern = clockFormat == CLOCK_FORMAT_12H ? "%u:%02u" : "%02u:%02u";
  int used = snprintf(out.digits, sizeof(out.digits), pattern, shown,
                      static_cast<unsigned>(minute));
  if (second >= 0 && used > 0 && static_cast<size_t>(used) < sizeof(out.digits)) {
    snprintf(out.digits + used, sizeof(out.digits) - static_cast<size_t>(used),
             ":%02u", static_cast<unsigned>(second % 60));
  }
  return out;
}

// The same time as one line, for anywhere both parts share a face: "13:05" or
// "1:05 pm".
inline void formatClock(uint8_t hour, uint8_t minute, uint8_t clockFormat,
                        char* out, size_t size, int8_t second = -1) {
  if (out == nullptr || size == 0) return;
  const ClockText parts = clockText(hour, minute, clockFormat, second);
  if (parts.suffix[0]) {
    snprintf(out, size, "%s %s", parts.digits, parts.suffix);
  } else {
    snprintf(out, size, "%s", parts.digits);
  }
}

inline const char* monthAbbrev(uint8_t month) {  // 1..12
  static const char* const NAMES[12] = {"Jan", "Feb", "Mar", "Apr",
                                        "May", "Jun", "Jul", "Aug",
                                        "Sep", "Oct", "Nov", "Dec"};
  return month >= 1 && month <= 12 ? NAMES[month - 1] : "";
}

inline const char* weekdayAbbrev(uint8_t weekday) {  // 0 = Sunday, as tm_wday
  static const char* const NAMES[7] = {"Sun", "Mon", "Tue", "Wed",
                                       "Thu", "Fri", "Sat"};
  return weekday < 7 ? NAMES[weekday] : "";
}

// In full, for the rest days on Sides and the weekly review's best day.
inline const char* weekdayName(uint8_t weekday) {  // 0 = Sunday, as tm_wday
  static const char* const NAMES[7] = {"Sunday",   "Monday", "Tuesday",
                                       "Wednesday", "Thursday", "Friday",
                                       "Saturday"};
  return weekday < 7 ? NAMES[weekday] : "";
}

// How a date is written. The day is never padded in words - "3 Mar", not
// "03 Mar" - and always is in figures, where a column of them should line up.
enum class DateStyle : uint8_t {
  Short,    // "3 Mar"        / "Mar 3"
  Weekday,  // "Tue 3 Mar"    / "Tue Mar 3"
  Long,     // "3 Mar 2026"   / "Mar 3, 2026"
  Numeric,  // "03/03/2026"   / "03/03/2026", day or month first
};

inline void formatDate(int32_t year, uint8_t month, uint8_t day,
                       uint8_t weekday, uint8_t dateOrder, DateStyle style,
                       char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  const bool monthFirst = dateOrder == DATE_ORDER_MONTH_DAY;
  const char* mon = monthAbbrev(month);
  const unsigned d = day;
  switch (style) {
    case DateStyle::Short:
      if (monthFirst) snprintf(out, size, "%s %u", mon, d);
      else snprintf(out, size, "%u %s", d, mon);
      return;
    case DateStyle::Weekday:
      if (monthFirst) snprintf(out, size, "%s %s %u", weekdayAbbrev(weekday), mon, d);
      else snprintf(out, size, "%s %u %s", weekdayAbbrev(weekday), d, mon);
      return;
    case DateStyle::Long:
      if (monthFirst) snprintf(out, size, "%s %u, %ld", mon, d, static_cast<long>(year));
      else snprintf(out, size, "%u %s %ld", d, mon, static_cast<long>(year));
      return;
    case DateStyle::Numeric:
      snprintf(out, size, "%02u/%02u/%04ld", monthFirst ? month : d,
               monthFirst ? d : month, static_cast<long>(year));
      return;
  }
  out[0] = '\0';
}

// Days since the start of the week the given weekday falls in. tm_wday counts
// from Sunday, so on a Monday-start week a Sunday is six days in - the last day
// of the week that began on Monday, not the first of the one starting tomorrow.
constexpr uint8_t daysIntoWeek(uint8_t weekday, uint8_t weekStart) {
  return static_cast<uint8_t>(weekStart == WEEK_START_SUNDAY
                                  ? weekday % 7
                                  : (weekday % 7 + 6) % 7);
}

static_assert(daysIntoWeek(0, WEEK_START_MONDAY) == 6 &&
                  daysIntoWeek(1, WEEK_START_MONDAY) == 0 &&
                  daysIntoWeek(0, WEEK_START_SUNDAY) == 0 &&
                  daysIntoWeek(6, WEEK_START_SUNDAY) == 6,
              "a Sunday ends a Monday week and starts a Sunday one");

// The weekday of a civil day number (days since 1 January 1970, a Thursday),
// tm_wday's convention. For the summary CSV, whose rows carry a day number and
// no struct tm.
constexpr uint8_t weekdayOfCivilDay(int32_t day) {
  return static_cast<uint8_t>(((day % 7) + 7 + 4) % 7);
}

// The calendar date of a civil day number: civilDayNumber() turned round
// (Howard Hinnant's days_from_civil inverse), for the year's month labels and
// cells, which step through days rather than struct tm fields.
struct CivilDate {
  int32_t year = 1970;
  uint8_t month = 1;  // 1..12
  uint8_t day = 1;    // 1..31
};

constexpr CivilDate civilDateOf(int32_t days) {
  const int64_t z = static_cast<int64_t>(days) + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t d = doy - (153 * mp + 2) / 5 + 1;
  const int64_t m = mp < 10 ? mp + 3 : mp - 9;
  CivilDate date;
  date.year = static_cast<int32_t>(yoe + era * 400 + (m <= 2 ? 1 : 0));
  date.month = static_cast<uint8_t>(m);
  date.day = static_cast<uint8_t>(d);
  return date;
}

// ---------------------------------------------------------------------------
// Daily focus statistics
// ---------------------------------------------------------------------------
// The standby face carries two figures: tracked work today, and the run of
// consecutive days with work behind it. Both are questions about local calendar
// days rather than about elapsed seconds, so a day is identified by its civil
// date instead of by dividing a difference by 86400. Under the default
// Europe/London zone that division is wrong twice a year - one day is 23 hours
// long and another 25 - which would file a late-evening session under the wrong
// date and break a streak for a reason nothing on the glass could explain.

// Days since 1970-01-01 in the proleptic Gregorian calendar, after Howard
// Hinnant's days_from_civil. month is 1-12 and day is 1-31 as printed, not as
// struct tm holds them.
constexpr int32_t civilDayNumber(int32_t year, int32_t month, int32_t day) {
  const int32_t shifted = year - (month <= 2 ? 1 : 0);
  const int32_t era = (shifted >= 0 ? shifted : shifted - 399) / 400;
  const int32_t yearOfEra = shifted - era * 400;                     // [0, 399]
  const int32_t dayOfYear =
      (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;      // [0, 365]
  const int32_t dayOfEra =
      yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + dayOfEra - 719468;
}

// When the glass warns, and when the cube closes a session on its own. Both read
// nothing below 2500 mV as a reading at all: a cube on USB with no cell, or one
// whose gauge has not sampled yet, reports a figure that means "unknown", and a
// warning on every such cube would be noise the owner learns to ignore.
//
// 3450 mV is where the discharge curve has under five per cent left and the cell
// starts to fall away under the radio's transmit peaks; closing the session
// there leaves charge to write it, which a brown-out a few minutes later would
// not.
// A clock offered by a browser, accepted only while the cube has no time of its
// own (see Connectivity::handleClock). Bounded so that a page with a wildly
// wrong clock - or a hostile one - cannot stamp history with a year nobody
// lived: anything before this firmware existed or past 2100 is refused.
constexpr int64_t BROWSER_CLOCK_EARLIEST = 1767225600;  // 2026-01-01T00:00:00Z

constexpr int64_t BROWSER_CLOCK_LATEST = 4102444800;    // 2100-01-01T00:00:00Z

constexpr bool browserClockAcceptable(int64_t epochSeconds) {
  return epochSeconds >= BROWSER_CLOCK_EARLIEST && epochSeconds < BROWSER_CLOCK_LATEST;
}

// Floor division, so a local time before 1970 still lands on its own day.
constexpr int32_t localDayOf(int64_t localSeconds) {
  return static_cast<int32_t>(localSeconds >= 0
                                  ? localSeconds / 86400
                                  : -((-localSeconds + 86399) / 86400));
}

// ---------------------------------------------------------------------------
// Time zones
// ---------------------------------------------------------------------------
// Human-readable zones over the POSIX TZ strings configTzTime() and tzset()
// need. Labels carry the standard-time offset - the daylight-saving rules in
// the value move the clock on their own - and name cities rather than the
// abbreviations, because "UTC+1 · Paris, Berlin" is answerable at setup while
// "CET-1CEST,M3.5.0,M10.5.0/3" is not. Anything outside the list is still
// reachable through the custom option, which takes a raw POSIX string. Every
// offset in use has a row, part-hour ones included (Marquesas, Eucla, Lord
// Howe, Chatham), so only a zone with unusual rules needs the custom option.
//
// Here rather than in Connectivity.cpp so the host tests can hold the table to
// the rules it claims: Mexico City was once listed under US daylight saving,
// which it abolished in 2022, and the Azores were given none at all.
//
// `iana` lists the browser zone names (Intl's timeZone) each entry stands for,
// space-separated, so first-time setup can preselect the owner's zone.
//
// Cairo, Jerusalem and Santiago change at hours past 24, or at 24 itself
// (Jerusalem's "M3.4.4/26" is the fourth Thursday of March plus 26 hours: the
// Friday at 02:00). newlib does not document that, but its source accepts it:
// Espressif's fork, on its esp-4.3.0 and esp-4.6.0 branches, reads the hour
// with sscanf "%hu" and no range check, and __tzcalc_limits adds the seconds
// to the day's midnight. posixZoneOffsetAt() models exactly that, and the host
// tests hold all three to their real 2026 changes. HARDWARE_TEST_PLAN.md has a
// board check that the toolchain built into core 3.3.11 behaves the same.
struct TimezoneChoice {
  const char* label;
  const char* posix;
  const char* iana;
};

constexpr TimezoneChoice TIMEZONE_CHOICES[] = {
    {"UTC-12 · Baker Island (no daylight saving)", "<-12>12", "Etc/GMT+12"},
    {"UTC-11 · Pago Pago, Niue (SST)", "SST11",
     "Pacific/Pago_Pago Pacific/Midway Pacific/Niue"},
    {"UTC-10 · Honolulu (HST)", "HST10", "Pacific/Honolulu"},
    {"UTC-9:30 · Marquesas Islands", "<-0930>9:30", "Pacific/Marquesas"},
    {"UTC-9 · Anchorage (AKST/AKDT)", "AKST9AKDT,M3.2.0,M11.1.0",
     "America/Anchorage America/Juneau America/Sitka America/Nome"},
    {"UTC-8 · Los Angeles, Vancouver (PST/PDT)", "PST8PDT,M3.2.0,M11.1.0",
     "America/Los_Angeles America/Vancouver America/Tijuana"},
    {"UTC-7 · Denver, Calgary (MST/MDT)", "MST7MDT,M3.2.0,M11.1.0",
     "America/Denver America/Edmonton America/Boise"},
    {"UTC-7 · Phoenix (MST, no daylight saving)", "MST7",
     "America/Phoenix America/Hermosillo"},
    {"UTC-6 · Chicago, Winnipeg (CST/CDT)", "CST6CDT,M3.2.0,M11.1.0",
     "America/Chicago America/Winnipeg"},
    {"UTC-6 · Mexico City, Guatemala (CST, no daylight saving)", "CST6",
     "America/Mexico_City America/Monterrey America/Guatemala "
     "America/Costa_Rica America/El_Salvador America/Regina"},
    {"UTC-5 · New York, Toronto (EST/EDT)", "EST5EDT,M3.2.0,M11.1.0",
     "America/New_York America/Toronto America/Detroit"},
    {"UTC-5 · Bogotá, Lima, Panama (no daylight saving)", "<-05>5",
     "America/Bogota America/Lima America/Guayaquil America/Panama "
     "America/Cancun America/Jamaica"},
    {"UTC-4 · Halifax (AST/ADT)", "AST4ADT,M3.2.0,M11.1.0",
     "America/Halifax Atlantic/Bermuda"},
    {"UTC-4 · Santiago (summer UTC-3)", "<-04>4<-03>,M9.1.6/24,M4.1.6/24",
     "America/Santiago"},
    {"UTC-4 · Caracas, La Paz, Puerto Rico", "<-04>4",
     "America/Caracas America/La_Paz America/Puerto_Rico "
     "America/Santo_Domingo America/Manaus"},
    {"UTC-3:30 · St John's (NST/NDT)", "NST3:30NDT,M3.2.0,M11.1.0",
     "America/St_Johns"},
    {"UTC-3 · São Paulo, Buenos Aires", "<-03>3",
     "America/Sao_Paulo America/Argentina/Buenos_Aires America/Montevideo"},
    {"UTC-2 · South Georgia, Fernando de Noronha", "<-02>2",
     "Atlantic/South_Georgia America/Noronha"},
    {"UTC-1 · Cape Verde (no daylight saving)", "<-01>1",
     "Atlantic/Cape_Verde"},
    {"UTC-1 · Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1", "Atlantic/Azores"},
    {"UTC+0 · London, Dublin, Lisbon (GMT/BST)", "GMT0BST,M3.5.0/1,M10.5.0",
     "Europe/London Europe/Dublin Europe/Lisbon Atlantic/Madeira "
     "Atlantic/Canary Atlantic/Faroe Europe/Jersey Europe/Guernsey "
     "Europe/Isle_of_Man"},
    {"UTC+0 · UTC (no daylight saving)", "UTC0",
     "UTC Etc/UTC Africa/Abidjan Africa/Accra Atlantic/Reykjavik"},
    {"UTC+1 · Paris, Berlin, Madrid, Rome (CET/CEST)",
     "CET-1CEST,M3.5.0,M10.5.0/3",
     "Europe/Paris Europe/Berlin Europe/Madrid Europe/Rome Europe/Amsterdam "
     "Europe/Brussels Europe/Vienna Europe/Zurich Europe/Stockholm "
     "Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague "
     "Europe/Budapest"},
    {"UTC+1 · Lagos, Algiers, Tunis (no daylight saving)", "WAT-1",
     "Africa/Lagos Africa/Algiers Africa/Tunis Africa/Kinshasa"},
    {"UTC+2 · Athens, Helsinki, Kyiv (EET/EEST)",
     "EET-2EEST,M3.5.0/3,M10.5.0/4",
     "Europe/Athens Europe/Helsinki Europe/Kyiv Europe/Kiev Europe/Bucharest "
     "Europe/Sofia Europe/Riga Europe/Tallinn Europe/Vilnius"},
    {"UTC+2 · Cairo (EET/EEST)", "EET-2EEST,M4.5.5/0,M10.5.4/24",
     "Africa/Cairo"},
    {"UTC+2 · Jerusalem (IST/IDT)", "IST-2IDT,M3.4.4/26,M10.5.0",
     "Asia/Jerusalem Asia/Tel_Aviv"},
    {"UTC+2 · Johannesburg (SAST)", "SAST-2",
     "Africa/Johannesburg Africa/Harare Africa/Maputo"},
    {"UTC+3 · Istanbul, Moscow, Nairobi", "<+03>-3",
     "Europe/Istanbul Europe/Moscow Africa/Nairobi Asia/Riyadh Asia/Baghdad "
     "Asia/Qatar Europe/Minsk"},
    {"UTC+3:30 · Tehran", "<+0330>-3:30", "Asia/Tehran"},
    {"UTC+4 · Dubai, Abu Dhabi", "<+04>-4",
     "Asia/Dubai Asia/Muscat Asia/Baku Asia/Tbilisi Asia/Yerevan"},
    {"UTC+4:30 · Kabul", "<+0430>-4:30", "Asia/Kabul"},
    {"UTC+5 · Karachi, Tashkent, Almaty", "<+05>-5",
     "Asia/Karachi Asia/Tashkent Indian/Maldives Asia/Almaty"},
    {"UTC+5:30 · Delhi, Mumbai, Colombo (IST)", "IST-5:30",
     "Asia/Kolkata Asia/Calcutta Asia/Colombo"},
    {"UTC+5:45 · Kathmandu", "<+0545>-5:45", "Asia/Kathmandu Asia/Katmandu"},
    {"UTC+6 · Dhaka, Bishkek", "<+06>-6", "Asia/Dhaka Asia/Bishkek"},
    {"UTC+6:30 · Yangon", "<+0630>-6:30", "Asia/Yangon Asia/Rangoon"},
    {"UTC+7 · Bangkok, Jakarta, Hanoi", "<+07>-7",
     "Asia/Bangkok Asia/Jakarta Asia/Ho_Chi_Minh Asia/Saigon"},
    {"UTC+8 · Singapore, Hong Kong, Beijing, Perth", "<+08>-8",
     "Asia/Singapore Asia/Hong_Kong Asia/Shanghai Asia/Taipei Asia/Manila "
     "Asia/Kuala_Lumpur Australia/Perth"},
    {"UTC+8:45 · Eucla", "<+0845>-8:45", "Australia/Eucla"},
    {"UTC+9 · Tokyo, Seoul", "<+09>-9", "Asia/Tokyo Asia/Seoul"},
    {"UTC+9:30 · Darwin (ACST, no daylight saving)", "ACST-9:30",
     "Australia/Darwin"},
    {"UTC+9:30 · Adelaide (ACST/ACDT)", "ACST-9:30ACDT,M10.1.0,M4.1.0/3",
     "Australia/Adelaide Australia/Broken_Hill"},
    {"UTC+10 · Brisbane (AEST, no daylight saving)", "AEST-10",
     "Australia/Brisbane Pacific/Guam Pacific/Port_Moresby"},
    {"UTC+10 · Sydney, Melbourne (AEST/AEDT)", "AEST-10AEDT,M10.1.0,M4.1.0/3",
     "Australia/Sydney Australia/Melbourne Australia/Canberra "
     "Australia/Hobart"},
    {"UTC+10:30 · Lord Howe Island", "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0",
     "Australia/Lord_Howe"},
    {"UTC+11 · Nouméa, Solomon Islands", "<+11>-11",
     "Pacific/Noumea Pacific/Guadalcanal Pacific/Efate"},
    {"UTC+12 · Fiji, Kamchatka, Marshall Islands", "<+12>-12",
     "Pacific/Fiji Asia/Kamchatka Pacific/Majuro Pacific/Tarawa"},
    {"UTC+12 · Auckland (NZST/NZDT)", "NZST-12NZDT,M9.5.0,M4.1.0/3",
     "Pacific/Auckland"},
    {"UTC+12:45 · Chatham Islands",
     "<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45", "Pacific/Chatham"},
    {"UTC+13 · Tonga, Samoa (no daylight saving)", "<+13>-13",
     "Pacific/Tongatapu Pacific/Apia Pacific/Fakaofo"},
    {"UTC+14 · Kiritimati", "<+14>-14", "Pacific/Kiritimati"},
};

// The zone a new cube starts in. First-time setup offers the browser's own
// zone in its place while this is still what is saved.
constexpr char FACTORY_TIMEZONE[] = "GMT0BST,M3.5.0/1,M10.5.0";

constexpr size_t TIMEZONE_CHOICE_COUNT =
    sizeof(TIMEZONE_CHOICES) / sizeof(TIMEZONE_CHOICES[0]);

// What a POSIX TZ string says about the offsets, in minutes EAST of UTC - the
// sign people say aloud. POSIX writes it the other way round (west positive),
// which is why "CET-1" is an hour ahead. A string with a daylight name but no
// explicit daylight offset is one hour ahead of standard, as POSIX specifies.
struct ZoneOffsets {
  bool valid = false;
  bool daylight = false;
  int16_t standardEast = 0;
  int16_t daylightEast = 0;
};

namespace zone_detail {
// Skips a zone abbreviation: three or more letters, or anything in <...>.
inline const char* skipZoneName(const char* text) {
  if (*text == '<') {
    const char* close = strchr(text, '>');
    return close ? close + 1 : nullptr;
  }
  const char* start = text;
  while ((*text >= 'A' && *text <= 'Z') || (*text >= 'a' && *text <= 'z')) ++text;
  return text - start >= 3 ? text : nullptr;
}
// [+-]hh[:mm[:ss]], as minutes west. Returns the end, or nullptr.
inline const char* parseOffset(const char* text, int32_t& minutesWest) {
  int32_t sign = 1;
  if (*text == '+' || *text == '-') {
    if (*text == '-') sign = -1;
    ++text;
  }
  if (*text < '0' || *text > '9') return nullptr;
  int32_t hours = 0;
  while (*text >= '0' && *text <= '9') hours = hours * 10 + (*text++ - '0');
  int32_t minutes = 0;
  if (*text == ':') {
    ++text;
    while (*text >= '0' && *text <= '9') minutes = minutes * 10 + (*text++ - '0');
    if (*text == ':') {
      ++text;
      while (*text >= '0' && *text <= '9') ++text;
    }
  }
  if (hours > 24 || minutes > 59) return nullptr;
  minutesWest = sign * (hours * 60 + minutes);
  return text;
}
}  // namespace zone_detail

inline ZoneOffsets posixZoneOffsets(const char* tz) {
  ZoneOffsets result;
  if (tz == nullptr) return result;
  const char* cursor = zone_detail::skipZoneName(tz);
  if (cursor == nullptr) return result;
  int32_t standardWest = 0;
  cursor = zone_detail::parseOffset(cursor, standardWest);
  if (cursor == nullptr) return result;
  result.valid = true;
  result.standardEast = static_cast<int16_t>(-standardWest);
  result.daylightEast = result.standardEast;
  if (*cursor == '\0' || *cursor == ',') return result;
  const char* afterName = zone_detail::skipZoneName(cursor);
  if (afterName == nullptr) {
    result.valid = false;
    return result;
  }
  result.daylight = true;
  result.daylightEast = static_cast<int16_t>(result.standardEast + 60);
  int32_t daylightWest = 0;
  const char* afterOffset = zone_detail::parseOffset(afterName, daylightWest);
  if (afterOffset != nullptr) {
    result.daylightEast = static_cast<int16_t>(-daylightWest);
  }
  return result;
}

namespace zone_detail {
// Mm.w.d[/time], the only rule form the table uses. The time is read as
// newlib reads it: unsigned hours with no upper bound, then optional minutes
// and seconds. newlib reads a signed hour with "%hu", which wraps "-1" to
// 65535, so a sign is refused here rather than modelled.
struct ZoneRule {
  int32_t month = 0, week = 0, weekday = 0;
  int32_t seconds = 7200;  // POSIX's default, 02:00.
};
inline const char* parseRule(const char* text, ZoneRule& rule) {
  rule = ZoneRule{};
  if (text == nullptr || *text != 'M') return nullptr;
  ++text;
  int32_t* fields[3] = {&rule.month, &rule.week, &rule.weekday};
  for (int i = 0; i < 3; ++i) {
    if (i > 0) {
      if (*text != '.') return nullptr;
      ++text;
    }
    if (*text < '0' || *text > '9') return nullptr;
    while (*text >= '0' && *text <= '9') *fields[i] = *fields[i] * 10 + (*text++ - '0');
  }
  if (rule.month < 1 || rule.month > 12 || rule.week < 1 || rule.week > 5 ||
      rule.weekday > 6) {
    return nullptr;
  }
  if (*text == '/') {
    ++text;
    if (*text < '0' || *text > '9') return nullptr;
    int32_t parts[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
      while (*text >= '0' && *text <= '9') {
        parts[i] = parts[i] * 10 + (*text++ - '0');
        if (parts[i] > 65535) return nullptr;
      }
      if (i < 2 && *text == ':' && text[1] >= '0' && text[1] <= '9') {
        ++text;
      } else {
        break;
      }
    }
    rule.seconds = parts[0] * 3600 + parts[1] * 60 + parts[2];
  }
  return text;
}
// The local day the rule falls on in year: the week-th weekday of the month,
// week 5 meaning the last.
inline int32_t ruleDay(int32_t year, const ZoneRule& rule) {
  const int32_t first = civilDayNumber(year, rule.month, 1);
  const int32_t firstWeekday = ((first % 7) + 7 + 4) % 7;  // 1970-01-01, a Thursday.
  int32_t day = first + (rule.weekday - firstWeekday + 7) % 7 + (rule.week - 1) * 7;
  const int32_t next = rule.month == 12 ? civilDayNumber(year + 1, 1, 1)
                                        : civilDayNumber(year, rule.month + 1, 1);
  while (day >= next) day -= 7;
  return day;
}
}  // namespace zone_detail

// The offset, in minutes east, that a POSIX TZ string gives at the instant
// utc, computed as newlib's tzset() and __tzcalc_limits compute it: the start
// rule's time is local standard time, the end rule's local daylight time, the
// rule's seconds are added to its day however many there are, and a start
// later in the year than the end means southern summer. False for a string
// the model does not read (no rules, J or n rules, a signed time) - none of
// which the table uses.
inline bool posixZoneOffsetAt(const char* tz, int64_t utc, int32_t& east) {
  const ZoneOffsets offsets = posixZoneOffsets(tz);
  if (!offsets.valid) return false;
  if (!offsets.daylight) {
    east = offsets.standardEast;
    return true;
  }
  const char* rules = strchr(tz, ',');
  if (rules == nullptr) return false;
  zone_detail::ZoneRule start, end;
  const char* cursor = zone_detail::parseRule(rules + 1, start);
  if (cursor == nullptr || *cursor != ',') return false;
  cursor = zone_detail::parseRule(cursor + 1, end);
  if (cursor == nullptr || *cursor != '\0') return false;

  const int64_t localStandard = utc + static_cast<int64_t>(offsets.standardEast) * 60;
  const int32_t today = localDayOf(localStandard);
  int32_t year = 1970 + static_cast<int32_t>(today / 365);
  while (civilDayNumber(year, 1, 1) > today) --year;
  while (civilDayNumber(year + 1, 1, 1) <= today) ++year;

  const int64_t begins = static_cast<int64_t>(zone_detail::ruleDay(year, start)) * 86400 +
                         start.seconds - static_cast<int64_t>(offsets.standardEast) * 60;
  const int64_t ends = static_cast<int64_t>(zone_detail::ruleDay(year, end)) * 86400 +
                       end.seconds - static_cast<int64_t>(offsets.daylightEast) * 60;
  const bool daylight = begins < ends ? (utc >= begins && utc < ends)
                                      : (utc >= begins || utc < ends);
  east = daylight ? offsets.daylightEast : offsets.standardEast;
  return true;
}

// Whether a space-separated IANA list names `zone` exactly.
inline bool ianaListContains(const char* list, const char* zone) {
  if (list == nullptr || zone == nullptr || *zone == '\0') return false;
  const size_t length = strlen(zone);
  const char* cursor = list;
  while (*cursor) {
    while (*cursor == ' ') ++cursor;
    const char* end = cursor;
    while (*end && *end != ' ') ++end;
    if (static_cast<size_t>(end - cursor) == length &&
        strncmp(cursor, zone, length) == 0) {
      return true;
    }
    cursor = end;
  }
  return false;
}

// The table entry a browser zone maps to, or -1. The setup page runs the same
// rule in script (it has the browser's zone; the cube does not), and this is
// the reference for it.
inline int timezoneChoiceForIana(const char* zone) {
  for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
    if (ianaListContains(TIMEZONE_CHOICES[index].iana, zone)) {
      return static_cast<int>(index);
    }
  }
  return -1;
}

// ---------------------------------------------------------------------------
// The clock, and who set it
// ---------------------------------------------------------------------------
// A clock a browser offered can be wrong in a way NTP's cannot: the first page
// opened after an offline restart wins, and its computer may be minutes out.
// So a browser may correct a clock that only browsers have ever set, but never
// one a time server has answered for. Small differences are left alone, so two
// healthy browsers a second apart do not take turns stepping the clock.
enum class ClockSource : uint8_t { None, Browser, Network };

enum class BrowserClockVerdict : uint8_t { Accept, Unchanged, Refused, Implausible };

constexpr int64_t BROWSER_CLOCK_CORRECTION_SECONDS = 120;

constexpr BrowserClockVerdict browserClockVerdict(ClockSource source,
                                                  int64_t current,
                                                  int64_t offered) {
  return !browserClockAcceptable(offered) ? BrowserClockVerdict::Implausible
         : source == ClockSource::Network ? BrowserClockVerdict::Refused
         : source == ClockSource::None    ? BrowserClockVerdict::Accept
         : (offered - current >= BROWSER_CLOCK_CORRECTION_SECONDS ||
            current - offered >= BROWSER_CLOCK_CORRECTION_SECONDS)
             ? BrowserClockVerdict::Accept
             : BrowserClockVerdict::Unchanged;
}

// How far the wall clock jumped between two samples of it taken on the loop,
// or zero when it only moved as far as the millisecond clock did. Either sample
// being unset (zero) is not a jump: the clock arriving is handled by
// backfilledStart() rather than read as a forty-year step.
constexpr int64_t CLOCK_STEP_TOLERANCE_SECONDS = 2;

constexpr int64_t clockStepSeconds(int64_t lastEpoch, uint32_t lastMs,
                                   int64_t nowEpoch, uint32_t nowMs) {
  return (lastEpoch <= 0 || nowEpoch <= 0)
             ? 0
             : ((nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U)) >
                     CLOCK_STEP_TOLERANCE_SECONDS ||
                 nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U)) <
                     -CLOCK_STEP_TOLERANCE_SECONDS)
                    ? nowEpoch - (lastEpoch + static_cast<int64_t>((nowMs - lastMs) / 1000U))
                    : 0);
}

// The wall-clock start of something still open - a timer, a session, an
// overtime count - once the clock is known. A start stamped while the clock was
// unset is zero, and is worked out from how long ago in millis() it began; one
// stamped on a clock that has since been stepped moves with the step, because
// it was read off the clock that was wrong. Anything else stands.
constexpr int64_t backfilledStart(int64_t stored, int64_t nowEpoch, uint32_t nowMs,
                                  uint32_t startedMs, int64_t step) {
  return nowEpoch <= 0 ? stored
         : stored <= 0 ? nowEpoch - static_cast<int64_t>((nowMs - startedMs) / 1000U)
                       : stored + step;
}
