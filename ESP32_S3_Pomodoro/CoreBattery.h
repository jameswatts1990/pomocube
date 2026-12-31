#pragma once

// The battery: sampling, filtering, charge, the figure shown, and the time
// remaining, measured and learned.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------
// What the cube can honestly say about its own cell, given one voltage divider
// and no fuel gauge. Three separate problems live here, and they were being
// answered by a single subtraction:
//
//   1. The reading moves. Wi-Fi transmit peaks pull the cell down through its
//      internal resistance, and the old gauge sampled on demand - twelve reads
//      in a tight loop, taken at the moment the radio was sending the very page
//      that would display them. The sag is always downward, which is what makes
//      it separable from the cell actually emptying.
//   2. The reading was uncalibrated. See BoardHardware::sampleBattery() for
//      that half; it is a property of the ADC, not of the arithmetic here.
//   3. Volts are not charge. A lithium cell spends about half its capacity
//      between 3.70 and 3.90 V, so a straight line across the range is wrong
//      where it matters most - at 3.70 V the old map read 44% of a cell holding
//      nearer 15%, and promised the better part of an hour that was not there.
//
// All of it is pure, so the host tests can walk a discharge that would take a
// day on the bench.

// Sampling cadence. Slow on purpose: nothing here needs to be timely, and a
// once-a-second sample is what lets the filter below be as heavy as it is.
constexpr uint32_t BATTERY_SAMPLE_INTERVAL_MS = 1000;

// How far below the filtered value a sample has to fall before it is read as
// transmit sag rather than as charge leaving. Only downward: an upward step of
// the same size is a charger being connected, and rejecting that would delay
// the charge detection below by minutes.
constexpr uint16_t BATTERY_SAG_REJECT_MV = 120;

// The escape valve the rule above needs and did not have. Rejecting on the
// FILTERED value rather than on the last sample means a filter that starts out
// wrong - one noisy first read seeding it high, say - has nothing that ever
// disagrees with it: every honest sample after that sits below the stuck
// value by more than the threshold and is refused forever, and the gauge
// reports a frozen, too-high reading for as long as the cube runs. A real
// transmit sag lasts tens of milliseconds; a rejection that has stood for this
// long is not one, and the filter's own history is what is wrong.
constexpr uint32_t BATTERY_STUCK_MS = 30000;

// How many reads make one sample. A median, not a mean: the S3's ADC throws the
// occasional wild single conversion, and a mean carries that outlier into the
// filter where a median discards it outright. Odd, so the middle is a reading
// the hardware actually returned rather than the average of two.
constexpr uint8_t BATTERY_SAMPLE_READS = 9;

// Reorders the caller's scratch array - it has no storage of its own and the
// caller has no further use for the order. Insertion sort because nine elements
// is below where anything cleverer starts paying for itself.
inline uint16_t medianMillivolts(uint16_t* samples, uint8_t count) {
  if (!samples || count == 0) return 0;
  for (uint8_t i = 1; i < count; ++i) {
    const uint16_t key = samples[i];
    uint8_t j = i;
    while (j > 0 && samples[j - 1] > key) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = key;
  }
  // For an even count this is the upper of the two middles, which is the
  // conservative choice here: the noise this rejects is downward.
  return samples[count / 2];
}

// The filter runs in fixed point because the obvious form does not converge.
// Written as filtered += (sample - filtered) / 64 on plain millivolts, every
// difference smaller than 64 mV truncates to zero and the gauge sticks - which
// is every difference that matters once it has settled. Holding the state
// scaled by 1024 keeps a 1 mV step worth 16 units after the division.
constexpr int32_t BATTERY_FILTER_SCALE = 1024;

// Alpha of 1/64 at one sample a second is a time constant near a minute.
constexpr int32_t BATTERY_FILTER_DIVISOR = 64;

constexpr int32_t batteryScaled(uint16_t millivolts) {
  return static_cast<int32_t>(millivolts) * BATTERY_FILTER_SCALE;
}

constexpr uint16_t batteryFilteredMillivolts(int32_t scaled) {
  if (scaled <= 0) return 0;
  // Rounded rather than truncated, so a filter settled just under a millivolt
  // boundary does not read a whole millivolt low for as long as it sits there.
  return static_cast<uint16_t>((scaled + BATTERY_FILTER_SCALE / 2) /
                               BATTERY_FILTER_SCALE);
}

constexpr int32_t batteryFilterStep(int32_t scaled, uint16_t sampleMillivolts) {
  return scaled +
         (batteryScaled(sampleMillivolts) - scaled) / BATTERY_FILTER_DIVISOR;
}

// Whether a fresh sample should reach the filter at all. An unseeded filter
// takes anything - it has nothing to compare against, and the first sample is
// what seeds it. msSinceAccepted is how long it has been since a sample last
// got through; once that passes BATTERY_STUCK_MS, the sag rule stops applying
// and the sample is taken regardless of how far it has fallen - see
// BATTERY_STUCK_MS for why a rejection cannot be trusted for that long.
constexpr bool batterySampleUsable(int32_t scaled, uint16_t sampleMillivolts,
                                   bool seeded, uint32_t msSinceAccepted) {
  if (!seeded) return true;
  if (msSinceAccepted >= BATTERY_STUCK_MS) return true;
  return sampleMillivolts + BATTERY_SAG_REJECT_MV >=
         batteryFilteredMillivolts(scaled);
}

