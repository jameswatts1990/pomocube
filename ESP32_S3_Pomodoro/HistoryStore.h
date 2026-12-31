#pragma once

#include <LittleFS.h>
#include <new>
#include "AppTypes.h"

class HistoryStore {
 public:
  // What the standby face reads: tracked work since local midnight, and the run
  // of consecutive days that qualify. Both come from one pass over the file, so
  // the two figures on the glass can never describe different scans.
  struct FocusSummary {
    uint32_t todaySeconds = 0;
    uint16_t streakDays = 0;
    uint8_t weekDays = 0;  // Days of the last seven, today included, with focus.
    // How many of those seven count at all: every day but a rest day with no
    // work in it (C1). Seven with no rest days set.
    uint8_t weekWindow = STREAK_WEEK_DAYS;
    // Today is one of the owner's rest days: no target is shown on it.
    bool restToday = false;
    // False until the clock has been set. Without a date there is no "today" to
    // count towards, and a figure guessed from an unsynced clock would be worse
    // than no figure at all.
    bool valid = false;
    // What summary.json adds (A05), from the same pass. Tracked work only,
    // amendments applied; the week starts on the owner's week start.
    uint32_t weekSeconds = 0;
    SideWorkTally sides;
    // The marks, from the same pass (see "Marks" in CoreLogic.h): lifetime
    // tracked work and completed Pomodoros, the ledger's trimmed history
    // included, and when each mark was crossed. Filled with or without a
    // clock - a total needs no date - so read these regardless of valid.
    MarkTally marks;
    // The best streak the cube has seen: the longest run in the streak window,
    // or the ledger's, whichever is longer.
    uint16_t bestStreakDays = 0;
    // The store had trimmed before totals were carried forward, so the
    // lifetime figures begin at its oldest record.
    bool marksPartial = false;
  };

  // How much of the history partition is gone, and whether the store has begun
  // dropping its oldest records to stay inside it. Read rather than
  // accumulated: the figures have to survive a reset and a manual deletion, and
  // LittleFS is the only thing that knows what the records actually cost once
  // block overhead is counted.
  //
  // usedBytes() walks the block map, so this is cheap but not free - callers
  // hold the result rather than asking per frame.
  struct StorageUsage {
    uint32_t usedBytes = 0;
    uint32_t totalBytes = 0;
    uint32_t historyBytes = 0;  // The records alone, across every segment.
    uint32_t droppedRecords = 0;
    // Sealed segments deleted to make room, over the life of the store. Derived
    // from the numbering rather than counted: segments are numbered upwards and
    // never reused, so the oldest surviving index is one more than the number
    // that have gone. That makes the figure free, exactly right after a reboot,
    // and impossible to disagree with the files on disk.
    uint32_t trimmedSegments = 0;
    uint8_t percent = 0;
    // Full enough that the next rotation will delete the oldest segment. The
    // window between this and the first deletion is the only warning an owner
    // gets while their whole history is still there.
    bool nearFull = false;
    // The store has already deleted something. Unlike nearFull this is not a
    // threshold but a fact, and it stays true for the life of the store: an
    // owner who wants the early weeks back has to have exported them.
    bool trimmed = false;
    // The store refused a write since boot - which now means eviction could not
    // free enough either, so this is a fault rather than the expected end of a
    // full store. A timer that was completed but never recorded may not be
    // reported to the serial monitor alone.
    bool dropping = false;
    // False when the partition could not be read. A store the device cannot
    // measure is reported as a fault, never as a store with room to spare.
    bool valid = false;
  };

