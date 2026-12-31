// Every screen the cube draws, drawn on the host in both text sizes and read
// back pixel by pixel.
//
// check_layout.py measures what it can read out of the source: literal rows,
// named stand-ins, one call at a time. What it cannot see is the frame as a
// whole - a 12 pt descender landing on the capitals of the row under it, an
// address with no space to break at cut to "192.168.10.1..", a line built at
// runtime that runs off the glass. Larger text shipped with all three, and the
// glass shows each without complaint. So this compiles AppController.cpp
// unchanged against stand-ins for the board (stub/), puts the controller into
// each state, calls render(), and fails on:
//
//   - the firmware's own warnIfClipped() report, which it prints and nothing
//     else ever reads;
//   - ink outside the visible circle;
//   - two runs of text touching, with no clear pixel between them;
//   - text touching a pill it is not the label of;
//   - a value cut with "..", on a screen whose text must be whole.
//
// Built and run by tests/glass_render_test.py, which copies the sketch into a
// scratch folder first: AppController.cpp's quoted includes would otherwise
// find the real BoardHardware.h beside it before the stand-in.

#include "AppController.cpp"

#include <cassert>
#include <functional>
#include <string>
#include <vector>

uint32_t g_millis = 1000000;
SerialStub Serial;
SerialStub& Log = Serial;
EspStub ESP;
uint32_t esp_random() { return 4; }  // a fixed PIN and password: 444444, qqqq...

struct Rig {
  ConfigStore config;
  HistoryStore history;
  BoardHardware hardware;
  Connectivity net;
  AppController app;
};

struct Scenario {
  std::string name;
  std::function<void(Rig&)> setup;
  // Activity names are fitted on purpose, so a screen that shows a long one
  // may end a run with "..". Nothing else may.
  bool namesMayBeFitted = false;
};

struct GlassRenderTest {
  static void session(Rig& r, const char* name, uint32_t targetMinutes,
                      uint32_t trackedSeconds, bool pomodoro = true) {
    auto& s = r.app.session_;
    s.valid = true;
    s.established = true;
    s.kind = SessionKind::Work;
    s.pomodoro = pomodoro;
    s.side = 1;
    strncpy(s.name, name, sizeof(s.name) - 1);
    s.colour = T_MINT;
    s.targetMs = targetMinutes * 60000UL;
    s.trackedMs = trackedSeconds * 1000UL;
    r.app.focusSessionActive_ = true;
  }

  static void dark(Rig& r) {
    r.config.data().ext.appearanceMode = APPEARANCE_DARK;
    setThemeDark(true);
  }

  // A practised owner: every lesson used twice, so no hint takes a row. The
  // scenarios that leave this out draw a new owner's glass, hints and all.
  static void learnAll(Rig& r) {
    for (uint8_t i = 0; i < LESSON_COUNT; ++i) {
      r.config.noteLesson(static_cast<Lesson>(i));
      r.config.noteLesson(static_cast<Lesson>(i));
    }
  }

  // Lifetime totals for the Marks views, dated so an earned mark shows the
  // widest date the glass writes. Seen counts stay at nought, so the dots of
  // any ladder with a mark are lit.
  static void marks(Rig& r, uint64_t workSeconds, uint32_t pomodoros) {
    MarkTally t;
    t.addWork(static_cast<uint32_t>(workSeconds > UINT32_MAX ? UINT32_MAX : workSeconds), 1790726400);
    for (uint32_t i = 0; i < pomodoros; ++i) t.addPomodoro(1790726400);
    r.app.marks_ = t;
    r.app.marksStale_ = false;
    r.app.marksLoaded_ = true;
  }

  static void paused(Rig& r, uint8_t restingSide) {
    session(r, "Writing", 25, 400);
    r.app.orientation_.stable = true;
    r.app.orientation_.side = restingSide;
  }

