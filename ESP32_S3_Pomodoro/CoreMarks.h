#pragma once

// Marks: the two ladders, the ledger, and browsing them on the glass.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CoreColour.h"
#include "CoreHistory.h"

// ---------------------------------------------------------------------------
// Marks
// ---------------------------------------------------------------------------
//
// Two ladders of earned marks: lifetime tracked work, drawn as crystals of the
// cubic system, and lifetime completed Pomodoros, drawn as a cairn that gains a
// stone at each step. Nothing else earns one. The art is MarkArt.h, generated
// by scripts/markart.py; the order of the names below is the order of the art.
//
// A mark is a reading of the record, not a trophy kept apart from it. Totals
// come from the same amended pass as every other figure, so a timer the owner
// excludes takes back a mark it alone carried - time that was not tracked is
// not counted, even after it has been celebrated. The one thing the record
// cannot show is history the store has trimmed away to make room, so that part
// is carried forward in a small ledger (MarkLedger) when its segment goes.

constexpr uint8_t HOUR_MARK_COUNT = 8;

constexpr uint8_t POMODORO_MARK_COUNT = 7;

constexpr uint16_t HOUR_MARK_HOURS[HOUR_MARK_COUNT] = {10,  25,  50,   100,
                                                      250, 500, 1000, 2500};

constexpr uint16_t POMODORO_MARK_COUNTS[POMODORO_MARK_COUNT] = {
    10, 50, 100, 250, 500, 1000, 2500};

// Minerals that grow as cubes, commonest first. Galena and pyrite are drawn
// in the cubic habit they are known for; spinel, garnet and diamond belong to
// the same crystal system in its other forms.
constexpr const char* HOUR_MARK_NAMES[HOUR_MARK_COUNT] = {
    "Halite", "Fluorite", "Galena",  "Pyrite",
    "Spinel", "Garnet",   "Diamond", "Gold"};

// The stone count is the name, so the cairn on the glass and the word under it
// can be checked against each other: three stones at the first mark.
constexpr const char* POMODORO_MARK_NAMES[POMODORO_MARK_COUNT] = {
    "Cairn of three", "Cairn of four",  "Cairn of five", "Cairn of six",
    "Cairn of seven", "Cairn of eight", "Cairn of nine"};

constexpr uint32_t hourMarkSeconds(uint8_t index) {
  return index < HOUR_MARK_COUNT ? static_cast<uint32_t>(HOUR_MARK_HOURS[index]) * 3600u
                                 : UINT32_MAX;
}

// How many marks of a ladder a total has reached. The ladders are ascending,
// so this is also the index of the next mark to earn.
inline uint8_t hourMarksEarned(uint64_t workSeconds) {
  uint8_t n = 0;
  while (n < HOUR_MARK_COUNT && workSeconds >= hourMarkSeconds(n)) ++n;
  return n;
}

inline uint8_t pomodoroMarksEarned(uint32_t pomodoros) {
  uint8_t n = 0;
  while (n < POMODORO_MARK_COUNT && pomodoros >= POMODORO_MARK_COUNTS[n]) ++n;
  return n;
}

// The distance to the next mark, in the ladder's own unit: seconds of work, or
// Pomodoros. Zero once the ladder is complete.
inline uint32_t secondsToNextHourMark(uint64_t workSeconds) {
  const uint8_t next = hourMarksEarned(workSeconds);
  return next >= HOUR_MARK_COUNT ? 0u
                                 : static_cast<uint32_t>(hourMarkSeconds(next) - workSeconds);
}

inline uint32_t pomodorosToNextMark(uint32_t pomodoros) {
  const uint8_t next = pomodoroMarksEarned(pomodoros);
  return next >= POMODORO_MARK_COUNT ? 0u : POMODORO_MARK_COUNTS[next] - pomodoros;
}

