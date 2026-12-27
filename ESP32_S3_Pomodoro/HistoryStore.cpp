#include "HistoryStore.h"

#include <Preferences.h>

namespace {
constexpr const char* HISTORY_PATH = "/history.jsonl";
constexpr const char* TEMP_PATH = "/history.tmp";
// How far the last export reached, as a unix timestamp in decimal. Deliberately
// not named like a segment - segments() matches h#####.jsonl and nothing else,
// so this can never be walked as history or trimmed as a segment.
constexpr const char* EXPORT_MARK_PATH = "/exported";

// How large the active file grows before it is sealed and a fresh one started.
// This is the granularity of forgetting: a store at its limit drops one whole
// segment, so 48 KB against the 896 KB partition loses roughly six per cent of
// the history at a time. Larger segments forget in bigger and more noticeable
// steps; smaller ones multiply the files every read path has to open.
constexpr uint32_t SEGMENT_BYTES = 48UL * 1024UL;

// The share of the partition the store is kept below. What sits above it is not
// spare: the active file may grow by another SEGMENT_BYTES before the next
// rotation gets a chance to trim, and LittleFS needs free blocks of its own
// before it can write anything at all.
constexpr uint8_t TRIM_TARGET_PERCENT = 85;

// The highest segment number the store can hold - and it is the INDEX TYPE that
// decides it, not the five-digit name. The index is a uint16_t everywhere it
// travels: SegmentList::index[], segmentPath()'s parameter, and importIndex_.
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
//     never fire: ++importIndex_ would wrap 65535 to 0 and the import would
//     begin overwriting the segments it had just written.
//
// Written wide and narrowed under an assertion, so a value that does not fit is
// a compile error rather than another silent wrap.
constexpr uint32_t SEGMENT_INDEX_LIMIT = 65535;
static_assert(SEGMENT_INDEX_LIMIT <= UINT16_MAX,
              "the segment index is a uint16_t in SegmentList, segmentPath() "
              "and importIndex_; a limit above 65535 cannot be represented and "
              "would wrap onto an existing segment's name");
// A segment is about 230 records, so this is still some centuries of daily use -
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

String localTimeLabel(time_t timestamp) {
  if (timestamp <= 0) return "Time not synced";
  struct tm local{};
  localtime_r(&timestamp, &local);
  char buffer[24];
  strftime(buffer, sizeof(buffer), "%a %d %b, %H:%M", &local);
  return String(buffer);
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
    Serial.println("[history] LittleFS mount failed");
    return false;
  }
  // Recover a completed repair file if power failed between replacing files.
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

uint32_t HistoryStore::crc32(const String& text) {
  uint32_t crc = 0xFFFFFFFF;
  for (size_t i = 0; i < text.length(); ++i) {
    crc ^= static_cast<uint8_t>(text[i]);
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0U - (crc & 1U)));
    }
  }
  return ~crc;
}

bool HistoryStore::append(const SessionRecord& record) {
  String payload;
  payload.reserve(280);
  payload = "{\"v\":2,\"record\":\"activity\",\"sessionId\":";
  payload += String(record.focusSessionId);
  payload += ",\"activityId\":";
  payload += String(record.id);
  payload += ",\"name\":\"";
  payload += escapeJson(record.activityName);
  payload += "\",\"side\":";
  payload += String(record.side);
  payload += ",\"start\":";
  payload += int64Text(record.startTimestamp);
  payload += ",\"end\":";
  payload += int64Text(record.endTimestamp);
  payload += ",\"duration\":";
  payload += String(record.durationSeconds);
  payload += ",\"kind\":\"";
  payload += record.kind == SessionKind::Work ? "work" : "break";
  payload += "\",\"mode\":\"";
  payload += record.pomodoro ? "pomodoro" : "open";
  payload += "\",\"status\":\"";
  payload += record.completed ? "completed"
                              : (record.switched ? "switched" : "interrupted");
  payload += "\"}";
  return appendPayload(payload);
}

