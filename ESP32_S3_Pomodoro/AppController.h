#pragma once

#include "BoardHardware.h"
#include "ConfigStore.h"
#include "Connectivity.h"
#include "HistoryStore.h"
#include "Theme.h"

// MarkArt.h holds the marks' art as data; only AppController.cpp includes it,
// so the art is compiled into one translation unit.
struct MarkArt;

class AppController {
 public:
  void begin(ConfigStore& config, HistoryStore& history,
             BoardHardware& hardware, Connectivity& connectivity);
  void loop(uint32_t now);
  const char* stateName() const;
  // For loop()'s pause: on external power the cube turns quickly on every pass
  // (powerProfileFor()).
  bool fastLoop() const { return power_.fastLoop; }

 private:
  // tests/glass_render draws every screen on the host, in both text sizes, and
  // sets the state each one needs directly rather than driving the sensors.
  friend struct GlassRenderTest;

  struct RuntimeSession {
    bool valid = false;
    bool established = false;
    SessionKind kind = SessionKind::Work;
    bool pomodoro = false;
    // +5 after a finished Pomodoro: a countdown, written as an extension
    // rather than as another Pomodoro (D3).
    bool extension = false;
    uint8_t side = 0;
    char name[25]{};
    uint16_t colour = C_WHITE;
    uint32_t targetMs = 0;
    uint32_t trackedMs = 0;
    time_t startTimestamp = 0;
    // millis() at the start, so a start stamped before the clock was known
    // can be worked out once it is. See updateClockWatch().
    uint32_t startedAtMs = 0;
    // A Pomodoro started from a side, rather than a +5 extension or a break:
    // only these count towards the long break.
    bool countsToCycle = false;
    // The hyperfocus nudge is offered once per timer, not once per interval.
    bool hyperfocusNudged = false;
  } session_;