// Whether the filter's own history should be thrown away rather than nudged
// towards this sample. True for the very first sample ever, and true again for
// the first one accepted after a stuck run: a filter that has been frozen for
// BATTERY_STUCK_MS is not off by a nudge, it is off by however far the cell has
// actually moved since it last got to update, and stepping towards the truth a
// sixty-fourth at a time would take minutes to catch up on ground already lost.
constexpr bool batteryShouldReseed(bool seeded, uint32_t msSinceAccepted) {
  return !seeded || msSinceAccepted >= BATTERY_STUCK_MS;
}

// A single-cell lithium polymer resting curve, in descending millivolts. The
// shape is the whole point: the steep ends carry little charge and the flat
// middle carries most of it, which is exactly what a straight line cannot say.
struct BatteryPoint {
  uint16_t millivolts;
  uint8_t percent;
};

constexpr BatteryPoint BATTERY_CURVE[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80},
    {3980, 75},  {3950, 70}, {3910, 65}, {3870, 60}, {3850, 55},
    {3840, 50},  {3820, 45}, {3800, 40}, {3790, 35}, {3770, 30},
    {3750, 25},  {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},
    {3270, 0}};

constexpr uint8_t BATTERY_CURVE_POINTS =
    static_cast<uint8_t>(sizeof(BATTERY_CURVE) / sizeof(BATTERY_CURVE[0]));

// Linear interpolation between the two points either side. Clamped at both
// ends: above the top of the curve the cell is full or on charge, and below the
// bottom it is at a cut-off the protection circuit will act on regardless.
constexpr uint8_t batteryPercentFor(uint16_t millivolts) {
  if (millivolts >= BATTERY_CURVE[0].millivolts) return 100;
  for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
    const BatteryPoint below = BATTERY_CURVE[i];
    if (millivolts >= below.millivolts) {
      const BatteryPoint above = BATTERY_CURVE[i - 1];
      const uint16_t span =
          static_cast<uint16_t>(above.millivolts - below.millivolts);
      const uint8_t rise = static_cast<uint8_t>(above.percent - below.percent);
      const uint16_t into = static_cast<uint16_t>(millivolts - below.millivolts);
      return static_cast<uint8_t>(
          below.percent + (static_cast<uint32_t>(into) * rise) / span);
    }
  }
  return 0;
}

// Charging has to be inferred. The board brings the cell out on a 200k/100k
// divider to GPIO1 and exposes no charge-status line, so there is nothing to
// read - only a voltage that behaves differently when something is pushing
// current back in. Two signatures, either being enough: a sustained rise, or a
// cell sitting at a float voltage no discharging cell reaches.
constexpr uint16_t BATTERY_CHARGE_RISE_MV = 20;

constexpr uint32_t BATTERY_CHARGE_RISE_MS = 180000UL;

constexpr uint16_t BATTERY_CHARGE_FLOAT_MV = 4150;

constexpr bool batteryChargingInferred(uint16_t filteredMillivolts,
                                       uint16_t referenceMillivolts,
                                       uint32_t sinceReferenceMs) {
  if (filteredMillivolts >= BATTERY_CHARGE_FLOAT_MV) return true;
  return sinceReferenceMs >= BATTERY_CHARGE_RISE_MS &&
         filteredMillivolts >= referenceMillivolts + BATTERY_CHARGE_RISE_MV;
}

// The other edge, which the test above has no way to see. Its reference is the
// lowest the cell reached BEFORE the charge, and a charging cell never revisits
// that - so on its own the test went on answering "charging" after the cable
// came out, for the whole of the discharge that followed, until the cell fell
// back to within 20 mV of where it had been when the charger went in. For all
// of that time the glass said Charging, no estimate was made, and batteryLow()
// and batteryCritical() - which both stand down for a charging cell - stayed
// silent however empty it got.
//
// A charging cell does not fall: constant current pushes it up and constant
// voltage holds it flat. One that has dropped this far below the highest it
// reached on charge is discharging again, whatever is plugged in. 30 mV is
// well clear of the filtered reading's wander and of the step a change of load
// puts in it, and well inside the drop an unplugged cell shows within a minute
// - the charge current's own IR drop plus the surface charge leaving.
constexpr uint16_t BATTERY_CHARGE_END_DROP_MV = 30;

