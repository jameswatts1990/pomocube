#pragma once

#include <Arduino_GFX_Library.h>
#include "CoreLogic.h"

// The back buffer, able to draw a whole screen somewhere other than where its
// renderer thinks it is.
//
// A slide (see "The slide" in CoreLogic.h) puts two screens on the glass at
// once, each part of the way across. The board has one 57,600 B buffer and no
// room for a second, so the two cannot be drawn apart and blitted together.
// Instead each renderer runs unchanged, one after the other, into the same
// buffer, with a shift applied underneath them: every drawing call bottoms out
// in one of the four primitives below, and those move it and drop what then
// falls off the glass. Arduino_GFX has already clipped each call against the
// canvas in the renderer's own coordinates, which is the right test for a
// screen that is whole in its own frame; the second clip, here, is against the
// glass it has been moved onto.
//
// The same four places also hold a circular clip, for the slide that moves only
// what is inside the timer's ring and holds the ring and the activity's name
// still around it. Nothing here allocates; the chord table is 480 B.
//
// With no shift and no clip every call goes straight to the canvas, so the cost
// outside a slide is one comparison per primitive.
//
// It can also send itself to the glass turned by any angle, for the swing that
// follows the cube onto a new wall ("The swing" in CoreLogic.h). That is done on
// the way out rather than on the way in: the renderers draw upright as always,
// and flushTurned() samples the finished buffer a row at a time, so the only
// memory it needs is one row of indices on the stack.
class SlideCanvas : public Arduino_Canvas_Indexed {
 public:
  SlideCanvas(int16_t w, int16_t h, Arduino_G* output)
      : Arduino_Canvas_Indexed(w, h, output) {}

  void setShift(int16_t dx, int16_t dy) {
    dx_ = dx;
    dy_ = dy;
    updateActive();
  }

  // Keeps only what falls strictly inside a circle of this radius about the
  // centre of the glass; zero turns the clip off.
  void setClipRadius(int16_t r) {
    clipR_ = r > 0 ? r : 0;
    if (clipR_) {
      const int16_t c = static_cast<int16_t>(height() / 2);
      for (int16_t y = 0; y < kRows; ++y) {
        const int32_t d = y - c;
        const int32_t sq = static_cast<int32_t>(clipR_) * clipR_ - d * d;
        half_[y] = sq < 0 ? -1 : static_cast<int16_t>(sqrtf(static_cast<float>(sq)));
      }
    }
    updateActive();
  }

  // Sends the whole buffer to the glass turned clockwise by `turn`, in place of
  // flush(). Row by row and only across the circle, each row sampled into 240 B
  // and handed to the panel with the canvas's own palette, exactly as flush()
  // hands it the whole buffer - so the colours on the glass are the same
  // indices looked up in the same table.
  void flushTurned(const SwingTurn& turn) {
    if (!_output || !_framebuffer || width() != kRows || height() != kRows) {
      flush();
      return;
    }
    uint8_t row[kRows];
    for (int16_t y = 0; y < kRows; ++y) {
      const SwingSpan span = swingRowSpan(y);
      swingSampleRow(turn, y, span.x, span.w, _framebuffer, row);
      _output->drawIndexedBitmap(span.x, y, row, _color_index, span.w, 1);
    }
  }

  // The palette Arduino_Canvas_Indexed builds as colours are drawn: 256 entries,
  // never emptied. When it fills, the library coarsens every colour it holds
  // (16-bit, then 12-bit, then 7-bit) and rewrites the whole buffer to match, a
  // long pass that leaves the glass banded from then on. Read for the log and
  // the report: a level that rises is that rewrite having happened.
  uint8_t paletteUsed() const { return _indexed_size; }
  uint8_t paletteLevel() const { return _current_mask_level; }

  void resetSlide() {
    dx_ = dy_ = 0;
    clipR_ = 0;
    active_ = false;
  }

