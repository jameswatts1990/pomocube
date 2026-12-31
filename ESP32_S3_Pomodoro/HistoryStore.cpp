#include "HistoryStore.h"
#include "DiagnosticLog.h"

#include <Preferences.h>

namespace {
constexpr const char* HISTORY_PATH = "/history.jsonl";
constexpr const char* TEMP_PATH = "/history.tmp";
// How far the last export reached, as a unix timestamp in decimal. Deliberately
// not named like a segment - segments() matches h#####.jsonl and nothing else,
// so this can never be walked as history or trimmed as a segment.
constexpr const char* EXPORT_MARK_PATH = "/exported";
// The marks ledger, written whole to the temporary name and renamed over, so a
// power cut leaves the old ledger or the new one and never half of either.
constexpr const char* MARK_LEDGER_PATH = "/marks";
constexpr const char* MARK_LEDGER_TEMP_PATH = "/marks.tmp";
// Written by begin() into a store that holds only version 5 records. A store
// without it was written by firmware before 1.6, and may hold older lines: by
// the owner's choice at the clean cut (docs/ROADMAP_V2.md, Decisions) it is
// formatted rather than read. Empty; only its presence is read. A factory
// reset formats it away, so the boot after one formats an empty store again,
// which costs a moment and nothing else.
constexpr const char* STORE_MARK_PATH = "/v5";

// How large the active file grows before it is sealed and a fresh one started.
// This is the granularity of forgetting: a store at its limit drops one whole
// segment, so a segment of just under 47 KB against the 2 MB partition loses
// roughly three per cent of the history at a time. Larger segments forget in
// bigger and more noticeable steps; smaller ones multiply the files every read
// path has to open. The exact figure is set by LittleFS's block layout, not
// chosen: see HISTORY_SEGMENT_BYTES in CoreLogic.h.
constexpr uint32_t SEGMENT_BYTES = HISTORY_SEGMENT_BYTES;

// The share of the partition the store is kept below. What sits above it is not
// spare: the active file may grow by another SEGMENT_BYTES before the next
// rotation gets a chance to trim, and LittleFS needs free blocks of its own
// before it can write anything at all.
constexpr uint8_t TRIM_TARGET_PERCENT = 85;

// The highest segment number the store can hold - and it is the INDEX TYPE that
// decides it, not the five-digit name. The index is a uint16_t everywhere it
// travels: SegmentList::index[], segmentPath()'s parameter, and the import's
// ImportPlacement::index.
// So 65535 is the real ceiling and 99999 is a promise those three cannot keep.
//
// 99999 sat here for a while and, not fitting a uint16_t, silently became 34463.
// That was harmless only by luck - it landed below the true limit. Widening the
// type to reach the name's 99999 is not the fix it looks like; it re-opens all
// three:
//   * rotateAndTrim() casts back down for segmentPath(), so segment 70000 would
//     be sealed as /h04464.jsonl - renamed straight over a segment already
//     holding history.
//   * segments() narrows the parsed index into list.index[], so the same file
//     would be mis-sorted and then trimmed by the wrong name.
//   * importObject() compares a uint16_t against the limit, so the guard could
//     never fire: the import index would wrap 65535 to 0 and the import would
//     begin overwriting the segments it had just written.
//
// Written wide and narrowed under an assertion, so a value that does not fit is
// a compile error rather than another silent wrap.
constexpr uint32_t SEGMENT_INDEX_LIMIT = 65535;
static_assert(SEGMENT_INDEX_LIMIT <= UINT16_MAX,
              "the segment index is a uint16_t in SegmentList, segmentPath() "
              "and ImportPlacement::index; a limit above 65535 cannot be represented and "
              "would wrap onto an existing segment's name");
// A segment is about 215 records, so this is still some centuries of daily use -
// and reaching it means having written 65535 * 48 KB, past the flash's own life.
// Rotation stopping here is a safe end rather than a wrap, because the active
// file simply keeps growing and trimming still works on everything below it.
constexpr uint16_t SEGMENT_INDEX_MAX = static_cast<uint16_t>(SEGMENT_INDEX_LIMIT);

uint32_t fileSize(const String& path) {
  File file = LittleFS.open(path, FILE_READ);
  if (!file) return 0;
  const uint32_t size = file.size();
  file.close();
  return size;
}

String int64Text(int64_t value) {
  char buffer[24];
  snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value));
  return String(buffer);
}

String durationLabel(uint64_t seconds) {
  if (seconds < 60) return seconds == 0 ? "0 min" : "<1 min";
  const uint64_t minutes = seconds / 60;
  if (minutes < 60) return String(static_cast<unsigned long>(minutes)) + " min";
  const uint64_t hours = minutes / 60;
  const uint64_t remainder = minutes % 60;
  String text = String(static_cast<unsigned long>(hours)) + " h";
  if (remainder) text += " " + String(static_cast<unsigned long>(remainder)) + " min";
  return text;
}

// One figure the dashboard script keeps current: shown is what the page
// opens on, base the closed records alone. "today" marks a figure bounded to
// the day, whose live part the script stops adding at midnight. Minutes are
// floored and hours given to one place, the same as the script formats them.
String liveFigure(const char* what, bool today, const char* unit, uint64_t base,
                  uint64_t shown) {
  const String figure = unit[0] == 'h' ? String(shown / 3600.0f, 1)
                                        : String(static_cast<unsigned long>(shown / 60));
  // Nothing open counts towards it: a plain figure the script leaves alone.
  if (what[0] == '\0') return figure;
  String html = "<span data-live='";
  html += what;
  html += "' data-unit='";
  html += unit;
  html += "' data-base='";
  html += String(static_cast<unsigned long>(base));
  html += today ? "' data-day='1'>" : "'>";
  html += figure;
  html += "</span>";
  return html;
}

String sessionCountNote(uint32_t ended, uint32_t open) {
  String note = String(ended + open);
  note += ended + open == 1 ? " session" : " sessions";
  note += open ? ", this one included, with pauses" : ", including pauses";
  return note;
}

// "Tue 3 Mar, 13:05", in the owner's date order and clock format.
String localTimeLabel(time_t timestamp, const TimeLocale& locale) {
  if (timestamp <= 0) return "Time not synced";
  struct tm local{};
  localtime_r(&timestamp, &local);
  char date[20];
  formatDate(local.tm_year + 1900, static_cast<uint8_t>(local.tm_mon + 1),
             static_cast<uint8_t>(local.tm_mday),
             static_cast<uint8_t>(local.tm_wday), locale.dateOrder,
             DateStyle::Weekday, date, sizeof(date));
  char clock[12];
  formatClock(static_cast<uint8_t>(local.tm_hour),
              static_cast<uint8_t>(local.tm_min), locale.clockFormat, clock,
              sizeof(clock));
  String label = date;
  label += ", ";
  label += clock;
  return label;
}
}

String HistoryStore::activePath() { return String(HISTORY_PATH); }

String HistoryStore::segmentPath(uint16_t index) {
  char name[20];
  snprintf(name, sizeof(name), "/h%05u.jsonl", static_cast<unsigned>(index));
  return String(name);
}

// Derived from the directory, never cached. Another surface may have deleted
// the history between two reads, and a stale list would open a segment that is
// no longer there and report the miss as a fault.
HistoryStore::SegmentList HistoryStore::segments() {
  SegmentList list;
  File root = LittleFS.open("/");
  if (!root) return list;
  for (File entry = root.openNextFile(); entry; entry = root.openNextFile()) {
    if (entry.isDirectory()) continue;
    // name() is the basename on this core and path() the full one, but neither
    // is guaranteed across versions - so take whichever this build gives and
    // strip the directory itself.
    String name = entry.name();
    const int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (name.length() != 12 || name[0] != 'h' || !name.endsWith(".jsonl")) continue;
    uint32_t index = 0;
    bool digits = true;
    for (uint8_t i = 1; i <= 5; ++i) {
      if (!isDigit(name[i])) { digits = false; break; }
      index = index * 10 + static_cast<uint32_t>(name[i] - '0');
    }
    if (!digits || index == 0 || index > SEGMENT_INDEX_MAX) continue;
    if (list.count >= SegmentList::MAX) continue;
    // Insertion sort: the listing order is whatever the filesystem gives, and
    // every read path depends on segments arriving oldest first.
    uint8_t at = list.count;
    while (at > 0 && list.index[at - 1] > index) {
      list.index[at] = list.index[at - 1];
      --at;
    }
    list.index[at] = static_cast<uint16_t>(index);
    ++list.count;
  }
  root.close();
  return list;
}

bool HistoryStore::begin() {
  if (!LittleFS.begin(true)) {
    Log.println("[history] LittleFS mount failed");
    return false;
  }
  if (!LittleFS.exists(STORE_MARK_PATH)) {
    // The open timer and the marks already seen belong to the history being
    // wiped, so they go with it: a checkpoint from older firmware would
    // otherwise write that firmware's session into the new store.
    const bool formatted = LittleFS.format();
    Log.printf("[history] store from before 1.6 %s\n",
               formatted ? "formatted" : "did not format");
    if (!formatted) return false;
    clearCheckpoint();
    saveMarksSeen(MarksSeen{});
    File mark = LittleFS.open(STORE_MARK_PATH, FILE_WRITE);
    if (!mark) return false;
    mark.close();
  }
  // Recover a completed repair file if power failed between replacing files.
  if (!LittleFS.exists(MARK_LEDGER_PATH) && LittleFS.exists(MARK_LEDGER_TEMP_PATH)) {
    LittleFS.rename(MARK_LEDGER_TEMP_PATH, MARK_LEDGER_PATH);
  }
  if (!LittleFS.exists(HISTORY_PATH) && LittleFS.exists(TEMP_PATH)) {
    LittleFS.rename(TEMP_PATH, HISTORY_PATH);
  }
  if (!LittleFS.exists(HISTORY_PATH)) {
    File file = LittleFS.open(HISTORY_PATH, FILE_WRITE);
    if (!file) return false;
    file.close();
  }
  repair();
  return true;
}

String HistoryStore::escapeJson(const char* text) {
  String output;
  if (!text) return output;
  while (*text) {
    const char c = *text++;
    if (c == '"' || c == '\\') {
      output += '\\';
      output += c;
    } else if (c == '\n') {
      output += "\\n";
    } else if (static_cast<uint8_t>(c) >= 0x20) {
      output += c;
    }
  }
  return output;
}

// One implementation, in CoreLogic.h, so the host tests seal lines the cube
// accepts and check them the way the cube does.
uint32_t HistoryStore::crc32(const String& text) {
  return historyCrc32(text.c_str(), text.length());
}

// The zone goes on the line beside the start it describes. Written as a field
// of its own rather than folded into the timestamps, so every reader of the
// epoch columns is unchanged and a line without it still means "the zone
// installed now".
//
// The end's zone ("tzEnd") follows the start's only when they
// differ, which is a timer across a clock change. It is worked out from the
// zone installed now, and only trusted when that zone agrees with the start's
// offset: a recovered timer carries a zone of its own, and if the owner has
// changed zone since, nothing here knows that zone's clock changes.
namespace {
bool appendOffset(String& payload, time_t start, bool known, int16_t given,
                  bool omit, int16_t& written) {
  if (omit || start <= 0) return false;
  int16_t minutes = given;
  if (!known && !HistoryStore::localOffsetMinutes(start, minutes)) return false;
  payload += ",\"tz\":";
  payload += String(static_cast<int>(minutes));
  written = minutes;
  return true;
}

void appendEndOffset(String& payload, bool startZoned, time_t start,
                     int16_t startMinutes, time_t end) {
  if (!startZoned || end <= 0) return;
  int16_t atStart = 0, atEnd = 0;
  if (!HistoryStore::localOffsetMinutes(start, atStart) ||
      !HistoryStore::localOffsetMinutes(end, atEnd)) {
    return;
  }
  const int32_t minutes = endOffsetMinutes(startMinutes, atStart, atEnd);
  if (minutes == startMinutes) return;
  payload += ",\"tzEnd\":";
  payload += String(static_cast<int>(minutes));
}
}  // namespace

bool HistoryStore::append(const SessionRecord& record) {
  String payload;
  payload.reserve(300);
  payload = "{\"v\":";
  payload += String(HISTORY_RECORD_VERSION);
  payload += ",\"record\":\"activity\",\"sessionId\":";
  payload += String(record.focusSessionId);
  payload += ",\"activityId\":";
  payload += String(record.id);
  payload += ",\"name\":\"";
  payload += escapeJson(record.activityName);
  payload += "\",\"side\":";
  payload += String(record.side);
  payload += ",\"start\":";
  payload += int64Text(record.startTimestamp);
  int16_t startMinutes = 0;
  const bool zoned = appendOffset(payload, record.startTimestamp, record.offsetKnown,
                                  record.utcOffsetMinutes, record.offsetOmit,
                                  startMinutes);
  payload += ",\"end\":";
  payload += int64Text(record.endTimestamp);
  appendEndOffset(payload, zoned, record.startTimestamp, startMinutes,
                  record.endTimestamp);
  payload += ",\"duration\":";
  payload += String(record.durationSeconds);
  payload += ",\"kind\":\"";
  payload += record.kind == SessionKind::Work ? "work" : "break";
  payload += "\",\"mode\":\"";
  payload += timerModeName(record.pomodoro, record.extension);
  payload += "\",\"status\":\"";
  payload += timerOutcomeName(record.outcome);
  payload += '"';
  // Only ever written true. Absent is the common case and costs no bytes.
  if (record.unconfirmed) payload += ",\"unconfirmed\":true";
  payload += '}';
  return appendPayload(payload);
}

bool HistoryStore::appendFocusSession(const FocusSessionRecord& record) {
  String payload;
  payload.reserve(190);
  payload = "{\"v\":";
  payload += String(HISTORY_RECORD_VERSION);
  payload += ",\"record\":\"session\",\"sessionId\":";
  payload += String(record.id);
  payload += ",\"start\":";
  payload += int64Text(record.startTimestamp);
  int16_t startMinutes = 0;
  const bool zoned = appendOffset(payload, record.startTimestamp, false, 0,
                                  record.offsetOmit, startMinutes);
  payload += ",\"end\":";
  payload += int64Text(record.endTimestamp);
  appendEndOffset(payload, zoned, record.startTimestamp, startMinutes,
                  record.endTimestamp);
  payload += ",\"duration\":" + String(record.durationSeconds);
  payload += ",\"status\":\"";
  payload += record.automatic ? "auto-ended" : "ended";
  payload += "\"}";
  return appendPayload(payload);
}