// Once a charge has carried the cell to full, the rule above can no longer
// tell the cable coming out from the charger finishing. Both make the reading
// fall, and the second is the commoner: a cube left on its charger stops being
// pushed, the idle cell relaxes 30 mV over the next stretch, and the glass said
// "not charging" to an owner looking at the cable plugged into it.
//
// What separates them is speed. Unplugged, the cell takes the whole load at
// once and the reading drops within a minute or two - through the 64-second
// filter, most of the step shows inside five minutes. Resting on a finished
// charger it drifts. So at full a charge ends on a fall of the same 30 mV, but
// measured from the highest reading of the last five minutes, not of the whole
// charge; and in any case once the cell is below 4100 mV, which no cell held
// on a charger at full sits under for long, and which keeps a cube that was
// unplugged too gently to show the step from calling itself charging for more
// than the top few per cent. Hardware-dependent - see HARDWARE_TEST_PLAN.md.
constexpr uint32_t BATTERY_CHARGE_UNPLUG_WINDOW_MS = 300000UL;

constexpr uint16_t BATTERY_CHARGE_HOLD_FLOOR_MV = 4100;

struct BatteryChargeState {
  bool charging = false;
  // The lowest the cell has been seen at while discharging, and when. A rise is
  // measured off this rather than off an arbitrary earlier reading, because a
  // discharging cell keeps pushing it down and so can never satisfy the test by
  // drifting.
  uint16_t referenceMv = 0;
  uint32_t referenceAt = 0;
  // The highest it has reached on the current charge.
  uint16_t peakMv = 0;
  // The highest of the recent readings, and when it was taken: the unplug
  // window's reference once the cell is full.
  uint16_t recentPeakMv = 0;
  uint32_t recentPeakAt = 0;
  // Whether the float rule may still speak. It exists for a cube that boots
  // already sitting on a charger at full, where there is no rise left to see.
  // After a charge has been seen to end, a cell that came off charge full sits
  // above the float threshold for a while on battery alone, and the rule would
  // put it straight back on charge - so from then on only a measured rise does.
  bool floatArmed = true;
};

inline void batteryChargeSeed(BatteryChargeState& state, uint16_t millivolts,
                              uint32_t now) {
  state = BatteryChargeState{};
  state.referenceMv = millivolts;
  state.referenceAt = now;
  state.peakMv = millivolts;
  state.recentPeakMv = millivolts;
  state.recentPeakAt = now;
}

inline bool batteryChargeStep(BatteryChargeState& state,
                              uint16_t filteredMillivolts, uint32_t now) {
  if (state.charging) {
    if (filteredMillivolts > state.peakMv) state.peakMv = filteredMillivolts;
    if (filteredMillivolts >= state.recentPeakMv ||
        now - state.recentPeakAt >= BATTERY_CHARGE_UNPLUG_WINDOW_MS) {
      state.recentPeakMv = filteredMillivolts;
      state.recentPeakAt = now;
    }
    const bool full = state.peakMv >= BATTERY_CHARGE_FLOAT_MV;
    const uint16_t from = full ? state.recentPeakMv : state.peakMv;
    const bool fell =
        static_cast<uint32_t>(filteredMillivolts) + BATTERY_CHARGE_END_DROP_MV <= from;
    const bool belowHold = full && filteredMillivolts < BATTERY_CHARGE_HOLD_FLOOR_MV;
    if (fell || belowHold) {
      state.charging = false;
      state.floatArmed = false;
      // The new low starts here, so the next charge is measured from where
      // this one left off rather than from before it began.
      state.referenceMv = filteredMillivolts;
      state.referenceAt = now;
    }
    return state.charging;
  }
  if (filteredMillivolts <= state.referenceMv) {
    state.referenceMv = filteredMillivolts;
    state.referenceAt = now;
  }
  const bool rose = now - state.referenceAt >= BATTERY_CHARGE_RISE_MS &&
                    filteredMillivolts >=
                        state.referenceMv + BATTERY_CHARGE_RISE_MV;
  const bool atFloat =
      state.floatArmed && filteredMillivolts >= BATTERY_CHARGE_FLOAT_MV;
  if (rose || atFloat) {
    state.charging = true;
    state.peakMv = filteredMillivolts;
    state.recentPeakMv = filteredMillivolts;
    state.recentPeakAt = now;
  }
  return state.charging;
}

constexpr uint16_t BATTERY_READING_FLOOR_MV = 2500;

constexpr uint8_t BATTERY_LOW_PERCENT = 20;

constexpr uint16_t BATTERY_CRITICAL_MV = 3450;

constexpr uint32_t CHECKPOINT_INTERVAL_MS = 60000UL;

constexpr bool batteryLow(uint16_t millivolts, uint8_t percent, bool charging) {
  return !charging && millivolts >= BATTERY_READING_FLOOR_MV &&
         percent <= BATTERY_LOW_PERCENT;
}

// The standby face's battery mark (A50). Strictly below the low line rather
// than at it: standby shows only what is worth seeing from across the desk
// (DESIGN.md 13), and a mark that came up at exactly 20% would arrive with the
// first reading under a fresh charge's long plateau, hours before it mattered.
constexpr bool batteryMarkDue(uint16_t millivolts, uint8_t percent,
                              bool charging) {
  return batteryLow(millivolts, percent, charging) &&
         percent < BATTERY_LOW_PERCENT;
}