// A count with its thousands grouped by commas - "1,000", "2,500" - for the
// web, which has the width for them. The glass writes "1500" bare: its rows
// cannot spare the comma, and a figure there is read at a glance, not compared.
inline void groupThousands(uint64_t value, char* out, size_t size) {
  if (!out || size == 0) return;
  char digits[24];
  snprintf(digits, sizeof(digits), "%llu", static_cast<unsigned long long>(value));
  const size_t n = strlen(digits);
  size_t o = 0;
  for (size_t i = 0; i < n && o + 1 < size; ++i) {
    if (i && (n - i) % 3 == 0) {
      if (o + 2 >= size) break;
      out[o++] = ',';
    }
    out[o++] = digits[i];
  }
  out[o] = '\0';
}

// The web's distance to the next mark: markDistanceText()'s rounding - whole
// hours rounded up, minutes for the last hour - with the count grouped and the
// Pomodoros given their noun. False once the ladder is complete.
inline bool markDistanceWebText(bool hours, uint64_t workSeconds,
                                uint32_t pomodoros, char* out, size_t size) {
  if (!out || size == 0) return false;
  out[0] = '\0';
  char count[24];
  if (hours) {
    const uint64_t left = secondsToNextHourMark(workSeconds);
    if (!left) return false;
    const bool minutes = left < 3600u;
    const uint64_t n = minutes ? (left + 59u) / 60u : (left + 3599u) / 3600u;
    groupThousands(n, count, sizeof(count));
    snprintf(out, size, "%s %s to go", count,
             minutes ? (n == 1 ? "minute" : "minutes") : (n == 1 ? "hour" : "hours"));
    return true;
  }
  const uint32_t left = pomodorosToNextMark(pomodoros);
  if (!left) return false;
  groupThousands(left, count, sizeof(count));
  snprintf(out, size, "%s %s to go", count, left == 1 ? "Pomodoro" : "Pomodoros");
  return true;
}

// How far a ladder has come from its last mark towards its next, in
// thousandths: the dashboard's ring round the next mark. It measures the step
// being climbed, not the whole ladder, so the ring is never a sliver on the way
// to 2,500 hours; from nothing to the first mark the step starts at zero. A
// complete ladder is 1000.
inline uint16_t markProgressPermille(bool hours, uint64_t workSeconds,
                                     uint32_t pomodoros) {
  if (hours) {
    const uint8_t n = hourMarksEarned(workSeconds);
    if (n >= HOUR_MARK_COUNT) return 1000;
    const uint64_t from = n ? hourMarkSeconds(n - 1) : 0;
    const uint64_t to = hourMarkSeconds(n);
    return static_cast<uint16_t>((workSeconds - from) * 1000u / (to - from));
  }
  const uint8_t n = pomodoroMarksEarned(pomodoros);
  if (n >= POMODORO_MARK_COUNT) return 1000;
  const uint32_t from = n ? POMODORO_MARK_COUNTS[n - 1] : 0;
  const uint32_t to = POMODORO_MARK_COUNTS[n];
  return static_cast<uint16_t>(static_cast<uint64_t>(pomodoros - from) * 1000u /
                               (to - from));
}

// Totals and the moment each mark was crossed, folded record by record in the
// order the store holds them. A date of 0 is a mark earned by a record written
// before the clock was set, or one crossed in trimmed history before the
// ledger existed: earned, but with no day to name. Whether a mark is earned is
// read from the totals, never from its date.
struct MarkTally {
  uint64_t workSeconds = 0;
  uint32_t pomodoros = 0;
  int64_t hourAt[HOUR_MARK_COUNT] = {};
  int64_t pomodoroAt[POMODORO_MARK_COUNT] = {};

  void addWork(uint32_t seconds, int64_t endedAt) {
    const uint64_t before = workSeconds;
    workSeconds += seconds;
    for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
      const uint64_t line = hourMarkSeconds(i);
      if (before < line && workSeconds >= line) hourAt[i] = endedAt > 0 ? endedAt : 0;
    }
  }

  void addPomodoro(int64_t endedAt) {
    if (pomodoros == UINT32_MAX) return;
    ++pomodoros;
    for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i) {
      if (pomodoros == POMODORO_MARK_COUNTS[i]) pomodoroAt[i] = endedAt > 0 ? endedAt : 0;
    }
  }
};

