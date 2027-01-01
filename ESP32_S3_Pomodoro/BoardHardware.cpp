#include "BoardHardware.h"
#include "UpdateGuard.h"
#include "DiagnosticLog.h"

#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <math.h>

namespace {
constexpr uint8_t QMI_WHO_AM_I = 0x00;
constexpr uint8_t QMI_CTRL1 = 0x02;
constexpr uint8_t QMI_CTRL2 = 0x03;
constexpr uint8_t QMI_CTRL3 = 0x04;
constexpr uint8_t QMI_CTRL7 = 0x08;
constexpr uint8_t QMI_AX_L = 0x35;
constexpr uint8_t QMI_RESET = 0x60;
constexpr uint8_t QMI_ID = 0x05;
constexpr uint32_t IMU_INTERVAL_MS = 40;
constexpr uint32_t TOUCH_RETRY_MS = 2000;
constexpr uint32_t BOARD_WARNING_MS = 15000;
// How long a finger on the glass may go without a report before the driver
// asks the controller directly whether it is still there. Short enough that a
// long press recognised from stillness lands on time, long enough that a held
// finger costs a few I2C reads a second rather than one per pass.
constexpr uint32_t TOUCH_PROBE_MS = 80;
constexpr uint8_t CST816_GESTURE_LONG_PRESS = 0x0C;
// Bits 7:6 of register 0x03 carry the event type alongside the X high nibble.
constexpr uint8_t CST816_EVENT_UP = 0x01;
constexpr float ACCEL_ALPHA = 0.25f;

// The band the finger started in names the gesture: down from the top, up from
// the bottom, and either way across the middle - which is the one band whose
// direction has to be read, from the origin the classifier approved. On the
// Marks views the middle also reads upright, and middleDragUpright() is the
// same test the classifier judged the drag by, so the two cannot disagree on
// which axis it was.
TouchGesture swipeGestureFor(SwipeEdge edge, bool uprightArmed,
                             uint16_t originX, uint16_t originY, uint16_t x,
                             uint16_t y) {
  if (edge == SwipeEdge::Middle) {
    if (middleDragUpright(uprightArmed, static_cast<int16_t>(originX),
                          static_cast<int16_t>(originY),
                          static_cast<int16_t>(x), static_cast<int16_t>(y))) {
      return y < originY ? TouchGesture::MiddleUp : TouchGesture::MiddleDown;
    }
    return swipeWentRight(static_cast<int16_t>(originX),
                          static_cast<int16_t>(x))
               ? TouchGesture::SwipeRight
               : TouchGesture::SwipeLeft;
  }
  return edge == SwipeEdge::Bottom ? TouchGesture::SwipeUp
                                   : TouchGesture::SwipeDown;
}

// Time to cross the full 0-255 PWM range. Fading down happens on a timeout the
// user did not ask for, so it is slow enough to sit at the edge of attention;
// fading up answers a tap and has to feel immediate.
constexpr uint32_t BRIGHTNESS_FADE_OUT_MS = 900;
constexpr uint32_t BRIGHTNESS_FADE_IN_MS = 250;
}

bool BoardHardware::begin() {
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    rtc_gpio_deinit(static_cast<gpio_num_t>(PIN_TOUCH_INT));
  }

  // Hold the backlight dark until the panel has been cleared: neither the
  // GC9A01's GRAM nor a freshly allocated framebuffer is zeroed, so raising it
  // any earlier shows a block of noise while Wi-Fi is still coming up.
  pinMode(PIN_LCD_BL, OUTPUT);
  // Twelve bits rather than eight for the reveal's sake - see
  // BACKLIGHT_DUTY_BITS. 5 kHz at 12 bits needs a 20.48 MHz timer clock, well
  // inside the 80 MHz the S3's LEDC runs from.
  ledcAttach(PIN_LCD_BL, 5000, BACKLIGHT_DUTY_BITS);
  setBrightnessImmediate(0);

  bus_ = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK,
                              PIN_LCD_MOSI, PIN_LCD_MISO);
  panel_ = new Arduino_GC9A01(bus_, PIN_LCD_RST, 0, true);
  if (!panel_ || !panel_->begin(80000000)) return false;
  // The init ends a little after its own SLPOUT and 120 ms wait. With the two
  // lines below it, this times how long the panel had been out of reset when
  // the glass was lit - the figure a tint on waking would be judged against.
  Log.printf("[panel] %lu init done (%s)\n",
                static_cast<unsigned long>(millis()),
                esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0
                    ? "touch wake"
                    : "power-up");
  panel_->fillScreen(C_BLACK);

  // Draw through a back buffer so a repaint reaches the glass as one blit
  // instead of a visible clear-then-redraw. An 8-bit indexed buffer costs
  // 57,600 B where a 16-bit one needs 115,200 B; the UI paints from a fixed
  // palette of well under the 256 entries the index holds, so nothing is lost,
  // and the reference board reports no PSRAM (see docs/DEVELOPMENT.md) which makes the
  // smaller buffer the difference between a comfortable and a marginal heap.
  canvas_ = new SlideCanvas(240, 240, panel_);
  if (canvas_ && canvas_->begin(GFX_SKIP_OUTPUT_BEGIN)) {
    display_ = canvas_;
    display_->fillScreen(C_BLACK);
  } else {
    // A unit too short of heap stays fully usable, it just repaints straight
    // to the panel the way it always did.
    delete canvas_;
    canvas_ = nullptr;
    display_ = panel_;
  }
  Log.printf("[display] buffered=%s heap=%lu\n", canvas_ ? "yes" : "no",
                static_cast<unsigned long>(ESP.getFreeHeap()));
  // The backlight stays dark from here too. It used to light a black glass
  // while Wi-Fi came up; the boot screen now rises out of the dark instead
  // (revealNextFrame()), and a lit black panel only shows its own glow.

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  touchAvailable_ = beginTouch();
  imuAvailable_ = beginImu();
  analogReadResolution(12);
  // Stated rather than inherited. The cell reaches the pin through a 200k/100k
  // divider, so a full 4.2 V arrives as 1.4 V and needs the widest attenuation
  // to sit inside the ADC's range; the core happens to default to it today, but
  // a default that moved would silently clip the top of the gauge.
  analogSetPinAttenuation(PIN_BATTERY_ADC, ADC_11db);
  // Seed the gauge now, before Connectivity raises the radio. This is the
  // quietest the cube will be for the rest of the session - no transmit, no
  // association - so the seed sits nearer the cell's resting voltage than any
  // sample loop() could take, and the first figure the owner sees is close
  // rather than a sag the filter has to climb out of.
  updateBattery(millis());
  cpuMhz_ = getCpuFrequencyMhz();

  Log.printf("[hardware] touch=%s imu=%s imuAddress=0x%02X\n",
                touchAvailable_ ? "ok" : "missing",
                imuAvailable_ ? "ok" : "missing", imuAddress_);
  logBoardCheck();
  return true;
}

