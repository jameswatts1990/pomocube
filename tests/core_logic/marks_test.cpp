// Host tests for CoreMarks.h, one of the topic headers CoreLogic.h includes.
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

void testMarks() {
  // ---- Marks ------------------------------------------------------------------
  {
    // Ladders ascend, and the names match the art's count.
    for (uint8_t i = 1; i < HOUR_MARK_COUNT; ++i) assert(HOUR_MARK_HOURS[i] > HOUR_MARK_HOURS[i - 1]);
    for (uint8_t i = 1; i < POMODORO_MARK_COUNT; ++i)
      assert(POMODORO_MARK_COUNTS[i] > POMODORO_MARK_COUNTS[i - 1]);
    assert(hourMarksEarned(0) == 0);
    assert(hourMarksEarned(10 * 3600 - 1) == 0);
    assert(hourMarksEarned(10 * 3600) == 1);
    assert(hourMarksEarned(2500ULL * 3600) == HOUR_MARK_COUNT);
    assert(secondsToNextHourMark(9 * 3600) == 3600);
    assert(secondsToNextHourMark(2500ULL * 3600 + 5) == 0);
    assert(pomodoroMarksEarned(9) == 0 && pomodoroMarksEarned(10) == 1);
    assert(pomodoroMarksEarned(2500) == POMODORO_MARK_COUNT);
    assert(pomodorosToNextMark(48) == 2);

    // A crossing is dated by the record that made it.
    MarkTally t;
    t.addWork(9 * 3600, 1000);
    assert(t.hourAt[0] == 0);
    t.addWork(3600, 2000);
    assert(t.hourAt[0] == 2000 && t.hourAt[1] == 0);
    // One long record across two lines dates both.
    t.addWork(40 * 3600, 3000);
    assert(t.hourAt[1] == 3000 && t.hourAt[2] == 3000 && t.hourAt[3] == 0);
    // A record with no clock earns the mark undated.
    MarkTally u;
    u.addWork(10 * 3600, 0);
    assert(hourMarksEarned(u.workSeconds) == 1 && u.hourAt[0] == 0);
    for (int i = 0; i < 9; ++i) u.addPomodoro(100 + i);
    assert(u.pomodoroAt[0] == 0);
    u.addPomodoro(500);
    assert(u.pomodoros == 10 && u.pomodoroAt[0] == 500);

    // Lines are read as the dashboard reads them.
    auto fold = [](const char* line) {
      FoldedRecord r;
      AmendmentIndex none;
      assert(foldHistoryLine(line, strlen(line), 1, 0, none, r));
      return r;
    };
    MarkTally lines;
    const char* pomodoro =
        "{\"v\":5,\"record\":\"activity\",\"start\":100,\"end\":1600,\"duration\":1500,"
        "\"kind\":\"work\",\"mode\":\"pomodoro\",\"status\":\"completed\"}";
    const char* stopped =
        "{\"v\":5,\"record\":\"activity\",\"start\":2000,\"end\":2600,\"duration\":600,"
        "\"kind\":\"work\",\"mode\":\"pomodoro\",\"status\":\"ended\"}";
    const char* rest =
        "{\"v\":5,\"record\":\"activity\",\"start\":2600,\"end\":2900,\"duration\":300,"
        "\"kind\":\"break\",\"mode\":\"pomodoro\",\"status\":\"completed\"}";
    const char* extension =
        "{\"v\":5,\"record\":\"activity\",\"start\":3000,\"end\":3300,\"duration\":300,"
        "\"kind\":\"work\",\"mode\":\"extension\",\"status\":\"completed\"}";
    for (const char* line : {pomodoro, stopped, rest, extension}) {
      tallyMarkLine(lines, line, fold(line));
    }
    assert(lines.workSeconds == 1500 + 600 + 300);  // breaks never count
    assert(lines.pomodoros == 1);                   // nor stopped, nor extensions

    // The longest run anywhere in the window, not only the current one.
    const uint32_t days[] = {60, 0, 60, 60, 60, 0, 60, 60};
    assert(longestStreak(days, 8) == 3);
    assert(longestStreak(days, 0) == 0);

    // The ledger round-trips, and anything damaged reads as no ledger.
    MarkLedger ledger;
    ledger.carried.workSeconds = 123456789ULL;
    ledger.carried.pomodoros = 4321;
    ledger.carried.hourAt[0] = 1700000000;
    ledger.carried.pomodoroAt[6] = 1800000000;
    ledger.bestStreak = 41;
    ledger.throughSegment = 7;
    ledger.partial = true;
    char text[MARK_LEDGER_TEXT_SIZE];
    assert(markLedgerText(ledger, text, sizeof(text)));
    MarkLedger back;
    assert(parseMarkLedger(text, back));
    assert(back.carried.workSeconds == ledger.carried.workSeconds);
    assert(back.carried.pomodoros == 4321 && back.bestStreak == 41 && back.partial);
    assert(back.throughSegment == 7);
    assert(back.carried.hourAt[0] == 1700000000 && back.carried.pomodoroAt[6] == 1800000000);
    std::string damaged(text);
    damaged[3] = damaged[3] == '9' ? '8' : '9';
    assert(!parseMarkLedger(damaged.c_str(), back));
    assert(back.carried.workSeconds == 0 && !back.partial);
    assert(!parseMarkLedger("", back));
    assert(!parseMarkLedger("M1 1 2 3 0 0 #00000000", back));
    // A tally continues from the ledger: a mark crossed in trimmed history
    // keeps its date, the next one is dated by the live record.
    MarkLedger carried;
    carried.carried.addWork(30 * 3600, 111);
    MarkTally live = markTallyFrom(carried);
    live.addWork(20 * 3600, 222);
    assert(live.hourAt[0] == 111 && live.hourAt[1] == 111 && live.hourAt[2] == 222);
    // Every name fits the glass buffers the renderer will copy them into.
    for (const char* name : HOUR_MARK_NAMES) assert(strlen(name) < 16);
    for (const char* name : POMODORO_MARK_NAMES) assert(strlen(name) < 16);
  }

  // ---- Mark art ---------------------------------------------------------------
  {
    // The generated art and the ladders agree, name for name.
    assert(sizeof(HOUR_MARK_ART) / sizeof(HOUR_MARK_ART[0]) == HOUR_MARK_COUNT);
    assert(sizeof(POMODORO_MARK_ART) / sizeof(POMODORO_MARK_ART[0]) == POMODORO_MARK_COUNT);
    for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i)
      assert(strcmp(HOUR_MARK_ART[i].name, HOUR_MARK_NAMES[i]) == 0);
    for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i)
      assert(strcmp(POMODORO_MARK_ART[i].name, POMODORO_MARK_NAMES[i]) == 0);
    // Every mark decodes to exactly MARK_ART_PX rows, with nothing left over,
    // its corners are bare ground, and its ground is exactly ink.
    auto check = [](const MarkArt& art) {
      assert(art.palette[0] == T_INK);
      MarkRunReader reader(art.runs, art.runBytes);
      uint8_t row[MARK_ART_PX];
      for (uint16_t y = 0; y < MARK_ART_PX; ++y) {
        assert(reader.nextRow(row, MARK_ART_PX));
        if (y < 3 || y >= MARK_ART_PX - 3) {
          assert(row[0] == 0 && row[MARK_ART_PX - 1] == 0);
        }
      }
      assert(reader.finished());
      assert(!reader.nextRow(row, MARK_ART_PX));
    };
    for (const MarkArt& art : HOUR_MARK_ART) check(art);
    for (const MarkArt& art : POMODORO_MARK_ART) check(art);
    // A run that would cross the end of a row is damage, not a wrap.
    const uint8_t crossing[] = {0xF1, 0xF1};
    MarkRunReader bad(crossing, sizeof(crossing));
    uint8_t row[20];
    assert(!bad.nextRow(row, 20));
    const uint8_t exact[] = {0x92, 0x93};  // 10 of 2, 10 of 3
    MarkRunReader good(exact, sizeof(exact));
    assert(good.nextRow(row, 20) && row[0] == 2 && row[9] == 2 && row[10] == 3 && good.finished());
    // The silhouette keeps the ground, and spends four tones on everything
    // else, lighter colours taking lighter tones.
    assert(markSilhouetteColour(T_INK, T_INK, T_PAPER) == T_INK);
    assert(markSilhouetteTone(0x0000) == 0 && markSilhouetteTone(0xFFFF) == 3);
    const uint16_t dim = markSilhouetteColour(T_PAPER, T_INK, T_PAPER);
    assert(dim != T_PAPER && (dim >> 11) < (T_PAPER >> 11) &&
           (dim >> 11) >= (T_INK >> 11));
    assert(markSilhouetteColour(0x2104, T_INK, T_PAPER) !=
           markSilhouetteColour(0xC618, T_INK, T_PAPER));
    // Every mark's silhouette, together, spends no more than the four tones.
    uint16_t tones[16];
    uint8_t toneCount = 0;
    auto collect = [&](const MarkArt& art) {
      for (uint8_t i = 0; i < 16; ++i) {
        const uint16_t c = markSilhouetteColour(art.palette[i], T_INK, T_PAPER);
        if (c == T_INK) continue;
        bool seen = false;
        for (uint8_t j = 0; j < toneCount; ++j) seen = seen || tones[j] == c;
        if (!seen) tones[toneCount++] = c;
      }
    };
    for (const MarkArt& art : HOUR_MARK_ART) collect(art);
    for (const MarkArt& art : POMODORO_MARK_ART) collect(art);
    assert(toneCount <= MARK_SILHOUETTE_TONES);
  }

  // ---------------------------------------------------------------------
  // The Marks views
  // ---------------------------------------------------------------------
  {
    char line[24];
    // 412,200 s is 114.5 hours; Spinel is at 250, so 135.5 left, read as 136.
    assert(markDistanceText(true, 412200ull, 0, false, line, sizeof(line)) &&
           strcmp(line, "136 hours to go") == 0);
    assert(markDistanceText(true, 412200ull, 0, true, line, sizeof(line)) &&
           strcmp(line, "136 h left") == 0);
    // The last hour is counted in minutes, rounded up, never "0 hours".
    assert(markDistanceText(true, 10ull * 3600u - 61u, 0, false, line,
                            sizeof(line)) &&
           strcmp(line, "2 minutes to go") == 0);
    assert(markDistanceText(false, 0, 231, false, line, sizeof(line)) &&
           strcmp(line, "19 to go") == 0);
    // A finished ladder has no next mark and says nothing.
    assert(!markDistanceText(true, 2500ull * 3600u, 0, false, line,
                             sizeof(line)) &&
           line[0] == '\0');
    assert(!markDistanceText(false, 0, 2500, false, line, sizeof(line)));
    // Every form fits the buffer the glass gives it, at the longest distances
    // the ladders allow.
    assert(markDistanceText(true, 1000ull * 3600u, 0, false, line,
                            sizeof(line)) &&
           strcmp(line, "1500 hours to go") == 0);
    assert(markDistanceText(false, 0, 1000, false, line, sizeof(line)) &&
           strcmp(line, "1500 to go") == 0);
    // Browsing: the entries a ladder shows, walked from the opening entry.
    uint8_t at = markOpeningEntry(3);
    const uint8_t entries = markEntries(3, HOUR_MARK_COUNT);
    assert(!markEntryIsNext(at, 3));
    at = markEntryAfterDrag(at, entries, false);
    assert(markEntryIsNext(at, 3) && at == 3);
    at = markEntryAfterDrag(at, entries, false);
    assert(at == 3);
    for (int i = 0; i < 5; ++i) at = markEntryAfterDrag(at, entries, true);
    assert(at == 0);
    // Nothing earned: the one entry is the first mark's silhouette.
    assert(markEntries(0, POMODORO_MARK_COUNT) == 1 &&
           markEntryIsNext(markOpeningEntry(0), 0));
  }

  // What one record adds, as the completion screens read it.
  {
    MarkTally tally;
    tally.addWork(10u * 3600u - 600u, 1000);  // ten minutes short of Halite
    for (int i = 0; i < 9; ++i) tally.addPomodoro(1000);
    // A completed Pomodoro of 25 minutes crosses both ladders' first marks.
    MarksCrossed crossed =
        tallyMarkRecord(tally, true, true, 1500u, 5000, 6500);
    assert(crossed.hours == 1 && crossed.pomodoros == 1 && crossed.total() == 2);
    assert(tally.hourAt[0] == 6500 && tally.pomodoroAt[0] == 6500);
    // The next crosses nothing.
    crossed = tallyMarkRecord(tally, true, true, 1500u, 7000, 8500);
    assert(crossed.total() == 0);
    // A break adds nothing; an undated record falls back to start + duration.
    crossed = tallyMarkRecord(tally, false, false, 100000u, 0, 0);
    assert(crossed.total() == 0 && tally.workSeconds < 11u * 3600u);
    crossed = tallyMarkRecord(tally, true, false, 15u * 3600u, 9000, 0);
    assert(crossed.hours == 1 && crossed.pomodoros == 0 &&
           tally.hourAt[1] == 9000 + 15 * 3600);
  }

  // The dashboard's ring: the step being climbed, not the whole ladder.
  {
    assert(markProgressPermille(true, 0, 0) == 0);
    assert(markProgressPermille(true, 5u * 3600u, 0) == 500);   // half of 10 h
    assert(markProgressPermille(true, 10u * 3600u, 0) == 0);    // Halite, from 10 to 25
    assert(markProgressPermille(true, 175u * 3600u / 10u, 0) == 500);  // 17.5 h
    assert(markProgressPermille(true, 2500ull * 3600u, 0) == 1000);
    assert(markProgressPermille(true, 9000ull * 3600u, 0) == 1000);
    assert(markProgressPermille(false, 0, 5) == 500);
    assert(markProgressPermille(false, 0, 30) == 500);          // 10 to 50
    assert(markProgressPermille(false, 0, 2499) == 999);
    assert(markProgressPermille(false, 0, 2500) == 1000);
  }

  // The web's grouped counts and distances.
  {
    char t[32];
    groupThousands(0, t, sizeof(t));        assert(strcmp(t, "0") == 0);
    groupThousands(999, t, sizeof(t));      assert(strcmp(t, "999") == 0);
    groupThousands(1000, t, sizeof(t));     assert(strcmp(t, "1,000") == 0);
    groupThousands(2500, t, sizeof(t));     assert(strcmp(t, "2,500") == 0);
    groupThousands(1234567, t, sizeof(t));  assert(strcmp(t, "1,234,567") == 0);
    groupThousands(1234567, t, 6);          assert(strcmp(t, "1,234") == 0);
    assert(markDistanceWebText(true, 1000ull * 3600u - 1u, 0, t, sizeof(t)) &&
           strcmp(t, "1 minute to go") == 0);
    assert(markDistanceWebText(true, 0, 0, t, sizeof(t)) &&
           strcmp(t, "10 hours to go") == 0);
    assert(markDistanceWebText(true, 1000ull * 3600u, 0, t, sizeof(t)) &&
           strcmp(t, "1,500 hours to go") == 0);
    assert(markDistanceWebText(false, 0, 999, t, sizeof(t)) &&
           strcmp(t, "1 Pomodoro to go") == 0);
    assert(markDistanceWebText(false, 0, 1000, t, sizeof(t)) &&
           strcmp(t, "1,500 Pomodoros to go") == 0);
    assert(!markDistanceWebText(false, 0, 2500, t, sizeof(t)));
  }
}