  ConfigStore* config_ = nullptr;
  HistoryStore* history_ = nullptr;
  BoardHardware* hardware_ = nullptr;
  Connectivity* connectivity_ = nullptr;
  DeviceState state_ = DeviceState::BootSetup;
  DeviceState menuReturnState_ = DeviceState::ClockStandby;
  // When the screen on the glass last changed. Taps are delivered on the lift,
  // so one whose finger went down before this was aimed at a screen that has
  // since gone - the second press of a nervous double tap on Start, which used
  // to land on the timer it had just started and pause it.
  uint32_t lastStateChangeAt_ = 0;
  // The pill drawn in its pressed look, so the frame can be put back if the
  // contact ends without a tap. HIT_NONE when nothing is pressed.
  uint8_t pressedHit_ = 0;
  // The stepper being held on the custom break screen, and when the next step
  // of its repeat is due. While one is held the press it began with is spent:
  // its lift steps nothing and its long press opens no menu.
  // The figures the session summary shows, taken when the session closed, and
  // when it went up.
  uint32_t summaryWorkSeconds_ = 0;
  uint32_t summaryWallSeconds_ = 0;
  uint32_t summaryShownAt_ = 0;
  // Setup's practice: the glass handed from BootSetup to the ordinary states
  // so the owner can run one session that writes nothing. It is a mode over
  // the whole state machine rather than a state of it - every session state
  // runs exactly as it will after setup, which is the point - so it is one
  // latch, set and cleared only in updatePractice()/abandonPractice(), and
  // the only thing it changes is that history and the checkpoint are not
  // written. While it is set, isSetupComplete() is false by construction.
  bool practice_ = false;
  uint8_t practiceStage_ = 0;        // the strip frame reached; PRACTICE_DONE at the end
  uint32_t practiceWorkSeconds_ = 0; // what the summary card shows, never written
  // DeviceState::ScreenPreview's screen, and when it went up.
  PreviewScreen previewScreen_ = PreviewScreen::None;
  uint32_t previewShownAt_ = 0;
  // Which line Saved or Break over last drew in its second row (-1 none yet).
  int8_t lastSessionHintShown_ = -1;
  // Whether the last frame went out under the finish's flood (finishFloodShown()
  // in CoreLogic.h): the face is otherwise still, so the bell's beats ask for
  // their own repaints, one at each edge.
  bool lastFloodShown_ = false;
  // Whether the frame being drawn is a flooded one, set at the top of render():
  // the two finished faces draw themselves on the opposite ground while it is.
  // frameFlooded_ is the frame on the glass, so the edge can skip the dip.
  bool flooded_ = false;
  bool frameFlooded_ = false;
  uint8_t repeatHit_ = 0;
  uint32_t repeatNextAt_ = 0;
  uint8_t repeatCount_ = 0;
  bool repeatFired_ = false;
  // A turn (1.9, ROADMAP_V2.md E0). The timer a lift paused, held aside
  // untouched while the side the cube landed on counts in. Only the count
  // running out closes it, as switched; a tap or a lift during the count puts
  // it back (heldTimerFate() in CoreTimer.h). The gentle run and the side it
  // ran on go aside with it, since startProvisional() resets both for the new
  // side. heldLiftAt_ is the lift that paused it, so the resume window and the
  // switched record's end both run from the moment it stopped counting.
  RuntimeSession heldTimer_;
  bool heldGentleRun_ = false;
  uint16_t heldGentleRunMinutes_ = 0;
  uint8_t heldLastActivitySide_ = 0;
  uint32_t heldLiftAt_ = 0;
  // The count's length for the timer now counting in: the provisional
  // threshold, or the switch wait on a turn (offerWaitMs()).
  uint32_t provisionalMs_ = 0;
  // The lift that paused a RUNNING timer, so the running face holds still in
  // the hand for TURN_GRACE_MS before the paused face replaces it
  // (turnGraceHoldsFace()). Cleared once the paused face is up.
  bool liftedFromRunning_ = false;
  // That lift was from Pip, so Pip - not the digits - is the face held through
  // the grace (pipHeldInGrace()), and liftCameoPlayed_ once its moved cameo has
  // played there, so the grace's end does not start Pip a second time.
  bool liftedFromPip_ = false;
  bool liftCameoPlayed_ = false;
  // Pip's moved cameo (movedCameoDue()): whether the run of movement now under
  // way began with Pip on the glass, and whether it has had its cameo.
  bool pipAtMotionStart_ = false;
  bool movedCameoSpent_ = false;
  // When the last moved cameo started, for MOVED_CAMEO_COOLDOWN_MS; zero
  // before any.
  uint32_t movedCameoAt_ = 0;
  // The Keep pill's minute, as last drawn: the completion face is otherwise
  // still, so this is what asks for its repaint. Zero while it reads +5.
  uint32_t shownKeepKey_ = 0;
  // A running timer on its own view with its backlight at the timer level
  // (DESIGN.md 10a), recomputed by updatePower() on every pass from the same
  // phase that sets the backlight, so the touch rule and the level cannot
  // disagree. The face itself is unchanged: it stays the full timer.
  bool timerDimmed_ = false;
  // A finger spent on something other than the screen under it - waking a
  // dimmed timer, skipping a cameo - as the finger that wakes dim standby is.
  // Held as that finger's press time, so a later finger is never mistaken
  // for it.
  bool spentFinger_ = false;
  uint32_t spentFingerPressAt_ = 0;
  // The rim hint (DESIGN.md 21c): when the bright timer face arrived (zero
  // while it is not up), the step under way (PEEK_HINT_STEPS when none), when
  // the last step ended, and when a hint last played.
  uint32_t peekFaceSince_ = 0;
  uint8_t peekStep_ = PEEK_HINT_STEPS;
  uint32_t peekStepEndedAt_ = 0;
  uint32_t peekLastAt_ = 0;
  bool peekEverPlayed_ = false;
  DeviceState dimReturnState_ = DeviceState::ClockStandby;
  // The screen ScreenOff is standing in front of, and the one a wake brings
  // back. Never a face over a timer: those are collapsed on the way in, which
  // keeps effectiveState() one hop deep.
  DeviceState screenOffReturnState_ = DeviceState::ClockStandby;
  // The resting side when the glass last went dim or dark, and when a run of
  // movement began - motionWakes()'s evidence that a hand, not a knock, moved
  // the cube.
  uint8_t darkSide_ = 0;
  uint32_t motionStartedAt_ = 0;
  bool motionSeen_ = false;
  // Travel quiet (A49): travelStep() in CoreLogic.h, stepped once a pass from
  // updateOrientation() and consulted by motion wake, turn-to-start and the
  // network's settled retry. A condition on those rules, not a state.
  TravelState travel_ = TRAVEL_IDLE;
  // The timer the revealed clock is standing in front of, so a tap can hand the
  // glass back to the screen the owner pulled it down over. Held rather than
  // recomputed from the session, because a face has to know what it is covering
  // even in the moment the thing underneath it stops existing.
  //
  // DimStandby never carries a glance and so never appears here: updatePower()
  // returns early while a timer runs, which is the whole of the time a glance
  // can be up.
  DeviceState glanceReturnState_ = DeviceState::ActivePomodoro;
  // Where declining the end-session question hands the glass back to. Only ever
  // one of the three running-timer states, because those are the only screens
  // the swipe that raises the question is armed on - which is what keeps
  // effectiveState() one hop deep.
  DeviceState endConfirmReturnState_ = DeviceState::ActiveOpenEndedTimer;
  OrientationSample orientation_{};
  bool focusSessionActive_ = false;
  bool focusSessionIdle_ = false;
  uint32_t focusSessionId_ = 0;
  uint32_t focusSessionStartedAt_ = 0;
  uint32_t focusSessionIdleStartedAt_ = 0;
  time_t focusSessionStartTimestamp_ = 0;
  // The running-timer checkpoint (see TimerCheckpoint). Held is whether one is
  // in NVS for the session now open, so ending the session knows to clear it.
  bool checkpointHeld_ = false;
  uint32_t lastCheckpointAt_ = 0;
  // The checkpoint in NVS is out of date with history: a finish was written
  // and the rewrite that drops the timer from the checkpoint failed. Retried
  // on every pass, at most once a second, until it lands (item 21) - a reset
  // in the minute before the routine rewrite would record the timer twice.
  bool checkpointStale_ = false;
  // Latched while the battery reads critical, so the graceful close runs once
  // rather than on every pass of a cube that is still running on it.
  bool batteryCriticalHandled_ = false;
  // When the battery first read critical; zero while it does not. The guard
  // waits BATTERY_CRITICAL_HOLD_MS from here before closing a session.
  uint32_t batteryCriticalSince_ = 0;
  // The battery closed the last session; standby says so until a charge.
  bool batteryClosedNotice_ = false;
  // When the battery closed it, in epoch seconds, for the browser's notice;
  // 1 when the clock was unset, which the browser reads as "a time unknown".
  time_t batteryClosedAt_ = 0;
  // Battery learning (B, C) - see updateBatteryLearning(). The profile the
  // last fold was measured under, so a change of preset restarts the wait.
  uint8_t batteryLearnProfile_ = 0xFF;
  uint32_t lastBatteryLearnAt_ = 0;
  // The run sighting last written, in epoch seconds, for the half-hour throttle.
  uint32_t batteryRunSavedAt_ = 0;
  // Set at boot from the reset reason: power-on or brown-out means the clock
  // and the cell went together, so an open run ended at its last sighting.
  bool batteryPowerLost_ = false;
  // The standby frame on the glass offers Start session (true) or says
  // "Charge to start" (false). A render cache like shownDarkMode_.
  bool shownStartAllowed_ = true;
  // Gentle start (item 11): the session has used its one gentle start, the
  // running timer belongs to a gentle run, and how many minutes that run has
  // put in so far. The completion face offers +10 while the run is short of
  // the side's own length.
  bool gentleUsed_ = false;
  bool gentleRun_ = false;
  uint16_t gentleRunMinutes_ = 0;
  // The finished timer was part of a gentle run still short of its length,
  // so the completion face leads with +10 instead of the break.
  bool completionGentle_ = false;
  // The completion face's long look: its pills are up. Cleared at each new
  // finish, set by a pickup or a tap - completionShowsChoices() in CoreLogic.h.
  bool completionLong_ = true;
  uint32_t completionLongAt_ = 0;
  // Pomodoros completed since the last long break, within this session.
  uint8_t pomodorosSinceLong_ = 0;
  // The last time the cube was seen moving. With lastInteractionAt_ it is the
  // idle guard's evidence that someone is still there.
  uint32_t activityAt_ = 0;
  uint32_t idleGuardRaisedAt_ = 0;
  uint32_t idleGuardTrackedMs_ = 0;
  // How long the cube had gone untouched and unmoved when the question was
  // raised, and the wall-clock moment that was (0 without a clock). Together
  // they are "last seen", which is where End and the unanswered close cut the
  // timer.
  uint32_t idleGuardSinceMs_ = 0;
  time_t idleGuardSeenWall_ = 0;
  // The wall clock as last seen on the loop, for updateClockWatch().
  int64_t clockSeenEpoch_ = 0;
  uint32_t clockSeenAt_ = 0;
  void updateClockWatch(uint32_t now);
  // How long the first onboarding page waits for touch before showing the
  // setup password without a press.
  static constexpr uint32_t BOOT_TOUCH_GRACE_MS = 8000;
  // Seconds finishSession() takes off the record's end stamp, once. Set only
  // by an idle close, so the record ends when the owner was last seen and its
  // start plus duration agrees with its end.
  uint32_t finishEndBackdateSeconds_ = 0;
  // Set only by an unanswered "Still on?": the record it writes is marked
  // unconfirmed, because nobody was there to say the minutes were work.
  bool finishUnconfirmed_ = false;
  DeviceState idleGuardReturnState_ = DeviceState::ActiveOpenEndedTimer;
  // Lifted, as liftStep() judges it, on the last pass: the leading edge of a
  // lift is what pauses a running timer.
  bool wasMoving_ = true;
  LiftGate liftGate_;
  // When the view last changed, so a press from before it is not a tap on it.
  uint32_t viewChangedAt_ = 0;
  bool pausedHadSession_ = false;
  bool decisionRequired_ = false;
  // The side the five-minute decision is about, tracked while the prompt is up.
  // The prompt outlives any one landing, so a press answering it starts the
  // activity of the face the cube is actually on rather than the one it was on
  // when the prompt first appeared.
  uint8_t decisionSide_ = 0;
  uint8_t pendingSide_ = 0;
  // A starting timer cancelled by a tap: the side it was on, when, and whether
  // the cube has been lifted since. cancelHoldsStart() in CoreLogic.h reads
  // them; zero side means no cancel is holding anything back.
  uint8_t cancelledSide_ = 0;
  uint32_t cancelledAt_ = 0;
  bool cancelMoved_ = false;
  // DeviceState::ChoosingSide's wait: the side the cube is set down on and
  // since when. Reset as the state is entered.
  SidePick sidePick_{0, 0};
  uint8_t lastActivitySide_ = 1;
  // The work side a running break was started over, from the Pomodoro complete
  // pill, and 0 for a break from the break side (onOwnFace() in CoreLogic.h).
  // Kept through Break over, whose start on that side waits for a lift
  // (breakOverHolds()); breakRestLifted_ records the lift.
  uint8_t breakRestSide_ = 0;
  bool breakRestLifted_ = false;
  uint32_t provisionalStartedAt_ = 0;
  uint32_t movementStartedAt_ = 0;
  uint32_t bootStartedAt_ = 0;
  uint32_t lastLoopAt_ = 0;
  uint32_t lastRenderAt_ = 0;
  uint32_t lastStandbyCheckAt_ = 0;
  // The Battery status row's own once-a-second check, in the manner of
  // lastStandbyCheckAt_/lastClockText_ below: BoardHardware keeps sampling
  // regardless of what is on the glass, so without this the row an owner is
  // actually looking at would sit on whatever it read at the moment they
  // opened the menu until some unrelated redraw happened to pass through it.
  uint32_t lastMenuBatteryCheckAt_ = 0;
  uint32_t lastInteractionAt_ = 0;
  uint32_t lastRenderedSecond_ = UINT32_MAX;
  // The ground tone of the frame on the glass, for the ground dip: render()
  // compares the next frame's against it. Kept on every frame, the boot
  // screen's included, so the first frame after boot compares honestly.
  uint16_t shownGround_ = T_INK;
  // Separate from lastRenderedSecond_: the live snapshot is pushed even on the
  // passes where nothing is repainted, because the browser is a second display
  // and it is not looking at the glass.
  uint32_t lastLiveSecond_ = UINT32_MAX;
  bool redraw_ = true;
  // Which of the four views is up (GlassView in CoreLogic.h). Not a
  // DeviceState: the timer underneath is unchanged and must keep running,
  // completing and being paused exactly as it does on the other views - a state
  // of its own would have to duplicate every one of those transitions. Cleared
  // by changeState(), so any departure at all - a pause, a completion, the menu
  // - hands the glass back to the digits rather than leaving a face or a mark on
  // a screen that has grown pills.
  GlassView view_ = GlassView::Main;
  // The entry a Marks view is showing (markEntries() in CoreLogic.h). Set when
  // the view opens, so each visit starts on the latest mark.
  uint8_t markEntry_ = 0;
  // The lifetime totals and the date each mark was crossed, from the same scan
  // that feeds standby's figures. Stale once a record is written, and rebuilt on
  // the next way into a screen that can show them, so a mark earned mid-session
  // reaches the glass at the next timer rather than at the next standby.
  MarkTally marks_{};
  bool marksStale_ = true;
  // Whether marks_ has been read from the store at all. Until it has, a record
  // added to it would be measured against zero and announce the first marks
  // of a cube that earned them long ago.
  bool marksLoaded_ = false;
  // What the record finishSession() last wrote added to marks_, and what the
  // finished screen on the glass says about it: the count carried onto
  // Pomodoro complete or Saved, and added to by a Keep filed from there.
  MarksCrossed lastFinishMarks_{};
  uint8_t screenMarks_ = 0;
  // How many marks of each ladder the owner has had on the glass. A dot lights
  // for a ladder holding more than this, and goes out when its view opens.
  HistoryStore::MarksSeen marksSeen_{};
  // When the face went up. Pip's pose is a pure function of time SINCE THEN
  // rather than of millis(), so the view opens on its eyes opening and looking
  // at you instead of a third of the way through someone else's schedule - and
  // an unsigned difference cannot be caught out by the rollover.
  uint32_t faceOpenedAt_ = 0;
  // The taps on Pip and the reaction the last one earned (faceNoteTap()).
  // Cleared whenever the face opens, so a reaction never carries across views.
  FaceTaps faceTaps_{};
  // Pip's lean towards the low side (faceTiltTarget()): eased, then held to
  // whole pixels with a little hysteresis, so only a real change of tilt costs
  // a frame. Eased only while Pip is on the glass, and back to level when not.
  FaceTiltLean tiltLean_{0.0f, 0.0f};
  int16_t tiltPxX_ = 0;
  int16_t tiltPxY_ = 0;
  uint32_t tiltAt_ = 0;
  // The cameo in front of the screen, if any (PRODUCT_GUIDELINES.md, Cameos):
  // a timed phase, not a state. cameoEndedAt_ is when the last one ended or
  // was skipped, so the screen behind gets its own first TAP_SETTLE_MS from
  // then; zero before any. batteryCameoSpent_ holds the low-battery cameo to
  // once a discharge, so a reading wavering at the line cannot replay it.
  // The mood Pip is blending from and to, and since when (faceBlendPose()).
  // Settled - from equal to to - whenever the face opens.
  FaceMood moodFrom_ = FaceMood::Working;
  FaceMood moodTo_ = FaceMood::Working;
  uint32_t moodAt_ = 0;
  // Standby dimmed while Pip was on the glass, so the dim draws Pip asleep
  // above the small clock rather than the dim clock (PRODUCT_GUIDELINES.md,
  // On standby). Read only in DimStandby.
  bool dimPip_ = false;
  Cameo cameo_ = Cameo::None;
  uint32_t cameoAt_ = 0;
  uint32_t cameoEndedAt_ = 0;
  bool batteryCameoSpent_ = false;
  // What external power lets the cube spend, worked out at the top of every
  // updatePower() (powerProfileFor()). powerKnown_ is false until the gauge has
  // read once, so a cube that boots on its cable is not greeted by the
  // Plugged in cameo as if the cable had just gone in.
  PowerProfile power_ = powerProfileFor(false, false, 0);
  bool powerKnown_ = false;