constexpr bool batteryCritical(uint16_t millivolts, bool charging) {
  return !charging && millivolts >= BATTERY_READING_FLOOR_MV &&
         millivolts <= BATTERY_CRITICAL_MV;
}

// The figure the owner sees. Charge does not come back on its own, so while the
// cube is discharging the number is held non-increasing: the filter can still
// wander a point either way, and a gauge that ticks back up is one nobody
// believes afterwards. A rise is allowed only once charging is detected.
//
// Nor is the clamp applied while the filter is still settling. It used to start
// from the very first sample, which is taken with the radio associating and the
// panel just lit - the heaviest load the cube ever draws - so a reading pulled
// low by sag was then defended against every honest sample above it, and the
// figure sat a few points short until the cell had genuinely discharged down to
// meet it. In the flat middle of the curve a few points is the better part of
// an hour. Three of the filter's time constants is where it has closed 95% of
// any gap it was seeded across.
constexpr uint32_t BATTERY_SETTLE_MS =
    3UL * BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS;

constexpr uint8_t batteryDisplayPercent(uint8_t held, uint8_t measured,
                                        bool charging, bool seeded,
                                        bool settling = false) {
  if (!seeded || charging || settling) return measured;
  return measured < held ? measured : held;
}

// Time remaining, measured rather than modelled. The cube's load changes with
// every firmware that makes it thriftier - modem sleep, the timer dim, the
// idle clock - so the estimate comes from watching the cell actually fall
// rather than from a current budget that would need re-tuning each time.
//
// It used to watch the wrong thing. The slope was taken over the DISPLAYED
// percent - a whole number, held so it never rises - sampled five minutes
// apart. At the ~50 mA the cube draws on Balanced, one point goes every eleven
// minutes, so almost every five-minute interval fell by exactly 0 or exactly
// 1. The median of those is 0 (the glass said Estimating) or one point per
// five minutes (more than twice the real drain), and nothing in between could
// ever come out, however long the cube ran. Simulated on that code at the
// README's own 18-hour runtime, it never came within 30% of the truth in eight
// hours, and on Longest battery it never gave a figure at all.
//
// So the slope is now read from the filter itself, which already carries the
// cell to a 1/1024 of a millivolt, passed through the discharge curve to a
// fractional percent (batteryCentiPercentFor()). Anchors are a minute apart.
// The robustness the median was chosen for is kept, one level up: a repeated
// median (Siegel's) - for each anchor the median of its slopes to every other,
// then the median of those - shrugs off up to half the anchors being wrong,
// as the old median shrugged off one busy interval, and needs a few hundred
// bytes of scratch rather than the kilobytes a full Theil-Sen pair list would
// take from the loop's stack.
//
// Like for like (F): each anchor carries the load it was taken under (see
// BatteryLoad), and only anchors under the same load are compared. The cell
// sits lower under a lit glass and a busy radio than under a dim one, so a
// slope from a dim anchor to a bright one measures the owner picking the cube
// up, not charge leaving.
struct BatteryAnchor {
  uint32_t at;
  uint16_t centiPercent;  // 0-10000
  uint8_t load;           // BatteryLoad
};

// Two classes is all the board can tell apart honestly: it knows its own
// backlight duty, and the radio's busy spells follow a lit glass (a finger, a
// page being served) far more often than not. Settling covers the filter's
// own lag, a minute either side of a change, when the reading belongs to
// neither.
enum class BatteryLoad : uint8_t { Dim = 0, Lit = 1, Settling = 2 };

// The level at or under which the glass counts as dim: every preset's timer
// and standby level, and none of their active ones.
constexpr uint8_t BATTERY_LOAD_DIM_MAX = 50;

// The filter's time constant (BATTERY_FILTER_DIVISOR samples a second apart).
// An anchor this soon after a load change is still mostly the old load.
constexpr uint32_t BATTERY_LOAD_SETTLE_MS =
    BATTERY_FILTER_DIVISOR * BATTERY_SAMPLE_INTERVAL_MS;

constexpr BatteryLoad batteryLoadFor(uint8_t backlight, uint32_t sinceChangeMs) {
  return sinceChangeMs < BATTERY_LOAD_SETTLE_MS ? BatteryLoad::Settling
         : backlight <= BATTERY_LOAD_DIM_MAX     ? BatteryLoad::Dim
                                                 : BatteryLoad::Lit;
}

// The curve again, in the filter's fixed point and to a hundredth of a point.
// Clamped at both ends for batteryPercentFor()'s reasons.
constexpr uint16_t batteryCentiPercentFor(int32_t scaled) {
  if (scaled >= batteryScaled(BATTERY_CURVE[0].millivolts)) return 10000;
  for (uint8_t i = 1; i < BATTERY_CURVE_POINTS; ++i) {
    const int32_t below = batteryScaled(BATTERY_CURVE[i].millivolts);
    if (scaled >= below) {
      const int32_t above = batteryScaled(BATTERY_CURVE[i - 1].millivolts);
      const uint32_t rise = static_cast<uint32_t>(BATTERY_CURVE[i - 1].percent -
                                                  BATTERY_CURVE[i].percent) * 100U;
      const uint64_t into = static_cast<uint64_t>(scaled - below);
      return static_cast<uint16_t>(
          BATTERY_CURVE[i].percent * 100U +
          (into * rise) / static_cast<uint64_t>(above - below));
    }
  }
  return 0;
}

