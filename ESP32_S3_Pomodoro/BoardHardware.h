#pragma once

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include "AppTypes.h"
#include "SlideCanvas.h"

class BoardHardware {
 public:
  bool begin();
  Arduino_GFX* display() { return display_; }
  // The back buffer, for the slide to shift and clip. Null on a unit that was
  // too short of heap for one and draws straight to the panel, where a slide
  // would show every half-drawn layer - the slide is simply not offered there.
  SlideCanvas* slideCanvas() { return canvas_; }
  void flushDisplay();
  // Hands back the oldest touch event, sampling the controller first.
  TouchEvent pollTouch(uint32_t now);
  // Reads whatever the controller has to report and queues the result, without
  // handing anything back. loop() calls this between its slow steps - the web
  // server and the frame flush - so a flick that starts and finishes inside one
  // of them is still seen as it travels rather than only at its lift.
  void sampleTouch(uint32_t now);
  // Whether the screen up gives a double tap a meaning. While armed, a tap is
  // held for DOUBLE_TAP_MS after its lift in case a second one follows.
  void setDoubleTapArmed(bool armed) { doubleTapArmed_ = armed; }
  // A finger is down and has not moved: what a press-and-hold repeat on a
  // stepper needs to know between reports.
  // A long press does not end it: the stepper's hold outlasts that threshold.
  bool touchHeld() const {
    return contact_ != Contact::None && !contactMoved_;
  }
  // The finger that produced the last long press is still on the glass: no
  // lift, no travel past TOUCH_SLOP_PX from where it landed, no panel turn.
  // The touch layer delivers one LongPress per contact and then nothing until
  // the lift, so this is how the menu that long press opened learns whether
  // the hold is going on into sleep. A controller that drops out mid-hold
  // answers false: a hold that cannot be seen to continue has not.
  bool longPressHeld() const {
    return touchAvailable_ && contact_ == Contact::Spent && longPressHeld_;
  }
  // Any finger on the glass at all, whatever it has or has not produced. With
  // longPressHeld() it tells a lift (sleep) from travel or a turn (cancel).
  bool fingerOnGlass() const { return contact_ != Contact::None; }
  // Told once a pass, before pollTouch(), because whether a pull means anything
  // depends on which screen is up. See AppController::loop().
  // One call for all three bands: they are armed by the same screens today, and
  // passing them together is what stops a future divergence from being a silent
  // one - a setter left uncalled would simply never fire its gesture.
  // `upright` adds the middle band's second axis, for the Marks views; it
  // means nothing unless `sideways` arms the band itself.
  void setSwipeArmed(bool fromTop, bool fromBottom, bool sideways,
                     bool upright) {
    swipeTopArmed_ = fromTop;
    swipeBottomArmed_ = fromBottom;
    swipeSideArmed_ = sideways;
    swipeUprightArmed_ = sideways && upright;
  }
  // Whether the picture follows a finger on an armed band. On, the driver
  // recognises a swipe at the lift rather than mid-drag (swipeCommitsAtLift()),
  // so the slide can show the drag and settle back from one that falls short.
  // Off - no back buffer - it keeps the mid-drag rule it always had.
  void setSwipeFollow(bool follow) { swipeFollow_ = follow; }
  DragSample drag() const;
  // A slide is settling with no finger on the glass, so the loop must keep
  // turning quickly for its frames. See busy().
  void setAnimating(bool animating) { animating_ = animating; }
  OrientationSample pollOrientation(uint32_t now, const DeviceConfig& config);
  // Takes the new quarter on the panel at once and, on a lit buffered glass,
  // starts the swing that carries the picture round to it ("The swing" in
  // CoreLogic.h). Until it lands, flushDisplay() sends the buffer turned.
  void setRotation(uint8_t rotation);
  // From the main loop: the swing's next frame, sent from the buffer as it
  // stands, so it moves whether or not the app had anything new to draw.
  // Cheap to call every pass: with no swing it does nothing.
  void updateSwing(uint32_t now);
  uint8_t rotation() const { return rotation_; }
  void setBrightness(uint8_t brightness);
  void setBrightnessImmediate(uint8_t brightness);
  void updateBrightness(uint32_t now);
  // Holds the backlight dark until the next frame reaches the glass, then
  // brings it up to the current target along bootRevealDuty() rather than the
  // ordinary fade. Asked for once, by the boot screen; see BOOT_REVEAL_MS in
  // CoreLogic.h for the curve and why it is the backlight that moves.
  void revealNextFrame();
  // Drops the backlight just before the next frame is flushed and brings it
  // back to the current target along groundDipDuty(), so a cut between a paper
  // screen and an ink one arrives softened. Ignored unless the glass is
  // settled at a level worth dipping from - see GROUND_DIP_MIN_LEVEL.
  void dipNextFrame() { dipPending_ = true; }
  // Whether the panel itself should be awake. Asking for it asleep waits for
  // the backlight to finish fading to black before the GC9A01 is sent SLPIN,
  // and asking for it back holds the backlight dark until the panel has had
  // its 120 ms after SLPOUT and the face has been sent to it again - all
  // carried out from updateBrightness(), so none of it costs the loop the
  // delay() Arduino_GFX's displayOn() would.
  // Cheap to call every pass: an unchanged request does nothing. Screen off
  // no longer asks for it asleep - see PANEL_SLEEPS_AT_SCREEN_OFF.
  void setPanelAwake(bool awake) { panelWanted_ = awake; }
  // Unbuffered only: the panel has just woken and the face has to be drawn
  // to it again, since GRAM was its one copy. Cleared by reading it.
  bool takeRepaintRequest() {
    const bool requested = repaintRequested_;
    repaintRequested_ = false;
    return requested;
  }
  // Sampled on a timer from the main loop, in the manner of updateBrightness().
  // The reading itself is held, so a surface that wants to show it never
  // triggers a conversion of its own - see BatteryReading.
  void updateBattery(uint32_t now);
  const BatteryReading& battery() const { return battery_; }
  // The rate this cube has drained at before on the screen profile in use, in
  // hundredths of a point an hour, or zero for none. It answers until the
  // measured slope has a window of its own, then gives way to it - see
  // batteryBlendedRate(). Cheap to call every pass.
  void setBatteryPrior(uint16_t centiPerHour);
  // The measured slope alone, for AppController to learn from.
  BatteryDrain batteryMeasuredDrain() const { return batteryDrain_; }
  bool touchAvailable() const { return touchAvailable_; }
  bool touchReady() const { return touchAvailable_ && touchInputArmed_; }
  bool imuAvailable() const { return imuAvailable_; }
  // Whether this is the board the firmware is written for, from the two parts
  // that can answer (see boardVerdict()). Touch counts once it has ever
  // answered, so a controller that needed a retry at boot is not a wrong board.
  BoardVerdict boardCheck() const { return boardVerdict(touchEverFound_, imuAvailable_); }
  // The CST816S's chip, project and firmware bytes (0xA7-0xA9), zero until it answers.
  const uint8_t* touchChipInfo() const { return touchChip_; }
  uint8_t imuAddress() const { return imuAddress_; }
  bool buffered() const { return canvas_ != nullptr; }
  // The back buffer's palette (SlideCanvas::paletteUsed()): colours held and
  // how far they have been coarsened, 0 being none. Zero without a buffer.
  uint8_t paletteUsed() const;
  uint8_t paletteLevel() const;
  int8_t currentDominantAxis() const { return orientation_.dominantAxis; }
  bool currentAxisStable() const { return axisStable_; }
  bool enterDeepSleep();
  // From the main loop: the board warning again, every few seconds, while the
  // check fails.
  void repeatBoardWarning(uint32_t now);
  // Moves the CPU between the two clocks intendedCpuMhz() chooses from. Cheap
  // to call every pass: an unchanged request does nothing.
  void setCpuMhz(uint32_t mhz);
  // Something the driver is tracking needs the loop turning quickly: a finger
  // on the glass, a first tap waiting to learn whether it is a double, a report
  // not yet read, a backlight fade or reveal under way, a slide settling, or
  // the picture swinging round to a new wall. See loopDelayMs().
  bool busy() const {
    return contact_ != Contact::None || heldTap_ || touchInterruptPending_ ||
           brightness_ != brightnessTarget_ || reveal_ != Reveal::None ||
           animating_ || swinging_;
  }