bool HistoryStore::appendPayload(String payload) {
  const uint32_t checksum = crc32(payload);
  payload.remove(payload.length() - 1);
  char hex[9];
  snprintf(hex, sizeof(hex), "%08lX", static_cast<unsigned long>(checksum));
  payload += ",\"crc\":\"";
  payload += hex;
  payload += "\"}";

  // A line torn by a power cut has no line ending. repair() drops it at boot,
  // but a repair that found no room to rewrite leaves it in place - and this
  // line would then be welded onto the end of it and fail its checksum with
  // it, losing a record that was written in full. Starting on a fresh line
  // costs two bytes on a file that is already damaged and nothing otherwise.
  bool freshLine = true;
  {
    File tail = LittleFS.open(HISTORY_PATH, FILE_READ);
    if (tail) {
      const size_t size = tail.size();
      if (size > 0 && tail.seek(size - 1)) freshLine = tail.read() == '\n';
      tail.close();
    }
  }

  File file = LittleFS.open(HISTORY_PATH, FILE_APPEND);
  if (!file) return false;
  if (!freshLine) file.print("\r\n");
  // && , not ||: fs::File never calls setWriteError(), so getWriteError() is
  // always 0 and an || made this whole expression true whenever the file
  // merely opened - which made the caller's failure warning unreachable.
  const bool ok = file.println(payload) == payload.length() + 2 &&
                  file.getWriteError() == 0;
  file.flush();
  file.close();
  // Counted, not just returned. The callers log a line to the serial monitor
  // and carry on, which was reasonable while the store could not fill; now that
  // it can, the owner has to be able to find out that a completed timer was
  // never written, and the dashboard reads this. With trimming in place a
  // refused write means eviction could not free enough either, so this counter
  // has become a fault report rather than the expected end of a full store.
  if (!ok) {
    ++droppedRecords_;
    return false;
  }
  // An append is the only moment the store grows, so it is the only moment
  // worth asking whether it has outgrown its budget.
  rotateAndTrim();
  return true;
}

void HistoryStore::rotateAndTrim() {
  if (fileSize(activePath()) < SEGMENT_BYTES) return;

  SegmentList list = segments();
  const uint32_t next = list.count ? list.index[list.count - 1] + 1u : 1u;
  if (next > SEGMENT_INDEX_MAX) return;
  if (!LittleFS.rename(activePath(), segmentPath(static_cast<uint16_t>(next)))) {
    Log.println("[history] could not seal the active segment");
    return;
  }
  File fresh = LittleFS.open(activePath(), FILE_WRITE);
  if (fresh) fresh.close();
  Log.printf("[history] sealed segment %lu\n", static_cast<unsigned long>(next));

  const size_t total = LittleFS.totalBytes();
  if (total == 0) return;
  list = segments();
  uint8_t at = 0;
  // Read once, and only if something is about to go.
  MarkLedger ledger;
  bool ledgerRead = false;
  // at + 1 < count: at least one sealed segment always survives. Partly so the
  // store still holds something beyond the file being written, and partly
  // because the numbering is the only record of how much has been forgotten -
  // trim the last segment away and the next rotation would start again at 1,
  // reporting a store that has dropped half a year as one that has dropped
  // nothing. See StorageUsage::trimmedSegments.
  while (at + 1 < list.count &&
         static_cast<uint64_t>(LittleFS.usedBytes()) * 100ULL /
                 static_cast<uint64_t>(total) > TRIM_TARGET_PERCENT) {
    const uint16_t oldest = list.index[at];
    // Carried before the delete, never after: a segment counted twice is
    // prevented by throughSegment, a segment deleted uncounted could not be.
    if (!ledgerRead) {
      ledger = markLedger();
      ledgerRead = true;
    }
    if (oldest > ledger.throughSegment) {
      carrySegment(oldest, ledger);
      ledger.throughSegment = oldest;
      if (!saveMarkLedger(ledger)) {
        Log.println("[history] could not carry the marks forward; keeping the segment");
        break;
      }
    }
    if (!LittleFS.remove(segmentPath(oldest))) break;
    Log.printf("[history] trimmed segment %u to make room\n",
                  static_cast<unsigned>(oldest));
    ++at;
  }
  // Amendments whose targets just went name nothing now. Their own lines stay
  // until their own segment goes. The index is read afresh, so its count of
  // orphans is right too; a trim is rare enough that one extra pass is nothing.
  if (at > 0) amendmentsReady_ = false;
}

bool HistoryStore::validLine(const String& line) {
  return historyLineValid(line.c_str(), line.length());
}

int64_t HistoryStore::jsonIntField(const String& line, const char* field,
                                   int64_t fallback) {
  const String key = String("\"") + field + "\":";
  int start = line.indexOf(key);
  if (start < 0) return fallback;
  start += key.length();
  int end = start;
  while (end < static_cast<int>(line.length()) &&
         (isDigit(line[end]) || line[end] == '-')) ++end;
  if (end == start) return fallback;
  return strtoll(line.substring(start, end).c_str(), nullptr, 10);
}

String HistoryStore::jsonStringField(const String& line, const char* field) {
  const String key = String("\"") + field + "\":\"";
  int position = line.indexOf(key);
  if (position < 0) return "";
  position += key.length();
  String output;
  bool escaped = false;
  for (; position < static_cast<int>(line.length()); ++position) {
    const char c = line[position];
    if (escaped) {
      output += c == 'n' ? '\n' : c;
      escaped = false;
    } else if (c == '\\') {
      escaped = true;
    } else if (c == '"') {
      break;
    } else {
      output += c;
    }
  }
  return output;
}

// The active file only. A line can only be torn by power failing part way
// through an append, and appends only ever reach the active file; a segment was
// complete at the moment it was sealed. That bounds this to SEGMENT_BYTES
// rather than to the whole store, which is what keeps boot quick however much
// history has accumulated - and even a bad line inside a sealed segment would
// only be skipped on read, never trusted.
void HistoryStore::repair() {
  // Read-only first, and on a healthy file that is the whole of it. Rewriting
  // unconditionally wears the flash at every boot, and - the part that matters
  // - it needs as much free space again to hold the copy, which a store sitting
  // at its trim target does not have.
  uint32_t bad = 0;
  {
    File input = LittleFS.open(HISTORY_PATH, FILE_READ);
    if (!input) return;
    while (input.available()) {
      String line = input.readStringUntil('\n');
      line.trim();
      if (line.length() == 0) continue;
      if (!validLine(line)) ++bad;
    }
    input.close();
  }
  if (bad == 0) return;
  Log.printf("[history] %lu damaged line(s), rewriting\n",
                static_cast<unsigned long>(bad));

  File input = LittleFS.open(HISTORY_PATH, FILE_READ);
  File output = LittleFS.open(TEMP_PATH, FILE_WRITE);
  if (!input || !output) {
    if (input) input.close();
    if (output) output.close();
    return;
  }

  // Every write is checked, and a short one abandons the rewrite. The copy is
  // the same size as the file it replaces, so a nearly full partition is
  // exactly where this runs out of room - and the old code went on to delete
  // the original and rename the truncated copy over it, discarding every record
  // that had not been copied yet. Failing here keeps the original intact and
  // leaves the damaged lines to be skipped on read, which they already are.
  //
  // Every good line keeps its offset (version 5). An amendment names its
  // target by place, so closing the gap a damaged line leaves would move every
  // line after it out from under the amendments that name them. The damage is
  // overwritten with blank filler of the same length instead - except at the
  // very end, a torn last append, which is dropped because nothing follows it.
  bool ok = true;
  RepairPadding padding;
  while (input.available() && ok) {
    const uint32_t from = static_cast<uint32_t>(input.position());
    String line = input.readStringUntil('\n');
    const uint32_t raw = static_cast<uint32_t>(input.position()) - from;
    const bool last = !input.available();
    line.trim();
    if (!validLine(line)) {
      padding.damaged(raw);
      continue;
    }
    const uint32_t pad = padding.beforeGoodLine();
    char chunk[32];
    for (uint32_t done = 0; done < pad && ok;) {
      const uint32_t n = pad - done < sizeof(chunk) ? pad - done : sizeof(chunk);
      for (uint32_t i = 0; i < n; ++i) chunk[i] = historyFillerChar(pad, done + i);
      ok = output.write(reinterpret_cast<const uint8_t*>(chunk), n) == n;
      done += n;
    }
    // Written back in exactly the bytes it held. A good line is not always
    // its text and \r\n: one torn after its \r took a second \r\n from the
    // next append's fresh-line guard. The surplus is held as filler before the
    // next good line, and a line that had only \n keeps only \n.
    const uint32_t text = static_cast<uint32_t>(line.length());
    if (ok) {
      if (raw == text + 1 && !last) {
        ok = output.print(line) == text && output.print("\n") == 1;
      } else {
        ok = output.println(line) == text + 2;
        if (raw > text + 2) padding.damaged(raw - (text + 2));
      }
    }
  }
  output.flush();
  ok = ok && output.getWriteError() == 0;
  input.close();
  output.close();
  if (!ok) {
    Log.println("[history] repair could not be written, original kept");
    LittleFS.remove(TEMP_PATH);
    return;
  }
  LittleFS.remove(HISTORY_PATH);
  LittleFS.rename(TEMP_PATH, HISTORY_PATH);
}

HistoryStore::StorageUsage HistoryStore::usage() const {
  StorageUsage out;
  const size_t total = LittleFS.totalBytes();
  if (total == 0) return out;  // Unreadable, not empty: valid stays false.
  out.totalBytes = static_cast<uint32_t>(total);
  out.usedBytes = static_cast<uint32_t>(LittleFS.usedBytes());
  const SegmentList list = segments();
  for (uint8_t i = 0; i < list.count; ++i) {
    out.historyBytes += fileSize(segmentPath(list.index[i]));
  }
  out.historyBytes += fileSize(activePath());
  // Segments are numbered upwards and never reused, and rotation always leaves
  // one sealed segment standing, so the oldest surviving number is one more
  // than the number that have been trimmed away. Nothing has to be counted or
  // persisted, and the figure cannot disagree with the files on disk.
  out.trimmedSegments = list.count ? list.index[0] - 1u : 0u;
  out.trimmed = out.trimmedSegments > 0;
  out.percent = storagePercentUsed(out.usedBytes, out.totalBytes);
  out.nearFull = storageNearFull(out.usedBytes, out.totalBytes);
  out.droppedRecords = droppedRecords_;
  out.dropping = droppedRecords_ > 0;
  out.valid = true;
  return out;
}

bool HistoryStore::localOffsetMinutes(time_t t, int16_t& out) {
  if (t <= 0) return false;
  struct tm local{};
  localtime_r(&t, &local);
  const int64_t civil =
      static_cast<int64_t>(civilDayNumber(local.tm_year + 1900, local.tm_mon + 1,
                                          local.tm_mday)) * 86400 +
      local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
  out = static_cast<int16_t>(utcOffsetMinutesFor(civil, static_cast<int64_t>(t)));
  return true;
}

int64_t HistoryStore::localStartOf(const String& line, int64_t start) {
  // Out of range for any real zone (the widest is +14:00), so it can stand for
  // "this line has no zone".
  constexpr int64_t NO_ZONE = 100000;
  const int64_t tz = jsonIntField(line, "tz", NO_ZONE);
  if (tz != NO_ZONE) return start + tz * 60;
  int16_t minutes = 0;
  localOffsetMinutes(static_cast<time_t>(start), minutes);
  return start + static_cast<int64_t>(minutes) * 60;
}

time_t HistoryStore::oldestStart() const {
  time_t oldest = 0;
  // A record can be written out of start order (a recovered timer), so the
  // first few datable records are compared rather than the very first taken.
  uint8_t seen = 0;
  forEachLine([&](const String& line) {
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    if (start <= 0) return true;
    if (oldest == 0 || start < oldest) oldest = start;
    return ++seen < 8;
  });
  return oldest;
}

time_t HistoryStore::newestStart() const {
  // Not simply the last record: the file is chronological by write order, but
  // an interrupted timer can be written after a longer one that started before
  // it, and an imported store is only as ordered as the export it came from.
  time_t newest = 0;
  forEachLine([&](const String& line) {
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    if (start > newest) newest = start;
    return true;
  });
  return newest;
}

uint32_t HistoryStore::recordsAfterMark(const ExportMark& mark) const {
  uint32_t count = 0;
  if (mark.positional) {
    forEachLineAt([&](const String&, uint16_t segment, uint32_t offset) {
      if (afterExportMark(mark, segment, offset)) ++count;
      return true;
    });
    return count;
  }
  // No mark: nothing has been exported, so every record is unexported.
  forEachLine([&](const String&) {
    ++count;
    return true;
  });
  return count;
}

// The end of the store as it stands: the active file's sealing number and its
// length. Called once the export has streamed the active file to its end, and
// on the same loop pass, so no append can land between the two.
bool HistoryStore::markExported(time_t takenAt) {
  ExportMark mark;
  mark.positional = true;
  mark.segment = activeIndex(segments());
  mark.offset = fileSize(activePath());
  mark.takenAt = takenAt > 0 ? static_cast<int64_t>(takenAt) : 0;
  char text[48];
  exportMarkText(mark, text, sizeof(text));
  File file = LittleFS.open(EXPORT_MARK_PATH, FILE_WRITE);
  if (!file) return false;
  const size_t length = strlen(text);
  const bool ok = file.print(text) == length;
  file.flush();
  file.close();
  return ok;
}

ExportMark HistoryStore::exportMark() const {
  ExportMark mark;
  File file = LittleFS.open(EXPORT_MARK_PATH, FILE_READ);
  if (!file) return mark;
  const String text = file.readStringUntil('\n');
  file.close();
  // Anything unparseable reads as "never exported" - the safe direction for a
  // figure the delete form is about to reassure someone with.
  parseExportMark(text.c_str(), mark);
  return mark;
}

