#pragma once

#include <stdint.h>

constexpr char POMO_FIRMWARE_VERSION[] = "0.15.0";
// The cube's web address, http://pomocube.local/, and its DHCP hostname. The
// same on every cube; only the setup network carries a per-board suffix.
constexpr char POMO_MDNS_HOSTNAME[] = "pomocube";
constexpr uint32_t POMO_CONFIG_SCHEMA_VERSION = 19;