 private:
  Arduino_DataBus* bus_ = nullptr;
  Arduino_GC9A01* panel_ = nullptr;
  SlideCanvas* canvas_ = nullptr;
  uint8_t loggedPaletteLevel_ = 0;
  bool swipeFollow_ = false;
  bool animating_ = false;
  // The swing: the angle owed when it started, when, for how long, and the
  // angle last sent, so a pass with nothing new to show sends nothing.
  void sendSwingFrame(uint32_t now);
  void endSwing();
  bool swinging_ = false;
  int16_t swingFrom_ = 0;
  int16_t swingShown_ = 0;
  uint32_t swingAt_ = 0;
  uint32_t swingMs_ = 0;
  uint16_t swingFrames_ = 0;
  uint32_t swingFrameUs_ = 0;
  Arduino_GFX* display_ = nullptr;
  bool touchAvailable_ = false;
  bool imuAvailable_ = false;
  bool touchEverFound_ = false;
  uint8_t touchChip_[3] = {};
  uint32_t boardWarnedAt_ = 0;
  void logBoardCheck();
  uint8_t imuAddress_ = 0;
  uint8_t rotation_ = 0;
  uint8_t brightness_ = 0;
  uint8_t brightnessTarget_ = 0;
  uint32_t cpuMhz_ = 0;
  uint32_t lastBrightnessStepAt_ = 0;
  // The duty actually on the pin, at BACKLIGHT_DUTY_BITS. brightness_ is the
  // 0-255 level the ordinary fade works in; the reveal works below it.
  uint16_t backlightDuty_ = 0;
  enum class Reveal : uint8_t { None, AwaitingFrame, Rising, Dip };
  bool dipPending_ = false;
  Reveal reveal_ = Reveal::None;
  // When the reveal was asked for while it awaits a frame, and when that frame
  // was flushed once it is rising.
  uint32_t revealAt_ = 0;
  void writeBacklight(uint16_t duty);
  bool panelWanted_ = true;
  PanelSleep panelSleep_;
  // For the serial log only: the wake timings in updatePanel() and
  // flushDisplay(). Nothing reads them to decide anything.
  bool faceSent_ = false;
  bool backlightAllowed_ = false;
  bool repaintRequested_ = false;
  // Sends SLPIN or SLPOUT once the panel's own timing allows it, and answers
  // whether the backlight may be lit. See setPanelAwake().
  bool updatePanel(uint32_t now);

