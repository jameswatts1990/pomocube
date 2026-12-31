#pragma once

#include <Preferences.h>
#include "AppTypes.h"

class ConfigStore {
 public:
  bool begin();
  DeviceConfig& data() { return config_; }
  const DeviceConfig& data() const { return config_; }
  bool save();
  void factoryDefaults();
  void regenerateSecurity();
  // The PIN alone. See Connectivity::handleRegeneratePin().
  void regeneratePin();
  bool isSetupComplete() const { return setupComplete_; }
  bool markSetupComplete();
  // Whether anything has ever read the focus link. Kept beside setupDone
  // rather than in DeviceConfig: it is a fact about this cube's history, not a
  // setting, and it is written once - the first good read - never per poll.
  bool focusLinkUsed() const { return focusLinkUsed_; }
  void markFocusLinkUsed();
  // Whether the dashboard has been opened over home Wi-Fi. Until it has, the
  // first standby shows its code (AppController::renderHandOver()). Kept
  // beside focusUsed for the same reason, and written once.
  bool dashboardOpened() const { return dashboardOpened_; }
  void markDashboardOpened();
  // The lessons the glass has taught (CoreLogic.h, Lesson). Kept beside
  // setupDone for focusUsed's reason: a fact about this cube's history rather
  // than a setting, written at most twice a lesson in its lifetime.
  bool lessonLearned(Lesson lesson) const { return ::lessonLearned(taught_, lesson); }
  uint16_t lessons() const { return taught_; }
  void noteLesson(Lesson lesson);
  // The view each screen opens on (CoreLogic.h, viewMemory*). Kept beside the
  // lessons for the same reason, and written only when it changes - at a
  // swipe or a double tap, never per frame.
  uint8_t viewMemory() const { return viewMemory_; }
  void rememberViews(uint8_t memory);
  // What the cube has learned about its cell: the drain per screen profile
  // and the last discharge run. See BatteryLearning. The caller changes it in
  // place and saves; AppController writes it at most once every half hour
  // while a run is open, and at a run's two ends.
  BatteryLearning& batteryLearning() { return batteryLearning_; }
  const BatteryLearning& batteryLearning() const { return batteryLearning_; }
  bool saveBatteryLearning();
  uint8_t calibrationMask() const { return calibrationMask_; }
  bool sideCalibrated(uint8_t side) const;
  bool markSideCalibrated(uint8_t side);
  SideCapture captureSideCalibration(uint8_t side, int8_t axis);
  // Another captured side already answers to this face, so capturing it for
  // `side` would be refused (SideCapture::AxisInUse).
  bool axisTakenByOther(uint8_t side, int8_t axis) const;
  // The axis measured with the cube on its base, which names the two glass
  // normal directions for restingFaceText() without assuming a sign.
  int8_t baseAxis() const { return config_.sideAxis[POMO_BREAK_SIDE - 1]; }
  void clearCalibration();
  bool useDefaultCalibration();
  static void validate(DeviceConfig& config);
  // The factory reset's half of the wipe: every namespace in the NVS
  // partition, not only this store's - the sessions, the checkpoint, the boot
  // history and the Wi-Fi driver's own records with it. The caller restarts
  // straight after; nothing here is fit to keep running on.
  bool eraseEverything();

 private:
  Preferences preferences_;
  DeviceConfig config_{};
  bool setupComplete_ = false;
  bool focusLinkUsed_ = false;
  uint16_t taught_ = 0;
  bool dashboardOpened_ = false;
  uint8_t viewMemory_ = viewMemoryDefault();
  BatteryLearning batteryLearning_{};
  void loadBatteryLearning();
  uint8_t calibrationMask_ = 0;
  // Everything a new cube starts from, for a cube whose stored record is not
  // schema 22: see begin().
  void startAsNewCube();
  // Points Theme.h's palette at the stored appearance. See the note beside the
  // definition for why it lives here rather than at each caller.
  void applyAppearance();
  bool appearanceApplied_ = false;
  void generateDigits(char* output, size_t digits);
  void generatePassword(char* output, size_t chars);
};