  // The sealed segments, oldest first. History is not one file: appends land in
  // the active file, which is sealed and renumbered once it reaches
  // SEGMENT_BYTES, and a full store is kept inside its partition by deleting
  // the lowest-numbered sealed segment.
  //
  // That is the whole reason for the split. Dropping the oldest records out of a
  // single file means rewriting it, a rewrite needs as much free space again as
  // the file it replaces, and a store that has just run out of room is
  // precisely where that space does not exist. Deleting a segment needs none:
  // it is one unlink, it is atomic, and a power cut during it leaves either the
  // segment or no segment rather than half a history.
  struct SegmentList {
    static const uint8_t MAX = 64;
    uint16_t index[MAX] = {};
    uint8_t count = 0;
  };

  bool begin();
  bool append(const SessionRecord& record);
  bool appendFocusSession(const FocusSessionRecord& record);
  // The running timer's checkpoint. Kept in NVS rather than in the history
  // files: it is rewritten once a minute, which NVS wear-levels across its
  // pages, and it must never be read as a record by any history view.
  bool saveCheckpoint(const TimerCheckpoint& checkpoint);
  bool loadCheckpoint(TimerCheckpoint& checkpoint);
  void clearCheckpoint();
  // Closes a checkpoint left by a previous boot: the timer as interrupted and
  // the session as ended automatically, both at the moment it was saved.
  // Returns whether anything was recovered.
  bool recoverCheckpoint();
  // Drops lines that fail their CRC, and nothing else. There is no age limit:
  // records are kept until the owner deletes them or the partition fills, which
  // is why this no longer needs the clock.
  void repair();
  StorageUsage usage() const;

  // Every record in the store, oldest first, across the sealed segments and
  // then the active file. Lines that fail their CRC are skipped, so a caller
  // sees only records it can trust. fn returns false to stop early.
  //
  // A template rather than a std::function: this is the inner loop of every
  // figure the cube draws, and it runs on a device where an indirect call per
  // record is not free.
  template <typename Fn>
  void forEachLine(Fn&& fn) const {
    const SegmentList list = segments();
    for (uint8_t i = 0; i < list.count; ++i) {
      if (!readLines(segmentPath(list.index[i]), fn)) return;
    }
    readLines(activePath(), fn);
  }

  // The same walk, with each line's place in the store: the segment number it
  // lives in - the active file counted as the number it will be sealed under -
  // and its byte offset there. That place is what the export mark records.
  template <typename Fn>
  void forEachLineAt(Fn&& fn) const {
    const SegmentList list = segments();
    for (uint8_t i = 0; i < list.count; ++i) {
      if (!readLinesAt(segmentPath(list.index[i]), list.index[i], fn)) return;
    }
    readLinesAt(activePath(), activeIndex(list), fn);
  }

  // ---- Amendments (record version 5) ----------------------------------------
  //
  // History is append-only and amendable: a timer is excluded, restored or
  // trimmed, and a session given a note, by appending a line that names it by
  // its place (see "History record version 5" in CoreLogic.h). Nothing here
  // ever rewrites a record.
  //
  // Every figure reads through forEachRecord(), which applies them: an
  // excluded timer is not handed over at all, a trimmed one arrives with its
  // amended end and duration, and the amendment lines themselves - like any
  // record kind newer than this firmware - are in no figure. forEachLine() is
  // still the raw store, for the export and for anything that counts lines.
  //
  // fn(const String& line, const FoldedRecord& record) returns false to stop.
  template <typename Fn>
  void forEachRecord(Fn&& fn) const {
    const AmendmentIndex& index = amendments();
    forEachFoldedRecord([&](auto&& visit) { walkLines(visit); }, index, fn);
  }

