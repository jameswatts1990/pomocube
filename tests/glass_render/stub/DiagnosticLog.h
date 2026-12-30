#pragma once
// Host stand-in: the log is the Serial stand-in, so the render test still
// reads the firmware's own "[ui] ... needs N px" warnings off it.
#include "Arduino.h"
extern SerialStub& Log;
// The loop-step record is the firmware's own business; the host draws frames.
struct LoopStepScope {
  template <typename T> explicit LoopStepScope(T) {}
};
