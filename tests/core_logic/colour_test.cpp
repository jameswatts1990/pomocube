// Host tests for CoreColour.h, one of the topic headers CoreLogic.h includes.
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

void testColour() {
  // ---------------------------------------------------------------------
  // Colour interchange
  // ---------------------------------------------------------------------
  // The website's tokens must encode to the constants Theme.h declares, or the
  // same side ends up a different colour on the cube and in the browser.
  assert(hex24ToRgb565(0xF3F1EB) == 0xF79D);  // paper
  assert(hex24ToRgb565(0xFBFAF6) == 0xFFDE);  // surface
  assert(hex24ToRgb565(0x141916) == 0x10C2);  // ink
  assert(hex24ToRgb565(0x6F756F) == 0x6BAD);  // muted
  assert(hex24ToRgb565(0xAEB6AF) == 0xADB5);  // muted on ink
  assert(hex24ToRgb565(0xDEDFD8) == 0xDEFB);  // hairline
  assert(hex24ToRgb565(0xE4E5DF) == 0xE73B);  // track
  assert(hex24ToRgb565(0x4F5650) == 0x4AAA);  // label
  assert(hex24ToRgb565(0xDFFF72) == 0xDFEE);  // lime
  assert(hex24ToRgb565(0xD8D0FF) == 0xDE9F);  // lilac
  assert(hex24ToRgb565(0xFF826D) == 0xFC0D);  // coral
  assert(hex24ToRgb565(0xC9EFE1) == 0xCF7C);  // mint
  assert(hex24ToRgb565(0xFFE3DF) == 0xFF1B);  // danger fill
  assert(hex24ToRgb565(0x8D281E) == 0x8943);  // danger ink

  // A colour chosen in the browser is stored as RGB565 and read back out to
  // tint the same card, so the trip has to be lossless in that direction for
  // every representable value - not just the palette.
  for (uint32_t raw = 0; raw <= 0xFFFF; ++raw) {
    const uint16_t colour = static_cast<uint16_t>(raw);
    assert(hex24ToRgb565(rgb565ToHex24(colour)) == colour);
  }
  // Full scale must stay full scale rather than landing on 0xF8F8F8.
  assert(rgb565ToHex24(0xFFFF) == 0xFFFFFF);
  assert(rgb565ToHex24(0x0000) == 0x000000);

  {
    // The light and dark appearances, which are one setting resolving to one
    // palette. Pure arithmetic and a flag, so it belongs here rather than on
    // the glass - and the two claims worth holding are structural rather than
    // aesthetic, which is exactly what a host test can hold.
    // Both new constants are claimed to be EXACTLY encodable, so the panel and
    // the browser quote the same colour for the same token rather than the
    // nearest one. rgb565ToHex24 is the exact inverse, so this is that claim.
    assert(rgb565ToHex24(T_INK_SURFACE) == 0x212821u);
    assert(rgb565ToHex24(T_DANGER_INK_LIGHT) == 0xff9e8cu);

    // Light until a configuration says otherwise - a new cube's says dark, and
    // ConfigStore applies it before the first frame - and unchanged from the
    // palette the product had.
    assert(!themeIsDark());
    assert(theme().groundCalm == T_PAPER);
    assert(theme().text == T_INK);
    assert(theme().muted == T_MUTED);
    assert(theme().hairline == T_HAIRLINE);
    assert(theme().surface == T_SURFACE);
    assert(theme().label == T_LABEL);
    assert(theme().dangerText == T_DANGER_INK);
    assert(theme().brandDisc == T_INK);

    setThemeDark(true);
    assert(themeIsDark());
    // The load-bearing one. The dark calm ground is not merely dark, it is
    // T_GROUND_FOCUS itself - which is what lets drawPill(), drawRing() and
    // drawOrbitPip() reach their ink treatment through the ground_ == T_INK
    // test they already had, with no branch on the setting anywhere in the
    // renderer. If these two ever stop being the same value, every pill on
    // every calm screen silently reverts to its paper styling on a dark
    // ground: a white fill with white text, and nothing to show for it on a
    // machine without a panel attached.
    assert(theme().groundCalm == T_GROUND_FOCUS);
    assert(theme().groundCalm == T_INK);
    // And the text roles arrive at the ink values the focused screens use, so
    // a calm screen in dark reads exactly as the timer beside it does.
    assert(theme().text == T_TEXT_ON_INK);
    assert(theme().muted == T_MUTED_ON_INK);
    assert(theme().hairline == T_TRACK_INK);
    assert(theme().dangerText == T_DANGER_INK_LIGHT);
    // A refusal has to be readable on the ground it is refused on, which the
    // paper danger ink is not: keeping it here would have left "Not saved" at
    // 1.3:1 on the calibration screen.
    assert(theme().dangerText != T_DANGER_INK);
    // The mark's disc must not be the ground it sits on, or the brand mark is
    // a lime ring around nothing.
    assert(theme().brandDisc != theme().groundCalm);

    // The setting is a toggle, so it has to come back.
    setThemeDark(false);
    assert(!themeIsDark());
    assert(theme().groundCalm == T_PAPER);
    assert(theme().text == T_INK);
  }
}