// How many marks one record crossed, on each ladder.
struct MarksCrossed {
  uint8_t hours = 0;
  uint8_t pomodoros = 0;
  uint8_t total() const { return static_cast<uint8_t>(hours + pomodoros); }
};

// What one record adds to the marks: its duration if it is work, and a
// Pomodoro if it is a work countdown in Pomodoro mode that completed. The one
// rule, used by the scan below and by the completion screens as a record is
// written, so the line that says a mark was earned and the view that shows it
// cannot count differently. ended falls back to start plus duration, then to
// undated.
inline MarksCrossed tallyMarkRecord(MarkTally& tally, bool work,
                                    bool completedPomodoro, uint32_t duration,
                                    int64_t start, int64_t end) {
  MarksCrossed crossed;
  if (!work) return crossed;
  const uint8_t hoursBefore = hourMarksEarned(tally.workSeconds);
  const uint8_t pomodorosBefore = pomodoroMarksEarned(tally.pomodoros);
  const int64_t ended = end > 0 ? end : start > 0 ? start + duration : 0;
  if (duration > 0) tally.addWork(duration, ended);
  if (completedPomodoro) tally.addPomodoro(ended);
  crossed.hours = static_cast<uint8_t>(hourMarksEarned(tally.workSeconds) - hoursBefore);
  crossed.pomodoros =
      static_cast<uint8_t>(pomodoroMarksEarned(tally.pomodoros) - pomodorosBefore);
  return crossed;
}

// What one history line adds to the marks, read the way the dashboard reads
// it: tracked work is a work timer's amended duration; a Pomodoro is a work
// timer in Pomodoro mode that completed. Breaks carry "mode":"pomodoro" too, so
// mode alone would count every break; extensions and overtime have modes of
// their own and are never Pomodoros.
inline void tallyMarkLine(MarkTally& tally, const char* text, const FoldedRecord& record) {
  if (text == nullptr || record.kind != HistoryRecordKind::Activity) return;
  char kind[8] = {};
  if (!jsonFieldText(text, "kind", kind, sizeof(kind)) || strcmp(kind, "work") != 0) return;
  char mode[12] = {};
  char status[12] = {};
  const bool completedPomodoro =
      jsonFieldText(text, "mode", mode, sizeof(mode)) && strcmp(mode, "pomodoro") == 0 &&
      jsonFieldText(text, "status", status, sizeof(status)) &&
      strcmp(status, "completed") == 0;
  tallyMarkRecord(tally, true, completedPomodoro,
                  record.duration > 0 ? static_cast<uint32_t>(record.duration) : 0,
                  record.start, record.end);
}

// The longest run of qualifying days anywhere in the window, by the streak's
// own floor and its rest days: a rest day with no work neither ends a run nor
// adds to it (C1). The current streak is the run that touches today; this is
// the best one the window still holds. The ledger's best is not recounted under
// this rule - the owner's go of 31 December 2026 keeps it as it was counted -
// so a longer run counted here simply replaces it, as any longer run does.
inline uint16_t longestStreak(const uint32_t* daySeconds, uint16_t count,
                              const RestDays& rest,
                              uint32_t minimum = STREAK_MIN_SECONDS) {
  if (daySeconds == nullptr) return 0;
  uint16_t best = 0, run = 0;
  for (uint16_t i = 0; i < count; ++i) {
    if (daySeconds[i] >= minimum) {
      ++run;
    } else if (!rest.at(i)) {
      run = 0;
    }
    if (run > best) best = run;
  }
  return best;
}

inline uint16_t longestStreak(const uint32_t* daySeconds, uint16_t count,
                              uint32_t minimum = STREAK_MIN_SECONDS) {
  return longestStreak(daySeconds, count, RestDays{}, minimum);
}