  bool touchInputArmed_ = false;
  volatile bool touchInterruptPending_ = false;
  uint8_t touchReadFailures_ = 0;
  uint32_t lastTouchRetry_ = 0;
  // How far the finger currently on the glass has got through the one gesture
  // it is allowed. Every press is Pending until it resolves: a lift delivers its
  // tap, travel makes it a swipe or nothing, and stillness past LONG_PRESS_MS
  // makes it a long press. Nothing is delivered on contact any more, so no
  // gesture ever has a tap to take back.
  enum class Contact : uint8_t {
    None,     // nothing on the glass
    Pending,  // down, and not yet any gesture
    Spent     // it has produced its one gesture, or been ruled out of all of them
  };
  Contact contact_ = Contact::None;
  // Spent by a long press and still down and still - see longPressHeld().
  bool longPressHeld_ = false;
  // Where the finger landed, in CANVAS coordinates, and the panel turn that
  // produced them. Held as an origin rather than integrated report to report:
  // reports arriving between two reads collapse into one, so a per-report
  // accumulator would under-count the travel. Keeping the rotation is what lets
  // a turn mid-gesture be detected, which would otherwise read dy as dx.
  uint16_t contactOriginX_ = 0;
  uint16_t contactOriginY_ = 0;
  // The last point seen, which is what a lift is classified against: the lift
  // report itself carries no usable coordinate.
  uint16_t contactLastX_ = 0;
  uint16_t contactLastY_ = 0;
  uint32_t contactStartedAt_ = 0;
  uint32_t contactMovedAt_ = 0;
  bool contactMoved_ = false;
  uint8_t contactRotation_ = 0;
  // Which swipe this contact is a candidate for, fixed when it landed, so a band
  // disarmed mid-contact abandons the finger instead of reclassifying it.
  SwipeEdge contactEdge_ = SwipeEdge::None;
  uint32_t lastLiftAt_ = 0;
  // Whether a pull from each rim, or a drag across the middle, currently means
  // anything - a property of the state machine, so the controller sets it.
  // An unarmed band still recognises a drag; it just produces nothing, because
  // a swipe is never a tap.
  bool swipeTopArmed_ = false;
  bool swipeBottomArmed_ = false;
  bool swipeSideArmed_ = false;
  bool swipeUprightArmed_ = false;
  // The first tap of a possible double, held until DOUBLE_TAP_MS passes or a
  // second press lands near it.
  bool doubleTapArmed_ = false;
  bool heldTap_ = false;
  uint16_t heldTapX_ = 0;
  uint16_t heldTapY_ = 0;
  uint32_t heldTapAt_ = 0;
  uint32_t heldTapPressedAt_ = 0;
  // The contact on the glass is the possible second half of heldTap_.
  bool secondContact_ = false;
  // Events waiting for pollTouch(). Four is two complete gestures and their
  // presses, which is more than a person can make between two loop passes.
  static constexpr uint8_t TOUCH_QUEUE_SIZE = 4;
  TouchEvent touchQueue_[TOUCH_QUEUE_SIZE];
  uint8_t touchQueueHead_ = 0;
  uint8_t touchQueueCount_ = 0;
  uint32_t lastTouchEventAt_ = 0;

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
  // The highest sample refused since the last one accepted; zero after each
  // accepted sample. See batteryReseedMillivolts() in CoreLogic.h.
  uint16_t batteryStuckPeak_ = 0;
  // Both edges of a charge - see batteryChargeStep().
  BatteryChargeState batteryCharge_{};
  // When the filter was last seeded outright, which starts the settle window
  // in which the displayed figure may still rise. See BATTERY_SETTLE_MS.
  uint32_t batterySeededAt_ = 0;
  // A minute apart, an hour of them, overwriting the oldest - see
  // batteryMeasuredDrain(). Walked from the head, which is either the next
  // empty slot or the oldest occupied one, so one lap visits them oldest first.
  BatteryAnchor batteryAnchors_[BATTERY_ANCHOR_SLOTS]{};
  uint8_t batteryAnchorHead_ = 0;
  uint8_t batteryAnchorCount_ = 0;
  uint32_t lastBatteryAnchorAt_ = 0;
  // The backlight class the last anchor saw and when it last changed, for
  // batteryLoadFor(): an anchor inside the filter's lag after a change is
  // marked as settling and compared with nothing.
  bool batteryLoadLit_ = false;
  uint32_t batteryLoadChangedAt_ = 0;
  // The measured slope, recomputed once a minute when an anchor lands rather
  // than every second: the repeated median is a few thousand comparisons.
  BatteryDrain batteryDrain_{};
  // This profile's learned rate, handed in by AppController. See setBatteryPrior().
  uint16_t batteryPrior_ = 0;

  uint16_t sampleBatteryMillivolts();
  void resetBatteryEstimate(uint32_t now);
  void refreshBatteryEstimate();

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
  void processTouchReport(const uint8_t* raw, uint32_t now);
  void finishContact(uint32_t now);
  void cancelContact();
  void flushHeldTap();
  void queueTouch(const TouchEvent& event);
  void queueGesture(TouchGesture gesture, uint16_t x, uint16_t y,
                    uint32_t pressedAt);
  bool beginImu();
  bool readImu(float& ax, float& ay, float& az, float& gx, float& gy,
               float& gz);
  uint8_t sideForAxis(int8_t axis, const DeviceConfig& config) const;
  void transformTouch(uint16_t rawX, uint16_t rawY, uint16_t& x, uint16_t& y) const;
};
