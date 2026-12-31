#pragma once

#include <Arduino.h>

// A passive piezo or magnetic buzzer on one GPIO, driven by LEDC as a square
// wave. Everything is non-blocking: play() or playTone() starts the sound and
// update() moves it on from loop(), so a tone never holds up the render path.
//
// The pin is attached to LEDC only while something is playing. Between tones
// the duty is zero, and once a sequence ends the channel is detached and the
// pin is driven LOW. Nothing then holds a timer or leaves the transducer biased.
//
// LEDC timer sharing: core 3.x puts a new attachment on any timer that already
// runs at the same frequency and resolution, and ledcWriteTone() retunes the
// whole timer. The backlight runs at 5 kHz with BACKLIGHT_DUTY_BITS (12), so the
// buzzer attaches at BUZZER_DUTY_BITS (10, the width ledcWriteTone() itself
// uses). That keeps it on a timer of its own, and a tone can never change the
// backlight's PWM.

struct BuzzerNote {
  uint16_t frequencyHz;  // 0 is a rest: silent for durationMs
  uint16_t durationMs;
};

class Buzzer {
 public:
  static constexpr uint8_t MAX_NOTES = 16;

  void begin(uint8_t pin);

  // Starts a sequence, replacing anything already playing. The notes are
  // copied, so the caller's array may be temporary. A sequence longer than
  // MAX_NOTES is cut short. gapMs of silence follows every note except the last.
  bool play(const BuzzerNote* notes, uint8_t count, uint16_t gapMs = 0);
  bool playTone(uint16_t frequencyHz, uint16_t durationMs);

  // Silences the buzzer at once and leaves the pin LOW.
  void stop();

  void update(uint32_t now);
  bool busy() const { return active_; }

 private:
  void startStep(uint32_t now);
  void release();

  uint8_t pin_ = 0xFF;
  bool attached_ = false;
  bool active_ = false;
  bool inGap_ = false;
  BuzzerNote notes_[MAX_NOTES] = {};
  uint8_t count_ = 0;
  uint8_t index_ = 0;
  uint16_t gapMs_ = 0;
  uint32_t stepStartedAt_ = 0;
  uint32_t stepMs_ = 0;
};