  // The slide (CoreLogic.h): a swipe that follows the finger and settles. A
  // presentation of the three swipes rather than a state of the device - the
  // state machine still changes exactly once, when a committed slide lands -
  // so it lives here beside the face view it moves, not in DeviceState.
  enum class SlideView : uint8_t {
    TimerBody, Face, HourMarks, PomodoroMarks, Clock, Glance, EndConfirm, Breaks
  };
  enum class SlidePhase : uint8_t { Idle, Following, Settling };
  struct Slide {
    SlidePhase phase = SlidePhase::Idle;
    SwipeEdge edge = SwipeEdge::None;
    // The middle band only: which way the finger went, and so which side the
    // other view comes in from. Read afresh every frame while following.
    bool rightwards = false;
    // The screen the slide started over. Anything that changes it - a finish,
    // a reminder, the cube being picked up - ends the slide where it stands.
    DeviceState origin = DeviceState::BootSetup;
    SlideView from = SlideView::TimerBody;
    SlideView to = SlideView::Face;
    // The middle band only: the view `to` draws, which openView() lands on if
    // the slide commits. With four views the direction chooses it, so it is
    // aimed afresh whenever the finger turns back (aimSlide()).
    GlassView toView = GlassView::Face;
    // Along the gesture's axis, 0 to SLIDE_SPAN: how far `to` has come in.
    int16_t offset = 0;
    // What the glass last showed, so an unchanged offset costs no frame.
    int16_t shown = -1;
    int16_t settleFrom = 0;
    int16_t settleTo = 0;
    uint32_t settleAt = 0;
    uint32_t settleMs = 0;
    // When the finger left a slide that is still following, waiting on the
    // driver's verdict; a guard, so a verdict that never comes settles back.
    uint32_t liftedAt = 0;
    // A rim hint's bounce (peekHintEdge()): settling out to PEEK_HINT_PX turns
    // round and settles home instead of landing, and never commits.
    bool hint = false;
    // For the bench (HARDWARE_TEST_PLAN.md 4.5d): frames drawn, and their cost.
    uint16_t frames = 0;
    uint32_t frameUs = 0;
  };
  Slide slide_;
  // Set while a slide draws its moving layers, so the ring - up to 721 lines a
  // frame - is drawn once, still, over them rather than twice and clipped away.
  bool skipRim_ = false;
  // The frame a committed slide lands on is already the screen the eye has
  // watched arrive, so it is not also dipped (DESIGN.md 10).
  bool suppressDip_ = false;
  // The menu ring dealing itself in after a long press; 0 when it is not.
  uint32_t menuDealAt_ = 0;
  // What Pip looked like when it was last drawn (facePoseKey()). Pip is the
  // only screen whose picture changes without the clock or the countdown
  // changing, so it carries its own "has this changed?" the way they carry
  // theirs - which is what keeps a still pixel from costing a frame.
  uint32_t lastFaceKey_ = 0;
  bool customBreakMode_ = false;
  uint16_t customBreakMinutes_ = 10;
  uint32_t endedTimerSeconds_ = 0;
  uint8_t endedTimerSide_ = 0;
  char endedTimerName_[25]{};
  // When the timer behind a finished screen ended, so the bell that opens it is
  // phased from the end and not from millis() - see completionBacklight().
  uint32_t completionShownAt_ = 0;
  // The activity colour is snapshotted with it. The timer that just finished
  // took its own copy when it started, so reading live configuration here would
  // let a colour edited in the browser change the ring on a screen that is
  // describing work already written to history.
  uint16_t completionColour_ = T_MINT;
  // What the overtime on the completion face belongs to, snapshotted at the
  // bell for the same reason as the colour. overtimeSince_ is the loop clock at
  // the bell, or at the last press of Keep.
  uint32_t overtimeSince_ = 0;
  time_t overtimeStartTimestamp_ = 0;
  uint8_t overtimeSide_ = 0;
  char overtimeName_[25]{};
  void keepOvertime(uint32_t now);
  // A finished screen the cube was turned away from without an answer, and the
  // side it waits on - see OwedPrompt in CoreLogic.h. Cleared by changeState()
  // on any state that answers it. The gentle run is held with it because the
  // provisional timer that took the cube away from the prompt resets it, and the
  // prompt's "ten more" depends on it.
  OwedPrompt owedPrompt_ = OwedPrompt::None;
  uint8_t owedSide_ = 0;
  bool owedGentleRun_ = false;
  void leaveOwedPrompt(OwedPrompt prompt);
  void returnToOwedPrompt();
  // ---------------------------------------------------------------------
  // The life-support reminders
  // ---------------------------------------------------------------------
  // Four clocks of TRACKED WORK, one per reminder, advanced from exactly the
  // delta the work timer's own tracked time is advanced by and from nowhere
  // else. That is what makes "time that was not tracked is not counted" true of
  // these as well: a cube left on the desk for an hour, or picked up, or sitting
  // on a completion prompt, moves none of them.
  //
  // They accumulate across the whole focus session rather than per timer, since
  // what the owner has not had is water, not water since the last Pomodoro.
  uint32_t lifeSupportElapsedMs_[LIFE_SUPPORT_KINDS]{};
  // Which reminders are waiting for the glass. Set when a clock reaches its
  // interval and cleared when the notice is shown - and only ever one deep per
  // kind, so a reminder that came due four times behind a long prompt arrives
  // once rather than four times over.
  bool lifeSupportDue_[LIFE_SUPPORT_KINDS]{};
  // What each clock still owes before it starts counting: its stagger
  // (lifeSupportStaggerMs()), set at every reset and paid off by the first
  // minutes of tracked work, so the named rhythms never fall due together.
  uint32_t lifeSupportLagMs_[LIFE_SUPPORT_KINDS]{};
  // The notice on the glass, as an index into the arrays above.
  // LIFE_SUPPORT_NONE when none is up.
  uint8_t lifeSupportShowing_ = LIFE_SUPPORT_NONE;
  // The colour and the name the notice was raised with, snapshotted for the
  // reason completionColour_ above is: the manual reminder's are the owner's to
  // edit from the browser at any moment, and a ground that changed halfway up a
  // pulse, or a name that changed under it, would be the cube arguing with
  // itself on a screen that is up for two seconds.
  uint16_t lifeSupportGround_ = T_LIFE_MANUAL_DEFAULT;
  char lifeSupportName_[LIFE_SUPPORT_NAME_SIZE]{};
  // Phased from the moment the notice appeared, for the reason the completion
  // breath is: the unsigned difference wraps exactly, and the pulse then opens
  // on the ink end rather than wherever millis() happened to be.
  uint32_t lifeSupportShownAt_ = 0;
  // A reminder switched on in setup's habits step, pulsing once over the setup
  // glass (renderBoot()); LIFE_SUPPORT_NONE otherwise. It borrows the
  // notice's ground, name and phase above, which nothing else is using while
  // the cube is in setup, and never enters LifeSupportReminder: there is no
  // timer under it to hand back to, and nothing in the reminder schedule moves.
  uint8_t setupReminderShowing_ = LIFE_SUPPORT_NONE;
  // What the setup glass last drew from the browser's side - its step, the
  // Wi-Fi trial, the sign-in - so a change asks for a frame. See loop().
  uint16_t lastSetupGlassKey_ = 0;
  // When the last notice came down, so two reminders that fell due together are
  // separated by a beat of the timer rather than reading as one long flash.
  uint32_t lifeSupportLastAt_ = 0;
  // The screen the notice is standing in front of. One of the three
  // running-timer states, or - for a reminder outside a session - the standby
  // clock, never a face that itself stands over something, which is what keeps
  // effectiveState() one hop deep.
  DeviceState lifeSupportReturnState_ = DeviceState::ActivePomodoro;
  // Long enough to see the timer again between two notices, short enough that
  // the second still belongs to the moment the first did.
  static constexpr uint32_t LIFE_SUPPORT_GAP_MS = 3000;
  uint8_t menuItem_ = 0;
  // Which menu entry is armed for its second, confirming press. 0xFF is none.
  // Cleared on every scroll and on every entry to the menu, so an arm cannot
  // outlive the moment it was made.
  uint8_t menuArmedItem_ = 0xFF;
  // A run of taps on an entry that counts them (menuTapAction() in
  // CoreLogic.h): the entry, how many so far, and the last one's lift. The run
  // is answered by updateMenuTaps() once MENU_TAP_RUN_MS passes quietly.
  uint8_t menuTapEntry_ = 0xFF;
  uint8_t menuTapCount_ = 0;
  uint32_t menuTapAt_ = 0;
  // A code standing over the menu until a tap: About's for the help page, or
  // Device PIN's for the web app. One at a time, so one field says which.
  enum class MenuCode : uint8_t { None, Help, WebApp };
  MenuCode menuCode_ = MenuCode::None;
  // The web app's code, encoded on the press that shows it rather than on
  // every frame: the address can change between two visits to the menu, but
  // not while the code stands.
  QrCode webAppCode_;
  // The hand-over: the web app's code on the clock standby, from the end of
  // setup until the dashboard has been opened over home Wi-Fi
  // (ConfigStore::dashboardOpened()). Its own copy of the code, encoded when
  // the address changes, so the menu's can come and go without it. A tap
  // puts it away until the next restart; the menu's Device PIN still has it.
  QrCode handOverCode_;
  char handOverIp_[16] = {};
  bool handOverDismissed_ = false;
  bool handOverDrawn_ = false;
  // Today's page: 0 for the day, 1 to 4 for a side (nextTodayPage() in
  // CoreLogic.h). Back to the day whenever the menu opens or Today is
  // selected again, so the entry always opens on the question its name asks.
  uint8_t menuTodayPage_ = TODAY_DAY_PAGE;
  // A restart from About: due once the frame saying so has reached the glass.
  bool menuRestartDue_ = false;
  uint32_t menuRestartAt_ = 0;
  // Hold to sleep. When the long press opened the menu, and whether that same
  // finger may still carry on into the sleep timer: set on the opening, and
  // cleared for good by its lift, by travel, by a turn, or by a refusal - a
  // hold that has once stopped counting never starts again.
  uint32_t menuOpenedAt_ = 0;
  bool menuHoldLive_ = false;
  // The finger has left a full ring, and the cube is waiting out
  // SLEEP_HOLD_SETTLE_MS before asking enterDeepSleep() to arm the wake line.
  bool sleepHoldLifted_ = false;
  uint32_t sleepHoldLiftedAt_ = 0;
  // The step of the sweep the frame on the glass shows, in the manner of
  // shownOfferSide_: compared rather than timed, so a repaint is asked for
  // only when the ring has something new to fill.
  uint8_t shownSleepHoldKey_ = 0xFF;
  // Glass down to sleep (glassDownStep() in CoreLogic.h). When the current rest
  // on the glass settled, whether there is one, and what it has already done,
  // so each step is taken once per rest and a refused sleep is not re-asked at
  // the loop rate. All three clear the moment the cube leaves the glass.
  bool glassDownResting_ = false;
  uint32_t glassDownSince_ = 0;
  GlassDownStep glassDownDone_ = GlassDownStep::None;
  uint8_t onboardingPage_ = 0;
  // Set once the network page has handed over to the PIN page on its own, so
  // Back stays usable afterwards. See the note at the test in loop().
  bool autoAdvancedToPin_ = false;
  // What the calibration screen is currently showing. Held rather than read
  // afresh in render() so the comparison that requests a repaint and the frame
  // that answers it cannot disagree.
  uint8_t calibrationSide_ = 0;
  uint8_t calibrationResultSide_ = 0;
  // The offer the frame on the glass is carrying, so the comparison that asks
  // for a repaint and the frame that answers it cannot disagree - and so a
  // condition re-derived on every loop pass costs one repaint rather than one
  // per pass. See the note beside startOfferSide().
  uint8_t shownOfferSide_ = 0;
  // The appearance the frame on the glass is in, for the same reason and in the
  // same manner as shownOfferSide_ above: the setting can move from the browser
  // without anything on this side being told, so the repaint is driven by the
  // difference rather than by whoever changed it.
  bool shownDarkMode_ = false;
  // The text size and the standby battery mark the frame on the glass was
  // drawn with. Both change from outside the state machine - the browser saves
  // the one, the cell crosses a line for the other - and neither moves the
  // standby face's minute tick, so each asks for its own repaint.
  bool shownLargerText_ = false;
  bool shownBatteryMark_ = false;
  bool calibrationResultSaved_ = false;
  bool calibrationSteady_ = false;
  bool calibrationRightKind_ = false;
  // The hold that captures the side by itself, as Connectivity reports it:
  // how far through (the ring fills with it), and whether the face down is
  // one another side has already taken.
  float calibrationHeld_ = 0.0f;
  bool calibrationTaken_ = false;
  String menuMessage_;
  // What the Battery status row last showed, compared rather than timed: the
  // reading itself only moves in whole percentage points and named minute
  // bands, so a plain per-second tick would repaint identical pixels far more
  // often than the figure actually changes.
  String lastMenuBatteryText_;
  // Which network lines were last drawn; see update().
  uint8_t lastNetworkShown_ = 0;
  String lastClockText_;
  // The standby figures, held as rendered text rather than as numbers. They are
  // read from LittleFS, which is far too slow to touch on the render path, so
  // they are computed when standby is entered and again when the date rolls
  // over - see refreshStandbyStats().
  char standbyFocusText_[STAT_TEXT_SIZE]{};
  char standbyStreakText_[STAT_TEXT_SIZE]{};
  // The day's figure in larger text's shorter wording; see focusTodayShortText().
  char standbyFocusShortText_[STAT_TEXT_SIZE]{};
  // The storage mark on the standby face, and the two figures the menu turns it
  // back into words with. Sampled in refreshStandbyStats() rather than read on
  // the render path - see the note there.
  bool standbyStorageWarning_ = false;
  bool standbyStorageTrimmed_ = false;
  bool standbyStorageDropping_ = false;
  // Whether usage() has been asked at all, and whether it could answer: a
  // store not yet read and one that cannot be read are different sentences.
  bool standbyStorageRead_ = false;
  bool standbyStorageValid_ = false;
  uint8_t standbyStoragePercent_ = 0;
  uint32_t standbyStorageUsed_ = 0;
  uint32_t standbyStorageTotal_ = 0;
  // How far back history goes once the store has trimmed, as "3 Mar" (item
  // 12). Empty until a trim, or if no surviving record has a date.
  char standbyKeptFrom_[8]{};
  bool standbyStatsValid_ = false;
  // Today's tracked work by side, from the same scan, for the day ring and the
  // menu's Today entry. Seconds rather than a finished ring: the ring is built
  // from them and the CURRENT targets at draw time (dayRingNow()), so a target
  // changed in the browser shows on the next frame rather than the next scan.
  uint32_t standbySideSeconds_[4]{};
  uint32_t standbyTodaySeconds_ = 0;
  // The date the two figures above describe, so a midnight rollover and the
  // first NTP answer after a cold boot both refresh them.
  String standbyStatsDate_;

