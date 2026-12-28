#pragma once

#include <stdint.h>

constexpr char POMO_FIRMWARE_VERSION[] = "0.10.0";
// The prefix of each cube's own name, pomocube-xxxx (see cubeHostname() in
// CoreLogic.h), and the shared name every cube used to claim. That shared name
// is still answered as an mDNS alias in the release that introduced per-cube
// names, so bookmarks keep working; drop the alias in the release after it
// (Connectivity::updateMdns).
constexpr char POMO_MDNS_HOSTNAME[] = "pomocube";
constexpr uint32_t POMO_CONFIG_SCHEMA_VERSION = 14;