bool HistoryStore::isEmpty() const {
  if (segments().count) return false;
  return fileSize(activePath()) == 0;
}

bool HistoryStore::importBegin() {
  if (importing_) return false;
  if (!isEmpty()) return false;
  importPlace_ = ImportPlacement{};
  importCounts_ = ImportCounts{};
  importFile_ = LittleFS.open(segmentPath(importPlace_.index), FILE_WRITE);
  if (!importFile_) return false;
  importing_ = true;
  return true;
}

namespace {
// The importer's file operations on LittleFS. The decisions - where each line
// goes, what is refused, which places are held - are importHistoryObject()'s in
// CoreLogic.h, shared with the host tests.
struct LittleFsImport {
  File& file;
  ImportPlacement& place;

  bool seal(uint16_t index) {
    file.flush();
    file.close();
    file = LittleFS.open(HistoryStore::segmentPath(index), FILE_WRITE);
    return static_cast<bool>(file);
  }
  bool pad(uint32_t bytes) {
    char chunk[32];
    for (uint32_t done = 0; done < bytes;) {
      const uint32_t n = bytes - done < sizeof(chunk) ? bytes - done : sizeof(chunk);
      for (uint32_t i = 0; i < n; ++i) chunk[i] = historyFillerChar(bytes, done + i);
      if (file.write(reinterpret_cast<const uint8_t*>(chunk), n) != n) return false;
      done += n;
    }
    return true;
  }
  // Measured against the same budget the trim keeps, and refused rather than
  // trimmed. Trimming here would delete the beginning of the very history the
  // owner is in the middle of restoring.
  bool room() {
    const size_t total = LittleFS.totalBytes();
    return total != 0 && static_cast<uint64_t>(LittleFS.usedBytes()) * 100ULL /
                                 static_cast<uint64_t>(total) <=
                             TRIM_TARGET_PERCENT;
  }
  bool write(const char* text, size_t length) {
    return file.write(reinterpret_cast<const uint8_t*>(text), length) == length &&
           file.print("\r\n") == 2;
  }
  // The segment being written is closed and reopened to read it: a second
  // handle is not promised to see what the first has not yet committed.
  // Amendments are a handful in a long file, so the cost is a handful of
  // reopenings.
  bool readAt(uint16_t index, uint32_t offset, char* out, size_t size, size_t& length) {
    const bool current = index == place.index;
    if (current) {
      file.flush();
      file.close();
    }
    String line;
    File input = LittleFS.open(HistoryStore::segmentPath(index), FILE_READ);
    bool found = false;
    if (input) {
      if (offset < input.size() && input.seek(offset)) {
        line = input.readStringUntil('\n');
        line.trim();
        found = line.length() + 1 <= size;
      }
      input.close();
    }
    if (current) {
      file = LittleFS.open(HistoryStore::segmentPath(index), FILE_APPEND);
      if (!file) return false;
    }
    if (!found) return false;
    memcpy(out, line.c_str(), line.length() + 1);
    length = line.length();
    return true;
  }
};
}  // namespace

void HistoryStore::importObject(const String& object) {
  if (!importing_) return;
  LittleFsImport ops{importFile_, importPlace_};
  // SegmentList::MAX is as far as a marker may jump: a source with a gap
  // wider than the list can hold is not one this firmware wrote.
  importHistoryObject(importPlace_, importCounts_, object.c_str(), object.length(),
                      SEGMENT_BYTES, SEGMENT_INDEX_MAX, SegmentList::MAX, ops);
}

HistoryStore::ImportResult HistoryStore::importFinish() {
  if (!importing_) return ImportResult{};
  if (importFile_) {
    importFile_.flush();
    importFile_.close();
  }
  // A segment that took nothing is removed rather than left as an empty file
  // the segment list would still report and every read path would still open.
  if (importPlace_.bytes == 0 && importPlace_.index >= 1) {
    LittleFS.remove(segmentPath(importPlace_.index));
  }
  // An import that accepted nothing may still have written filler, holding
  // the places of the lines it refused. The store was empty when it began, so
  // every segment goes: left behind, they would make the store read as not
  // empty and refuse the owner's next attempt with a good file.
  if (importCounts_.accepted == 0) {
    const SegmentList written = segments();
    for (uint8_t i = 0; i < written.count; ++i) {
      LittleFS.remove(segmentPath(written.index[i]));
    }
  }
  // The active file is what new work is appended to, and begin() guarantees it
  // exists. An import writes only segments, so it is recreated here rather than
  // left to the next append to notice.
  if (!LittleFS.exists(activePath())) {
    File active = LittleFS.open(activePath(), FILE_WRITE);
    if (active) active.close();
  }
  importing_ = false;
  // What was imported may carry amendments: read afresh on the next figure.
  amendmentsReady_ = false;
  ImportResult result;
  result.accepted = importCounts_.accepted;
  result.rejected = importCounts_.rejected;
  result.unmatched = importCounts_.unmatched;
  result.full = importCounts_.full;
  result.ok = result.accepted > 0;
  Log.printf("[history] imported %lu record(s), %lu refused, %lu amendment(s) "
                "without a target%s\n",
                static_cast<unsigned long>(result.accepted),
                static_cast<unsigned long>(result.rejected),
                static_cast<unsigned long>(result.unmatched),
                result.full ? ", store full" : "");
  if (importPlace_.lost) {
    Log.printf("[history] %lu place marker(s) in the file could not be followed\n",
                  static_cast<unsigned long>(importPlace_.lost));
  }
  return result;
}

bool HistoryStore::clear() {
  // An import in flight is abandoned first. Its open handle and half-filled
  // segment would otherwise outlive the files this is about to remove, and the
  // next chunk would write a record back into a store the owner just erased.
  if (importing_) {
    if (importFile_) importFile_.close();
    importing_ = false;
    importPlace_ = ImportPlacement{};
    importCounts_ = ImportCounts{};
  }
  // Every segment, not only the active file. Numbering restarts at 1 afterwards,
  // which also resets "has been trimmed" - correct, because the owner deleted
  // this history deliberately rather than losing it to a full store.
  const SegmentList list = segments();
  for (uint8_t i = 0; i < list.count; ++i) {
    LittleFS.remove(segmentPath(list.index[i]));
  }
  LittleFS.remove(TEMP_PATH);
  // The watermark describes history that no longer exists. Left behind, it
  // would tell the next delete that records recorded after this point had
  // already been exported.
  LittleFS.remove(EXPORT_MARK_PATH);
  // The marks ledger is part of the history it describes: a deleted history
  // starts its marks again, as it starts its streak and its totals.
  LittleFS.remove(MARK_LEDGER_PATH);
  LittleFS.remove(MARK_LEDGER_TEMP_PATH);
  LittleFS.remove(HISTORY_PATH);
  File file = LittleFS.open(HISTORY_PATH, FILE_WRITE);
  if (!file) return false;
  file.close();
  // The store has room again, so the warning about losing records goes with the
  // records. Deliberately after the open succeeds: a clear that did not happen
  // must not clear the reason the owner was told to act.
  droppedRecords_ = 0;
  // Nothing left to amend.
  amendments_.clear();
  amendmentsReady_ = true;
  return true;
}

bool HistoryStore::formatStorage() {
  if (importing_) {
    if (importFile_) importFile_.close();
    importing_ = false;
  }
  const bool ok = LittleFS.format();
  Log.printf("[reset] file system %s\n", ok ? "formatted" : "did not format");
  return ok;
}

// ---- Amendments ---------------------------------------------------------------

const AmendmentIndex& HistoryStore::amendments() const {
  if (!amendmentsReady_) {
    buildAmendmentIndex([&](auto&& visit) { walkLines(visit); }, amendments_);
    amendmentsReady_ = true;
    if (amendments_.incomplete()) {
      // Not a fault in the history, which is intact on flash, but every figure
      // is now partly as recorded rather than as amended - so it is said, and
      // the build is tried again after the next amendment or import.
      Log.println("[history] not enough memory to hold every amendment");
    }
  }
  return amendments_;
}

bool HistoryStore::lineAt(uint16_t index, uint32_t offset, String& out) {
  out = "";
  const SegmentList list = segments();
  const String path = index == activeIndex(list) ? activePath() : segmentPath(index);
  File file = LittleFS.open(path, FILE_READ);
  if (!file) return false;
  bool found = false;
  if (offset < file.size() && file.seek(offset)) {
    out = file.readStringUntil('\n');
    out.trim();
    found = out.length() > 0;
  }
  file.close();
  return found;
}

HistoryStore::AmendResult HistoryStore::amend(HistoryAmendment amendment,
                                              const Place& place, const char* note) {
  if (importing_ || place.segment == 0) return AmendResult::NotFound;
  String target;
  if (!lineAt(place.segment, place.offset, target) || !validLine(target)) {
    return AmendResult::NotFound;
  }
  uint32_t crc = 0;
  if (!historyLineCrc(target.c_str(), target.length(), crc) || crc != place.crc) {
    return AmendResult::NotFound;
  }
  amendment.offset = place.offset;
  amendment.target = place.crc;
  // On the heap: a note's line can approach a kilobyte, and this runs inside a
  // web handler on the loop task's stack.
  const size_t size = HISTORY_AMENDMENT_PAYLOAD_MAX;
  char* payload = new (std::nothrow) char[size];
  if (payload == nullptr) return AmendResult::Failed;
  const size_t length = prepareHistoryAmendment(
      amendment, note, target.c_str(), target.length(), activeIndex(segments()),
      place.segment, payload, size);
  if (length == 0) {
    delete[] payload;
    return AmendResult::Refused;
  }
  String line;
  const bool reserved = line.reserve(length + 20);
  if (reserved) line = payload;
  delete[] payload;
  if (!reserved || line.length() != length) return AmendResult::Failed;
  const bool ok = appendPayload(line);
  // Read afresh on the next figure: one pass over the store, and amendments
  // are written by hand, a few at a time.
  amendmentsReady_ = false;
  return ok ? AmendResult::Done : AmendResult::Failed;
}

HistoryStore::AmendResult HistoryStore::exclude(const Place& timer) {
  HistoryAmendment a;
  a.kind = HistoryRecordKind::Exclude;
  return amend(a, timer, nullptr);
}

HistoryStore::AmendResult HistoryStore::restore(const Place& timer) {
  HistoryAmendment a;
  a.kind = HistoryRecordKind::Restore;
  return amend(a, timer, nullptr);
}

HistoryStore::AmendResult HistoryStore::trim(const Place& timer, time_t until, time_t from) {
  HistoryAmendment a;
  a.kind = HistoryRecordKind::Trim;
  a.until = static_cast<int64_t>(until);
  a.from = static_cast<int64_t>(from);
  return amend(a, timer, nullptr);
}

HistoryStore::AmendResult HistoryStore::note(const Place& session, const char* text) {
  String target;
  if (!lineAt(session.segment, session.offset, target)) return AmendResult::NotFound;
  HistoryAmendment a;
  a.kind = HistoryRecordKind::Note;
  a.sessionId = static_cast<uint32_t>(jsonIntField(target, "sessionId"));
  return amend(a, session, text ? text : "");
}

HistoryStore::AmendResult HistoryStore::trimTo(const Place& timer, uint8_t fromHour,
                                               uint8_t fromMinute, uint8_t untilHour,
                                               uint8_t untilMinute, int64_t& localFrom,
                                               int64_t& localUntil) {
  // The checksum first: a stale page names a place that now holds some other
  // line, and that is "not found", not "a time outside the timer".
  String target;
  if (!lineMatching(timer, target)) return AmendResult::NotFound;
  const int64_t start = jsonIntField(target, "start");
  const int64_t end = jsonIntField(target, "end");
  int64_t newFrom = 0, newUntil = 0;
  const TrimClock read =
      trimRangeFromClock(start, end, localStartOf(target, start), fromHour, fromMinute,
                         untilHour, untilMinute, newFrom, newUntil);
  if (read == TrimClock::Unchanged) return AmendResult::Unchanged;
  if (read != TrimClock::Changed) return AmendResult::Refused;
  // The start is written only when it moved, so a trim of the end alone
  // carries no "from".
  const AmendResult result =
      trim(timer, static_cast<time_t>(newUntil),
           newFrom == start ? 0 : static_cast<time_t>(newFrom));
  if (result == AmendResult::Done) {
    const int64_t zone = localStartOf(target, start) - start;
    localFrom = newFrom + zone;
    localUntil = newUntil + zone;
  }
  return result;
}

bool HistoryStore::lineMatching(const Place& place, String& line) {
  if (place.segment == 0 || !lineAt(place.segment, place.offset, line) || !validLine(line)) {
    return false;
  }
  uint32_t crc = 0;
  return historyLineCrc(line.c_str(), line.length(), crc) && crc == place.crc;
}

uint32_t HistoryStore::sessionIdAt(const Place& place) const {
  String line;
  if (!lineMatching(place, line)) return 0;
  return static_cast<uint32_t>(jsonIntField(line, "sessionId"));
}

String HistoryStore::noteFor(uint32_t sessionId) const {
  if (sessionId == 0) return String();
  const SessionNoteRef* ref = amendments().notes.find(sessionId);
  if (ref == nullptr) return String();
  String line;
  if (!lineAt(ref->segment, ref->offset, line) || !validLine(line)) return String();
  char text[HISTORY_NOTE_MAX_BYTES + 1];
  historyNoteText(line.c_str(), text, sizeof(text));
  return String(text);
}

String HistoryStore::escapeHtml(const String& text) {
  String output;
  output.reserve(text.length() + 8);
  for (size_t i = 0; i < text.length(); ++i) {
    switch (text[i]) {
      case '&': output += "&amp;"; break;
      case '<': output += "&lt;"; break;
      case '>': output += "&gt;"; break;
      case '"': output += "&quot;"; break;
      case '\'': output += "&#39;"; break;
      default: output += text[i];
    }
  }
  return output;
}

