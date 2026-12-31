// Host tests for CoreTime.h, one of the topic headers CoreLogic.h includes.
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

void testTime() {
  // ---------------------------------------------------------------------
  // The standby figures
  // ---------------------------------------------------------------------
  // Consecutive dates must differ by exactly one, including across the clock
  // changes that make a local day 23 or 25 hours long. This is the property
  // that a (now - start) / 86400 bucket does not have, and the reason the
  // streak counts civil dates instead.
  assert(civilDayNumber(2026, 3, 30) - civilDayNumber(2026, 3, 29) == 1);
  assert(civilDayNumber(2026, 10, 26) - civilDayNumber(2026, 10, 25) == 1);
  assert(civilDayNumber(2026, 1, 1) - civilDayNumber(2025, 12, 31) == 1);
  assert(civilDayNumber(2024, 3, 1) - civilDayNumber(2024, 2, 29) == 1);
  assert(civilDayNumber(2024, 2, 29) - civilDayNumber(2024, 2, 28) == 1);
  assert(civilDayNumber(2100, 3, 1) - civilDayNumber(2100, 2, 28) == 1);

  // Time zones (D14, U6). The table is held to the rules its labels claim.
  {
    const ZoneOffsets london = posixZoneOffsets("GMT0BST,M3.5.0/1,M10.5.0");
    assert(london.valid && london.daylight);
    assert(london.standardEast == 0 && london.daylightEast == 60);
    const ZoneOffsets paris = posixZoneOffsets("CET-1CEST,M3.5.0,M10.5.0/3");
    assert(paris.standardEast == 60 && paris.daylightEast == 120);
    const ZoneOffsets india = posixZoneOffsets("IST-5:30");
    assert(india.valid && !india.daylight && india.standardEast == 330);
    const ZoneOffsets bracketed = posixZoneOffsets("<+0545>-5:45");
    assert(bracketed.valid && bracketed.standardEast == 345);
    const ZoneOffsets newYork = posixZoneOffsets("EST5EDT,M3.2.0,M11.1.0");
    assert(newYork.standardEast == -300 && newYork.daylightEast == -240);
    const ZoneOffsets explicitDaylight = posixZoneOffsets("<-01>1<+00>,M3.5.0/0,M10.5.0/1");
    assert(explicitDaylight.valid && explicitDaylight.daylight);
    assert(explicitDaylight.standardEast == -60 && explicitDaylight.daylightEast == 0);
    assert(!posixZoneOffsets("").valid);
    assert(!posixZoneOffsets("X1").valid);
    assert(!posixZoneOffsets("CET").valid);

    // Every entry parses, and every browser zone it claims maps back to it.
    for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
      assert(posixZoneOffsets(TIMEZONE_CHOICES[index].posix).valid);
    }
    assert(ianaListContains("Europe/London Europe/Dublin", "Europe/Dublin"));
    assert(!ianaListContains("Europe/London Europe/Dublin", "Europe/Dubl"));
    assert(!ianaListContains("Europe/London", ""));
    assert(timezoneChoiceForIana("Mars/Olympus_Mons") == -1);
    // The factory zone is one the picker offers, so setup shows it as chosen.
    bool factoryListed = false;
    for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
      if (strcmp(TIMEZONE_CHOICES[index].posix, FACTORY_TIMEZONE) == 0) factoryListed = true;
    }
    assert(factoryListed);

    // Mexico City has kept standard time all year since 2022.
    const int mexico = timezoneChoiceForIana("America/Mexico_City");
    assert(mexico >= 0);
    const ZoneOffsets mexicoOffsets = posixZoneOffsets(TIMEZONE_CHOICES[mexico].posix);
    assert(mexicoOffsets.standardEast == -360 && !mexicoOffsets.daylight);
    // Chicago still changes its clocks.
    const int chicago = timezoneChoiceForIana("America/Chicago");
    assert(chicago >= 0 && posixZoneOffsets(TIMEZONE_CHOICES[chicago].posix).daylight);
    // The Azores keep summer time, an hour ahead; Cape Verde does not.
    const int azores = timezoneChoiceForIana("Atlantic/Azores");
    assert(azores >= 0);
    const ZoneOffsets azoresOffsets = posixZoneOffsets(TIMEZONE_CHOICES[azores].posix);
    assert(azoresOffsets.daylight && azoresOffsets.standardEast == -60 &&
           azoresOffsets.daylightEast == 0);
    const int capeVerde = timezoneChoiceForIana("Atlantic/Cape_Verde");
    assert(capeVerde >= 0 && !posixZoneOffsets(TIMEZONE_CHOICES[capeVerde].posix).daylight);
    // Every offset in use has a row, part-hour ones included (the setup
    // explainer's list), with daylight saving where the zone keeps it.
    {
      const int lordHowe = timezoneChoiceForIana("Australia/Lord_Howe");
      assert(lordHowe >= 0);
      const ZoneOffsets z = posixZoneOffsets(TIMEZONE_CHOICES[lordHowe].posix);
      assert(z.standardEast == 630 && z.daylight && z.daylightEast == 660);
      const int chatham = timezoneChoiceForIana("Pacific/Chatham");
      assert(chatham >= 0);
      const ZoneOffsets c = posixZoneOffsets(TIMEZONE_CHOICES[chatham].posix);
      assert(c.standardEast == 765 && c.daylightEast == 825);
      const int marquesas = timezoneChoiceForIana("Pacific/Marquesas");
      assert(marquesas >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[marquesas].posix).standardEast == -570);
      const int eucla = timezoneChoiceForIana("Australia/Eucla");
      assert(eucla >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[eucla].posix).standardEast == 525);
      const int kiritimati = timezoneChoiceForIana("Pacific/Kiritimati");
      assert(kiritimati >= 0 &&
             posixZoneOffsets(TIMEZONE_CHOICES[kiritimati].posix).standardEast == 840);
      assert(timezoneChoiceForIana("Etc/GMT+12") >= 0);
      assert(timezoneChoiceForIana("Atlantic/South_Georgia") >= 0);
      assert(timezoneChoiceForIana("Pacific/Noumea") >= 0);
      assert(timezoneChoiceForIana("Pacific/Fiji") >= 0);
    }
    // No browser zone is claimed by two entries.
    for (size_t a = 0; a < TIMEZONE_CHOICE_COUNT; ++a) {
      const char* cursor = TIMEZONE_CHOICES[a].iana;
      while (*cursor) {
        while (*cursor == ' ') ++cursor;
        const char* end = cursor;
        while (*end && *end != ' ') ++end;
        const std::string zone(cursor, end);
        assert(timezoneChoiceForIana(zone.c_str()) == static_cast<int>(a));
        cursor = end;
      }
    }

    // Batch I. Cairo, Jerusalem and Santiago change their clocks at hours
    // past 24, or at 24 itself. Espressif's newlib reads the hour as an
    // unsigned short with no range check and adds it to the day, which
    // posixZoneOffsetAt() does too, so the instants here are what the cube
    // will use. A signed hour newlib would wrap, so the model refuses it.
    {
      auto at = [](int32_t y, int32_t m, int32_t d, int32_t h, int32_t min) {
        return static_cast<int64_t>(civilDayNumber(y, m, d)) * 86400 + h * 3600 +
               min * 60;
      };
      auto east = [](const char* iana, int64_t utc) {
        const int index = timezoneChoiceForIana(iana);
        assert(index >= 0);
        int32_t minutes = 9999;
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, utc, minutes));
        return minutes;
      };
      // London, the reference: 01:00 UTC on the last Sundays of March and
      // October.
      assert(east("Europe/London", at(2026, 3, 29, 0, 59)) == 0);
      assert(east("Europe/London", at(2026, 3, 29, 1, 0)) == 60);
      assert(east("Europe/London", at(2026, 10, 25, 0, 59)) == 60);
      assert(east("Europe/London", at(2026, 10, 25, 1, 0)) == 0);
      // Jerusalem: 02:00 on the Friday before the last Sunday of March,
      // written as the fourth Thursday plus 26 hours.
      assert(east("Asia/Jerusalem", at(2026, 3, 26, 23, 59)) == 120);
      assert(east("Asia/Jerusalem", at(2026, 3, 27, 0, 0)) == 180);
      assert(east("Asia/Jerusalem", at(2026, 10, 24, 22, 59)) == 180);
      assert(east("Asia/Jerusalem", at(2026, 10, 24, 23, 0)) == 120);
      // Cairo: 00:00 on the last Friday of April, and the end of the last
      // Thursday of October, written as 24:00.
      assert(east("Africa/Cairo", at(2026, 4, 23, 21, 59)) == 120);
      assert(east("Africa/Cairo", at(2026, 4, 23, 22, 0)) == 180);
      assert(east("Africa/Cairo", at(2026, 10, 29, 20, 59)) == 180);
      assert(east("Africa/Cairo", at(2026, 10, 29, 21, 0)) == 120);
      // Santiago, southern: summer time from the end of the first Saturday
      // of September to the end of the first Saturday of April.
      assert(east("America/Santiago", at(2026, 1, 15, 12, 0)) == -180);
      assert(east("America/Santiago", at(2026, 4, 5, 2, 59)) == -180);
      assert(east("America/Santiago", at(2026, 4, 5, 3, 0)) == -240);
      assert(east("America/Santiago", at(2026, 9, 6, 3, 59)) == -240);
      assert(east("America/Santiago", at(2026, 9, 6, 4, 0)) == -180);
      int32_t minutes = 0;
      assert(!posixZoneOffsetAt("<-03>3<-02>,M3.2.0/-1,M11.1.0", at(2026, 6, 1, 0, 0), minutes));
      assert(!posixZoneOffsetAt("EST5EDT,J60,J300", at(2026, 6, 1, 0, 0), minutes));
      assert(!posixZoneOffsetAt("EST5EDT", at(2026, 6, 1, 0, 0), minutes));
      // Every entry is one the model reads, in January and July alike, and
      // agrees with the offsets its label is built from.
      for (size_t index = 0; index < TIMEZONE_CHOICE_COUNT; ++index) {
        const ZoneOffsets z = posixZoneOffsets(TIMEZONE_CHOICES[index].posix);
        int32_t january = 0, july = 0;
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, at(2026, 1, 15, 12, 0), january));
        assert(posixZoneOffsetAt(TIMEZONE_CHOICES[index].posix, at(2026, 7, 15, 12, 0), july));
        assert(january == z.standardEast || january == z.daylightEast);
        assert(july == z.standardEast || july == z.daylightEast);
        assert((january != july) == z.daylight);
      }
    }
  }

  // Who may set the clock (D6).
  {
    const int64_t t = 1800000000;
    assert(browserClockVerdict(ClockSource::None, 0, t) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::None, 0, 5) == BrowserClockVerdict::Implausible);
    assert(browserClockVerdict(ClockSource::Network, t, t + 600) == BrowserClockVerdict::Refused);
    // A browser-set clock is corrected by a later browser that disagrees by two
    // minutes or more, either way, and left alone for anything smaller.
    assert(browserClockVerdict(ClockSource::Browser, t, t + 600) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::Browser, t, t - 120) == BrowserClockVerdict::Accept);
    assert(browserClockVerdict(ClockSource::Browser, t, t + 119) == BrowserClockVerdict::Unchanged);
    assert(browserClockVerdict(ClockSource::Browser, t, t - 3) == BrowserClockVerdict::Unchanged);
  }

  // Steps in the wall clock, and starts worked out once it is known (D7).
  {
    const int64_t t = 1800000000;
    // Moving with millis() is not a step, rollover included.
    assert(clockStepSeconds(t, 1000, t + 10, 11000) == 0);
    assert(clockStepSeconds(t, UINT32_MAX - 999U, t + 5, 4000) == 0);
    assert(clockStepSeconds(t, 1000, t + 12, 11000) == 0);
    assert(clockStepSeconds(t, 1000, t + 310, 11000) == 300);
    assert(clockStepSeconds(t, 1000, t - 290, 11000) == -300);
    // The clock arriving is not a step.
    assert(clockStepSeconds(0, 1000, t, 11000) == 0);
    assert(clockStepSeconds(t, 1000, 0, 11000) == 0);

    // A timer started 25 minutes before the clock arrived.
    assert(backfilledStart(0, t, 1500000, 0, 0) == t - 1500);
    assert(backfilledStart(0, t, 500, UINT32_MAX - 999U, 0) == t - 1);
    // Still no clock: nothing to fill.
    assert(backfilledStart(0, 0, 1500000, 0, 0) == 0);
    // A start read off a clock that was then corrected moves with it.
    assert(backfilledStart(t - 600, t, 1500000, 0, 300) == t - 300);
    assert(backfilledStart(t - 600, t, 1500000, 0, 0) == t - 600);
  }

  // The clock: midnight, noon and the hour after midnight are the three a
  // modulo gets wrong.
  {
    char text[16];
    ClockText c = clockText(0, 0, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:00") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(0, 30, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:30") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(12, 0, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:00") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(12, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "12:59") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(11, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "11:59") == 0 && strcmp(c.suffix, "am") == 0);
    c = clockText(13, 5, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "1:05") == 0 && strcmp(c.suffix, "pm") == 0);
    c = clockText(23, 59, CLOCK_FORMAT_12H);
    assert(strcmp(c.digits, "11:59") == 0 && strcmp(c.suffix, "pm") == 0);
    // The 24-hour clock is padded and carries no suffix.
    c = clockText(0, 0, CLOCK_FORMAT_24H);
    assert(strcmp(c.digits, "00:00") == 0 && c.suffix[0] == '\0');
    c = clockText(9, 5, CLOCK_FORMAT_24H);
    assert(strcmp(c.digits, "09:05") == 0 && c.suffix[0] == '\0');
    // Only digits and colons go to the 24 pt face.
    for (uint8_t h = 0; h < 24; ++h) {
      for (uint8_t f = 0; f < 2; ++f) {
        const ClockText t = clockText(h, 59, f);
        for (const char* p = t.digits; *p; ++p) {
          assert((*p >= '0' && *p <= '9') || *p == ':');
        }
      }
    }
    formatClock(0, 7, CLOCK_FORMAT_12H, text, sizeof(text));
    assert(strcmp(text, "12:07 am") == 0);
    formatClock(13, 5, CLOCK_FORMAT_24H, text, sizeof(text));
    assert(strcmp(text, "13:05") == 0);
    formatClock(13, 5, CLOCK_FORMAT_12H, text, sizeof(text), 9);
    assert(strcmp(text, "1:05:09 pm") == 0);
    formatClock(0, 0, CLOCK_FORMAT_24H, text, sizeof(text), 0);
    assert(strcmp(text, "00:00:00") == 0);
  }

  // Dates in both orders.
  {
    char text[24];
    formatDate(2026, 3, 3, 2, DATE_ORDER_DAY_MONTH, DateStyle::Short, text, sizeof(text));
    assert(strcmp(text, "3 Mar") == 0);
    formatDate(2026, 3, 3, 2, DATE_ORDER_MONTH_DAY, DateStyle::Short, text, sizeof(text));
    assert(strcmp(text, "Mar 3") == 0);
    formatDate(2026, 9, 30, 3, DATE_ORDER_DAY_MONTH, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, "Wed 30 Sep") == 0);
    formatDate(2026, 9, 30, 3, DATE_ORDER_MONTH_DAY, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, "Wed Sep 30") == 0);
    formatDate(2026, 12, 28, 1, DATE_ORDER_DAY_MONTH, DateStyle::Long, text, sizeof(text));
    assert(strcmp(text, "28 Dec 2026") == 0);
    formatDate(2026, 12, 28, 1, DATE_ORDER_MONTH_DAY, DateStyle::Long, text, sizeof(text));
    assert(strcmp(text, "Dec 28, 2026") == 0);
    formatDate(2026, 2, 7, 6, DATE_ORDER_DAY_MONTH, DateStyle::Numeric, text, sizeof(text));
    assert(strcmp(text, "07/02/2026") == 0);
    formatDate(2026, 2, 7, 6, DATE_ORDER_MONTH_DAY, DateStyle::Numeric, text, sizeof(text));
    assert(strcmp(text, "02/07/2026") == 0);
    // Out-of-range parts write nothing they cannot name rather than reading
    // past a table.
    formatDate(2026, 13, 1, 9, DATE_ORDER_DAY_MONTH, DateStyle::Weekday, text, sizeof(text));
    assert(strcmp(text, " 1 ") == 0);
  }

  // Week start, and the weekday of a civil day.
  {
    assert(weekdayOfCivilDay(0) == 4);  // 1 January 1970, a Thursday
    assert(weekdayOfCivilDay(civilDayNumber(2026, 12, 28)) == 1);  // a Monday
    assert(weekdayOfCivilDay(civilDayNumber(2026, 12, 27)) == 0);  // a Sunday
    assert(weekdayOfCivilDay(-1) == 3);
    for (uint8_t w = 0; w < 7; ++w) {
      assert(daysIntoWeek(w, WEEK_START_MONDAY) < 7);
      assert(daysIntoWeek(w, WEEK_START_SUNDAY) == w);
    }
    assert(daysIntoWeek(1, WEEK_START_MONDAY) == 0);
    assert(daysIntoWeek(0, WEEK_START_MONDAY) == 6);
    assert(daysIntoWeek(1, WEEK_START_SUNDAY) == 1);
    // The settings carry through, and a corrupt byte reads as the default.
    ExtendedSettings s = extendedSettingsFirstBoot();
    TimeLocale l = timeLocaleOf(s);
    assert(l.clockFormat == CLOCK_FORMAT_24H && l.dateOrder == DATE_ORDER_DAY_MONTH &&
           l.weekStart == WEEK_START_MONDAY);
    s.clockFormat = CLOCK_FORMAT_12H;
    s.dateOrder = DATE_ORDER_MONTH_DAY;
    s.weekStart = WEEK_START_SUNDAY;
    l = timeLocaleOf(s);
    assert(l.clockFormat == CLOCK_FORMAT_12H && l.dateOrder == DATE_ORDER_MONTH_DAY &&
           l.weekStart == WEEK_START_SUNDAY);
    s.clockFormat = 7;
    assert(timeLocaleOf(s).clockFormat == CLOCK_FORMAT_24H);
  }
}
