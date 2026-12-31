#pragma once

#include <stdint.h>

constexpr char POMO_FIRMWARE_VERSION[] = "2.0.0";
// The cube's web address, http://pomocube.local/, and its DHCP hostname. The
// same on every cube; only the setup network carries a per-board suffix.
constexpr char POMO_MDNS_HOSTNAME[] = "pomocube";
constexpr uint32_t POMO_CONFIG_SCHEMA_VERSION = 22;
// The browser installer, which README.md sends owners to, and its help for a
// cube already set up: the page About's code opens (qrEncode() in
// CoreLogic.h). Never fetched by the cube. The help address must stay inside
// what a version 3 code holds - 53 bytes - or the code grows a size and its
// modules shrink; core_logic_test.cpp holds it there.
constexpr char POMO_INSTALLER_URL[] = "https://jameswatts1990.github.io/pomocube/";
constexpr char POMO_HELP_URL[] = "https://jameswatts1990.github.io/pomocube/#help";