  // A record's place, as a page reads it from FoldedRecord, with the checksum
  // the line carried when it was shown: the amendment is refused if the line
  // now at that place is not the one the owner was looking at.
  struct Place {
    uint16_t segment = 0;
    uint32_t offset = 0;
    uint32_t crc = 0;
  };
  enum class AmendResult : uint8_t {
    Done,
    // Nothing at that place, or not the line the page showed.
    NotFound,
    // The line is there, but the change is not allowed: a later end, an
    // exclusion of a session, a note on a timer.
    Refused,
    // The write itself failed; the store reports it like any refused write.
    Failed,
    // Asked to change nothing - Edit saved with both times as recorded - so
    // nothing was written.
    Unchanged,
  };
  AmendResult exclude(const Place& timer);
  AmendResult restore(const Place& timer);
  // from 0 keeps the recorded start.
  AmendResult trim(const Place& timer, time_t until, time_t from = 0);
  // A new start and end as times of day, as the history page's Edit sends
  // them: the timer's own start and zone turn the clocks into moments
  // (trimRangeFromClock). An hour above 23 leaves that end as it is.
  // localFrom and localUntil are the kept ends on the wall clock the timer was
  // written under, for the sentence that says what was done; set only when
  // the trim was written.
  AmendResult trimTo(const Place& timer, uint8_t fromHour, uint8_t fromMinute,
                     uint8_t untilHour, uint8_t untilMinute, int64_t& localFrom,
                     int64_t& localUntil);
  // The session a record at this place belongs to, or 0 if the line there is
  // not the one the checksum names. The page an amendment came from reopens
  // that session's card.
  uint32_t sessionIdAt(const Place& place) const;
  // Empty text clears the session's note. The text is bounded to
  // HISTORY_NOTE_MAX_CHARS and made one line before it is stored.
  AmendResult note(const Place& session, const char* text);
  // The session's newest note, as plain text - escape it for wherever it goes.
  // Empty if it has none.
  String noteFor(uint32_t sessionId) const;
  // Amendments that name a timer the store no longer holds. They stay on disk
  // until their own segment is trimmed, and count for nothing.
  uint32_t orphanedAmendments() const { return amendments().orphaned; }
  // The amendment index could not be held in RAM in full, so some figures
  // are being read as recorded. Retried on the next amendment or import.
  bool amendmentsIncomplete() const { return amendments().incomplete(); }

  // The JSON export's objects in order: the lines, and between them a marker
  // wherever the next line's place cannot be worked out from the last (see
  // exportHistoryObjects). fn(text, length) returns false to stop.
  template <typename Fn>
  void forEachExportObject(Fn&& fn) const {
    exportHistoryObjects([&](auto&& visit) { walkLines(visit); },
                         [&](const char* text, size_t length, bool) {
                           return fn(text, length);
                         });
  }

  static String activePath();
  static String segmentPath(uint16_t index);
  // Read from the filesystem on each call rather than cached: another surface
  // may have deleted the history, and a stale list would read a file that is
  // no longer there and report a fault for it.
  static SegmentList segments();
  // Records the store could not write since boot, sticky so a single dropped
  // timer is still reported minutes later when the owner next looks. Reset by
  // clear(), which is the one action that reliably makes room.
  uint32_t droppedRecords() const { return droppedRecords_; }
  bool clear();
  // The factory reset's half of the wipe: formats the whole file system, so
  // the crash log and anything a later feature keeps there go too - not only
  // the files clear() knows by name. Leaves the store unusable until restart.
  bool formatStorage();

  // ---- The export watermark -------------------------------------------------
  //
  // Deleting history is now part of a workflow rather than only a way out of
  // one: export, erase, carry on recording. That makes an unexported deletion
  // the expensive mistake, and "Export first if you want to keep it" is a
  // sentence, not a safeguard - it says the same thing to an owner who exported
  // an hour ago and to one who has never exported at all.
  //
  // So the cube remembers how far its last export reached, and the delete form
  // says what is not yet in a file. A marker file rather than a Preferences key:
  // it belongs to the history rather than to the settings, clear() should take
  // it, and it costs no schema migration.
  //
  // The honest limit: this records that the cube SERVED an export, which is not
  // quite the same as the owner having the file. A download abandoned in the
  // browser cannot be seen from here. Typing DELETE remains the real gate; this
  // only makes the form able to say something true rather than something
  // generic.
  //
  // Version 3 records a place in the store rather than the newest start time
  // (D12): a record written before the clock was set has start 0, could never
  // be behind a time, and kept "N added since your last export" up for good.
  // The mark also carries when the export was taken, which is the date the
  // delete form quotes - it used to quote the newest record's start instead.
  bool markExported(time_t takenAt);
  ExportMark exportMark() const;
  time_t newestStart() const;
  uint32_t recordsAfterMark(const ExportMark& mark) const;
  // The start of the oldest datable record, for "how far back history goes"
  // once the store has trimmed. Reads from the front of the oldest segment and
  // stops at the first record with a start, so it costs one file, not a scan.
  time_t oldestStart() const;