// The session list, with each session opening onto the timers inside it.
//
// One pass, and the file's own ordering is what makes it cheap: a session's
// activity records are all written before the session record that closes them,
// so the rows are accumulated as they stream past and are spent the moment
// their parent arrives. Nothing is held but the session being assembled.
String HistoryStore::sessionsHtml(time_t since, uint16_t limit, bool openFirst,
                                  const TimeLocale& locale, bool editable,
                                  uint32_t openSession,
                                  const SessionDays* days, time_t until) const {
  // A store that will not open is not an empty store. Reporting the fault as
  // "your first session will appear here" told an owner whose history was
  // unreadable that they had simply never recorded anything. The active file is
  // the one that must always exist - begin() creates it - so its absence is the
  // test, rather than a segment count, which is legitimately zero on a cube
  // that has not filled its first segment yet.
  {
    File probe = LittleFS.open(activePath(), FILE_READ);
    const bool readable = static_cast<bool>(probe);
    if (probe) probe.close();
    if (!readable) {
      return "<div class='empty' role='alert'>The cube could not open its history "
             "file. Nothing has been lost yet — restart the cube from its menu, and "
             "export your data once this page reads normally again.</div>";
    }
  }
  if (limit == 0) limit = 1;
  if (limit > 20) limit = 20;
  String cards[20];
  uint16_t count = 0;

  // The timers of the session currently being assembled, already rendered.
  // Held as markup rather than as a list of structs because the rows leave in
  // the order they arrived and are never revisited: keeping twenty parsed
  // records per session so they could be formatted later would cost more RAM
  // than the string they are about to become.
  String rows;
  uint16_t rowCount = 0;
  uint32_t currentSessionId = 0;
  uint64_t workSeconds = 0, breakSeconds = 0;
  uint64_t activitySeconds[4] = {0, 0, 0, 0};
  String activityNames[4];
  uint32_t completed = 0, interrupted = 0, openTimers = 0, breakCount = 0;
  uint32_t extensions = 0, unconfirmedCount = 0, excludedCount = 0;
  SessionStrip strip;
  // Where the last listed timer ended, for the pause before the next.
  int64_t lastTimerEnd = 0;

  // The local day each card belongs to, so the list can be grouped, and each
  // day's work by side for its ring. The sums take every record of a day, not
  // only those inside the sessions shown: a day's ring says what the day was,
  // and the twentieth session back may be one of several that morning. The
  // file runs oldest to newest, so a small table that gives up its oldest day
  // first keeps every day the list can reach - twenty cards span twenty days
  // at most, and the spare slots cover a timer shared across a midnight
  // onto a day with no session of its own.
  constexpr int32_t NO_DAY = INT32_MIN;
  int32_t cardDay[20];
  uint32_t cardSession[20];
  // Besides the work by side, what the day's overview counts: the same tally
  // the session's shape line makes, over every session and timer of the day.
  // A timer counts to the day it started; a session's pauses to the day it
  // started.
  struct DaySums {
    int32_t day = INT32_MIN;
    uint32_t seconds[4] = {0, 0, 0, 0};
    uint32_t pausedSeconds = 0;
    uint16_t sessions = 0, pomodoros = 0, openTimers = 0, breaks = 0;
  };
  constexpr uint8_t DAY_SLOTS = 24;
  DaySums daySums[DAY_SLOTS];
  uint8_t nextDaySlot = 0;
  auto daySlot = [&](int32_t day, bool create) -> DaySums* {
    for (uint8_t i = 0; i < DAY_SLOTS; ++i) {
      if (daySums[i].day == day) return &daySums[i];
    }
    if (!create) return nullptr;
    DaySums* slot = &daySums[nextDaySlot];
    nextDaySlot = static_cast<uint8_t>((nextDaySlot + 1) % DAY_SLOTS);
    *slot = DaySums{};
    slot->day = day;
    return slot;
  };

  // A session is capped rather than truncated silently. Twenty rows is already
  // more than a day reads at a glance, and the whole list has to fit in one
  // String on a device with a few hundred kilobytes of heap - so the cap is
  // stated on the card, and the full record stays one export away.
  const uint16_t MAX_ROWS = 20;

  auto resetSession = [&](uint32_t sessionId) {
    currentSessionId = sessionId;
    workSeconds = breakSeconds = 0;
    completed = interrupted = openTimers = breakCount = 0;
    extensions = unconfirmedCount = excludedCount = 0;
    rows = "";
    rowCount = 0;
    lastTimerEnd = 0;
    strip = SessionStrip{};
    for (uint8_t i = 0; i < 4; ++i) {
      activitySeconds[i] = 0;
      activityNames[i] = "";
    }
  };

  // The wall clock a record was written under, as "HH:MM" for a time input,
  // whose value is 24-hour whatever the page displays.
  auto clockValue = [](int64_t localSeconds) {
    const int64_t ofDay = ((localSeconds % 86400) + 86400) % 86400;
    char text[8];
    snprintf(text, sizeof(text), "%02u:%02u", static_cast<unsigned>(ofDay / 3600),
             static_cast<unsigned>((ofDay % 3600) / 60));
    return String(text);
  };

  // "15:57 – 16:43" on the wall clock the session was written under, in the
  // owner's clock format.
  auto sessionSpanLabel = [&](const String& line, int64_t start, uint64_t length) {
    if (start <= 0) return String("Time not synced");
    const int64_t localStart = localStartOf(line, start);
    String label;
    for (uint8_t end = 0; end < 2; ++end) {
      const int64_t at = localStart + (end ? static_cast<int64_t>(length) : 0);
      const int64_t ofDay = ((at % 86400) + 86400) % 86400;
      char clock[12];
      formatClock(static_cast<uint8_t>(ofDay / 3600),
                  static_cast<uint8_t>((ofDay % 3600) / 60), locale.clockFormat,
                  clock, sizeof(clock));
      if (end) label += " &ndash; ";
      label += clock;
    }
    return label;
  };
  // A time of day in the owner's clock format, from seconds on a local clock.
  auto clockAt = [&](int64_t localSeconds) {
    const int64_t ofDay = ((localSeconds % 86400) + 86400) % 86400;
    char clock[12];
    formatClock(static_cast<uint8_t>(ofDay / 3600), static_cast<uint8_t>((ofDay % 3600) / 60),
                locale.clockFormat, clock, sizeof(clock));
    return String(clock);
  };
  // Thousandths as a percentage to one place, "19.5", for the strip.
  auto appendPermille = [](String& out, uint16_t permille) {
    out += String(permille / 10);
    if (permille % 10) {
      out += '.';
      out += static_cast<char>('0' + permille % 10);
    }
  };
  const char* heading = days != nullptr ? "h4" : "h3";

  // Amended: an edited timer shows what was kept, and the amendment lines
  // never reach here. A removed (excluded) timer is in no minute of its card,
  // but on the page that can restore it, it stays as a struck-through row with
  // Undo beside it, so a mis-tap costs nothing (B11). Anywhere else it is
  // simply not there.
  const AmendmentIndex& index = amendments();
  walkLines([&](const String& line, const char* text, size_t length, uint16_t segment,
                uint32_t offset) -> bool {
    FoldedRecord record;
    bool excluded = false;
    if (!foldHistoryLine(text, length, segment, offset, index, record)) {
      if (!editable || historyRecordKind(text) != HistoryRecordKind::Activity) return true;
      excluded = true;
      record = FoldedRecord{};
      record.segment = segment;
      record.offset = offset;
      record.start = jsonFieldInt(text, "start");
      record.end = jsonFieldInt(text, "end");
      record.duration = recordSeconds(jsonFieldInt(text, "duration"));
    }
    const bool isSession = record.kind == HistoryRecordKind::Session;
    const uint32_t sessionId = static_cast<uint32_t>(jsonIntField(line, "sessionId"));
    const uint64_t duration = record.duration;
    const time_t start = static_cast<time_t>(record.start);
    uint32_t crc = 0;
    char place[32] = "";
    if (editable && historyLineCrc(text, length, crc)) {
      historyPlaceToken(segment, offset, crc, place, sizeof(place));
    }

    // Every timer on a side counts to its day - shared across midnight the way the glass and the dashboard
    // share it (D11), from the zone it was written in.
    if (days != nullptr && !isSession && !excluded && start > 0 && duration > 0) {
      const int64_t daySide = jsonIntField(line, "side");
      if (daySide >= 1 && daySide <= 4) {
        forEachLocalDayShare(localStartOf(line, record.start),
                             static_cast<uint32_t>(duration),
                             [&](int32_t day, uint32_t seconds) {
                               daySlot(day, true)->seconds[daySide - 1] += seconds;
                             });
      }
    }

    if (!isSession && sessionId != 0) {
      if (currentSessionId != sessionId) resetSession(sessionId);
      const String kind = jsonStringField(line, "kind");
      const String mode = jsonStringField(line, "mode");
      const String status = jsonStringField(line, "status");
      const bool isWork = kind == "work";
      const bool unconfirmed = line.indexOf("\"unconfirmed\":true") >= 0;
      const int side = static_cast<int>(jsonIntField(line, "side"));
      if (excluded) {
        ++excludedCount;
      } else {
        if (unconfirmed) ++unconfirmedCount;
        if (isWork) {
          workSeconds += duration;
          if (side >= 1 && side <= 4) {
            activitySeconds[side - 1] += duration;
            activityNames[side - 1] = jsonStringField(line, "name");
          }
        } else {
          breakSeconds += duration;
          ++breakCount;
        }
        // An excluded timer is in no minute of the card, so it is not in the
        // picture of the card either.
        if (!isWork) {
          addStripSegment(strip, record.start, static_cast<uint32_t>(duration),
                          STRIP_BREAK);
        } else if (side >= 1 && side <= 4) {
          addStripSegment(strip, record.start, static_cast<uint32_t>(duration),
                          static_cast<uint8_t>(side));
        }
        // Work only. Breaks are written with "mode":"pomodoro" too, because a
        // break is a countdown like any other, so without this guard a
        // Pomodoro and the break after it read as two completed Pomodoros.
        //
        // An extension is a countdown but not a Pomodoro (D3), so it is named
        // for what it is rather than tallied as another one.
        if (isWork && mode == "pomodoro") {
          if (status == "completed") ++completed;
          else ++interrupted;
        } else if (isWork && mode == "extension") {
          ++extensions;
        } else if (isWork) {
          ++openTimers;
        }
        if (days != nullptr && start > 0) {
          DaySums* sums = daySlot(localDayOf(localStartOf(line, record.start)), true);
          if (!isWork) ++sums->breaks;
          else if (mode == "pomodoro" && status == "completed") ++sums->pomodoros;
          else if (mode != "pomodoro" && mode != "extension") ++sums->openTimers;
        }
      }

      // The time between the last timer and this one, said where it fell: the
      // hatched track on the strip, in words. A minute or more, as the shape
      // line counts it; less is the cube being turned from one side to the next.
      const int64_t timerEnd =
          record.end > record.start ? record.end : record.start + static_cast<int64_t>(duration);
      const int64_t zone = start > 0 ? localStartOf(line, record.start) - record.start : 0;
      // Each on the wall clock the timer was written under.
      const int64_t localStart = record.start + zone;
      const int64_t localEnd = record.end + zone;
      if (rowCount < MAX_ROWS && start > 0 && lastTimerEnd > 0 &&
          record.start - lastTimerEnd >= 60) {
        const int64_t localGapStart = lastTimerEnd + zone;
        const uint64_t gapSeconds = static_cast<uint64_t>(record.start - lastTimerEnd);
        rows += "<li class='timer-gap'><span class='timer-when'>";
        rows += clockAt(localGapStart);
        rows += " &ndash; ";
        rows += clockAt(localStart);
        rows += "</span><span>Paused or idle, ";
        rows += durationLabel(gapSeconds);
        rows += ", not counted</span></li>";
      }
      if (start > 0 && timerEnd > lastTimerEnd) lastTimerEnd = timerEnd;

      if (rowCount < MAX_ROWS) {
        // What KIND of timer this was. A duration alone cannot tell a Pomodoro
        // that ran its course from one that was stopped at the same minute.
        String badge, badgeClass;
        if (!isWork) {
          badge = "Break";
          badgeClass = "is-break";
        } else if (mode == "extension") {
          badge = "+5 extension";
          badgeClass = "is-open";
        } else if (status == "kept") {
          badge = "Overtime kept";
          badgeClass = "is-open";
        } else if (mode != "pomodoro") {
          badge = "Open timer";
          badgeClass = "is-open";
        } else if (status == "completed") {
          badge = "Pomodoro";
          badgeClass = "is-done";
        } else {
          badge = "Pomodoro, stopped early";
          badgeClass = "is-cut";
        }
        // Said in words beside the badge rather than as a colour: the idle
        // guard closed this one with nobody there to answer "Still on?", so
        // the minutes up to the last sighting are kept but unconfirmed.
        if (unconfirmed) badge += ", not confirmed";
        // The strike-through is the picture; the word is what a screen reader
        // and a printout get (DESIGN.md 4a).
        if (record.trimmed) badge += ", edited";
        if (excluded) badge += ", removed";
        // Its span, as the session's heading gives the session's: a start
        // alone left the owner working out where a timer ended from the one
        // after it.
        String when = "&mdash;";
        String at = "untimed";
        if (start > 0) {
          at = clockAt(localStart);
          when = at;
          if (record.end > record.start) {
            when += " &ndash; ";
            when += clockAt(localEnd);
          }
        }
        const String name = escapeHtml(isWork ? jsonStringField(line, "name") : String("Break"));
        rows += "<li class='timer-row";
        if (excluded) rows += " is-excluded";
        rows += "'><span class='timer-when'>";
        rows += when;
        rows += "</span><span class='timer-what'>";
        // Side 5 is the break base and carries no activity colour of its own,
        // so a break takes the mint recovery register rather than a side accent.
        if (isWork && side >= 1 && side <= 4) {
          rows += "<i class='side-dot side-dot-";
          rows += String(side);
          rows += "' aria-hidden='true'></i>";
        } else {
          rows += "<i class='side-dot side-dot-break' aria-hidden='true'></i>";
        }
        rows += name;
        rows += "</span><span class='timer-badge ";
        rows += badgeClass;
        rows += "'>";
        rows += badge;
        rows += "</span><b>";
        rows += durationLabel(duration);
        rows += "</b>";
        if (place[0]) {
          // Each button names its row, since a screen reader lists twenty of
          // them with nothing else to tell them apart.
          String label = at;
          label += " ";
          label += name;
          // The recorded span, not the edited one: an edit is checked against
          // what the cube measured, and a second edit can widen a first one
          // back out as far as that.
          const int64_t recordedStart = jsonFieldInt(text, "start");
          const int64_t recordedEnd = jsonFieldInt(text, "end");
          const int64_t localRecordedStart = recordedStart + zone;
          const int64_t localRecordedEnd = recordedEnd + zone;
          const bool movable = !excluded && recordedStart > 0 && recordedEnd > recordedStart;
          rows += "<div class='timer-actions'>";
          if (excluded) {
            // Remove is an exclusion, so it stays one tap from undone (B11).
            rows += "<span class='timer-removed'>Not counted</span>"
                    "<form method='post' action='/history/restore'>"
                    "<input type='hidden' name='p' value='";
            rows += place;
            rows += "'><button class='secondary' aria-label='Undo removing ";
            rows += label;
            rows += "'>Undo</button></form>";
          } else {
            // A link to the row's own form rather than a disclosure: Edit stays
            // where it is while the form opens across the full row beneath,
            // which a <details> in the row's last cell could not do, and it
            // needs no script. Cancel is a link back to the session.
            if (movable) {
              rows += "<a class='button secondary' href='#edit-";
              rows += place;
              rows += "' aria-label='Edit ";
              rows += label;
              rows += "'>Edit</a>";
            }
            rows += "<form method='post' action='/history/exclude'>"
                    "<input type='hidden' name='p' value='";
            rows += place;
            rows += "'><button class='secondary' aria-label='Remove ";
            rows += label;
            rows += "'>Remove</button></form>";
          }
          rows += "</div>";
          if (movable) {
            // Save comes first because Enter in a time field submits the first
            // button in the form, and Enter after typing a time means "save".
            rows += "<form class='timer-amend' id='edit-";
            rows += place;
            rows += "' method='post' action='/history/trim'><input type='hidden' name='p' value='";
            rows += place;
            rows += "'><label>Start<input type='time' name='from' step='60' value='";
            rows += clockValue(localStart);
            rows += "'></label><label>End<input type='time' name='until' step='60' value='";
            rows += clockValue(localEnd);
            rows += "'></label><button aria-label='Save the times of ";
            rows += label;
            rows += "'>Save</button>";
            if (record.trimmed) {
              rows += "<button class='secondary' formaction='/history/restore'>"
                      "Restore recorded times</button>";
            }
            rows += "<a class='button secondary' href='#session-";
            rows += String(sessionId);
            rows += "'>Cancel</a><p class='timer-hint'>The cube recorded ";
            rows += clockAt(localRecordedStart);
            rows += " &ndash; ";
            rows += clockAt(localRecordedEnd);
            rows += ". A timer can be shortened from either end, never stretched past that.</p></form>";
          }
        }
        rows += "</li>";
      }
      ++rowCount;
      return true;
    }

    // Records that close something, and so produce a card.
    if ((since > 0 && start < since) || (until > 0 && start >= until)) {
      if (isSession) resetSession(0);
      return true;
    }

    String card;
    if (isSession) {
      if (currentSessionId != sessionId) resetSession(sessionId);
      const uint64_t counted = workSeconds + breakSeconds;
      const uint64_t idleSeconds = duration > counted ? duration - counted : 0;
      const String status = jsonStringField(line, "status");
      const String note = sessionId ? noteFor(sessionId) : String();
      if (days != nullptr && start > 0) {
        DaySums* sums = daySlot(localDayOf(localStartOf(line, record.start)), true);
        ++sums->sessions;
        sums->pausedSeconds += static_cast<uint32_t>(idleSeconds);
      }
      // An article rather than a <details>: the day's "Show sessions" is the
      // one disclosure, and a session inside it is read whole - its overview,
      // then each timer with Edit and Remove beside it. A second disclosure
      // per session hid the rows the owner opened the day to correct.
      //
      // Under a minute of work is a turn of the cube that was not meant, or a
      // glance at the timer. It stays listed and editable, slimmer, so it
      // stops competing with the sessions that hold the work.
      card = "<article class='session-card";
      if (workSeconds < 60) card += " is-short";
      card += "' id='session-";
      card += String(sessionId);
      card += "' aria-labelledby='session-";
      card += String(sessionId);
      card += "-title'><div class='session-head'><div>";
      // Its place in the day, filled in when the list is put together and the
      // day's count is known. The span is the heading: it is what tells one
      // session from the next.
      if (days != nullptr) card += "<p class='session-kicker'>Session <!--n--></p>";
      card += "<";
      card += heading;
      card += " id='session-";
      card += String(sessionId);
      card += "-title'>";
      card += sessionSpanLabel(line, record.start, duration);
      card += "</";
      card += heading;
      // Work leads, because time that was not tracked is not counted: the
      // session's wall time, which takes in every pause, is the context under
      // it rather than the headline.
      card += "></div><p class='session-lead'><strong>";
      card += durationLabel(workSeconds);
      card += "</strong><span>work, of ";
      card += durationLabel(duration);
      card += "</span></p></div>";
      // The strip says in a picture what the words say: hidden from a screen
      // reader, which has the words.
      if (strip.count && record.start > 0 && duration > 0) {
        card += "<div class='session-strip' aria-hidden='true'>";
        uint16_t lastRight = 0;
        int64_t lastEnd = 0;
        for (uint8_t i = 0; i < strip.count; ++i) {
          const StripSegment& segment = strip.segment[i];
          StripSpan span = stripSpan(record.start, static_cast<uint32_t>(duration), segment);
          if (span.width == 0) continue;
          // Timers that follow on inside a minute meet, as the shape line and
          // the timer list do not count a gap that short: a hairline of track
          // between two of them read as a pause that never happened.
          if (lastEnd > 0 && segment.start >= lastEnd && segment.start - lastEnd < 60 &&
              span.left > lastRight) {
            span.width = static_cast<uint16_t>(span.width + (span.left - lastRight));
            span.left = lastRight;
          }
          lastRight = static_cast<uint16_t>(span.left + span.width);
          lastEnd = segment.start + static_cast<int64_t>(segment.duration);
          card += "<i class='side-dot-";
          if (segment.kind == STRIP_BREAK) card += "break";
          else card += String(segment.kind);
          card += "' style='--a:";
          appendPermille(card, span.left);
          card += "%;--w:";
          appendPermille(card, span.width);
          card += "%'></i>";
        }
        card += "</div>";
      }
      // The shape of the session in one line. An ending is said only when it
      // is news - the idle guard or a recovery closed it - rather than
      // "Ended" on every card in the list.
      card += "<p class='session-shape'>";
      if (status == "auto-ended") {
        card += "<span class='session-flag'>Ended automatically</span>";
      }
      String shape;
      auto part = [&](uint32_t n, const char* one, const char* many) {
        if (n == 0) return;
        if (shape.length()) shape += " · ";
        shape += String(n);
        shape += n == 1 ? one : many;
      };
      part(completed, " Pomodoro", " Pomodoros");
      part(interrupted, " stopped early", " stopped early");
      part(extensions, " extension", " extensions");
      part(openTimers, " open timer", " open timers");
      part(unconfirmedCount, " not confirmed", " not confirmed");
      part(breakCount, " break", " breaks");
      part(excludedCount, " removed", " removed");
      if (!shape.length()) shape = "No timers recorded";
      if (idleSeconds >= 60) {
        shape += " · ";
        shape += durationLabel(idleSeconds);
        shape += " paused or idle";
      }
      card += "<span>";
      card += shape;
      card += "</span></p>";
      if (note.length()) {
        card += "<p class='session-note'>";
        card += escapeHtml(note);
        card += "</p>";
      }
      if (rowCount) {
        card += "<p class='eyebrow session-timers'>Timers</p><ol class='timer-list'>";
        card += rows;
        card += "</ol>";
        if (rowCount > MAX_ROWS) {
          card += "<p class='muted timer-overflow'>The first ";
          card += String(MAX_ROWS);
          card += " of ";
          card += String(rowCount);
          card += " timers. Export the history for the rest.</p>";
        }
      }
      if (place[0] && sessionId) {
        // The bound is the device's, not the form's: maxlength counts UTF-16
        // units and can be removed in a moment, so note() bounds the text again
        // to HISTORY_NOTE_MAX_CHARS before anything is stored.
        card += "<form class='session-note-form' method='post' action='/history/note'>"
                "<input type='hidden' name='p' value='";
        card += place;
        card += "'><label>";
        card += note.length() ? "Note" : "Add note";
        card += "<input name='note' maxlength='";
        card += String(static_cast<unsigned>(HISTORY_NOTE_MAX_CHARS));
        card += "' autocomplete='off' value='";
        card += escapeHtml(note);
        card += "'></label><button class='secondary'>Save note</button></form>";
      }
      card += "</article>";
      resetSession(0);
    } else {
      // A timer outside any session is not a record this firmware writes.
      return true;
    }
    cardDay[count % limit] =
        record.start > 0 ? localDayOf(localStartOf(line, record.start)) : NO_DAY;
    cardSession[count % limit] = isSession ? sessionId : 0;
    cards[count % limit] = card;
    ++count;
    return true;
  });

  const uint16_t shown = count < limit ? count : limit;
  if (shown == 0) {
    if (until > 0) {
      return String("<div class='empty'>No session ended on this day.</div>");
    }
    return since > 0
               ? String("<div class='empty'>No session has closed today yet. The one "
                        "you are in appears here when it ends.</div>")
               : String("<div class='empty'>Your first ended session will appear here.</div>");
  }
  // Today and yesterday by name; the clock has to be set to know which they are.
  int32_t today = NO_DAY;
  if (days != nullptr && days->now > 0) {
    int16_t offset = 0;
    localOffsetMinutes(days->now, offset);
    today = localDayOf(static_cast<int64_t>(days->now) + offset * 60);
  }

  String html;
  for (uint16_t i = 0; i < shown;) {
    // A day's cards, newest first. Without days the whole list is one group
    // with no heading - the dashboard's Today, which is a single day already.
    const int32_t day = cardDay[(count - 1 - i) % limit];
    uint16_t end = i;
    bool holdsAmended = false;
    while (end < shown) {
      const int slot = (count - 1 - end) % limit;
      if (days != nullptr && cardDay[slot] != day) break;
      if (openSession && cardSession[slot] == openSession) holdsAmended = true;
      ++end;
    }
    const uint16_t inGroup = static_cast<uint16_t>(end - i);
    const DaySums* sums = days != nullptr ? daySlot(day, false) : nullptr;
    html += "<section class='session-day'>";
    if (days != nullptr) {
      html += dayHeadingHtml(day, today, sums ? sums->seconds : nullptr, *days, locale);
      if (sums != nullptr) {
        uint32_t work = 0;
        for (uint8_t s = 0; s < 4; ++s) work += sums->seconds[s];
        // A rest day's sides read without a target, as its heading does (C1).
        SessionDays dayView = *days;
        if (day != INT32_MIN && restDayOn(days->restMask, weekdayOfCivilDay(day))) {
          dayView.countedMask = 0;
        }
        html += dayOverviewHtml(work, sums->sessions, sums->pomodoros, sums->openTimers,
                                sums->breaks, sums->pausedSeconds, sums->seconds, dayView);
      }
    }
    // The day's one disclosure. Its overview above is what the day was; the
    // sessions are where it is corrected, so they wait behind it - opened for
    // the owner on the day an amendment was just made in, so the row it
    // changed is on screen with the sentence that says so (DESIGN.md 16), and
    // on the dashboard, where the newest is what they came to read.
    html += "<details class='day-sessions'";
    if (holdsAmended || (openFirst && i == 0)) html += " open";
    html += "><summary><span class='day-sessions-show'>Show ";
    html += String(inGroup);
    html += inGroup == 1 ? " session" : " sessions";
    html += "</span><span class='day-sessions-hide'>Hide sessions</span></summary>"
            "<div class='session-list'>";
    // Numbered through the day, earliest first, from the day's own count: a
    // day cut short by the twenty-card limit loses its earliest sessions, and
    // the numbers on the rest still say where each fell.
    uint16_t number = sums != nullptr && sums->sessions >= inGroup ? sums->sessions : inGroup;
    for (; i < end; ++i) {
      const int slot = (count - 1 - i) % limit;
      if (days != nullptr && cardSession[slot] != 0 && number > 0) {
        cards[slot].replace("<!--n-->", String(number));
        --number;
      }
      html += cards[slot];
      cards[slot] = String();  // Spent: hand the memory back as the list grows.
    }
    html += "</div></details></section>";
  }
  return html;
}

