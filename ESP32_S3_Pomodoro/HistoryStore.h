#pragma once

#include <LittleFS.h>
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
    // False until the clock has been set. Without a date there is no "today" to
    // count towards, and a figure guessed from an unsynced clock would be worse
    // than no figure at all.
    bool valid = false;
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
  bool markExported();
  time_t exportedThrough() const;
  time_t newestStart() const;
  uint32_t recordsAfter(time_t since) const;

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
  // dayStart is local midnight, supplied by the caller so the "Today" tile
  // and the daily-target bars on the same page share one day boundary.
  String dashboardHtml(time_t now, time_t dayStart) const;
  // The same session cards, each opening onto the individual timers that made
  // it up. Sessions are the unit an owner recognises - "this morning" - and the
  // timers inside one are the detail they go looking for afterwards, so the
  // detail is carried behind a disclosure rather than spent on the page by
  // default. since bounds the list to a day; 0 takes the whole file.
  String sessionsHtml(time_t since, uint16_t limit, bool openFirst) const;

  // Tracked work bucketed by calendar week or month, for the history charts.
  //
  // Buckets are fixed windows computed from the clock rather than from what the
  // file happens to contain, so a week with no work is a gap in the chart
  // rather than a week that silently disappears and slides the others along.
  struct FocusBuckets {
    static const uint8_t MAX_BUCKETS = 8;
    uint8_t count = 0;  // Filled oldest-first; index count-1 is the current one.
    // Seconds of tracked WORK per side, and recovery kept separately: a break
    // is not focus and may never be added to a side's total (see the same rule
    // in focusSummary).
    uint32_t sideSeconds[MAX_BUCKETS][4] = {};
    uint32_t breakSeconds[MAX_BUCKETS] = {};
    // The whole window summed, which is what the donut divides. Kept here
    // rather than re-derived by the caller so both charts on the page are
    // guaranteed to describe the same scan of the same file.
    uint32_t windowSideSeconds[4] = {};
    uint32_t windowBreakSeconds = 0;
    char labels[MAX_BUCKETS][8] = {};
    // False until the clock has been set. Without a date there are no calendar
    // weeks to bucket into, and a chart drawn from an unsynced clock would
    // attribute real work to the wrong week.
    bool valid = false;
  };
  FocusBuckets focusBuckets(time_t now, bool monthly) const;
  // All four sides in one pass, out[0] being side 1. This was once asked per
  // side, which meant four scans of the whole store to draw one row of target
  // rings - and since the store became a sequence of segments, four times the
  // file opens as well.
  void secondsForSidesSince(time_t since, uint32_t out[4]) const;
  FocusSummary focusSummary(time_t now) const;
  static String csvHeader();
  static String jsonLineToCsv(const String& line);
  static String jsonStringField(const String& line, const char* field);
  static int64_t jsonIntField(const String& line, const char* field, int64_t fallback = 0);

 private:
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

  // Reads one file, handing every valid line to fn. Returns false if fn asked
  // to stop, so forEachLine can stop walking the segments too.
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

  // Import state. Held across HTTP upload chunks: the browser hands the file
  // over in pieces and each piece may end mid-record, so the segment being
  // filled has to stay open between them.
  bool importing_ = false;
  uint16_t importIndex_ = 0;
  uint32_t importSegmentBytes_ = 0;
  File importFile_;
  ImportResult importResult_;
};
