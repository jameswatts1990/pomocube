#pragma once
// Host stand-in for BoardHardware: the display is the test's frame, and every
// sensor reads whatever the scenario set. Only what AppController calls is
// here, so a new call there fails to compile until it is added - deliberately.
#include <Arduino_GFX_Library.h>
#include "AppTypes.h"
// The test draws each screen settled, never a slide caught part of the way, so
// the shift and the clip are never asked for and stand in as no-ops.
struct SlideCanvas {
  void setShift(int16_t, int16_t) {}
  void setClipRadius(int16_t) {}
  void resetSlide() {}
};
class BoardHardware {
 public:
  Arduino_GFX gfx; BatteryReading battery_{}; bool touchReady_ = true;
  Arduino_GFX* display() { return &gfx; }
  void flushDisplay() {}
  TouchEvent pollTouch(uint32_t) { return TouchEvent{}; }
  void setDoubleTapArmed(bool) {}
  void setSwipeArmed(bool, bool, bool, bool = false) {}
  bool touchHeld() const { return false; }
  bool longPressHeld() const { return false; }
  bool fingerOnGlass() const { return false; }
  bool takeRepaintRequest() { return false; }
  OrientationSample pollOrientation(uint32_t, const DeviceConfig&) { return OrientationSample{}; }
  void setRotation(uint8_t) {}
  uint8_t rotation() const { return 0; }
  void setBrightness(uint8_t) {}
  const BatteryReading& battery() const { return battery_; }
  void setBatteryPrior(uint16_t) {}
  BatteryDrain batteryMeasuredDrain() const { return BatteryDrain{0, 0}; }
  bool busy() const { return false; }
  bool currentAxisStable() const { return true; }
  int8_t currentDominantAxis() const { return 3; }
  bool enterDeepSleep() { return false; }
  void setCpuMhz(uint32_t) {}
  void setPanelAwake(bool) {}
  void setYawIsNotMovement(bool) {}
  bool touchReady() const { return touchReady_; }
  BoardVerdict boardCheck_ = BoardVerdict::Supported;
  BoardVerdict boardCheck() const { return boardCheck_; }
  void revealNextFrame() {}
  SlideCanvas slide_;
  SlideCanvas* slideCanvas() { return &slide_; }
  void setSwipeFollow(bool) {}
  DragSample drag() const { return DragSample{}; }
  void setAnimating(bool) {}
  void dipNextFrame() {}
};