// What the store can no longer show: the totals and mark dates of segments it
// has trimmed, and the best streak ever reached (the streak window is 400 days
// and the store may outlive it). A marker file beside the export mark, for the
// same reasons - it belongs to the history, clear() takes it, and it is not a
// setting.
//
// throughSegment is the newest segment folded in. The ledger is written before
// the segment is deleted, so a power cut between the two leaves a segment that
// is both carried and still on disk; the scan skips every segment at or below
// this number, which makes the pair safe in either order of failure.
//
// partial says the store had already trimmed before this firmware began
// carrying totals forward, so the lifetime figures start at the oldest record
// the cube still holds. It is set once and never cleared except by clear().
struct MarkLedger {
  MarkTally carried;
  uint16_t bestStreak = 0;
  uint16_t throughSegment = 0;
  bool partial = false;
};

constexpr uint8_t MARK_LEDGER_VERSION = 1;

// "M1" + 5 header numbers + 15 dates, each at most 20 characters, and the check.
constexpr size_t MARK_LEDGER_TEXT_SIZE = 3 + 24 * (5 + HOUR_MARK_COUNT + POMODORO_MARK_COUNT) + 16;

// FNV-1a over the text before the check field. Not a defence against an
// adversary, only against a half-written or hand-edited file being read as a
// ledger: anything that fails it reads as no ledger at all.
inline uint32_t markLedgerCheck(const char* text, size_t length) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < length; ++i) {
    h ^= static_cast<uint8_t>(text[i]);
    h *= 16777619u;
  }
  return h;
}

inline bool markLedgerText(const MarkLedger& ledger, char* out, size_t size) {
  if (out == nullptr || size < MARK_LEDGER_TEXT_SIZE) return false;
  int n = snprintf(out, size, "M%u %llu %lu %u %u %u",
                   static_cast<unsigned>(MARK_LEDGER_VERSION),
                   static_cast<unsigned long long>(ledger.carried.workSeconds),
                   static_cast<unsigned long>(ledger.carried.pomodoros),
                   static_cast<unsigned>(ledger.bestStreak),
                   static_cast<unsigned>(ledger.throughSegment), ledger.partial ? 1u : 0u);
  for (uint8_t i = 0; i < HOUR_MARK_COUNT; ++i) {
    n += snprintf(out + n, size - n, " %lld", static_cast<long long>(ledger.carried.hourAt[i]));
  }
  for (uint8_t i = 0; i < POMODORO_MARK_COUNT; ++i) {
    n += snprintf(out + n, size - n, " %lld",
                  static_cast<long long>(ledger.carried.pomodoroAt[i]));
  }
  const uint32_t check = markLedgerCheck(out, static_cast<size_t>(n));
  n += snprintf(out + n, size - n, " #%08lx", static_cast<unsigned long>(check));
  return n > 0 && static_cast<size_t>(n) < size;
}

inline bool parseMarkLedger(const char* text, MarkLedger& out) {
  out = MarkLedger{};
  if (text == nullptr || text[0] != 'M') return false;
  const char* hash = strrchr(text, '#');
  if (hash == nullptr || hash == text || hash[-1] != ' ') return false;
  unsigned long check = 0;
  if (sscanf(hash, "#%8lx", &check) != 1) return false;
  if (markLedgerCheck(text, static_cast<size_t>(hash - 1 - text)) != check) return false;
  unsigned version = 0, best = 0, through = 0, partial = 0;
  unsigned long long work = 0;
  unsigned long pomodoros = 0;
  int used = 0;
  if (sscanf(text, "M%u %llu %lu %u %u %u%n", &version, &work, &pomodoros, &best, &through,
             &partial, &used) != 6 ||
      version != MARK_LEDGER_VERSION || best > 65535u || through > 65535u || partial > 1u) {
    return false;
  }
  MarkLedger ledger;
  ledger.carried.workSeconds = work;
  ledger.carried.pomodoros = static_cast<uint32_t>(pomodoros);
  ledger.bestStreak = static_cast<uint16_t>(best);
  ledger.throughSegment = static_cast<uint16_t>(through);
  ledger.partial = partial == 1u;
  const char* p = text + used;
  for (uint8_t i = 0; i < HOUR_MARK_COUNT + POMODORO_MARK_COUNT; ++i) {
    long long value = 0;
    int step = 0;
    if (sscanf(p, " %lld%n", &value, &step) != 1 || value < 0) return false;
    if (i < HOUR_MARK_COUNT) ledger.carried.hourAt[i] = value;
    else ledger.carried.pomodoroAt[i - HOUR_MARK_COUNT] = value;
    p += step;
  }
  if (p != hash - 1) return false;
  out = ledger;
  return true;
}