  static std::vector<Scenario> scenarios() {
    using S = DeviceState;
    // The configured maximum, so every fitted() budget is exercised.
    static const char* LONG_NAME = "Quarterly planning revie";
    std::vector<Scenario> list = {
        {"standby", [](Rig& r) { r.app.state_ = S::ClockStandby; }},
        {"standby, 12-hour clock", [](Rig& r) { r.net.clock12 = true; r.app.state_ = S::ClockStandby; }},
        {"standby, widest figures", [](Rig& r) {
           strcpy(r.app.standbyFocusText_, "24h 59m focused today");
           strcpy(r.app.standbyStreakText_, "No focus this week");
           strcpy(r.app.standbyFocusShortText_, "24h 59m today");
           r.app.state_ = S::ClockStandby; }},
        {"standby, day ring", [](Rig& r) {
           r.app.standbyStatsValid_ = true;
           strcpy(r.app.standbyFocusText_, "24h 59m focused today");
           strcpy(r.app.standbyStreakText_, "No focus this week");
           strcpy(r.app.standbyFocusShortText_, "24h 59m today");
           r.config.data().dailyTargetOffMask = 0x08;
           r.app.standbySideSeconds_[0] = 3600;
           r.app.standbySideSeconds_[1] = 600;
           r.app.standbySideSeconds_[2] = 7200;
           r.app.state_ = S::ClockStandby; }},
        {"standby, no known network", [](Rig& r) { r.net.noKnown = true; r.net.wifi = false; r.app.state_ = S::ClockStandby; }},
        {"standby, setup network only", [](Rig& r) { r.net.setupOnly = true; r.net.wifi = false; r.app.state_ = S::ClockStandby; }},
        {"standby, closed by the battery", [](Rig& r) { r.app.batteryClosedNotice_ = true; r.app.state_ = S::ClockStandby; }},
        {"standby, charge to start", [](Rig& r) {
           r.hardware.battery_.valid = true;
           r.hardware.battery_.millivolts = 3300;
           r.hardware.battery_.percent = 1;
           r.app.batteryClosedNotice_ = true;
           r.app.standbyStorageWarning_ = true;
           r.app.state_ = S::ClockStandby; }},
        {"standby, charge to start, day's figure", [](Rig& r) {
           r.hardware.battery_.valid = true;
           r.hardware.battery_.millivolts = 3300;
           r.hardware.battery_.percent = 1;
           strcpy(r.app.standbyFocusShortText_, "24h 59m today");
           r.app.state_ = S::ClockStandby; }},
        {"timer glance", [](Rig& r) { session(r, "Writing", 0, 36000, false); r.app.state_ = S::TimerGlance; }},
        {"start a session?", [](Rig& r) { r.app.state_ = S::StartSessionConfirmation; }},
        {"pick a side", [](Rig& r) { r.app.focusSessionActive_ = true; r.app.state_ = S::ChoosingSide; }},
        {"pick a side, practice", [](Rig& r) { r.app.focusSessionActive_ = true; r.app.practice_ = true; r.app.practiceStage_ = 0; r.app.state_ = S::ChoosingSide; }},
        {"standby, practised", [](Rig& r) { learnAll(r); r.app.state_ = S::ClockStandby; }},
        {"session ended", [](Rig& r) { r.app.summaryWorkSeconds_ = 102 * 60; r.app.summaryWallSeconds_ = 125 * 60; r.app.state_ = S::SessionSummary; }},
        {"session ended, widest figures", [](Rig& r) { r.app.summaryWorkSeconds_ = 359940; r.app.summaryWallSeconds_ = 359940; r.app.state_ = S::SessionSummary; }},
        {"preview, Pomodoro complete", [](Rig& r) { r.app.completionColour_ = T_MINT; r.app.overtimeSince_ = g_millis; r.app.previewScreen_ = PreviewScreen::Finish; r.app.state_ = S::ScreenPreview; }},
        {"preview, break length", [](Rig& r) { r.app.previewScreen_ = PreviewScreen::Breaks; r.app.state_ = S::ScreenPreview; }},
        {"preview, session ended", [](Rig& r) { r.app.summaryWorkSeconds_ = 102 * 60; r.app.summaryWallSeconds_ = 125 * 60; r.app.previewScreen_ = PreviewScreen::Summary; r.app.state_ = S::ScreenPreview; }},
        {"practice, running", [](Rig& r) { session(r, "Writing", 25, 400); learnAll(r); r.app.practice_ = true; r.app.state_ = S::ActivePomodoro; }},
        {"practice, clock, start", [](Rig& r) { r.app.practice_ = true; r.app.practiceStage_ = 0; r.app.state_ = S::ClockStandby; }},
        {"practice, waiting for a side", [](Rig& r) { r.app.practice_ = true; r.app.practiceStage_ = 0; r.app.focusSessionActive_ = true; r.app.state_ = S::MovingPaused; }},
        {"practice, lifted", [](Rig& r) { session(r, "Writing", 25, 400); learnAll(r); r.app.practice_ = true; r.app.practiceStage_ = 1; r.app.state_ = S::MovingPaused; }},
        {"practice, glance", [](Rig& r) { session(r, "Writing", 25, 400); r.app.practice_ = true; r.app.practiceStage_ = 3; r.app.glanceReturnState_ = S::ActivePomodoro; r.app.state_ = S::TimerGlance; }},
        {"practice, break", [](Rig& r) { session(r, "Break", 5, 60); r.app.session_.kind = SessionKind::Break; r.app.practice_ = true; r.app.practiceStage_ = 4; r.app.state_ = S::ActivePomodoro; }},
        {"timer ended, session still open", [](Rig& r) { strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; g_millis = 4001; r.app.state_ = S::TimerEnded; }},
        {"end this session?", [](Rig& r) { session(r, "Writing", 0, 36000, false); r.app.state_ = S::EndSessionConfirmation; }},
        {"end this session?, practice", [](Rig& r) { session(r, "Writing", 0, 36000, false); r.app.practice_ = true; r.app.practiceStage_ = 4; r.app.state_ = S::EndSessionConfirmation; }},
        {"provisional", [](Rig& r) {
           session(r, "Writing", 25, 0);
           r.app.pendingSide_ = 1;
           r.app.provisionalStartedAt_ = g_millis - 3000;
           r.app.state_ = S::ProvisionalActivity; }},
        {"provisional, long name", [](Rig& r) {
           session(r, LONG_NAME, 25, 0);
           r.app.pendingSide_ = 1;
           r.app.provisionalStartedAt_ = g_millis - 3000;
           r.app.state_ = S::ProvisionalActivity; }, true},
        {"starting timer cancelled", [](Rig& r) {
           r.app.focusSessionActive_ = true;
           r.app.orientation_.stable = true;
           r.app.orientation_.side = 1;
           r.app.cancelledSide_ = 1;
           r.app.state_ = S::MovingPaused; }},
        {"running", [](Rig& r) { session(r, "Writing", 25, 400); learnAll(r); r.app.state_ = S::ActivePomodoro; }},
        {"running, long name", [](Rig& r) { session(r, LONG_NAME, 25, 400); learnAll(r); r.app.state_ = S::ActivePomodoro; }, true},
        {"running, glance hint", [](Rig& r) { session(r, "Writing", 25, 400); g_millis = 4000 * 31; r.app.state_ = S::ActivePomodoro; }},
        {"running, end hint", [](Rig& r) { session(r, "Writing", 25, 400); g_millis = 4000 * 32; r.app.state_ = S::ActivePomodoro; }},
        {"running past an hour", [](Rig& r) { session(r, "Writing", 0, 86399, false); learnAll(r); r.app.state_ = S::ActiveOpenEndedTimer; }},
        {"running, battery low", [](Rig& r) {
           session(r, "Writing", 25, 400);
           r.hardware.battery_.valid = true;
           r.hardware.battery_.millivolts = 3500;
           r.hardware.battery_.percent = 8;
           learnAll(r);
           r.app.state_ = S::ActivePomodoro; }},
        // Opened two seconds ago, so Pip is awake rather than opening its eyes.
        {"face view", [](Rig& r) { session(r, "Writing", 25, 86399); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }},
        {"face view, long name", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }, true},
        {"face view on standby", [](Rig& r) { r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ClockStandby; }},
        // The face follows the appearance, so it is drawn in dark as well.
        {"face view, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 86399); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }},
        {"face view on standby, dark", [](Rig& r) { dark(r); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ClockStandby; }},
        // A break is Pip's smiling squint, with the blush - the lids and the
        // ovals are the shapes most able to reach something they should not.
        {"face view, break", [](Rig& r) { session(r, "Break", 5, 100); r.app.session_.kind = SessionKind::Break; r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActiveBreak; }},
        {"face view, break, dark", [](Rig& r) { dark(r); session(r, "Break", 5, 100); r.app.session_.kind = SessionKind::Break; r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActiveBreak; }},
        // A tap's reaction at the top of its hop, the highest Pip ever gets,
        // under the longest name; and the cross squint at its fullest.
        {"face view, tapped, hop", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.faceTaps_.reaction = FaceReaction::Giggle; r.app.faceTaps_.reactAt = g_millis - (FACE_HOP_DIP_MS + FACE_HOP_MS / 2); r.app.state_ = S::ActivePomodoro; }, true},
        {"face view, tapped, hop, dark", [](Rig& r) { dark(r); session(r, LONG_NAME, 25, 400); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.faceTaps_.reaction = FaceReaction::Giggle; r.app.faceTaps_.reactAt = g_millis - (FACE_HOP_DIP_MS + FACE_HOP_MS / 2); r.app.state_ = S::ActivePomodoro; }, true},
        {"face view, too many taps, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 400); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.faceTaps_.reaction = FaceReaction::Cross; r.app.faceTaps_.reactAt = g_millis - 700; r.app.state_ = S::ActivePomodoro; }},
        {"face view on standby, tapped", [](Rig& r) { r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.faceTaps_.reaction = FaceReaction::Happier; r.app.faceTaps_.reactAt = g_millis - 600; r.app.state_ = S::ClockStandby; }},
        // Cameos, each at its fullest, in front of the screen it plays over.
        // Tired is the one with words of its own, on the figure's row.
        {"cameo, celebrating", [](Rig& r) { session(r, LONG_NAME, 25, 1500); r.app.overtimeSince_ = g_millis; r.app.state_ = S::PomodoroComplete; r.app.cameo_ = Cameo::Celebrating; r.app.cameoAt_ = g_millis - 250; }, true},
        {"cameo, celebrating, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 1500); r.app.overtimeSince_ = g_millis; r.app.state_ = S::PomodoroComplete; r.app.cameo_ = Cameo::Celebrating; r.app.cameoAt_ = g_millis - 250; }},
        // Lifted from Pip: Pip, not the digits, held through the turn's grace,
        // then its start in front of it.
        {"face view, lifted, held in the grace", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.app.faceOpenedAt_ = g_millis - 2000; r.app.liftedFromRunning_ = true; r.app.liftedFromPip_ = true; r.app.lastLoopAt_ = g_millis; r.app.movementStartedAt_ = g_millis - 300; r.app.state_ = S::MovingPaused; }, true},
        {"cameo, moved, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 400); r.app.faceOpenedAt_ = g_millis - 2000; r.app.liftedFromRunning_ = true; r.app.liftedFromPip_ = true; r.app.lastLoopAt_ = g_millis; r.app.movementStartedAt_ = g_millis - 930; r.app.state_ = S::MovingPaused; r.app.cameo_ = Cameo::Moved; r.app.cameoAt_ = g_millis - 130; }},
        {"cameo, moved, standby", [](Rig& r) { r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ClockStandby; r.app.cameo_ = Cameo::Moved; r.app.cameoAt_ = g_millis - 130; }},
        {"cameo, picked up, dark", [](Rig& r) { dark(r); paused(r, 1); r.app.state_ = S::MovingPaused; r.app.cameo_ = Cameo::PickedUp; r.app.cameoAt_ = g_millis - 130; }},
        {"cameo, yawn", [](Rig& r) { session(r, "Break", 5, 300); r.app.session_.kind = SessionKind::Break; r.app.state_ = S::BreakComplete; r.app.cameo_ = Cameo::Yawn; r.app.cameoAt_ = g_millis - 400; }},
        {"cameo, tired", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.app.state_ = S::ActivePomodoro; r.app.cameo_ = Cameo::Tired; r.app.cameoAt_ = g_millis - 900; }, true},
        {"cameo, tired, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 400); r.app.state_ = S::ActivePomodoro; r.app.cameo_ = Cameo::Tired; r.app.cameoAt_ = g_millis - 400; }},
        {"cameo, proud", [](Rig& r) { r.app.summaryWorkSeconds_ = 102 * 60; r.app.summaryWallSeconds_ = 125 * 60; r.app.state_ = S::SessionSummary; r.app.cameo_ = Cameo::Proud; r.app.cameoAt_ = g_millis - 700; }},
        {"cameo, plugged in", [](Rig& r) { r.app.state_ = S::ClockStandby; r.app.cameo_ = Cameo::PluggedIn; r.app.cameoAt_ = g_millis - 500; }},
        {"cameo, plugged in, dark", [](Rig& r) { dark(r); r.app.state_ = S::ClockStandby; r.app.cameo_ = Cameo::PluggedIn; r.app.cameoAt_ = g_millis - 500; }},
        {"cameo, target met", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.app.state_ = S::ActivePomodoro; r.app.cameo_ = Cameo::TargetMet; r.app.cameoAt_ = g_millis - 650; }, true},
        {"cameo, target met, dark", [](Rig& r) { dark(r); session(r, "Writing", 0, 4000, false); r.app.state_ = S::ActiveOpenEndedTimer; r.app.cameo_ = Cameo::TargetMet; r.app.cameoAt_ = g_millis - 300; }},
        {"cameo, mark earned", [](Rig& r) { strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; r.app.screenMarks_ = 1; r.app.state_ = S::TimerEnded; r.app.cameo_ = Cameo::MarkEarned; r.app.cameoAt_ = g_millis - 180; }},
        {"cameo, mark earned, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 400); r.app.state_ = S::ActivePomodoro; r.app.cameo_ = Cameo::MarkEarned; r.app.cameoAt_ = g_millis - 750; }},
        {"cameo, glance, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 400); r.app.state_ = S::ActivePomodoro; r.app.cameo_ = Cameo::Glance; r.app.cameoAt_ = g_millis - 300; }},
        // Every mood, at a moment it is fully itself: deep in focus, the last
        // minute, a low battery, drowsy on standby, and asleep on the dim.
        {"face view, tilted right", [](Rig& r) { session(r, LONG_NAME, 25, 300); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; r.app.tiltPxX_ = 7; }, true},
        {"face view, tilted left, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 300); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; r.app.tiltPxX_ = -7; r.app.tiltPxY_ = -7; }},
        {"face view, deep focus", [](Rig& r) { session(r, "Writing", 50, 25 * 60); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }},
        {"face view, final minute, dark", [](Rig& r) { dark(r); session(r, "Writing", 25, 25 * 60 - 30); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }},
        {"face view, battery low", [](Rig& r) { session(r, LONG_NAME, 25, 400); r.hardware.battery_.valid = true; r.hardware.battery_.millivolts = 3500; r.hardware.battery_.percent = 8; r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.state_ = S::ActivePomodoro; }, true},
        {"face view on standby, drowsy, dark", [](Rig& r) { dark(r); r.app.view_ = GlassView::Face; r.app.faceOpenedAt_ = g_millis - 2000; r.app.lastInteractionAt_ = g_millis - 9 * 60000UL; r.app.state_ = S::ClockStandby; }},
        {"standby dimmed on Pip, asleep", [](Rig& r) { r.app.dimPip_ = true; r.app.faceOpenedAt_ = g_millis - 60000; r.app.state_ = S::DimStandby; }},
        {"standby dimmed on Pip, asleep, dark", [](Rig& r) { dark(r); r.app.dimPip_ = true; r.app.faceOpenedAt_ = g_millis - 60000; r.app.state_ = S::DimStandby; }},
        // The Marks views: an earned mark with the widest name and the widest
        // date, and the next mark with the longest distance each ladder shows,
        // on a timer and on standby, lit dots and all.
        {"hour marks, earned", [](Rig& r) { marks(r, 1500ull * 3600u, 2400); session(r, "Writing", 25, 400); r.app.view_ = GlassView::HourMarks; r.app.markEntry_ = 6; r.app.state_ = S::ActivePomodoro; }},
        {"hour marks, next", [](Rig& r) { marks(r, 1000ull * 3600u, 1000); session(r, "Writing", 25, 400); r.app.view_ = GlassView::HourMarks; r.app.markEntry_ = 7; r.app.state_ = S::ActivePomodoro; }},
        {"Pomodoro marks, earned", [](Rig& r) { marks(r, 10ull * 3600u, 500); r.app.view_ = GlassView::PomodoroMarks; r.app.markEntry_ = 4; r.app.state_ = S::ClockStandby; }},
        {"Pomodoro marks, next, dark", [](Rig& r) { dark(r); marks(r, 0, 1000); session(r, "Writing", 0, 36000, false); r.app.view_ = GlassView::PomodoroMarks; r.app.markEntry_ = 6; r.app.state_ = S::ActiveOpenEndedTimer; }},
        {"Pomodoro marks, nothing earned", [](Rig& r) { marks(r, 0, 0); r.app.view_ = GlassView::PomodoroMarks; r.app.markEntry_ = 0; r.app.state_ = S::ClockStandby; }},
        {"paused by tap", [](Rig& r) { paused(r, 1); r.app.state_ = S::ManualPaused; }},
        {"paused in the hand", [](Rig& r) { paused(r, 1); r.app.state_ = S::MovingPaused; }},
        {"paused on a side that is off", [](Rig& r) { paused(r, 2); r.config.data().activities[1].enabled = false; r.app.state_ = S::ManualPaused; }},
        {"paused, start offered", [](Rig& r) { paused(r, 2); r.app.state_ = S::ManualPaused; }},
        {"paused, start offered, long name", [](Rig& r) { paused(r, 2); strcpy(r.config.data().activities[1].name, LONG_NAME); r.app.state_ = S::ManualPaused; }, true},
        // A turn (E0): the running face held still in the hand for the grace,
        // then the new side's count with the old timer held aside.
        {"turn, running face held in the hand", [](Rig& r) {
           paused(r, 1);
           r.app.orientation_.stable = false;
           r.app.liftedFromRunning_ = true;
           r.app.movementStartedAt_ = g_millis - 500;
           r.app.state_ = S::MovingPaused; }},
        {"turn, the new side counting in", [](Rig& r) {
           session(r, "Reading", 25, 1);
           r.app.session_.established = false;
           r.app.heldTimer_.valid = true;
           r.app.heldTimer_.established = true;
           r.app.heldTimer_.side = 1;
           r.app.provisionalMs_ = 10000;
           r.app.provisionalStartedAt_ = g_millis - 3000;
           r.app.state_ = S::ProvisionalActivity; }},
        {"moving, side switched off", [](Rig& r) {
           r.app.focusSessionActive_ = true;
           r.app.orientation_.stable = true;
           r.app.menuMessage_ = "This side is disabled";
           r.app.state_ = S::MovingPaused; }},
        {"moving, in the air", [](Rig& r) { r.app.focusSessionActive_ = true; r.app.state_ = S::MovingPaused; }},
        {"timer ended", [](Rig& r) { strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; r.app.state_ = S::TimerEnded; }},
        {"Pomodoro complete", [](Rig& r) { session(r, "Writing", 25, 1500); r.app.overtimeSince_ = g_millis; r.app.state_ = S::PomodoroComplete; }},
        {"Pomodoro complete, keep offered", [](Rig& r) { session(r, "Writing", 25, 1500); r.app.overtimeSince_ = g_millis - 99 * 60000UL; r.app.state_ = S::PomodoroComplete; }},
        // The earned-mark line, singular and plural, on both finish screens.
        {"Pomodoro complete, new mark", [](Rig& r) { session(r, "Writing", 25, 1500); r.app.screenMarks_ = 1; r.app.overtimeSince_ = g_millis; r.app.state_ = S::PomodoroComplete; }},
        {"Pomodoro complete, new marks, keep offered", [](Rig& r) { session(r, "Writing", 25, 1500); r.app.screenMarks_ = 2; r.app.overtimeSince_ = g_millis - 99 * 60000UL; r.app.state_ = S::PomodoroComplete; }},
        {"timer ended, new marks", [](Rig& r) { learnAll(r); strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; r.app.screenMarks_ = 2; r.app.state_ = S::TimerEnded; }},
        {"timer ended, new mark, dark", [](Rig& r) { dark(r); learnAll(r); strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; r.app.screenMarks_ = 1; r.app.state_ = S::TimerEnded; }},
        {"timer ended, session still open, new mark", [](Rig& r) { strcpy(r.app.endedTimerName_, "Writing"); r.app.endedTimerSeconds_ = 36000; r.app.screenMarks_ = 1; g_millis = 4001; r.app.state_ = S::TimerEnded; }},
        {"Pomodoro complete, gentle run", [](Rig& r) { session(r, "Writing", 25, 1500); r.app.completionGentle_ = true; r.app.overtimeSince_ = g_millis; r.app.state_ = S::PomodoroComplete; }},
        {"break length", [](Rig& r) { r.app.state_ = S::BreakDurationSelection; }},
        {"break length, custom", [](Rig& r) { r.app.customBreakMode_ = true; r.app.customBreakMinutes_ = 240; r.app.state_ = S::BreakDurationSelection; }},
        {"break over", [](Rig& r) { r.app.state_ = S::BreakComplete; }},
        {"still on?", [](Rig& r) { session(r, "Writing", 0, 3725, false); r.app.idleGuardSeenWall_ = 1; r.net.clock12 = true; r.app.state_ = S::IdleGuardPrompt; }},
        {"still on?, no clock", [](Rig& r) { session(r, "Writing", 0, 36000, false); r.app.idleGuardTrackedMs_ = 36000000; r.app.state_ = S::IdleGuardPrompt; }},
        {"calibration, waiting", [](Rig& r) { r.app.state_ = S::Calibrating; }},
        {"calibration, not saved", [](Rig& r) { r.app.calibrationResultSide_ = 4; r.app.state_ = S::Calibrating; }},
        {"calibration, saved", [](Rig& r) { r.app.calibrationResultSide_ = 4; r.app.calibrationResultSaved_ = true; r.app.state_ = S::Calibrating; }},
        {"setup, welcome", [](Rig& r) { r.app.onboardingPage_ = 0; r.app.state_ = S::BootSetup; }},
        {"setup, touch starting", [](Rig& r) { r.hardware.touchReady_ = false; r.app.onboardingPage_ = 0; r.app.state_ = S::BootSetup; }},
        {"setup, board not recognised", [](Rig& r) { r.hardware.touchReady_ = false; r.hardware.boardCheck_ = BoardVerdict::Unrecognised; r.app.onboardingPage_ = 0; r.app.state_ = S::BootSetup; }},
        {"setup, join the network", [](Rig& r) { r.app.onboardingPage_ = 1; r.app.state_ = S::BootSetup; }},
        {"setup, phone joined", [](Rig& r) { r.net.joined = true; r.app.onboardingPage_ = 1; r.app.state_ = S::BootSetup; }},
        {"setup, network not up", [](Rig& r) { r.net.apLive = false; r.app.onboardingPage_ = 1; r.app.state_ = S::BootSetup; }},
        {"setup, browser", [](Rig& r) { r.app.onboardingPage_ = 2; r.app.state_ = S::BootSetup; }},
        {"setup, signed in", [](Rig& r) { r.net.signedIn = true; r.app.onboardingPage_ = 2; r.app.state_ = S::BootSetup; }},
        {"setup, trying the Wi-Fi", [](Rig& r) {
           r.net.signedIn = true; r.net.step = SETUP_WIFI_STEP; r.net.trial = WifiTrial::Running;
           strcpy(r.config.data().wifiSsid, "A network with a long name 1234");
           r.app.onboardingPage_ = 2; r.app.state_ = S::BootSetup; }, true},
        {"setup, Wi-Fi joined", [](Rig& r) {
           r.net.signedIn = true; r.net.step = SETUP_WIFI_STEP; r.net.trial = WifiTrial::Passed;
           strcpy(r.config.data().wifiSsid, "Home");
           r.app.onboardingPage_ = 2; r.app.state_ = S::BootSetup; }},
        {"setup, reminder switched on", [](Rig& r) {
           r.net.signedIn = true; r.net.step = SETUP_HABITS_STEP;
           r.app.setupReminderShowing_ = 1;
           r.app.lifeSupportGround_ = lifeSupportColour(LifeSupportKind::Hydration,
                                                           r.config.data().manualLifeSupportColour);
           strncpy(r.app.lifeSupportName_, r.app.lifeSupportLabel(1).c_str(),
                   sizeof(r.app.lifeSupportName_) - 1);
           r.app.lifeSupportShownAt_ = g_millis - 1200;
           r.app.onboardingPage_ = 2; r.app.state_ = S::BootSetup; }},
        {"setup, previewing a countdown", [](Rig& r) {
           r.net.preview.side = 1; r.net.preview.pomodoro = true; r.net.preview.workMinutes = 25;
           r.net.preview.colour = T_MINT; strcpy(r.net.preview.name, "Writing");
           r.net.preview.startedAt = g_millis - 4000; r.app.state_ = S::BootSetup; }},
        {"setup, previewing a count-up, long name", [](Rig& r) {
           r.net.preview.side = 2; r.net.preview.pomodoro = false; r.net.preview.colour = T_MINT;
           strcpy(r.net.preview.name, LONG_NAME); r.net.preview.startedAt = g_millis - 4000;
           r.app.state_ = S::BootSetup; }, true},
        {"hold to sleep", [](Rig& r) { r.app.focusSessionActive_ = true; r.app.menuOpenedAt_ = g_millis - 1500; r.app.state_ = S::SleepHold; }},
        {"hold to sleep, full", [](Rig& r) { r.app.focusSessionActive_ = true; r.app.menuOpenedAt_ = g_millis - 60000; r.app.state_ = S::SleepHold; }},
        {"asleep", [](Rig& r) { r.app.state_ = S::DeepSleep; }},
    };

    // The away prompt, at every value of the window it reports.
    for (uint16_t seconds = 30; seconds <= 1800; seconds += seconds < 60 ? 1 : 60) {
      list.push_back({"away for " + std::to_string(seconds) + " s", [seconds](Rig& r) {
        paused(r, 1);
        r.config.data().resumeWindowSeconds = seconds;
        r.app.decisionRequired_ = true;
        r.app.state_ = S::ManualPaused;
      }});
    }
    // Calibration names each side in turn.
    for (uint8_t side = 1; side <= 6; ++side) {
      // 0 moving, 1 the wrong kind of face, 2 just steady, 3 half through the
      // hold that captures it, 4 on a face another side has taken.
      for (int steady = 0; steady < 5; ++steady) {
        list.push_back({"calibrating side " + std::to_string(side) + "." + std::to_string(steady), [side, steady](Rig& r) {
          r.app.calibrationSide_ = side;
          r.app.calibrationSteady_ = steady > 0;
          r.app.calibrationRightKind_ = steady > 1;
          r.app.calibrationHeld_ = steady == 3 ? 0.5f : 0.0f;
          r.app.calibrationTaken_ = steady == 4;
          r.app.state_ = S::Calibrating;
        }});
      }
    }
    // Every life-support name at its longest, and a manual one at the cap.
    for (uint8_t i = 0; i < LIFE_SUPPORT_KINDS; ++i) {
      list.push_back({"reminder " + std::to_string(i), [i](Rig& r) {
        r.app.lifeSupportShowing_ = i;
        // The ground raiseLifeSupport() sets, which the icon is tinted from.
        r.app.lifeSupportGround_ = lifeSupportColour(
            static_cast<LifeSupportKind>(i),
            r.config.data().manualLifeSupportColour);
        strncpy(r.app.lifeSupportName_, r.app.lifeSupportLabel(i).c_str(),
                sizeof(r.app.lifeSupportName_) - 1);
        r.app.lifeSupportShownAt_ = g_millis;
        r.app.state_ = S::LifeSupportReminder;
      }});
    }
    // The practice's running face at every beat, so every instruction it can
    // give is drawn.
    for (uint8_t stage = 0; stage <= PRACTICE_DONE; ++stage) {
      list.push_back({"practice, beat " + std::to_string(stage), [stage](Rig& r) {
        session(r, "Writing", 25, 400);
        r.app.practice_ = true;
        r.app.practiceStage_ = stage;
        r.app.state_ = S::ActivePomodoro;
      }});
    }
    // The setup glass naming each step the browser can be on, and the one
    // before it has opened any.
    for (uint8_t step = 0; step <= SETUP_STEPS; ++step) {
      list.push_back({"setup, step " + std::to_string(step), [step](Rig& r) {
        r.net.signedIn = true;
        r.net.step = step;
        r.app.onboardingPage_ = 2;
        r.app.state_ = S::BootSetup;
      }});
    }
    // Every menu entry, with a session open and without.
    for (uint8_t item = 0; item < MENU_ENTRY_COUNT; ++item) {
      for (int session = 0; session < 2; ++session) {
        list.push_back({"menu " + std::to_string(item) + (session ? ", session" : ""), [item, session](Rig& r) {
          r.app.focusSessionActive_ = session;
          r.app.menuItem_ = item;
          r.app.state_ = S::DeviceMenu;
        }});
      }
    }
    // The menu's double-tap entries, armed.
    for (uint8_t item : {MENU_END_SESSION, MENU_WIFI_STATUS}) {
      list.push_back({"menu " + std::to_string(item) + ", armed", [item](Rig& r) {
        r.app.focusSessionActive_ = true;
        r.app.menuItem_ = item;
        r.app.menuArmedItem_ = item;
        r.app.state_ = S::DeviceMenu;
      }});
    }
    // Today, with the day counted: the widest value the row can be asked for,
    // with its met line under it, and the day with no targets at all.
    list.push_back({"menu, today, widest", [](Rig& r) {
      for (auto& a : r.config.data().activities) a.dailyTargetMinutes = 1439;
      r.app.standbyStatsValid_ = true;
      r.app.standbySideSeconds_[0] = 86340;
      r.app.standbyTodaySeconds_ = 86340;
      r.app.menuItem_ = MENU_TODAY;
      r.app.state_ = S::DeviceMenu;
    }});
    // Today's side pages: a counted side against its target, a side with its
    // target switched off, and a side whose name is the longest allowed.
    list.push_back({"menu, today, side counted", [](Rig& r) {
      for (auto& a : r.config.data().activities) a.dailyTargetMinutes = 1439;
      r.app.standbyStatsValid_ = true;
      r.app.standbySideSeconds_[1] = 86340;
      r.app.menuItem_ = MENU_TODAY;
      r.app.menuTodayPage_ = 2;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, today, side without target", [](Rig& r) {
      r.config.data().dailyTargetOffMask = 0x0F;
      r.app.standbyStatsValid_ = true;
      r.app.standbySideSeconds_[3] = 86340;
      r.app.menuItem_ = MENU_TODAY;
      r.app.menuTodayPage_ = 4;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, today, side, longest name", [](Rig& r) {
      strncpy(r.config.data().activities[0].name, "WWWWWWWWWWWWWWWWWWWWWWWW",
              sizeof(r.config.data().activities[0].name));
      r.app.standbyStatsValid_ = true;
      r.app.standbySideSeconds_[0] = 4800;
      r.app.menuItem_ = MENU_TODAY;
      r.app.menuTodayPage_ = 1;
      r.app.state_ = S::DeviceMenu;
    }, true});
    list.push_back({"menu, today, no targets", [](Rig& r) {
      r.config.data().dailyTargetOffMask = 0x0F;
      r.app.standbyStatsValid_ = true;
      r.app.standbyTodaySeconds_ = 86340;
      r.app.menuItem_ = MENU_TODAY;
      r.app.state_ = S::DeviceMenu;
    }});
    // Storage, in each state its two rows can be in: a young store, one that
    // has trimmed and names the date it keeps from, one that has stopped
    // saving, and one that cannot be read.
    struct StorageCase { const char* name; bool valid, trimmed, dropping; uint32_t used; const char* keptFrom; };
    for (const StorageCase& c : {StorageCase{"young", true, false, false, 8192, ""},
                                 StorageCase{"trimmed", true, true, false, 917504, "30 May"},
                                 StorageCase{"not saving", true, false, true, 917504, ""},
                                 StorageCase{"unreadable", false, false, false, 0, ""}}) {
      list.push_back({std::string("menu, storage, ") + c.name, [c](Rig& r) {
        r.app.standbyStorageRead_ = true;
        r.app.standbyStorageValid_ = c.valid;
        r.app.standbyStorageTrimmed_ = c.trimmed;
        r.app.standbyStorageDropping_ = c.dropping;
        r.app.standbyStorageUsed_ = c.used;
        r.app.standbyStorageTotal_ = c.valid ? 917504 : 0;
        strncpy(r.app.standbyKeptFrom_, c.keptFrom, sizeof(r.app.standbyKeptFrom_) - 1);
        r.app.menuItem_ = MENU_STORAGE;
        r.app.state_ = S::DeviceMenu;
      }});
    }
    // WiFi status, which carries the two values that must never be cut: the
    // address, at every width a home or office network hands out, and offline,
    // the reason and the MAC.
    for (const char* ip : {"10.0.0.5", "192.168.1.123", "192.168.10.123",
                           "172.16.100.200", "192.168.100.200"}) {
      list.push_back({std::string("menu, address ") + ip, [ip](Rig& r) {
        r.net.ip = ip;
        r.app.menuItem_ = MENU_WIFI_STATUS;
        r.app.state_ = S::DeviceMenu;
      }});
    }
    for (int backoff = 0; backoff < 2; ++backoff) {
      list.push_back({std::string("menu, offline") + (backoff ? ", retrying" : ""), [backoff](Rig& r) {
        r.net.wifi = false;
        r.net.backoff = backoff;
        r.net.mac = "DD:DD:DD:DD:DD:DD";
        r.app.menuItem_ = MENU_WIFI_STATUS;
        r.app.state_ = S::DeviceMenu;
      }});
    }
    list.push_back({"menu, no known network", [](Rig& r) {
      r.net.noKnown = true;
      r.net.wifi = false;
      r.app.menuItem_ = MENU_WIFI_STATUS;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, setup network only", [](Rig& r) {
      r.net.setupOnly = true;
      r.net.wifi = false;
      r.app.menuItem_ = MENU_WIFI_STATUS;
      r.app.state_ = S::DeviceMenu;
    }});
    // Offline with the reason the glass is most likely to be read for: a
    // handshake that never finished, the widest of the reasons.
    list.push_back({"menu, offline, password or signal", [](Rig& r) {
      r.net.wifi = false;
      r.net.cause = DisconnectCause::NoHandshake;
      r.net.mac = "DD:DD:DD:DD:DD:DD";
      r.app.menuItem_ = MENU_WIFI_STATUS;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, about", [](Rig& r) {
      r.app.menuItem_ = MENU_ABOUT;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, about, help code", [](Rig& r) {
      r.app.menuItem_ = MENU_ABOUT;
      r.app.menuCode_ = AppController::MenuCode::Help;
      r.app.state_ = S::DeviceMenu;
    }});
    // Device PIN, with the press that offers the code and with its code up,
    // at the widest address and in both appearances; and offline, refused.
    list.push_back({"menu, device pin", [](Rig& r) {
      r.app.menuItem_ = MENU_DEVICE_PIN;
      r.app.state_ = S::DeviceMenu;
    }});
    for (int night = 0; night < 2; ++night) {
      list.push_back({std::string("menu, device pin, app code") + (night ? ", dark" : ""), [night](Rig& r) {
        if (night) dark(r);
        r.net.ip = "192.168.100.200";
        r.app.menuItem_ = MENU_DEVICE_PIN;
        r.app.state_ = S::DeviceMenu;
        r.app.activateMenuItem(g_millis);
        assert(r.app.menuCode_ == AppController::MenuCode::WebApp);
      }});
    }
    // The hand-over: the first standby after setup, wearing the web app's
    // code until the dashboard is opened, at the widest address and in both
    // appearances. Drawn through updateHandOver(), as the loop reaches it.
    for (int night = 0; night < 2; ++night) {
      list.push_back({std::string("hand-over") + (night ? ", dark" : ""), [night](Rig& r) {
        if (night) dark(r);
        for (uint8_t side = 1; side <= 5; ++side) r.config.markSideCalibrated(side);
        assert(r.config.markSetupComplete());
        r.net.ip = "192.168.100.200";
        r.app.state_ = S::ClockStandby;
        r.app.updateHandOver();
        assert(r.app.handOverShowing());
      }});
    }
    list.push_back({"menu, device pin, offline", [](Rig& r) {
      r.net.wifi = false;
      r.app.menuItem_ = MENU_DEVICE_PIN;
      r.app.state_ = S::DeviceMenu;
      r.app.activateMenuItem(g_millis);
      assert(r.app.menuCode_ == AppController::MenuCode::None);
    }});
    list.push_back({"menu, about, help code, dark", [](Rig& r) {
      dark(r);
      r.app.menuItem_ = MENU_ABOUT;
      r.app.menuCode_ = AppController::MenuCode::Help;
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, about, restarting", [](Rig& r) {
      r.app.menuItem_ = MENU_ABOUT;
      r.app.menuMessage_ = "Restarting";
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, a message standing", [](Rig& r) {
      r.app.menuItem_ = MENU_APPEARANCE;
      r.app.menuMessage_ = "Not saved, try again";
      r.app.state_ = S::DeviceMenu;
    }});
    list.push_back({"menu, battery estimate", [](Rig& r) {
      r.hardware.battery_.valid = true;
      r.hardware.battery_.millivolts = 3900;
      r.hardware.battery_.percent = 100;
      r.hardware.battery_.minutesRemaining = 89;
      r.app.menuItem_ = MENU_BATTERY;
      r.app.state_ = S::DeviceMenu;
    }});
    return list;
  }

  static std::vector<std::string> inspect(Rig& r, const Scenario& scenario) {
    std::vector<std::string> out;
    const Arduino_GFX& g = r.hardware.gfx;
    const int W = Arduino_GFX::W;
    auto quoted = [&](int run) { return "\"" + g.runs[run].text + "\""; };

    size_t at = 0;
    while ((at = Serial.log.find("[ui] ", at)) != std::string::npos) {
      const size_t end = Serial.log.find('\n', at);
      out.push_back("firmware warned: " + Serial.log.substr(at + 5, end - at - 5));
      at = end;
    }
    if (g.outside_) out.push_back("ink beyond the 240 px panel");

    std::vector<bool> beyondGlass(g.runs.size()), cut(g.runs.size());
    for (int y = 0; y < W; ++y) {
      for (int x = 0; x < W; ++x) {
        const int run = g.owner[y * W + x];
        if (run < 0) continue;
        const float dx = x + 0.5f - 120.0f, dy = y + 0.5f - 120.0f;
        if (dx * dx + dy * dy > 120.0f * 120.0f && !beyondGlass[run]) {
          beyondGlass[run] = true;
          out.push_back(quoted(run) + " runs past the edge of the glass");
        }
      }
    }
    // Two runs touch when ink of one is any of the eight neighbours of ink of
    // the other: nothing clear between them, which on the glass reads as one
    // smudged line rather than two.
    std::vector<std::vector<bool>> touching(g.runs.size(),
                                            std::vector<bool>(g.runs.size()));
    for (int y = 0; y < W; ++y) {
      for (int x = 0; x < W; ++x) {
        const int a = g.owner[y * W + x];
        if (a < 0) continue;
        for (int j = y; j <= min(y + 1, W - 1); ++j) {
          for (int i = max(x - 1, 0); i <= min(x + 1, W - 1); ++i) {
            const int b = g.owner[j * W + i];
            if (b < 0 || b == a || touching[min(a, b)][max(a, b)]) continue;
            touching[min(a, b)][max(a, b)] = true;
            out.push_back(quoted(min(a, b)) + " touches " + quoted(max(a, b)));
          }
        }
      }
    }
    for (size_t run = 0; run < g.runs.size(); ++run) {
      const InkRun& ink = g.runs[run];
      for (const PillRect& p : g.pills) {
        const bool label = ink.x0 >= p.x && ink.x1 < p.x + p.w &&
                           ink.y0 >= p.y && ink.y1 < p.y + p.h;
        if (label) continue;
        bool near = false;
        for (int y = max(ink.y0, p.y - 1); y <= min(ink.y1, p.y + p.h); ++y)
          for (int x = max(ink.x0, p.x - 1); x <= min(ink.x1, p.x + p.w); ++x)
            near |= g.owner[y * W + x] == static_cast<int>(run);
        if (near) {
          out.push_back(quoted(static_cast<int>(run)) + " touches the pill at y " +
                        std::to_string(p.y));
        }
      }
      const std::string& t = ink.text;
      if (!scenario.namesMayBeFitted && t.size() > 2 &&
          t.compare(t.size() - 2, 2, "..") == 0) {
        out.push_back(quoted(static_cast<int>(run)) + " is cut short");
      }
    }
    return out;
  }

  static void writeImage(const Rig& r, const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    fprintf(f, "P6\n240 240\n255\n");
    for (const uint16_t v : r.hardware.gfx.frame) {
      const unsigned char rgb[3] = {
          static_cast<unsigned char>(((v >> 11) & 31) * 255 / 31),
          static_cast<unsigned char>(((v >> 5) & 63) * 255 / 63),
          static_cast<unsigned char>((v & 31) * 255 / 31)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }

  static int run(const char* imageDir) {
    int failures = 0, frames = 0;
    for (int larger = 0; larger < 2; ++larger) {
      for (const Scenario& scenario : scenarios()) {
        g_millis = 1000000;
        // Light unless the scenario asks otherwise: the palette is a global,
        // and a dark scenario must not leave it set for the next.
        setThemeDark(false);
        Serial.log.clear();
        Rig* r = new Rig();
        r->config.factoryDefaults();
        r->config.data().ext.largerText = larger;
        r->app.begin(r->config, r->history, r->hardware, r->net);
        r->app.standbyStatsValid_ = true;
        strcpy(r->app.standbyFocusText_, "2h 15m focused today");
        strcpy(r->app.standbyStreakText_, "4 day streak");
        strcpy(r->app.standbyFocusShortText_, "2h 15m today");
        scenario.setup(*r);
        // Pip's mood follows the state the scenario left, as it does when the
        // face opens on the cube.
        r->app.settleFaceMood();
        Serial.log.clear();
        r->hardware.gfx.reset();
        r->app.resetHits();
        r->app.render(g_millis);
        ++frames;
        const std::string size = larger ? "larger text" : "standard text";
        for (const std::string& problem : inspect(*r, scenario)) {
          printf("  FAIL: %s, %s: %s\n", scenario.name.c_str(), size.c_str(),
                 problem.c_str());
          ++failures;
        }
        if (imageDir) {
          std::string file = scenario.name;
          for (char& c : file) if (!isalnum(static_cast<unsigned char>(c))) c = '-';
          writeImage(*r, std::string(imageDir) + "/" + file +
                             (larger ? "-larger" : "-standard") + ".ppm");
        }
        delete r;
      }
    }
    printf("drew %d frames, every screen in both text sizes\n", frames);
    if (failures) {
      printf("\n%d problem(s) on the glass\n", failures);
      return 1;
    }
    printf("nothing clipped, cut or touching\n");
    return 0;
  }
};

int main(int argc, char** argv) {
  return GlassRenderTest::run(argc > 1 ? argv[1] : nullptr);
}
