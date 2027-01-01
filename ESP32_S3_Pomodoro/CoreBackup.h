#pragma once

// The settings backup: one JSON file of every setting the
// owner chose - sides, colours, targets, rest days, reminders, the glass, the
// clock - with the schema it was taken from. Device offers it for download and
// takes it back.
//
// What it never holds is what would let someone else into the cube or onto a
// network: the PIN, the setup password, the focus and control tokens and every
// Wi-Fi password. The networks themselves are left out with their passwords -
// a name with no password restored over one that has a password would cut the
// cube off - and so are calibration (a measurement of this board, not a choice)
// and offline mode (restoring it would switch off the radio the restore came
// in on). Each of those is kept as it is on the cube being restored.
//
// One list of fields, visitSettingsBackup(), drives both directions, so the
// writer and the reader cannot disagree about a key or a range. The reader is
// strict: every field must be present, of the right type and in the range the
// forms allow, or nothing is restored and the owner is told which field. A
// file from any schema back to POMO_CONFIG_OLDEST_SCHEMA - 2.1.1's - is read
// (PRODUCT_GUIDELINES.md, Every format from 2.1.1 on is read), so a field
// added later must be read only from files of its own schema on and left as
// the cube has it in an older one; tests/core_logic/compat_test.cpp restores
// 2.1.1's own file to prove it. A file from a newer firmware is refused.
// ConfigStore::validate() still has the last word once a file has passed, as
// it does after every form.
//
// Flat keys, one per line, rather than nested objects: the reader finds a key
// the way the history reader does, without building a tree on a heap that
// has to hold the page that asked for it.

// A backup is about 4 KB. Twice that leaves room for a file an owner has
// re-indented in an editor, and is still a single small allocation.
constexpr size_t SETTINGS_BACKUP_MAX_BYTES = 8192;

constexpr const char SETTINGS_BACKUP_KIND[] = "settings";

enum class BackupResult : uint8_t {
  Restored,
  // Not a Pomocube settings backup at all: no "pomocube":"settings".
  NotBackup,
  // A backup from another settings schema.
  WrongSchema,
  // A field missing, of the wrong type or out of range; the key is named.
  BadField,
  // Larger than SETTINGS_BACKUP_MAX_BYTES, or empty.
  TooLarge,
};

// ---- Finding a value --------------------------------------------------------
//
// The first `"key":` that is really a key: its opening quote follows '{' or ','
// once whitespace is skipped, so a pretty-printed file reads as well as the
// compact one. A quote inside a string value is escaped, so owner text cannot
// pass for a key. Returns the first byte of the value, past any whitespace.
inline bool backupSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline const char* backupFieldValue(const char* json, const char* key) {
  if (json == nullptr || key == nullptr) return nullptr;
  const size_t keyLength = strlen(key);
  for (const char* p = strchr(json, '"'); p != nullptr; p = strchr(p + 1, '"')) {
    const char* before = p;
    while (before > json && backupSpace(before[-1])) --before;
    if (before == json || (before[-1] != '{' && before[-1] != ',')) continue;
    if (strncmp(p + 1, key, keyLength) != 0 || p[1 + keyLength] != '"') continue;
    const char* value = p + 2 + keyLength;
    while (backupSpace(*value)) ++value;
    if (*value != ':') continue;
    ++value;
    while (backupSpace(*value)) ++value;
    return value;
  }
  return nullptr;
}

// A value ends at whitespace, a comma or the closing brace.
inline bool backupValueEnds(char c) { return c == ',' || c == '}' || backupSpace(c); }

// A whole unsigned number: no sign, no fraction, no exponent, at most
// 4294967295. Anything else is not the number the field holds.
inline bool backupReadUnsigned(const char* json, const char* key, uint32_t& out) {
  const char* p = backupFieldValue(json, key);
  if (p == nullptr || *p < '0' || *p > '9') return false;
  uint64_t value = 0;
  uint8_t digits = 0;
  while (*p >= '0' && *p <= '9') {
    value = value * 10 + static_cast<uint64_t>(*p - '0');
    if (++digits > 10 || value > 0xFFFFFFFFULL) return false;
    ++p;
  }
  if (!backupValueEnds(*p)) return false;
  out = static_cast<uint32_t>(value);
  return true;
}

