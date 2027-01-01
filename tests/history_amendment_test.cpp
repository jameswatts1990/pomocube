// Host tests for history record version 5: the amendment lines (exclude,
// restore, trim, note), the fold every figure reads through, and the import
// and export that have to carry them without moving a single line. Version 5
// is the only version read: a line of any other is in no figure, and the
// import refuses it. It is also 2.1.1's, so a later version is added beside it
// and never in its place; the last section reads 2.1.1's own files to hold
// every build to that.
//
// The store is simulated in memory with the same rules the cube's LittleFS
// files follow - println line endings, segments sealed at a size, the oldest
// deleted whole, readers that trim each line and skip any whose checksum
// fails - and driven through the very templates HistoryStore uses, so a rule
// that holds here is the rule the cube runs.

#include "../ESP32_S3_Pomodoro/CoreLogic.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {

std::string trimmed(const std::string& raw) {
  size_t a = 0, b = raw.size();
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
  };
  while (a < b && space(raw[a])) ++a;
  while (b > a && space(raw[b - 1])) --b;
  return raw.substr(a, b - a);
}

std::string seal(const std::string& payload) {
  char out[1200];
  const size_t length = historySeal(payload.c_str(), payload.size(), out, sizeof(out));
  assert(length > 0);
  return std::string(out, length);
}

// The shape HistoryStore::append writes.
std::string timerPayload(int version, uint32_t session, int side, const char* name,
                         int64_t start, int64_t end, uint32_t duration,
                         const char* kind = "work", const char* mode = "pomodoro",
                         const char* status = "completed") {
  char out[400];
  snprintf(out, sizeof(out),
           "{\"v\":%d,\"record\":\"activity\",\"sessionId\":%lu,\"activityId\":%d,"
           "\"name\":\"%s\",\"side\":%d,\"start\":%lld,\"tz\":60,\"end\":%lld,"
           "\"duration\":%lu,\"kind\":\"%s\",\"mode\":\"%s\",\"status\":\"%s\"}",
           version, static_cast<unsigned long>(session), side, name, side,
           static_cast<long long>(start), static_cast<long long>(end),
           static_cast<unsigned long>(duration), kind, mode, status);
  return out;
}

std::string sessionPayload(int version, uint32_t session, int64_t start, int64_t end,
                           uint32_t duration) {
  char out[300];
  snprintf(out, sizeof(out),
           "{\"v\":%d,\"record\":\"session\",\"sessionId\":%lu,\"start\":%lld,"
           "\"tz\":60,\"end\":%lld,\"duration\":%lu,\"status\":\"ended\"}",
           version, static_cast<unsigned long>(session), static_cast<long long>(start),
           static_cast<long long>(end), static_cast<unsigned long>(duration));
  return out;
}

// A place a line was found at, and the line.
struct Placed {
  uint16_t segment;
  uint32_t offset;
  std::string line;
};

struct SimStore {
  uint32_t segmentBytes = 600;
  std::map<uint16_t, std::string> sealed;
  std::string active;

  uint16_t activeIndex() const {
    return sealed.empty() ? 1 : static_cast<uint16_t>(sealed.rbegin()->first + 1);
  }

  // HistoryStore::appendPayload: seal, start on a fresh line even after a
  // torn one, println, then rotate.
  void appendSealed(const std::string& line) {
    if (!active.empty() && active.back() != '\n') active += "\r\n";
    active += line + "\r\n";
    if (active.size() >= segmentBytes) {
      sealed[activeIndex()] = active;
      active.clear();
    }
  }
  void append(const std::string& payload) { appendSealed(seal(payload)); }

  // Power fails part way through println.
  void appendTorn(const std::string& payload, size_t bytes) {
    const std::string line = seal(payload) + "\r\n";
    if (!active.empty() && active.back() != '\n') active += "\r\n";
    active += line.substr(0, bytes);
  }

  void trimOldest() { sealed.erase(sealed.begin()); }

  template <typename Visit>
  static bool readFile(const std::string& content, uint16_t index, Visit&& visit) {
    size_t p = 0;
    while (p < content.size()) {
      const size_t nl = content.find('\n', p);
      const size_t stop = nl == std::string::npos ? content.size() : nl;
      const std::string line = trimmed(content.substr(p, stop - p));
      const uint32_t offset = static_cast<uint32_t>(p);
      p = nl == std::string::npos ? content.size() : nl + 1;
      if (!historyLineValid(line.c_str(), line.size())) continue;
      if (!visit(line, line.c_str(), line.size(), index, offset)) return false;
    }
    return true;
  }

  // forEachLineAt.
  template <typename Visit>
  void walk(Visit&& visit) const {
    for (const auto& segment : sealed) {
      if (!readFile(segment.second, segment.first, visit)) return;
    }
    readFile(active, activeIndex(), visit);
  }

  std::vector<Placed> lines() const {
    std::vector<Placed> out;
    walk([&](const std::string& line, const char*, size_t, uint16_t segment,
             uint32_t offset) {
      out.push_back({segment, offset, line});
      return true;
    });
    return out;
  }

  const std::string* file(uint16_t index) const {
    if (index == activeIndex()) return &active;
    auto it = sealed.find(index);
    return it == sealed.end() ? nullptr : &it->second;
  }

  // The trimmed line at a place, as HistoryStore reads one by seek.
  bool lineAt(uint16_t index, uint32_t offset, std::string& out) const {
    const std::string* content = file(index);
    if (content == nullptr || offset >= content->size()) return false;
    const size_t nl = content->find('\n', offset);
    const size_t stop = nl == std::string::npos ? content->size() : nl;
    out = trimmed(content->substr(offset, stop - offset));
    return true;
  }

  // HistoryStore::amend: the target read by place and checked, the amendment
  // addressed from the file it is about to land in.
  bool amend(HistoryAmendment a, const Placed& target, const char* note = nullptr) {
    std::string line;
    if (!lineAt(target.segment, target.offset, line)) return false;
    a.offset = target.offset;
    uint32_t crc = 0;
    historyLineCrc(target.line.c_str(), target.line.size(), crc);
    a.target = crc;
    char payload[1200];
    const size_t length = prepareHistoryAmendment(a, note, line.c_str(), line.size(),
                                                  activeIndex(), target.segment,
                                                  payload, sizeof(payload));
    if (length == 0) return false;
    append(std::string(payload, length));
    return true;
  }

  // HistoryStore::repair, on the active file.
  void repair() {
    std::string out;
    RepairPadding padding;
    size_t p = 0;
    while (p < active.size()) {
      const size_t nl = active.find('\n', p);
      const size_t stop = nl == std::string::npos ? active.size() : nl + 1;
      const std::string raw = active.substr(p, stop - p);
      p = stop;
      const std::string line = trimmed(raw);
      if (!historyLineValid(line.c_str(), line.size())) {
        padding.damaged(static_cast<uint32_t>(raw.size()));
        continue;
      }
      const uint32_t pad = padding.beforeGoodLine();
      for (uint32_t i = 0; i < pad; ++i) out += historyFillerChar(pad, i);
      const bool last = p >= active.size();
      if (raw.size() == line.size() + 1 && !last) {
        out += line + "\n";
      } else {
        out += line + "\r\n";
        if (raw.size() > line.size() + 2) {
          padding.damaged(static_cast<uint32_t>(raw.size() - line.size() - 2));
        }
      }
    }
    active = out;
  }
};

HistoryAmendment kindOf(HistoryRecordKind kind) {
  HistoryAmendment a;
  a.kind = kind;
  return a;
}

std::string text(const char* line, const char* key) {
  char out[64];
  jsonFieldText(line, key, out, sizeof(out));
  return out;
}

struct Totals {
  uint64_t work = 0;
  uint64_t breaks = 0;
  uint32_t timers = 0;
  uint32_t sessions = 0;
  uint32_t trimmed = 0;
  std::map<int, uint64_t> side;
  uint64_t on(int which) const {
    auto it = side.find(which);
    return it == side.end() ? 0 : it->second;
  }
  bool operator==(const Totals& o) const {
    return work == o.work && breaks == o.breaks && timers == o.timers &&
           sessions == o.sessions && trimmed == o.trimmed && side == o.side;
  }
};

