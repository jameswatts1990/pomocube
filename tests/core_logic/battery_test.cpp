// Host tests for CoreBattery.h, one of the topic headers CoreLogic.h includes.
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

void testBattery() {
  // -------------------------------------------------------------------------
  // Battery
  // -------------------------------------------------------------------------
  {
    // The median rejects the outlier a mean would carry. Eight honest reads
    // around 3850 and one wild conversion: the mean lands 100 mV low, which is
    // eleven points of charge on the curve below.
    uint16_t noisy[BATTERY_SAMPLE_READS] = {3851, 3849, 3850, 3852, 2900,
                                            3848, 3850, 3851, 3849};
    assert(medianMillivolts(noisy, BATTERY_SAMPLE_READS) == 3850);
    // Reordering the caller's array is the documented cost, not a surprise.
    assert(noisy[0] == 2900);

    uint16_t single[1] = {4000};
    assert(medianMillivolts(single, 1) == 4000);
    assert(medianMillivolts(nullptr, 4) == 0);
    assert(medianMillivolts(single, 0) == 0);
  }

  {
    // The curve is monotonic in the direction a cell actually discharges. This
    // is what the old straight line could not go wrong at and the table can:
    // one transposed pair would make the gauge climb as the cube emptied.
    for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
      assert(BATTERY_CURVE[i].millivolts < BATTERY_CURVE[i - 1].millivolts);
      assert(BATTERY_CURVE[i].percent < BATTERY_CURVE[i - 1].percent);
    }
    uint8_t previous = 0;
    for (uint16_t mv = 3200; mv <= 4300; ++mv) {
      const uint8_t percent = batteryPercentFor(mv);
      assert(percent >= previous);
      previous = percent;
    }

    // Both ends clamp rather than wrapping or extrapolating.
    assert(batteryPercentFor(4200) == 100);
    assert(batteryPercentFor(4500) == 100);
    assert(batteryPercentFor(3270) == 0);
    assert(batteryPercentFor(3000) == 0);
    assert(batteryPercentFor(0) == 0);

    // Table points land exactly on themselves.
    for (uint8_t i = 0; i < BATTERY_CURVE_POINTS; ++i) {
      assert(batteryPercentFor(BATTERY_CURVE[i].millivolts) ==
             BATTERY_CURVE[i].percent);
    }
    // And a point between two of them interpolates rather than stepping.
    assert(batteryPercentFor(3830) == 47);

    // The reason the table exists. The old map was
    // (v - 3.30) * 100 / 0.90, which reads 44% at 3.70 V - a cell holding
    // nearer fifteen, and about six hours of runtime that was never there.
    assert(batteryPercentFor(3700) <= 15);
    assert(batteryPercentFor(3700) >= 10);
  }

  {
    // The filter converges. Written on plain millivolts with a divide by 64
    // this loop would stall the moment the gap fell under 64 mV and the gauge
    // would sit permanently short of the truth.
    int32_t scaled = batteryScaled(3700);
    for (int i = 0; i < 2000; ++i) scaled = batteryFilterStep(scaled, 4000);
    assert(batteryFilteredMillivolts(scaled) == 4000);

    // And it is slow: one sample a second, so a step change takes minutes, not
    // the two seconds it would take to make the reading jump on screen again.
    scaled = batteryScaled(3700);
    for (int i = 0; i < 10; ++i) scaled = batteryFilterStep(scaled, 4000);
    assert(batteryFilteredMillivolts(scaled) < 3750);
  }

  {
    // Transmit sag is refused; a rise of the same size is not, because that is
    // a charger being connected and delaying it costs minutes of wrong answer.
    const int32_t settled = batteryScaled(3900);
    assert(!batterySampleUsable(settled, 3700, true, 0));
    assert(batterySampleUsable(settled, 3790, true, 0));
    assert(batterySampleUsable(settled, 4100, true, 0));
    // An unseeded filter takes whatever arrives - it has nothing to judge it
    // against, and that first sample is what seeds it.
    assert(batterySampleUsable(0, 3700, false, 0));

    // The escape valve. A rejection that would otherwise stand forever - the
    // bug this exists to close - is let through once it has stood for
    // BATTERY_STUCK_MS, on the reasoning that a real transmit sag never lasts
    // anywhere near that long.
    assert(!batterySampleUsable(settled, 3700, true, BATTERY_STUCK_MS - 1));
    assert(batterySampleUsable(settled, 3700, true, BATTERY_STUCK_MS));

    // And the escape valve is exactly what decides whether the filter is
    // reseeded outright rather than nudged - a stuck filter's history is not
    // worth stepping towards a sixty-fourth at a time.
    assert(batteryShouldReseed(false, 0));
    assert(!batteryShouldReseed(true, BATTERY_STUCK_MS - 1));
    assert(batteryShouldReseed(true, BATTERY_STUCK_MS));
  }

  {
    // Long breaks: owed on the Nth Pomodoro, never when switched off.
    assert(!longBreakDue(3, 4));
    assert(longBreakDue(4, 4));
    assert(longBreakDue(5, 4));
    assert(!longBreakDue(9, 0));
    // The idle guard and the hyperfocus nudge: zero minutes is off.
    assert(!idleGuardDue(UINT32_MAX, 0));
    assert(!idleGuardDue(90UL * 60000UL - 1UL, 90));
    assert(idleGuardDue(90UL * 60000UL, 90));
    // "Still on?" keeps the timer as it stood at the last touch or movement:
    // the 90 minutes nobody touched the cube are not work.
    assert(idleGuardKeptMs(150UL * 60000UL, 90UL * 60000UL) == 60UL * 60000UL);
    assert(idleGuardKeptMs(60UL * 60000UL, 90UL * 60000UL) == 0);
    assert(idleGuardKeptMs(0, 0) == 0);
    // The webhook posts a phase until one post of it is answered: at once on a
    // change, then every WEBHOOK_RETRY_MS after a failure, never again after
    // a success.
    assert(webhookPostDue("running", "", "", 0));
    assert(!webhookPostDue("running", "running", "running", 0));
    assert(!webhookPostDue("running", "idle", "running", WEBHOOK_RETRY_MS - 1));
    assert(webhookPostDue("running", "idle", "running", WEBHOOK_RETRY_MS));
    assert(webhookPostDue("complete", "idle", "running", 0));
    assert(!webhookPostDue(nullptr, "", "", WEBHOOK_RETRY_MS));
    assert(!hyperfocusDue(UINT32_MAX, 0));
    assert(hyperfocusDue(120UL * 60000UL, 120));
    // A browser's clock is taken only inside a sane window.
    assert(browserClockAcceptable(1798000000LL));
    assert(!browserClockAcceptable(0));
    assert(!browserClockAcceptable(BROWSER_CLOCK_EARLIEST - 1));
    assert(!browserClockAcceptable(BROWSER_CLOCK_LATEST));
    // The low-battery mark and the graceful close. No reading is not a low one,
    // and a charging cell is never low however it reads.
    assert(batteryLow(3700, 15, false));
    assert(!batteryLow(3700, 15, true));
    assert(!batteryLow(0, 0, false));
    assert(!batteryLow(3900, 21, false));
    // The standby mark waits until the cell is strictly below the line.
    assert(batteryLow(3700, 20, false));
    assert(!batteryMarkDue(3700, 20, false));
    assert(batteryMarkDue(3700, 19, false));
    assert(!batteryMarkDue(3700, 19, true));
    assert(!batteryMarkDue(0, 0, false));
    assert(batteryCritical(3440, false));
    assert(batteryCritical(BATTERY_CRITICAL_MV, false));
    assert(!batteryCritical(BATTERY_CRITICAL_MV + 1, false));
    assert(!batteryCritical(3440, true));
    assert(!batteryCritical(0, false));
  }

  {
    // Charging is inferred two ways. A sustained rise off the running minimum:
    assert(batteryChargingInferred(3920, 3890, BATTERY_CHARGE_RISE_MS));
    // ...but not one that has not been held long enough,
    assert(!batteryChargingInferred(3920, 3890, BATTERY_CHARGE_RISE_MS - 1));
    // ...nor one too small to be anything but the filter wandering.
    assert(!batteryChargingInferred(3900, 3890, BATTERY_CHARGE_RISE_MS * 4));
    // A cell at float voltage is charging or has just come off charge, and
    // either way it is full - so no rise is required to say so.
    assert(batteryChargingInferred(4180, 4180, 0));
    assert(!batteryChargingInferred(4140, 4140, 0));
  }

  {
    // The displayed figure never climbs while discharging, however the filter
    // wanders. This is most of what makes the gauge believable.
    assert(batteryDisplayPercent(70, 68, false, true) == 68);
    assert(batteryDisplayPercent(70, 72, false, true) == 70);
    // On charge it tracks freely in both directions.
    assert(batteryDisplayPercent(70, 72, true, true) == 72);
    // And the very first reading is taken as-is rather than clamped against
    // the zero the field was initialised to.
    assert(batteryDisplayPercent(0, 64, false, false) == 64);
    // While the filter settles from its seed it may rise: a seed pulled low by
    // the radio associating is not a figure to defend.
    assert(batteryDisplayPercent(60, 63, false, true, true) == 63);
    assert(batteryDisplayPercent(60, 63, false, true, false) == 60);
    // Three time constants of the filter, so it has closed 95% of the gap.
    assert(BATTERY_SETTLE_MS ==
           3UL * BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS);
  }

  {
    // Both edges of a charge, walked through the tracker the way updateBattery()
    // drives it. A discharging cell first: never charging, the reference
    // following it down.
    BatteryChargeState s;
    batteryChargeSeed(s, 3800, 0);
    uint32_t t = 0;
    for (uint16_t mv = 3800; mv >= 3760; mv -= 5) {
      t += 60000;
      assert(!batteryChargeStep(s, mv, t));
    }
    assert(s.referenceMv == 3760);

    // A charger: a sustained rise off that low is charging.
    const uint32_t lowAt = t;
    assert(!batteryChargeStep(s, 3790, lowAt + BATTERY_CHARGE_RISE_MS - 1));
    assert(batteryChargeStep(s, 3790, lowAt + BATTERY_CHARGE_RISE_MS));
    t = lowAt + BATTERY_CHARGE_RISE_MS;
    // It climbs to full and holds there at constant voltage.
    for (uint16_t mv = 3800; mv <= 4200; mv += 20) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    // Wander well inside the end threshold is still a charge.
    assert(batteryChargeStep(s, 4200 - BATTERY_CHARGE_END_DROP_MV + 1, t += 1000));

    // The cable comes out. This is the regression: the old test measured the
    // rise off the pre-charge low of 3760 mV and so said "charging" until the
    // cell got all the way back down there, hours later.
    assert(!batteryChargeStep(s, 4200 - BATTERY_CHARGE_END_DROP_MV, t += 1000));
    // ...and a cell that came off charge full, still sitting above float, is
    // not put straight back on charge by the float rule.
    for (uint16_t mv = 4165; mv >= 3700; mv -= 5) {
      t += 60000;
      assert(!batteryChargeStep(s, mv, t));
    }

    // Plugged in again later: the rise is measured from the new low.
    const uint32_t secondLow = t;
    assert(batteryChargeStep(s, 3700 + BATTERY_CHARGE_RISE_MV,
                             secondLow + BATTERY_CHARGE_RISE_MS));
  }

  {
    // A cube that boots already on a charger at full has no rise left to show,
    // which is what the float rule is for - until a charge has been seen to end.
    BatteryChargeState s;
    batteryChargeSeed(s, 4190, 0);
    assert(batteryChargeStep(s, 4190, 1000));
    // A stuck-filter reseed starts the tracker over, float rule included.
    assert(!batteryChargeStep(s, 4150, 2000));
    batteryChargeSeed(s, 4180, 3000);
    assert(batteryChargeStep(s, 4180, 4000));
    // Below float with no rise is never charging on its own.
    batteryChargeSeed(s, 4100, 0);
    assert(!batteryChargeStep(s, 4100, BATTERY_CHARGE_RISE_MS * 4));
  }

  {
    // Left on the charger after it finishes: the cell drifts down slowly and
    // is still on charge. The regression was "not charging" with the cable in.
    BatteryChargeState s;
    batteryChargeSeed(s, 4100, 0);
    uint32_t t = 0;
    for (uint16_t mv = 4100; mv <= 4200; mv += 10) {
      t += 60000;
      batteryChargeStep(s, mv, t);
    }
    assert(s.charging);
    // 1 mV a minute, 60 mV in all: past the old whole-charge drop, never past
    // the five-minute one.
    for (uint16_t mv = 4199; mv >= 4140; --mv) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    // Steady there, then the cable comes out: the filtered reading steps
    // down inside the window.
    for (int i = 0; i < 6; ++i) {
      t += 60000;
      assert(batteryChargeStep(s, 4140, t));
    }
    t += 60000;
    assert(batteryChargeStep(s, 4125, t));
    t += 60000;
    assert(!batteryChargeStep(s, 4140 - BATTERY_CHARGE_END_DROP_MV, t));
  }

  {
    // Unplugged too gently to show the step: the floor still ends it.
    BatteryChargeState s;
    batteryChargeSeed(s, 4190, 0);
    assert(batteryChargeStep(s, 4190, 1000));
    uint32_t t = 1000;
    for (uint16_t mv = 4189; mv >= BATTERY_CHARGE_HOLD_FLOOR_MV; --mv) {
      t += 60000;
      assert(batteryChargeStep(s, mv, t));
    }
    assert(!batteryChargeStep(s, BATTERY_CHARGE_HOLD_FLOOR_MV - 1, t + 60000));
  }

  {
    // Below full the old rule stands: a charge mid-way ends on 30 mV under its
    // own peak, however slowly it gets there.
    BatteryChargeState s;
    batteryChargeSeed(s, 3800, 0);
    assert(batteryChargeStep(s, 3800 + BATTERY_CHARGE_RISE_MV, BATTERY_CHARGE_RISE_MS));
    uint32_t t = BATTERY_CHARGE_RISE_MS;
    assert(batteryChargeStep(s, 3900, t += 60000));
    for (uint16_t mv = 3899; mv > 3900 - BATTERY_CHARGE_END_DROP_MV; --mv) {
      t += 600000;
      assert(batteryChargeStep(s, mv, t));
    }
    assert(!batteryChargeStep(s, 3900 - BATTERY_CHARGE_END_DROP_MV, t + 600000));
  }

  {
    // The fractional curve agrees with the whole one at every point and in
    // between, and is clamped at both ends.
    for (uint16_t mv = 3200; mv <= 4250; ++mv) {
      const uint16_t centi = batteryCentiPercentFor(batteryScaled(mv));
      assert(centi / 100 == batteryPercentFor(mv));
    }
    assert(batteryCentiPercentFor(batteryScaled(4300)) == 10000);
    assert(batteryCentiPercentFor(batteryScaled(3000)) == 0);
    // A sixty-fourth of a millivolt moves it, which a whole point never could.
    assert(batteryCentiPercentFor(batteryScaled(3830)) <
           batteryCentiPercentFor(batteryScaled(3830) + 512));
  }

  {
    // Load classes: settling inside the filter's lag, then dim or lit.
    assert(batteryLoadFor(30, 0) == BatteryLoad::Settling);
    assert(batteryLoadFor(30, BATTERY_LOAD_SETTLE_MS - 1) == BatteryLoad::Settling);
    assert(batteryLoadFor(30, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Dim);
    assert(batteryLoadFor(BATTERY_LOAD_DIM_MAX, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Dim);
    assert(batteryLoadFor(BATTERY_LOAD_DIM_MAX + 1, BATTERY_LOAD_SETTLE_MS) == BatteryLoad::Lit);
    // Every preset's timer level counts as dim, so a Pomodoro is one class.
    for (uint8_t i = 0; i < POWER_PRESET_COUNT; ++i) {
      assert(POWER_PRESETS[i].values.timerBrightness <= BATTERY_LOAD_DIM_MAX);
    }
  }

  {
    // Too little to say anything: no anchors, too few, too short a span, a
    // level or rising cell.
    assert(batteryMeasuredDrain(nullptr, 0).centiPerHour == 0);
    BatteryAnchor a[BATTERY_ANCHOR_SLOTS];
    for (uint8_t i = 0; i < 9; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(8000 - i * 10), 0};
    assert(batteryMeasuredDrain(a, 9).centiPerHour == 0);  // eight minutes
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, 8000, 0};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(5000 + i * 5), 0};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
    // Settling anchors vote for nothing, however many there are.
    for (uint8_t i = 0; i < 30; ++i) a[i] = BatteryAnchor{i * 60000U, static_cast<uint16_t>(8000 - i * 9), 2};
    assert(batteryMeasuredDrain(a, 30).centiPerHour == 0);
  }

  {
    // A clean 5.5 %/h fall, a minute apart, reads back as 550.
    BatteryAnchor a[BATTERY_ANCHOR_SLOTS];
    for (uint8_t i = 0; i < 60; ++i) {
      a[i] = BatteryAnchor{1000 + i * 60000U, static_cast<uint16_t>(8000 - (i * 550) / 60), 0};
    }
    const BatteryDrain d = batteryMeasuredDrain(a, 60);
    assert(d.centiPerHour >= 540 && d.centiPerHour <= 560);
    assert(d.windowMs == 59UL * 60000UL);

    // Like for like: lit anchors sit 3 points lower under the extra load. A
    // slope across classes would see a sawtooth; within them the fall is the
    // same 5.5 %/h.
    for (uint8_t i = 0; i < 60; ++i) {
      const bool lit = (i / 7) % 2 == 1;
      a[i] = BatteryAnchor{1000 + i * 60000U,
                           static_cast<uint16_t>(8000 - (i * 550) / 60 - (lit ? 300 : 0)),
                           static_cast<uint8_t>(lit ? 1 : 0)};
    }
    const BatteryDrain mixed = batteryMeasuredDrain(a, 60);
    assert(mixed.centiPerHour >= 520 && mixed.centiPerHour <= 580);

    // A quarter of the anchors wildly wrong - a stuck reading, a reseed - and
    // the repeated median still answers from the rest.
    for (uint8_t i = 0; i < 60; ++i) {
      a[i] = BatteryAnchor{1000 + i * 60000U, static_cast<uint16_t>(8000 - (i * 550) / 60), 0};
      if (i % 4 == 1) a[i].centiPercent = static_cast<uint16_t>(a[i].centiPercent - 1500);
    }
    const BatteryDrain robust = batteryMeasuredDrain(a, 60);
    assert(robust.centiPerHour >= 500 && robust.centiPerHour <= 600);
  }

  {
    // The regression this replaced the whole-point median for. Linear drains
    // from 2.5 to 12 %/h with read noise of up to half a point either way: the
    // estimate must be within 30% of the truth by twenty minutes (half an hour
    // at the slowest) and stay there for four hours. The old estimator, on the same drains, never came within 30% in
    // eight hours at 4-8 %/h and gave no figure at all at 2.5.
    const uint32_t drains[] = {250, 400, 550, 800, 1200};
    for (uint32_t drain : drains) {
      BatteryAnchor ring[BATTERY_ANCHOR_SLOTS];
      uint8_t head = 0, count = 0;
      uint32_t seed = 12345u + drain;
      for (uint32_t minute = 0; minute <= 240; ++minute) {
        seed = seed * 1103515245u + 12345u;
        const int32_t noise = static_cast<int32_t>((seed >> 16) % 101) - 50;
        const int32_t truth = 8000 - static_cast<int32_t>((minute * drain) / 60);
        ring[head] = BatteryAnchor{minute * 60000U + 7, static_cast<uint16_t>(truth + noise), 0};
        head = static_cast<uint8_t>((head + 1) % BATTERY_ANCHOR_SLOTS);
        if (count < BATTERY_ANCHOR_SLOTS) ++count;
        BatteryAnchor ordered[BATTERY_ANCHOR_SLOTS];
        const uint8_t oldest = count < BATTERY_ANCHOR_SLOTS ? 0 : head;
        for (uint8_t i = 0; i < count; ++i) ordered[i] = ring[(oldest + i) % BATTERY_ANCHOR_SLOTS];
        const BatteryDrain d = batteryMeasuredDrain(ordered, count);
        // The slowest drain moves less in twenty minutes than the noise
        // does, so it is held to half an hour; the learned prior answers
        // before then on a cube that has run before.
        if (minute < (drain < 400 ? 30u : 20u)) continue;
        assert(d.centiPerHour > 0);
        const uint16_t shown = batteryMinutesAt(static_cast<uint32_t>(truth), d.centiPerHour);
        const uint32_t real = static_cast<uint32_t>(truth) * 60u / drain;
        assert(shown * 10u >= real * 7u && shown * 10u <= real * 13u);
      }
    }
  }

  {
    // Blending: the prior answers alone, gives way as the window grows, and
    // a measured window of half an hour stands alone.
    const BatteryRate none = batteryBlendedRate(BatteryDrain{0, 0}, 0);
    assert(none.centiPerHour == 0 && none.source == BatteryEstimateSource::None);
    const BatteryRate learned = batteryBlendedRate(BatteryDrain{0, 0}, 500);
    assert(learned.centiPerHour == 500 && learned.source == BatteryEstimateSource::Learned);
    // An implausible prior is ignored rather than quoted.
    assert(batteryBlendedRate(BatteryDrain{0, 0}, 5).source == BatteryEstimateSource::None);
    const BatteryRate half = batteryBlendedRate(BatteryDrain{700, BATTERY_BLEND_FULL_MS / 2}, 500);
    assert(half.centiPerHour == 600 && half.source == BatteryEstimateSource::Measured);
    const BatteryRate full = batteryBlendedRate(BatteryDrain{700, BATTERY_BLEND_FULL_MS}, 500);
    assert(full.centiPerHour == 700);
    assert(batteryBlendedRate(BatteryDrain{700, 60000}, 0).centiPerHour == 700);

    assert(batteryMinutesAt(5000, 0) == 0);
    assert(batteryMinutesAt(5000, 500) == 600);
    assert(batteryMinutesAt(5, 6000) == 1);  // seconds left still reads as time
    assert(batteryMinutesAt(10000, BATTERY_DRAIN_MIN) == BATTERY_ESTIMATE_MAX_MINUTES);
    // Never counted from more than the held figure shows.
    assert(batteryRemainingCenti(1580, 14) == 1499);
    assert(batteryRemainingCenti(1420, 14) == 1420);

    // Learning a quarter at a time; the first measurement whole; nonsense refused.
    assert(batteryLearnStep(0, 600) == 600);
    assert(batteryLearnStep(500, 900) == 600);
    assert(batteryLearnStep(500, 1) == 500);
    assert(batteryLearnStep(500, 99999) == 500);
    assert(batteryProfileFor(0) == 0 && batteryProfileFor(2) == 2);
    assert(batteryProfileFor(PRESET_CUSTOM) == BATTERY_PROFILE_COUNT - 1);
  }

  {
    // The discharge log. Opens off charge at 90% or more with a clock.
    BatteryRunLog log{};
    assert(batteryRunStep(log, false, false, 95, 1, 0) == BatteryRunEvent::None);   // no clock
    assert(batteryRunStep(log, false, false, 80, 1, 1000) == BatteryRunEvent::None);  // too low
    assert(batteryRunStep(log, true, false, 99, 1, 1000) == BatteryRunEvent::None);   // charging
    assert(batteryRunStep(log, false, false, 98, 1, 1000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 60, 1, 1000 + 30000) == BatteryRunEvent::Progress);
    assert(batteryRunStep(log, false, false, 60, 1, 0) == BatteryRunEvent::None);  // clock lost
    assert(batteryRunStep(log, false, false, 12, 1, 1000 + 63600) == BatteryRunEvent::Progress);
    // A charge closes it, at the last sighting.
    assert(batteryRunStep(log, true, false, 12, 1, 1000 + 70000) == BatteryRunEvent::Closed);
    assert(log.runStart == 0 && log.lastSeconds == 63600 && log.lastFrom == 98 &&
           log.lastTo == 12 && log.lastProfile == 1);
    // The critical line closes it too.
    assert(batteryRunStep(log, false, false, 100, 0, 200000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, true, 3, 0, 200000 + 72000) == BatteryRunEvent::Closed);
    assert(log.lastSeconds == 72000 && log.lastTo == 3 && log.lastProfile == 0);
    // A run shorter than half an hour is not a run, and leaves the last one.
    assert(batteryRunStep(log, false, false, 99, 2, 300000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 97, 2, 300600) == BatteryRunEvent::Progress);
    assert(batteryRunStep(log, true, false, 97, 2, 300700) == BatteryRunEvent::Closed);
    assert(log.lastSeconds == 72000);
    // A clock that went backwards past the start drops the run.
    assert(batteryRunStep(log, false, false, 99, 2, 400000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 98, 2, 100) == BatteryRunEvent::Closed);
    assert(log.runStart == 0 && log.lastSeconds == 72000);

    // Power lost with a run open closes it where it was last seen.
    assert(batteryRunStep(log, false, false, 99, 1, 500000) == BatteryRunEvent::Opened);
    assert(batteryRunStep(log, false, false, 40, 1, 500000 + 40000) == BatteryRunEvent::Progress);
    assert(batteryRunPowerLost(log));
    assert(log.runStart == 0 && log.lastSeconds == 40000 && log.lastTo == 40);
    assert(!batteryRunPowerLost(log));

    // Validation of what comes back from flash.
    BatteryRunLog bad{};
    bad.runStart = 500; bad.runSeen = 100; bad.runFrom = 99;
    bad.lastSeconds = 60; bad.lastFrom = 90; bad.lastTo = 10;
    batteryRunValidate(bad);
    assert(bad.runStart == 0 && bad.lastSeconds == 0);
    BatteryRunLog good = log;
    batteryRunValidate(good);
    assert(good.lastSeconds == 40000);

    BatteryLearning learning{};
    learning.version = 9;
    learning.drain[0] = 550;
    learning.drain[1] = 3;       // implausible
    learning.drain[2] = 60000;   // implausible
    batteryLearningValidate(learning);
    assert(learning.version == BATTERY_LEARNING_VERSION);
    assert(learning.drain[0] == 550 && learning.drain[1] == 0 && learning.drain[2] == 0);
  }

  {
    // The browser's three states follow the glass's two predicates exactly.
    assert(batteryLevelFor(3900, 60, false) == BatteryLevel::Fine);
    assert(batteryLevelFor(3720, BATTERY_LOW_PERCENT, false) == BatteryLevel::Low);
    assert(batteryLevelFor(3720, BATTERY_LOW_PERCENT + 1, false) == BatteryLevel::Fine);
    assert(batteryLevelFor(BATTERY_CRITICAL_MV, 2, false) == BatteryLevel::Critical);
    // Charging, or no cell at all, is never a warning.
    assert(batteryLevelFor(BATTERY_CRITICAL_MV, 2, true) == BatteryLevel::Fine);
    assert(batteryLevelFor(0, 0, false) == BatteryLevel::Fine);
    assert(strcmp(batteryLevelCode(BatteryLevel::Low), "low") == 0);
    assert(strcmp(batteryLevelCode(BatteryLevel::Critical), "critical") == 0);
    assert(strcmp(batteryLevelCode(BatteryLevel::Fine), "fine") == 0);

    char chip[BATTERY_WEB_TEXT_SIZE];
    batteryChipText(BatteryLevel::Fine, 60, 300, chip, sizeof(chip));
    assert(chip[0] == '\0');
    batteryChipText(BatteryLevel::Low, 14, 120, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 14% \xC2\xB7 about 2 hours") == 0);
    batteryChipText(BatteryLevel::Low, 14, 0, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 14%") == 0);
    batteryChipText(BatteryLevel::Low, 4, 6, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 4% \xC2\xB7 under 10 minutes") == 0);
    batteryChipText(BatteryLevel::Critical, 3, 6, chip, sizeof(chip));
    assert(strcmp(chip, "Battery 3% \xC2\xB7 closing soon") == 0);
    // The widest it can be still fits whole.
    batteryChipText(BatteryLevel::Low, 100, 89, chip, sizeof(chip));
    assert(strlen(chip) + 1 < sizeof(chip));

    char run[BATTERY_RUN_TEXT_SIZE];
    batteryRunLengthText(63600, run, sizeof(run));
    assert(strcmp(run, "17 h 40 m") == 0);
    batteryRunLengthText(1800, run, sizeof(run));
    assert(strcmp(run, "30 m") == 0);
    batteryRunLengthText(BATTERY_RUN_MAX_SECONDS, run, sizeof(run));
    assert(strcmp(run, "336 h 0 m") == 0);
  }

  {
    char text[BATTERY_TEXT_SIZE];
    batteryRemainingText(0, true, text, sizeof(text));
    assert(strcmp(text, "Charging") == 0);
    // Charging outranks a stale slope rather than quoting it.
    batteryRemainingText(300, true, text, sizeof(text));
    assert(strcmp(text, "Charging") == 0);
    batteryRemainingText(0, false, text, sizeof(text));
    assert(strcmp(text, "Estimating") == 0);
    batteryRemainingText(6, false, text, sizeof(text));
    assert(strcmp(text, "Under 10 minutes") == 0);
    batteryRemainingText(45, false, text, sizeof(text));
    assert(strcmp(text, "About 45 minutes") == 0);
    batteryRemainingText(89, false, text, sizeof(text));
    assert(strcmp(text, "About 89 minutes") == 0);
    batteryRemainingText(90, false, text, sizeof(text));
    assert(strcmp(text, "About 2 hours") == 0);
    batteryRemainingText(540, false, text, sizeof(text));
    assert(strcmp(text, "About 9 hours") == 0);
    // The widest wording the buffer has to hold, at the cap.
    batteryRemainingText(BATTERY_ESTIMATE_MAX_MINUTES, false, text,
                         sizeof(text));
    assert(strlen(text) < BATTERY_TEXT_SIZE);
    // A null destination is ignored rather than dereferenced.
    batteryRemainingText(45, false, nullptr, sizeof(text));

    // The menu entry (A50): time left leads once there is an estimate, and
    // the percentage leads when there is none to lead with.
    char line[BATTERY_MENU_TEXT_SIZE];
    batteryMenuText(64, 200, false, line, sizeof(line));
    assert(strcmp(line, "About 3 hours / 64%") == 0);
    batteryMenuText(8, 6, false, line, sizeof(line));
    assert(strcmp(line, "Under 10 minutes / 8%") == 0);
    batteryMenuText(64, 0, false, line, sizeof(line));
    assert(strcmp(line, "64% / Estimating") == 0);
    batteryMenuText(64, 200, true, line, sizeof(line));
    assert(strcmp(line, "64% / Charging") == 0);
    // The widest it can be, which scripts/check_layout.py samples as
    // "About 89 minutes / 100%" and the buffer has to hold whole.
    batteryMenuText(100, 89, false, line, sizeof(line));
    assert(strcmp(line, "About 89 minutes / 100%") == 0);
  }

  // Batch D, item 13: battery honesty.
  {
    // The reseed after a stuck run takes the least-loaded reading of the run,
    // not whichever sample happened to break it.
    assert(batteryReseedMillivolts(3400, 3580) == 3580);
    assert(batteryReseedMillivolts(3700, 3580) == 3700);
    assert(batteryReseedMillivolts(3400, 0) == 3400);
    // A critical reading closes a session only once it has held.
    assert(!batteryCriticalHeld(0));
    assert(!batteryCriticalHeld(BATTERY_CRITICAL_HOLD_MS - 1));
    assert(batteryCriticalHeld(BATTERY_CRITICAL_HOLD_MS));
    // A new session is refused at critical, never on charge.
    assert(!sessionStartAllowed(3400, false));
    assert(sessionStartAllowed(3400, true));
    assert(sessionStartAllowed(3800, false));
    assert(sessionStartAllowed(0, false));  // no reading is not a flat cell
  }
}
