#include "Buzzer.h"

#include "CoreLogic.h"
#include "DiagnosticLog.h"

namespace {
constexpr uint8_t BUZZER_DUTY_BITS = 10;
// Beyond this, a step's end is reckoned from when the loop noticed it. Two
// idle passes (LOOP_IDLE_DELAY_MS) of slack.
constexpr uint32_t BUZZER_LATE_PASS_MS = 20;
}

void Buzzer::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, OUTPUT);
  digitalWrite(pin_, LOW);
}

bool Buzzer::play(const BuzzerNote* notes, uint8_t count, uint16_t gapMs) {
  if (pin_ == 0xFF || notes == nullptr || count == 0) return false;
  if (count > MAX_NOTES) count = MAX_NOTES;
  for (uint8_t i = 0; i < count; ++i) notes_[i] = notes[i];
  count_ = count;
  gapMs_ = gapMs;
  index_ = 0;
  inGap_ = false;

  if (!attached_) {
    // The first audible note's frequency, so the attach itself costs no
    // retune. Any frequency would do: the resolution alone keeps the buzzer
    // off the backlight's timer (Buzzer.h).
    uint32_t freq = 1000;
    for (uint8_t i = 0; i < count_; ++i) {
      if (notes_[i].frequencyHz) {
        freq = notes_[i].frequencyHz;
        break;
      }
    }
    if (!ledcAttach(pin_, freq, BUZZER_DUTY_BITS)) {
      Log.printf("[buzzer] LEDC attach failed on GPIO%u\n", pin_);
      release();
      return false;
    }
    attached_ = true;
  }
  active_ = true;
  startStep(millis());
  return true;
}

bool Buzzer::playTone(uint16_t frequencyHz, uint16_t durationMs) {
  const BuzzerNote note = {frequencyHz, durationMs};
  return play(&note, 1);
}

void Buzzer::stop() {
  active_ = false;
  release();
}

void Buzzer::startStep(uint32_t now) {
  stepStartedAt_ = now;
  if (inGap_) {
    ledcWriteTone(pin_, 0);
    stepMs_ = gapMs_;
  } else {
    ledcWriteTone(pin_, notes_[index_].frequencyHz);  // 0 writes zero duty
    stepMs_ = notes_[index_].durationMs;
  }
}

void Buzzer::update(uint32_t now) {
  if (!active_ || !elapsedMs(now, stepStartedAt_, stepMs_)) return;

  if (!inGap_ && gapMs_ > 0 && index_ + 1 < count_) {
    inGap_ = true;
  } else {
    inGap_ = false;
    if (++index_ >= count_) {
      stop();
      return;
    }
  }
  // From the step's planned end, so the few milliseconds a pass is late do not
  // pile up across a sequence. A pass that is far later (a frame, a web
  // request) restarts the clock instead: timing from the planned end would
  // leave every later step already due, and each would sound for one pass.
  const uint32_t plannedEnd = stepStartedAt_ + stepMs_;
  startStep(elapsedMs(now, plannedEnd, BUZZER_LATE_PASS_MS) ? now : plannedEnd);
}

void Buzzer::release() {
  if (pin_ == 0xFF) return;
  if (attached_) {
    ledcWriteTone(pin_, 0);
    ledcDetach(pin_);
    attached_ = false;
  }
  // Detaching hands the pin back to GPIO without defining its level, so it is
  // driven LOW explicitly.
  pinMode(pin_, OUTPUT);
  digitalWrite(pin_, LOW);
}