inline bool backupReadBool(const char* json, const char* key, bool& out) {
  const char* p = backupFieldValue(json, key);
  if (p == nullptr) return false;
  if (strncmp(p, "true", 4) == 0 && backupValueEnds(p[4])) {
    out = true;
    return true;
  }
  if (strncmp(p, "false", 5) == 0 && backupValueEnds(p[5])) {
    out = false;
    return true;
  }
  return false;
}

inline void backupPutUtf8(uint32_t code, char* out, size_t& n, size_t size, bool& fits) {
  char bytes[4];
  size_t count = 0;
  if (code < 0x80) {
    bytes[count++] = static_cast<char>(code);
  } else if (code < 0x800) {
    bytes[count++] = static_cast<char>(0xC0 | (code >> 6));
    bytes[count++] = static_cast<char>(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    bytes[count++] = static_cast<char>(0xE0 | (code >> 12));
    bytes[count++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    bytes[count++] = static_cast<char>(0x80 | (code & 0x3F));
  } else {
    bytes[count++] = static_cast<char>(0xF0 | (code >> 18));
    bytes[count++] = static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    bytes[count++] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    bytes[count++] = static_cast<char>(0x80 | (code & 0x3F));
  }
  if (n + count >= size) {
    fits = false;
    return;
  }
  memcpy(out + n, bytes, count);
  n += count;
}

inline bool backupHex4(const char* p, uint32_t& out) {
  out = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    const char c = p[i];
    uint32_t digit;
    if (c >= '0' && c <= '9') digit = static_cast<uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f') digit = static_cast<uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') digit = static_cast<uint32_t>(c - 'A' + 10);
    else return false;
    out = (out << 4) | digit;
  }
  return true;
}

// A string value, unescaped, into out. False when it is absent, not a string,
// malformed, holds a control character or ill-formed UTF-8, or does not fit
// in size - 1 bytes: a name too long for the field is refused rather than cut,
// because a hand-edited file is the only way to make one.
inline bool backupReadText(const char* json, const char* key, char* out, size_t size) {
  if (out == nullptr || size == 0) return false;
  out[0] = '\0';
  const char* p = backupFieldValue(json, key);
  if (p == nullptr || *p != '"') return false;
  ++p;
  size_t n = 0;
  bool fits = true;
  while (*p && *p != '"') {
    uint32_t code;
    if (*p == '\\') {
      ++p;
      switch (*p) {
        case '"': code = '"'; break;
        case '\\': code = '\\'; break;
        case '/': code = '/'; break;
        case 'u': {
          if (!backupHex4(p + 1, code)) return false;
          p += 4;
          if (code >= 0xD800 && code <= 0xDBFF) {
            uint32_t low;
            if (p[1] != '\\' || p[2] != 'u' || !backupHex4(p + 3, low) ||
                low < 0xDC00 || low > 0xDFFF) {
              return false;
            }
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
            p += 6;
          } else if (code >= 0xDC00 && code <= 0xDFFF) {
            return false;
          }
          break;
        }
        // \b \f \n \r \t are control characters, which no field may hold.
        default: return false;
      }
      ++p;
      if (code < 0x20 || code == 0x7F) return false;
      backupPutUtf8(code, out, n, size, fits);
    } else {
      const uint8_t length = utf8SequenceLength(p, strlen(p));
      if (length == 0) return false;
      if (static_cast<uint8_t>(*p) < 0x20 || *p == 0x7F) return false;
      if (n + length >= size) {
        fits = false;
      } else {
        memcpy(out + n, p, length);
        n += length;
      }
      p += length;
    }
    if (!fits) return false;
  }
  if (*p != '"' || !backupValueEnds(p[1])) return false;
  out[n] = '\0';
  return true;
}

// ---- Writing ----------------------------------------------------------------
//
// emit(const char*) is called with each piece in order; the device gathers the
// pieces into chunks and sends them as they fill, so the whole file is never
// held at once.

// Owner text as a JSON string body: the quote, the backslash and any control
// byte escaped, every other byte (UTF-8 included) as it is.
template <typename Emit>
void backupEmitText(const char* text, Emit& emit) {
  char piece[48];
  size_t n = 0;
  for (const char* p = text; p && *p; ++p) {
    const uint8_t c = static_cast<uint8_t>(*p);
    if (n + 7 >= sizeof(piece)) {
      piece[n] = '\0';
      emit(piece);
      n = 0;
    }
    if (c == '"' || c == '\\') {
      piece[n++] = '\\';
      piece[n++] = static_cast<char>(c);
    } else if (c < 0x20 || c == 0x7F) {
      n += static_cast<size_t>(snprintf(piece + n, sizeof(piece) - n, "\\u%04x", c));
    } else {
      piece[n++] = static_cast<char>(c);
    }
  }
  piece[n] = '\0';
  emit(piece);
}

