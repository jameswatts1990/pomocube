#pragma once
#include <cstdint>
// Host stand-in. ConfigStore.cpp draws its PIN and password from this.
uint32_t esp_random();
// AppController reads why the cube started, to close a battery run a power
// loss cut short. The host always starts as if from a software restart.
typedef enum { ESP_RST_UNKNOWN = 0, ESP_RST_POWERON = 1, ESP_RST_SW = 3, ESP_RST_BROWNOUT = 15 } esp_reset_reason_t;
inline esp_reset_reason_t esp_reset_reason() { return ESP_RST_SW; }
