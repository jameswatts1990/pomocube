#pragma once
// Host stand-in: settings live in memory, and nothing is persisted.
#include "Arduino.h"
class Preferences {
 public:
  bool begin(const char*, bool = false) { return true; }
  void end() {}
  bool clear() { return true; }
  bool remove(const char*) { return true; }
  bool isKey(const char*) { return false; }
  size_t getBytesLength(const char*) { return 0; }
  size_t getBytes(const char*, void*, size_t) { return 0; }
  size_t putBytes(const char*, const void*, size_t n) { return n; }
  uint8_t getUChar(const char*, uint8_t d = 0) { return d; }
  size_t putUChar(const char*, uint8_t) { return 1; }
  uint16_t getUShort(const char*, uint16_t d = 0) { return d; }
  size_t putUShort(const char*, uint16_t) { return 2; }
  uint32_t getUInt(const char*, uint32_t d = 0) { return d; }
  size_t putUInt(const char*, uint32_t) { return 4; }
  int32_t getInt(const char*, int32_t d = 0) { return d; }
  size_t putInt(const char*, int32_t) { return 4; }
  bool getBool(const char*, bool d = false) { return d; }
  size_t putBool(const char*, bool) { return 1; }
  String getString(const char*, const String& d = String()) { return d; }
  size_t getString(const char*, char*, size_t) { return 0; }
  size_t putString(const char*, const String& s) { return s.length(); }
  size_t putString(const char*, const char* s) { return strlen(s); }
};