// An hour of anchors a minute apart, as the old ring held an hour at five.
constexpr uint8_t BATTERY_ANCHOR_SLOTS = 60;

constexpr uint32_t BATTERY_ANCHOR_INTERVAL_MS = 60000UL;

// Neighbouring anchors are a minute apart and their difference is mostly the
// filter's wander, so a pair closer than this does not get a vote.
constexpr uint32_t BATTERY_PAIR_MIN_MS = 3UL * 60000UL;

// Below this span the measured slope says nothing yet. Ten minutes, not the
// old twenty: a fractional reading sees a slow slope in half the time a whole
// point could, and the learned prior (below) covers the wait.
constexpr uint32_t BATTERY_ESTIMATE_MIN_MS = 10UL * 60000UL;

constexpr uint8_t BATTERY_ESTIMATE_MIN_ANCHORS = 6;

// A cube on a nearly flat slope would otherwise report a number of days that
// is arithmetically true and says nothing. Capped at four days.
constexpr uint16_t BATTERY_ESTIMATE_MAX_MINUTES = 5760;

// Drain is carried in hundredths of a point per hour: Balanced's ~5.5 %/h is
// 550. Anything outside these bounds is a fault, not a cube - a quarter of a
// point an hour is over two weeks awake, and a full point a minute is a short.
constexpr uint16_t BATTERY_DRAIN_MIN = 25;

constexpr uint16_t BATTERY_DRAIN_MAX = 6000;

constexpr bool batteryDrainPlausible(uint32_t centiPerHour) {
  return centiPerHour >= BATTERY_DRAIN_MIN && centiPerHour <= BATTERY_DRAIN_MAX;
}

// In place, upper of two middles on a tie. A rate is read cautiously by
// refusing to believe the cell is emptying slower than it is: overstating the
// drain costs an early warning; understating it costs the warning itself.
inline int32_t medianSigned(int32_t* values, uint8_t count) {
  if (!values || count == 0) return 0;
  for (uint8_t i = 1; i < count; ++i) {
    const int32_t key = values[i];
    uint8_t j = i;
    while (j > 0 && values[j - 1] > key) {
      values[j] = values[j - 1];
      --j;
    }
    values[j] = key;
  }
  return values[count / 2];
}

struct BatteryDrain {
  uint32_t centiPerHour;  // zero: nothing measured yet
  uint32_t windowMs;      // the span of the anchors that voted
};

// anchors oldest first. Falling is positive. A cell that is level or rising
// across the window reports nothing, as the old form did.
inline BatteryDrain batteryMeasuredDrain(const BatteryAnchor* anchors,
                                         uint8_t count) {
  BatteryDrain result{0, 0};
  if (!anchors || count < 2) return result;
  if (count > BATTERY_ANCHOR_SLOTS) count = BATTERY_ANCHOR_SLOTS;
  int32_t perAnchor[BATTERY_ANCHOR_SLOTS];
  int32_t slopes[BATTERY_ANCHOR_SLOTS];
  uint8_t voters = 0;
  uint32_t first = 0, last = 0;
  bool any = false;
  for (uint8_t i = 0; i < count; ++i) {
    const BatteryAnchor& a = anchors[i];
    if (a.load == static_cast<uint8_t>(BatteryLoad::Settling)) continue;
    uint8_t n = 0;
    for (uint8_t j = 0; j < count; ++j) {
      const BatteryAnchor& b = anchors[j];
      if (j == i || b.load != a.load) continue;
      const uint32_t dt = i < j ? b.at - a.at : a.at - b.at;
      if (dt < BATTERY_PAIR_MIN_MS) continue;
      const BatteryAnchor& older = i < j ? a : b;
      const BatteryAnchor& newer = i < j ? b : a;
      const int64_t fall = static_cast<int64_t>(older.centiPercent) -
                           static_cast<int64_t>(newer.centiPercent);
      slopes[n++] = static_cast<int32_t>(fall * 3600000LL / static_cast<int64_t>(dt));
    }
    if (n == 0) continue;
    perAnchor[voters++] = medianSigned(slopes, n);
    if (!any) first = a.at;
    last = a.at;
    any = true;
  }
  if (voters < BATTERY_ESTIMATE_MIN_ANCHORS) return result;
  const uint32_t window = last - first;
  if (window < BATTERY_ESTIMATE_MIN_MS) return result;
  const int32_t rate = medianSigned(perAnchor, voters);
  if (rate <= 0) return result;
  result.centiPerHour = static_cast<uint32_t>(rate);
  result.windowMs = window;
  return result;
}