// The line an owner reads in the installer's Logs & Console when the glass
// stays dark, so it says in words which board this firmware wants.
void BoardHardware::logBoardCheck() {
  const BoardVerdict verdict = boardCheck();
  Log.printf("[board] %s %s\n",
             verdict == BoardVerdict::Supported ? "ok:" : "WARNING: board",
             boardVerdictText(verdict));
  if (verdict == BoardVerdict::Unrecognised) {
    Log.println("[board] Pomocube runs only on the Waveshare "
                "ESP32-S3-Touch-LCD-1.28 (with touch)");
  }
}

// Repeated on the console only, never into the kept log: the installer's
// console is usually opened after the boot lines have gone past, and on a
// board with no working glass this is the only thing that will say why.
void BoardHardware::repeatBoardWarning(uint32_t now) {
  if (boardCheck() == BoardVerdict::Supported) return;
  if (!elapsedMs(now, boardWarnedAt_, BOARD_WARNING_MS)) return;
  boardWarnedAt_ = now;
  Serial.printf("[board] WARNING: board %s\n", boardVerdictText(boardCheck()));
}

bool BoardHardware::i2cRead(uint8_t address, uint8_t reg, uint8_t* output,
                            size_t length) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  // Both onboard I2C devices are read this way in Waveshare's reference code:
  // finish the register-address write with STOP, then issue the read request.
  if (Wire.endTransmission(true) != 0) return false;
  if (Wire.requestFrom(static_cast<int>(address), static_cast<int>(length)) != length) {
    return false;
  }
  for (size_t i = 0; i < length; ++i) output[i] = Wire.read();
  return true;
}

