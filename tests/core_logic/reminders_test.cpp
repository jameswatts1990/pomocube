// Host tests for CoreReminders.h, one of the topic headers CoreLogic.h includes.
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

void testReminders() {
  // -------------------------------------------------------------------------
  // Life-support reminders
  // -------------------------------------------------------------------------
  {
    // Zero is "no interval yet", not "every instant". Both halves of the
    // question are asked through the same two helpers everywhere - the loop,
    // the menu's count and the browser's form - so a reminder that is ticked
    // but unset behaves the same way in all three.
    assert(!lifeSupportArmed(true, 0));
    assert(!lifeSupportArmed(false, 30));
    assert(lifeSupportArmed(true, 30));
    assert(!lifeSupportDue(60UL * 60000UL, 0));
    assert(lifeSupportDue(10UL * 60000UL, 10));
    assert(!lifeSupportDue(10UL * 60000UL - 1UL, 10));

    // The shipped intervals are the ones the product promises: half an hour,
    // half an hour (A62), twenty minutes, and nothing at all for the owner's own.
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Stretch)] == 30);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Hydration)] == 30);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Screen)] == 20);
    assert(LIFE_SUPPORT_DEFAULT_MINUTES[lifeSupportIndex(
               LifeSupportKind::Manual)] == 0);

    // Two reminders falling due together is routine rather than exotic at
    // those defaults - hydration and the screen break coincide every twenty
    // minutes of tracked work - so the order they are shown in is decided
    // once, here, and is the order the browser lists them in.
    bool due[LIFE_SUPPORT_KINDS] = {false, false, false, false};
    assert(firstDueLifeSupport(due) == LIFE_SUPPORT_NONE);
    due[lifeSupportIndex(LifeSupportKind::Screen)] = true;
    due[lifeSupportIndex(LifeSupportKind::Hydration)] = true;
    assert(firstDueLifeSupport(due) ==
           lifeSupportIndex(LifeSupportKind::Hydration));
    due[lifeSupportIndex(LifeSupportKind::Stretch)] = true;
    assert(firstDueLifeSupport(due) ==
           lifeSupportIndex(LifeSupportKind::Stretch));

    // The three fixed reminders carry the product's own name and colour; only
    // the manual one takes the owner's, and it takes it whole.
    assert(strcmp(lifeSupportName(LifeSupportKind::Hydration),
                  "Hydration break") == 0);
    assert(strcmp(lifeSupportName(LifeSupportKind::Manual), "") == 0);
    assert(lifeSupportColour(LifeSupportKind::Screen, T_CORAL) ==
           T_LIFE_SCREEN);
    assert(lifeSupportColour(LifeSupportKind::Manual, T_CORAL) == T_CORAL);
  }

  // -------------------------------------------------------------------------
  // The pulse, and the contrast floor it holds on every step
  // -------------------------------------------------------------------------
  {
    // One pulse per notice: it opens on ink, reaches the colour in the middle,
    // and is back on ink by the end - so the notice never cuts from a lit
    // screen to the timer's dark one.
    assert(lifePulseStep(0) == 0);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS - 1) == 0);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS) == 1);
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS * 3) == LIFE_PULSE_STEPS - 1);
    // The top step is held for two slots, which is what keeps the peak from
    // reading as a flicker at the 250 ms render cadence.
    assert(lifePulseStep(LIFE_PULSE_SLOT_MS * 4) == LIFE_PULSE_STEPS - 1);
    assert(lifePulseStep(LIFE_PULSE_MS - 1) == 0);
    assert(LIFE_PULSE_MS == 2400);

    // Every step is visited by a sampler running at the loop's 250 ms
    // animation cadence. This is the failure an earlier ring breath had: a
    // 1200 ms fade quantised into six steps and then sampled every 250 ms
    // showed four or five of them, and a different four depending on when the
    // screen appeared.
    bool seen[LIFE_PULSE_STEPS] = {false, false, false, false};
    for (uint32_t at = 0; at < LIFE_PULSE_MS; at += 250) {
      seen[lifePulseStep(at)] = true;
    }
    for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) assert(seen[step]);

    // The ends are exact: ink itself, and the colour itself. It reaches
    // the colour itself, because it has to be seen from across the desk.
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, 0) == T_INK);
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, LIFE_PULSE_STEPS - 1) ==
           T_LIFE_HYDRATION);
    // A step past the end is held rather than allowed to overshoot the five
    // bits red is given - the clamp mixRgb565() documents.
    assert(lifePulseTone(T_INK, T_LIFE_HYDRATION, 200) == T_LIFE_HYDRATION);

    // The integer luminance tables have to agree with the real transfer
    // function, since what they decide is whether text is legible.
    assert(luminanceRgb565(0x0000) == 0);
    assert(luminanceRgb565(0xFFFF) == 65535);
    assert(luminanceRgb565(T_PAPER) > luminanceRgb565(T_MUTED));
    assert(luminanceRgb565(T_MUTED) > luminanceRgb565(T_INK));

    // WCAG contrast, computed the way the browser computes it. The tables are
    // an integer restatement of this, and this is what proves the two are the
    // same thing rather than merely similar.
    auto expand5 = [](int v) { return (v << 3) | (v >> 2); };
    auto expand6 = [](int v) { return (v << 2) | (v >> 4); };
    auto channel = [](double v) {
      v /= 255.0;
      return v <= 0.03928 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
    };
    auto trueLuminance = [&](uint16_t colour) {
      const double red = channel(expand5((colour >> 11) & 0x1F));
      const double green = channel(expand6((colour >> 5) & 0x3F));
      const double blue = channel(expand5(colour & 0x1F));
      return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
    };
    auto contrast = [&](uint16_t a, uint16_t b) {
      const double first = trueLuminance(a), second = trueLuminance(b);
      const double high = first > second ? first : second;
      const double low = first > second ? second : first;
      return (high + 0.05) / (low + 0.05);
    };
    for (uint32_t colour = 0; colour <= 0xFFFF; colour += 257) {
      const double integer =
          luminanceRgb565(static_cast<uint16_t>(colour)) / 65535.0;
      assert(fabs(integer - trueLuminance(static_cast<uint16_t>(colour))) <
             0.0005);
    }

    // The shipped grounds are deep enough to carry the icon and the name, and
    // light enough that the step up from ink is a flash rather than a shrug.
    // Both bounds are measured rather than eyeballed.
    const uint16_t shipped[4] = {T_LIFE_STRETCH, T_LIFE_HYDRATION,
                                 T_LIFE_SCREEN, T_LIFE_MANUAL_DEFAULT};
    for (uint16_t ground : shipped) {
      assert(contrast(ground, T_PAPER) >= 4.5);
      assert(contrast(ground, T_INK) >= 2.9);
      // And each is exactly what readableGroundRgb565() leaves it as, so no
      // shipped colour is quietly repainted by the rule that exists for a
      // colour the owner picked.
      assert(readableGroundRgb565(ground, T_INK, T_PAPER) == ground);
      // Four distinct tones, so the pulse is a pulse.
      uint16_t tones[LIFE_PULSE_STEPS];
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        tones[step] = lifePulseTone(T_INK, ground, step);
        for (uint8_t earlier = 0; earlier < step; ++earlier) {
          assert(tones[earlier] != tones[step]);
        }
      }
    }

    // The manual reminder takes any of the 65536 colours the panel can hold,
    // and the icon and name on its notice are paper - so the invariant is
    // brute-forced rather than argued: whatever an owner picks, every step of
    // the pulse it produces carries paper text at 4.5:1 or better.
    //
    // This is the check that makes the free colour picker safe. Without it the
    // failure is a notice nobody can read, on a screen that is up for two
    // seconds, and only for the colours nobody tried.
    uint32_t darkened = 0;
    double worst = 100.0;
    for (uint32_t raw = 0; raw <= 0xFFFF; ++raw) {
      const uint16_t picked = static_cast<uint16_t>(raw);
      const uint16_t ground = readableGroundRgb565(picked, T_INK, T_PAPER);
      if (ground != picked) ++darkened;
      // Idempotent, which matters because validate() runs on every load and
      // every save: a colour that had to be darkened must not be darkened
      // again each time it is read back.
      assert(readableGroundRgb565(ground, T_INK, T_PAPER) == ground);
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        const double ratio =
            contrast(lifePulseTone(T_INK, ground, step), T_PAPER);
        if (ratio < worst) worst = ratio;
        assert(ratio >= 4.5);
      }
    }
    // A little over two thirds of the colour space is too light to carry paper
    // text and is darkened. The figure is asserted loosely, as a guard against
    // the rule silently becoming either a no-op or a repaint of everything.
    assert(darkened > 40000 && darkened < 50000);
    assert(worst >= 4.5);
  }

  // A reminder stands for the owner's seconds, in whole pulses.
  {
    assert(lifeSupportShowMs(LIFE_SHOW_DEFAULT_SECONDS) == 4 * LIFE_PULSE_MS);
    assert(lifeSupportShowMs(LIFE_SHOW_DEFAULT_SECONDS) >= 9000UL);
    // Every value ends on a pulse boundary, so on the ink frame.
    for (uint32_t s = 0; s <= 120; ++s) {
      const uint32_t ms = lifeSupportShowMs(s);
      assert(ms % LIFE_PULSE_MS == 0);
      assert(ms >= LIFE_PULSE_MS);
      assert(lifePulseStep(ms) == 0);
    }
    // Held to the range rather than trusted.
    assert(lifeSupportShowMs(0) == lifeSupportShowMs(LIFE_SHOW_MIN_SECONDS));
    assert(lifeSupportShowMs(9999) == lifeSupportShowMs(LIFE_SHOW_MAX_SECONDS));
    assert(lifeSupportShowMs(LIFE_SHOW_MAX_SECONDS) <= 61000UL);
  }

  // ---- Life-support art -------------------------------------------------------
  {
    // The generated icons are in LifeSupportKind order, one each.
    static_assert(LIFE_SUPPORT_ART_COUNT == LIFE_SUPPORT_KINDS,
                  "one icon per reminder");
    const char* order[LIFE_SUPPORT_KINDS] = {"stretch", "hydration", "screen",
                                             "manual"};
    for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
      assert(strcmp(LIFE_SUPPORT_ART[i].name, order[i]) == 0);
    }
    // Each decodes to exactly LIFE_ART_PX rows through the marks' reader, uses
    // only the indices lifeArtColour() knows, leaves its corners bare so the
    // pulse shows round it, and draws its glint (the top level) somewhere.
    for (const LifeArt& art : LIFE_SUPPORT_ART) {
      MarkRunReader reader(art.runs, art.runBytes);
      uint8_t row[LIFE_ART_PX];
      bool glint = false;
      for (uint16_t y = 0; y < LIFE_ART_PX; ++y) {
        assert(reader.nextRow(row, LIFE_ART_PX));
        for (uint16_t x = 0; x < LIFE_ART_PX; ++x) {
          assert(row[x] <= LIFE_ART_EDGE_DARK);
          if (row[x] == LIFE_ART_LEVELS) glint = true;
        }
        if (y == 0 || y == LIFE_ART_PX - 1) {
          assert(row[0] == 0 && row[LIFE_ART_PX - 1] == 0);
        }
      }
      assert(reader.finished());
      assert(glint);
    }

    auto contrast = [](uint16_t a, uint16_t b) {
      const double la = luminanceRgb565(a) + LUMINANCE_FLARE;
      const double lb = luminanceRgb565(b) + LUMINANCE_FLARE;
      return la > lb ? la / lb : lb / la;
    };
    // The ramp climbs: every level at least as light as the one below, the
    // deepest lighter than the ground it is pulled from, paper inside it and
    // white at its top - for the built-in grounds and for any colour an owner
    // can pick, once readableGroundRgb565() has made it a ground.
    for (uint32_t raw = 0; raw <= 0xFFFF; raw += 7) {
      const uint16_t ground =
          readableGroundRgb565(static_cast<uint16_t>(raw), T_INK, T_PAPER);
      uint32_t previous = 0;
      for (uint8_t level = 0; level < LIFE_ART_LEVELS; ++level) {
        const uint32_t l = luminanceRgb565(lifeArtShade(level, ground, T_PAPER));
        assert(l + 64 >= previous);  // a channel's truncation, no more
        previous = l;
      }
      assert(luminanceRgb565(lifeArtShade(0, ground, T_PAPER)) >
             luminanceRgb565(ground));
      assert(lifeArtShade(LIFE_ART_LEVELS - 1, ground, T_PAPER) == 0xFFFF);
    }
    // The lit half of every icon - the levels from the middle up, which carry
    // the silhouette from across a desk - holds the 3:1 WCAG asks of a
    // graphic against every tone of the pulse, on every built-in ground.
    const uint16_t shipped[4] = {T_LIFE_STRETCH, T_LIFE_HYDRATION,
                                 T_LIFE_SCREEN, T_LIFE_MANUAL_DEFAULT};
    double worst = 100.0;
    for (uint16_t ground : shipped) {
      for (uint8_t level = LIFE_ART_LEVELS / 2; level < LIFE_ART_LEVELS; ++level) {
        for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
          const double ratio = contrast(lifeArtShade(level, ground, T_PAPER),
                                        lifePulseTone(T_INK, ground, step));
          if (ratio < worst) worst = ratio;
        }
      }
    }
    assert(worst >= 3.0);
    // Index 0 is the tone itself, and an edge is its shade halved with it.
    const uint16_t tone = lifePulseTone(T_INK, T_LIFE_SCREEN, 2);
    assert(lifeArtColour(0, T_LIFE_SCREEN, tone, T_PAPER) == tone);
    assert(lifeArtColour(1, T_LIFE_SCREEN, tone, T_PAPER) ==
           lifeArtShade(0, T_LIFE_SCREEN, T_PAPER));
    assert(lifeArtColour(LIFE_ART_EDGE_LIGHT, T_LIFE_SCREEN, tone, T_PAPER) ==
           mixRgb565(lifeArtShade(LIFE_ART_EDGE_LIGHT_SHADE, T_LIFE_SCREEN,
                                  T_PAPER),
                     tone, 0.5f));
    assert(lifeArtColour(LIFE_ART_EDGE_DARK, T_LIFE_SCREEN, tone, T_PAPER) ==
           mixRgb565(lifeArtShade(LIFE_ART_EDGE_DARK_SHADE, T_LIFE_SCREEN,
                                  T_PAPER),
                     tone, 0.5f));
    // What one reminder spends of the indexed canvas across a pulse: nine
    // shades and two edges per tone, the ink tone's edges shared by all four.
    std::vector<uint16_t> seen;
    for (uint16_t ground : shipped) {
      for (uint8_t step = 0; step < LIFE_PULSE_STEPS; ++step) {
        for (uint8_t i = 1; i <= LIFE_ART_EDGE_DARK; ++i) {
          const uint16_t c = lifeArtColour(
              i, ground, lifePulseTone(T_INK, ground, step), T_PAPER);
          bool known = false;
          for (uint16_t s : seen) known = known || s == c;
          if (!known) seen.push_back(c);
        }
      }
    }
    assert(seen.size() <= 64);
  }
}