// What a backup's free text may hold. A name must have something in it; a
// timezone or webhook is plain printable ASCII with no space, as a POSIX zone
// or an http address is; the webhook may be empty, which is off.
enum class BackupText : uint8_t { Name, Ascii, AsciiOrEmpty };

template <typename Emit>
struct BackupWriter {
  Emit& emit;
  bool first = true;

  void key(const char* name) {
    emit(first ? "{\n  \"" : ",\n  \"");
    first = false;
    emit(name);
    emit("\": ");
  }
  void raw(const char* name, const char* value) {
    key(name);
    emit(value);
  }
  void unsignedValue(const char* name, uint32_t value) {
    char digits[12];
    snprintf(digits, sizeof(digits), "%lu", static_cast<unsigned long>(value));
    raw(name, digits);
  }
  void text(const char* name, const char* value) {
    key(name);
    emit("\"");
    backupEmitText(value, emit);
    emit("\"");
  }

  // The visitor interface visitSettingsBackup() calls.
  template <typename T>
  void number(const char* name, T& field, uint32_t, uint32_t, bool = false) {
    unsignedValue(name, static_cast<uint32_t>(field));
  }
  void choice(const char* name, uint8_t& field, const uint8_t*, uint8_t) {
    unsignedValue(name, field);
  }
  template <typename T>
  void mask(const char* name, T& field, uint32_t) {
    unsignedValue(name, static_cast<uint32_t>(field));
  }
  void flag(const char* name, bool& field) { raw(name, field ? "true" : "false"); }
  template <typename T>
  void flagBit(const char* name, T& field, uint32_t bitValue, bool setMeansOff) {
    const bool on = ((field & bitValue) != 0) != setMeansOff;
    raw(name, on ? "true" : "false");
  }
  void colour(const char* name, uint16_t& field) {
    char hex[16];
    snprintf(hex, sizeof(hex), "\"#%06lx\"",
             static_cast<unsigned long>(rgb565ToHex24(field)));
    raw(name, hex);
  }
  void string(const char* name, char* field, size_t, BackupText) { text(name, field); }
};

// ---- Reading ----------------------------------------------------------------

inline bool backupTextAllowed(const char* text, BackupText kind) {
  if (kind == BackupText::Name) {
    // Something other than spaces: a blank name would be put back as "Side N".
    for (const char* p = text; *p; ++p) {
      if (*p != ' ') return true;
    }
    return false;
  }
  if (text[0] == '\0') return kind == BackupText::AsciiOrEmpty;
  for (const char* p = text; *p; ++p) {
    if (*p <= ' ' || *p > '~') return false;
  }
  return true;
}

struct BackupReader {
  const char* json;
  bool ok = true;
  // The first field that failed, for the owner.
  char failed[40] = "";

  bool fail(const char* name) {
    if (ok) {
      ok = false;
      snprintf(failed, sizeof(failed), "%s", name);
    }
    return false;
  }