  void changeState(DeviceState state);
  void refreshStandbyStats();
  void updateOrientation(uint32_t now);
  void updateCalibrationLink(uint32_t now);
  void updatePractice(uint32_t now);
  void abandonPractice(uint32_t now);
  void notePractice(PracticeEvent event);
  void showPreview(PreviewScreen screen, uint32_t now);
  void updatePreviewRequest(uint32_t now);
  PreviewGlass previewGlass() const;
  void updateSession(uint32_t now, uint32_t delta);
  // The four clocks, advanced by the same delta the tracked timer took. Called
  // from updateSession() rather than from loop() so there is one place that
  // decides what counts as tracked work, and one delta that reaches both.
  void advanceLifeSupport(uint32_t delta);
  // A63: the same clocks on wall time, from the standby clock in working
  // hours with no session open. Only the trigger is new; the notice, its
  // order, its wait and its retirement are the ones above.
  bool onStandbyClock() const;
  bool remindersCountingOutside() const;
  // Minutes since local midnight, or MINUTE_OF_DAY_UNKNOWN with no clock.
  int16_t localMinuteOfDay() const;
  void updateAppearance();
  // Pip notices the day (E1): a side's target crossed, a mark earned.
  void updateDayCameos(uint32_t now);
  void noteWrittenToday(uint8_t side, uint32_t seconds);
  uint32_t sideSecondsToday(uint8_t side) const;
  uint32_t sideWrittenSinceScan_[4]{};
  uint32_t targetSeenSeconds_[4]{};
  bool targetSeenPrimed_ = false;
  uint8_t targetCameoMask_ = 0;
  String targetCameoDate_;
  uint8_t markCameoOwed_ = 0;
  // localtime_r() once per wall minute rather than on every 10 ms pass; a
  // time-zone change reaches it within the minute.
  mutable time_t minuteCacheWall_ = 0;
  mutable int16_t minuteCache_ = MINUTE_OF_DAY_UNKNOWN;
  // Raises a waiting notice when the glass is free to carry one, and retires
  // the one that is up when its pulse is finished.
  void updateLifeSupport(uint32_t now);
  void raiseLifeSupport(uint8_t index, uint32_t now);
  // Back to zero, for the start and the end of a focus session. A reminder that
  // came due in the last minute of one has nothing to say in the next.
  void resetLifeSupport(uint32_t now);
  // The name on the glass: the product's for the three fixed reminders, the
  // owner's for the manual one.
  String lifeSupportLabel(uint8_t index) const;
  // How many reminders would actually run, which is what the menu prints. Asked
  // through lifeSupportArmed(), so an enabled reminder with no interval is
  // counted the way it behaves - not at all.
  uint8_t lifeSupportArmedCount() const;
  void handleTouch(const TouchEvent& touch, uint32_t now);
  void updatePower(uint32_t now);
  // What the screen on the glass is for, which is what decides how long it is
  // held lit (screenPhase() in CoreLogic.h). Reads state_ rather than
  // effectiveState() - see the definition.
  ScreenContext screenContext() const;
  // Puts the glass dark in front of the current screen, and brings that screen
  // back. wakeScreen() answers whether there was anything to wake, so a touch
  // or a lift that woke the glass can be spent on that alone.
  void enterScreenOff();
  bool wakeScreen(uint32_t now);
  // A lift or a turn while the glass is dim or dark, outside a session.
  void updateMotionWake(uint32_t now);
  void updateTravel(uint32_t now);
  // A settled rest on the glass: dark over an open session, asleep without.
  void updateGlassDown(uint32_t now);
  // changeState()'s body. changeState() keeps a dark glass dark through the
  // transitions nobody is there to see - a held session closing by itself -
  // and wakeScreen() is the one caller that must get past that.
  void enterState(DeviceState state);
  bool setPanelRotation(uint8_t rotation);
  void followGravityRotation();
  bool applySideRotation(uint8_t side);
  void beginCurrentSide(uint32_t now);
  void updateChoosingSide(uint32_t now);
  void startProvisional(uint8_t side, uint32_t now);
  void startExtension(uint32_t now, uint16_t minutes);
  void startBreak(uint16_t minutes, uint32_t now, uint8_t restSide = 0);
  void pauseSession();
  void resumeSession();
  void endPausedTimer();
  void startOfferedSide(uint32_t now);
  void discardProvisional();
  void cancelProvisional(uint32_t now);
  void finishSession(TimerOutcome outcome);
  void writeCheckpoint(uint32_t now);
  void updateCheckpoint(uint32_t now);
  void updateBatteryGuard(uint32_t now);
  void updateBatteryLearning(uint32_t now);
  bool sessionStartAllowedNow() const;
  // The break selector's four minutes, in the order breakChoices() gives;
  // returns the index of the long break or BREAK_CHOICE_NONE.
  uint8_t breakChoiceMinutes(uint16_t out[4]) const;
  void applyRemoteCommand(uint32_t now);
  void startRemoteSide(uint8_t side, uint32_t now);
  RemoteGlass remoteGlass() const;
  // P2 and A5: the menu lets go after a minute untouched. See
  // menuTimeoutAction().
  void updateMenuTimeout(uint32_t now);
  void updateMenuTaps(uint32_t now);
  void clearMenuTaps();
  // Hold to sleep: carries the menu's opening hold on into SleepHold, and
  // answers the lift. See SleepHold in AppTypes.h.
  void updateSleepHold(uint32_t now);
  // Sleep from the menu, by its entry or by the hold: one path, so both run
  // the same refusals and the same fallback when the wake line will not arm.
  void sleepFromMenu(uint32_t now);
  const char* sleepRefusal() const;
  // The menu or its sleep timer: the two states that are the device menu as
  // far as everything outside them is concerned.
  bool menuOnGlass() const {
    return state_ == DeviceState::DeviceMenu ||
           state_ == DeviceState::SleepHold;
  }
  void updateIdleGuard(uint32_t now);
  // answered: End was pressed. Unanswered, the record is marked unconfirmed.
  void closeIdleTimer(uint32_t now, bool answered);
  void updateHyperfocus(uint32_t now);
  bool longBreakOwed() const;
  bool batteryLowNow() const;
  bool batteryMarkNow() const;
  const char* livePhase() const;
  void beginFocusSession(uint32_t now);
  void endFocusSession(uint32_t now, bool automatic = false);
  void cancelFocusSession(uint32_t now);
  // The running timer's tracked seconds - what finishSession() would write to
  // history, which is NOT what the timer face is showing. displaySeconds()
  // counts a Pomodoro DOWN, so a confirmation built from it would promise to
  // save four minutes while writing twenty-one.
  uint32_t sessionSavedSeconds() const;
  void updateFocusSession(uint32_t now);
  // Which screen is really in charge, seen through the faces that stand in front
  // of another one - the device menu, the revealed clock, and the end-session
  // question. Four call sites wrote this ternary out by hand, and each would
  // have had to learn about the glance separately: miss one and the timer keeps
  // running on three of them and silently stops on the fourth. The third face
  // proved the point, so standingOverTimer() below now names the set once.
  DeviceState effectiveState() const;
  bool effectiveTimingState() const;
  // Whether the screen on the glass is a face in front of another one. Written
  // as the list rather than as state_ != effectiveState(), which happens to be
  // equivalent today only because no return member can hold a face: that is an
  // invariant three call sites away, and a predicate that quietly depended on it
  // would answer "no face" the day one did.
  bool standingOverTimer() const;
  bool activeTimer() const;
  // Resting square on a side, rather than only held still near one: what a
  // finished screen asks of a turn before it takes it as an answer.
  bool setDownOnSide() const;
  // Whether a pull from either rim currently means anything. The driver is told
  // once a pass, because whether the gestures exist is a property of the state
  // machine rather than of the glass.
  //
  // One predicate for both. They read as opposites - a glance costs nothing, an
  // end writes history - but the screens that can offer them are the same
  // screens for the same reason, and those are also the only screens with no
  // drawn control in either band. Splitting the test would invite a second
  // answer to a question that has one.
  bool swipeGesturesAvailable() const;
  bool endSwipeFromBreaks() const;
  // Which screens offer the four views. A superset of the two rim gestures:
  // standby has views worth reaching but nothing to end and no clock to reveal
  // over itself, so the bands are no longer armed together. That divergence is
  // why setSwipeArmed() takes them as separate arguments.
  bool viewsAvailable() const;
  // A view other than the timer or the clock, on a screen that offers one.
  bool showingView(GlassView view) const {
    return view_ == view && viewsAvailable();
  }
  // A timer that has earned its place in history and has not been written yet -
  // the owner's work, not the cube's guess about what they are doing. It is what
  // makes the ink timer face the right thing to draw on a paused screen, and
  // what the cube must never close without being asked.
  bool holdingTimer() const {
    return session_.valid && session_.established;
  }
  // The face the cube is resting on, when starting it would replace the held
  // timer - and 0 when there is nothing to offer.
  //
  // Derived on every read rather than latched, and deliberately so. The offer is
  // not a fact the firmware knows separately from the cube's pose, so there is no
  // sixth flag to clear at the eight sites that already clear pausedHadSession_
  // and decisionRequired_ - and the pill and the press consult the same accessor,
  // which is the only way DESIGN.md 7 can hold. The one stored value is
  // shownOfferSide_, a render cache in the manner of calibrationSide_: it exists
  // so the panel repaints when the answer changes rather than once per loop pass.
  uint8_t startOfferSide() const;
  String startOfferText(uint8_t side) const;
  DeviceState activeStateForSession() const;
  const ActivityConfig* activityForSide(uint8_t side) const;
  uint32_t displaySeconds() const;
  float progress() const;