// Where the figure came from, said beside it in the browser: an owner can
// weigh "measured over 34 minutes" and "from earlier charges" differently, and
// should be allowed to.
enum class BatteryEstimateSource : uint8_t { None = 0, Learned = 1, Measured = 2 };

// The learned rate (B) is what this cube has drained at on this screen profile
// before, kept across restarts and sleeps. It answers at once, and gives way
// to the measured slope as the window grows: wholly measured at half an hour.
constexpr uint32_t BATTERY_BLEND_FULL_MS = 30UL * 60000UL;

struct BatteryRate {
  uint32_t centiPerHour;
  BatteryEstimateSource source;
};

constexpr BatteryRate batteryBlendedRate(BatteryDrain measured, uint32_t learned) {
  return measured.centiPerHour == 0
             ? (batteryDrainPlausible(learned)
                    ? BatteryRate{learned, BatteryEstimateSource::Learned}
                    : BatteryRate{0, BatteryEstimateSource::None})
         : (!batteryDrainPlausible(learned) ||
            measured.windowMs >= BATTERY_BLEND_FULL_MS)
             ? BatteryRate{measured.centiPerHour, BatteryEstimateSource::Measured}
             : BatteryRate{static_cast<uint32_t>(
                               (static_cast<uint64_t>(measured.centiPerHour) *
                                    measured.windowMs +
                                static_cast<uint64_t>(learned) *
                                    (BATTERY_BLEND_FULL_MS - measured.windowMs)) /
                               BATTERY_BLEND_FULL_MS),
                           BatteryEstimateSource::Measured};
}

inline uint16_t batteryMinutesAt(uint32_t centiPercent, uint32_t centiPerHour) {
  if (centiPerHour == 0) return 0;
  const uint64_t minutes = static_cast<uint64_t>(centiPercent) * 60ULL / centiPerHour;
  if (minutes >= BATTERY_ESTIMATE_MAX_MINUTES) return BATTERY_ESTIMATE_MAX_MINUTES;
  // Zero reads as "estimating" everywhere, so a cell with seconds left says
  // the shortest true thing instead.
  return minutes == 0 ? 1 : static_cast<uint16_t>(minutes);
}

// The charge the time is counted from: the live fractional figure, but never
// more than the held whole one shows, so the sentence and the percentage
// beside it cannot disagree about which way the cube is going.
constexpr uint32_t batteryRemainingCenti(uint16_t measuredCenti, uint8_t heldPercent) {
  return measuredCenti < static_cast<uint32_t>(heldPercent) * 100U + 99U
             ? measuredCenti
             : static_cast<uint32_t>(heldPercent) * 100U + 99U;
}

// Learning (B). A measured window that has run its full half hour is folded
// into the profile's learned rate a quarter at a time, so one odd afternoon
// moves it but does not replace it. The first measurement is taken whole.
constexpr uint32_t BATTERY_LEARN_INTERVAL_MS = 30UL * 60000UL;

constexpr uint16_t batteryLearnStep(uint16_t learned, uint32_t measured) {
  return !batteryDrainPlausible(measured) ? learned
         : !batteryDrainPlausible(learned)
             ? static_cast<uint16_t>(measured)
             : static_cast<uint16_t>((3U * learned + measured + 2U) / 4U);
}

// Four rates: one per screen preset, and one for settings that match none.
constexpr uint8_t BATTERY_PROFILE_COUNT = 4;

constexpr uint8_t batteryProfileFor(uint8_t presetIndex) {
  return presetIndex < BATTERY_PROFILE_COUNT - 1 ? presetIndex
                                                 : BATTERY_PROFILE_COUNT - 1;
}

// Every discharge is a benchmark (C). A run opens when the cube is off charge
// at 90% or more with a clock to stamp it, and closes when a charge begins or
// the cell reaches the critical line. Wall-clock seconds, not millis(): a run
// spans deep sleeps and restarts, and the RTC keeps time through both. A run
// a brown-out cut short is closed at its last saved sighting the next time
// the cube sees a charger.
constexpr uint8_t BATTERY_RUN_OPEN_PERCENT = 90;

// Shorter than this is a cube unplugged for a moment, not a run.
constexpr uint32_t BATTERY_RUN_MIN_SECONDS = 1800;

// Longer than this is a clock that jumped, not a cell that lasted.
constexpr uint32_t BATTERY_RUN_MAX_SECONDS = 14UL * 86400UL;

// How often an open run's sighting is written, which bounds what a brown-out
// can lose and what the run costs the flash.
constexpr uint32_t BATTERY_RUN_SAVE_SECONDS = 1800;

struct BatteryRunLog {
  uint32_t runStart;      // epoch seconds; zero: no run open
  uint32_t runSeen;       // last sighting of the open run
  uint8_t runFrom;        // percent at the start
  uint8_t runSeenPercent;
  uint8_t runProfile;
  uint8_t lastProfile;
  uint32_t lastSeconds;   // zero: no run has completed
  uint8_t lastFrom;
  uint8_t lastTo;
};