// What a day was, under its heading: the figures the owner asked of it first -
// work, sessions, Pomodoros, open timers, breaks, the time between - then its
// work by activity against each target. A side with no work and no target
// counted is left out rather than listed at nought.
String HistoryStore::dayOverviewHtml(uint32_t workSeconds, uint16_t sessions,
                                     uint16_t pomodoros, uint16_t openTimers,
                                     uint16_t breaks, uint32_t pausedSeconds,
                                     const uint32_t* sideSeconds, const SessionDays& days) {
  String html = "<dl class='day-figures'>";
  auto figure = [&](const char* term, const String& value) {
    html += "<div><dt>";
    html += term;
    html += "</dt><dd>";
    html += value;
    html += "</dd></div>";
  };
  figure("Work", durationLabel(workSeconds));
  figure("Sessions", String(sessions));
  figure("Pomodoros", String(pomodoros));
  figure("Open timers", String(openTimers));
  figure("Breaks", String(breaks));
  figure("Paused or idle", durationLabel(pausedSeconds));
  html += "</dl>";
  String rows;
  for (uint8_t i = 0; i < 4; ++i) {
    const bool counted = (days.countedMask & (1U << i)) != 0 && days.targetMinutes[i] > 0;
    if (sideSeconds[i] == 0 && !counted) continue;
    rows += "<li><i class='side-dot side-dot-";
    rows += static_cast<char>('1' + i);
    rows += "' aria-hidden='true'></i><span>";
    if (days.names[i] != nullptr && days.names[i][0] != '\0') {
      rows += escapeHtml(String(days.names[i]));
    } else {
      rows += "Side ";
      rows += static_cast<char>('1' + i);
    }
    rows += "</span><b>";
    rows += durationLabel(sideSeconds[i]);
    rows += "</b>";
    if (counted) {
      rows += "<small>of ";
      rows += durationLabel(static_cast<uint64_t>(days.targetMinutes[i]) * 60);
      rows += "</small>";
    }
    rows += "</li>";
  }
  if (rows.length()) {
    html += "<p class='eyebrow day-acts-title'>By activity</p><ul class='day-acts'>";
    html += rows;
    html += "</ul>";
  }
  return html;
}