Totals fold(const SimStore& store, AmendmentIndex* keep = nullptr) {
  AmendmentIndex local;
  AmendmentIndex& index = keep ? *keep : local;
  auto walker = [&](auto&& visit) { store.walk(visit); };
  buildAmendmentIndex(walker, index);
  Totals totals;
  forEachFoldedRecord(walker, index, [&](const std::string& line, const FoldedRecord& r) {
    if (r.kind == HistoryRecordKind::Session) {
      ++totals.sessions;
      return true;
    }
    ++totals.timers;
    if (r.trimmed) ++totals.trimmed;
    if (text(line.c_str(), "kind") == "work") {
      totals.work += r.duration;
      totals.side[static_cast<int>(jsonFieldInt(line.c_str(), "side"))] += r.duration;
    } else {
      totals.breaks += r.duration;
    }
    return true;
  });
  return totals;
}

// The importer's file operations over an in-memory store.
struct SimImport {
  SimStore& store;
  uint16_t index = 1;
  std::string current;
  bool roomLeft = true;
  explicit SimImport(SimStore& s) : store(s) {}
  bool seal(uint16_t to) {
    store.sealed[index] = current;
    current.clear();
    index = to;
    return true;
  }
  bool pad(uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; ++i) current += historyFillerChar(bytes, i);
    return true;
  }
  bool room() { return roomLeft; }
  bool write(const char* line, size_t length) {
    current.append(line, length);
    current += "\r\n";
    return true;
  }
  bool readAt(uint16_t at, uint32_t offset, char* out, size_t size, size_t& length) {
    const std::string* content = at == index ? &current : nullptr;
    if (content == nullptr) {
      auto it = store.sealed.find(at);
      if (it == store.sealed.end()) return false;
      content = &it->second;
    }
    if (offset >= content->size()) return false;
    const size_t nl = content->find('\n', offset);
    const size_t stop = nl == std::string::npos ? content->size() : nl;
    const std::string line = trimmed(content->substr(offset, stop - offset));
    if (line.size() + 1 > size) return false;
    memcpy(out, line.c_str(), line.size() + 1);
    length = line.size();
    return true;
  }
  // HistoryStore::importFinish.
  void finish() {
    if (!current.empty()) store.sealed[index] = current;
    store.active.clear();
  }
};

constexpr uint16_t MAX_INDEX = 65535;
constexpr uint8_t MAX_JUMP = 64;

// The JSON export, as the browser receives it.
std::string exportJson(const SimStore& store) {
  std::string json = "[";
  bool first = true;
  exportHistoryObjects([&](auto&& visit) { store.walk(visit); },
                       [&](const char* object, size_t length, bool) {
                         if (!first) json += ",";
                         json.append(object, length);
                         first = false;
                         return true;
                       });
  return json + "]";
}

// Connectivity::importFeed then HistoryStore::importObject, byte by byte.
ImportCounts importJson(const std::string& json, SimStore& into, bool room = true) {
  const uint32_t segmentBytes = into.segmentBytes;
  into = SimStore{};
  into.segmentBytes = segmentBytes;
  SimImport ops(into);
  ops.roomLeft = room;
  ImportPlacement place;
  ImportCounts counts;
  JsonObjectFramer framer;
  std::string buffer;
  for (char c : json) {
    switch (framer.feed(c)) {
      case FrameStep::Skip:
        break;
      case FrameStep::Begin:
        buffer = c;
        break;
      case FrameStep::Inside:
        buffer += c;
        break;
      case FrameStep::End:
        buffer += c;
        importHistoryObject(place, counts, buffer.c_str(), buffer.size(), into.segmentBytes,
                            MAX_INDEX, MAX_JUMP, ops);
        buffer.clear();
        break;
    }
  }
  ops.finish();
  // HistoryStore::importFinish: nothing accepted, nothing kept - not even the
  // filler that held the refused lines' places.
  if (counts.accepted == 0) into.sealed.clear();
  return counts;
}

std::vector<std::string> recordLines(const SimStore& store) {
  std::vector<std::string> out;
  for (const Placed& p : store.lines()) out.push_back(p.line);
  return out;
}

Placed findLine(const SimStore& store, const char* needle, int nth = 0) {
  for (const Placed& p : store.lines()) {
    if (p.line.find(needle) != std::string::npos && nth-- == 0) return p;
  }
  assert(false && "line not found");
  return {};
}

// A file 2.1.1 wrote, from tests/compat/v2.1.1 beside this one.
std::string compatFile(const char* name) {
  std::string dir = __FILE__;
  dir = dir.substr(0, dir.find_last_of("/\\") + 1);
  std::ifstream in(dir + "compat/v2.1.1/" + name, std::ios::binary);
  assert(in && "a file from tests/compat/v2.1.1 is missing");
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A morning: two sessions, work on sides 1 and 2, a break between.
constexpr int64_t T0 = 1767254400;  // 1 Jan 2026 08:00 UTC.

void writeMorning(SimStore& store, int version = 5) {
  store.append(timerPayload(version, 11, 1, "Writing", T0, T0 + 1500, 1500));
  store.append(timerPayload(version, 11, 5, "Break", T0 + 1500, T0 + 1800, 300, "break"));
  store.append(timerPayload(version, 11, 2, "Client A", T0 + 1800, T0 + 5400, 3600,
                            "work", "open", "ended"));
  store.append(sessionPayload(version, 11, T0, T0 + 5400, 5400));
  store.append(timerPayload(version, 22, 1, "Writing", T0 + 7200, T0 + 8700, 1500));
  store.append(sessionPayload(version, 22, T0 + 7200, T0 + 8700, 1500));
}

}  // namespace

