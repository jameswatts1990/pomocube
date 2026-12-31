// Host tests for CoreQr.h, one of the topic headers CoreLogic.h includes.
// Called from main() in ../core_logic_test.cpp.

#include "../../ESP32_S3_Pomodoro/CoreLogic.h"
#include "../../ESP32_S3_Pomodoro/FirmwareInfo.h"

#include "../../ESP32_S3_Pomodoro/Theme.h"
#include "../../ESP32_S3_Pomodoro/LifeArt.h"
#include "../../ESP32_S3_Pomodoro/MarkArt.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>
#include "../core_logic_test.h"

void testQr() {
  // The help page's code (About). Checked module for module against segno
  // 1.6.6's matrix for the same codewords and mask, and all eight masks of
  // five texts across versions 1 to 5 were compared the same way when the
  // encoder was written.
  {
    assert(strlen(POMO_HELP_URL) <= qrCapacityBytes(3));
    const QrCode help = qrEncode(POMO_HELP_URL);
    assert(help.version == 3 && help.size == 29 && help.mask == 2);
    static const char* const rows[29] = {
        "11111110010001001111001111111", "10000010110111111100001000001",
        "10111010011100111010001011101", "10111010110101100100101011101",
        "10111010001010001011001011101", "10000010101001011100101000001",
        "11111110101010101010101111111", "00000000000010101000000000000",
        "11111011111011100101110101010", "00101101010000101111001110001",
        "11101111010110110010110110000", "00001000011100110000001111010",
        "01011010110111111101100001100", "10011100011010001001001110001",
        "01111010000011011000100111100", "00011001110010001010001100010",
        "01101110000001100100100001100", "11110101000100000111011110101",
        "10111110110010111010110110100", "10100101110000101011000010010",
        "10111111110111000100111110111", "00000000111101001001100011111",
        "11111110101001111001101011100", "10000010011000110001100010001",
        "10111010100011000100111110101", "10111010110100001010000001111",
        "10111010100011010111001111110", "10000010100010101011100001010",
        "11111110101111100111010000100"};
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(help.module(x, y) == (rows[y][x] == '1'));
      }
    }
    // Outside the code reads light, which is what the quiet zone draws.
    assert(!help.module(29, 0) && !help.module(0, 29));
    // The smallest version that holds the text, and none past version 5.
    assert(qrEncode("A").version == 1 && qrEncode("A").size == 21);
    assert(qrEncode(std::string(17, 'x').c_str()).version == 1);
    assert(qrEncode(std::string(18, 'x').c_str()).version == 2);
    assert(qrEncode(std::string(106, 'x').c_str()).version == 5);
    assert(qrEncode(std::string(107, 'x').c_str()).version == 0);
    // Every forced mask is the mask written, format bits and all.
    for (int mask = 0; mask < 8; ++mask) {
      assert(qrEncode(POMO_HELP_URL, mask).mask == mask);
    }
    // A short text lifted to a larger version, as the glass draws one size.
    // Raising the floor changes nothing for a text already at or above it.
    assert(qrEncode("A", -1, 3).version == 3 && qrEncode("A", -1, 3).size == 29);
    assert(qrEncode(POMO_HELP_URL, -1, 3).version == 3);
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(qrEncode(POMO_HELP_URL, -1, 3).module(x, y) == help.module(x, y));
      }
    }
    assert(qrEncode(std::string(60, 'x').c_str(), -1, 3).version == 4);
    assert(qrEncode("A", -1, 6).version == 0);
  }

  // Device PIN's code: the web app's address, padded to version 3. The
  // matrix below was read back by a QR decoder (zxing-cpp) as the address,
  // with each of the eight masks, before it was pinned here.
  {
    char url[WEB_APP_URL_SIZE];
    webAppUrl("192.168.100.200", url, sizeof(url));
    assert(strcmp(url, "http://192.168.100.200/") == 0);
    webAppUrl("255.255.255.255", url, sizeof(url));
    assert(strcmp(url, "http://255.255.255.255/") == 0);
    assert(qrEncode(url).version == 2);
    webAppUrl("10.0.0.5", url, sizeof(url));
    assert(strcmp(url, "http://10.0.0.5/") == 0);
    webAppUrl("192.168.100.200", url, sizeof(url));
    const QrCode app = qrEncode(url, -1, 3);
    assert(app.version == 3 && app.size == 29 && app.mask == 0);
    static const char* const rows[29] = {
        "11111110001000100111101111111", "10000010010001000011001000001",
        "10111010100100010000101011101", "10111010010011001101101011101",
        "10111010010011001111101011101", "10000010001110111011001000001",
        "11111110101010101010101111111", "00000000100100010001000000000",
        "11101111100010001000011000100", "00010100110111011100001101001",
        "00110110101110111010111110111", "11111000011011101110011101010",
        "01000111101100110010001101011", "10011100101100110010001101101",
        "10010111001001000100100000011", "01000100000100010000110011010",
        "01010010000010001001101000011", "01011001001111011100011100101",
        "10000110010110111010110001011", "01011101111011101111011101010",
        "10110011010100110010111110000", "00000000101100110010100010111",
        "11111110101001000101101011011", "10000010101100010001100011001",
        "10111010111010001000111111011", "10111010001111011101010011000",
        "10111010101110111010110011101", "10000010100011101110110001010",
        "11111110101100110010111001011"};
    for (uint8_t y = 0; y < 29; ++y) {
      for (uint8_t x = 0; x < 29; ++x) {
        assert(app.module(x, y) == (rows[y][x] == '1'));
      }
    }
  }
}