bool HistoryStore::appendFocusSession(const FocusSessionRecord& record) {
  String payload;
  payload.reserve(190);
  payload = "{\"v\":2,\"record\":\"session\",\"sessionId\":" +
            String(record.id);
  payload += ",\"start\":" + int64Text(record.startTimestamp);
  payload += ",\"end\":" + int64Text(record.endTimestamp);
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
  payload += ",\"crc\":\"" + String(hex) + "\"}";

  File file = LittleFS.open(HISTORY_PATH, FILE_APPEND);
  if (!file) return false;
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
    Serial.println("[history] could not seal the active segment");
    return;
  }
  File fresh = LittleFS.open(activePath(), FILE_WRITE);
  if (fresh) fresh.close();
  Serial.printf("[history] sealed segment %lu\n", static_cast<unsigned long>(next));

  const size_t total = LittleFS.totalBytes();
  if (total == 0) return;
  list = segments();
  uint8_t at = 0;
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
    if (!LittleFS.remove(segmentPath(oldest))) break;
    Serial.printf("[history] trimmed segment %u to make room\n",
                  static_cast<unsigned>(oldest));
    ++at;
  }
}

bool HistoryStore::validLine(const String& line) {
  const int marker = line.lastIndexOf(",\"crc\":\"");
  if (!line.startsWith("{") || !line.endsWith("}") || marker < 0) return false;
  const int valueStart = marker + 8;
  if (valueStart + 8 > static_cast<int>(line.length())) return false;
  const uint32_t expected = strtoul(line.substring(valueStart, valueStart + 8).c_str(), nullptr, 16);
  String original = line.substring(0, marker) + "}";
  return crc32(original) == expected;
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
  Serial.printf("[history] %lu damaged line(s), rewriting\n",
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
  bool ok = true;
  while (input.available()) {
    String line = input.readStringUntil('\n');
    line.trim();
    if (!validLine(line)) continue;
    if (output.println(line) != line.length() + 2) {
      ok = false;
      break;
    }
  }
  output.flush();
  ok = ok && output.getWriteError() == 0;
  input.close();
  output.close();
  if (!ok) {
    Serial.println("[history] repair could not be written, original kept");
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

uint32_t HistoryStore::recordsAfter(time_t since) const {
  uint32_t count = 0;
  forEachLine([&](const String& line) {
    // A record written while the clock was unset carries start 0 and cannot be
    // placed either side of the watermark. Counted as unexported, because the
    // alternative is quietly calling it safe to delete.
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    if (start == 0 || start > since) ++count;
    return true;
  });
  return count;
}

bool HistoryStore::markExported() {
  const time_t through = newestStart();
  if (through <= 0) return false;  // Nothing datable to record a watermark for.
  File file = LittleFS.open(EXPORT_MARK_PATH, FILE_WRITE);
  if (!file) return false;
  const String text = int64Text(through);
  const bool ok = file.print(text) == text.length();
  file.flush();
  file.close();
  return ok;
}

time_t HistoryStore::exportedThrough() const {
  File file = LittleFS.open(EXPORT_MARK_PATH, FILE_READ);
  if (!file) return 0;
  const String text = file.readStringUntil('\n');
  file.close();
  // Zero for anything unparseable, which reads as "never exported" - the safe
  // direction for a figure the delete form is about to reassure someone with.
  return static_cast<time_t>(strtoll(text.c_str(), nullptr, 10));
}

bool HistoryStore::isEmpty() const {
  if (segments().count) return false;
  return fileSize(activePath()) == 0;
}

bool HistoryStore::importBegin() {
  if (importing_) return false;
  if (!isEmpty()) return false;
  importResult_ = ImportResult{};
  importIndex_ = 1;
  importSegmentBytes_ = 0;
  importFile_ = LittleFS.open(segmentPath(importIndex_), FILE_WRITE);
  if (!importFile_) return false;
  importing_ = true;
  return true;
}

void HistoryStore::importObject(const String& object) {
  if (!importing_) return;
  // The exported CRC is the only thing standing between the store and whatever
  // the owner's spreadsheet did to the numbers on the way round, so it is
  // checked before anything reaches the filesystem.
  if (!validLine(object)) {
    ++importResult_.rejected;
    return;
  }
  if (importResult_.full) return;

  // Sealed at the same size the cube's own rotation uses, so an imported store
  // trims in the same steps a recorded one does.
  if (importSegmentBytes_ >= SEGMENT_BYTES) {
    importFile_.flush();
    importFile_.close();
    if (importIndex_ >= SEGMENT_INDEX_MAX) {
      importResult_.full = true;
      return;
    }
    ++importIndex_;
    importSegmentBytes_ = 0;
    importFile_ = LittleFS.open(segmentPath(importIndex_), FILE_WRITE);
    if (!importFile_) {
      importResult_.full = true;
      return;
    }
  }

  // Measured against the same budget the trim keeps, and refused rather than
  // trimmed. Trimming here would delete the beginning of the very history the
  // owner is in the middle of restoring.
  const size_t total = LittleFS.totalBytes();
  if (total == 0 ||
      static_cast<uint64_t>(LittleFS.usedBytes()) * 100ULL /
              static_cast<uint64_t>(total) > TRIM_TARGET_PERCENT) {
    importResult_.full = true;
    return;
  }

  const size_t written = importFile_.println(object);
  if (written != object.length() + 2) {
    importResult_.full = true;
    return;
  }
  importSegmentBytes_ += written;
  ++importResult_.accepted;
}

HistoryStore::ImportResult HistoryStore::importFinish() {
  if (!importing_) return ImportResult{};
  if (importFile_) {
    importFile_.flush();
    importFile_.close();
  }
  // A segment that took nothing is removed rather than left as an empty file
  // the segment list would still report and every read path would still open.
  if (importSegmentBytes_ == 0 && importIndex_ >= 1) {
    LittleFS.remove(segmentPath(importIndex_));
  }
  // The active file is what new work is appended to, and begin() guarantees it
  // exists. An import writes only segments, so it is recreated here rather than
  // left to the next append to notice.
  if (!LittleFS.exists(activePath())) {
    File active = LittleFS.open(activePath(), FILE_WRITE);
    if (active) active.close();
  }
  importing_ = false;
  importResult_.ok = importResult_.accepted > 0;
  Serial.printf("[history] imported %lu record(s), %lu refused%s\n",
                static_cast<unsigned long>(importResult_.accepted),
                static_cast<unsigned long>(importResult_.rejected),
                importResult_.full ? ", store full" : "");
  return importResult_;
}

bool HistoryStore::clear() {
  // An import in flight is abandoned first. Its open handle and half-filled
  // segment would otherwise outlive the files this is about to remove, and the
  // next chunk would write a record back into a store the owner just erased.
  if (importing_) {
    if (importFile_) importFile_.close();
    importing_ = false;
    importResult_ = ImportResult{};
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
  LittleFS.remove(HISTORY_PATH);
  File file = LittleFS.open(HISTORY_PATH, FILE_WRITE);
  if (!file) return false;
  file.close();
  // The store has room again, so the warning about losing records goes with the
  // records. Deliberately after the open succeeds: a clear that did not happen
  // must not clear the reason the owner was told to act.
  droppedRecords_ = 0;
  return true;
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
String HistoryStore::sessionsHtml(time_t since, uint16_t limit, bool openFirst) const {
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

  // A session is capped rather than truncated silently. Twenty rows is already
  // more than a day reads at a glance, and the whole list has to fit in one
  // String on a device with a few hundred kilobytes of heap - so the cap is
  // stated on the card, and the full record stays one export away.
  const uint16_t MAX_ROWS = 20;

  auto resetSession = [&](uint32_t sessionId) {
    currentSessionId = sessionId;
    workSeconds = breakSeconds = 0;
    completed = interrupted = openTimers = breakCount = 0;
    rows = "";
    rowCount = 0;
    for (uint8_t i = 0; i < 4; ++i) {
      activitySeconds[i] = 0;
      activityNames[i] = "";
    }
  };

  forEachLine([&](const String& line) {
    String recordType = jsonStringField(line, "record");
    if (recordType.length() == 0) recordType = "activity";
    const uint32_t sessionId = static_cast<uint32_t>(jsonIntField(line, "sessionId"));
    const uint64_t duration = static_cast<uint64_t>(jsonIntField(line, "duration"));
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));

    if (recordType == "activity" && sessionId != 0) {
      if (currentSessionId != sessionId) resetSession(sessionId);
      const String kind = jsonStringField(line, "kind");
      const String mode = jsonStringField(line, "mode");
      const String status = jsonStringField(line, "status");
      const bool isWork = kind == "work";
      const int side = static_cast<int>(jsonIntField(line, "side"));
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
      // Work only. Breaks are written with "mode":"pomodoro" too, because a
      // break is a countdown like any other, so without this guard a Pomodoro
      // and the break after it read as two completed Pomodoros.
      if (isWork && mode == "pomodoro") {
        if (status == "completed") ++completed;
        else ++interrupted;
      } else if (isWork) {
        ++openTimers;
      }

      if (rowCount < MAX_ROWS) {
        // What KIND of timer this was, which is the thing the disclosure exists
        // to answer. A duration alone cannot tell a Pomodoro that ran its
        // course from one that was stopped at the same minute.
        String badge, badgeClass;
        if (!isWork) {
          badge = "Break";
          badgeClass = "is-break";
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
        String when = "&mdash;";
        if (start > 0) {
          struct tm local{};
          localtime_r(&start, &local);
          char buffer[8];
          strftime(buffer, sizeof(buffer), "%H:%M", &local);
          when = buffer;
        }
        rows += "<li class='timer-row'><span class='timer-when'>" + when +
                "</span><span class='timer-what'>";
        // Side 5 is the break base and carries no activity colour of its own,
        // so a break takes the mint recovery register rather than a side accent.
        if (isWork && side >= 1 && side <= 4) {
          rows += "<i class='side-dot side-dot-" + String(side) + "' aria-hidden='true'></i>";
        } else {
          rows += "<i class='side-dot side-dot-break' aria-hidden='true'></i>";
        }
        rows += escapeHtml(isWork ? jsonStringField(line, "name") : String("Break")) +
                "</span><span class='timer-badge " + badgeClass + "'>" + badge +
                "</span><b>" + durationLabel(duration) + "</b></li>";
      }
      ++rowCount;
      return true;
    }

    // Records that close something, and so produce a card.
    if (since > 0 && start < since) {
      if (recordType == "session") resetSession(0);
      return true;
    }

    String card;
    if (recordType == "session") {
      if (currentSessionId != sessionId) resetSession(sessionId);
      const uint64_t idleSeconds = duration > workSeconds + breakSeconds
                                       ? duration - workSeconds - breakSeconds
                                       : 0;
      const String status = jsonStringField(line, "status");
      // <details> rather than a scripted toggle: it opens with no JavaScript at
      // all, it is a disclosure to a screen reader without any ARIA of its own,
      // and the browser's own find-in-page can open it to reveal a match.
      card = "<details class='session-card'><summary><div class='session-head'><div>"
             "<p class='eyebrow'>" +
             escapeHtml(localTimeLabel(start)) +
             "</p><h3>Focus session</h3></div><span class='status-pill'>" +
             (status == "auto-ended" ? String("Auto-ended") : String("Ended")) +
             "</span></div><strong class='session-total'>" + durationLabel(duration) +
             "</strong><span class='metric-note'>Total session time</span>";
      card += "<div class='session-split'><div><b>Work</b><strong>" + durationLabel(workSeconds) +
              "</strong></div><div><b>Break</b><strong>" + durationLabel(breakSeconds) +
              "</strong></div><div><b>Paused / idle</b><strong>" + durationLabel(idleSeconds) +
              "</strong></div></div>";
      // The shape of the session in one line, and it belongs on the CLOSED
      // card: it is what tells the owner whether opening this one is worth it.
      String shape;
      if (completed) shape = String(completed) + (completed == 1 ? " Pomodoro" : " Pomodoros");
      if (interrupted) {
        if (shape.length()) shape += " · ";
        shape += String(interrupted) + " stopped early";
      }
      if (openTimers) {
        if (shape.length()) shape += " · ";
        shape += String(openTimers) + (openTimers == 1 ? " open timer" : " open timers");
      }
      if (breakCount) {
        if (shape.length()) shape += " · ";
        shape += String(breakCount) + (breakCount == 1 ? " break" : " breaks");
      }
      if (!shape.length()) shape = "No timers recorded";
      card += "<p class='session-shape'>" + shape + "</p>";
      card += "<span class='session-more'>Timers</span></summary>"
              "<div class='session-detail'><p class='eyebrow'>By activity</p>";
      card += "<div class='session-breakdown'>";
      for (uint8_t i = 0; i < 4; ++i) {
        if (activitySeconds[i] == 0) continue;
        card += "<div class='breakdown-row'><span>" + escapeHtml(activityNames[i]) +
                "</span><b>" + durationLabel(activitySeconds[i]) + "</b></div>";
      }
      if (breakSeconds) {
        card += "<div class='breakdown-row'><span>Breaks</span><b>" +
                durationLabel(breakSeconds) + "</b></div>";
      }
      card += "</div>";
      if (rowCount) {
        card += "<p class='eyebrow'>Each timer</p><ol class='timer-list'>" + rows + "</ol>";
        if (rowCount > MAX_ROWS) {
          card += "<p class='muted timer-overflow'>The first " + String(MAX_ROWS) +
                  " of " + String(rowCount) +
                  " timers. Export the history for the rest.</p>";
        }
      }
      card += "</div></details>";
      resetSession(0);
    } else {
      // Schema-1 activity records predate parent sessions. Preserve them as
      // compact cards so upgrading never makes existing history disappear.
      card = "<article class='session-card legacy-session'><div class='session-head'><div><p class='eyebrow'>" +
             escapeHtml(localTimeLabel(start)) +
             "</p><h3>" + escapeHtml(jsonStringField(line, "name")) +
             "</h3></div><span class='status-pill'>Legacy</span></div><strong class='session-total'>" +
             durationLabel(duration) + "</strong><span class='metric-note'>Recorded before session grouping</span></article>";
    }
    cards[count % limit] = card;
    ++count;
    return true;
  });

  const uint16_t shown = count < limit ? count : limit;
  if (shown == 0) {
    return since > 0
               ? String("<div class='empty'>No session has closed today yet. The one "
                        "you are in appears here when it ends.</div>")
               : String("<div class='empty'>Your first ended session will appear here.</div>");
  }
  String html = "<div class='session-list'>";
  for (uint16_t i = 0; i < shown; ++i) {
    const int index = (count - 1 - i) % limit;
    String card = cards[index];
    // Newest first, and the newest is the one the owner came to read - so it is
    // the one that arrives open. Only ever the first, and only where the caller
    // asked for it: a page of twenty sessions all open is not a list.
    if (i == 0 && openFirst) card.replace("<details class=", "<details open class=");
    html += card;
  }
  return html + "</div>";
}

// Tracked work bucketed into calendar weeks or months.
//
// The buckets are laid out from the clock BEFORE the file is read, so a quiet
// week keeps its place and its label. Deriving them from the records instead
// would drop the quiet weeks and slide the remaining bars together, which reads
// as unbroken work rather than as the gap it was.
HistoryStore::FocusBuckets HistoryStore::focusBuckets(time_t now, bool monthly) const {
  FocusBuckets buckets;
  if (now <= 0) return buckets;

  const uint8_t wanted = monthly ? 6 : FocusBuckets::MAX_BUCKETS;
  time_t starts[FocusBuckets::MAX_BUCKETS] = {};

  struct tm cursor{};
  localtime_r(&now, &cursor);
  cursor.tm_hour = cursor.tm_min = cursor.tm_sec = 0;
  if (monthly) {
    cursor.tm_mday = 1;
  } else {
    // Monday-start weeks. tm_wday counts from Sunday, so a Sunday belongs to
    // the week that began six days ago rather than to the one starting
    // tomorrow - which is what subtracting tm_wday alone would say.
    cursor.tm_mday -= (cursor.tm_wday + 6) % 7;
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
    starts[i] = mktime(&bucket);
    strftime(buckets.labels[i], sizeof(buckets.labels[i]), monthly ? "%b" : "%d %b",
             &bucket);
    if (monthly) cursor.tm_mon -= 1;
    else cursor.tm_mday -= 7;
  }

  // Unreadable is not empty, so valid stays false if the store will not open.
  if (!LittleFS.exists(activePath())) return buckets;
  forEachLine([&](const String& line) {
    // Parent sessions carry wall time with pauses and idle inside it. Counting
    // them here would put minutes on the chart that were never tracked against
    // an activity, and would double every minute that was.
    if (jsonStringField(line, "record") == "session") return true;
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    if (start < starts[0]) return true;
    int index = -1;
    for (int i = buckets.count - 1; i >= 0; --i) {
      if (start >= starts[i]) {
        index = i;
        break;
      }
    }
    if (index < 0) return true;
    const uint32_t duration = static_cast<uint32_t>(jsonIntField(line, "duration"));
    if (jsonStringField(line, "kind") == "work") {
      const int side = static_cast<int>(jsonIntField(line, "side"));
      if (side < 1 || side > 4) return true;
      buckets.sideSeconds[index][side - 1] += duration;
      buckets.windowSideSeconds[side - 1] += duration;
    } else {
      buckets.breakSeconds[index] += duration;
      buckets.windowBreakSeconds += duration;
    }
    return true;
  });
  buckets.valid = true;
  return buckets;
}

String HistoryStore::dashboardHtml(time_t now, time_t dayStart) const {
  uint64_t today = 0, week = 0, month = 0, work = 0, breaks = 0;
  uint32_t todaySessions = 0, weekSessions = 0, monthSessions = 0;
  uint32_t completed = 0, interrupted = 0;
  forEachLine([&](const String& line) {
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    const uint32_t duration = jsonIntField(line, "duration");
    const String recordType = jsonStringField(line, "record");
    const bool parentSession = recordType == "session";
    const bool legacyActivity = recordType.length() == 0;
    if (parentSession || legacyActivity) {
      if (dayStart && start >= dayStart) {
        today += duration;
        if (parentSession) ++todaySessions;
      }
      if (now && start >= now - 7 * 86400) {
        week += duration;
        if (parentSession) ++weekSessions;
      }
      if (now && start >= now - 30 * 86400) {
        month += duration;
        if (parentSession) ++monthSessions;
      }
    }
    if (parentSession) return true;
    // Windowed to today like every other figure on this page. These four were
    // unbounded sums over the whole file, sitting in the same row as tiles
    // labelled "Past 7 days" and under a heading that reads "Today, at a
    // glance", so they were read as today's and were not. The store has no age
    // limit any more, so that sum would now be every session it still holds -
    // the same bug, growing.
    if (!dayStart || start < dayStart) return true;
    const bool isWork = jsonStringField(line, "kind") == "work";
    if (isWork) work += duration;
    else breaks += duration;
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
  String html = "<section class='hero-card'><div><p class='eyebrow'>Focused today</p>"
                "<strong class='hero-value'>" +
                String(static_cast<unsigned long>(work / 60)) +
                "<small>min</small></strong><span class='metric-note'>";
  if (todaySessions) {
    html += String(static_cast<unsigned long>(today / 60)) + " min across " +
            String(todaySessions) +
            (todaySessions == 1 ? " ended session, including pauses"
                                : " ended sessions, including pauses");
  } else {
    html += "No session closed yet today";
  }
  html += "</span></div><div class='hero-orb' aria-hidden='true'></div></section>";
  html += "<div class='metrics'>";
  html += "<article class='metric-card'><b>Past 7 days</b><strong class='metric-value'>" +
          String(week / 3600.0f, 1) + " h</strong><span class='metric-note'>" +
          String(weekSessions) + " sessions, including pauses</span></article>";
  html += "<article class='metric-card'><b>Past 30 days</b><strong class='metric-value'>" +
          String(month / 3600.0f, 1) + " h</strong><span class='metric-note'>" +
          String(monthSessions) + " sessions, including pauses</span></article>";
  html += "<article class='metric-card'><b>Work / recovery</b><strong class='metric-value'>" +
          String(static_cast<unsigned long>(work / 60)) + " / " +
          String(static_cast<unsigned long>(breaks / 60)) +
          " m</strong><span class='metric-note'>Today, focused minutes vs breaks</span></article>";
  html += "<article class='metric-card'><b>Pomodoros</b><strong class='metric-value'>" +
          String(completed) + " / " + String(interrupted) +
          "</strong><span class='metric-note'>Today, completed vs interrupted</span></article></div>";
  return html;
}

void HistoryStore::secondsForSidesSince(time_t since, uint32_t out[4]) const {
  if (out == nullptr) return;
  uint64_t totals[4] = {0, 0, 0, 0};
  forEachLine([&](const String& line) {
    const int64_t side = jsonIntField(line, "side");
    if (side < 1 || side > 4) return true;
    if (since > 0 && jsonIntField(line, "start") < since) return true;
    totals[side - 1] += jsonIntField(line, "duration");
    return true;
  });
  for (uint8_t i = 0; i < 4; ++i) {
    out[i] = totals[i] > UINT32_MAX ? UINT32_MAX
                                    : static_cast<uint32_t>(totals[i]);
  }
}

// One pass over the file, bucketed by the local date each record STARTED on -
// the same attribution the dashboard's "today" tile uses, so the cube and the
// browser cannot disagree about which day a late-evening timer belongs to.
//
// Only work records count. Parent session records carry wall time with pauses
// and idle inside it, and breaks are recovery, not focus: counting either here
// would put time on the glass that was never tracked against an activity.
HistoryStore::FocusSummary HistoryStore::focusSummary(time_t now) const {
  FocusSummary summary;
  if (now <= 0) return summary;

  struct tm local{};
  localtime_r(&now, &local);
  const int32_t today =
      civilDayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);

  // Indexed by days before today. Seconds rather than a "did anything happen"
  // flag, because the streak has a per-day floor to clear.
  //
  // Static, and cleared on entry: at a 400-day window this is 1.6 KB, which the
  // loop task's 8 KB stack should not be carrying underneath the String
  // allocations the scan below makes. Nothing here re-enters, so a single
  // shared buffer is safe.
  static uint32_t daySeconds[STREAK_WINDOW_DAYS];
  memset(daySeconds, 0, sizeof(daySeconds));

  forEachLine([&](const String& line) {
    if (jsonStringField(line, "record") == "session") return true;
    if (jsonStringField(line, "kind") != "work") return true;
    const time_t start = static_cast<time_t>(jsonIntField(line, "start"));
    if (start <= 0) return true;
    struct tm when{};
    localtime_r(&start, &when);
    const int32_t back =
        today - civilDayNumber(when.tm_year + 1900, when.tm_mon + 1, when.tm_mday);
    if (back < 0 || back >= static_cast<int32_t>(STREAK_WINDOW_DAYS)) return true;
    const int64_t duration = jsonIntField(line, "duration");
    if (duration <= 0) return true;
    daySeconds[back] += static_cast<uint32_t>(duration);
    return true;
  });

  summary.todaySeconds = daySeconds[0];
  summary.streakDays = streakLength(daySeconds, STREAK_WINDOW_DAYS);
  summary.weekDays = daysWithFocus(daySeconds, STREAK_WINDOW_DAYS);
  summary.valid = true;
  return summary;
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

// The three trailing columns are for people rather than programs: local wall
// time a spreadsheet reads as a date, and hours as a decimal an invoice can
// multiply. The epoch columns stay first and unchanged for anything already
// parsing them. An unset clock (timestamp 0) leaves the local columns empty
// rather than printing 1970.
String HistoryStore::csvHeader() {
  return "record_type,session_id,activity_id,activity_name,side,start_timestamp,"
         "end_timestamp,duration_seconds,kind,mode,status,start_local,end_local,"
         "duration_hours\r\n";
}

namespace {
void appendLocalTime(String& out, int64_t timestamp) {
  if (timestamp <= 0) return;
  const time_t t = static_cast<time_t>(timestamp);
  struct tm local {};
  localtime_r(&t, &local);
  char text[24];
  strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &local);
  out += text;
}
}  // namespace

String HistoryStore::jsonLineToCsv(const String& line) {
  if (!validLine(line)) return "";
  String type = jsonStringField(line, "record");
  if (type.length() == 0) type = "activity";
  String csv;
  csv.reserve(200);
  csv = type;
  csv += ',';
  csv += String(jsonIntField(line, "sessionId"));
  csv += ',';
  if (type == "activity") {
    const int64_t legacyId = jsonIntField(line, "id");
    csv += String(jsonIntField(line, "activityId", legacyId));
  }
  csv += ',';
  csv += csvEscape(jsonStringField(line, "name"));
  csv += ',';
  if (type == "activity") csv += String(jsonIntField(line, "side"));
  csv += ',';
  const int64_t start = jsonIntField(line, "start");
  const int64_t end = jsonIntField(line, "end");
  const int64_t duration = jsonIntField(line, "duration");
  csv += int64Text(start);
  csv += ',';
  csv += int64Text(end);
  csv += ',';
  csv += int64Text(duration);
  csv += ',';
  csv += jsonStringField(line, "kind");
  csv += ',';
  csv += jsonStringField(line, "mode");
  csv += ',';
  csv += jsonStringField(line, "status");
  csv += ',';
  appendLocalTime(csv, start);
  csv += ',';
  appendLocalTime(csv, end);
  csv += ',';
  csv += String(static_cast<double>(duration) / 3600.0, 2);
  csv += "\r\n";
  return csv;
}

namespace {
const char* const CHECKPOINT_NAMESPACE = "pomockpt";
const char* const CHECKPOINT_KEY = "open";
}  // namespace

bool HistoryStore::saveCheckpoint(const TimerCheckpoint& checkpoint) {
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, false)) return false;
  const size_t written = prefs.putBytes(CHECKPOINT_KEY, &checkpoint, sizeof(checkpoint));
  prefs.end();
  return written == sizeof(checkpoint);
}

bool HistoryStore::loadCheckpoint(TimerCheckpoint& checkpoint) {
  Preferences prefs;
  if (!prefs.begin(CHECKPOINT_NAMESPACE, true)) return false;
  const bool found = prefs.getBytesLength(CHECKPOINT_KEY) == sizeof(checkpoint) &&
                     prefs.getBytes(CHECKPOINT_KEY, &checkpoint, sizeof(checkpoint)) ==
                         sizeof(checkpoint);
  prefs.end();
  return found && checkpoint.magic == TIMER_CHECKPOINT_MAGIC &&
         checkpoint.focusSessionId != 0;
}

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
  if (checkpoint.timerValid && checkpoint.trackedMs >= 1000UL) {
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
    record.completed = false;
    if (!append(record)) Serial.println("[history] could not write the recovered timer");
  }
  FocusSessionRecord session{};
  session.id = checkpoint.focusSessionId;
  session.startTimestamp = checkpoint.focusStartTimestamp;
  session.endTimestamp = checkpoint.savedAt;
  session.durationSeconds = checkpoint.focusElapsedSeconds;
  session.automatic = true;
  if (!appendFocusSession(session)) {
    Serial.println("[history] could not write the recovered session");
  }
  clearCheckpoint();
  Serial.printf("[history] recovered an open session id=%lu tracked=%lu s\n",
                static_cast<unsigned long>(checkpoint.focusSessionId),
                static_cast<unsigned long>(checkpoint.timerValid
                                               ? checkpoint.trackedMs / 1000UL
                                               : 0UL));
  return true;
}
