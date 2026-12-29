#pragma once
#include <cstdint>
// Host stand-in. ConfigStore.cpp draws its PIN and password from this.
uint32_t esp_random();