// A day's heading in the grouped list: its name, its date, and its work
// against the daily targets as they are set now, with the ring the glass draws
// on its rim beside the words. The ring is hidden from a screen reader, which
// has the same thing in the line beside it.
String HistoryStore::dayHeadingHtml(int32_t day, int32_t today, const uint32_t* sums,
                                    const SessionDays& days,
                                    const TimeLocale& locale) {
  String html = "<header class='day-head'>";
  if (day == INT32_MIN) {
    html += "<div><h3>Before the clock was set</h3></div></header>";
    return html;
  }
  // No sums is a day whose every timer was excluded: nought on each side.
  uint32_t seconds[4] = {0, 0, 0, 0};
  if (sums != nullptr) {
    for (uint8_t i = 0; i < 4; ++i) seconds[i] = sums[i];
  }
  // No target on a rest day (C1), however the targets are set for the rest.
  const bool rest = restDayOn(days.restMask, weekdayOfCivilDay(day));
  const DayRing ring = dayRing(seconds, days.targetMinutes,
                               rest ? static_cast<uint8_t>(0) : days.countedMask);
  if (ring.counted) {
    // r 24 and a stroke of 8 in a 56 box: the ring's outer edge meets the box.
    const float circumference = 2.0f * 3.14159265f * 24.0f;
    html += "<svg class='day-head-ring' viewBox='0 0 56 56' aria-hidden='true'>"
            "<circle cx='28' cy='28' r='24'/>";
    for (uint8_t i = 0; i < 4; ++i) {
      if (ring.filled[i] <= ring.start[i]) continue;
      html += "<circle class='day-head-ring-";
      html += String(i + 1);
      html += "' cx='28' cy='28' r='24' stroke-dasharray='";
      html += String((ring.filled[i] - ring.start[i]) * circumference, 1);
      html += " ";
      html += String(circumference, 1);
      html += "' stroke-dashoffset='";
      html += String(-ring.start[i] * circumference, 1);
      html += "'/>";
    }
    html += "</svg>";
  }
  struct tm civil{};
  const time_t noon = static_cast<time_t>(static_cast<int64_t>(day) * 86400 + 43200);
  gmtime_r(&noon, &civil);
  char date[20];
  formatDate(civil.tm_year + 1900, static_cast<uint8_t>(civil.tm_mon + 1),
             static_cast<uint8_t>(civil.tm_mday), static_cast<uint8_t>(civil.tm_wday),
             locale.dateOrder, DateStyle::Weekday, date, sizeof(date));
  const bool named = today != INT32_MIN && (day == today || day == today - 1);
  html += "<div><h3>";
  if (named) html += day == today ? "Today" : "Yesterday";
  else html += date;
  html += "</h3><p>";
  if (named) {
    html += date;
    html += " &middot; ";
  }
  if (ring.counted) {
    html += "<b>";
    html += durationLabel(ring.countedSeconds);
    html += "</b> of ";
    html += durationLabel(static_cast<uint64_t>(ring.targetMinutes) * 60);
    char said[40];
    dayTargetsText(ring, day == today, said, sizeof(said));
    html += " &middot; ";
    html += said;
  } else {
    const uint64_t worked =
        static_cast<uint64_t>(seconds[0]) + seconds[1] + seconds[2] + seconds[3];
    html += "<b>";
    html += durationLabel(worked);
    html += "</b> of work";
    if (rest) html += " &middot; rest day";
  }
  html += "</p></div></header>";
  return html;
}

// Tracked work bucketed into calendar weeks or months.
//
// The buckets are laid out from the clock BEFORE the file is read, so a quiet
// week keeps its place and its label. Deriving them from the records instead
// would drop the quiet weeks and slide the remaining bars together, which reads
// as unbroken work rather than as the gap it was.
HistoryStore::FocusBuckets HistoryStore::focusBuckets(time_t now, bool monthly,
                                                     const TimeLocale& locale) const {
  FocusBuckets buckets;
  if (now <= 0) return buckets;

  const uint8_t wanted = monthly ? 6 : FocusBuckets::MAX_BUCKETS;
  // Each bucket's first midnight on the local wall clock, read as if it were
  // UTC - the same terms localStartOf() gives a record in, so a record lands
  // in the week it fell in under the zone it was written in (item 17).
  int64_t starts[FocusBuckets::MAX_BUCKETS] = {};

  struct tm cursor{};
  localtime_r(&now, &cursor);
  cursor.tm_hour = cursor.tm_min = cursor.tm_sec = 0;
  if (monthly) {
    cursor.tm_mday = 1;
  } else {
    // Back to the first day of this week, Monday or Sunday as the owner
    // chose (A40). daysIntoWeek() is where a Sunday on a Monday week is
    // counted as the last day rather than the first.
    cursor.tm_mday -= daysIntoWeek(static_cast<uint8_t>(cursor.tm_wday),
                                   locale.weekStart);
  }
  buckets.count = wanted;
  for (int i = wanted - 1; i >= 0; --i) {
    // mktime normalises an out-of-range field back into the previous month or
    // year, and resolves DST for that midnight itself. That is why the step is
    // taken on the FIELD rather than by subtracting 7 * 86400 from a timestamp:
    // across a transition the arithmetic version lands an hour into the
    // neighbouring day and files a Monday morning under the previous week.
    struct tm bucket = cursor;
    bucket.tm_isdst = -1;
    mktime(&bucket);  // Normalised in place; the fields are what is wanted.
    starts[i] = static_cast<int64_t>(civilDayNumber(bucket.tm_year + 1900,
                                                    bucket.tm_mon + 1,
                                                    bucket.tm_mday)) * 86400;
    if (monthly) {
      snprintf(buckets.labels[i], sizeof(buckets.labels[i]), "%s",
               monthAbbrev(static_cast<uint8_t>(bucket.tm_mon + 1)));
    } else {
      formatDate(bucket.tm_year + 1900, static_cast<uint8_t>(bucket.tm_mon + 1),
                 static_cast<uint8_t>(bucket.tm_mday),
                 static_cast<uint8_t>(bucket.tm_wday), locale.dateOrder,
                 DateStyle::Short, buckets.labels[i], sizeof(buckets.labels[i]));
    }
    if (monthly) cursor.tm_mon -= 1;
    else cursor.tm_mday -= 7;
  }

  // Unreadable is not empty, so valid stays false if the store will not open.
  if (!LittleFS.exists(activePath())) return buckets;
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    // Parent sessions carry wall time with pauses and idle inside it. Counting
    // them here would put minutes on the chart that were never tracked against
    // an activity, and would double every minute that was.
    if (record.kind == HistoryRecordKind::Session) return true;
    const int64_t rawStart = record.start;
    if (rawStart <= 0) return true;
    const int64_t start = localStartOf(line, rawStart);
    if (start < starts[0]) return true;
    int index = -1;
    for (int i = buckets.count - 1; i >= 0; --i) {
      if (start >= starts[i]) {
        index = i;
        break;
      }
    }
    if (index < 0) return true;
    const uint32_t duration = record.duration;
    if (jsonStringField(line, "kind") == "work") {
      const int side = static_cast<int>(jsonIntField(line, "side"));
      if (side < 1 || side > 4) return true;
      const uint8_t slot =
          seriesSlot(buckets.series, FocusBuckets::MAX_SERIES, buckets.seriesCount,
                     static_cast<uint8_t>(side), jsonStringField(line, "name").c_str());
      if (slot == SERIES_NONE) {
        buckets.unplacedSeconds += duration;
        return true;
      }
      buckets.seriesSeconds[index][slot] += duration;
      buckets.windowSeriesSeconds[slot] += duration;
    } else {
      buckets.breakSeconds[index] += duration;
      buckets.windowBreakSeconds += duration;
    }
    return true;
  });
  // Side order, and within a side the order the names first appeared - the
  // old name before the new one. An insertion sort over at most eight.
  for (uint8_t i = 1; i < buckets.seriesCount; ++i) {
    for (uint8_t j = i; j > 0 && buckets.series[j - 1].side > buckets.series[j].side; --j) {
      const SeriesKey key = buckets.series[j];
      buckets.series[j] = buckets.series[j - 1];
      buckets.series[j - 1] = key;
      const uint32_t window = buckets.windowSeriesSeconds[j];
      buckets.windowSeriesSeconds[j] = buckets.windowSeriesSeconds[j - 1];
      buckets.windowSeriesSeconds[j - 1] = window;
      for (uint8_t b = 0; b < FocusBuckets::MAX_BUCKETS; ++b) {
        const uint32_t value = buckets.seriesSeconds[b][j];
        buckets.seriesSeconds[b][j] = buckets.seriesSeconds[b][j - 1];
        buckets.seriesSeconds[b][j - 1] = value;
      }
    }
  }
  buckets.valid = true;
  return buckets;
}

String HistoryStore::dashboardHtml(time_t now, time_t dayStart,
                                   time_t weekStart, uint32_t targetMinutes,
                                   const LiveFigures& live,
                                   const String& weekRings) const {
  uint64_t today = 0, week = 0, month = 0, work = 0, breaks = 0;
  uint32_t todaySessions = 0, weekSessions = 0, monthSessions = 0;
  uint32_t completed = 0, interrupted = 0;
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    const time_t start = static_cast<time_t>(record.start);
    const uint32_t duration = record.duration;
    const bool parentSession = record.kind == HistoryRecordKind::Session;
    if (parentSession) {
      if (dayStart && start >= dayStart) {
        today += duration;
        if (parentSession) ++todaySessions;
      }
      if (weekStart && start >= weekStart) {
        week += duration;
        if (parentSession) ++weekSessions;
      }
      if (now && start >= now - 30 * 86400) {
        month += duration;
        if (parentSession) ++monthSessions;
      }
    }
    if (parentSession) return true;
    // Work and breaks today share a timer across midnight with yesterday
    // (D11), the same reading the glass makes, so the two cannot disagree
    // about a timer that ran from 23:40 to 00:05.
    if (dayStart) {
      const uint32_t todayPart =
          secondsAtOrAfter(start, duration, static_cast<int64_t>(dayStart));
      if (jsonStringField(line, "kind") == "work") work += todayPart;
      else breaks += todayPart;
    }
    // Windowed to today like every other figure on this page. These four were
    // unbounded sums over the whole file, sitting in the same row as tiles
    // labelled "This week" and under a heading that reads "Today, at a
    // glance", so they were read as today's and were not. The store has no age
    // limit any more, so that sum would now be every session it still holds -
    // the same bug, growing.
    if (!dayStart || start < dayStart) return true;
    const bool isWork = jsonStringField(line, "kind") == "work";
    // Work only - see the same guard in the session summary above. Breaks carry
    // "mode":"pomodoro" as well, so counting on mode alone counted every break
    // as a completed Pomodoro.
    if (isWork && jsonStringField(line, "mode") == "pomodoro") {
      if (jsonStringField(line, "status") == "completed") ++completed; else ++interrupted;
    }
    return true;
  });
  // The hero is today's tracked work, which is what the cube's own standby face
  // shows. It used to be session wall time drawn from parent-session records,
  // which are written only when a session ENDS - so an owner three hours into a
  // morning read "0 min" at the top of the page while the target bars below
  // correctly showed those hours. Session wall time keeps its place underneath,
  // where "including pauses" can be said about it.
  //
  // Each figure is the closed records plus what is still open (live). The
  // timer under way used to be missing from all of them until it closed, so a
  // Pomodoro twenty minutes in left every tile reading as though nothing had
  // started - and the week tiles, which count sessions, missed the whole of a
  // morning's session until it ended.
  const uint64_t wallToday = live.sessionToday ? live.wall : 0;
  const uint64_t wallOpen = live.sessionOpen ? live.wall : 0;
  const uint32_t openToday = live.sessionOpen && live.sessionToday ? 1 : 0;
  const uint32_t openAny = live.sessionOpen ? 1 : 0;
  const uint32_t openWeek = live.sessionOpen && live.sessionThisWeek ? 1 : 0;
  const uint64_t wallWeek = openWeek ? live.wall : 0;
  String html = "<section class='hero-card'><div><p class='eyebrow'>Focused today</p>"
                "<strong class='hero-value'>";
  html += liveFigure("work", true, "m", work, work + live.workToday);
  html += "<small>min</small></strong><span class='metric-note'>";
  const uint32_t sessionsToday = todaySessions + openToday;
  if (sessionsToday) {
    html += liveFigure(openToday ? "wall" : "", false, "m", today, today + wallToday);
    if (!todaySessions) {
      html += " min in the session under way, including pauses";
    } else {
      html += " min across ";
      html += String(todaySessions);
      html += todaySessions == 1 ? " ended session" : " ended sessions";
      if (openToday) html += " and the one under way";
      html += ", including pauses";
    }
  } else {
    html += "No session closed yet today";
  }
  html += "</span></div>";
  // The day's ring: today's work against the sum of today's targets, drawn with
  // the rhythm dials' mark. It replaced a decorative lime ring that measured
  // nothing, on the one page where every other ring is a target filling - one
  // mark, one meaning (DESIGN.md 5). With no clock there is no "today" to fill,
  // and with every side off there is no target, so neither draws a ring.
  if (dayStart && targetMinutes) {
    // Counts the running work timer, like the figure beside it; data-ring lets
    // the dashboard script step it between polls.
    const uint32_t workMinutes = static_cast<uint32_t>((work + live.workToday) / 60);
    const uint32_t percent =
        workMinutes >= targetMinutes ? 100 : workMinutes * 100 / targetMinutes;
    html += "<div class='rhythm-dial' data-ring='work' data-target='";
    html += String(targetMinutes);
    html += "' data-base='";
    html += String(static_cast<unsigned long>(work));
    html += "' style='--fill:";
    html += String(percent * 36 / 10);
    html += "' role='progressbar' aria-valuemin='0' aria-valuemax='100' aria-valuenow='";
    html += String(percent);
    html += "' aria-valuetext='";
    html += String(workMinutes);
    html += " of ";
    html += String(targetMinutes);
    html += " minutes' aria-label='Today against the day&rsquo;s targets'><span class='rhythm-pct'>";
    html += String(percent);
    html += "<small>%</small></span></div>";
  }
  html += "</section>";
  html += "<div class='metrics'>";
  // This week from its first midnight, Monday or Sunday as the owner chose
  // (A40), rather than the last seven days: the guidelines name the view
  // "This week", and an owner reads that against a calendar.
  html += "<article class='metric-card'><b>This week</b><strong class='metric-value'>";
  html += liveFigure(openWeek ? "wall" : "", false, "h", week, week + wallWeek);
  html += " h</strong><span class='metric-note'>";
  html += sessionCountNote(weekSessions, openWeek);
  html += "</span>";
  html += weekRings;
  html += "</article>";
  html += "<article class='metric-card'><b>Past 30 days</b><strong class='metric-value'>";
  html += liveFigure("wall", false, "h", month, month + wallOpen);
  html += " h</strong><span class='metric-note'>";
  html += sessionCountNote(monthSessions, openAny);
  html += "</span></article>";
  html += "<article class='metric-card'><b>Work / recovery</b><strong class='metric-value'>";
  html += liveFigure("work", true, "m", work, work + live.workToday);
  html += " / ";
  html += liveFigure("break", true, "m", breaks, breaks + live.breakToday);
  html += " m</strong><span class='metric-note'>Today, focused minutes vs breaks</span></article>";
  // Not live: a Pomodoro under way is neither completed nor stopped early yet,
  // and the page is refreshed the moment it becomes one or the other.
  html += "<article class='metric-card'><b>Pomodoros</b><strong class='metric-value'>";
  html += String(completed);
  html += " / ";
  html += String(interrupted);
  html += "</strong><span class='metric-note'>Today, completed vs stopped early</span></article></div>";
  return html;
}