  // ---- The record's zone (item 17) -------------------------------------------
  //
  // Minutes east of UTC of the zone installed now, at the instant t. False for
  // an unset clock.
  static bool localOffsetMinutes(time_t t, int16_t& out);
  // A record's start on the local wall clock it was written under, read as if
  // it were UTC, so localDayOf() gives the day it fell on. A line written
  // without a zone is read in the zone installed now.
  static int64_t localStartOf(const String& line, int64_t start);

  // ---- Import ---------------------------------------------------------------
  //
  // Restoring an export onto a cube. Records arrive one JSON object at a time,
  // oldest first, and are written straight into fresh segments - so an import
  // is the same shape on disk as history the cube recorded itself, and every
  // read path walks it without knowing where it came from.
  //
  // Each object carries the CRC it was exported with, so an import is verified
  // rather than trusted: a record altered in a spreadsheet on the way through
  // fails its checksum and is refused. That is the whole defence here, and it
  // is why the interchange format has to be the store's own JSON rather than
  // the CSV, which has no checksum to check.
  struct ImportResult {
    uint32_t accepted = 0;
    // Failed its CRC, or was not a record at all. Counted rather than fatal:
    // one bad row in a long export should not cost the owner the other 4,000.
    uint32_t rejected = 0;
    // An amendment whose target is not in the file, or not at the place it
    // names. Refused rather than folded into whatever is there instead.
    uint32_t unmatched = 0;
    // True if the store ran out of room part way through, in which case the
    // records that did land are kept and the owner is told it was cut short.
    bool full = false;
    bool ok = false;
  };

