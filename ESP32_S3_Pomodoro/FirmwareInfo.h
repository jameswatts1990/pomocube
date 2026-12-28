#pragma once

#include <stdint.h>

constexpr char POMO_FIRMWARE_VERSION[] = "0.12.0";
// The prefix of each cube's own name, pomocube-xxxx (see cubeHostname() in
// CoreLogic.h), and the shared name every cube used to claim. 0.11.0 answered
// that shared name as an mDNS alias for one release; 0.12.0 no longer does.
constexpr char POMO_MDNS_HOSTNAME[] = "pomocube";
constexpr uint32_t POMO_CONFIG_SCHEMA_VERSION = 16;