void HistoryStore::secondsForSidesSince(time_t since, uint32_t out[4]) const {
  if (out == nullptr) return;
  uint64_t totals[4] = {0, 0, 0, 0};
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    if (record.kind != HistoryRecordKind::Activity) return true;
    const int64_t side = jsonIntField(line, "side");
    if (side < 1 || side > 4) return true;
    const uint32_t duration = record.duration;
    if (duration == 0) return true;
    // The part at or after since, so a timer across midnight gives today only
    // the minutes that fell today (D11).
    totals[side - 1] += since > 0 ? secondsAtOrAfter(record.start, duration,
                                                     static_cast<int64_t>(since))
                                  : static_cast<uint64_t>(duration);
    return true;
  });
  for (uint8_t i = 0; i < 4; ++i) {
    out[i] = totals[i] > UINT32_MAX ? UINT32_MAX
                                    : static_cast<uint32_t>(totals[i]);
  }
}

uint32_t HistoryStore::workSecondsForSession(uint32_t sessionId) const {
  uint64_t total = 0;
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    if (record.kind != HistoryRecordKind::Activity) return true;
    if (jsonIntField(line, "sessionId") != static_cast<int64_t>(sessionId)) return true;
    // Sides 1 to 4 are work; the break side is not, by the rule the standby
    // figures and secondsForSidesSince() keep.
    const int64_t side = jsonIntField(line, "side");
    if (side < 1 || side > 4) return true;
    total += record.duration;
    return true;
  });
  return total > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(total);
}

// One pass over the file, each timer's minutes shared across the local days
// they fell on (D11): a Pomodoro from 23:40 gives twenty minutes to yesterday
// and five to today, so at 00:30 the glass no longer says "No focus yet
// today". The dashboard's "today" tile reads the same way.
//
// The day is the one on the wall clock the record was written under, from its
// own "tz" field where it has one, so changing zone leaves past days where they
// fell rather than sliding every record across a midnight.
//
// Only work records count. Parent session records carry wall time with pauses
// and idle inside it, and breaks are recovery, not focus: counting either here
// would put time on the glass that was never tracked against an activity.
MarkLedger HistoryStore::markLedger() const {
  MarkLedger ledger;
  File file = LittleFS.open(MARK_LEDGER_PATH, FILE_READ);
  if (file) {
    const String text = file.readStringUntil('\n');
    file.close();
    if (parseMarkLedger(text.c_str(), ledger)) return ledger;
  }
  // No ledger, or one that fails its check. If the store has already trimmed,
  // what went before was never carried, and the figures say so rather than
  // passing off the oldest surviving record as the first.
  const SegmentList list = segments();
  ledger = MarkLedger{};
  ledger.partial = list.count > 0 && list.index[0] > 1;
  if (ledger.partial) ledger.throughSegment = static_cast<uint16_t>(list.index[0] - 1);
  return ledger;
}

bool HistoryStore::saveMarkLedger(const MarkLedger& ledger) {
  char text[MARK_LEDGER_TEXT_SIZE];
  if (!markLedgerText(ledger, text, sizeof(text))) return false;
  File file = LittleFS.open(MARK_LEDGER_TEMP_PATH, FILE_WRITE);
  if (!file) return false;
  const size_t length = strlen(text);
  const bool written = file.print(text) == length;
  file.flush();
  file.close();
  if (!written) {
    LittleFS.remove(MARK_LEDGER_TEMP_PATH);
    return false;
  }
  // LittleFS renames over an existing file atomically. The remove-then-rename
  // fallback has a window with only the temporary file, which begin() closes.
  if (LittleFS.rename(MARK_LEDGER_TEMP_PATH, MARK_LEDGER_PATH)) return true;
  LittleFS.remove(MARK_LEDGER_PATH);
  return LittleFS.rename(MARK_LEDGER_TEMP_PATH, MARK_LEDGER_PATH);
}

void HistoryStore::rememberBestStreak(uint16_t days) {
  if (days == 0) return;
  MarkLedger ledger = markLedger();
  if (days <= ledger.bestStreak) return;
  ledger.bestStreak = days;
  saveMarkLedger(ledger);
}

void HistoryStore::carrySegment(uint16_t index, MarkLedger& ledger) const {
  const AmendmentIndex& amended = amendments();
  readLinesAt(segmentPath(index), index, [&](const String& line, uint16_t segment,
                                            uint32_t offset) {
    FoldedRecord record;
    if (foldHistoryLine(line.c_str(), line.length(), segment, offset, amended, record)) {
      tallyMarkLine(ledger.carried, line.c_str(), record);
    }
    return true;
  });
}

HistoryStore::FocusSummary HistoryStore::focusSummary(time_t now,
                                                     uint8_t weekStart,
                                                     uint8_t restMask) const {
  FocusSummary summary;
  // The marks need no clock - a total is a total - so the pass runs either
  // way, and only the day figures wait for a date.
  const MarkLedger ledger = markLedger();
  summary.marks = markTallyFrom(ledger);
  summary.marksPartial = ledger.partial;
  summary.bestStreakDays = ledger.bestStreak;
  const bool dated = now > 0;

  struct tm local{};
  if (dated) localtime_r(&now, &local);
  const int32_t today =
      dated ? civilDayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday) : 0;
  const uint8_t weekBack =
      dated ? daysIntoWeek(static_cast<uint8_t>(local.tm_wday), weekStart) : 0;

  // Indexed by days before today. Seconds rather than a "did anything happen"
  // flag, because the streak has a per-day floor to clear.
  //
  // Static, and cleared on entry: at a 400-day window this is 1.6 KB, which the
  // loop task's 8 KB stack should not be carrying underneath the String
  // allocations the scan below makes. Nothing here re-enters, so a single
  // shared buffer is safe.
  static uint32_t daySeconds[STREAK_WINDOW_DAYS];
  memset(daySeconds, 0, sizeof(daySeconds));

  // Amended, like every figure the browser shows, so the glass and the
  // dashboard agree about a timer the owner excluded or trimmed.
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    if (record.kind != HistoryRecordKind::Activity) return true;
    // A segment the ledger already carries (see throughSegment) is skipped
    // for the marks only: the day figures still read whatever is on disk.
    if (record.segment > ledger.throughSegment) {
      tallyMarkLine(summary.marks, line.c_str(), record);
    }
    if (!dated) return true;
    if (jsonStringField(line, "kind") != "work") return true;
    const int64_t start = record.start;
    if (start <= 0) return true;
    const uint32_t duration = record.duration;
    if (duration == 0) return true;
    const int64_t side = jsonIntField(line, "side");
    forEachLocalDayShare(localStartOf(line, start), duration,
                         [&](int32_t day, uint32_t seconds) {
                           const int32_t back = today - day;
                           if (back < 0 ||
                               back >= static_cast<int32_t>(STREAK_WINDOW_DAYS)) {
                             return;
                           }
                           daySeconds[back] += seconds;
                           tallySideWork(summary.sides, side, back, weekBack, seconds);
                         });
    return true;
  });
  if (!dated) return summary;

  summary.weekSeconds = weekSecondsFromDays(daySeconds, STREAK_WINDOW_DAYS, weekBack);
  summary.todaySeconds = daySeconds[0];
  // Rest days are read against today's weekday, so a day array indexed by days
  // back knows which of its entries fell on one (C1).
  const RestDays rest{static_cast<uint8_t>(restMask & REST_DAY_MASK_ALL),
                      static_cast<uint8_t>(local.tm_wday)};
  summary.restToday = rest.at(0);
  summary.streakDays = streakLength(daySeconds, STREAK_WINDOW_DAYS, rest);
  const RecentDays recent = recentFocusDays(daySeconds, STREAK_WINDOW_DAYS, rest);
  summary.weekDays = recent.worked;
  summary.weekWindow = recent.window;
  // The ledger's best was counted under the rule before rest days and is kept
  // as it stands (the owner's go, 31 December 2026): only a longer run found
  // here replaces it.
  const uint16_t windowBest = longestStreak(daySeconds, STREAK_WINDOW_DAYS, rest);
  if (windowBest > summary.bestStreakDays) summary.bestStreakDays = windowBest;
  summary.valid = true;
  return summary;
}

// The year and the patterns (C3, C4), from one pass. Work records only, amended
// as every figure the browser shows is, filed by the zone each was written
// under (localStartOf()) - the reading focusSummary() makes, so a day's cell
// and the day's figure on the glass agree.
bool HistoryStore::yearScan(time_t now, uint8_t weekStart, YearScan& scan) const {
  if (now <= 0) return false;
  struct tm local{};
  localtime_r(&now, &local);
  yearScanBegin(scan,
                civilDayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday),
                static_cast<uint8_t>(local.tm_wday), weekStart);
  forEachRecord([&](const String& line, const FoldedRecord& record) {
    if (record.kind != HistoryRecordKind::Activity) return true;
    if (record.start <= 0 || record.duration == 0) return true;
    if (jsonStringField(line, "kind") != "work") return true;
    const String mode = jsonStringField(line, "mode");
    yearScanAdd(scan, jsonIntField(line, "side"), localStartOf(line, record.start),
                record.duration, countsAsPomodoro("work", mode.c_str()),
                jsonStringField(line, "status") == "completed");
    return true;
  });
  return true;
}

String HistoryStore::csvEscape(const String& text) {
  String output;
  output.reserve(text.length() + 4);
  output = "\"";
  // A name a spreadsheet would run as a formula is defused with a leading
  // apostrophe: activity names are owner text, and an export is opened in Excel.
  if (text.length() && (text[0] == '=' || text[0] == '+' || text[0] == '-' ||
                        text[0] == '@')) {
    output += '\'';
  }
  for (size_t i = 0; i < text.length(); ++i) {
    if (text[i] == '"') output += '"';
    output += text[i];
  }
  output += '"';
  return output;
}

// Version 3 of the export, built for the person the CSV is actually for: an
// accountant with a spreadsheet (item 4 of the second user-journey review).
//
// - One column to sum. duration_* hold tracked time only. A session row's wall
//   time, pauses and idle inside it, has its own column, so SUM(duration_hours)
//   no longer counts every minute twice (D2).
// - Exact seconds, and minutes and hours to four places, each rounded once from
//   the seconds rather than summed from rounded figures (D1).
// - The zone each row's local times are written in, as an ISO offset (D8). A
//   record carries the zone it was written under; one written without (a
//   timer recovered at boot) is shown in the zone installed now, and its
//   offset column says which.
//   utc_offset is the start's; end_utc_offset, last so that no column a
//   spreadsheet already reads moves, is the end's. They differ only for a
//   timer across a clock change, whose end used to be shown an hour out.
// - No activity_id. It was the side number, so a pivot on it merged a renamed
//   side's old client into the new one (D10); name and side are the key.
// - status says how the timer closed: "completed" for a countdown that met its
//   target, "switched", "ended" and "kept" for the owner's own choices, and
//   "interrupted" only for what the cube decided (D4). mode "extension" is a
//   +5, not a Pomodoro (D3). unconfirmed is "yes" for a timer the idle guard
//   closed with nobody there to answer.
// - Amended (version 5). A timer the owner excluded has no row; one they
//   trimmed has its new end and duration, and "trimmed" in amended, so the file
//   says which figures are not the ones recorded. notes is the note on the
//   session the row belongs to, on the session's row and every timer row in it.
//   Both are last, after end_utc_offset, so no column a spreadsheet already
//   reads moves.
//
// An unset clock (timestamp 0) leaves the local and offset columns empty rather
// than printing 1970.
String HistoryStore::csvHeader() {
  return "record_type,session_id,activity_name,side,start_timestamp,end_timestamp,"
         "utc_offset,start_local,end_local,duration_seconds,duration_minutes,"
         "duration_hours,session_wall_seconds,kind,mode,status,unconfirmed,"
         "end_utc_offset,amended,notes\r\n";
}