  // zeroAllowed: 0 is the field's "off", outside [low, high] but valid.
  template <typename T>
  void number(const char* name, T& field, uint32_t low, uint32_t high,
              bool zeroAllowed = false) {
    if (!ok) return;
    uint32_t value = 0;
    if (!backupReadUnsigned(json, name, value)) return void(fail(name));
    if (!(zeroAllowed && value == 0) && (value < low || value > high)) {
      return void(fail(name));
    }
    field = static_cast<T>(value);
  }
  void choice(const char* name, uint8_t& field, const uint8_t* allowed, uint8_t count) {
    if (!ok) return;
    uint32_t value = 0;
    if (!backupReadUnsigned(json, name, value)) return void(fail(name));
    for (uint8_t i = 0; i < count; ++i) {
      if (allowed[i] == value) {
        field = static_cast<uint8_t>(value);
        return;
      }
    }
    fail(name);
  }
  template <typename T>
  void mask(const char* name, T& field, uint32_t known) {
    if (!ok) return;
    uint32_t value = 0;
    if (!backupReadUnsigned(json, name, value) || (value & ~known) != 0) {
      return void(fail(name));
    }
    field = static_cast<T>(value);
  }
  void flag(const char* name, bool& field) {
    if (!ok) return;
    bool value = false;
    if (!backupReadBool(json, name, value)) return void(fail(name));
    field = value;
  }
  template <typename T>
  void flagBit(const char* name, T& field, uint32_t bitValue, bool setMeansOff) {
    if (!ok) return;
    bool on = false;
    if (!backupReadBool(json, name, on)) return void(fail(name));
    if (on != setMeansOff) {
      field = static_cast<T>(field | bitValue);
    } else {
      field = static_cast<T>(field & ~bitValue);
    }
  }
  void colour(const char* name, uint16_t& field) {
    if (!ok) return;
    char text[8];
    if (!backupReadText(json, name, text, sizeof(text)) || text[0] != '#' ||
        strlen(text) != 7) {
      return void(fail(name));
    }
    uint32_t value = 0;
    for (uint8_t i = 1; i < 7; ++i) {
      const char c = text[i];
      uint32_t digit;
      if (c >= '0' && c <= '9') digit = static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f') digit = static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') digit = static_cast<uint32_t>(c - 'A' + 10);
      else return void(fail(name));
      value = (value << 4) | digit;
    }
    field = hex24ToRgb565(value);
  }
  void string(const char* name, char* field, size_t size, BackupText kind) {
    if (!ok) return;
    char text[160];
    if (size > sizeof(text) || !backupReadText(json, name, text, size) ||
        !backupTextAllowed(text, kind)) {
      return void(fail(name));
    }
    memcpy(field, text, strlen(text) + 1);
  }
};