  void writePixelPreclipped(int16_t x, int16_t y, uint16_t color) override {
    if (active_) {
      x = static_cast<int16_t>(x + dx_);
      y = static_cast<int16_t>(y + dy_);
      if (!rowSpan(y, x, 1)) return;
    }
    Arduino_Canvas_Indexed::writePixelPreclipped(x, y, color);
  }

  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override {
    if (!active_) return Arduino_Canvas_Indexed::writeFastHLine(x, y, w, color);
    if (w < 0) {
      x = static_cast<int16_t>(x + w + 1);
      w = static_cast<int16_t>(-w);
    }
    shiftedHLine(static_cast<int16_t>(x + dx_), static_cast<int16_t>(y + dy_), w,
                 color);
  }

  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override {
    if (!active_) return Arduino_Canvas_Indexed::writeFastVLine(x, y, h, color);
    if (h < 0) {
      y = static_cast<int16_t>(y + h + 1);
      h = static_cast<int16_t>(-h);
    }
    x = static_cast<int16_t>(x + dx_);
    y = static_cast<int16_t>(y + dy_);
    if (x < 0 || x >= width()) return;
    // A column of a circle is a chord too; walking rows keeps one source of
    // truth for the clip rather than a second, column-wise table.
    if (clipR_) {
      for (int16_t row = 0; row < h; ++row) {
        shiftedHLine(x, static_cast<int16_t>(y + row), 1, color);
      }
      return;
    }
    Arduino_Canvas_Indexed::writeFastVLine(x, y, h, color);
  }

  void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h,
                               uint16_t color) override {
    if (!active_) {
      return Arduino_Canvas_Indexed::writeFillRectPreclipped(x, y, w, h, color);
    }
    x = static_cast<int16_t>(x + dx_);
    y = static_cast<int16_t>(y + dy_);
    for (int16_t row = 0; row < h; ++row) {
      shiftedHLine(x, static_cast<int16_t>(y + row), w, color);
    }
  }

 private:
  static constexpr int16_t kRows = 240;

  void updateActive() { active_ = dx_ != 0 || dy_ != 0 || clipR_ != 0; }

  // Narrows a run on row y to the glass and to the clip. False if nothing of it
  // is left.
  bool rowSpan(int16_t y, int16_t& x, int16_t w) const {
    if (y < 0 || y >= height() || y >= kRows) return false;
    int16_t lo = 0;
    int16_t hi = static_cast<int16_t>(width() - 1);
    if (clipR_) {
      if (half_[y] < 0) return false;
      const int16_t c = static_cast<int16_t>(width() / 2);
      lo = static_cast<int16_t>(c - half_[y]);
      hi = static_cast<int16_t>(c + half_[y]);
    }
    return x >= lo && x + w - 1 <= hi;
  }

  // Already shifted: clipped here, then written by the canvas itself.
  void shiftedHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    if (w <= 0 || y < 0 || y >= height() || y >= kRows) return;
    int16_t lo = 0;
    int16_t hi = static_cast<int16_t>(width() - 1);
    if (clipR_) {
      if (half_[y] < 0) return;
      const int16_t c = static_cast<int16_t>(width() / 2);
      lo = static_cast<int16_t>(c - half_[y]);
      hi = static_cast<int16_t>(c + half_[y]);
    }
    int16_t x2 = static_cast<int16_t>(x + w - 1);
    if (x < lo) x = lo;
    if (x2 > hi) x2 = hi;
    if (x2 < x) return;
    // The base call with the shift and clip already applied. It clips to the
    // canvas again, harmlessly, and never calls back into this class.
    Arduino_Canvas_Indexed::writeFastHLine(x, y, static_cast<int16_t>(x2 - x + 1),
                                           color);
  }

  int16_t dx_ = 0;
  int16_t dy_ = 0;
  int16_t clipR_ = 0;
  bool active_ = false;
  int16_t half_[kRows] = {};
};
