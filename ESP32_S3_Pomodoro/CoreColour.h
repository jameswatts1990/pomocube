#pragma once

// Colour: blending, luminance, the backlight's duty, the ground dip, and
// the interchange between RGB565 and the web's hex.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Colour blending
// ---------------------------------------------------------------------------
// Linear blend of two RGB565 values, each channel at its own bit depth. The
// clamp is load-bearing rather than defensive: an amount above one overshoots
// the five bits red is given, and the carry lands in green, so an unclamped
// 1.5 towards mint returns a dark blue-grey rather than a brighter mint. It
// lives here rather than in AppController.cpp so a host test can prove that.
constexpr uint16_t mixRgb565(uint16_t from, uint16_t to, float amount) {
  const float a = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount);
  const int32_t fr = (from >> 11) & 0x1F;
  const int32_t fg = (from >> 5) & 0x3F;
  const int32_t fb = from & 0x1F;
  const int32_t tr = (to >> 11) & 0x1F;
  const int32_t tg = (to >> 5) & 0x3F;
  const int32_t tb = to & 0x1F;
  return static_cast<uint16_t>(
      ((fr + static_cast<int32_t>((tr - fr) * a)) << 11) |
      ((fg + static_cast<int32_t>((tg - fg) * a)) << 5) |
      (fb + static_cast<int32_t>((tb - fb) * a)));
}

// ---------------------------------------------------------------------------
// The boot reveal: the backlight, not the paint
// ---------------------------------------------------------------------------
// The brand mark rising out of a dark glass. It is the one fade on the device
// that has to be smooth rather than merely quick, and DESIGN.md 10 rules out
// doing it with colour, so the frame is drawn whole with the backlight off and
// only the light behind it moves.
//
// Two curves, one inside the other. Time is eased with a smoothstep, so the
// light leaves black gently and settles without a visible stop. That eased
// value is treated as perceived lightness and cubed into backlight duty,
// because the eye's lightness is roughly the cube root of luminance: a linear
// duty ramp looks like a jump out of black followed by a long plateau, which is
// exactly the ordinary 250 ms fade-up and exactly what this is not.
//
// The cube is also why the backlight runs at BACKLIGHT_DUTY_BITS rather than at
// eight: the bottom of a cubed ramp spends a quarter of its time below 1/255,
// and at eight bits that quarter arrives as a few visible steps out of black.
constexpr uint32_t BOOT_REVEAL_MS = 1400UL;

constexpr uint8_t BACKLIGHT_DUTY_BITS = 12;

constexpr uint16_t BACKLIGHT_DUTY_MAX = (1U << BACKLIGHT_DUTY_BITS) - 1U;

// A 0-255 brightness level as a full-resolution duty, end to end: 0 stays 0 and
// 255 reaches BACKLIGHT_DUTY_MAX, so the ordinary levels light the glass
// exactly as they did at eight bits.
constexpr uint16_t backlightDuty(uint8_t level) {
  return static_cast<uint16_t>((static_cast<uint32_t>(level) *
                                BACKLIGHT_DUTY_MAX + 127U) / 255U);
}

// The duty the reveal has reached `elapsed` ms in, towards `targetDuty`.
// Integer throughout, in 1/1024ths, so the host test and the board agree to
// the count.
constexpr uint16_t bootRevealDuty(uint32_t elapsed, uint32_t duration,
                                  uint16_t targetDuty) {
  if (duration == 0 || elapsed >= duration) return targetDuty;
  const uint64_t t = static_cast<uint64_t>(elapsed) * 1024U / duration;
  const uint64_t eased = t * t * (3U * 1024U - 2U * t) / (1024U * 1024U);
  return static_cast<uint16_t>(targetDuty * eased * eased * eased /
                               (1024ULL * 1024ULL * 1024ULL));
}

static_assert(backlightDuty(0) == 0 && backlightDuty(255) == BACKLIGHT_DUTY_MAX,
              "the ordinary levels must keep both ends of the range");

static_assert(bootRevealDuty(0, BOOT_REVEAL_MS, 4000) == 0 &&
                  bootRevealDuty(BOOT_REVEAL_MS, BOOT_REVEAL_MS, 4000) == 4000,
              "the reveal starts dark and ends exactly on its target");

static_assert(bootRevealDuty(BOOT_REVEAL_MS / 2, BOOT_REVEAL_MS, 4096) == 512,
              "halfway in time is halfway in lightness, an eighth in duty");