  // Nothing recorded and nothing imported: no sealed segments, and an active
  // file of zero bytes.
  bool isEmpty() const;
  // Refuses unless the store is empty. An import has to land as the oldest
  // history on the cube - segments are read in numeric order and trimmed
  // lowest-first - and merging older records underneath existing ones would
  // mean renumbering every segment above them, with a half-renumbered store as
  // the failure mode. Requiring an empty store is the honest version of that,
  // and it is exactly the case an owner setting up a new cube is in.
  bool importBegin();
  void importObject(const String& object);
  ImportResult importFinish();
  bool importing() const { return importing_; }
  // What is still open on the cube, added to the dashboard's figures so they
  // count the timer and the session in progress rather than standing still
  // until each closes. The store only ever sees closed records, so this comes
  // from the caller, already cut to what the figures should add.
  struct LiveFigures {
    uint32_t workToday = 0;   // the running work timer, today's share
    uint32_t breakToday = 0;  // the running break, today's share
    uint32_t wall = 0;        // the open session's wall time so far
    bool sessionOpen = false;
    // Sessions are filed under the day they started, closed or open, so a
    // session begun before midnight adds to the week but not to today.
    bool sessionToday = false;
    bool sessionThisWeek = false;
  };
  // dayStart is local midnight, supplied by the caller so the "Today" tile
  // and the daily-target bars on the same page share one day boundary.
  // weekStart is the first midnight of this week, by the owner's week start.
  // targetMinutes is the sum of the enabled sides' daily targets, which the
  // hero's ring fills towards; 0 draws no ring. The store never sees the
  // configuration, so the caller adds it up.
  //
  // Every live figure is a span carrying data-live (what it counts), data-base
  // (the closed records alone, in seconds) and data-unit, and every live ring
  // carries data-ring, data-target and data-base, so the dashboard script can
  // add the open timer to the base once a second without asking the store
  // again - see the figures() step in handleDashboard().
  //
  // weekRings is the week tile's weekly targets (C2), built by the caller from
  // the settings and the summary pass, which the store never sees.
  String dashboardHtml(time_t now, time_t dayStart, time_t weekStart,
                       uint32_t targetMinutes, const LiveFigures& live,
                       const String& weekRings) const;
  // The session cards, each a session's overview followed by the individual
  // timers that made it up. Sessions are the unit an owner recognises - "this
  // morning" - and the timers inside one are the detail they go looking for
  // afterwards, so the list sits behind one "Show sessions" disclosure per
  // day rather than being spent on the page by default. since bounds the list
  // to a day; 0 takes the whole file. until, where given, ends it: a session
  // starting at or after it is left out, so one past day can be listed alone
  // (C3: a tap on the year lists that day's sessions).
  //
  // editable is the history page (B11): each timer row carries Remove (an
  // exclusion) and, for a timer with an end, Edit, which opens a start and
  // end to shorten it to; a removed timer stays listed, struck through, with
  // Undo; each session card carries its note field. Without it, as on the
  // dashboard, a removed timer is simply not there. The day holding
  // openSession - the card an amendment was just made on - arrives open, as
  // does the first when openFirst is set.
  //
  // days, where given, groups the list by local day under a heading carrying
  // the day's ring: the work of every record that day, not only of the
  // sessions shown, against the targets as they are set now - the same
  // reading the glass's rim makes (dayRing()). The store never sees the
  // configuration, so the caller hands the targets in.
  struct SessionDays {
    time_t now = 0;  // 0 when the clock is not set: no Today or Yesterday
    uint16_t targetMinutes[4] = {0, 0, 0, 0};
    uint8_t countedMask = 0;
    // Each side's name as it is set now, for the day's "By activity"; the
    // caller's own storage, which outlives the call.
    const char* names[4] = {nullptr, nullptr, nullptr, nullptr};
    // The rest days (C1): a rest day's heading has no target and says so.
    uint8_t restMask = 0;
  };
  String sessionsHtml(time_t since, uint16_t limit, bool openFirst,
                      const TimeLocale& locale, bool editable = false,
                      uint32_t openSession = 0,
                      const SessionDays* days = nullptr,
                      time_t until = 0) const;
  // One day's heading in that list; sums are its four side totals, or null.
  static String dayHeadingHtml(int32_t day, int32_t today, const uint32_t* sums,
                               const SessionDays& days, const TimeLocale& locale);
  // The figures and the by-activity list under a day's heading.
  static String dayOverviewHtml(uint32_t workSeconds, uint16_t sessions, uint16_t pomodoros,
                                uint16_t openTimers, uint16_t breaks, uint32_t pausedSeconds,
                                const uint32_t* sideSeconds, const SessionDays& days);