  // The website's type scale, named by role rather than by point size, so a
  // screen asks for an eyebrow and cannot accidentally set one in 18 pt.
  enum class Text : uint8_t {
    Eyebrow,  // 9 pt bold, tracked, uppercase, muted - the site's .eyebrow
    Meta,     // 9 pt regular, muted - footnotes and status; 12 pt bold under
              // larger text
    // Metadata that stays 9 pt regular under larger text: a credential the
    // owner has to copy exactly, on a row the circle has no 12 pt width for.
    MetaStandard,
    Body,     // 12 pt bold - activity headings and primary actions
    Title,    // 18 pt bold - state titles
    Hero      // 24 pt bold - the clock and timer, digits only
  };

  // The site's button system: one filled primary, one hairline secondary, one
  // danger, plus an accent fill for the break presets.
  enum class Pill : uint8_t { Primary, Hairline, Danger, Accent };

  // A drawn touch target. Hit testing reads these rather than its own hardcoded
  // thresholds, so a tap can only land on something the frame actually shows.
  struct Hit {
    int16_t x = 0, y = 0, width = 0, height = 0;
    uint8_t id = 0;
    // What was drawn there, so the pressed look can redraw the same pill.
    String label;
    uint8_t style = 0;
    uint16_t accent = 0;
  };
  static constexpr uint8_t MAX_HITS = 6;
  Hit hits_[MAX_HITS];
  uint8_t hitCount_ = 0;
  // The menu's ring, recorded the same way and for the same reason: the band a
  // frame actually drew is the band a tap can land in. A wedge is not a
  // rectangle, and twelve boxes approximating twelve arcs would put the
  // corners of each box over its neighbour - so this is one target that
  // answers with an index rather than twelve that answer with a name.
  //
  // segments == 0 means the frame drew no ring, which is every screen but the
  // menu; resetHits() puts it back to that before each frame.
  struct RingHit {
    // The band a touch selects in, which reaches further in than the band the
    // frame draws: inner is T_MENU_TOUCH_INNER, not T_MENU_RING_INNER. The two
    // differ on purpose - see the note on that constant.
    int16_t inner = 0, outer = 0;
    uint8_t segments = 0;
    uint8_t baseId = 0;
    uint8_t centreId = 0;
  };
  RingHit ringHit_;
  // The ground's ROLE, which is what the pill and ring styles read to decide
  // whether they are drawing on paper or on ink, and the tone actually painted.
  // They are the same value on every screen but the breathing completion one,
  // where the paint drifts a little towards the activity colour and the role
  // must not drift with it: a Primary pill on ink is a paper fill either way.
  //
  // The role is the painted value and not the state, so in the dark appearance
  // it is T_INK on every screen - see the note in Theme.h. Both fields are
  // written by clear(), which every render path calls before it draws anything,
  // so these initialisers are only ever the value before the first frame.
  uint16_t ground_ = T_PAPER;
  uint16_t groundTone_ = T_PAPER;
  uint32_t lastOverflowWarningAt_ = 0;

