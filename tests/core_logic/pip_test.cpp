// Host tests for CorePip.h, one of the topic headers CoreLogic.h includes.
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

void testPip() {
  // -------------------------------------------------------------------------
  // The two rim swipes: the clock glance, and the end-session push
  // -------------------------------------------------------------------------
  // Recognised from the repeat contact reports rather than from the CST816S's
  // own gesture byte, which would need MotionMask written on a guess. The panel
  // has no way to show that any of this is wrong: a negated dy reveals the clock
  // on an upward flick, and a swapped pair makes the left rim behave like the top
  // edge. Both are the rotation inverse bug's shape, and both are cheap here.
  //
  // The second band raises the stakes rather than merely doubling the surface.
  // An edge the classifier failed to honour would end the owner's session on the
  // pull that was meant to reveal the clock behind it - a mistake that writes
  // history and cannot be taken back, from a gesture whose whole promise is that
  // it changes nothing. So the mirror is asserted move for move, and the crossed
  // cases are asserted on their own.
  {
    const int16_t travel = SWIPE_MIN_TRAVEL_PX;
    const SwipeEdge edges[2] = {SwipeEdge::Top, SwipeEdge::Bottom};
    // Mirror images about the centre line: 20 rows inside each rim.
    const int16_t origins[2] = {20, 219};

    // The row a finger reaches after travelling `inward` px towards the middle
    // of the glass, which is downwards from the top rim and upwards from the
    // bottom one. Every shared assertion below is written in these terms, so
    // neither gesture can quietly acquire a threshold the other does not have.
    const auto inwards = [](SwipeEdge edge, int16_t origin, int16_t inward) {
      return static_cast<int16_t>(edge == SwipeEdge::Bottom ? origin - inward
                                                            : origin + inward);
    };

    for (int i = 0; i < 2; ++i) {
      const SwipeEdge edge = edges[i];
      const int16_t oy = origins[i];

      // The gesture itself, and the sign of dy that defines it. Outwards is a
      // finger sliding off the rim it came from, never the gesture.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           200) == SwipeState::Recognised);
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, -travel),
                           200) == SwipeState::Abandoned);

      // Just short of the travel the gesture is still open, which is what keeps
      // the finger's tap withheld rather than delivered or dropped.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel - 1),
                           200) == SwipeState::Watching);
      assert(classifySwipe(edge, 120, oy, 120, oy, 0) == SwipeState::Watching);

      // A sideways drag of identical length is not a pull, and neither is a
      // diagonal one past the drift cap. One pixel inside it still is.
      assert(classifySwipe(edge, 120, oy, 120 + travel, oy, 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 + SWIPE_MAX_DRIFT_PX + 1,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 - SWIPE_MAX_DRIFT_PX - 1,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120 + SWIPE_MAX_DRIFT_PX,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Recognised);
      assert(classifySwipe(edge, 120, oy, 120 - SWIPE_MAX_DRIFT_PX,
                           inwards(edge, oy, travel), 200) ==
             SwipeState::Recognised);

      // The window is closed at its edge and open a millisecond inside it, so a
      // finger that rests in the band and then slides off is not a swipe.
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           SWIPE_MAX_MS) == SwipeState::Abandoned);
      assert(classifySwipe(edge, 120, oy, 120, inwards(edge, oy, travel),
                           SWIPE_MAX_MS - 1) == SwipeState::Recognised);
    }

    // The bands are rows, not columns. Origin (20, 120) is on the left rim, and
    // a predicate that indexed x would accept it as "near the top".
    assert(swipeEdgeAt(120) == SwipeEdge::Middle);
    assert(classifySwipe(SwipeEdge::Top, 20, 120, 20, 120 + travel, 200) ==
           SwipeState::Abandoned);

    // Each band, its first row and its last, and the first row outside it. The
    // top band is half-open at the bottom and the bottom band at the top, which
    // is the only way 60 rows each can mirror on a 240 row panel.
    assert(topBandContains(0) && topBandContains(SWIPE_BAND_ROWS - 1));
    assert(!topBandContains(SWIPE_BAND_ROWS));
    assert(!topBandContains(239));
    assert(bottomBandContains(239) && bottomBandContains(240 - SWIPE_BAND_ROWS));
    assert(!bottomBandContains(240 - SWIPE_BAND_ROWS - 1));
    assert(!bottomBandContains(0));
    // Mirror images row for row, and the middle of the glass belongs to
    // neither, so no press can be a candidate for both gestures at once.
    for (int16_t y = 0; y < 240; ++y) {
      assert(topBandContains(y) == bottomBandContains(239 - y));
      assert(!(topBandContains(y) && bottomBandContains(y)));
      assert(swipeEdgeAt(y) == (topBandContains(y)      ? SwipeEdge::Top
                                : bottomBandContains(y) ? SwipeEdge::Bottom
                                                        : SwipeEdge::Middle));
      // The three are exhaustive over the panel and pairwise exclusive. That is
      // the property the sideways gesture rests on: a press that matched none
      // of them used to fall through to a tap, and a tap on a running timer
      // pauses it - which is exactly what a sideways drag used to do.
      assert(topBandContains(y) + bottomBandContains(y) +
                 middleBandContains(y) ==
             1);
    }
    assert(!middleBandContains(-1) && !middleBandContains(240));
    // A full-travel pull that starts on the first row outside a band is not the
    // gesture, checked through the classifier as well as through the predicate.
    assert(classifySwipe(SwipeEdge::Top, 120, SWIPE_BAND_ROWS, 120,
                         SWIPE_BAND_ROWS + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 240 - SWIPE_BAND_ROWS - 1, 120,
                         240 - SWIPE_BAND_ROWS - 1 - travel, 200) ==
           SwipeState::Abandoned);

    // The crossed cases. A classifier that took the direction from the origin
    // rather than from the edge it was handed would pass every assertion above
    // and still end a session on the pull meant to reveal the clock - so the
    // edge and the origin are made to disagree here on purpose, both ways round
    // and in both directions of travel.
    assert(classifySwipe(SwipeEdge::Bottom, 120, 20, 120, 20 - travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Top, 120, 219, 120, 219 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 20, 120, 20 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Top, 120, 219, 120, 219 - travel, 200) ==
           SwipeState::Abandoned);

    // An unarmed contact - which is what the driver reports for every press
    // outside both bands, and for a band whose gesture the current screen does
    // not offer - is never a gesture, wherever it landed and however it moved.
    for (int16_t oy = 0; oy < 240; oy += 7) {
      for (int16_t y = 0; y < 240; y += 7) {
        assert(classifySwipe(SwipeEdge::None, 120, oy, 120, y, 100) ==
               SwipeState::Abandoned);
      }
    }

    // ---------------------------------------------------------------------
    // The middle band, which is the same classifier turned ninety degrees.
    // ---------------------------------------------------------------------
    // Both directions are the gesture here, which is the one way this band
    // differs from the two rims - so each is asserted, and the vertical
    // equivalent of each is asserted to still be refused.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120, 200) ==
           SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 - travel, 120, 200) ==
           SwipeState::Recognised);
    assert(swipeWentRight(120, 120 + travel));
    assert(!swipeWentRight(120, 120 - travel));
    // A drag of identical length up or down the middle is not it. This is the
    // assertion that fails if the axes are swapped, which is the rotation
    // inverse bug's shape one call site earlier.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 - travel, 200) ==
           SwipeState::Abandoned);
    // The wander it tolerates is now the other axis, bounded by the same cap.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + SWIPE_MAX_DRIFT_PX, 200) ==
           SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + SWIPE_MAX_DRIFT_PX + 1, 200) ==
           SwipeState::Abandoned);
    // Short of the travel it is still open, so the tap stays withheld.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel - 1, 120,
                         200) == SwipeState::Watching);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120, 0) ==
           SwipeState::Watching);
    // And it closes on the same clock as the other two.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120,
                         SWIPE_MAX_MS) == SwipeState::Abandoned);
    // An origin in either rim is not the middle, whichever way it then went.
    const int16_t rimRows[2] = {20, 219};
    for (int i = 0; i < 2; ++i) {
      const int16_t oy = rimRows[i];
      assert(classifySwipe(SwipeEdge::Middle, 120, oy, 120 + travel, oy, 200) ==
             SwipeState::Abandoned);
      assert(classifySwipe(SwipeEdge::Middle, 120, oy, 120 - travel, oy, 200) ==
             SwipeState::Abandoned);
    }
    // The reverse crossing: a rim edge handed a middle origin is refused too,
    // so neither band can be made to answer for the other.
    assert(classifySwipe(SwipeEdge::Top, 120, 120, 120, 120 + travel, 200) ==
           SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Bottom, 120, 120, 120, 120 - travel, 200) ==
           SwipeState::Abandoned);

    // The marks views arm the middle band's upright axis as well. Then an
    // upright drag either way is the gesture, judged by the same travel and
    // drift, and the sideways drag is unchanged; a diagonal is still neither.
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 - travel, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel, 120, 200,
                         true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + SWIPE_MAX_DRIFT_PX,
                         120 + travel, 200, true) == SwipeState::Recognised);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120,
                         120 + SWIPE_MAX_DRIFT_PX + 1, 120 + travel, 200,
                         true) == SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120 + travel,
                         120 + travel, 200, true) == SwipeState::Abandoned);
    assert(classifySwipe(SwipeEdge::Middle, 120, 120, 120, 120 + travel - 1,
                         200, true) == SwipeState::Watching);
    assert(middleDragUpright(true, 120, 120, 125, 60) &&
           !middleDragUpright(false, 120, 120, 125, 60) &&
           !middleDragUpright(true, 120, 120, 60, 125));
    // A rim origin is still not the middle, on either axis.
    assert(classifySwipe(SwipeEdge::Middle, 120, 20, 120, 20 + travel, 200,
                         true) == SwipeState::Abandoned);
    // At the lift, half the travel on the axis the drag is on is enough, and
    // the wander is not doubled with it.
    assert(classifySwipeAtLift(SwipeEdge::Middle, 120, 120, 120 + 10,
                               120 - travel / 2, true) ==
           SwipeState::Recognised);
    assert(classifySwipeAtLift(SwipeEdge::Middle, 120, 120, 120,
                               120 - travel / 2, false) ==
           SwipeState::Abandoned);
    // Never Recognised on both axes from one drag: the sweep below, upright.
    for (int16_t dx = -100; dx <= 100; dx += 5) {
      for (int16_t dy = -100; dy <= 100; dy += 5) {
        const int16_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        const SwipeState state = classifySwipe(
            SwipeEdge::Middle, 120, 120, static_cast<int16_t>(120 + dx),
            static_cast<int16_t>(120 + dy), 200, true);
        if (state == SwipeState::Recognised) {
          assert((ax >= travel && ay <= SWIPE_MAX_DRIFT_PX) ||
                 (ay >= travel && ax <= SWIPE_MAX_DRIFT_PX));
        }
      }
    }

    // The same sweep the two rims get: only ever one of the three answers, and
    // never Recognised without the full sideways travel and a bounded wander.
    for (int16_t oy = 0; oy < 240; oy += 7) {
      for (int16_t ox = 0; ox < 240; ox += 7) {
        for (int16_t x = 0; x < 240; x += 7) {
          for (int16_t dy = -60; dy <= 60; dy += 15) {
            const SwipeState state = classifySwipe(SwipeEdge::Middle, ox, oy, x,
                                                   static_cast<int16_t>(oy + dy),
                                                   100);
            assert(state == SwipeState::Watching ||
                   state == SwipeState::Recognised ||
                   state == SwipeState::Abandoned);
            if (state == SwipeState::Recognised) {
              assert(middleBandContains(oy));
              const int16_t moved = static_cast<int16_t>(x - ox);
              assert((moved < 0 ? -moved : moved) >= SWIPE_MIN_TRAVEL_PX);
              assert((dy < 0 ? -dy : dy) <= SWIPE_MAX_DRIFT_PX);
              assert(swipeWentRight(ox, x) == (x >= ox));
            }
          }
        }
      }
    }

    // Whatever the report stream does, the classifier only ever answers one of
    // the three - and never Recognised without the full travel inwards from the
    // band the edge names.
    for (int i = 0; i < 2; ++i) {
      const SwipeEdge edge = edges[i];
      for (int16_t oy = 0; oy < 240; oy += 7) {
        for (int16_t y = 0; y < 240; y += 7) {
          for (int16_t dx = -60; dx <= 60; dx += 15) {
            const SwipeState state =
                classifySwipe(edge, 120, oy, 120 + dx, y, 100);
            assert(state == SwipeState::Watching ||
                   state == SwipeState::Recognised ||
                   state == SwipeState::Abandoned);
            if (state == SwipeState::Recognised) {
              assert(swipeEdgeAt(oy) == edge);
              assert((edge == SwipeEdge::Bottom ? oy - y : y - oy) >=
                     SWIPE_MIN_TRAVEL_PX);
              assert((dx < 0 ? -dx : dx) <= SWIPE_MAX_DRIFT_PX);
            }
          }
        }
      }
    }

    // ---------------------------------------------------------------------
    // Pip, which is all shapes and so invisible to check_layout.py.
    // ---------------------------------------------------------------------
    {
      const FaceMood moods[3] = {FaceMood::Working, FaceMood::Resting,
                                 FaceMood::Idle};
      // Every mood, and every mood with its eyes open.
      const FaceMood allMoods[FACE_MOOD_COUNT] = {
          FaceMood::Working,    FaceMood::Resting,     FaceMood::Idle,
          FaceMood::DeepFocus,  FaceMood::FinalMinute, FaceMood::LowBattery,
          FaceMood::Drowsy,     FaceMood::Asleep};
      const FaceMood awakeMoods[FACE_MOOD_COUNT - 1] = {
          FaceMood::Working,    FaceMood::Resting,     FaceMood::Idle,
          FaceMood::DeepFocus,  FaceMood::FinalMinute, FaceMood::LowBattery,
          FaceMood::Drowsy};
      // The ring is up on a timer, so the budget is T_SAFE_R_RING. Every
      // pose of six simulated hours is measured, glow and all, in every mood:
      // squash, breath and gaze peak at different moments, and the panel drops
      // what falls outside the circle without a word. Standby has no ring and
      // the plainer 112 px, but holding it to the tighter budget too keeps the
      // moods interchangeable between the two screens.
      int16_t widestEye = 0;
      for (const FaceMood mood : allMoods) {
        float worst = 0;
        for (uint32_t t = 0; t < 6UL * 3600UL * 1000UL; t += 5) {
          const FacePose p = facePoseAt(t, mood);
          const float reach = facePoseReach(p);
          if (reach > worst) worst = reach;
          if (p.eyeW > widestEye) widestEye = p.eyeW;
          // The pupil and its soft edge stay inside the eye.
          assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
          assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
        }
        assert(worst <= T_SAFE_R_RING);
      }
      // The two eyes and their glow never touch, or the pair would read as one
      // bar.
      assert(FACE_EYE_GAP > widestEye + 2 * FACE_GLOW_REACH);
      // The shaded core is inset from the shade on every side, so the crescent
      // is a crescent and not a core spilling over its own edge.
      assert(FACE_SHADE_LIFT * 2 < FACE_SHADE_INSET_H &&
             FACE_SHADE_INSET_W > 0);

      // Never still for long (PRODUCT_GUIDELINES.md, "Pip's life"): no stretch
      // without a visible change longer than 4 s while timing or 6 s idle,
      // over a simulated day. Visible means the pupils moving more than 2 px
      // from where they last visibly were, or the eyes starting to shut. The
      // breath is not counted, because a one-pixel move is not seen from
      // across a desk; the promise has to hold without it.
      // Asleep is the one mood exempt: only its breath moves, by design.
      for (const FaceMood mood : awakeMoods) {
        const uint32_t cap = faceMoodIdle(mood) ? 6000 : 4000;
        uint32_t lastChange = 0, longest = 0;
        int16_t refX = 0, refY = 0;
        bool wasShutting = true;
        for (uint32_t t = FACE_WAKE_MS; t < 24UL * 3600UL * 1000UL; t += 10) {
          const FacePose p = facePoseAt(t, mood);
          const int16_t x = static_cast<int16_t>(p.eyeDx + p.pupilDx);
          const int16_t y = static_cast<int16_t>(p.eyeDy + p.pupilDy);
          const bool shutting = p.lidPct > faceShapeFor(mood).lidPct + 30;
          if (abs(x - refX) > 2 || abs(y - refY) > 2 || (shutting && !wasShutting)) {
            if (t - lastChange > longest) longest = t - lastChange;
            lastChange = t;
            refX = x;
            refY = y;
          }
          wasShutting = shutting;
        }
        assert(longest <= cap);
        assert(longest > 1000);  // and it does hold still for a moment
      }

      // Consecutive fixations never rest in the same place, and their pupils
      // differ by at least four pixels - five and more on the glass once the
      // eyes' own share of the look is added. The stillness promise stands on
      // this.
      for (const FaceMood mood : awakeMoods) {
        for (uint32_t o = 1; o < 200000; ++o) {
          const FaceGazePoint a = faceGazePoint(o - 1, mood);
          const FaceGazePoint b = faceGazePoint(o, mood);
          assert(abs(a.x - b.x) >= 4 || abs(a.y - b.y) >= 4);
        }
      }
      // A fixation lasts one, two or three steps, and all three happen.
      {
        bool seen[4] = {false, false, false, false};
        uint32_t run = 1;
        FaceFixation previous = faceFixationAt(0);
        for (uint32_t step = 1; step < 60000; ++step) {
          const FaceFixation f = faceFixationAt(step);
          if (f.ordinal == previous.ordinal) {
            ++run;
          } else {
            assert(f.ordinal == previous.ordinal + 1);  // none skipped
            assert(f.startStep == step);
            assert(run >= 1 && run <= 3);
            seen[run] = true;
            run = 1;
          }
          previous = f;
        }
        assert(seen[1] && seen[2] && seen[3]);
      }
      // The gaze reaches its extremes and comes back to the owner, the idle
      // one less often than the timing one - that order is the difference
      // between the two moods and a swapped pair would be invisible.
      {
        uint32_t centre[3] = {0, 0, 0};
        for (int m = 0; m < 3; ++m) {
          bool left = false, right = false, up = false, down = false;
          for (uint32_t o = 0; o < 100000; ++o) {
            const FaceGazePoint g = faceGazePoint(o, moods[m]);
            if (g.x == 0 && g.y == 0) ++centre[m];
            left |= g.x == FACE_GAZE_X[0];
            right |= g.x == FACE_GAZE_X[4];
            up |= g.y == FACE_GAZE_Y[0];
            down |= g.y == FACE_GAZE_Y[2];
          }
          assert(left && right && up && down);
          // Centre only ever on even fixations, so at most half of them.
          assert(centre[m] * 2 <= 100000 && centre[m] * 10 > 100000);
        }
        assert(centre[2] < centre[0]);
      }

      // The blink schedule, swept rather than sampled: every gap over four
      // hours of slots, from the schedule itself.
      for (const FaceMood mood : awakeMoods) {
        const FaceMotion m = faceMotionFor(mood);
        const uint32_t slotMs = static_cast<uint32_t>(m.blinkFloorMs) + m.blinkJitterMs;
        uint32_t shortest = UINT32_MAX, longest = 0;
        uint64_t sum = 0;
        uint32_t gaps = 0;
        for (uint32_t slot = 1; slot < 4UL * 3600UL * 1000UL / slotMs; ++slot) {
          const uint32_t start = faceBlinkStartMs(slot, mood);
          const uint32_t gap = start - faceBlinkStartMs(slot - 1, mood);
          assert(gap >= m.blinkFloorMs && gap >= 2500);
          if (gap < shortest) shortest = gap;
          if (gap > longest) longest = gap;
          sum += gap;
          ++gaps;
          // The blink is shut in the middle of itself and open either side.
          assert(faceBlinkAmount(start + m.blinkMs * 4 / 10, mood) > 0.99f);
          assert(faceBlinkAmount(start + m.blinkMs * 3 + 200, mood) < 0.01f ||
                 faceHash(slot + 77U) % 5U == 0U);
          assert(faceBlinkAmount(start - 1, mood) < 0.01f);
        }
        // Not a metronome, and within the floor plus twice the jitter.
        assert(longest - shortest > m.blinkJitterMs);
        assert(longest <= m.blinkFloorMs + 2U * m.blinkJitterMs);
        // The average, against people's: a reader blinks every ten seconds or
        // so, someone at rest every five or six.
        const uint32_t mean = static_cast<uint32_t>(sum / gaps);
        // Deep focus reads deeper still, and the final minute and a low
        // battery sit between; a drowsy Pip blinks slowly and often.
        if (mood == FaceMood::Working) assert(mean >= 8000 && mean <= 12000);
        else if (mood == FaceMood::DeepFocus) assert(mean >= 10000 && mean <= 14000);
        else if (mood == FaceMood::FinalMinute || mood == FaceMood::LowBattery)
          assert(mean >= 5000 && mean <= 9000);
        else assert(mean >= 4000 && mean <= 7000);
      }
      // Pip's eyes are open far more often than shut: under 3 % of an hour.
      for (const FaceMood mood : awakeMoods) {
        uint32_t shut = 0;
        for (uint32_t t = 0; t < 3600000UL; t += 10) {
          if (facePoseAt(t, mood).closed) shut += 10;
        }
        assert(shut * 100UL < 3UL * 3600000UL);
      }
      // A view opens on Pip's eyes opening: shut at once, open by the end of
      // the wake unless a blink happens to fall there.
      for (const FaceMood mood : allMoods) {
        assert(facePoseAt(0, mood).closed);
        const FacePose awake = facePoseAt(FACE_WAKE_MS, mood);
        assert(awake.lidPct == faceShapeFor(mood).lidPct ||
               faceBlinkAmount(FACE_WAKE_MS, mood) > 0.0f);
      }

      // The pose key changes when, and only when, the picture would - and a
      // look is drawn as a movement, several frames, not as one cut.
      for (const FaceMood mood : allMoods) {
        uint32_t changes = 0;
        FacePose last = facePoseAt(0, mood);
        uint32_t key = facePoseKey(last), drawn = key, drawnAt = 0;
        for (uint32_t t = 1; t < 600000UL; ++t) {
          const FacePose p = facePoseAt(t, mood);
          const uint32_t k = facePoseKey(p);
          if (k == key)
            assert(p.eyeDx == last.eyeDx && p.eyeDy == last.eyeDy &&
                   p.pupilDx == last.pupilDx && p.pupilDy == last.pupilDy &&
                   p.eyeW == last.eyeW && p.eyeH == last.eyeH &&
                   p.bob == last.bob && p.lidPct == last.lidPct &&
                   p.closed == last.closed);
          // Drawn as the loop draws: a changed key, and a frame's time gone.
          if (k != drawn && t - drawnAt >= FACE_FRAME_MS) {
            ++changes;
            drawn = k;
            drawnAt = t;
          }
          key = k;
          last = p;
        }
        // Ten minutes is a couple of thousand frames - well under the eighteen
        // thousand a steady thirty a second would cost - and a good deal more
        // than the old face's few hundred, which is what alive costs.
        // Asleep moves only with its breath, and so costs a small fraction:
        // that is what lets a sleeping Pip stand in for the dim clock.
        if (mood == FaceMood::Asleep) assert(changes > 50 && changes < 1500);
        else assert(changes > 1500 && changes < 9000);
      }
      // On external power: the resting drift moves the pupils a pixel at
      // most, never out of the eye, never while asleep or shut, and Pip awake
      // at rest is never still for longer than a drift step. Paced at the
      // plugged-in cap it still stays well short of a steady fifty a second.
      for (const FaceMood mood : allMoods) {
        const FaceShape s = faceShapeFor(mood);
        const int16_t tx = static_cast<int16_t>(s.eyeW / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
        const int16_t ty = static_cast<int16_t>(s.eyeH / 2 - FACE_PUPIL_R - FACE_PUPIL_MARGIN);
        uint32_t moved = 0, frames = 0, drawn = 0, drawnAt = 0;
        for (uint32_t t = 0; t < 600000UL; t += 1) {
          const FacePose p = facePoseAt(t, mood);
          const FacePose d = faceWithDrift(p, t, mood);
          assert(abs(d.pupilDx - p.pupilDx) <= 1 && abs(d.pupilDy - p.pupilDy) <= 1);
          assert(abs(d.pupilDx) <= tx && abs(d.pupilDy) <= ty);
          assert(d.eyeW == p.eyeW && d.lidPct == p.lidPct && d.bob == p.bob);
          if (mood == FaceMood::Asleep || p.closed) {
            assert(facePoseKey(d) == facePoseKey(p));
          } else if (d.pupilDx != p.pupilDx || d.pupilDy != p.pupilDy) {
            ++moved;
          }
          const uint32_t k = facePoseKey(d);
          if (k != drawn && t - drawnAt >= FACE_FRAME_PLUGGED_MS) {
            ++frames;
            drawn = k;
            drawnAt = t;
          }
        }
        if (mood == FaceMood::Asleep) assert(moved == 0);
        else assert(moved > 100000);
        assert(frames < 600000UL / FACE_FRAME_PLUGGED_MS / 2);
      }

      // Tilt (PRODUCT_GUIDELINES.md, Pip's life). Built from the geometry
      // forwards - the picture's right and down in the board's frame, through
      // the clockwise turn the panel applies - and checked against
      // glassGravity()'s inverse on all four walls, as every rotation is.
      {
        struct V { float x, y, z; };
        // Native picture: down is +X, right is -Y (left is +Y).
        const auto boardOf = [](float px, float py, uint8_t r) {
          for (uint8_t i = 0; i < r; ++i) {  // clockwise: (x, y) -> (-y, x)
            const float t = px;
            px = -py;
            py = t;
          }
          return V{py, -px, 0.0f};
        };
        const int8_t walls[4] = {-1, -2, 1, 2};
        for (const int8_t axis : walls) {
          const uint8_t r = rotationForAxis(axis);
          const V down = boardOf(0, 1, r), right = boardOf(1, 0, r);
          // The picture's floor is the wall the cube rests on: the reading's up
          // axis is the other way.
          const int idx = abs(axis) - 1;
          const float upAlong[3] = {-down.x, -down.y, -down.z};
          assert(fabsf(upAlong[idx] - (axis > 0 ? 1.0f : -1.0f)) < 1e-5f);
          // Upright: gravity straight down the picture, no lean.
          GlassGravity g = glassGravity(-down.x, -down.y, -down.z, r);
          assert(fabsf(g.x) < 1e-5f && fabsf(g.y - 1.0f) < 1e-5f && g.n < 1e-5f);
          FaceTiltLean l = faceTiltTarget(g);
          assert(l.x == 0.0f && l.y == 0.0f);
          // Rolled so the picture's right side is low: Pip leans right, and
          // the further the roll the further, up to the whole lean.
          float last = 0.0f;
          for (int deg = 0; deg <= 60; deg += 5) {
            const float th = deg * 3.14159265f / 180.0f;
            const V grav{down.x * cosf(th) + right.x * sinf(th),
                         down.y * cosf(th) + right.y * sinf(th), 0.0f};
            g = glassGravity(-grav.x, -grav.y, -grav.z, r);
            l = faceTiltTarget(g);
            assert(l.x >= last && l.y == 0.0f);
            if (deg <= 5) assert(l.x == 0.0f);  // a desk a little out is level
            if (deg >= 30) assert(l.x == FACE_TILT_PX);
            last = l.x;
            // And the mirror image leans left.
            const V mirror{down.x * cosf(th) - right.x * sinf(th),
                           down.y * cosf(th) - right.y * sinf(th), 0.0f};
            assert(faceTiltTarget(glassGravity(-mirror.x, -mirror.y, 0.0f, r)).x == -l.x);
          }
          // Laid back towards the base, the floor of the picture is still the
          // floor: tipping the glass to the ceiling leans nothing until it
          // faces up, and a roll still leans the same way.
          const float th = 40.0f * 3.14159265f / 180.0f;
          g = glassGravity(-down.x * cosf(th), -down.y * cosf(th), sinf(th), r);
          assert(faceTiltTarget(g).y == 0.0f && faceTiltTarget(g).x == 0.0f);
        }
        // The anchor itself: USB-C edge on the desk (rotation 0) and the
        // board's +Y side - the native left - dipped: Pip leans left.
        {
          const float th = 20.0f * 3.14159265f / 180.0f;
          // Up reads -X; gravity gains +Y, so the reading gains -Y.
          const GlassGravity g = glassGravity(-cosf(th), -sinf(th), 0.0f, 0);
          assert(g.x < 0.0f && faceTiltTarget(g).x < 0.0f);
        }
        // Flat on the base, glass up: both ways lean, towards the low edge.
        for (uint8_t r = 0; r < 4; ++r) {
          const V down = boardOf(0, 1, r), right = boardOf(1, 0, r);
          const float th = 25.0f * 3.14159265f / 180.0f;
          // Gravity mostly into the base (+Z out of the back of the board,
          // so the reading is -Z up... either sign is a glass normal).
          GlassGravity g = glassGravity(-down.x * sinf(th), -down.y * sinf(th), -cosf(th), r);
          FaceTiltLean l = faceTiltTarget(g);
          assert(g.n > 0.8f && l.y > 0.0f && l.x == 0.0f);
          g = glassGravity(-right.x * sinf(th), -right.y * sinf(th), cosf(th), r);
          l = faceTiltTarget(g);
          assert(l.x > 0.0f && l.y == 0.0f);
          // Level on the base: nothing.
          g = glassGravity(0.0f, 0.0f, -1.0f, r);
          assert(faceTiltTarget(g).x == 0.0f && faceTiltTarget(g).y == 0.0f);
        }
        // No reading, no lean.
        assert(glassGravity(0, 0, 0, 1).x == 0.0f && glassGravity(NAN, 0, 0, 0).y == 0.0f);

        // Eased: settles inside a second, and holds whole pixels against noise.
        FaceTiltLean shown{0.0f, 0.0f};
        for (uint32_t t = 0; t < 1000; t += 10)
          shown = faceTiltEase(shown, FaceTiltLean{FACE_TILT_PX, 0.0f}, 10);
        assert(fabsf(shown.x - FACE_TILT_PX) < 0.25f);  // under the hysteresis
        {
          FaceTiltLean half = faceTiltEase(FaceTiltLean{0, 0}, FaceTiltLean{FACE_TILT_PX, 0}, 10);
          assert(half.x > 0.0f && half.x < FACE_TILT_PX / 2);
        }
        int16_t px = 3;
        for (float n = 2.4f; n <= 3.6f; n += 0.05f) px = faceTiltPixel(px, n);
        assert(px == 3);
        assert(faceTiltPixel(3, 3.8f) == 4 && faceTiltPixel(3, 2.2f) == 2);

        // Leaning, every mood stays inside the circle, the pupils inside the
        // eye and the eyes clear of the name; asleep, nothing leans.
        const int16_t full = static_cast<int16_t>(FACE_TILT_PX);
        for (const FaceMood mood : allMoods) {
          for (uint32_t t = 0; t < 1800000UL; t += 37) {
            const FacePose base = facePoseAt(t, mood);
            for (int16_t dx = -full; dx <= full; dx += full) {
              for (int16_t dy = -full; dy <= full; dy += full) {
                const FacePose p = faceWithTilt(base, dx, dy, mood);
                assert(facePoseReach(p) <= T_SAFE_R_RING);
                assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
                assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
                assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
                if (mood == FaceMood::Asleep) assert(facePoseKey(p) == facePoseKey(base));
              }
            }
          }
        }
      }

      // Asleep the eyes stay shut and still.
      for (uint32_t t = FACE_WAKE_MS; t < 3600000UL; t += 7) {
        const FacePose p = facePoseAt(t, FaceMood::Asleep);
        assert(p.closed && p.pupilDx == 0 && p.pupilDy == 0 && p.eyeDx == 0);
      }

      // Which mood: standby idles, drowses half way to its dim and sleeps
      // when dimmed or at night once left a minute; a low battery shows on
      // either; a timer works, focuses deep after twenty minutes, perks up in
      // a Pomodoro's last minute, and rests on a break.
      {
        FaceMoodInputs in{};
        in.drowsyAfterMs = faceDrowsyAfterMs(120);
        assert(in.drowsyAfterMs == 60000);
        in.trackedMs = 5 * 60000;
        in.remainingMs = 20 * 60000;
        assert(faceMoodFor(in) == FaceMood::Working);
        in.trackedMs = 21 * 60000;
        assert(faceMoodFor(in) == FaceMood::DeepFocus);
        in.pomodoro = true;
        in.remainingMs = 59000;
        assert(faceMoodFor(in) == FaceMood::FinalMinute);
        in.batteryLow = true;
        assert(faceMoodFor(in) == FaceMood::LowBattery);
        in.breakTimer = true;
        assert(faceMoodFor(in) == FaceMood::Resting);
        FaceMoodInputs sb{};
        sb.standby = true;
        sb.drowsyAfterMs = faceDrowsyAfterMs(120);
        assert(faceMoodFor(sb) == FaceMood::Idle);
        sb.batteryLow = true;
        assert(faceMoodFor(sb) == FaceMood::LowBattery);
        sb.untouchedMs = 61000;
        assert(faceMoodFor(sb) == FaceMood::Drowsy);
        sb.untouchedMs = 10000;
        sb.night = true;
        assert(faceMoodFor(sb) != FaceMood::Asleep);  // just tapped: awake
        sb.untouchedMs = FACE_NIGHT_SETTLE_MS;
        assert(faceMoodFor(sb) == FaceMood::Asleep);
        sb.night = false;
        sb.untouchedMs = 0;
        sb.dim = true;
        assert(faceMoodFor(sb) == FaceMood::Asleep);
        // Drowsy is always before the dim it leads to, inside 30 s to 10 min.
        for (uint32_t dim = 1; dim < 20000; ++dim) {
          const uint32_t d = faceDrowsyAfterMs(dim);
          assert(d >= 30000 && d <= 600000);
          if (dim * 1000UL > 30000UL) assert(d < dim * 1000UL);
        }
        assert(faceDrowsyAfterMs(0) == 600000);
        // Night: the quiet hours where set, else ten to seven; never without
        // a clock.
        assert(faceNight(23 * 60, false, 0, 0) && faceNight(6 * 60 + 59, false, 0, 0));
        assert(!faceNight(7 * 60, false, 0, 0) && !faceNight(12 * 60, false, 0, 0));
        assert(faceNight(13 * 60, true, 12 * 60, 14 * 60) &&
               !faceNight(23 * 60, true, 12 * 60, 14 * 60));
        assert(!faceNight(MINUTE_OF_DAY_UNKNOWN, false, 0, 0));
      }
      // A change of mood blends: the ends are the two poses, and every frame
      // between stays inside the circle and keeps its pupils in its eyes.
      for (const FaceMood a : allMoods) {
        for (const FaceMood b : allMoods) {
          for (uint32_t t = 900; t < 60000; t += 997) {
            const FacePose pa = facePoseAt(t, a), pb = facePoseAt(t, b);
            assert(facePoseKey(faceBlendPose(pa, pb, 0.0f)) == facePoseKey(pa));
            assert(facePoseKey(faceBlendPose(pa, pb, 1.0f)) == facePoseKey(pb));
            for (int k = 1; k < 10; ++k) {
              const FacePose p = faceBlendPose(pa, pb, k / 10.0f);
              assert(facePoseReach(p) <= T_SAFE_R_RING);
              assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
              assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
            }
          }
        }
      }
      {
        // A look in progress: the pupils pass through the points between, so
        // the loop has frames to draw rather than one jump.
        const FaceMotion m = faceMotionFor(FaceMood::Working);
        uint32_t frames = 0;
        for (uint32_t step = 6; step < 600; ++step) {
          const FaceFixation f = faceFixationAt(step);
          if (f.startStep != step) continue;
          const uint32_t t0 = step * m.stepMs;
          int16_t prev = facePoseAt(t0 - 1, FaceMood::Working).pupilDx;
          uint32_t distinct = 0;
          for (uint32_t t = t0; t < t0 + FACE_SACCADE_MS; t += FACE_FRAME_MS) {
            const int16_t x = facePoseAt(t, FaceMood::Working).pupilDx;
            if (x != prev) ++distinct;
            prev = x;
          }
          frames += distinct;
        }
        assert(frames > 100);
      }

      // The moods differ where they should: a break squints and blushes,
      // standby's lids are right up, a working Pip's just lowered.
      assert(faceShapeFor(FaceMood::Resting).smilePct > 0 &&
             faceShapeFor(FaceMood::Resting).blush);
      assert(faceShapeFor(FaceMood::Idle).lidPct == 0 &&
             faceShapeFor(FaceMood::Working).lidPct > 0);
      assert(faceShapeFor(FaceMood::Resting).mouthSag >
             faceShapeFor(FaceMood::Working).mouthSag);
      assert(faceMotionFor(FaceMood::Idle).eyeSharePct >
             faceMotionFor(FaceMood::Working).eyeSharePct);

      // The remembered view. A new cube opens standby on Pip and the timers
      // on the digits. Arriving on Pip or the digits is remembered, per screen;
      // arriving on a Marks view changes nothing. A byte of any other shape
      // reads as the defaults rather than as a view.
      {
        const uint8_t fresh = viewMemoryDefault();
        assert(viewMemoryOpening(fresh, true) == GlassView::Face);
        assert(viewMemoryOpening(fresh, false) == GlassView::Main);
        uint8_t m = fresh;
        m = viewMemoryAfter(m, false, GlassView::Face);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        assert(viewMemoryOpening(m, true) == GlassView::Face);
        m = viewMemoryAfter(m, false, GlassView::HourMarks);
        m = viewMemoryAfter(m, false, GlassView::PomodoroMarks);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        m = viewMemoryAfter(m, true, GlassView::Main);
        assert(viewMemoryOpening(m, true) == GlassView::Main);
        assert(viewMemoryOpening(m, false) == GlassView::Face);
        m = viewMemoryAfter(m, false, GlassView::Main);
        assert(viewMemoryOpening(m, false) == GlassView::Main);
        // What is stored is what loads, for every reachable memory.
        for (uint8_t bits = 0; bits < 4; ++bits) {
          const uint8_t stored = static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) | bits);
          assert(viewMemoryLoaded(stored, true) == stored);
        }
        // Absent, from another version, or with stray bits: the defaults.
        assert(viewMemoryLoaded(0, false) == fresh);
        assert(viewMemoryLoaded(0x00, true) == fresh);
        assert(viewMemoryLoaded(0xC1, true) == fresh);
        assert(viewMemoryLoaded(static_cast<uint8_t>((VIEW_MEMORY_VERSION << 6) | 0x04), true) == fresh);
      }

      // Taps on Pip (PRODUCT_GUIDELINES.md, The Face View). Taps within four
      // seconds build up to a giggle and stay there; a pause starts again; a
      // seventh inside ten seconds earns the cross squint and wipes the slate.
      // Run from just short of the rollover, since every comparison is a
      // difference of millis() values.
      {
        FaceTaps taps{};
        uint32_t now = 0xFFFFF000U;
        assert(faceNoteTap(taps, now) == FaceReaction::Noticed);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Happier);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Giggle);
        assert(faceNoteTap(taps, now += 1000) == FaceReaction::Giggle);
        assert(faceNoteTap(taps, now += 4000) == FaceReaction::Noticed);
        FaceTaps flood{};
        now = 0xFFFFE000U;
        FaceReaction last = FaceReaction::None;
        for (int i = 0; i < 7; ++i) {
          last = faceNoteTap(flood, now);
          if (i < 6) assert(last != FaceReaction::Cross);
          now += 1400;
        }
        assert(last == FaceReaction::Cross);
        assert(faceNoteTap(flood, now) == FaceReaction::Noticed);
        // Six in ten seconds is not "more than six".
        FaceTaps six{};
        for (int i = 0; i < 6; ++i) assert(faceNoteTap(six, 500U * i) != FaceReaction::Cross);
        // Seven spread past ten seconds is not a flood either.
        FaceTaps slow{};
        for (int i = 0; i < 7; ++i) assert(faceNoteTap(slow, 1700U * i) != FaceReaction::Cross);
      }
      {
        const FaceReaction kinds[4] = {FaceReaction::Noticed, FaceReaction::Happier,
                                       FaceReaction::Giggle, FaceReaction::Cross};
        for (const FaceMood mood : allMoods) {
          for (const FaceReaction r : kinds) {
            const uint32_t len = faceReactionMs(r);
            // Laid over many moments of the day: inside the circle, pupils
            // inside the eyes, and starting and ending on the pose beneath.
            for (uint32_t base = FACE_WAKE_MS; base < 3600000UL; base += 7919) {
              const FacePose under = facePoseAt(base, mood);
              assert(facePoseKey(faceReact(under, r, 0)) == facePoseKey(under));
              assert(facePoseKey(faceReact(facePoseAt(base + len, mood), r, len)) ==
                     facePoseKey(facePoseAt(base + len, mood)));
              for (uint32_t t = 0; t < len; t += 5) {
                const FacePose p = faceReact(facePoseAt(base + t, mood), r, t);
                assert(facePoseReach(p) <= T_SAFE_R_RING);
                assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
                assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
                // The hop never lifts Pip into the name: the eye's top, glow and
                // all, stays on row 70 or below - three rows above the highest
                // a resting Pip reaches, and a dozen clear of the name's
                // baseline at 58 (54, with descenders, under larger text).
                assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
              }
            }
            // Drawn as a movement: a reaction is many frames, not one cut.
            uint32_t frames = 0, key = 0;
            int16_t lowest = 0;
            uint8_t lidMid = 0, smileMid = 0;
            bool shutAtEnd = false;
            for (uint32_t t = 0; t < len; t += FACE_FRAME_MS) {
              const FacePose under = facePoseAt(60000 + t, mood);
              const FacePose p = faceReact(under, r, t);
              const uint32_t k = facePoseKey(p);
              if (k != key) ++frames;
              key = k;
              if (p.bob - under.bob < lowest) lowest = static_cast<int16_t>(p.bob - under.bob);
              if (t >= len / 2 && t < len / 2 + FACE_FRAME_MS) {
                lidMid = p.lidPct;
                smileMid = p.smilePct;
              }
              if (t + FACE_REACT_BLINK_MS + 40 > len && p.closed) shutAtEnd = true;
            }
            assert(frames > 15);
            assert(shutAtEnd);  // it ends on a blink
            if (r == FaceReaction::Cross) {
              assert(lidMid >= 25 && smileMid == 0);
            } else {
              assert(lowest <= -3);  // the hop is seen
              assert(smileMid >= 30 && lidMid <= 5);
            }
          }
        }
      }

      // Cameos: none longer than a second and a half, each inside the circle
      // and clear of the name in every mood, starting and ending on the pose
      // beneath, and drawn as a movement rather than a still.
      {
        const Cameo cameos[12] = {Cameo::Celebrating, Cameo::PickedUp, Cameo::Turned,
                                  Cameo::Nod, Cameo::Yawn, Cameo::Glance,
                                  Cameo::Tired, Cameo::Proud, Cameo::PluggedIn,
                                  Cameo::TargetMet, Cameo::MarkEarned, Cameo::Moved};
        for (const Cameo c : cameos) {
          const uint32_t len = cameoMs(c);
          assert(len > 0 && len <= CAMEO_MAX_MS);
          for (const FaceMood mood : allMoods) {
            assert(facePoseKey(faceCameoPose(c, 0, mood)) ==
                   facePoseKey(facePoseAt(CAMEO_AWAKE_MS, mood)));
            assert(facePoseKey(faceCameoPose(c, len, mood)) ==
                   facePoseKey(facePoseAt(CAMEO_AWAKE_MS + len, mood)));
            uint32_t frames = 0, key = 0;
            for (uint32_t t = 0; t < len; ++t) {
              const FacePose p = faceCameoPose(c, t, mood);
              assert(facePoseReach(p) <= T_SAFE_R_RING);
              assert(abs(p.pupilDx) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeW / 2);
              assert(abs(p.pupilDy) + FACE_PUPIL_R + FACE_PUPIL_EDGE <= p.eyeH / 2);
              assert(FACE_EYE_CY + p.eyeDy + p.bob - p.eyeH / 2 - FACE_GLOW_REACH >= 70);
              if (t % FACE_FRAME_MS == 0) {
                const uint32_t k = facePoseKey(p);
                if (k != key) ++frames;
                key = k;
              }
            }
            assert(frames >= 6);
          }
        }
        // The ones that say something with the eyes do: a yawn shuts them, a
        // start widens them, tiredness lowers the lids, celebration smiles.
        const FaceMood m = FaceMood::Working;
        assert(faceCameoPose(Cameo::Yawn, 500, m).closed);
        assert(faceCameoPose(Cameo::PickedUp, 300, m).eyeW >
               facePoseAt(CAMEO_AWAKE_MS + 300, m).eyeW);
        assert(faceCameoPose(Cameo::Tired, 400, m).lidPct >= 40);
        // Moved is the picked-up start, pose for pose.
        for (uint32_t t = 0; t <= cameoMs(Cameo::Moved); t += 10) {
          assert(facePoseKey(faceCameoPose(Cameo::Moved, t, m)) ==
                 facePoseKey(faceCameoPose(Cameo::PickedUp, t, m)));
        }
        // ...due once a run, 0.8 s in, and only with Pip up at both ends.
        constexpr uint32_t G = MOVED_CAMEO_GRACE_MS;
        assert(!movedCameoDue(true, true, true, false, G - 1, false, 0));
        assert(movedCameoDue(true, true, true, false, G, false, 0));
        assert(!movedCameoDue(true, true, true, true, G, false, 0));
        assert(!movedCameoDue(false, true, true, false, G, false, 0));
        assert(!movedCameoDue(true, false, true, false, G, false, 0));
        assert(!movedCameoDue(true, true, false, false, G, false, 0));
        // ...and not inside the cooldown after the last one, on a new run too.
        assert(!movedCameoDue(true, true, true, false, G, true, MOVED_CAMEO_COOLDOWN_MS - 1));
        assert(movedCameoDue(true, true, true, false, G, true, MOVED_CAMEO_COOLDOWN_MS));
        // The first ever is not held back by an unset clock.
        assert(movedCameoDue(true, true, true, false, G, false, 5));
        assert(MOVED_CAMEO_GRACE_MS + cameoMs(Cameo::Moved) <= TURN_GRACE_MS);
        assert(faceCameoPose(Cameo::Celebrating, 700, m).smilePct >= 50 &&
               faceCameoPose(Cameo::Celebrating, 700, m).blush);
        assert(faceCameoPose(Cameo::Glance, 400, m).pupilDy > 3);
        // The day cameos (E1): a target met looks up at the ring and smiles;
        // a mark earned smiles wide, blushes and hops.
        assert(faceCameoPose(Cameo::TargetMet, 300, m).pupilDy < -3);
        assert(faceCameoPose(Cameo::TargetMet, cameoPeakMs(Cameo::TargetMet), m).smilePct >= 30);
        assert(faceCameoPose(Cameo::MarkEarned, cameoPeakMs(Cameo::MarkEarned), m).blush);
        assert(faceCameoPose(Cameo::MarkEarned, 180, m).bob < 0);
        // /help draws a cameo from the firmware's own pose at its peak.
        const FacePose peak = faceCameoPose(Cameo::MarkEarned, cameoPeakMs(Cameo::MarkEarned), m);
        const FaceShape drawn = faceShapeOfPose(peak);
        assert(drawn.eyeW == peak.eyeW && drawn.mouthSag == peak.mouthSag &&
               drawn.lidPct == peak.lidPct && drawn.blush == peak.blush);
      }

      // When the day cameos play (E1).
      {
        assert(dayCameosOn(0));
        assert(!dayCameosOn(BUDDY_NO_DAY_CAMEOS));
        // Buddy cameos off turns these off too.
        assert(!dayCameosOn(BUDDY_NO_CAMEOS));
        assert(dayCameosOn(BUDDY_SAME_ON_USB));
        // A two-hour target crossed on this pass, and only then.
        assert(targetMetCameoDue(true, 120, 7199, 7200, false));
        assert(!targetMetCameoDue(true, 120, 7200, 7300, false));   // already met
        assert(!targetMetCameoDue(true, 120, 7000, 7100, false));   // not yet
        assert(!targetMetCameoDue(true, 120, 7199, 7200, true));    // shown today
        assert(!targetMetCameoDue(false, 120, 7199, 7200, false));  // not counted
        assert(!targetMetCameoDue(true, 0, 0, 10, false));          // no target
        // A record written all at once can jump the line.
        assert(targetMetCameoDue(true, 30, 0, 3600, false));
        // A mark plays its own cameo, except on Pomodoro complete.
        assert(markCameoDue(1, false));
        assert(!markCameoDue(1, true));
        assert(!markCameoDue(0, false));
      }

      // The finish's palette cost: Arduino_Canvas_Indexed never gives a slot
      // back, so each colour Pip is drawn in may add at most six on ink and
      // three on paper, whatever the owner picks.
      const uint16_t fills[6] = {T_LIME, T_LILAC, T_CORAL, T_MINT, T_PAPER,
                                 0x0000};
      for (const uint16_t fill : fills) {
        std::vector<uint16_t> inkSet, paperSet;
        const auto add = [](std::vector<uint16_t>& v, uint16_t c) {
          if (c == T_INK || c == T_PAPER) return;
          for (uint16_t x : v) if (x == c) return;
          v.push_back(c);
        };
        for (uint8_t i = 0; i < FACE_GLOW_RINGS; ++i)
          add(inkSet, mixRgb565(T_INK, fill, FACE_GLOW_MIX[i]));
        add(inkSet, mixRgb565(fill, T_INK, FACE_SHADE_MIX));
        add(inkSet, mixRgb565(fill, T_INK, FACE_PUPIL_EDGE_MIX));
        add(inkSet, fill);
        add(paperSet, mixRgb565(fill, T_INK, FACE_SHADE_MIX));
        add(paperSet, mixRgb565(fill, T_INK, FACE_PUPIL_EDGE_MIX));
        add(paperSet, fill);
        assert(inkSet.size() <= 7 && paperSet.size() <= 3);
      }
    }

    // Both bands have to be reachable on a circle, not just on the 240 px
    // square: the widest row of each must hold a fingertip, or the gesture
    // could not be started. The bottom band's widest row is its first.
    assert(2 * safeHalfWidth(SWIPE_BAND_ROWS - 1 - 120) >= FINGERTIP_PX);
    assert(2 * safeHalfWidth(240 - SWIPE_BAND_ROWS - 120) >= FINGERTIP_PX);
    // And a pull that starts at either band's deepest row still has room to
    // finish inside the glass, which is what makes the travel achievable.
    assert(SWIPE_BAND_ROWS - 1 + SWIPE_MIN_TRAVEL_PX < 240);
    assert(240 - SWIPE_BAND_ROWS - SWIPE_MIN_TRAVEL_PX >= 0);
  }
}