  // Tracked work bucketed by calendar week or month, for the history charts.
  //
  // Buckets are fixed windows computed from the clock rather than from what the
  // file happens to contain, so a week with no work is a gap in the chart
  // rather than a week that silently disappears and slides the others along.
  struct FocusBuckets {
    static const uint8_t MAX_BUCKETS = 8;
    // Four sides plus four renames inside one window. More than that folds a
    // name into its side's first series, which the chart then says.
    static const uint8_t MAX_SERIES = 8;
    uint8_t count = 0;  // Filled oldest-first; index count-1 is the current one.
    // One series per side AND name, in side order (D10). Bucketing by side
    // alone and labelling with today's names relabelled eight weeks of a
    // renamed side's old client as the new one.
    SeriesKey series[MAX_SERIES];
    uint8_t seriesCount = 0;
    // Seconds of tracked WORK per series, and recovery kept separately: a
    // break is not focus and may never be added to a side's total (see the
    // same rule in focusSummary).
    uint32_t seriesSeconds[MAX_BUCKETS][MAX_SERIES] = {};
    uint32_t breakSeconds[MAX_BUCKETS] = {};
    // The whole window summed, which is what the donut divides. Kept here
    // rather than re-derived by the caller so both charts on the page are
    // guaranteed to describe the same scan of the same file.
    uint32_t windowSeriesSeconds[MAX_SERIES] = {};
    uint32_t windowBreakSeconds = 0;
    // Work that found no series at all: more names than MAX_SERIES on sides
    // that had none yet. Reported under the chart rather than lost from it.
    uint32_t unplacedSeconds = 0;
    char labels[MAX_BUCKETS][8] = {};
    // False until the clock has been set. Without a date there are no calendar
    // weeks to bucket into, and a chart drawn from an unsynced clock would
    // attribute real work to the wrong week.
    bool valid = false;
  };
  FocusBuckets focusBuckets(time_t now, bool monthly, const TimeLocale& locale) const;
  // All four sides in one pass, out[0] being side 1. This was once asked per
  // side, which meant four scans of the whole store to draw one row of target
  // rings - and since the store became a sequence of segments, four times the
  // file opens as well.
  void secondsForSidesSince(time_t since, uint32_t out[4]) const;
  // ---- The marks ledger ------------------------------------------------------
  //
  // What a trimmed segment contributed to the marks, carried forward when it is
  // deleted, and the best streak reached (see MarkLedger in CoreLogic.h). Read
  // afresh on each call, like the export mark: clear() may have taken it.
  MarkLedger markLedger() const;
  // Keeps a new best streak. Writes only when days beats the stored best, so a
  // streak costs at most one small write a day.
  void rememberBestStreak(uint16_t days);
  // How many of each ladder's marks the owner has had on the glass, which is
  // what lights a Marks view's dot until it is opened (markUnseen() in
  // CoreLogic.h). In NVS beside the checkpoint rather than in the ledger: it is
  // written when the owner looks, not when history moves, and a write per look
  // to a LittleFS file that also guards trimmed history would be the wrong
  // trade. A missing key reads as nothing seen, so a cube that already holds
  // marks when it first learns of them lights both dots once.
  struct MarksSeen {
    uint8_t hours = 0;
    uint8_t pomodoros = 0;
  };
  MarksSeen marksSeen() const;
  void saveMarksSeen(const MarksSeen& seen);

  // The tracked work one focus session holds, amendments applied: what the
  // session summary on the glass reports when the owner ends it. Read from
  // the store rather than kept in RAM so a session restored from its
  // checkpoint after a restart is still added up whole.
  uint32_t workSecondsForSession(uint32_t sessionId) const;
  // weekStart is WEEK_START_MONDAY or WEEK_START_SUNDAY, for the week figures
  // summary.json reads; the glass reads only today, the streak and weekDays,
  // which do not depend on it.
  // restMask is schema 22's rest days (C1): a rest day with no work neither
  // breaks the streak nor counts in it, and is left out of weekDays.
  FocusSummary focusSummary(time_t now, uint8_t weekStart, uint8_t restMask) const;
  // The year at a glance and the patterns card (C3, C4): every work record's
  // day, side, hour and length over the last 53 weeks, in one pass. False with
  // no clock, when there is no today to count back from. One full read of the
  // store, like focusSummary(); the caller holds the scan on the heap.
  bool yearScan(time_t now, uint8_t weekStart, YearScan& scan) const;
  // The CSV. workOnly drops session and break rows, which is the file an
  // invoice is built from: one row per stretch of work, one column to sum.
  // Amendments are applied: an excluded timer has no row, a trimmed one has
  // its amended end and duration and says "trimmed", and every row of a
  // session with a note carries it.
  static String csvHeader();
  static String recordToCsv(const String& line, const FoldedRecord& record,
                            const String& note, bool workOnly,
                            const TimeLocale& locale);
  // The local-time columns follow the owner's clock format and date order.
  // Every CSV row in store order; sink(row) returns false to stop.
  template <typename Sink>
  void csvRows(bool workOnly, const TimeLocale& locale, Sink&& sink) const {
    uint32_t noteSession = 0;
    String noteText;
    forEachRecord([&](const String& line, const FoldedRecord& record) {
      const uint32_t sessionId = static_cast<uint32_t>(jsonIntField(line, "sessionId"));
      // A session's timers and then its own row arrive together, so the note
      // is read once for the run of them rather than once per row.
      if (sessionId != noteSession) {
        noteSession = sessionId;
        noteText = sessionId ? noteFor(sessionId) : String();
      }
      const String csv = recordToCsv(line, record, noteText, workOnly, locale);
      return csv.length() == 0 || sink(csv);
    });
  }