  void render(uint32_t now);
  void clear(uint16_t colour = theme().groundCalm);
  void clear(uint16_t colour, uint16_t tone);
  const GFXfont* fontFor(Text role) const;
  // Larger text (A52, DESIGN.md 8). Metadata and pill labels take the 12 pt
  // face; a layout that cannot hold it at its standard geometry says so with
  // sized(standard, larger) at the call site, so scripts/check_layout.py can
  // read both layouts out of the same line rather than guess at a branch.
  bool largerText() const;
  int16_t sized(int16_t standard, int16_t larger) const {
    return largerText() ? larger : standard;
  }
  const char* sized(const char* standard, const char* larger) const {
    return largerText() ? larger : standard;
  }
  // The pill label's face: the 12 pt one under larger text when the pill holds
  // it with a third of its height clear each side, the 9 pt one otherwise.
  const GFXfont* pillFont(const String& text, int16_t width,
                          int16_t height) const;
  // A layout's secondary row: drawn at the standard size and given up under
  // larger text, so the rows that remain can grow rather than everything
  // shrinking to fit (A52). centredLarger() is the counterpart, a row drawn
  // only under larger text - a shorter wording where the standard one is too
  // wide for the 12 pt face. Text::Eyebrow routes to centredEyebrow().
  void centredSecondary(const String& text, int16_t y, Text role,
                        uint16_t colour, int16_t safeRadius = T_SAFE_R_PLAIN);
  void centredLarger(const String& text, int16_t y, Text role, uint16_t colour,
                     int16_t safeRadius = T_SAFE_R_PLAIN);
  int16_t advanceWidth(const String& text, Text role) const;
  void warnIfClipped(const String& text, int16_t y, int16_t height,
                     int16_t width, int16_t safeRadius);
  void centred(const String& text, int16_t y, Text role, uint16_t colour,
               int16_t safeRadius = T_SAFE_R_PLAIN);
  void centredEyebrow(const String& text, int16_t y, uint16_t colour,
                      int16_t safeRadius = T_SAFE_R_PLAIN);
  void heroDigits(const String& text, int16_t y, uint16_t colour);
  // A time of day: the digits in role's face and, on a 12-hour clock, "am" or
  // "pm" in the 9 pt face on the same baseline, centred as one group.
  void centredClock(const ClockText& clock, int16_t y, Text role,
                    uint16_t colour, int16_t safeRadius = T_SAFE_R_PLAIN);
  String fitted(const String& text, int16_t budget, Text role) const;
  // safeRadius is passed on to both rows, so the second line is measured where
  // it actually lands rather than against the glass - which matters on the one
  // screen that wraps, since the menu ring leaves it a much smaller circle.
  bool wrapsWhole(const String& text, Text role, int16_t budget) const;
  void centredWrapped(const String& text, int16_t y, Text role,
                      uint16_t colour, int16_t budget, int16_t lineHeight = 18,
                      int16_t safeRadius = T_SAFE_R_PLAIN);
  // One line carrying a mark and a word, centred as a group. moon picks which
  // of the two; scripts/check_layout.py measures the pair together.
  void centredMarked(const String& text, int16_t y, Text role, uint16_t colour,
                     bool moon, int16_t safeRadius = T_SAFE_R_PLAIN);
  void drawStepDots(int16_t y, uint8_t step, uint8_t total);
  void drawRing(float fraction, uint16_t colour);
  // The open-ended timer's mark: a fixed-length arc whose START moves, rather
  // than a fixed start whose length grows. phase is 0..1 of one revolution.
  void drawOrbitPip(float phase, uint16_t colour);
  void drawBrandMark(int16_t cx, int16_t cy);
  // The appearance marks. Both are T_MARK_RADIUS and are drawn from their
  // centre, so the two states of the setting occupy the same box and the line
  // does not shift as it is toggled.
  void drawSunMark(int16_t cx, int16_t cy, uint16_t colour);
  void drawMoonMark(int16_t cx, int16_t cy, uint16_t colour);
  // The menu's band: one segment per entry, the selected one filled, an icon
  // in each. Records the ring as this frame's touch target. The icons
  // themselves are file-local, beside the life-support set they follow.
  void drawMenuRing(uint8_t selected);
  // The storage mark: a caution triangle, and the only thing on the standby
  // face drawn in the danger register. Says that the store is at its limit and
  // the oldest sessions are going; the menu says it in words.
  void drawStorageMark(int16_t cx, int16_t cy);
  // Today against the counted daily targets, from the standby scan and the
  // current settings; see dayRing() in CoreLogic.h.
  DayRing dayRingNow() const;
  bool restDayToday() const;
  // The standby face's rim: the day ring in the sides' colours, or the plain
  // hairline when there is no day to measure.
  void drawDayRim();
  void drawBatteryMark(int16_t cx, int16_t cy);
  // safeRadius is the radius the pill must stay inside. It defaults to the
  // glass, but a screen that fills the progress ring has to pass the ring's
  // inner bound instead, or a control is drawn over the ring - which neither
  // the panel nor scripts/check_layout.py would report.
  void drawPill(int16_t x, int16_t y, int16_t width, int16_t height,
                const String& text, Pill style, uint8_t id = 0,
                uint16_t accent = T_MINT,
                int16_t safeRadius = T_SAFE_R_PLAIN);
  void resetHits();
  void addHit(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t id);
  // The pill under a press, redrawn in its pressed look and pushed to the glass
  // at once: the cube has no sound and no vibration, so this is the whole of
  // its answer to a finger until the lift.
  void showPressed(uint16_t x, uint16_t y);
  // Starts, or advances, a press-and-hold repeat on the custom break stepper.
  void updateRepeat(uint32_t now);
  void stepCustomBreak(uint8_t hit, uint8_t step);
  uint32_t offerWaitNowMs() const;
  // The turn's held timer (heldTimer_): set aside for a count, given back, or
  // closed as switched once the new side establishes.
  void beginTurn(uint8_t side, uint32_t now);
  void holdForTurn();
  bool restoreHeldTimer();
  void closeHeldTimer(uint32_t now);
  // The timer a checkpoint carries: the running one, or the one held aside
  // while another side counts in.
  const RuntimeSession& checkpointTimer() const {
    return session_.valid && session_.established ? session_ : heldTimer_;
  }
  void drawStatusMark(int16_t x, int16_t y, uint8_t bars, bool onInk);
  // Records the band drawn by drawMenuRing(). A touch inside it answers
  // baseId + the index of the segment it landed in, counting clockwise from
  // twelve, so the ids stay contiguous the way the break presets' do.
  // centreId answers a touch inside the band rather than in it, so the ring
  // describes the whole face: no rectangle has to stand in for the disc the
  // wedges enclose, and the four slivers an inscribed square would leave dead
  // stay live.
  void addRingHit(int16_t inner, int16_t outer, uint8_t segments,
                  uint8_t baseId, uint8_t centreId);
  uint8_t hitAt(uint16_t x, uint16_t y) const;
  uint8_t nearestTarget(uint16_t x, uint16_t y,
                        int16_t maxBelow = MIN_TARGET_PX) const;
  void renderBoot();
  void updateSetupGlass(uint32_t now);
  bool handOverShowing() const;
  void updateHandOver();
  void renderSetupPreview(const SetupPreview& preview, uint32_t now);
  void renderPreviewScreen(uint32_t now);
  void renderClock(bool dimmed);
  void renderConfirmation();
  void renderEndConfirmation();
  void renderSessionSummary();
  void renderTimer(uint32_t now);
  void updateCompletionLook(uint32_t now);
  FinishCue finishCueNow(uint32_t now) const;
  bool finishFloodNow(uint32_t now) const;
  void revealCompletion(uint32_t now);
  void updatePeekHint(uint32_t now);
  void drawGrabbers();
  void drawGrabber(int16_t y, uint16_t colour);
  void renderProvisional(uint32_t now, uint16_t colour);
  void renderFace(uint32_t now);
  // entry: -1 for the entry being browsed; a slide bringing a Marks view in
  // passes the entry it will open on.
  void renderMarks(bool hours, int16_t entry = -1);
  // The four dots at the foot of every view, the current one filled and a
  // ladder with an unseen mark lit. y is the row: inside the ring on a timer,
  // nearer the rim on standby, which has none.
  void drawViewDots(uint16_t ground);
  // The one-entry track beside a Marks view's art: which entry is up, and that
  // there are others above or below it to drag to.
  void drawMarkTrack(uint8_t entry, uint8_t entries, uint8_t earned);
  void drawMarkArt(const MarkArt& art, bool silhouette, int16_t x, int16_t y);
  // keepFaceClock: a slide started the face's clock as it brought the face in,
  // and the face it lands on keeps that gaze rather than restarting it.
  void openView(GlassView view, uint32_t now, bool keepFaceClock = false);
  SlideView slideViewOf(GlassView view) const;
  void aimSlide(GlassView target, uint32_t now);
  void noteMarksSeen(GlassView view);
  bool slideOffered() const;
  void beginSlide(SwipeEdge edge, bool rightwards, uint32_t now);
  bool slideFromGesture(TouchGesture gesture, uint32_t now);
  void settleSlide(int16_t to, uint32_t now);
  void updateSlide(uint32_t now);
  void finishSlide(uint32_t now, bool drawNow);
  void renderSlide(uint32_t now);
  void drawSlideView(SlideView view, uint32_t now, bool arriving = false);
  void drawSlideViewAs(SlideView view, uint32_t now, bool arriving);
  void drawHeldRim();
  void openGlance();
  void raiseEndQuestion();
  // Pip (DESIGN.md, "The buddy"). The mood comes from the screen; the pose
  // from facePoseAt(); these draw it in the finish, layer by layer.
  FaceMood faceMood() const;
  // Pip as it stands at now: the mood's pose with any tap reaction over it.
  FacePose facePose(uint32_t now) const;
  // Pip is on the glass: the face view, or standby's dim on Pip.
  bool pipOnGlass() const;
  bool pipHeldInGrace() const;
  // Follows faceMood() into moodTo_, starting a blend when it changes; and
  // settles the blend outright, for a face that has just opened.
  void updateFaceMood(uint32_t now);
  void settleFaceMood();
  // Cameos: whether one may play now, the one a change of state earns, and
  // the frame drawn in front of the screen while it does.
  bool cameoAllowed() const;
  void updateFaceTilt(uint32_t now);
  // The movement pause's leading edge, and what counts as the cube turned.
  void rearmLift();
  bool offRestingFace() const;
  uint8_t breakAlsoSide() const;
  void startCameo(Cameo cameo, uint32_t now);
  void endCameo(uint32_t now);
  void noteTransitionCameo(DeviceState from, bool litBefore);
  void renderCameo(uint32_t now);
  void drawPip(const FacePose& pose, uint16_t fill, bool onInk);
  void drawPipLit(const FacePose& pose, uint16_t fill, bool onInk, bool eyes);
  void drawPipShapes(const FacePose& pose, int16_t grow, int16_t insetW,
                     int16_t insetH, int16_t lift, uint16_t colour, bool eyes,
                     bool mouth);
  void drawPipStroke(int16_t cx, int16_t cy, int16_t half, int16_t sag,
                     int16_t radius, uint16_t colour);
  void renderMoving();
  void renderChoosingSide();
  void renderTimerEnded();
  void renderCompletion(uint32_t now);
  void renderBreakSelection();
  void renderBreakComplete();
  // The reminder: a pulsing ground, an icon, and the name. Drawn from the
  // snapshot taken when it was raised rather than from live configuration, so a
  // colour or a name edited in the browser cannot change the notice halfway
  // through its own pulse.
  void renderLifeSupport(uint32_t now, uint8_t index);
  void renderIdleGuard();
  void drawLifeSupportIcon(uint8_t index, int16_t cx, int16_t cy);
  void renderMenu();
  void renderMenuCode();
  void drawCode(const QrCode& code, const String& caption);
  void renderHandOver();
  void renderSleepHold(uint32_t now);
  void renderSleeping();
  void renderCalibration();
  void activateMenuItem(uint32_t now);
  uint8_t todaySidesEnabled() const;
  uint8_t todayPageSide() const;
  void todayPageText(char* value, size_t valueSize, char* hint,
                     size_t hintSize) const;
  void raiseSetupNetwork(uint32_t now);
  String menuDetail(uint8_t item) const;
};