// The ledger's figures carried into a fresh tally, so a scan of the history
// the store still holds continues from where the trimmed part ended.
inline MarkTally markTallyFrom(const MarkLedger& ledger) { return ledger.carried; }

// Unpacks a mark's art (MarkArt.h) one row at a time into colour indices, for
// drawIndexedBitmap(). Each byte is one run: its length less one in the high
// nibble, its palette index in the low. Rows never share a run, so a row is
// complete when width pixels have been written; a stream that ends early, or
// a run that would cross the row's end, is damage, and the row reports false
// rather than drawing half of one.
struct MarkRunReader {
  const uint8_t* runs = nullptr;
  size_t length = 0;
  size_t at = 0;

  MarkRunReader(const uint8_t* data, size_t bytes) : runs(data), length(bytes) {}

  bool nextRow(uint8_t* out, uint16_t width) {
    if (runs == nullptr || out == nullptr) return false;
    uint16_t x = 0;
    while (x < width) {
      if (at >= length) return false;
      const uint8_t b = runs[at++];
      const uint16_t n = static_cast<uint16_t>((b >> 4) + 1);
      if (x + n > width) return false;
      memset(out + x, b & 0x0F, n);
      x = static_cast<uint16_t>(x + n);
    }
    return true;
  }

  bool finished() const { return at == length; }
};

// The palette a mark not yet earned is drawn in: the same art in four dim
// tones of the ground, picked by how light each colour is, so the next mark
// shows as a silhouette of itself and needs no second image. Index 0, the
// ground, stays exactly ink.
//
// Four fixed tones rather than every colour pulled towards ink: the indexed
// canvas never gives a colour slot back (DESIGN.md 10), and dimming each of the
// marks' 47 colours would spend up to 47 more. These spend four, once. Lightness
// rather than hue is what survives - which is the point of a silhouette: it is
// the form that says what is coming, not the material.
constexpr uint8_t MARK_SILHOUETTE_TONES = 4;

constexpr float MARK_SILHOUETTE_MIX[MARK_SILHOUETTE_TONES] = {0.08f, 0.13f,
                                                              0.19f, 0.26f};

constexpr uint8_t markSilhouetteTone(uint16_t colour) {
  // Rec. 601 weights on the 8-bit expansion of each channel.
  return static_cast<uint8_t>(
      ((77u * (((colour >> 11) & 0x1F) * 255u / 31u) +
        150u * (((colour >> 5) & 0x3F) * 255u / 63u) +
        29u * ((colour & 0x1F) * 255u / 31u)) >> 8) *
      MARK_SILHOUETTE_TONES / 256u);
}

constexpr uint16_t markSilhouetteColour(uint16_t colour, uint16_t ink,
                                        uint16_t light) {
  return colour == ink
             ? ink
             : mixRgb565(ink, light,
                         MARK_SILHOUETTE_MIX[markSilhouetteTone(colour)]);
}