// ---- The fields -------------------------------------------------------------
//
// Every key, its range and its order in the file. Ranges are the forms' and
// ConfigStore::validate()'s; where one field's range depends on another's
// (the screen-off and sleep delays), settingsBackupConsistent() checks the
// pair once both are read.
template <typename Visitor>
void visitSettingsBackup(Visitor& v, DeviceConfig& c) {
  char key[40];
  for (uint8_t i = 0; i < 4; ++i) {
    ActivityConfig& a = c.activities[i];
    const unsigned side = i + 1U;
    const uint32_t sideMask = 1UL << i;
    snprintf(key, sizeof(key), "side%uName", side);
    v.string(key, a.name, sizeof(a.name), BackupText::Name);
    snprintf(key, sizeof(key), "side%uColour", side);
    v.colour(key, a.colour);
    snprintf(key, sizeof(key), "side%uEnabled", side);
    v.flag(key, a.enabled);
    snprintf(key, sizeof(key), "side%uPomodoro", side);
    v.flag(key, a.pomodoro);
    snprintf(key, sizeof(key), "side%uWorkMinutes", side);
    v.number(key, a.workMinutes, 1, 240);
    snprintf(key, sizeof(key), "side%uBreakMinutes", side);
    v.number(key, a.breakMinutes, 1, 120);
    snprintf(key, sizeof(key), "side%uGentleStart", side);
    v.flagBit(key, c.gentleStartMask, sideMask, false);
    snprintf(key, sizeof(key), "side%uDailyTargetOn", side);
    v.flagBit(key, c.dailyTargetOffMask, sideMask, true);
    snprintf(key, sizeof(key), "side%uDailyTargetMinutes", side);
    v.number(key, a.dailyTargetMinutes, 1, 1440);
    snprintf(key, sizeof(key), "side%uWeeklyTargetOn", side);
    v.flagBit(key, c.ext.weeklyTargetOnMask, sideMask, false);
    snprintf(key, sizeof(key), "side%uWeeklyTargetMinutes", side);
    v.number(key, c.ext.weeklyTargetMinutes[i], WEEKLY_TARGET_MIN_MINUTES,
             WEEKLY_TARGET_MAX_MINUTES);
  }
  for (uint8_t i = 0; i < 4; ++i) {
    snprintf(key, sizeof(key), "breakPreset%uMinutes", i + 1U);
    v.number(key, c.breakPresets[i], 1, 240);
  }
  v.number("longBreakEvery", c.longBreakEvery, 2, 8, true);
  v.number("longBreakMinutes", c.longBreakMinutes, 5, 60);
  // Bit 0 is Monday, as restDayMask stores it (CoreSettings.h).
  v.mask("restDays", c.ext.restDayMask, REST_DAY_MASK_ALL);

  v.number("provisionalSeconds", c.provisionalSeconds, 2, 60);
  v.number("stableOrientationMs", c.stableOrientationMs, 300, 5000);
  static const uint8_t SWITCH_WAITS[] = {0, 10, 30, SWITCH_WAIT_NEVER};
  v.choice("switchWaitSeconds", c.switchWaitSeconds, SWITCH_WAITS, 4);
  v.number("resumeWindowSeconds", c.resumeWindowSeconds, 30, 1800);
  v.number("sessionTimeoutMinutes", c.sessionInactivityMinutes, 5, 1440);
  v.number("idleGuardMinutes", c.idleGuardMinutes, IDLE_GUARD_MIN_MINUTES,
           IDLE_GUARD_MAX_MINUTES, true);
  v.number("hyperfocusMinutes", c.hyperfocusMinutes, 30, 480, true);

  v.number("activeBrightness", c.activeBrightness, 10, 255);
  v.number("standbyBrightness", c.standbyBrightness, 1, 50);
  v.number("timerBrightness", c.timerBrightness, 1, 50);
  v.number("timerLevel", c.timerLevel, TIMER_LEVEL_DIM, TIMER_LEVEL_FULL);
  v.number("timerDimAfterSeconds", c.timerDimAfterSeconds, 15, 900);
  v.number("dimAfterSeconds", c.dimAfterSeconds, 60, 86400);
  v.number("screenOffAfterSeconds", c.screenOffAfterSeconds, 60, 86400, true);
  v.flag("deepSleep", c.deepSleepEnabled);
  v.number("deepSleepAfterSeconds", c.deepSleepAfterSeconds, 60, 604800);
  v.flag("travelQuiet", c.ext.travelQuiet);
  v.flag("largerText", c.ext.largerText);
  v.number("appearance", c.ext.appearanceMode, APPEARANCE_LIGHT, APPEARANCE_FOLLOW_TIME);
  v.number("lightFromMinute", c.ext.lightFromMinute, 0, MINUTES_PER_DAY - 1);
  v.number("darkFromMinute", c.ext.darkFromMinute, 0, MINUTES_PER_DAY - 1);
  v.flag("nightBrightness", c.ext.nightBrightnessEnabled);
  v.number("nightScalePercent", c.ext.nightScalePercent, NIGHT_SCALE_MIN_PERCENT,
           NIGHT_SCALE_MAX_PERCENT);
  v.number("nightStartMinute", c.ext.nightStartMinute, 0, MINUTES_PER_DAY - 1);
  v.number("nightEndMinute", c.ext.nightEndMinute, 0, MINUTES_PER_DAY - 1);
  v.mask("buddyFlags", c.buddyFlags, BUDDY_FLAGS_KNOWN);

  v.flag("insistentFinish", c.ext.insistentFinish);
  v.flag("quietHours", c.ext.quietHoursEnabled);
  v.number("quietStartMinute", c.ext.quietStartMinute, 0, MINUTES_PER_DAY - 1);
  v.number("quietEndMinute", c.ext.quietEndMinute, 0, MINUTES_PER_DAY - 1);

  v.flag("reminders", c.lifeSupportEnabled);
  static const char* const REMINDER_KEYS[LIFE_SUPPORT_KINDS] = {
      "reminderStretch", "reminderHydration", "reminderScreen", "reminderManual"};
  for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
    snprintf(key, sizeof(key), "%sOn", REMINDER_KEYS[i]);
    v.flag(key, c.lifeSupport[i].enabled);
    // The manual reminder's zero is its "no interval yet"; the three fixed
    // ones are switched off by their own switch, never by a zero.
    snprintf(key, sizeof(key), "%sMinutes", REMINDER_KEYS[i]);
    v.number(key, c.lifeSupport[i].intervalMinutes, 1, LIFE_SUPPORT_MAX_MINUTES,
             i == lifeSupportIndex(LifeSupportKind::Manual));
  }
  v.string("reminderManualName", c.manualLifeSupportName,
           sizeof(c.manualLifeSupportName), BackupText::Name);
  v.colour("reminderManualColour", c.manualLifeSupportColour);
  v.number("reminderShowSeconds", c.lifeSupportShowSeconds, LIFE_SHOW_MIN_SECONDS,
           LIFE_SHOW_MAX_SECONDS);
  v.number("screenBreakShowSeconds", c.ext.screenBreakShowSeconds,
           LIFE_SHOW_MIN_SECONDS, LIFE_SHOW_MAX_SECONDS);
  v.flag("remindOutsideSessions", c.ext.remindOutsideSessions);
  v.number("workdayStartMinute", c.ext.workdayStartMinute, 0, MINUTES_PER_DAY - 1);
  v.number("workdayEndMinute", c.ext.workdayEndMinute, 0, MINUTES_PER_DAY - 1);

  v.string("timezone", c.timezone, sizeof(c.timezone), BackupText::Ascii);
  v.number("clockFormat", c.ext.clockFormat, CLOCK_FORMAT_24H, CLOCK_FORMAT_12H);
  v.number("dateOrder", c.ext.dateOrder, DATE_ORDER_DAY_MONTH, DATE_ORDER_MONTH_DAY);
  v.number("weekStart", c.ext.weekStart, WEEK_START_MONDAY, WEEK_START_SUNDAY);
  v.string("webhookUrl", c.webhookUrl, sizeof(c.webhookUrl), BackupText::AsciiOrEmpty);
  v.flag("updateNotice", c.ext.updateNotice);
}