namespace {
// Local wall time for an epoch at a given offset, as the owner writes it:
// "28/12/2026 13:05:09" or "12/28/2026 1:05:09 pm" (A39). These two columns
// are for reading; start_timestamp, end_timestamp and the offsets beside them
// are the machine columns, and do not change with the setting.
void appendWallTime(String& out, int64_t timestamp, int32_t minutes,
                    const TimeLocale& locale) {
  if (timestamp <= 0) return;
  struct tm when {};
  const time_t shifted = static_cast<time_t>(timestamp + static_cast<int64_t>(minutes) * 60);
  gmtime_r(&shifted, &when);
  char date[24];  // 10 for a four-digit year; the rest is what %ld may need
  formatDate(when.tm_year + 1900, static_cast<uint8_t>(when.tm_mon + 1),
             static_cast<uint8_t>(when.tm_mday), static_cast<uint8_t>(when.tm_wday),
             locale.dateOrder, DateStyle::Numeric, date, sizeof(date));
  char clock[16];
  formatClock(static_cast<uint8_t>(when.tm_hour), static_cast<uint8_t>(when.tm_min),
              locale.clockFormat, clock, sizeof(clock),
              static_cast<int8_t>(when.tm_sec));
  out += date;
  out += ' ';
  out += clock;
}

void appendFixed4(String& out, uint64_t seconds, uint32_t unit) {
  char text[24];
  fixed4Text(seconds, unit, text, sizeof(text));
  out += text;
}
}  // namespace

String HistoryStore::recordToCsv(const String& line, const FoldedRecord& record,
                                 const String& note, bool workOnly,
                                 const TimeLocale& locale) {
  const String type = record.kind == HistoryRecordKind::Session ? "session" : "activity";
  const String kind = jsonStringField(line, "kind");
  if (workOnly && (type != "activity" || kind != "work")) return "";
  const bool session = type == "session";
  const String mode = jsonStringField(line, "mode");

  String csv;
  csv.reserve(240);
  csv = type;
  csv += ',';
  csv += String(jsonIntField(line, "sessionId"));
  csv += ',';
  csv += csvEscape(jsonStringField(line, "name"));
  csv += ',';
  if (!session) csv += String(jsonIntField(line, "side"));
  csv += ',';
  const int64_t start = record.start;
  const int64_t end = record.end;
  const int64_t duration = record.duration;
  csv += int64Text(start);
  csv += ',';
  csv += int64Text(end);
  csv += ',';

  // The zone: the record's own, or the one installed now for a line written
  // without one (a timer recovered at boot before the zone was known).
  constexpr int64_t NO_ZONE = 100000;
  const int64_t tz = jsonIntField(line, "tz", NO_ZONE);
  const bool zoned = tz != NO_ZONE;
  int16_t minutes = zoned ? static_cast<int16_t>(tz) : 0;
  const bool offsetKnown =
      start > 0 && (zoned || localOffsetMinutes(static_cast<time_t>(start), minutes));
  if (offsetKnown) {
    char offset[12];
    utcOffsetText(minutes, offset, sizeof(offset));
    csv += offset;
  }
  csv += ',';
  if (offsetKnown) appendWallTime(csv, start, minutes, locale);
  csv += ',';
  // The end's zone: its own on a line that crossed a clock change, else
  // worked out by recordEndOffset().
  const int64_t tzEnd = jsonIntField(line, "tzEnd", NO_ZONE);
  int16_t installedAtStart = 0, installedAtEnd = 0;
  if (start > 0) localOffsetMinutes(static_cast<time_t>(start), installedAtStart);
  const bool endKnown =
      end > 0 && localOffsetMinutes(static_cast<time_t>(end), installedAtEnd);
  const int32_t endMinutes =
      recordEndOffset(zoned, minutes, tzEnd != NO_ZONE, static_cast<int32_t>(tzEnd),
                      record.trimmed, installedAtStart, installedAtEnd);
  if (endKnown) appendWallTime(csv, end, endMinutes, locale);
  csv += ',';

  const uint64_t seconds = duration > 0 ? static_cast<uint64_t>(duration) : 0;
  if (session) {
    csv += ",,,";
    csv += int64Text(duration);
  } else {
    csv += int64Text(duration);
    csv += ',';
    appendFixed4(csv, seconds, 60);
    csv += ',';
    appendFixed4(csv, seconds, 3600);
    csv += ',';
  }
  csv += ',';
  csv += kind;
  csv += ',';
  csv += mode;
  csv += ',';
  const String status = jsonStringField(line, "status");
  csv += status;
  csv += ',';
  if (line.indexOf("\"unconfirmed\":true") >= 0) csv += "yes";
  csv += ',';
  if (endKnown) {
    char offset[12];
    utcOffsetText(endMinutes, offset, sizeof(offset));
    csv += offset;
  }
  csv += ',';
  if (record.trimmed) csv += "trimmed";
  csv += ',';
  if (note.length()) csv += csvEscape(note);
  csv += "\r\n";
  return csv;
}

// notes (version 5) is last: the notes of the sessions that gave the row its
// minutes, newest wording, joined with " | ". A session across two activities
// has its note on both rows; a row with more noted sessions than it can hold
// says so rather than dropping the rest.
String HistoryStore::summaryCsvHeader() {
  return "date,activity_name,side,work_seconds,work_minutes,work_hours,timers,"
         "pomodoros_completed,extensions,unconfirmed_timers,week_start,notes\r\n";
}

// date and week_start are ISO dates, whatever the owner's date order: they are
// the keys a pivot table groups on, and a key that read 03/04 in one export
// and 04/03 in the next would split one day into two. week_start is the first
// day of the row's week, Monday or Sunday as the owner chose (A40), so a
// weekly total is one pivot on it; it and notes come last so no existing column moves.
String HistoryStore::summaryRowCsv(const DaySummaryRow& row, const TimeLocale& locale) const {
  String csv;
  csv.reserve(120);
  const time_t midnight = static_cast<time_t>(static_cast<int64_t>(row.day) * 86400);
  struct tm when {};
  gmtime_r(&midnight, &when);
  char date[12];
  strftime(date, sizeof(date), "%Y-%m-%d", &when);
  csv = date;
  csv += ',';
  csv += csvEscape(String(row.name));
  csv += ',';
  csv += String(row.side);
  csv += ',';
  csv += String(row.workSeconds);
  csv += ',';
  appendFixed4(csv, row.workSeconds, 60);
  csv += ',';
  appendFixed4(csv, row.workSeconds, 3600);
  csv += ',';
  csv += String(row.timers);
  csv += ',';
  csv += String(row.pomodoros);
  csv += ',';
  csv += String(row.extensions);
  csv += ',';
  csv += String(row.unconfirmed);
  csv += ',';
  const int32_t weekDay =
      row.day - daysIntoWeek(weekdayOfCivilDay(row.day), locale.weekStart);
  const time_t weekMidnight = static_cast<time_t>(static_cast<int64_t>(weekDay) * 86400);
  gmtime_r(&weekMidnight, &when);
  strftime(date, sizeof(date), "%Y-%m-%d", &when);
  csv += date;
  csv += ',';
  String notes;
  for (uint8_t i = 0; i < row.noteCount; ++i) {
    const String text = noteFor(row.noteSessions[i]);
    if (text.length() == 0) continue;
    if (notes.length()) notes += " | ";
    notes += text;
  }
  if (row.moreNotes) {
    if (notes.length()) notes += " | ";
    notes += "more notes in the full export";
  }
  if (notes.length()) csv += csvEscape(notes);
  csv += "\r\n";
  return csv;
}

namespace {
const char* const CHECKPOINT_NAMESPACE = "pomockpt";
const char* const CHECKPOINT_KEY = "open";
const char* const MARKS_SEEN_KEY = "seen";
}  // namespace

HistoryStore::MarksSeen HistoryStore::marksSeen() const {
  MarksSeen seen;
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, true)) return seen;
  const uint16_t packed = prefs.getUShort(MARKS_SEEN_KEY, 0);
  prefs.end();
  // Bounded rather than trusted: a count past the ladder would hide a dot
  // that should light.
  seen.hours = static_cast<uint8_t>(packed & 0xFF);
  seen.pomodoros = static_cast<uint8_t>(packed >> 8);
  if (seen.hours > HOUR_MARK_COUNT) seen.hours = HOUR_MARK_COUNT;
  if (seen.pomodoros > POMODORO_MARK_COUNT) seen.pomodoros = POMODORO_MARK_COUNT;
  return seen;
}

void HistoryStore::saveMarksSeen(const MarksSeen& seen) {
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, false)) return;
  prefs.putUShort(MARKS_SEEN_KEY,
                  static_cast<uint16_t>(seen.hours | (seen.pomodoros << 8)));
  prefs.end();
}

bool HistoryStore::saveCheckpoint(const TimerCheckpoint& checkpoint) {
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, false)) return false;
  const size_t written = prefs.putBytes(CHECKPOINT_KEY, &checkpoint, sizeof(checkpoint));
  prefs.end();
  return written == sizeof(checkpoint);
}

// One layout. Anything else in the key is not read.
bool HistoryStore::loadCheckpoint(TimerCheckpoint& checkpoint) {
  checkpoint = TimerCheckpoint{};
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, true)) return false;
  const size_t length = prefs.getBytesLength(CHECKPOINT_KEY);
  bool found = false;
  if (length == sizeof(TimerCheckpoint)) {
    found = prefs.getBytes(CHECKPOINT_KEY, &checkpoint, sizeof(checkpoint)) ==
            sizeof(checkpoint);
  }
  prefs.end();
  return found && checkpoint.magic == TIMER_CHECKPOINT_MAGIC &&
         checkpoint.focusSessionId != 0;
}

// The newest activity and session records, for the duplicate check at boot.
// The active file holds them unless it was sealed a moment ago, in which case
// the newest segment does. Bounded by one segment either way.
namespace {
struct NewestRecords {
  String activity;
  String session;
};
}  // namespace

void HistoryStore::clearCheckpoint() {
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, false)) return;
  if (prefs.isKey(CHECKPOINT_KEY)) prefs.remove(CHECKPOINT_KEY);
  prefs.end();
}

bool HistoryStore::recoverCheckpoint() {
  TimerCheckpoint checkpoint{};
  if (!loadCheckpoint(checkpoint)) return false;
  checkpoint.activityName[sizeof(checkpoint.activityName) - 1] = '\0';

  // Item 21 (D9). The checkpoint is rewritten after every finish so that it
  // no longer carries the timer just written - but that write can fail, and
  // so can the clear after a session ends. Either way the newest records on
  // flash already hold what this checkpoint describes, and writing it again
  // would put the same work in the history twice.
  NewestRecords newest;
  // Timers and sessions only. An amendment written from the browser while
  // the timer ran is not the newest timer, and comparing against it would
  // write the recovered one a second time.
  auto take = [&](const String& line) {
    const HistoryRecordKind kind = historyRecordKind(line.c_str());
    if (kind == HistoryRecordKind::Session) newest.session = line;
    else if (kind == HistoryRecordKind::Activity) newest.activity = line;
    return true;
  };
  readLines(activePath(), take);
  if (newest.activity.length() == 0 && newest.session.length() == 0) {
    const SegmentList list = segments();
    if (list.count) readLines(segmentPath(list.index[list.count - 1]), take);
  }
  if (newest.session.length() &&
      static_cast<uint32_t>(jsonIntField(newest.session, "sessionId")) ==
          checkpoint.focusSessionId) {
    Log.println("[history] checkpoint's session is already recorded; cleared");
    clearCheckpoint();
    return false;
  }
  bool timerRecorded = false;
  if (checkpoint.timerValid && newest.activity.length()) {
    timerRecorded = recoveredTimerAlreadyRecorded(
        checkpoint.focusSessionId, checkpoint.side,
        static_cast<int64_t>(checkpoint.timerStartTimestamp),
        checkpoint.trackedMs / 1000UL,
        static_cast<uint32_t>(jsonIntField(newest.activity, "sessionId")),
        static_cast<uint8_t>(jsonIntField(newest.activity, "side")),
        jsonIntField(newest.activity, "start"),
        static_cast<uint32_t>(jsonIntField(newest.activity, "duration")));
    if (timerRecorded) {
      Log.println("[history] checkpoint's timer is already recorded; not written again");
    }
  }

  if (checkpoint.timerValid && !timerRecorded && checkpoint.trackedMs >= 1000UL) {
    SessionRecord record{};
    record.focusSessionId = checkpoint.focusSessionId;
    record.id = checkpoint.side;
    strlcpy(record.activityName, checkpoint.activityName, sizeof(record.activityName));
    record.side = checkpoint.side;
    record.startTimestamp = checkpoint.timerStartTimestamp;
    record.endTimestamp = checkpoint.savedAt;
    record.durationSeconds = checkpoint.trackedMs / 1000UL;
    record.kind = checkpoint.kind;
    record.pomodoro = checkpoint.pomodoro;
    record.extension = checkpoint.extension;
    record.outcome = TimerOutcome::Interrupted;
    // The zone the timer was running in, from the checkpoint. Without one -
    // at boot the zone may not be installed yet (D5) - the line goes without
    // one rather than with a guess.
    record.offsetKnown = checkpoint.offsetKnown;
    record.utcOffsetMinutes = checkpoint.utcOffsetMinutes;
    record.offsetOmit = !checkpoint.offsetKnown;
    if (!append(record)) Log.println("[history] could not write the recovered timer");
  }
  FocusSessionRecord session{};
  session.id = checkpoint.focusSessionId;
  session.startTimestamp = checkpoint.focusStartTimestamp;
  session.endTimestamp = checkpoint.savedAt;
  session.durationSeconds = checkpoint.focusElapsedSeconds;
  session.automatic = true;
  session.offsetOmit = true;
  if (!appendFocusSession(session)) {
    Log.println("[history] could not write the recovered session");
  }
  clearCheckpoint();
  Log.printf("[history] recovered an open session id=%lu tracked=%lu s\n",
                static_cast<unsigned long>(checkpoint.focusSessionId),
                static_cast<unsigned long>(checkpoint.timerValid
                                               ? checkpoint.trackedMs / 1000UL
                                               : 0UL));
  return true;
}