bool BoardHardware::i2cWrite(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool BoardHardware::beginTouch() {
  detachInterrupt(PIN_TOUCH_INT);
  pinMode(PIN_TOUCH_INT, INPUT);
  pinMode(PIN_TOUCH_RST, OUTPUT);
  // Waveshare/CST816S reference reset sequence.
  digitalWrite(PIN_TOUCH_RST, HIGH);
  delay(50);
  digitalWrite(PIN_TOUCH_RST, LOW);
  delay(5);
  digitalWrite(PIN_TOUCH_RST, HIGH);
  delay(50);

  uint8_t versionInfo[3]{};
  if (!i2cRead(CST816S_ADDRESS, 0xA7, versionInfo, sizeof(versionInfo))) {
    touchInputArmed_ = false;
    return false;
  }

  touchEverFound_ = true;
  memcpy(touchChip_, versionInfo, sizeof(touchChip_));
  touchInterruptPending_ = false;
  touchReadFailures_ = 0;
  // The controller has just been reset, so whatever finger the driver thought
  // was on the glass is gone along with any gesture it was part way through.
  contact_ = Contact::None;
  secondContact_ = false;
  touchInputArmed_ = true;
  attachInterruptArg(PIN_TOUCH_INT, touchInterruptThunk, this, RISING);
  Log.printf("[touch] ready chip=0x%02X project=0x%02X fw=0x%02X\n",
                versionInfo[0], versionInfo[1], versionInfo[2]);
  return true;
}

void IRAM_ATTR BoardHardware::touchInterruptThunk(void* argument) {
  static_cast<BoardHardware*>(argument)->touchInterruptPending_ = true;
}

bool BoardHardware::beginImu() {
  uint8_t id = 0;
  for (uint8_t address : {QMI8658_ADDRESS_HIGH, QMI8658_ADDRESS_LOW}) {
    if (i2cRead(address, QMI_WHO_AM_I, &id, 1) && id == QMI_ID) {
      imuAddress_ = address;
      break;
    }
  }
  if (imuAddress_ == 0) return false;

  // Datasheet/Waveshare sequence: reset, address auto-increment, 2 g accel at
  // 125 Hz, 256 dps gyro at 125 Hz, then enable accelerometer and gyro.
  i2cWrite(imuAddress_, QMI_RESET, 0xB0);
  delay(20);
  const bool ok = i2cWrite(imuAddress_, QMI_CTRL1, 0x60) &&
                  i2cWrite(imuAddress_, QMI_CTRL2, 0x06) &&
                  i2cWrite(imuAddress_, QMI_CTRL3, 0x46) &&
                  i2cWrite(imuAddress_, QMI_CTRL7, 0x03);
  delay(20);
  return ok;
}

bool BoardHardware::readImu(float& ax, float& ay, float& az, float& gx,
                            float& gy, float& gz) {
  uint8_t raw[12];
  if (!i2cRead(imuAddress_, QMI_AX_L, raw, sizeof(raw))) return false;
  const int16_t values[6] = {
      static_cast<int16_t>((raw[1] << 8) | raw[0]),
      static_cast<int16_t>((raw[3] << 8) | raw[2]),
      static_cast<int16_t>((raw[5] << 8) | raw[4]),
      static_cast<int16_t>((raw[7] << 8) | raw[6]),
      static_cast<int16_t>((raw[9] << 8) | raw[8]),
      static_cast<int16_t>((raw[11] << 8) | raw[10])};
  ax = values[0] / 16384.0f;
  ay = values[1] / 16384.0f;
  az = values[2] / 16384.0f;
  gx = values[3] / 128.0f;
  gy = values[4] / 128.0f;
  gz = values[5] / 128.0f;
  return true;
}

uint8_t BoardHardware::sideForAxis(int8_t axis, const DeviceConfig& config) const {
  for (uint8_t i = 0; i < 5; ++i) {
    if (config.sideAxis[i] == axis) return i + 1;
  }
  return 0;
}

OrientationSample BoardHardware::pollOrientation(uint32_t now,
                                                  const DeviceConfig& config) {
  if (!imuAvailable_ || !elapsedMs(now, lastImuRead_, IMU_INTERVAL_MS)) {
    return orientation_;
  }
  lastImuRead_ = now;

  float ax, ay, az, gx, gy, gz;
  if (!readImu(ax, ay, az, gx, gy, gz)) {
    orientation_.sensorAvailable = false;
    orientation_.moving = true;
    orientation_.stable = false;
    orientation_.dominantAxis = 0;
    orientation_.side = 0;
    axisStable_ = false;
    return orientation_;
  }

  if (!orientation_.sensorAvailable) {
    filteredAx_ = ax;
    filteredAy_ = ay;
    filteredAz_ = az;
  } else {
    filteredAx_ += ACCEL_ALPHA * (ax - filteredAx_);
    filteredAy_ += ACCEL_ALPHA * (ay - filteredAy_);
    filteredAz_ += ACCEL_ALPHA * (az - filteredAz_);
  }

  orientation_.sensorAvailable = true;
  orientation_.ax = filteredAx_;
  orientation_.ay = filteredAy_;
  orientation_.az = filteredAz_;
  const float gyro = sqrtf(gx * gx + gy * gy + gz * gz);
  orientation_.gyroDps = gyro;

  const float magnitude = sqrtf(filteredAx_ * filteredAx_ +
                                filteredAy_ * filteredAy_ +
                                filteredAz_ * filteredAz_);
  const bool gravityReadable = isfinite(magnitude) && magnitude > 0.12f;
  orientation_.moving = !gravityReadable || gyro > 80.0f;
  if (orientation_.moving) {
    orientation_.stable = false;
    orientation_.side = 0;
    orientation_.dominantAxis = 0;
    candidateAxis_ = 0;
    axisStable_ = false;
    return orientation_;
  }

  // Calibration is interested in direction, not the sensor's exact 1 g scale.
  // Normalising here tolerates board-to-board gain error and avoids rejecting a
  // perfectly still cube forever because its reported magnitude is not 1.00 g.
  const int8_t axis = dominantAxis(filteredAx_ / magnitude,
                                   filteredAy_ / magnitude,
                                   filteredAz_ / magnitude, 0.68f);
  orientation_.dominantAxis = axis;
  if (axis == 0) {
    orientation_.stable = false;
    orientation_.side = 0;
    candidateAxis_ = 0;
    axisStable_ = false;
    return orientation_;
  }

  if (candidateAxis_ != axis) {
    candidateAxis_ = axis;
    candidateSince_ = now;
    axisStable_ = false;
    orientation_.stable = false;
    orientation_.side = 0;
  } else if (elapsedMs(now, candidateSince_, config.stableOrientationMs)) {
    axisStable_ = true;
    orientation_.side = sideForAxis(axis, config);
    orientation_.stable = orientation_.side != 0;
  }
  return orientation_;
}

void BoardHardware::transformTouch(uint16_t rawX, uint16_t rawY,
                                   uint16_t& x, uint16_t& y) const {
  if (rawX > 239) rawX = 239;
  if (rawY > 239) rawY = 239;
  // Glass coordinates to canvas coordinates. The mapping and its inverse live
  // in CoreLogic.h, where the host tests assert they compose to the identity:
  // this used to apply the forward rotation instead of the inverse, which put
  // every tap 180 degrees out whenever the cube rested on side 1 or side 3.
  x = panelToCanvasX(rawX, rawY, rotation_);
  y = panelToCanvasY(rawX, rawY, rotation_);
}

TouchEvent BoardHardware::pollTouch(uint32_t now) {
  sampleTouch(now);
  TouchEvent event;
  if (touchQueueCount_ == 0) return event;
  event = touchQueue_[touchQueueHead_];
  touchQueueHead_ = (touchQueueHead_ + 1) % TOUCH_QUEUE_SIZE;
  --touchQueueCount_;
  return event;
}

void BoardHardware::queueTouch(const TouchEvent& event) {
  // A full queue keeps what it has: the oldest events are the ones the owner
  // made first, and a press dropped is better than a press answered out of order.
  if (touchQueueCount_ >= TOUCH_QUEUE_SIZE) return;
  touchQueue_[(touchQueueHead_ + touchQueueCount_) % TOUCH_QUEUE_SIZE] = event;
  ++touchQueueCount_;
}

void BoardHardware::queueGesture(TouchGesture gesture, uint16_t x, uint16_t y,
                                 uint32_t pressedAt) {
  TouchEvent event;
  event.gesture = gesture;
  event.x = x;
  event.y = y;
  event.pressedAt = pressedAt;
  queueTouch(event);
}

// The held first tap, delivered as a plain tap: the window passed, or the next
// press landed too far away, or became something other than a second tap.
void BoardHardware::flushHeldTap() {
  if (!heldTap_) return;
  heldTap_ = false;
  queueGesture(TouchGesture::Tap, heldTapX_, heldTapY_, heldTapPressedAt_);
}

// The contact produced nothing, and whatever acknowledged its press must go.
void BoardHardware::cancelContact() {
  contact_ = Contact::Spent;
  longPressHeld_ = false;
  // A second contact that turned into a drag or a hold was never the second
  // half of a double tap, so the first tap stands on its own.
  if (secondContact_) {
    secondContact_ = false;
    flushHeldTap();
  }
  TouchEvent event;
  event.cancelled = true;
  event.pressedAt = contactStartedAt_;
  queueTouch(event);
}

// A Pending finger has lifted. The only place a tap is ever made.
void BoardHardware::finishContact(uint32_t now) {
  const bool wasSecond = secondContact_;
  secondContact_ = false;
  if (contactMoved_) {
    // Moved past the slop: a swipe if its band is armed and the last point seen
    // carries it far enough, and otherwise nothing at all. A swipe is never a
    // tap - that is what used to pause the timer on a brisk flick.
    // Followed, a slow drag has to cross the whole fingertip, because every
    // report between was read and the last point is the true one; a flick
    // keeps the half-travel rule either way (swipeCommitsAtLift()).
    // An upright drag on a Marks view was never followed (swipeFollowed()),
    // so it is judged at the lift the way every unfollowed drag is.
    const SwipeState lift =
        swipeFollowed(swipeFollow_, swipeUprightArmed_,
                      static_cast<int16_t>(contactOriginX_),
                      static_cast<int16_t>(contactOriginY_),
                      static_cast<int16_t>(contactLastX_),
                      static_cast<int16_t>(contactLastY_))
            ? swipeCommitsAtLift(contactEdge_,
                                 static_cast<int16_t>(contactOriginX_),
                                 static_cast<int16_t>(contactOriginY_),
                                 static_cast<int16_t>(contactLastX_),
                                 static_cast<int16_t>(contactLastY_),
                                 now - contactMovedAt_)
            : classifySwipeAtLift(contactEdge_,
                                  static_cast<int16_t>(contactOriginX_),
                                  static_cast<int16_t>(contactOriginY_),
                                  static_cast<int16_t>(contactLastX_),
                                  static_cast<int16_t>(contactLastY_),
                                  swipeUprightArmed_);
    if (swipeEdgeArmed(contactEdge_) && rotation_ == contactRotation_ &&
        lift == SwipeState::Recognised) {
      if (wasSecond) flushHeldTap();
      queueGesture(swipeGestureFor(contactEdge_, swipeUprightArmed_,
                                   contactOriginX_, contactOriginY_,
                                   contactLastX_, contactLastY_),
                   contactLastX_, contactLastY_, contactStartedAt_);
      return;
    }
    secondContact_ = wasSecond;
    cancelContact();
    return;
  }
  // Down long enough to have been a hold whose long press never arrived - a
  // probe that missed the moment, say. A hold is never a tap.
  if (elapsedMs(now, contactStartedAt_, LONG_PRESS_MS)) {
    secondContact_ = wasSecond;
    cancelContact();
    return;
  }
  if (wasSecond && heldTap_) {
    heldTap_ = false;
    queueGesture(TouchGesture::DoubleTap, heldTapX_, heldTapY_,
                 heldTapPressedAt_);
    return;
  }
  if (doubleTapArmed_) {
    heldTap_ = true;
    heldTapX_ = contactOriginX_;
    heldTapY_ = contactOriginY_;
    heldTapAt_ = now;
    heldTapPressedAt_ = contactStartedAt_;
    return;
  }
  // The origin, not the last point: where the finger landed is what the owner
  // aimed at.
  queueGesture(TouchGesture::Tap, contactOriginX_, contactOriginY_,
               contactStartedAt_);
}

void BoardHardware::sampleTouch(uint32_t now) {
  if (!touchAvailable_) {
    if (elapsedMs(now, lastTouchRetry_, TOUCH_RETRY_MS)) {
      lastTouchRetry_ = now;
      touchAvailable_ = beginTouch();
      if (touchAvailable_) {
        Log.println("[touch] controller recovered");
      } else {
        Log.println("[touch] controller retry failed");
      }
    }
    return;
  }

  // The first tap of a possible double, once nothing has followed it.
  if (heldTap_ && contact_ == Contact::None &&
      elapsedMs(now, heldTapAt_, DOUBLE_TAP_MS)) {
    flushHeldTap();
  }

  bool pending = false;
  noInterrupts();
  pending = touchInterruptPending_;
  touchInterruptPending_ = false;
  interrupts();

  uint8_t raw[6];
  if (!pending) {
    if (contact_ == Contact::None) return;
    // A finger on the glass with no new report: ask the controller directly
    // rather than inferring a lift from silence. A finger held perfectly still
    // may stop generating interrupts, and a long press is recognised here from
    // that stillness; and a lift interrupt can be lost, which used to latch the
    // contact for the idle timeout.
    if (!elapsedMs(now, lastTouchEventAt_, TOUCH_PROBE_MS)) {
      if (contact_ == Contact::Pending && !contactMoved_ &&
          elapsedMs(now, contactStartedAt_, LONG_PRESS_MS)) {
        contact_ = Contact::Spent;
        if (secondContact_) {
          secondContact_ = false;
          flushHeldTap();
        }
        queueGesture(TouchGesture::LongPress, contactOriginX_,
                     contactOriginY_, contactStartedAt_);
        longPressHeld_ = true;
      }
      return;
    }
    if (!i2cRead(CST816S_ADDRESS, 0x01, raw, sizeof(raw))) {
      // The CST816S stops answering on I2C once nothing is touching it, so a
      // refused probe is read as the finger having gone - and deliberately not
      // counted towards the failures that reset the controller.
      raw[1] = 0;
      raw[2] = 0;
    }
    processTouchReport(raw, now);
    return;
  }

  // Register 0x01 returns gesture, point count, event/X high, X low,
  // Y high, and Y low, matching Waveshare's official CST816S driver.
  if (!i2cRead(CST816S_ADDRESS, 0x01, raw, sizeof(raw))) {
    if (++touchReadFailures_ >= 3) {
      detachInterrupt(PIN_TOUCH_INT);
      touchAvailable_ = false;
      touchInputArmed_ = false;
      lastTouchRetry_ = now;
      Log.println("[touch] repeated read failure; resetting controller");
    }
    return;
  }
  touchReadFailures_ = 0;
  processTouchReport(raw, now);
}

void BoardHardware::processTouchReport(const uint8_t* raw, uint32_t now) {
  const uint8_t gesture = raw[0];
  const uint8_t pointCount = raw[1] & 0x0F;
  const uint8_t eventType = raw[2] >> 6;
  const uint16_t rawX = ((raw[2] & 0x0F) << 8) | raw[3];
  const uint16_t rawY = ((raw[4] & 0x0F) << 8) | raw[5];
  lastTouchEventAt_ = now;

  // The lift. It carries no usable coordinate, and is never itself an input:
  // it is what resolves a Pending finger, and re-arms the next press.
  if (pointCount == 0 || eventType == CST816_EVENT_UP) {
    if (contact_ == Contact::Pending) finishContact(now);
    if (contact_ != Contact::None) lastLiftAt_ = now;
    contact_ = Contact::None;
    longPressHeld_ = false;
    return;
  }
  if (contact_ == Contact::Spent) {
    // A spent finger produces nothing more, but one spent by a long press is
    // still watched for travel and for a turn of the panel: either ends the
    // hold as surely as a lift does, so dragging off or picking the cube up
    // and tipping it cannot carry the hold on into sleep.
    if (longPressHeld_ && pointCount == 1 && rawX < 240 && rawY < 240) {
      if (rotation_ != contactRotation_) {
        longPressHeld_ = false;
      } else {
        uint16_t x = 0, y = 0;
        transformTouch(rawX, rawY, x, y);
        if (beyondSlop(static_cast<int16_t>(contactOriginX_),
                       static_cast<int16_t>(contactOriginY_),
                       static_cast<int16_t>(x), static_cast<int16_t>(y))) {
          longPressHeld_ = false;
        }
      }
    }
    return;
  }
  if (pointCount > 1 || rawX >= 240 || rawY >= 240) return;

  uint16_t x = 0, y = 0;
  transformTouch(rawX, rawY, x, y);

  if (contact_ == Contact::None) {
    // The same finger bouncing straight back onto the glass.
    if (!elapsedMs(now, lastLiftAt_, TOUCH_CHATTER_MS)) {
      contact_ = Contact::Spent;
      return;
    }
    contact_ = Contact::Pending;
    longPressHeld_ = false;
    contactOriginX_ = contactLastX_ = x;
    contactOriginY_ = contactLastY_ = y;
    contactStartedAt_ = now;
    contactMoved_ = false;
    contactRotation_ = rotation_;
    contactEdge_ = armedEdgeAt(static_cast<int16_t>(y));
    if (heldTap_) {
      const int16_t dx = static_cast<int16_t>(x) - heldTapX_;
      const int16_t dy = static_cast<int16_t>(y) - heldTapY_;
      if (int32_t(dx) * dx + int32_t(dy) * dy <=
          int32_t(DOUBLE_TAP_RADIUS_PX) * DOUBLE_TAP_RADIUS_PX) {
        secondContact_ = true;
      } else {
        flushHeldTap();
      }
    }
    // The contact itself is reported whether or not it ever carries an action:
    // waking from dim standby, the idle clocks and the pressed look of a pill
    // are about a finger arriving, not about what it turns out to mean.
    TouchEvent event;
    event.pressed = true;
    event.x = x;
    event.y = y;
    event.pressedAt = now;
    queueTouch(event);
    return;
  }

  // A later report of the Pending finger.
  //
  // Abandon the finger rather than measure across two frames: the origin was
  // captured under one panel turn and this point read under another, so dy is
  // ninety degrees out and reads as dx.
  if (rotation_ != contactRotation_) {
    cancelContact();
    return;
  }
  contactLastX_ = x;
  contactLastY_ = y;
  if (!contactMoved_ &&
      beyondSlop(static_cast<int16_t>(contactOriginX_),
                 static_cast<int16_t>(contactOriginY_),
                 static_cast<int16_t>(x), static_cast<int16_t>(y))) {
    contactMoved_ = true;
    contactMovedAt_ = now;
  }

  if (!contactMoved_) {
    // Stillness becomes a long press - our own threshold, or the controller's
    // if it reports one first.
    if (gesture == CST816_GESTURE_LONG_PRESS ||
        elapsedMs(now, contactStartedAt_, LONG_PRESS_MS)) {
      contact_ = Contact::Spent;
      if (secondContact_) {
        secondContact_ = false;
        flushHeldTap();
      }
      queueGesture(TouchGesture::LongPress, contactOriginX_, contactOriginY_,
                   contactStartedAt_);
      longPressHeld_ = true;
    }
    return;
  }

  // Moving. With no armed band under it, a drag is simply not a tap, and is
  // ruled out at once rather than left to land as one at the lift.
  if (!swipeEdgeArmed(contactEdge_)) {
    cancelContact();
    return;
  }
  // The swipe window runs from the first movement, not from the first contact,
  // so "press, then pull" is the gesture as surely as one smooth flick.
  // Followed, the drag is only watched for giving up: the lift decides.
  const SwipeState swipe =
      swipeFollowed(swipeFollow_, swipeUprightArmed_,
                    static_cast<int16_t>(contactOriginX_),
                    static_cast<int16_t>(contactOriginY_),
                    static_cast<int16_t>(x), static_cast<int16_t>(y))
          ? classifySwipeFollowing(contactEdge_,
                                   static_cast<int16_t>(contactOriginX_),
                                   static_cast<int16_t>(contactOriginY_),
                                   static_cast<int16_t>(x),
                                   static_cast<int16_t>(y))
          : classifySwipe(contactEdge_, static_cast<int16_t>(contactOriginX_),
                          static_cast<int16_t>(contactOriginY_),
                          static_cast<int16_t>(x), static_cast<int16_t>(y),
                          now - contactMovedAt_, swipeUprightArmed_);
  switch (swipe) {
    case SwipeState::Recognised:
      contact_ = Contact::Spent;
      if (secondContact_) {
        secondContact_ = false;
        flushHeldTap();
      }
      queueGesture(swipeGestureFor(contactEdge_, swipeUprightArmed_,
                                   contactOriginX_, contactOriginY_, x, y),
                   x, y, contactStartedAt_);
      break;
    case SwipeState::Abandoned:
      cancelContact();
      break;
    case SwipeState::Watching:
      break;
  }
}

DragSample BoardHardware::drag() const {
  DragSample sample;
  if (contact_ != Contact::Pending || !contactMoved_ ||
      !swipeEdgeArmed(contactEdge_) || rotation_ != contactRotation_) {
    return sample;
  }
  // An upright drag on a Marks view browses in place; there is nothing for a
  // slide to follow (swipeFollowed()).
  if (!swipeFollowed(true, swipeUprightArmed_,
                     static_cast<int16_t>(contactOriginX_),
                     static_cast<int16_t>(contactOriginY_),
                     static_cast<int16_t>(contactLastX_),
                     static_cast<int16_t>(contactLastY_))) {
    return sample;
  }
  sample.active = true;
  sample.edge = contactEdge_;
  sample.originX = static_cast<int16_t>(contactOriginX_);
  sample.originY = static_cast<int16_t>(contactOriginY_);
  sample.x = static_cast<int16_t>(contactLastX_);
  sample.y = static_cast<int16_t>(contactLastY_);
  return sample;
}

// The band a press landed in, but only if that band's gesture is on offer.
SwipeEdge BoardHardware::armedEdgeAt(int16_t y) const {
  const SwipeEdge edge = swipeEdgeAt(y);
  return swipeEdgeArmed(edge) ? edge : SwipeEdge::None;
}

bool BoardHardware::swipeEdgeArmed(SwipeEdge edge) const {
  return edge == SwipeEdge::Top      ? swipeTopArmed_
         : edge == SwipeEdge::Bottom ? swipeBottomArmed_
         : edge == SwipeEdge::Middle ? swipeSideArmed_
                                     : false;
}

void BoardHardware::setRotation(uint8_t rotation) {
  rotation &= 0x03;
  if (rotation_ == rotation) return;
  const uint8_t previous = rotation_;
  rotation_ = rotation;
  // The rotation stays on the panel's MADCTL rather than on the back buffer:
  // flush() blits the buffer whole at its native orientation, so leaving the
  // transform in hardware keeps transformTouch() below correct unchanged. The
  // swing only adds an angle on the way out, which is why touch is mapped
  // through the new quarter from this moment rather than when the swing lands.
  panel_->setRotation(rotation_);

  // Nobody sees a turn made in the dark, and an unbuffered panel has no copy
  // of the picture to turn: both simply take the new quarter, as before.
  if (!canvas_ || backlightDuty_ == 0) {
    endSwing();
    return;
  }
  const uint32_t now = millis();
  // A second wall before the first swing has landed carries on from the angle
  // the picture is actually at, rather than jumping back to a whole quarter.
  const int16_t owed =
      swinging_ ? swingAngleAt(swingFrom_, elapsedSince(now, swingAt_), swingMs_)
                : 0;
  swingFrom_ = swingStartAngle(previous, rotation_, owed);
  swingAt_ = now;
  swingMs_ = swingDurationMs(swingFrom_);
  if (!swinging_) {
    swingFrames_ = 0;
    swingFrameUs_ = 0;
  }
  swinging_ = swingMs_ > 0;
  // The glass still holds the old picture at the old quarter: MADCTL changes
  // how the next frame is written, not what is already in GRAM. That frame is
  // the app's, drawn for the new turn; it goes out at swingFrom_ and so stands
  // exactly where the last one did.
  swingShown_ = swingFrom_;
}

// One frame of the swing, or the plain upright frame that lands it. Timed
// from the clock rather than counted, as the slide is, so a slower frame makes
// the swing coarser rather than late.
void BoardHardware::sendSwingFrame(uint32_t now) {
  const uint32_t elapsed = elapsedSince(now, swingAt_);
  if (elapsed >= swingMs_) {
    endSwing();
    canvas_->flush();
    return;
  }
  const uint32_t started = micros();
  swingShown_ = swingAngleAt(swingFrom_, elapsed, swingMs_);
  canvas_->flushTurned(swingTurnFor(swingShown_));
  ++swingFrames_;
  swingFrameUs_ += micros() - started;
}

void BoardHardware::endSwing() {
  if (swinging_ && swingFrames_) {
    Log.printf("[swing] %u frames, %lu us each\n", swingFrames_,
               static_cast<unsigned long>(swingFrameUs_ / swingFrames_));
  }
  swinging_ = false;
}

void BoardHardware::updateSwing(uint32_t now) {
  if (!swinging_) return;
  // The glass went dark under the swing - screen off, or the panel going to
  // sleep - so it lands at once, unseen, and the buffer is sent upright for
  // whatever brings the light back.
  if (backlightDuty_ == 0) {
    endSwing();
    canvas_->flush();
    return;
  }
  if (elapsedSince(now, swingAt_) < swingMs_ &&
      swingAngleAt(swingFrom_, elapsedSince(now, swingAt_), swingMs_) == swingShown_) {
    return;
  }
  sendSwingFrame(now);
}

uint8_t BoardHardware::paletteUsed() const {
  return canvas_ ? canvas_->paletteUsed() : 0;
}

uint8_t BoardHardware::paletteLevel() const {
  return canvas_ ? canvas_->paletteLevel() : 0;
}

void BoardHardware::flushDisplay() {
  LoopStepScope step(LoopStep::Flush);
  // The dip goes down before the flush rather than after it, so the scan of
  // the new frame down the panel happens in the dark half of the curve too.
  // Only from a glass that is settled: a fade, a reveal or a sleeping panel
  // already owns the backlight, and a dim one has nothing harsh to soften.
  bool dipping = false;
  if (dipPending_) {
    dipPending_ = false;
    dipping = reveal_ == Reveal::None && brightness_ == brightnessTarget_ &&
              brightnessTarget_ >= GROUND_DIP_MIN_LEVEL &&
              backlightDuty_ == backlightDuty(brightness_);
    if (dipping) writeBacklight(groundDipDuty(0, backlightDuty(brightnessTarget_)));
  }
  // Arduino_GFX::flush() is an empty virtual, so this is also correct on the
  // unbuffered fallback path where display_ is the panel itself. A swing is
  // only ever started on the buffered path.
  if (swinging_) {
    sendSwingFrame(millis());
  } else {
    display_->flush();
  }
  if (dipping) {
    reveal_ = Reveal::Dip;
    revealAt_ = millis();
  }
  // The palette coarsening is a full rewrite of the buffer inside some drawing
  // call, so it shows only as a slow pass; this names it.
  if (canvas_ && canvas_->paletteLevel() != loggedPaletteLevel_) {
    loggedPaletteLevel_ = canvas_->paletteLevel();
    Log.printf("[display] palette full: colours coarsened to %s, %u held\n",
               loggedPaletteLevel_ == 1 ? "12-bit" : "7-bit",
               static_cast<unsigned>(canvas_->paletteUsed()));
  }
  // Only the app flushes through here, so this is the moment the panel first
  // holds a face rather than the init's fill.
  if (!faceSent_) {
    faceSent_ = true;
    Log.printf("[panel] %lu first face sent\n",
                  static_cast<unsigned long>(millis()));
  }
  // Timed from the flush rather than from the request, so the curve starts on
  // a glass that holds the whole frame and none of it is spent on black.
  if (reveal_ == Reveal::AwaitingFrame) {
    reveal_ = Reveal::Rising;
    revealAt_ = millis();
  }
}

void BoardHardware::revealNextFrame() {
  brightness_ = 0;
  writeBacklight(0);
  reveal_ = Reveal::AwaitingFrame;
  revealAt_ = millis();
}

void BoardHardware::writeBacklight(uint16_t duty) {
  if (duty > BACKLIGHT_DUTY_MAX) duty = BACKLIGHT_DUTY_MAX;
  backlightDuty_ = duty;
  ledcWrite(PIN_LCD_BL, duty);
}

void BoardHardware::setBrightness(uint8_t brightness) {
  brightnessTarget_ = brightness;
}

void BoardHardware::setBrightnessImmediate(uint8_t brightness) {
  reveal_ = Reveal::None;
  brightness_ = brightnessTarget_ = brightness;
  writeBacklight(backlightDuty(brightness_));
}

bool BoardHardware::updatePanel(uint32_t now) {
  if (!bus_) return true;
  // The sequence and its reasons are with panelSleepStep() in CoreLogic.h.
  const PanelStep step =
      // The duty on the pin, not brightness_: the reveal rises with brightness_
      // still at zero, and a panel sent SLPIN under a lit backlight flashes.
      panelSleepStep(panelSleep_, panelWanted_, backlightDuty_ == 0, now);
  panelSleep_ = step.next;
  switch (step.action) {
    case PanelAction::SleepIn:
      bus_->sendCommand(GC9A01_SLPIN);
      Log.printf("[panel] %lu SLPIN\n", static_cast<unsigned long>(now));
      break;
    case PanelAction::SleepOut:
      bus_->sendCommand(GC9A01_SLPOUT);
      Log.printf("[panel] %lu SLPOUT\n", static_cast<unsigned long>(now));
      break;
    case PanelAction::ResendFrame:
      // The back buffer still holds the face, so it goes again as it stands.
      // Unbuffered, the face exists nowhere but in GRAM, so the app is asked
      // to draw it again; that lands on the next loop pass, before this one
      // lets the backlight rise.
      if (canvas_) {
        canvas_->flush();
      } else {
        repaintRequested_ = true;
      }
      Log.printf("[panel] %lu frame re-sent after wake (%s)\n",
                    static_cast<unsigned long>(now),
                    canvas_ ? "buffer" : "repaint");
      break;
    case PanelAction::None:
      break;
  }
  // Logged on the way up only, once per boot and once per wake from screen
  // off. At boot the reveal still decides when the glass actually rises; this
  // is when the panel would allow it. Stamped with millis() rather than the
  // pass's now, which was taken before the app drew, so the line never reads
  // earlier than the face it lights.
  if (step.backlightAllowed && !backlightAllowed_) {
    Log.printf("[panel] %lu backlight may rise\n",
                  static_cast<unsigned long>(millis()));
  }
  backlightAllowed_ = step.backlightAllowed;
  return step.backlightAllowed;
}

void BoardHardware::updateBrightness(uint32_t now) {
  if (!updatePanel(now)) {
    // Asleep or still waking: the backlight stays dark whatever the target,
    // and the fade starts from black once the panel is ready for it.
    // A reveal still waiting for its frame keeps waiting; one already rising
    // is over, and the wake fades in the ordinary way.
    if (reveal_ == Reveal::Rising || reveal_ == Reveal::Dip) reveal_ = Reveal::None;
    if (brightness_ != 0 || backlightDuty_ != 0) {
      brightness_ = 0;
      writeBacklight(0);
    }
    lastBrightnessStepAt_ = now;
    return;
  }
  if (reveal_ == Reveal::AwaitingFrame) {
    // Render flushes on the pass that asked, so this is only ever a guard: a
    // frame that never comes must not leave the glass dark for good.
    if (!elapsedMs(now, revealAt_, 1000)) {
      lastBrightnessStepAt_ = now;
      return;
    }
    reveal_ = Reveal::Rising;
    revealAt_ = now;
  }
  if (reveal_ == Reveal::Dip) {
    const uint32_t elapsed = elapsedSince(now, revealAt_);
    if (brightnessTarget_ == brightness_ && elapsed < GROUND_DIP_MS) {
      writeBacklight(groundDipDuty(elapsed, backlightDuty(brightnessTarget_)));
      lastBrightnessStepAt_ = now;
      return;
    }
    // Finished, or overtaken by a new target - a dim, a wake, the screen
    // going off. brightness_ never moved during the dip, so the ordinary fade
    // simply starts from it; the duty is put back first so that fade begins
    // from the level it believes the glass is at.
    reveal_ = Reveal::None;
    writeBacklight(backlightDuty(brightness_));
    lastBrightnessStepAt_ = now;
  }
  if (reveal_ == Reveal::Rising) {
    const uint32_t elapsed = elapsedSince(now, revealAt_);
    if (brightnessTarget_ != 0 && elapsed < BOOT_REVEAL_MS) {
      writeBacklight(bootRevealDuty(elapsed, BOOT_REVEAL_MS,
                                    backlightDuty(brightnessTarget_)));
      lastBrightnessStepAt_ = now;
      return;
    }
    // Finished, or overtaken by a target of zero. Either way the ordinary fade
    // takes over from the level the glass has actually reached, so a screen
    // turned off mid-reveal fades out rather than being cut.
    reveal_ = Reveal::None;
    brightness_ = static_cast<uint8_t>(
        (static_cast<uint32_t>(backlightDuty_) * 255U + BACKLIGHT_DUTY_MAX / 2) /
        BACKLIGHT_DUTY_MAX);
    if (elapsed >= BOOT_REVEAL_MS && brightnessTarget_ != 0) {
      brightness_ = brightnessTarget_;
    }
    writeBacklight(backlightDuty(brightness_));
    lastBrightnessStepAt_ = now;
  }
  if (brightness_ == brightnessTarget_) {
    lastBrightnessStepAt_ = now;
    return;
  }

  // Step by however many PWM counts the elapsed time has earned rather than by
  // one per call: the loop period varies with Wi-Fi and render work, and a
  // fade tied to it would visibly change speed.
  const bool fadingUp = brightnessTarget_ > brightness_;
  const uint32_t span = fadingUp ? BRIGHTNESS_FADE_IN_MS : BRIGHTNESS_FADE_OUT_MS;
  const uint32_t elapsed = now - lastBrightnessStepAt_;
  uint32_t earned = (elapsed * 255UL) / span;
  if (earned == 0) return;  // Let the remainder accumulate for the next pass.
  if (earned > 255UL) earned = 255UL;
  int32_t steps = static_cast<int32_t>(earned);
  lastBrightnessStepAt_ = now;

  const int32_t remaining = fadingUp
                                ? static_cast<int32_t>(brightnessTarget_) -
                                      static_cast<int32_t>(brightness_)
                                : static_cast<int32_t>(brightness_) -
                                      static_cast<int32_t>(brightnessTarget_);
  if (steps > remaining) steps = remaining;
  brightness_ = static_cast<uint8_t>(static_cast<int32_t>(brightness_) +
                                     (fadingUp ? steps : -steps));
  writeBacklight(backlightDuty(brightness_));
}

uint16_t BoardHardware::sampleBatteryMillivolts() {
  uint16_t reads[BATTERY_SAMPLE_READS];
  for (uint8_t i = 0; i < BATTERY_SAMPLE_READS; ++i) {
    // analogReadMilliVolts(), not analogRead() scaled by 3.3/4096. Waveshare's
    // reference formula is the latter, and the divider it assumes is right -
    // 200k over 100k, so three times what the pin sees. What is not right is
    // the reference it assumes: the ESP32-S3's is nominally 1100 mV but is
    // documented as varying from 1000 to 1200 mV between chips, so the linear
    // form can be some nine per cent out. On a 4.0 V cell that is 0.36 V of
    // error against a curve whose whole useful span is under a volt - enough on
    // its own to put the gauge tens of points wrong on a particular board.
    // analogReadMilliVolts() applies the factory eFuse calibration instead.
    reads[i] = static_cast<uint16_t>(analogReadMilliVolts(PIN_BATTERY_ADC) * 3);
  }
  return medianMillivolts(reads, BATTERY_SAMPLE_READS);
}

void BoardHardware::resetBatteryEstimate(uint32_t now) {
  batteryAnchorHead_ = 0;
  batteryAnchorCount_ = 0;
  batteryDrain_ = BatteryDrain{0, 0};
  // Backdated a whole interval so the first anchor lands on the very next
  // sample rather than a minute late.
  lastBatteryAnchorAt_ = now - BATTERY_ANCHOR_INTERVAL_MS;
}

void BoardHardware::setBatteryPrior(uint16_t centiPerHour) {
  if (centiPerHour == batteryPrior_) return;
  batteryPrior_ = centiPerHour;
  refreshBatteryEstimate();
}

// The figure the surfaces read, from the slope held since the last anchor and
// the prior. Run on every sample, so the minutes fall with the charge between
// anchors, but the repeated median itself only runs when an anchor lands.
void BoardHardware::refreshBatteryEstimate() {
  if (!battery_.valid || battery_.charging) {
    battery_.minutesRemaining = 0;
    battery_.source = BatteryEstimateSource::None;
    battery_.drainCentiPerHour = 0;
    battery_.measuredMinutes = 0;
    return;
  }
  const BatteryRate rate = batteryBlendedRate(batteryDrain_, batteryPrior_);
  const uint32_t centi = batteryRemainingCenti(
      batteryCentiPercentFor(batteryScaled_), battery_.percent);
  battery_.minutesRemaining = batteryMinutesAt(centi, rate.centiPerHour);
  battery_.source = rate.source;
  battery_.drainCentiPerHour =
      static_cast<uint16_t>(rate.centiPerHour > 0xFFFF ? 0xFFFF : rate.centiPerHour);
  battery_.measuredMinutes = static_cast<uint16_t>(batteryDrain_.windowMs / 60000UL);
}

void BoardHardware::updateBattery(uint32_t now) {
  if (battery_.valid &&
      !elapsedMs(now, lastBatterySampleAt_, BATTERY_SAMPLE_INTERVAL_MS)) {
    return;
  }
  lastBatterySampleAt_ = now;

  const uint16_t sample = sampleBatteryMillivolts();
  // Transmit sag, not charge leaving. Dropped rather than averaged in: the
  // radio's peak is around 120 mA and the dip it puts in the cell is both large
  // and brief, so a filter slow enough to absorb it would be too slow to notice
  // a charger. But a rejection that has stood for BATTERY_STUCK_MS is refused
  // anyway: see batterySampleUsable() for why a filter must never be allowed to
  // out-argue every sample that disagrees with it forever.
  const uint32_t sinceAccepted = now - lastBatteryAcceptedAt_;
  if (!batterySampleUsable(batteryScaled_, sample, battery_.valid,
                           sinceAccepted)) {
    // Kept for the reseed below: the highest refused sample is the one taken
    // between transmit bursts, the nearest a loaded run comes to resting.
    if (sample > batteryStuckPeak_) batteryStuckPeak_ = sample;
    return;
  }
  const bool stuck = batteryShouldReseed(battery_.valid, sinceAccepted);
  if (stuck && battery_.valid) {
    // Not the first-ever sample - a recovery from one that had been stuck long
    // enough to distrust. Said once, because it means the reading on the glass
    // has been wrong, possibly for a while, and there is otherwise nothing in
    // the log that would ever say so.
    Log.printf(
        "[battery] gauge stuck %lu ms; was %u mV, resampling at %u mV\n",
        static_cast<unsigned long>(sinceAccepted),
        batteryFilteredMillivolts(batteryScaled_), sample);
  }
  lastBatteryAcceptedAt_ = now;

  if (stuck) {
    // Reseeded rather than filtered a step at a time: the filter's own history
    // is what is wrong here, whether this is the very first sample or a
    // recovery, and a sixty-fourth-at-a-time nudge would spend minutes closing
    // a gap that is already known.
    // Load-aware (item 13): under sustained radio load every sample in the
    // run is a loaded one, and the one that happens to break it can sit well
    // below the resting voltage of an aged cell - low enough to read as
    // critical while the cell still has an hour in it. The run's highest
    // sample is used when it beats this one.
    const uint16_t seed = batteryReseedMillivolts(sample, batteryStuckPeak_);
    batteryScaled_ = batteryScaled(seed);
    batteryChargeSeed(batteryCharge_, seed, now);
    batterySeededAt_ = now;
    resetBatteryEstimate(now);
  } else {
    batteryScaled_ = batteryFilterStep(batteryScaled_, sample);
  }
  batteryStuckPeak_ = 0;

  const uint16_t filtered = batteryFilteredMillivolts(batteryScaled_);
  const bool charging = batteryChargeStep(batteryCharge_, filtered, now);
  if (battery_.valid && battery_.charging && !charging) {
    Log.printf("[battery] charge ended at %u mV\n", filtered);
  }

  const uint8_t measured = batteryPercentFor(filtered);
  const bool settling = !elapsedMs(now, batterySeededAt_, BATTERY_SETTLE_MS);
  battery_.percent = batteryDisplayPercent(battery_.percent, measured, charging,
                                           battery_.valid, settling);
  battery_.millivolts = filtered;
  // A slope measured across a charge describes nothing about the discharge that
  // follows it, and vice versa. Either edge throws the window away.
  if (charging != battery_.charging) resetBatteryEstimate(now);
  battery_.charging = charging;
  battery_.valid = true;

  // Like for like: the backlight's class is tracked on every sample, so the
  // settle window starts at the change itself rather than at the next anchor.
  const bool lit = brightness_ > BATTERY_LOAD_DIM_MAX;
  if (lit != batteryLoadLit_) {
    batteryLoadLit_ = lit;
    batteryLoadChangedAt_ = now;
  }
  // No anchors while the filter is still closing on its seed: those samples
  // describe the seed's distance from the truth, a fall that is all arithmetic.
  if (!charging && !settling &&
      elapsedMs(now, lastBatteryAnchorAt_, BATTERY_ANCHOR_INTERVAL_MS)) {
    lastBatteryAnchorAt_ = now;
    const BatteryLoad load = batteryLoadFor(brightness_, now - batteryLoadChangedAt_);
    batteryAnchors_[batteryAnchorHead_] = BatteryAnchor{
        now, batteryCentiPercentFor(batteryScaled_), static_cast<uint8_t>(load)};
    batteryAnchorHead_ = static_cast<uint8_t>((batteryAnchorHead_ + 1) % BATTERY_ANCHOR_SLOTS);
    if (batteryAnchorCount_ < BATTERY_ANCHOR_SLOTS) ++batteryAnchorCount_;
    BatteryAnchor ordered[BATTERY_ANCHOR_SLOTS];
    const uint8_t oldest = batteryAnchorCount_ < BATTERY_ANCHOR_SLOTS ? 0 : batteryAnchorHead_;
    for (uint8_t i = 0; i < batteryAnchorCount_; ++i) {
      ordered[i] = batteryAnchors_[(oldest + i) % BATTERY_ANCHOR_SLOTS];
    }
    batteryDrain_ = ::batteryMeasuredDrain(ordered, batteryAnchorCount_);
  }
  refreshBatteryEstimate();
}

void BoardHardware::setCpuMhz(uint32_t mhz) {
  if (mhz == cpuMhz_) return;
  // setCpuFrequencyMhz() refuses anything the crystal cannot divide to and
  // leaves the clock where it was. The cache holds the request rather than the
  // result, so a refusal is tried once per change of mind instead of on every
  // pass; the log line says what the chip actually ended up at.
  setCpuFrequencyMhz(mhz);
  const uint32_t actual = getCpuFrequencyMhz();
  if (actual != cpuMhz_) {
    Log.printf("[power] cpu %lu -> %lu MHz\n",
                  static_cast<unsigned long>(cpuMhz_),
                  static_cast<unsigned long>(actual));
  }
  cpuMhz_ = mhz;
}

bool BoardHardware::enterDeepSleep() {
  // Waking from deep sleep is a reset, and a reset before a new image has
  // kept itself is what the bootloader reads as a failed start: it would
  // roll a working update back. Every caller already treats a refusal as
  // "stay at screen off". The window is minutes (UPDATE_CONFIRM_DEADLINE_MS).
  if (Updates.confirming()) {
    Log.println("[power] deep sleep refused: the update is still confirming");
    return false;
  }
  Log.step(LoopStep::Sleep);
  // The last frame before sleep is the one the glass keeps, so it goes out
  // upright even if a swing was still under way.
  if (swinging_) {
    endSwing();
    canvas_->flush();
  }
  // CST816S deep-sleep (A5=3) only wakes through reset, so leave automatic
  // standby enabled. A touch should pull INT low while the controller remains
  // powered by the board's 3V3 rail.
  i2cWrite(CST816S_ADDRESS, 0xFE, 0x00);
  i2cWrite(CST816S_ADDRESS, 0xF9, 0x05);
  delay(15);
  if (digitalRead(PIN_TOUCH_INT) == LOW) {
    Log.println("[power] touch INT stuck low; refusing deep sleep");
    return false;
  }

  const esp_err_t result = esp_sleep_enable_ext0_wakeup(
      static_cast<gpio_num_t>(PIN_TOUCH_INT), 0);
  if (result != ESP_OK) {
    Log.printf("[power] ext0 setup failed: %d\n", result);
    return false;
  }
  // The motion sensor sits on the 3V3 rail and keeps sampling at 125 Hz
  // through deep sleep unless told to stop: CTRL7 = 0 turns the accelerometer
  // and gyro off (the reverse of beginImu()'s 0x03). It is not a wake source,
  // and the wake is a reset, where beginImu() resets and starts it again. The
  // panel is left as screen off leaves it (PANEL_SLEEPS_AT_SCREEN_OFF).
  if (imuAddress_ != 0) i2cWrite(imuAddress_, QMI_CTRL7, 0x00);
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  setBrightnessImmediate(0);
  Serial.flush();
  esp_deep_sleep_start();
  return true;
}
