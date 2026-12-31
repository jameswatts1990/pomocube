#pragma once
// Host stand-in for the Arduino core, enough for AppController.cpp and
// ConfigStore.cpp to compile unchanged. String is a std::string underneath.
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <cstdarg>
#include <string>
#include <algorithm>
#include "esp_system.h"
using std::min; using std::max;
#define PROGMEM
#define IRAM_ATTR
#define F(x) x
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_ptr(a) (*(void* const*)(a))
#ifndef DEG_TO_RAD
#define DEG_TO_RAD 0.017453292519943295f
#endif
#ifndef PI
#define PI 3.14159265358979f
#endif
#define constrain(amt,low,high) ((amt)<(low)?(low):((amt)>(high)?(high):(amt)))
inline long map(long x,long a,long b,long c,long d){return (x-a)*(d-c)/(b-a)+c;}
extern uint32_t g_millis;
inline uint32_t millis(){return g_millis;}
inline uint32_t micros(){return g_millis*1000;}
inline void delay(uint32_t){}

class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(long long v) : s(std::to_string(v)) {}
  String(unsigned long long v) : s(std::to_string(v)) {}
  String(float v, int d = 2) { char b[32]; snprintf(b, 32, "%.*f", d, v); s = b; }
  String(double v, int d = 2) { char b[32]; snprintf(b, 32, "%.*f", d, v); s = b; }
  size_t length() const { return s.size(); }
  const char* c_str() const { return s.c_str(); }
  char operator[](size_t i) const { return i < s.size() ? s[i] : 0; }
  char& operator[](size_t i) { return s[i]; }
  char charAt(size_t i) const { return (*this)[i]; }
  String substring(size_t a) const { return a >= s.size() ? String() : String(s.substr(a)); }
  String substring(size_t a, size_t b) const { if (a > b) std::swap(a, b); if (a >= s.size()) return String(); return String(s.substr(a, b - a)); }
  void toUpperCase() { for (auto& c : s) c = toupper(c); }
  void remove(size_t i) { if (i < s.size()) s.erase(i); }
  void remove(size_t i, size_t n) { if (i < s.size()) s.erase(i, n); }
  void replace(const String& a, const String& b) { size_t p = 0; if (a.s.empty()) return; while ((p = s.find(a.s, p)) != std::string::npos) { s.replace(p, a.s.size(), b.s); p += b.s.size(); } }
  void reserve(size_t n) { s.reserve(n); }
  void trim() {}
  int indexOf(char c) const { auto p = s.find(c); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String& c) const { auto p = s.find(c.s); return p == std::string::npos ? -1 : (int)p; }
  int lastIndexOf(char c) const { auto p = s.rfind(c); return p == std::string::npos ? -1 : (int)p; }
  bool startsWith(const String& p) const { return s.rfind(p.s, 0) == 0; }
  bool endsWith(const String& p) const { return s.size() >= p.s.size() && s.compare(s.size() - p.s.size(), p.s.size(), p.s) == 0; }
  int toInt() const { return atoi(s.c_str()); }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char o) { s += o; return *this; }
  String& operator+=(int o) { s += std::to_string(o); return *this; }
  String& operator+=(unsigned o) { s += std::to_string(o); return *this; }
  String& operator+=(long o) { s += std::to_string(o); return *this; }
  String& operator+=(unsigned long o) { s += std::to_string(o); return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != o; }
  bool equals(const String& o) const { return s == o.s; }
  bool isEmpty() const { return s.empty(); }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + b); }
inline String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
inline String operator+(const String& a, char b) { return String(a.s + b); }
inline String operator+(const String& a, int b) { return String(a.s + std::to_string(b)); }
inline String operator+(const String& a, unsigned b) { return String(a.s + std::to_string(b)); }
inline String operator+(const String& a, unsigned long b) { return String(a.s + std::to_string(b)); }
// Serial keeps what it is sent, so the render test can fail on the firmware's
// own "[ui] ... needs N px" warning rather than only on what it measures itself.
struct SerialStub {
  std::string log;
  void printf(const char* f, ...) {
    char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a);
    log += b;
  }
  void println(const String& s) { log += s.s + "\n"; }
  void println(const char* s = "") { log += std::string(s) + "\n"; }
  void print(const String& s) { log += s.s; }
  template <typename T> T step(T s) { return s; }
  void where(uint8_t, uint8_t) {}
};
extern SerialStub Serial;
struct EspStub { uint32_t getFreeHeap() { return 100000; } uint32_t getMaxAllocHeap() { return 50000; } void restart() {} };
extern EspStub ESP;
