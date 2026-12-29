#pragma once
// Host stand-in for Arduino_GFX: a 240x240 RGB565 frame that the render test
// inspects after each screen is drawn.
//
// Text is drawn exactly as the library draws a GFXfont - the same bitmap walk,
// the same cursor and baseline arithmetic - because text is what the test
// measures. Every pixel of ink is tagged with the run of text it belongs to: a
// run starts at each setFont() or print(), which is how AppController begins
// every line, so a line placed glyph by glyph (the digits, an eyebrow) is still
// one run. Shapes are approximations, good enough to look at and never
// measured, except that a fully rounded rectangle at least 20 px tall is
// recorded as a pill.
#include "Arduino.h"
#include "Adafruit_GFX.h"
#include <vector>

struct InkRun { std::string text; int x0 = 240, y0 = 240, x1 = -1, y1 = -1; };
struct PillRect { int x, y, w, h; };

class Arduino_GFX {
 public:
  static constexpr int W = 240;
  uint16_t frame[W * W];
  int16_t owner[W * W];  // run index per pixel of ink, -1 for none
  std::vector<InkRun> runs;
  std::vector<PillRect> pills;

  void reset() {
    for (auto& o : owner) o = -1;
    runs.clear();
    pills.clear();
    run_ = -1;
  }