enum class BatteryRunEvent : uint8_t { None, Progress, Opened, Closed };

inline void batteryRunClose(BatteryRunLog& log) {
  const uint32_t seconds = log.runSeen >= log.runStart ? log.runSeen - log.runStart : 0;
  if (seconds >= BATTERY_RUN_MIN_SECONDS && seconds <= BATTERY_RUN_MAX_SECONDS &&
      log.runSeenPercent < log.runFrom) {
    log.lastSeconds = seconds;
    log.lastFrom = log.runFrom;
    log.lastTo = log.runSeenPercent;
    log.lastProfile = log.runProfile;
  }
  log.runStart = 0;
  log.runSeen = 0;
}

// epoch is zero when the cube has no clock: an open run then simply waits.
inline BatteryRunEvent batteryRunStep(BatteryRunLog& log, bool charging,
                                      bool critical, uint8_t percent,
                                      uint8_t profile, uint32_t epoch) {
  if (log.runStart != 0) {
    if (charging) {
      batteryRunClose(log);
      return BatteryRunEvent::Closed;
    }
    if (epoch == 0) return BatteryRunEvent::None;
    // A clock that went backwards past the start is not a run anyone can
    // measure; dropped rather than kept with a negative length.
    if (epoch < log.runStart) {
      log.runStart = 0;
      log.runSeen = 0;
      return BatteryRunEvent::Closed;
    }
    log.runSeen = epoch;
    log.runSeenPercent = percent;
    if (critical) {
      batteryRunClose(log);
      return BatteryRunEvent::Closed;
    }
    return BatteryRunEvent::Progress;
  }
  if (charging || critical || epoch == 0 || percent < BATTERY_RUN_OPEN_PERCENT) {
    return BatteryRunEvent::None;
  }
  log.runStart = epoch;
  log.runSeen = epoch;
  log.runFrom = percent;
  log.runSeenPercent = percent;
  log.runProfile = profile;
  return BatteryRunEvent::Opened;
}

// A cube that restarted from power-on or a brown-out lost its clock and its
// cell together: whatever run was open ended at its last saved sighting, not
// at whatever the clock reads once the network restores it hours later.
inline bool batteryRunPowerLost(BatteryRunLog& log) {
  if (log.runStart == 0) return false;
  batteryRunClose(log);
  return true;
}

// What comes back from flash is checked before it is believed.
inline void batteryRunValidate(BatteryRunLog& log) {
  if (log.runStart != 0 &&
      (log.runSeen < log.runStart || log.runFrom > 100 || log.runSeenPercent > 100 ||
       log.runProfile >= BATTERY_PROFILE_COUNT)) {
    log.runStart = 0;
    log.runSeen = 0;
  }
  if (log.lastSeconds != 0 &&
      (log.lastSeconds < BATTERY_RUN_MIN_SECONDS || log.lastSeconds > BATTERY_RUN_MAX_SECONDS ||
       log.lastFrom > 100 || log.lastTo >= log.lastFrom ||
       log.lastProfile >= BATTERY_PROFILE_COUNT)) {
    log.lastSeconds = 0;
  }
}

// Everything the cube has learned about its own cell, kept in flash beside
// the settings rather than among them (ConfigStore, "battLearn"): it is a fact
// about this cube's history, like the lessons, and a change to the settings
// layout must never cost it, nor a change to it cost the settings. Versioned
// on its own; a blob of another version or size is dropped, which costs only
// a few charges of relearning.
constexpr uint8_t BATTERY_LEARNING_VERSION = 1;

struct BatteryLearning {
  uint8_t version;
  uint8_t reserved[3];
  uint16_t drain[BATTERY_PROFILE_COUNT];  // hundredths of a point an hour
  BatteryRunLog run;
};

inline void batteryLearningValidate(BatteryLearning& learning) {
  learning.version = BATTERY_LEARNING_VERSION;
  for (uint8_t i = 0; i < BATTERY_PROFILE_COUNT; ++i) {
    if (!batteryDrainPlausible(learning.drain[i])) learning.drain[i] = 0;
  }
  batteryRunValidate(learning.run);
}

// ASCII only, in the manner of the stat wordings above: the generated faces are
// subset and carry no en or em dash. "About" throughout, because every one of
// these is an extrapolation from a slope and none of them earns a decimal.
constexpr size_t BATTERY_TEXT_SIZE = 24;

inline void batteryRemainingText(uint16_t minutes, bool charging, char* out,
                                 size_t size) {
  if (!out || size == 0) return;
  if (charging) {
    snprintf(out, size, "Charging");
  } else if (minutes == 0) {
    snprintf(out, size, "Estimating");
  } else if (minutes < 10) {
    // The one case that is a warning rather than an estimate, so it does not
    // hedge and does not invite the owner to round it up.
    snprintf(out, size, "Under 10 minutes");
  } else if (minutes < 90) {
    snprintf(out, size, "About %u minutes", static_cast<unsigned>(minutes));
  } else {
    snprintf(out, size, "About %u hours", static_cast<unsigned>((minutes + 30U) / 60U));
  }
}

