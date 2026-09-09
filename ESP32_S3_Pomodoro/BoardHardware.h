#pragma once

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "AppTypes.h"

class BoardHardware {
 public:
  bool begin(const DeviceConfig& config);
  Arduino_GFX* display() { return display_; }
  void flushDisplay();
  TouchEvent pollTouch(uint32_t now);
  // Told once a pass, before pollTouch(), because whether a pull means anything
  // depends on which screen is up. See AppController::loop().
  // One call for all three bands: they are armed by the same screens today, and
  // passing them together is what stops a future divergence from being a silent
  // one - a setter left uncalled would simply never fire its gesture.
  void setSwipeArmed(bool fromTop, bool fromBottom, bool sideways) {
    swipeTopArmed_ = fromTop;
    swipeBottomArmed_ = fromBottom;
    swipeSideArmed_ = sideways;
  }
  OrientationSample pollOrientation(uint32_t now, const DeviceConfig& config);
  void setRotation(uint8_t rotation);
  uint8_t rotation() const { return rotation_; }
  void setBrightness(uint8_t brightness);
  void setBrightnessImmediate(uint8_t brightness);
  void updateBrightness(uint32_t now);
  // Sampled on a timer from the main loop, in the manner of updateBrightness().
  // The reading itself is held, so a surface that wants to show it never
  // triggers a conversion of its own - see BatteryReading.
  void updateBattery(uint32_t now);
  const BatteryReading& battery() const { return battery_; }
  bool touchAvailable() const { return touchAvailable_; }
  bool touchReady() const { return touchAvailable_ && touchInputArmed_; }
  bool imuAvailable() const { return imuAvailable_; }
  int8_t currentDominantAxis() const { return orientation_.dominantAxis; }
  bool currentAxisStable() const { return axisStable_; }
  bool enterDeepSleep();

 private:
  Arduino_DataBus* bus_ = nullptr;
  Arduino_GC9A01* panel_ = nullptr;
  Arduino_Canvas_Indexed* canvas_ = nullptr;
  Arduino_GFX* display_ = nullptr;
  bool touchAvailable_ = false;
  bool imuAvailable_ = false;
  uint8_t imuAddress_ = 0;
  uint8_t rotation_ = 0;
  uint8_t brightness_ = 0;
  uint8_t brightnessTarget_ = 0;
  uint32_t lastBrightnessStepAt_ = 0;

  bool touchInputArmed_ = false;
  volatile bool touchInterruptPending_ = false;
  uint8_t touchReadFailures_ = 0;
  uint32_t lastTouchRetry_ = 0;
  uint32_t lastTapAt_ = 0;
  // How far the finger currently on the glass has got through the one gesture
  // it is allowed. This was a pair of booleans - fingerContact_ and
  // longPressHeld_ - which could not express the third case the swipe needs:
  // a press that has landed but whose tap is being held back.
  enum class Contact : uint8_t {
    None,      // nothing on the glass
    Tapped,    // its tap has been delivered; later reports are the same press
    Deferred,  // it landed in an armed swipe band, so its tap is withheld
    Spent      // it has produced its one gesture: a long press, or a swipe
  };
  Contact contact_ = Contact::None;
  // Where the finger landed, in CANVAS coordinates, and the panel turn that
  // produced them. Held as an origin rather than integrated report to report:
  // the touch interrupt is a single flag, so reports arriving between two loop
  // passes collapse into one register read and a per-report accumulator would
  // silently under-count the travel. Keeping the rotation is what lets a turn
  // mid-gesture be detected, which would otherwise measure dy across two
  // frames and read it as dx.
  uint16_t contactOriginX_ = 0;
  uint16_t contactOriginY_ = 0;
  uint32_t contactStartedAt_ = 0;
  uint8_t contactRotation_ = 0;
  // Which gesture this contact is a candidate for, fixed at the moment it
  // landed. Held rather than re-derived from contactOriginY_ on every report so
  // that a band disarmed mid-contact abandons the finger instead of quietly
  // reclassifying it: the origin still sits in the band either way, and only
  // this says which gesture the owner was offered when they started.
  SwipeEdge contactEdge_ = SwipeEdge::None;
  // Whether a pull from each rim currently means anything, which is a property
  // of the state machine rather than of the glass - so the controller sets it
  // and the driver only obeys. Nothing is withheld while both are false, so
  // every screen but the running timers keeps taps landing on contact as before.
  bool swipeTopArmed_ = false;
  bool swipeBottomArmed_ = false;
  // The middle band, which is every row the two rims leave. Arming it withholds
  // the tap across most of the glass rather than in two strips, which is the
  // point: a sideways drag anywhere on a running timer used to land as a tap,
  // and a tap on a running timer pauses it.
  bool swipeSideArmed_ = false;
  uint32_t lastTouchEventAt_ = 0;