// ---------------------------------------------------------------------------
// Relative luminance, in integers
// ---------------------------------------------------------------------------
// The sRGB transfer function applied to each channel at its own bit depth and
// scaled to 0..65535, so a colour's WCAG relative luminance can be had on the
// render path without powf(). 192 bytes of flash for the two tables, and the
// answer is the real one rather than a gamma-2 approximation - which matters
// because the thing it decides is whether text is legible, and a proxy that is
// wrong by a few percent either refuses colours that were fine or accepts ones
// that are not.
constexpr uint16_t SRGB_LIN5[32] = {
        0,   159,   340,   599,   997,  1453,  2013,  2681,
     3570,  4488,  5530,  6700,  8177,  9635, 11235, 12980,
    15122, 17187, 19407, 21787, 24658, 27386, 30282, 33350,
    37008, 40449, 44069, 47871, 52369, 56567, 60955, 65535,
};

constexpr uint16_t SRGB_LIN6[64] = {
        0,    80,   159,   241,   340,   458,   599,   761,
      947,  1156,  1391,  1651,  1937,  2250,  2592,  2961,
     3464,  3900,  4366,  4864,  5392,  5953,  6547,  7174,
     7834,  8528,  9258, 10022, 10822, 11658, 12530, 13440,
    14629, 15623, 16656, 17727, 18837, 19987, 21177, 22407,
    23678, 24990, 26344, 27739, 29176, 30656, 32179, 33745,
    35764, 37429, 39138, 40891, 42690, 44534, 46423, 48359,
    50341, 52369, 54445, 56567, 58737, 60955, 63221, 65535,
};

// 0..65535, matching the tables above.
constexpr uint32_t luminanceRgb565(uint16_t colour) {
  return (2126UL * SRGB_LIN5[(colour >> 11) & 0x1F] +
          7152UL * SRGB_LIN6[(colour >> 5) & 0x3F] +
          722UL * SRGB_LIN5[colour & 0x1F]) /
         10000UL;
}

// WCAG's 0.05 flare term, in the same units.
constexpr uint32_t LUMINANCE_FLARE = 3277;

// The brightest ground the given text colour can sit on and still clear 4.5:1.
// Expressed as a division by nine halves rather than by 4.5 so it stays integer
// arithmetic; the rounding is towards the safe side.
constexpr uint32_t maxGroundLuminance(uint16_t textColour) {
  return (luminanceRgb565(textColour) + LUMINANCE_FLARE) * 2UL / 9UL -
         LUMINANCE_FLARE;
}

// ---------------------------------------------------------------------------
// The ground dip: a change of register hidden behind the backlight
// ---------------------------------------------------------------------------
// The harshest thing the glass does is cut from a paper screen to an ink one,
// or back, at full duty: a whole disc jumping from #f3f1eb to #141916, and the
// flush that carries it scanning down the panel over some 15 ms. DESIGN.md 10
// says to move the backlight rather than the paint wherever an animation only
// has to soften something, so this does: the duty drops before the new frame
// is flushed and rises back to the owner's level over GROUND_DIP_MS. Nothing
// is drawn for it, it takes no palette slot, and it only ever lowers the light.
//
// The floor is a lightness, not a duty, for the reason bootRevealDuty() works
// in lightness: the eye reads the cube of duty as brightness, so 72% lightness
// is about 37% duty and reads as a dip rather than a blackout. The rise is
// eased in time and cubed into duty, which makes it even to the eye.
constexpr uint32_t GROUND_DIP_MS = 180UL;

constexpr uint16_t GROUND_DIP_FLOOR_LIGHTNESS = 737;  // of 1024, about 72%

// Below this level the dip is skipped altogether. The dim faces sit at 20 to
// 50, and a third of those is near enough black to read as the screen failing
// rather than as softness; a dim glass is also not bright enough for the cut
// to be harsh in the first place.
constexpr uint8_t GROUND_DIP_MIN_LEVEL = 64;

constexpr uint16_t groundDipDuty(uint32_t elapsed, uint16_t targetDuty) {
  if (elapsed >= GROUND_DIP_MS) return targetDuty;
  const uint64_t t = static_cast<uint64_t>(elapsed) * 1024U / GROUND_DIP_MS;
  const uint64_t eased = t * t * (3U * 1024U - 2U * t) / (1024U * 1024U);
  const uint64_t light = GROUND_DIP_FLOOR_LIGHTNESS +
                         (1024U - GROUND_DIP_FLOOR_LIGHTNESS) * eased / 1024U;
  return static_cast<uint16_t>(targetDuty * light * light * light /
                               (1024ULL * 1024ULL * 1024ULL));
}