// ---------------------------------------------------------------------------
// Browsing a ladder
// ---------------------------------------------------------------------------
// A Marks view shows one entry at a time. The entries are the marks earned,
// oldest first, then - while the ladder has one left - the next mark to earn,
// drawn as a silhouette. The view opens on the latest mark earned, or on the
// silhouette when none is. An upright drag moves one entry: up to older, down
// to newer, which puts the next mark above the latest - higher up the ladder,
// where it is. A drag past either end does nothing; there is nothing there to
// wrap to that would not read as the ladder starting again.
constexpr uint8_t markEntries(uint8_t earned, uint8_t ladderCount) {
  return earned < ladderCount ? static_cast<uint8_t>(earned + 1) : ladderCount;
}

constexpr uint8_t markOpeningEntry(uint8_t earned) {
  return earned ? static_cast<uint8_t>(earned - 1) : 0;
}

constexpr uint8_t markEntryAfterDrag(uint8_t entry, uint8_t entries,
                                     bool towardsOlder) {
  return towardsOlder ? (entry ? static_cast<uint8_t>(entry - 1) : 0)
         : entry + 1 < entries ? static_cast<uint8_t>(entry + 1)
         : entry;
}

// Whether the entry is a mark still to earn. Its index is the ladder's index,
// so the same art draws both.
constexpr bool markEntryIsNext(uint8_t entry, uint8_t earned) {
  return entry >= earned;
}

static_assert(markEntries(0, 8) == 1 && markEntries(3, 8) == 4 &&
                  markEntries(8, 8) == 8,
              "earned marks, and the next while one is left");

static_assert(markOpeningEntry(0) == 0 && markOpeningEntry(3) == 2,
              "opens on the latest mark, or the silhouette when none");

static_assert(markEntryAfterDrag(2, 4, false) == 3 &&
                  markEntryAfterDrag(3, 4, false) == 3 &&
                  markEntryAfterDrag(0, 4, true) == 0 &&
                  markEntryAfterDrag(2, 4, true) == 1,
              "down to newer, up to older, still at either end");

// A mark is unseen until its ladder's view has been opened since it was earned.
// The count seen is kept, not the marks: a mark taken back by an amendment and
// earned again is new again, so a refresh that finds fewer earned than seen
// lowers the seen count to match (markSeenAfterRefresh) rather than letting the
// old count hide the next one.
constexpr bool markUnseen(uint8_t earned, uint8_t seen) { return earned > seen; }

constexpr uint8_t markSeenAfterRefresh(uint8_t earned, uint8_t seen) {
  return seen > earned ? earned : seen;
}

static_assert(markUnseen(3, 2) && !markUnseen(3, 3) && !markUnseen(2, 3) &&
                  markSeenAfterRefresh(2, 3) == 2 &&
                  markSeenAfterRefresh(4, 3) == 3,
              "a mark lights its dot until its view is opened");

// The silhouette's line: how far there is to go. Hours in whole hours rounded
// up, so the line never reads "0 hours" while a mark is still unearned, and in
// minutes for the last hour. Pomodoros are counted as they are: the line has no
// room for the word, and the cairn above it and /help say what is counted. The
// short forms are for larger text, where "1500 h to go" is wider than the row.
// Returns false, writing nothing useful, when there is no next mark.
inline bool markDistanceText(bool hours, uint64_t workSeconds,
                             uint32_t pomodoros, bool shortForm, char* out,
                             size_t size) {
  if (!out || size == 0) return false;
  out[0] = '\0';
  if (hours) {
    const uint64_t left = secondsToNextHourMark(workSeconds);
    if (!left) return false;
    if (left < 3600u) {
      const unsigned minutes = static_cast<unsigned>((left + 59u) / 60u);
      snprintf(out, size, shortForm ? "%u min left" : "%u minutes to go",
               minutes);
    } else {
      const unsigned long whole =
          static_cast<unsigned long>((left + 3599u) / 3600u);
      snprintf(out, size, shortForm ? "%lu h left" : "%lu hours to go", whole);
    }
    return true;
  }
  const uint32_t left = pomodorosToNextMark(pomodoros);
  if (!left) return false;
  snprintf(out, size, "%lu to go", static_cast<unsigned long>(left));
  return true;
}