int main() {
  // ---- The checksum and the line -------------------------------------------
  {
    // The standard CRC-32 check value: the store's checksum is the ordinary one.
    assert(historyCrc32("123456789", 9) == 0xCBF43926UL);
    const std::string line = seal(timerPayload(5, 1, 1, "Deep work", T0, T0 + 60, 60));
    assert(historyLineValid(line.c_str(), line.size()));
    for (size_t i = 0; i < line.size(); ++i) {
      std::string altered = line;
      altered[i] = altered[i] == '7' ? '8' : '7';
      if (altered == line) continue;
      assert(!historyLineValid(altered.c_str(), altered.size()));
    }
    // The checksum it carries is the one it was sealed with.
    uint32_t crc = 0;
    assert(historyLineCrc(line.c_str(), line.size(), crc));
    const std::string payload = timerPayload(5, 1, 1, "Deep work", T0, T0 + 60, 60);
    assert(crc == historyCrc32(payload.c_str(), payload.size()));
    // A line cut short anywhere is not a line.
    for (size_t cut = 0; cut < line.size(); ++cut) {
      assert(!historyLineValid(line.c_str(), cut));
    }
  }

  // ---- Fields are read from keys, never from inside owner text -------------
  {
    // An activity name that spells a field. Escaped on the way in, both its
    // quotes follow a backslash, so it never reads as `"start":`; the reader
    // also takes a key only after '{' or ',', a second guard of its own.
    const std::string forged =
        seal(timerPayload(5, 1, 1, "x\\\",\\\"start\\\":99,\\\"duration\\\":99999,\\\"",
                          T0, T0 + 60, 60));
    assert(historyLineValid(forged.c_str(), forged.size()));
    assert(jsonFieldInt(forged.c_str(), "start") == T0);
    assert(jsonFieldInt(forged.c_str(), "duration") == 60);
    assert(historyRecordKind(forged.c_str()) == HistoryRecordKind::Activity);
  }

  // ---- Record kinds ----------------------------------------------------------
  {
    assert(historyRecordKind("{\"v\":5,\"record\":\"activity\"}") == HistoryRecordKind::Activity);
    assert(historyRecordKind("{\"v\":5,\"record\":\"session\"}") == HistoryRecordKind::Session);
    // Version 5 is the only one read (the clean cut, 1.6). An older line - a
    // version 1 timer with no "record", a version 4 one with it - or a line
    // with no version or no kind at all is in no figure.
    assert(historyRecordKind("{\"v\":1,\"name\":\"Old\"}") == HistoryRecordKind::Unknown);
    assert(historyRecordKind("{\"v\":4,\"record\":\"activity\"}") == HistoryRecordKind::Unknown);
    assert(historyRecordKind("{\"v\":4,\"record\":\"session\"}") == HistoryRecordKind::Unknown);
    assert(historyRecordKind("{\"record\":\"activity\"}") == HistoryRecordKind::Unknown);
    assert(historyRecordKind("{\"v\":5,\"name\":\"Old\"}") == HistoryRecordKind::Unknown);
    assert(historyRecordKind("{\"v\":5,\"record\":\"exclude\"}") == HistoryRecordKind::Exclude);
    assert(historyRecordKind("{\"v\":5,\"record\":\"restore\"}") == HistoryRecordKind::Restore);
    assert(historyRecordKind("{\"v\":5,\"record\":\"trim\"}") == HistoryRecordKind::Trim);
    assert(historyRecordKind("{\"v\":5,\"record\":\"note\"}") == HistoryRecordKind::Note);
    // A kind from newer firmware is in no figure, rather than read as a timer.
    assert(historyRecordKind("{\"v\":6,\"record\":\"reminder\"}") == HistoryRecordKind::Unknown);
    assert(!historyAmendmentKind(HistoryRecordKind::Unknown));
    // D2: no reminder kind in this release.
    assert(strcmp(historyRecordKindName(HistoryRecordKind::Unknown), "") == 0);
  }

  // ---- Amendment lines: format and parse agree, and every field is checked --
  {
    HistoryAmendment a = kindOf(HistoryRecordKind::Trim);
    a.segBack = 2;
    a.offset = 1234;
    a.target = 0xDEADBEEF;
    a.until = T0 + 600;
    char payload[400];
    const size_t length = formatHistoryAmendment(a, nullptr, payload, sizeof(payload));
    assert(length > 0);
    assert(strcmp(payload,
                  "{\"v\":5,\"record\":\"trim\",\"segBack\":2,\"offset\":1234,"
                  "\"target\":\"DEADBEEF\",\"until\":1767255000}") == 0);
    // None of the fields an older reader sums.
    for (const char* key : {"start", "end", "duration", "side", "kind"}) {
      assert(jsonFieldValue(payload, key) == nullptr);
    }
    HistoryAmendment back;
    assert(parseHistoryAmendment(payload, back));
    assert(back.kind == HistoryRecordKind::Trim && back.segBack == 2 &&
           back.offset == 1234 && back.target == 0xDEADBEEF && back.until == T0 + 600);
    // A trim of the end alone carries no start, so it is the line it always was.
    assert(back.from == 0);

    // A moved start is written after the end, and read back.
    a.from = T0 + 60;
    char moved[400];
    assert(formatHistoryAmendment(a, nullptr, moved, sizeof(moved)) > 0);
    assert(strcmp(moved,
                  "{\"v\":5,\"record\":\"trim\",\"segBack\":2,\"offset\":1234,"
                  "\"target\":\"DEADBEEF\",\"until\":1767255000,\"from\":1767254460}") == 0);
    assert(parseHistoryAmendment(moved, back) && back.from == T0 + 60 && back.until == T0 + 600);
    assert(!parseHistoryAmendment(
        "{\"v\":5,\"record\":\"trim\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\","
        "\"until\":5,\"from\":0}",
        back));

    const char* bad[] = {
        "{\"v\":5,\"record\":\"exclude\",\"offset\":1,\"target\":\"00000001\"}",
        "{\"v\":5,\"record\":\"exclude\",\"segBack\":-1,\"offset\":1,\"target\":\"00000001\"}",
        "{\"v\":5,\"record\":\"exclude\",\"segBack\":70000,\"offset\":1,\"target\":\"00000001\"}",
        "{\"v\":5,\"record\":\"exclude\",\"segBack\":0,\"target\":\"00000001\"}",
        "{\"v\":5,\"record\":\"exclude\",\"segBack\":0,\"offset\":1,\"target\":\"0001\"}",
        "{\"v\":5,\"record\":\"exclude\",\"segBack\":0,\"offset\":1,\"target\":\"0000000G\"}",
        "{\"v\":5,\"record\":\"trim\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\"}",
        "{\"v\":5,\"record\":\"trim\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\",\"until\":0}",
        "{\"v\":5,\"record\":\"note\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\",\"text\":\"x\"}",
        "{\"v\":5,\"record\":\"note\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\",\"sessionId\":3}",
        "{\"v\":5,\"record\":\"session\",\"segBack\":0,\"offset\":1,\"target\":\"00000001\"}",
    };
    for (const char* line : bad) {
      HistoryAmendment ignored;
      assert(!parseHistoryAmendment(line, ignored));
    }
    // A reminder kind cannot be formatted (D2).
    HistoryAmendment none = kindOf(HistoryRecordKind::Session);
    assert(formatHistoryAmendment(none, nullptr, payload, sizeof(payload)) == 0);
  }

  // ---- Notes: bounded, one line, and inert in the line ----------------------
  {
    char out[HISTORY_NOTE_MAX_BYTES + 1];
    assert(boundHistoryNote("  Call with\r\n\tthe  accountant  ", out, sizeof(out)) > 0);
    assert(strcmp(out, "Call with the accountant") == 0);
    // 140 characters, counted as characters: an accented letter is one.
    std::string accents;
    for (int i = 0; i < 200; ++i) accents += "\xC3\xA9";  // é
    boundHistoryNote(accents.c_str(), out, sizeof(out));
    assert(strlen(out) == 280);
    std::string plain(500, 'a');
    boundHistoryNote(plain.c_str(), out, sizeof(out));
    assert(strlen(out) == HISTORY_NOTE_MAX_CHARS);
    // Ill-formed bytes are dropped, never stored as half a character.
    boundHistoryNote("ok\xC3 \xFF\xED\xA0\x80 fine\xE2\x82", out, sizeof(out));
    assert(strcmp(out, "ok fine") == 0);
    // A small buffer is cut between characters.
    char small[6];
    boundHistoryNote("ab\xE2\x82\xAC\xE2\x82\xAC", small, sizeof(small));
    assert(strcmp(small, "ab\xE2\x82\xAC") == 0);

    // A note that tries to be structure is stored as text that cannot be.
    const char* hostile = "\",\"start\":5,\"duration\":9999,\"crc\":\"00000000\"} <b>&'\\";
    HistoryAmendment a = kindOf(HistoryRecordKind::Note);
    a.target = 1;
    a.offset = 10;
    a.sessionId = 77;
    char payload[1200];
    const size_t length = formatHistoryAmendment(a, hostile, payload, sizeof(payload));
    assert(length > 0);
    const char* textStart = strstr(payload, "\"text\":\"") + 8;
    assert(strchr(textStart, '"') == payload + length - 2);  // Only the closing quote.
    assert(strchr(textStart, '<') == nullptr && strchr(textStart, '\\') != nullptr);
    const std::string line = seal(std::string(payload, length));
    assert(historyLineValid(line.c_str(), line.size()));
    assert(jsonFieldValue(line.c_str(), "start") == nullptr);
    assert(jsonFieldValue(line.c_str(), "duration") == nullptr);
    char back[HISTORY_NOTE_MAX_BYTES + 1];
    historyNoteText(line.c_str(), back, sizeof(back));
    char expected[HISTORY_NOTE_MAX_BYTES + 1];
    boundHistoryNote(hostile, expected, sizeof(expected));
    assert(strcmp(back, expected) == 0);
    // The longest note still fits a line the importer accepts (1024 bytes).
    std::string worst(HISTORY_NOTE_MAX_CHARS, '"');
    a.sessionId = UINT32_MAX;
    a.segBack = 65535;
    a.offset = 0x7FFFFFFF;
    const size_t widest = formatHistoryAmendment(a, worst.c_str(), payload, sizeof(payload));
    assert(widest > 0 && widest + 17 < 1024);
  }

  // ---- Note helpers ----------------------------------------------------------
  {
    assert(!historyNoteHasText(nullptr));
    assert(!historyNoteHasText(""));
    assert(!historyNoteHasText(" \r\n\t "));
    assert(!historyNoteHasText("\xFF\xC3"));  // Nothing well formed.
    assert(historyNoteHasText("  a "));
    assert(historyNoteHasText("\xC3\xA9"));
    // Decoding stops at the field's closing quote, so it can read straight
    // from the line.
    char out[HISTORY_NOTE_MAX_BYTES + 1];
    decodeHistoryNote("a\\u0022b\",\"crc\":\"00000000\"}", out, sizeof(out));
    assert(strcmp(out, "a\"b") == 0);
    // Escapes this firmware never writes are not guessed at.
    decodeHistoryNote("caf\\u00e9 \\n ok", out, sizeof(out));
    assert(strcmp(out, "caf ok") == 0);
    // In place, the way decodeHistoryNote bounds what it decoded.
    char twice[] = "  one \t two  ";
    boundHistoryNote(twice, twice, sizeof(twice));
    assert(strcmp(twice, "one two") == 0);
    // An empty note clears: written with no text, read as no text.
    HistoryAmendment clear = kindOf(HistoryRecordKind::Note);
    clear.sessionId = 5;
    clear.target = 1;
    char payload[300];
    assert(formatHistoryAmendment(clear, "   ", payload, sizeof(payload)) > 0);
    HistoryAmendment parsed;
    assert(parseHistoryAmendment(payload, parsed) && !parsed.hasText);
  }

  // ---- Trim: earlier only ---------------------------------------------------
  {
    assert(trimAllowed(100, 200, 150));
    assert(trimAllowed(100, 200, 100));      // Down to nothing.
    assert(!trimAllowed(100, 200, 200));     // Not a change.
    assert(!trimAllowed(100, 200, 201));     // Later: never.
    assert(!trimAllowed(100, 200, 99));      // Before it began.
    assert(!trimAllowed(0, 0, 0));           // No clock, no end to move.
    // Tracked time after the new end is taken off whole.
    assert(trimmedSeconds(200, 100, 150) == 50);
    // A timer with pauses inside it: never more than was tracked.
    assert(trimmedSeconds(1000, 300, 900) == 200);
    assert(trimmedSeconds(1000, 300, 500) == 0);

    // Edit: either end, or both, inward only.
    assert(trimRangeAllowed(100, 200, 120, 200));   // A later start alone.
    assert(trimRangeAllowed(100, 200, 120, 180));   // Both ends.
    assert(trimRangeAllowed(100, 200, 150, 150));   // Down to nothing.
    assert(trimRangeAllowed(100, 200, 100, 150) == trimAllowed(100, 200, 150));
    assert(!trimRangeAllowed(100, 200, 100, 200));  // Not a change.
    assert(!trimRangeAllowed(100, 200, 99, 180));   // An earlier start: never.
    assert(!trimRangeAllowed(100, 200, 120, 201));  // A later end: never.
    assert(!trimRangeAllowed(100, 200, 160, 150));  // Start after end.
    assert(!trimRangeAllowed(0, 0, 0, 0));
    // Seconds cut from either end come off whole, never below nought.
    assert(rangeTrimmedSeconds(100, 200, 100, 120, 180) == 60);
    assert(rangeTrimmedSeconds(100, 200, 100, 100, 150) == trimmedSeconds(200, 100, 150));
    assert(rangeTrimmedSeconds(0, 1000, 300, 400, 900) == 0);
  }

  // ---- Each kind, on a store ------------------------------------------------
  {
    SimStore store;
    store.segmentBytes = 100000;
    writeMorning(store);
    const Totals before = fold(store);
    assert(before.work == 1500 + 3600 + 1500 && before.breaks == 300);
    assert(before.timers == 4 && before.sessions == 2);

    const Placed clientA = findLine(store, "Client A");
    const Placed firstSession = findLine(store, "\"record\":\"session\"");

    // Exclude: gone from every total.
    assert(store.amend(kindOf(HistoryRecordKind::Exclude), clientA));
    Totals t = fold(store);
    assert(t.work == 3000 && t.on(2) == 0 && t.timers == 3 && t.sessions == 2);

    // Restore: back as recorded.
    assert(store.amend(kindOf(HistoryRecordKind::Restore), clientA));
    assert(fold(store) == before);

    // Trim: forgot to stop it; it really ended forty minutes in.
    HistoryAmendment trim = kindOf(HistoryRecordKind::Trim);
    trim.until = T0 + 1800 + 2400;
    assert(store.amend(trim, clientA));
    t = fold(store);
    assert(t.on(2) == 2400 && t.trimmed == 1 && t.work == 1500 + 2400 + 1500);
    // A second, smaller trim replaces the first; the newest holds.
    trim.until = T0 + 1800 + 1200;
    assert(store.amend(trim, clientA));
    assert(fold(store).on(2) == 1200);
    // Later than recorded: refused when written...
    trim.until = T0 + 5400 + 60;
    assert(!store.amend(trim, clientA));
    trim.until = T0 + 5400;
    assert(!store.amend(trim, clientA));
    // ...and ignored when read, should one arrive by some other route.
    {
      SimStore forged = store;
      HistoryAmendment later = kindOf(HistoryRecordKind::Trim);
      later.until = T0 + 9000;
      later.offset = clientA.offset;
      historyLineCrc(clientA.line.c_str(), clientA.line.size(), later.target);
      char payload[300];
      forged.append(std::string(payload, formatHistoryAmendment(later, nullptr, payload,
                                                                 sizeof(payload))));
      // The forged trim replaced the earlier one, and is not honoured: the
      // timer reads as recorded, never longer.
      assert(fold(forged).on(2) == 3600);
    }

    // Edit: a start ten minutes late and an end forty minutes in keeps the
    // thirty between them.
    HistoryAmendment edit = kindOf(HistoryRecordKind::Trim);
    edit.from = T0 + 1800 + 600;
    edit.until = T0 + 1800 + 2400;
    assert(store.amend(edit, clientA));
    t = fold(store);
    assert(t.on(2) == 1800 && t.trimmed == 1);
    // The start alone, the end as recorded.
    edit.until = T0 + 5400;
    assert(store.amend(edit, clientA));
    assert(fold(store).on(2) == 3000);
    // Each edit states the whole range, so one that moves only the end puts
    // the start back as recorded.
    trim.until = T0 + 1800 + 1200;
    assert(store.amend(trim, clientA));
    assert(fold(store).on(2) == 1200);
    // An earlier start is refused when written, and ignored when read.
    edit.from = T0 + 1800 - 60;
    edit.until = T0 + 1800 + 1200;
    assert(!store.amend(edit, clientA));
    {
      SimStore forged = store;
      HistoryAmendment earlier = kindOf(HistoryRecordKind::Trim);
      earlier.from = T0 + 60;
      earlier.until = T0 + 1800 + 1200;
      earlier.offset = clientA.offset;
      historyLineCrc(clientA.line.c_str(), clientA.line.size(), earlier.target);
      char payload[300];
      forged.append(std::string(payload, formatHistoryAmendment(earlier, nullptr, payload,
                                                                 sizeof(payload))));
      assert(fold(forged).on(2) == 3600);
    }

    // Exclude a trimmed timer, then restore it: restore means as recorded.
    assert(store.amend(kindOf(HistoryRecordKind::Exclude), clientA));
    assert(fold(store).on(2) == 0);
    assert(store.amend(kindOf(HistoryRecordKind::Restore), clientA));
    assert(fold(store) == before);

    // Wrong targets are refused: a session cannot be excluded or trimmed, a
    // timer cannot carry a session note, and a stale checksum names nothing.
    assert(!store.amend(kindOf(HistoryRecordKind::Exclude), firstSession));
    trim.until = T0 + 60;
    assert(!store.amend(trim, firstSession));
    HistoryAmendment note = kindOf(HistoryRecordKind::Note);
    note.sessionId = 11;
    assert(!store.amend(note, clientA, "on a timer"));
    Placed stale = clientA;
    stale.line = findLine(store, "\"Writing\"").line;
    assert(!store.amend(kindOf(HistoryRecordKind::Exclude), stale));
    note.sessionId = 22;  // Not the session at that place.
    assert(!store.amend(note, firstSession, "wrong id"));

    // Note: on the session, newest wins, empty clears; totals never move.
    note.sessionId = 11;
    assert(store.amend(note, firstSession, "Quarterly figures"));
    AmendmentIndex index;
    assert(fold(store, &index) == before);
    const SessionNoteRef* ref = index.notes.find(11);
    assert(ref != nullptr && index.notes.find(22) == nullptr);
    std::string noteLine;
    assert(store.lineAt(ref->segment, ref->offset, noteLine));
    char words[HISTORY_NOTE_MAX_BYTES + 1];
    historyNoteText(noteLine.c_str(), words, sizeof(words));
    assert(strcmp(words, "Quarterly figures") == 0);
    assert(store.amend(note, firstSession, "Quarterly figures, sent"));
    fold(store, &index);
    assert(store.lineAt(index.notes.find(11)->segment, index.notes.find(11)->offset,
                        noteLine));
    historyNoteText(noteLine.c_str(), words, sizeof(words));
    assert(strcmp(words, "Quarterly figures, sent") == 0);
    assert(store.amend(note, firstSession, "   \r\n "));
    fold(store, &index);
    assert(index.notes.find(11) == nullptr && index.notes.count() == 0);

    // Every amendment is its own line; the originals are untouched.
    const std::vector<Placed> all = store.lines();
    assert(all[0].line == findLine(store, "\"Writing\"").line);
    assert(findLine(store, "Client A").line == clientA.line);
    assert(findLine(store, "Client A").offset == clientA.offset);
  }

  // ---- An amendment only ever names a line before it -------------------------
  {
    SimStore store;
    store.segmentBytes = 100000;
    writeMorning(store);
    const Totals before = fold(store);
    // Forged: an exclusion naming the place and checksum of the very next
    // record, written ahead of it.
    const std::string next = seal(timerPayload(5, 44, 2, "Later", T0 + 20000,
                                               T0 + 20600, 600));
    HistoryAmendment ahead = kindOf(HistoryRecordKind::Exclude);
    historyLineCrc(next.c_str(), next.size(), ahead.target);
    char payload[300];
    // The offset is part of the line whose length decides it: settle it.
    for (int pass = 0; pass < 3; ++pass) {
      const size_t length = formatHistoryAmendment(ahead, nullptr, payload, sizeof(payload));
      ahead.offset = static_cast<uint32_t>(store.active.size() +
                                           seal(std::string(payload, length)).size() + 2);
    }
    const std::string forged(payload, formatHistoryAmendment(ahead, nullptr, payload,
                                                             sizeof(payload)));
    store.append(forged);
    store.appendSealed(next);
    assert(findLine(store, "\"Later\"").offset == ahead.offset);
    // The record counts: a place at or after the amendment names nothing.
    assert(fold(store).on(2) == before.on(2) + 600);
  }

  // ---- Lines older than version 5 count for nothing --------------------------
  {
    // The cut formats a store written before it, so none should be there; one
    // that is, or a later firmware's version, is in no figure and never a
    // guess - while the version 5 lines around it count as ever.
    SimStore store;
    store.segmentBytes = 100000;
    writeMorning(store, 4);
    const Totals v4 = fold(store);
    assert(v4.work == 0 && v4.breaks == 0 && v4.timers == 0 && v4.sessions == 0);
    for (const Placed& p : store.lines()) {
      AmendmentIndex empty;
      FoldedRecord r;
      assert(!foldHistoryLine(p.line.c_str(), p.line.size(), p.segment, p.offset, empty, r));
    }
    store.append("{\"v\":1,\"name\":\"Old\",\"side\":3,\"start\":1700000000,"
                 "\"end\":1700000600,\"duration\":600,\"kind\":\"work\"}");
    writeMorning(store);
    const Totals t = fold(store);
    assert(t.work == 6600 && t.breaks == 300 && t.timers == 4 && t.sessions == 2);
    assert(t.on(3) == 0);
    // An unknown kind from newer firmware sits in the store and counts for
    // nothing.
    store.append("{\"v\":6,\"record\":\"reminder\",\"type\":\"water\",\"at\":1767260000}");
    assert(fold(store) == t);
  }

  // ---- A power cut mid-append -------------------------------------------------
  {
    SimStore base;
    base.segmentBytes = 100000;
    writeMorning(base);
    const Placed clientA = findLine(base, "Client A");
    const Totals before = fold(base);
    // The exclusion the power cut interrupts, at every byte it could stop on.
    HistoryAmendment exclude = kindOf(HistoryRecordKind::Exclude);
    exclude.offset = clientA.offset;
    historyLineCrc(clientA.line.c_str(), clientA.line.size(), exclude.target);
    char payload[300];
    const std::string excludeLine(
        payload, formatHistoryAmendment(exclude, nullptr, payload, sizeof(payload)));
    const size_t full = seal(excludeLine).size() + 2;
    for (size_t bytes = 1; bytes < full; ++bytes) {
      SimStore store = base;
      store.appendTorn(excludeLine, bytes);
      const bool landed = bytes >= full - 2;  // Only the line ending was lost.
      // Until the line is whole it is not an amendment: the timer counts.
      const Totals torn = fold(store);
      assert(landed ? torn.on(2) == 0 : torn == before);

      // Boot: repair drops a torn tail, which moves nothing before it.
      SimStore repaired = store;
      repaired.repair();
      assert(fold(repaired) == torn);
      assert(findLine(repaired, "Client A").offset == clientA.offset);
      // The owner tries again; it lands, at a place that is still right.
      assert(repaired.amend(kindOf(HistoryRecordKind::Exclude), clientA));
      assert(fold(repaired).on(2) == 0);
      assert(repaired.amend(kindOf(HistoryRecordKind::Restore), clientA));
      assert(fold(repaired) == before);

      // Repair could not run (a full store): the next line starts on a fresh
      // one rather than being welded to the torn bytes and lost with them.
      SimStore unrepaired = store;
      assert(unrepaired.amend(kindOf(HistoryRecordKind::Exclude), clientA));
      assert(fold(unrepaired).on(2) == 0);
    }

    // Damage in the middle of the active file - not a torn tail - is padded,
    // so the lines after it, and the amendments that name them, stay put.
    {
      SimStore store = base;
      const Placed second = findLine(store, "\"Writing\"", 1);
      assert(store.amend(kindOf(HistoryRecordKind::Exclude), second));
      const Totals amended = fold(store);
      // Flip a byte in the break line, ahead of both.
      const Placed breakLine = findLine(store, "\"Break\"");
      store.active[breakLine.offset + 20] ^= 0x01;
      const Totals damaged = fold(store);
      assert(damaged.breaks == 0 && damaged.side == amended.side);
      store.repair();
      assert(fold(store) == damaged);
      assert(findLine(store, "\"Writing\"", 1).offset == second.offset);
      // Repairing again finds nothing to do and changes nothing.
      const std::string once = store.active;
      store.repair();
      assert(store.active == once);
    }
  }

  // ---- Segments: amendments across them, and trimming ---------------------
  {
    SimStore store;
    store.segmentBytes = 700;
    for (int day = 0; day < 12; ++day) {
      writeMorning(store);
    }
    assert(store.sealed.size() >= 4);
    const Placed early = findLine(store, "Client A", 0);
    const Placed late = findLine(store, "Client A", 10);
    assert(store.amend(kindOf(HistoryRecordKind::Exclude), early));
    assert(store.amend(kindOf(HistoryRecordKind::Exclude), late));
    // At least one amendment reaches back across segments.
    bool across = false;
    for (const Placed& p : store.lines()) {
      HistoryAmendment a;
      if (parseHistoryAmendment(p.line.c_str(), a) && a.segBack > 0) across = true;
    }
    assert(across);
    Totals t = fold(store);
    assert(t.on(2) == 3600u * 10u);

    // The store trims the segment holding the early timer. The exclusion is
    // still on disk, in a later segment, and names nothing - not the line now
    // at the front of the store, nor anything else.
    while (store.sealed.begin()->first <= early.segment) store.trimOldest();
    AmendmentIndex index;
    t = fold(store, &index);
    assert(index.orphaned == 1);
    uint32_t clients = 0;
    for (const Placed& p : store.lines()) {
      if (p.line.find("Client A") != std::string::npos) ++clients;
    }
    assert(t.on(2) == 3600u * (clients - 1u));
    // dropBefore() does the same for an index kept across the trim.
    AmendmentIndex kept;
    SimStore untrimmed;
    untrimmed.segmentBytes = 700;
    for (int day = 0; day < 12; ++day) writeMorning(untrimmed);
    const Placed first = findLine(untrimmed, "Client A", 0);
    assert(untrimmed.amend(kindOf(HistoryRecordKind::Exclude), first));
    fold(untrimmed, &kept);
    assert(kept.effects.count() == 1);
    kept.dropBefore(static_cast<uint16_t>(first.segment + 1));
    assert(kept.effects.count() == 0);
  }

  // ---- Export and import ----------------------------------------------------
  {
    SimStore source;
    source.segmentBytes = 700;
    for (int day = 0; day < 10; ++day) writeMorning(source);
    // The oldest two segments have gone, so the source does not start at 1.
    source.trimOldest();
    source.trimOldest();
    const Placed a = findLine(source, "Client A", 1);
    const Placed b = findLine(source, "Client A", 6);
    const Placed s = findLine(source, "\"record\":\"session\"", 3);
    HistoryAmendment trim = kindOf(HistoryRecordKind::Trim);
    trim.until = jsonFieldInt(a.line.c_str(), "start") + 900;
    assert(source.amend(trim, a));
    assert(source.amend(kindOf(HistoryRecordKind::Exclude), b));
    HistoryAmendment note = kindOf(HistoryRecordKind::Note);
    note.sessionId = static_cast<uint32_t>(jsonFieldInt(s.line.c_str(), "sessionId"));
    assert(source.amend(note, s, "Invoice {#12}, \"draft\" <ok>"));
    // Some history after the amendments, so they sit mid-store.
    writeMorning(source);
    AmendmentIndex sourceIndex;
    const Totals sourceTotals = fold(source, &sourceIndex);
    assert(sourceTotals.trimmed == 1 && sourceIndex.notes.count() == 1);

    const std::string json = exportJson(source);
    SimStore restored;
    restored.segmentBytes = 700;
    const ImportCounts counts = importJson(json, restored);
    assert(!counts.full && counts.rejected == 0 && counts.unmatched == 0);
    assert(counts.accepted == source.lines().size());
    // Byte for byte: every record and every amendment, checksums included.
    assert(recordLines(restored) == recordLines(source));
    // Renumbered from 1, every offset kept.
    assert(restored.sealed.begin()->first == 1);
    const std::vector<Placed> from = source.lines(), to = restored.lines();
    const uint16_t shift = static_cast<uint16_t>(source.sealed.begin()->first - 1);
    for (size_t i = 0; i < from.size(); ++i) {
      assert(to[i].offset == from[i].offset);
      assert(to[i].segment + shift == from[i].segment);
    }
    // So every figure comes out the same, and the note reads the same.
    AmendmentIndex restoredIndex;
    assert(fold(restored, &restoredIndex) == sourceTotals);
    const SessionNoteRef* ref = restoredIndex.notes.find(note.sessionId);
    assert(ref != nullptr);
    std::string noteLine;
    assert(restored.lineAt(ref->segment, ref->offset, noteLine));
    char words[HISTORY_NOTE_MAX_BYTES + 1];
    historyNoteText(noteLine.c_str(), words, sizeof(words));
    assert(strcmp(words, "Invoice {#12}, \"draft\" <ok>") == 0);
    // And a second round trip is the first.
    SimStore again;
    again.segmentBytes = 700;
    importJson(exportJson(restored), again);
    assert(exportJson(again) == exportJson(restored));
    // The restored cube carries on recording, and amends what it imported.
    restored.append(timerPayload(5, 99, 3, "New cube", T0 + 99999, T0 + 100599, 600));
    assert(restored.amend(kindOf(HistoryRecordKind::Restore), findLine(restored, "Client A", 6)));
    assert(fold(restored).on(2) == sourceTotals.on(2) + 3600);
  }

  // ---- Import refuses an amendment whose target is not in the file ---------
  {
    SimStore source;
    source.segmentBytes = 700;
    for (int day = 0; day < 8; ++day) writeMorning(source);
    const Placed gone = findLine(source, "Client A", 0);
    const Placed kept = findLine(source, "Client A", 6);
    // From here everything stays in the active file, so lines follow the
    // refused amendment in its own segment and are named by later ones.
    source.segmentBytes = 100000;
    assert(source.amend(kindOf(HistoryRecordKind::Exclude), gone));
    assert(source.amend(kindOf(HistoryRecordKind::Exclude), kept));
    source.append(timerPayload(5, 77, 3, "After", T0 + 50000, T0 + 50600, 600));
    const Placed after = findLine(source, "\"After\"");
    HistoryAmendment cut = kindOf(HistoryRecordKind::Trim);
    cut.until = T0 + 50300;
    assert(source.amend(cut, after));
    const Placed orphan = findLine(source, "\"record\":\"exclude\"");
    assert(orphan.segment == after.segment && orphan.offset < after.offset);
    // The target's segment is trimmed; the amendment's own is not yet.
    while (source.sealed.begin()->first <= gone.segment) source.trimOldest();
    const Totals sourceTotals = fold(source);
    assert(sourceTotals.on(3) == 300 && sourceTotals.trimmed == 1);

    SimStore restored;
    restored.segmentBytes = 700;
    const ImportCounts counts = importJson(exportJson(source), restored);
    assert(counts.unmatched == 1 && counts.rejected == 0 && !counts.full);
    assert(findLine(restored, "\"After\"").offset == after.offset);
    // The refused line's place is held, so the amendment after it still finds
    // its own target, and every figure agrees with the source.
    assert(fold(restored) == sourceTotals);
    for (const Placed& p : restored.lines()) {
      HistoryAmendment a;
      if (!parseHistoryAmendment(p.line.c_str(), a)) continue;
      uint32_t keptCrc = 0, afterCrc = 0;
      historyLineCrc(kept.line.c_str(), kept.line.size(), keptCrc);
      historyLineCrc(after.line.c_str(), after.line.size(), afterCrc);
      assert(a.target == keptCrc || a.target == afterCrc);
    }

    // A file put together by hand: an amendment naming a timer that is not
    // there at all, or that is a session, is refused.
    SimStore one;
    one.segmentBytes = 100000;
    one.append(timerPayload(5, 1, 1, "Only", T0, T0 + 60, 60));
    one.append(sessionPayload(5, 1, T0, T0 + 60, 60));
    const Placed session = findLine(one, "\"record\":\"session\"");
    HistoryAmendment wrong = kindOf(HistoryRecordKind::Exclude);
    wrong.offset = session.offset;
    historyLineCrc(session.line.c_str(), session.line.size(), wrong.target);
    char payload[300];
    one.append(std::string(payload, formatHistoryAmendment(wrong, nullptr, payload,
                                                            sizeof(payload))));
    wrong.offset = 5;  // Inside a line.
    one.append(std::string(payload, formatHistoryAmendment(wrong, nullptr, payload,
                                                            sizeof(payload))));
    wrong.segBack = 9;  // A segment the file never had.
    one.append(std::string(payload, formatHistoryAmendment(wrong, nullptr, payload,
                                                            sizeof(payload))));
    SimStore landed;
    landed.segmentBytes = 100000;
    const ImportCounts refused = importJson(exportJson(one), landed);
    assert(refused.accepted == 2 && refused.unmatched == 3);
  }

  // ---- A line altered on the way round ---------------------------------------
  {
    SimStore source;
    source.segmentBytes = 100000;
    writeMorning(source);
    const Placed clientA = findLine(source, "Client A");
    assert(source.amend(kindOf(HistoryRecordKind::Exclude), clientA));
    std::string json = exportJson(source);
    // Same length: refused, its place held, and the amendment still lands.
    {
      std::string edited = json;
      const size_t at = edited.find("\"duration\":300");
      edited.replace(at, 14, "\"duration\":900");
      SimStore restored;
      const ImportCounts counts = importJson(edited, restored);
      assert(counts.rejected == 1 && counts.unmatched == 0);
      const Totals t = fold(restored);
      assert(t.breaks == 0 && t.on(2) == 0 && t.on(1) == 3000);
    }
    // A different length: the places after it are no longer the source's, so
    // the amendment is refused rather than folded into the wrong timer.
    {
      std::string edited = json;
      const size_t at = edited.find("\"duration\":300");
      edited.replace(at, 14, "\"duration\":3000");
      SimStore restored;
      const ImportCounts counts = importJson(edited, restored);
      assert(counts.rejected == 1 && counts.unmatched == 1);
      assert(fold(restored).on(2) == 3600);
    }
    // Markers that walk backwards or jump far are not followed.
    {
      ImportPlacement place;
      ImportPlacement::Step step = place.atMarker(5, 0, 700, MAX_INDEX, MAX_JUMP);
      assert(!step.full && step.sealTo == 0 && step.pad == 0 && place.source == 5);
      place.wrote(100);
      step = place.atMarker(5, 50, 700, MAX_INDEX, MAX_JUMP);  // Backwards.
      assert(step.sealTo == 0 && step.pad == 0 && place.lost == 1);
      step = place.atMarker(5, 5000000, 700, MAX_INDEX, MAX_JUMP);  // Far past a segment.
      assert(step.pad == 0 && place.lost == 2);
      step = place.atMarker(6, 0, 700, MAX_INDEX, MAX_JUMP);
      assert(step.sealTo == 2 && place.index == 2);
      step = place.atMarker(1000, 0, 700, MAX_INDEX, MAX_JUMP);  // Far jump: one on.
      assert(step.sealTo == 3 && place.lost == 3);
      step = place.atMarker(1001, 0, 700, 3, MAX_JUMP);  // No index left.
      assert(step.full);
    }
    // Only the exact marker shape is a marker.
    uint16_t seg = 0;
    uint32_t off = 0;
    assert(parseHistoryMarker("{\"seg\":3,\"offset\":120}", 22, seg, off) && seg == 3 &&
           off == 120);
    for (const char* m : {"{\"seg\":0,\"offset\":1}", "{\"seg\":3,\"offset\":-1}",
                          "{\"seg\":3, \"offset\":1}", "{\"seg\":03,\"offset\":1}",
                          "{\"seg\":3,\"offset\":1,\"x\":1}", "{\"seg\":70000,\"offset\":1}"}) {
      assert(!parseHistoryMarker(m, strlen(m), seg, off));
    }
  }

  // ---- Filler is held to the store's budget too ---------------------------
  {
    // A file of nothing but markers and refused lines, onto a store already
    // at its budget: it stops at once rather than padding the partition full.
    std::string json = "[{\"seg\":1,\"offset\":0}";
    for (int i = 2; i < 60; ++i) json += ",{\"seg\":" + std::to_string(i) + ",\"offset\":1300}";
    for (int i = 0; i < 200; ++i) json += ",{\"v\":5,\"crc\":\"00000000\"}";
    json += "]";
    SimStore restored;
    restored.segmentBytes = 700;
    const ImportCounts counts = importJson(json, restored, false);
    assert(counts.full && counts.accepted == 0);
    assert(restored.sealed.empty());
    // With room, an import that accepts nothing still leaves the store empty,
    // so a second attempt with a good file is not refused as "not empty".
    const ImportCounts none = importJson(json, restored, true);
    assert(none.accepted == 0 && none.rejected == 200);
    assert(restored.sealed.empty() && restored.active.empty());
  }

  // ---- Repair keeps a line that took more than its text and \r\n -----------
  {
    SimStore store;
    store.segmentBytes = 100000;
    writeMorning(store);
    // Torn after its \r: the next append's fresh-line guard adds \r\n, so
    // this line holds its text plus three bytes.
    const std::string torn = timerPayload(5, 55, 3, "Torn", T0 + 9000, T0 + 9600, 600);
    store.appendTorn(torn, seal(torn).size() + 1);
    store.append(timerPayload(5, 55, 4, "After", T0 + 9600, T0 + 9900, 300));
    const Placed after = findLine(store, "\"After\"");
    assert(store.amend(kindOf(HistoryRecordKind::Exclude), after));
    const Totals before = fold(store);
    assert(before.on(3) == 600 && before.on(4) == 0);
    // Damage earlier in the file, so repair has to rewrite it.
    store.active[findLine(store, "\"Break\"").offset + 20] ^= 0x01;
    store.repair();
    assert(findLine(store, "\"After\"").offset == after.offset);
    assert(fold(store).on(4) == 0 && fold(store).on(3) == 600);
  }

  // ---- An export with no markers is sealed by size; older records are refused
  {
    for (const int version : {5, 4}) {
      SimStore old;
      old.segmentBytes = 700;
      for (int day = 0; day < 6; ++day) writeMorning(old, version);
      // The lines alone, with no markers between them.
      std::string json = "[";
      bool first = true;
      for (const std::string& line : recordLines(old)) {
        if (!first) json += ",";
        json += line;
        first = false;
      }
      json += "]";
      SimStore restored;
      restored.segmentBytes = 700;
      const ImportCounts counts = importJson(json, restored);
      if (version == 4) {
        // Firmware before 1.0 wrote version 4: every record is refused, as a
        // damaged one would be, and nothing lands.
        assert(counts.accepted == 0 && counts.rejected == old.lines().size());
        assert(recordLines(restored).empty());
        continue;
      }
      assert(counts.accepted == old.lines().size() && counts.rejected == 0);
      assert(recordLines(restored) == recordLines(old));
      assert(fold(restored) == fold(old));
      // Sealed by size, as the cube's own rotation seals.
      for (const auto& segment : restored.sealed) {
        if (segment.first != restored.sealed.rbegin()->first) {
          assert(segment.second.size() >= 700);
        }
      }
    }
  }

  // ---- The daily summary names the notes of the sessions in each row -------
  {
    DaySummaryTable<4> table;
    std::vector<DaySummaryRow> out;
    auto emit = [&](const DaySummaryRow& row) { out.push_back(row); };
    table.add(10, 1, "A", 100, false, false, false, 7, emit);
    table.add(10, 1, "A", 100, false, false, false, 7, emit);   // Same session once.
    table.add(10, 1, "A", 100, false, false, false, 0, emit);   // No note.
    for (uint32_t id = 8; id < 12; ++id) table.add(10, 1, "A", 1, false, false, false, id, emit);
    table.flushAll(emit);
    assert(out.size() == 1 && out[0].noteCount == DaySummaryRow::NOTES);
    assert(out[0].noteSessions[0] == 7 && out[0].moreNotes);
  }

  // Notes survive the summary's late-day path: a day held back and slotted
  // in later keeps the notes its rows were given.
  {
    struct Share { int32_t day; uint32_t note; };
    const std::vector<Share> shares = {{10, 0}, {11, 0}, {12, 0}, {13, 0},
                                       {10, 42}, {14, 0}};
    DaySummaryWork<2, 4> work;
    std::vector<DaySummaryRow> rows;
    const uint8_t passes = buildDaySummary(
        work,
        [&](auto&& onShare) {
          for (const Share& s : shares) {
            onShare(DaySummaryShare{s.day, 1, "A", 60, false, false, false, s.note});
          }
        },
        [&](const DaySummaryRow& row) { rows.push_back(row); });
    assert(passes == 3);
    uint32_t dayTen = 0;
    for (const DaySummaryRow& row : rows) {
      if (row.day == 10) {
        ++dayTen;
        assert(row.workSeconds == 120 && row.noteCount == 1 && row.noteSessions[0] == 42);
      } else {
        assert(row.noteCount == 0);
      }
    }
    assert(dayTen == 1);
  }

  // ---- The page's place token (B11) ----------------------------------------
  {
    char token[40];
    assert(historyPlaceToken(3, 1024, 0x00ab12cdUL, token, sizeof(token)) > 0);
    assert(strcmp(token, "3.1024.00ab12cd") == 0);
    uint16_t seg = 0;
    uint32_t off = 0, crc = 0;
    assert(parseHistoryPlaceToken(token, seg, off, crc));
    assert(seg == 3 && off == 1024 && crc == 0x00ab12cdUL);
    assert(historyPlaceToken(65535, UINT32_MAX, UINT32_MAX, token, sizeof(token)) > 0);
    assert(parseHistoryPlaceToken(token, seg, off, crc));
    assert(seg == 65535 && off == UINT32_MAX && crc == UINT32_MAX);
    // Too small a buffer is no token rather than half of one.
    char tiny[6];
    assert(historyPlaceToken(3, 1024, 1, tiny, sizeof(tiny)) == 0 && tiny[0] == '\0');
    // Hostile or mangled tokens name nothing.
    const char* refused[] = {"", "0.0.00000000", "1.2.0000000", "1.2.000000000",
                             "1.2.0000000g", "65536.0.00000000", "1.4294967296.00000000",
                             "-1.2.00000000", "1..00000000", ".2.00000000", "1.2",
                             "1.2.00000000 ", " 1.2.00000000", "1.2.00000000&x=1",
                             "1.00000000002.00000000"};
    for (const char* text : refused) assert(!parseHistoryPlaceToken(text, seg, off, crc));
    assert(!parseHistoryPlaceToken(nullptr, seg, off, crc));
  }

  // ---- The clock an owner types into Trim end -------------------------------
  {
    uint8_t h = 0, m = 0;
    assert(parseClockInput("17:05", h, m) && h == 17 && m == 5);
    assert(parseClockInput("00:00:30", h, m) && h == 0 && m == 0);
    const char* refused[] = {"", "7:05", "24:00", "12:60", "12:05:60", "12:05pm",
                             "12-05", "12:05:", "1205"};
    for (const char* text : refused) assert(!parseClockInput(text, h, m));
    assert(!parseClockInput(nullptr, h, m));

    // T0 is 08:00 UTC; the timer was written an hour east, so 09:00 local.
    const int64_t start = T0, end = T0 + 9 * 3600;  // 09:00 to 18:00 local
    const int64_t localStart = start + 3600;
    int64_t until = 0;
    assert(trimUntilFromClock(start, end, localStart, 17, 0, until));
    assert(until == T0 + 8 * 3600);
    // The start itself is inside; the recorded end and anything later are not.
    assert(trimUntilFromClock(start, end, localStart, 9, 0, until) && until == start);
    assert(!trimUntilFromClock(start, end, localStart, 18, 0, until));
    assert(!trimUntilFromClock(start, end, localStart, 19, 0, until));
    // Before the start on its own day means tomorrow, which is past the end.
    assert(!trimUntilFromClock(start, end, localStart, 8, 59, until));
    // Left running overnight: 01:30 is the next morning, inside the timer.
    const int64_t lateStart = T0 + 13 * 3600;  // 22:00 local
    const int64_t lateEnd = lateStart + 10 * 3600;  // 08:00 local next day
    assert(trimUntilFromClock(lateStart, lateEnd, lateStart + 3600, 1, 30, until));
    assert(until == lateStart + 3 * 3600 + 30 * 60);
    assert(trimAllowed(lateStart, lateEnd, until));
    // A zone west of UTC reads the same way.
    const int64_t westLocal = start - 5 * 3600;  // 03:00 local
    assert(trimUntilFromClock(start, end, westLocal, 4, 0, until) && until == start + 3600);
    // No date, no trim.
    assert(!trimUntilFromClock(0, 60, 0, 0, 0, until));
    assert(!trimUntilFromClock(start, start, localStart, 9, 0, until));
  }

  // ---- The two clocks an owner types into Edit -------------------------------
  {
    // 09:00:20 to 18:00:40 local, an hour east of UTC: the form shows 09:00
    // and 18:00, and sending those back is no change at all.
    const int64_t start = T0 + 20, end = T0 + 9 * 3600 + 40;
    const int64_t localStart = start + 3600;
    int64_t from = 0, until = 0;
    assert(trimRangeFromClock(start, end, localStart, 9, 0, 18, 0, from, until) ==
           TrimClock::Unchanged);
    assert(from == start && until == end);
    // A field that was not sent leaves its end alone too.
    assert(trimRangeFromClock(start, end, localStart, 24, 0, 24, 0, from, until) ==
           TrimClock::Unchanged);
    // The end alone, as Trim end did.
    assert(trimRangeFromClock(start, end, localStart, 9, 0, 17, 0, from, until) ==
           TrimClock::Changed);
    assert(from == start && until == T0 + 8 * 3600);
    // The start alone: its minute exactly, the end untouched to the second.
    assert(trimRangeFromClock(start, end, localStart, 9, 30, 18, 0, from, until) ==
           TrimClock::Changed);
    assert(from == T0 + 1800 && until == end);
    // Both.
    assert(trimRangeFromClock(start, end, localStart, 10, 0, 12, 15, from, until) ==
           TrimClock::Changed);
    assert(from == T0 + 3600 && until == T0 + 3 * 3600 + 900);
    // Outward, or crossed: refused.
    assert(trimRangeFromClock(start, end, localStart, 8, 59, 18, 0, from, until) ==
           TrimClock::OutOfRange);
    assert(trimRangeFromClock(start, end, localStart, 9, 0, 19, 0, from, until) ==
           TrimClock::OutOfRange);
    assert(trimRangeFromClock(start, end, localStart, 13, 0, 12, 0, from, until) ==
           TrimClock::OutOfRange);
    // Overnight: 23:00 and 07:00 fall inside a timer from 22:00 to 08:00.
    const int64_t lateStart = T0 + 13 * 3600, lateEnd = lateStart + 10 * 3600;
    assert(trimRangeFromClock(lateStart, lateEnd, lateStart + 3600, 23, 0, 7, 0, from, until) ==
           TrimClock::Changed);
    assert(from == lateStart + 3600 && until == lateEnd - 3600);
    // No date, nothing to move.
    assert(trimRangeFromClock(0, 60, 0, 0, 0, 0, 1, from, until) == TrimClock::OutOfRange);
  }

  // ---------------------------------------------------------------------------
  // What 2.1.1 wrote (tests/compat/v2.1.1, never regenerated): its store as it
  // lies on flash after an update, and its export brought back by Import.
  // Every later build reads both to the same figures, amendments and note -
  // a history format that moves on still reads version 5 (PRODUCT_GUIDELINES.md,
  // Every format from 2.1.1 on is read).
  // ---------------------------------------------------------------------------
  {
    SimStore onFlash;
    onFlash.segmentBytes = 700;
    onFlash.sealed[1] = compatFile("history/h00001.jsonl");
    onFlash.sealed[2] = compatFile("history/h00002.jsonl");
    onFlash.sealed[3] = compatFile("history/h00003.jsonl");
    onFlash.active = compatFile("history/history.jsonl");
    AmendmentIndex index;
    const Totals totals = fold(onFlash, &index);
    // Twelve records across three sessions; one timer excluded, one excluded
    // and restored, one trimmed from an hour to forty minutes.
    assert(totals.timers == 8 && totals.sessions == 3 && totals.trimmed == 1);
    assert(totals.work == 11700 && totals.breaks == 300);
    assert(totals.on(1) == 4500 && totals.on(2) == 3600 && totals.on(3) == 2700 &&
           totals.on(4) == 900);
    const SessionNoteRef* ref = index.notes.find(11);
    assert(ref != nullptr && index.notes.count() == 1);
    std::string noteLine;
    assert(onFlash.lineAt(ref->segment, ref->offset, noteLine));
    char words[HISTORY_NOTE_MAX_BYTES + 1];
    historyNoteText(noteLine.c_str(), words, sizeof(words));
    assert(strcmp(words, "Drafted chapter two \xE2\x80\x94 \"nearly\" done") == 0);
    // The zones as written: a timer across each clock change, and one with
    // no zone at all.
    assert(findLine(onFlash, "\"activityId\":6,").line.find("\"tz\":0,") != std::string::npos);
    assert(findLine(onFlash, "\"activityId\":6,").line.find("\"tzEnd\":60,") != std::string::npos);
    assert(findLine(onFlash, "\"activityId\":9,").line.find("\"tz\"") == std::string::npos);

    // The export, into a store of the same segment size and into one of the
    // cube's own, which places every line differently.
    for (uint32_t segmentBytes : {700u, 48000u}) {
      SimStore imported;
      imported.segmentBytes = segmentBytes;
      const ImportCounts counts = importJson(compatFile("history-export.json"), imported);
      assert(counts.accepted == 17 && counts.rejected == 0 && counts.unmatched == 0);
      assert(!counts.full);
      AmendmentIndex importedIndex;
      assert(fold(imported, &importedIndex) == totals);
      const SessionNoteRef* importedNote = importedIndex.notes.find(11);
      assert(importedNote != nullptr);
      assert(imported.lineAt(importedNote->segment, importedNote->offset, noteLine));
      historyNoteText(noteLine.c_str(), words, sizeof(words));
      assert(strcmp(words, "Drafted chapter two \xE2\x80\x94 \"nearly\" done") == 0);
    }
  }

  printf("History amendment tests passed.\n");
  return 0;
}