// The Battery entry in the device menu (A50). Time left leads once there is an
// estimate, because that is the figure the owner turned the ring to read; the
// percentage follows for comparison with the browser's Device page. Without an
// estimate - on charge, or still measuring the slope - the percentage is the
// only figure there is, so it leads and the state follows it. Sized for the
// widest remaining text plus " / 100%", so the format cannot truncate.
constexpr size_t BATTERY_MENU_TEXT_SIZE = BATTERY_TEXT_SIZE + 8;

inline void batteryMenuText(uint8_t percent, uint16_t minutes, bool charging,
                            char* out, size_t size) {
  if (!out || size == 0) return;
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(minutes, charging, remaining, sizeof(remaining));
  if (!charging && minutes > 0) {
    snprintf(out, size, "%s / %u%%", remaining, static_cast<unsigned>(percent));
  } else {
    snprintf(out, size, "%u%% / %s", static_cast<unsigned>(percent), remaining);
  }
}

// The three states the browser shows (B1 on the glass), from the same two
// predicates the glass uses, so the web app warns exactly when the standby
// face and the running timer do and never in between.
enum class BatteryLevel : uint8_t { Fine = 0, Low = 1, Critical = 2 };

constexpr BatteryLevel batteryLevelFor(uint16_t millivolts, uint8_t percent,
                                       bool charging) {
  return batteryCritical(millivolts, charging) ? BatteryLevel::Critical
         : batteryLow(millivolts, percent, charging) ? BatteryLevel::Low
                                                     : BatteryLevel::Fine;
}

// One word for /live, which scripts switch on.
constexpr const char* batteryLevelCode(BatteryLevel level) {
  return level == BatteryLevel::Critical ? "critical"
         : level == BatteryLevel::Low    ? "low"
                                         : "fine";
}

// The live panel's chip, mirroring the glass's "Battery low" line beneath the
// running timer, with the figures the glass leaves to the menu. Empty when the
// cell is fine, which is when the chip is not drawn at all. Web only, so the
// middle dot is UTF-8 rather than the ASCII the glass's subset fonts carry.
constexpr size_t BATTERY_WEB_TEXT_SIZE = 48;

inline void batteryChipText(BatteryLevel level, uint8_t percent, uint16_t minutes,
                            char* out, size_t size) {
  if (!out || size == 0) return;
  out[0] = '\0';
  if (level == BatteryLevel::Fine) return;
  if (level == BatteryLevel::Critical) {
    snprintf(out, size, "Battery %u%% \xC2\xB7 closing soon", static_cast<unsigned>(percent));
    return;
  }
  if (minutes == 0) {
    snprintf(out, size, "Battery %u%%", static_cast<unsigned>(percent));
    return;
  }
  char remaining[BATTERY_TEXT_SIZE];
  batteryRemainingText(minutes, false, remaining, sizeof(remaining));
  // "About 2 hours" reads as a clause after the dot, so it starts lower case.
  if (remaining[0] >= 'A' && remaining[0] <= 'Z') remaining[0] = static_cast<char>(remaining[0] + 32);
  snprintf(out, size, "Battery %u%% \xC2\xB7 %s", static_cast<unsigned>(percent), remaining);
}

// Whole hours and minutes, for the last run: "17 h 40 m". ASCII, as above.
constexpr size_t BATTERY_RUN_TEXT_SIZE = 16;

inline void batteryRunLengthText(uint32_t seconds, char* out, size_t size) {
  if (!out || size == 0) return;
  const uint32_t minutes = seconds / 60U;
  if (minutes < 60U) {
    snprintf(out, size, "%lu m", static_cast<unsigned long>(minutes));
  } else {
    snprintf(out, size, "%lu h %lu m", static_cast<unsigned long>(minutes / 60U),
             static_cast<unsigned long>(minutes % 60U));
  }
}

// Battery honesty (item 13).
//
// The reseed after a stuck run used to take the sample that broke the run,
// which under sustained radio load is a loaded reading: an aged cell could be
// reseeded below the critical line while it rested near 3.5 V. The highest
// sample refused during the run is the one taken between transmit bursts, so it
// is the nearest the run came to the resting voltage. Zero means none was seen.
constexpr uint16_t batteryReseedMillivolts(uint16_t sample, uint16_t stuckPeak) {
  return stuckPeak > sample ? stuckPeak : sample;
}

// A critical reading must stand this long before it closes a session. A cell
// that is really at its cut-off stays there; a sag does not.
constexpr uint32_t BATTERY_CRITICAL_HOLD_MS = 60000UL;

constexpr bool batteryCriticalHeld(uint32_t criticalForMs) {
  return criticalForMs >= BATTERY_CRITICAL_HOLD_MS;
}

// Starting is refused on the reading alone, with no hold: refusing a start
// loses nothing, and starting one the guard will close in a minute is worse.
constexpr bool sessionStartAllowed(uint16_t millivolts, bool charging) {
  return !batteryCritical(millivolts, charging);
}