  // The per-day, per-activity summary (item 4): one row per local day, side
  // and name, with exact minutes and four-place hours. buildDaySummary() in
  // CoreLogic.h reads the store two or three times so that a record arriving
  // days late still joins its day's row, holding a few days of rows at most.
  // Those rows live on the heap for the length of the export: begin() is
  // called only once they are allocated, so a refusal can still be an error
  // page, and false means nothing was sent. sink is handed each CSV line.
  static String summaryCsvHeader();
  using DaySummaryScratch = DaySummaryWork<24, 24>;
  template <typename Begin, typename Sink>
  //
  // range keeps only the days inside it (A12). A timer's minutes are tested day
  // by day, so one that runs from the last evening of a month into the first
  // morning of the next gives each file its own minutes; its counts stay with
  // the day it started, in or out of the range with that day.
  bool daySummaryCsv(const TimeLocale& locale, Begin&& begin, Sink&& sink,
                     DayRange range = DayRange{}) const {
    return daySummaryRows(
        range, begin,
        [&](const DaySummaryRow& row) { sink(summaryRowCsv(row, locale)); });
  }
  // The same rows before they are written as CSV, for the printable week.
  template <typename Begin, typename Row>
  bool daySummaryRows(DayRange range, Begin&& begin, Row&& onRow) const {
    DaySummaryScratch* work = new (std::nothrow) DaySummaryScratch();
    if (work == nullptr) return false;
    begin();
    const AmendmentIndex& index = amendments();
    auto replay = [&](auto&& onShare) {
      forEachRecord([&](const String& line, const FoldedRecord& record) {
        if (record.kind != HistoryRecordKind::Activity) return true;
        if (jsonStringField(line, "kind") != "work") return true;
        const int64_t start = record.start;
        if (start <= 0) return true;  // No date to file it under.
        const uint32_t duration = record.duration;
        if (duration == 0) return true;
        const uint32_t sessionId = static_cast<uint32_t>(jsonIntField(line, "sessionId"));
        const uint32_t noteSession =
            sessionId && index.notes.find(sessionId) ? sessionId : 0u;
        const int64_t side = jsonIntField(line, "side");
        const String name = jsonStringField(line, "name");
        const String mode = jsonStringField(line, "mode");
        const String status = jsonStringField(line, "status");
        const bool pomodoroDone =
            countsAsPomodoro("work", mode.c_str()) && status == "completed";
        const bool extension = mode == "extension";
        const bool unconfirmed = line.indexOf("\"unconfirmed\":true") >= 0;
        bool first = true;
        forEachLocalDayShare(
            localStartOf(line, start), duration,
            [&](int32_t day, uint32_t seconds) {
              // The counts go to the day the timer started; only the minutes
              // are shared across midnight. A note goes wherever the minutes go.
              if (range.contains(day)) {
                onShare(DaySummaryShare{day, static_cast<uint8_t>(side),
                                        name.c_str(), seconds, first && pomodoroDone,
                                        first && extension, first && unconfirmed,
                                        noteSession});
              }
              first = false;
            });
        return true;
      });
    };
    buildDaySummary(*work, replay, onRow);
    delete work;
    return true;
  }
  String summaryRowCsv(const DaySummaryRow& row, const TimeLocale& locale) const;
  static String jsonStringField(const String& line, const char* field);
  static int64_t jsonIntField(const String& line, const char* field, int64_t fallback = 0);