// Which side of the line a ground sits on. Halfway in relative luminance, which
// puts paper and every accent on the light side and ink, ink surface and the
// four life-support grounds on the dark one.
constexpr bool groundIsLight(uint16_t colour) {
  return luminanceRgb565(colour) >= 32768UL;
}

// A dip is wanted only when the frame about to go out changes register. Two
// paper screens, or two ink ones, share a ground and the cut between them is
// only the content changing, which needs no hiding.
constexpr bool groundDipWanted(uint16_t shownGround, uint16_t nextGround) {
  return groundIsLight(shownGround) != groundIsLight(nextGround);
}

static_assert(groundDipDuty(0, 4095) < 4095 / 2 &&
                  groundDipDuty(0, 4095) > 4095 / 4,
              "the dip lands between a quarter and a half of the duty");

static_assert(groundDipDuty(GROUND_DIP_MS, 4095) == 4095 &&
                  groundDipDuty(UINT32_MAX, 4095) == 4095,
              "the dip ends exactly on the owner's level and never above it");

// A colour the owner picked, darkened towards ink until light text clears the
// contrast floor on it - and returned untouched when it already does.
//
// The manual reminder takes any of the 65536 colours the panel can hold, and
// the icon and name on its notice are paper, so a pale choice would be paper
// text on a near-paper ground. The alternative to darkening the colour was
// switching the text colour partway up the pulse, which is a face changing its
// mind in front of the owner. This is applied on the way INTO storage, in
// ConfigStore::validate(), so the browser shows back the colour the cube will
// actually paint - the same bargain the side colours already make with RGB565
// quantisation - and the renderer has nothing to decide.
//
// Idempotent by construction: a colour that clears the floor leaves the loop
// immediately, so validating twice cannot darken it twice. Four steps is the
// most any colour needs, measured over all 65536; the bound is eight.
constexpr uint16_t readableGroundRgb565(uint16_t colour, uint16_t ink,
                                        uint16_t textColour) {
  const uint32_t ceiling = maxGroundLuminance(textColour);
  uint16_t ground = colour;
  for (uint8_t step = 0; step < 8 && luminanceRgb565(ground) > ceiling;
       ++step) {
    ground = mixRgb565(ground, ink, 0.25f);
  }
  return ground;
}

// ---------------------------------------------------------------------------
// Colour interchange
// ---------------------------------------------------------------------------
// Activity colours are stored as RGB565 because that is what the panel takes,
// but the web form edits them as a 24-bit CSS hex value and the dashboard needs
// the same value to tint its cards. One conversion pair serves both, so the
// cube and the browser cannot disagree about what a side looks like.
//
// The expansion replicates each channel's high bits into its low ones rather
// than shifting in zeros, so full scale stays full scale (0x1F -> 0xFF, not
// 0xF8) and rgb565ToHex24 -> hex24ToRgb565 is exactly the identity.

constexpr uint32_t rgb565ToHex24(uint16_t colour) {
  const uint32_t r5 = (colour >> 11) & 0x1F;
  const uint32_t g6 = (colour >> 5) & 0x3F;
  const uint32_t b5 = colour & 0x1F;
  return (((r5 << 3) | (r5 >> 2)) << 16) | (((g6 << 2) | (g6 >> 4)) << 8) |
         ((b5 << 3) | (b5 >> 2));
}

constexpr uint16_t hex24ToRgb565(uint32_t hex) {
  return static_cast<uint16_t>(((((hex >> 16) & 0xFF) >> 3) << 11) |
                               ((((hex >> 8) & 0xFF) >> 2) << 5) |
                               ((hex & 0xFF) >> 3));
}

// A side colour's floor (A4). The colour is the activity name's on the ink
// timer face, and the fill under ink text in the browser and on paper pills,
// so it has to clear 4.5:1 against ink. The reminder grounds are darkened
// towards ink for paper text; a side colour is lightened towards paper for ink.
constexpr uint32_t minAccentLuminance(uint16_t ink) {
  return (luminanceRgb565(ink) + LUMINANCE_FLARE) * 9UL / 2UL -
         LUMINANCE_FLARE + 1UL;
}

// Idempotent for the reason readableGroundRgb565() is. Twelve steps is
// enough for pure black against this ink; the host test walks the range.
constexpr uint16_t readableAccentRgb565(uint16_t colour, uint16_t ink,
                                        uint16_t paper) {
  uint16_t accent = colour;
  for (uint8_t step = 0;
       step < 12 && luminanceRgb565(accent) < minAccentLuminance(ink); ++step) {
    accent = mixRgb565(accent, paper, 0.25f);
  }
  return accent;
}