  void fillScreen(uint16_t c) { for (auto& p : frame) p = c; }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
    for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) px(i, j, c);
  }
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
    drawFastHLine(x, y, w, c); drawFastHLine(x, y + h - 1, w, c);
    for (int j = y; j < y + h; ++j) { px(x, j, c); px(x + w - 1, j, c); }
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) {
    for (int i = x; i < x + w; ++i) px(i, y, c);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) {
    for (int j = y; j < y + h; ++j) px(x, j, c);
  }
  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
      px(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      const int e2 = 2 * e;
      if (e2 >= dy) { e += dy; x0 += sx; }
      if (e2 <= dx) { e += dx; y0 += sy; }
    }
  }
  void drawCircle(int16_t x, int16_t y, int16_t r, uint16_t c) {
    for (int j = -r - 1; j <= r + 1; ++j)
      for (int i = -r - 1; i <= r + 1; ++i)
        if (fabsf(sqrtf(static_cast<float>(i * i + j * j)) - r) < 0.5f) px(x + i, y + j, c);
  }
  void fillCircle(int16_t x, int16_t y, int16_t r, uint16_t c) {
    for (int j = -r; j <= r; ++j)
      for (int i = -r; i <= r; ++i)
        if (i * i + j * j <= r * r + r) px(x + i, y + j, c);
  }
  // Zero at three o'clock, clockwise, as Theme.h's T_ARC_ZERO_OFFSET_DEGREES
  // says the library counts.
  void fillArc(int16_t x, int16_t y, int16_t r1, int16_t r2, float a0, float a1,
               uint16_t c) {
    const int ro = max(r1, r2), ri = min(r1, r2);
    for (int j = -ro; j <= ro; ++j)
      for (int i = -ro; i <= ro; ++i) {
        const float d = sqrtf(static_cast<float>(i * i + j * j));
        if (d > ro + 0.5f || d < ri - 0.5f) continue;
        if (a1 - a0 >= 360.0f) { px(x + i, y + j, c); continue; }
        float start = fmodf(a0, 360.0f);
        if (start < 0) start += 360.0f;
        const float a = atan2f(static_cast<float>(j), static_cast<float>(i)) * 57.29578f;
        if (fmodf(a - start + 720.0f, 360.0f) <= a1 - a0) px(x + i, y + j, c);
      }
  }
  void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                     uint16_t c) {
    if (r > w / 2 || r > h / 2) return;  // the library draws nothing here too
    if (h >= 20 && r == h / 2) {
      bool seen = false;
      for (const auto& p : pills) seen |= p.x == x && p.y == y && p.w == w && p.h == h;
      if (!seen) pills.push_back({x, y, w, h});
    }
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i)
        if (inRound(i, j, x, y, w, h, r)) px(i, j, c);
  }
  void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                     uint16_t c) {
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i)
        if (inRound(i, j, x, y, w, h, r) &&
            !(inRound(i - 1, j, x, y, w, h, r) && inRound(i + 1, j, x, y, w, h, r) &&
              inRound(i, j - 1, x, y, w, h, r) && inRound(i, j + 1, x, y, w, h, r)))
          px(i, j, c);
  }
  void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2,
                    int16_t y2, uint16_t c) {
    const int minx = min({x0, x1, x2}), maxx = max({x0, x1, x2});
    const int miny = min({y0, y1, y2}), maxy = max({y0, y1, y2});
    for (int j = miny; j <= maxy; ++j)
      for (int i = minx; i <= maxx; ++i) {
        const int d1 = (i - x1) * (y0 - y1) - (x0 - x1) * (j - y1);
        const int d2 = (i - x2) * (y1 - y2) - (x1 - x2) * (j - y2);
        const int d3 = (i - x0) * (y2 - y0) - (x2 - x0) * (j - y0);
        const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (!(neg && pos)) px(i, j, c);
      }
  }

  void setFont(const GFXfont* f) { font_ = f; run_ = -1; }
  void setTextSize(uint8_t) {}
  void setTextColor(uint16_t c) { ink_ = c; }
  void setCursor(int16_t x, int16_t y) { cx_ = x; cy_ = y; }

  void getTextBounds(const String& s, int16_t x, int16_t y, int16_t* x1,
                     int16_t* y1, uint16_t* w, uint16_t* h) const {
    int minx = 32767, miny = 32767, maxx = -32768, maxy = -32768, cx = x;
    for (const char ch : s.s) {
      const uint8_t c = static_cast<uint8_t>(ch);
      if (!font_ || c < font_->first || c > font_->last) continue;
      const GFXglyph& g = font_->glyph[c - font_->first];
      if (g.width && g.height) {
        minx = min(minx, cx + g.xOffset);
        miny = min(miny, static_cast<int>(g.yOffset));
        maxx = max(maxx, cx + g.xOffset + g.width - 1);
        maxy = max(maxy, g.yOffset + g.height - 1);
      }
      cx += g.xAdvance;
    }
    if (maxx < minx) { *x1 = x; *y1 = y; *w = 0; *h = 0; return; }
    *x1 = minx; *y1 = y + miny; *w = maxx - minx + 1; *h = maxy - miny + 1;
  }

  size_t write(uint8_t c) {
    if (!font_ || c < font_->first || c > font_->last) return 1;
    if (run_ < 0) { run_ = static_cast<int>(runs.size()); runs.push_back({}); }
    InkRun& run = runs[run_];
    run.text += static_cast<char>(c);
    const GFXglyph& g = font_->glyph[c - font_->first];
    const uint8_t* bitmap = font_->bitmap + g.bitmapOffset;
    uint8_t bits = 0, bit = 0;
    for (int yy = 0; yy < g.height; ++yy)
      for (int xx = 0; xx < g.width; ++xx) {
        if (!(bit++ & 7)) bits = *bitmap++;
        if (bits & 0x80) {
          const int x = cx_ + g.xOffset + xx, y = cy_ + g.yOffset + yy;
          px(x, y, ink_);
          run.x0 = min(run.x0, x); run.x1 = max(run.x1, x);
          run.y0 = min(run.y0, y); run.y1 = max(run.y1, y);
          if (x >= 0 && y >= 0 && x < W && y < W) owner[y * W + x] = static_cast<int16_t>(run_);
          else outside_ = true;
        }
        bits <<= 1;
      }
    cx_ += g.xAdvance;
    return 1;
  }
  size_t print(const String& s) {
    run_ = -1;
    for (const char ch : s.s) write(static_cast<uint8_t>(ch));
    run_ = -1;
    return s.length();
  }

  // Ink that fell beyond the 240 px square altogether.
  bool outside_ = false;

 private:
  const GFXfont* font_ = nullptr;
  uint16_t ink_ = 0;
  int16_t cx_ = 0, cy_ = 0;
  int run_ = -1;
  void px(int x, int y, uint16_t c) {
    if (x >= 0 && y >= 0 && x < W && y < W) frame[y * W + x] = c;
  }
  static bool inRound(int i, int j, int x, int y, int w, int h, int r) {
    if (i < x || j < y || i >= x + w || j >= y + h) return false;
    const int cx = i < x + r ? x + r : (i > x + w - 1 - r ? x + w - 1 - r : i);
    const int cy = j < y + r ? y + r : (j > y + h - 1 - r ? y + h - 1 - r : j);
    return (i - cx) * (i - cx) + (j - cy) * (j - cy) <= r * r;
  }
};