// The pairs no single range can check: the glass passes through dim on its way
// to dark, and the cube does not sleep before the glass is off. Returns the key
// at fault, or nullptr.
inline const char* settingsBackupInconsistent(const DeviceConfig& c) {
  if (c.screenOffAfterSeconds != 0 && c.screenOffAfterSeconds < c.dimAfterSeconds) {
    return "screenOffAfterSeconds";
  }
  const uint32_t floor = c.screenOffAfterSeconds > c.dimAfterSeconds
                             ? c.screenOffAfterSeconds
                             : c.dimAfterSeconds;
  if (c.deepSleepAfterSeconds < floor) return "deepSleepAfterSeconds";
  if (c.webhookUrl[0] != '\0' && strncmp(c.webhookUrl, "http://", 7) != 0) {
    return "webhookUrl";
  }
  return nullptr;
}

template <typename Emit>
void writeSettingsBackup(const DeviceConfig& config, uint32_t schema,
                         const char* firmware, int64_t exportedAt, Emit&& emit) {
  BackupWriter<Emit> writer{emit};
  writer.text("pomocube", SETTINGS_BACKUP_KIND);
  writer.unsignedValue("schema", schema);
  writer.text("firmware", firmware ? firmware : "");
  // The cube's clock when the file was taken, 0 if it had none. Read by people,
  // never by the restore.
  char when[24];
  snprintf(when, sizeof(when), "%lld", static_cast<long long>(exportedAt > 0 ? exportedAt : 0));
  writer.raw("exported", when);
  // The visitor takes a mutable config because the reader needs one; the
  // writer only reads it.
  DeviceConfig copy = config;
  visitSettingsBackup(writer, copy);
  emit("\n}\n");
}

// Reads json (NUL-terminated, at most SETTINGS_BACKUP_MAX_BYTES) over a copy
// of current, so the fields a backup never carries - networks, PIN, tokens,
// calibration, offline mode - stay as they are on this cube. into is written
// only when the whole file passes. failed names the field at fault for
// BadField, and the schema found for WrongSchema. schema is the running
// firmware's.
inline BackupResult readSettingsBackup(const char* json, size_t length, uint32_t schema,
                                       const DeviceConfig& current, DeviceConfig& into,
                                       char* failed, size_t failedSize) {
  if (failed && failedSize) failed[0] = '\0';
  if (json == nullptr || length == 0 || length > SETTINGS_BACKUP_MAX_BYTES) {
    return BackupResult::TooLarge;
  }
  char kind[16];
  if (!backupReadText(json, "pomocube", kind, sizeof(kind)) ||
      strcmp(kind, SETTINGS_BACKUP_KIND) != 0) {
    return BackupResult::NotBackup;
  }
  uint32_t found = 0;
  if (!backupReadUnsigned(json, "schema", found)) return BackupResult::NotBackup;
  if (found < POMO_CONFIG_OLDEST_SCHEMA || found > schema) {
    if (failed && failedSize) snprintf(failed, failedSize, "%lu", static_cast<unsigned long>(found));
    return BackupResult::WrongSchema;
  }
  DeviceConfig candidate = current;
  BackupReader reader{json};
  visitSettingsBackup(reader, candidate);
  const char* fault = reader.ok ? settingsBackupInconsistent(candidate) : reader.failed;
  if (fault != nullptr) {
    if (failed && failedSize) snprintf(failed, failedSize, "%s", fault);
    return BackupResult::BadField;
  }
  into = candidate;
  return BackupResult::Restored;
}