 private:
  // forEachLineAt in the shape the CoreLogic walkers take.
  template <typename Visit>
  void walkLines(Visit&& visit) const {
    forEachLineAt([&](const String& line, uint16_t segment, uint32_t offset) {
      return visit(line, line.c_str(), static_cast<size_t>(line.length()), segment,
                   offset);
    });
  }
  // Built on first use and kept: a figure then costs one read of the store,
  // as it did before amendments existed. Rebuilt after an amendment is written
  // or an import lands; trimmed in place when a segment goes.
  const AmendmentIndex& amendments() const;
  AmendResult amend(HistoryAmendment amendment, const Place& place, const char* note);
  // The trimmed line at a place, read by seek. False if there is none.
  static bool lineAt(uint16_t index, uint32_t offset, String& out);
  // The line at a place, only if it is the one the place's checksum names.
  static bool lineMatching(const Place& place, String& line);
  static String escapeJson(const char* text);
  static String escapeHtml(const String& text);
  static String csvEscape(const String& text);
  static uint32_t crc32(const String& text);
  static bool validLine(const String& line);
  bool appendPayload(String payload);
  // Seals the active file and deletes the oldest segments until the partition
  // is back inside its budget. Called after an append, which is the only moment
  // the store grows.
  void rotateAndTrim();
  // Folds one sealed segment into the ledger before rotateAndTrim() deletes it.
  void carrySegment(uint16_t index, MarkLedger& ledger) const;
  bool saveMarkLedger(const MarkLedger& ledger);

  // Reads one file, handing every valid line to fn. Returns false if fn asked
  // to stop, so forEachLine can stop walking the segments too.
  // The number the active file will be sealed under, which is where its lines
  // sit as far as the export mark is concerned.
  static uint16_t activeIndex(const SegmentList& list) {
    return list.count ? static_cast<uint16_t>(list.index[list.count - 1] + 1u) : 1u;
  }

  template <typename Fn>
  static bool readLinesAt(const String& path, uint16_t index, Fn&& fn) {
    File file = LittleFS.open(path, FILE_READ);
    if (!file) return true;
    while (file.available()) {
      const uint32_t offset = static_cast<uint32_t>(file.position());
      String line = file.readStringUntil('\n');
      line.trim();
      if (!validLine(line)) continue;
      if (!fn(line, index, offset)) {
        file.close();
        return false;
      }
    }
    file.close();
    return true;
  }

  template <typename Fn>
  static bool readLines(const String& path, Fn&& fn) {
    File file = LittleFS.open(path, FILE_READ);
    if (!file) return true;  // A missing segment is not a reason to stop.
    while (file.available()) {
      String line = file.readStringUntil('\n');
      line.trim();
      if (!validLine(line)) continue;
      if (!fn(line)) {
        file.close();
        return false;
      }
    }
    file.close();
    return true;
  }

  uint32_t droppedRecords_ = 0;
  mutable AmendmentIndex amendments_;
  mutable bool amendmentsReady_ = false;

  // Import state. Held across HTTP upload chunks: the browser hands the file
  // over in pieces and each piece may end mid-record, so the segment being
  // filled has to stay open between them.
  bool importing_ = false;
  ImportPlacement importPlace_;
  ImportCounts importCounts_;
  File importFile_;
};