  // How long apart the estimator's anchor points sit, and how many it keeps.
  // Twelve intervals of five minutes plus the one being written is an hour of
  // history in 65 bytes, and the ring overwriting itself is what bounds the
  // window - there is no expiry pass, the oldest entry simply stops existing.
  static constexpr uint32_t BATTERY_HISTORY_INTERVAL_MS = 300000UL;
  static constexpr uint8_t BATTERY_HISTORY_SLOTS = 13;
  static_assert(BATTERY_HISTORY_SLOTS + 1 <= BATTERY_ESTIMATE_MAX_POINTS,
                "estimateBatteryMinutes() appends the live reading to every "
                "stored anchor, so CoreLogic.h's scratch array must hold one "
                "more point than the ring does");
  struct BatteryHistoryEntry {
    uint32_t at;
    uint8_t percent;
    bool used;
  };

  BatteryReading battery_{};
  // The filter state, in the fixed point CoreLogic.h documents. Separate from
  // battery_.millivolts because that one is rounded for display and feeding a
  // rounded value back in would make the filter converge to a staircase.
  int32_t batteryScaled_ = 0;
  uint32_t lastBatterySampleAt_ = 0;
  // When a sample last got past the sag reject below. What it measures is not
  // "how stale is the reading" - lastBatterySampleAt_ already says that - but
  // "how long has something been refusing to update the filter", which is what
  // decides whether a rejection is still believable. See BATTERY_STUCK_MS.
  uint32_t lastBatteryAcceptedAt_ = 0;
  // The lowest the cell has been seen at, and when. The charge test measures a
  // rise off this rather than off an arbitrary earlier reading, because a
  // discharging cell keeps pushing it down and so can never satisfy the test by
  // drifting.
  uint16_t batteryChargeReferenceMv_ = 0;
  uint32_t batteryChargeReferenceAt_ = 0;
  BatteryHistoryEntry batteryHistory_[BATTERY_HISTORY_SLOTS]{};
  uint8_t batteryHistoryHead_ = 0;
  uint32_t lastBatteryHistoryAt_ = 0;

  uint16_t sampleBatteryMillivolts();
  uint16_t estimateBatteryMinutes(uint32_t now) const;
  void resetBatteryEstimate(uint32_t now);

  OrientationSample orientation_{};
  uint32_t lastImuRead_ = 0;
  int8_t candidateAxis_ = 0;
  bool axisStable_ = false;
  uint32_t candidateSince_ = 0;
  float filteredAx_ = 0;
  float filteredAy_ = 0;
  float filteredAz_ = 0;

  bool i2cRead(uint8_t address, uint8_t reg, uint8_t* output, size_t length);
  bool i2cWrite(uint8_t address, uint8_t reg, uint8_t value);
  static void IRAM_ATTR touchInterruptThunk(void* argument);
  bool beginTouch();
  SwipeEdge armedEdgeAt(int16_t y) const;
  bool swipeEdgeArmed(SwipeEdge edge) const;
  void releaseDeferredTap(TouchEvent& event);
  bool beginImu();
  bool readImu(float& ax, float& ay, float& az, float& gyroDps);
  uint8_t sideForAxis(int8_t axis, const DeviceConfig& config) const;
  void transformTouch(uint16_t rawX, uint16_t rawY, uint16_t& x, uint16_t& y) const;
};
