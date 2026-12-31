#include "AppController.h"
#include "BoardHardware.h"
#include "Buzzer.h"
#include "ConfigStore.h"
#include "Connectivity.h"
#include "DiagnosticLog.h"
#include "HistoryStore.h"
#include "FirmwareInfo.h"
#include "UpdateGuard.h"
#include <esp_task_wdt.h>

ConfigStore configStore;
HistoryStore historyStore;
BoardHardware boardHardware;
Connectivity connectivity;
AppController app;
// The settings were read from NVS rather than defaulted in RAM: one of the
// three things a new image has to show before it keeps itself (UpdateGuard).
bool settingsRead = false;
Buzzer buzzer;

// TEMPORARY bench test for the external buzzer on PIN_BUZZER: three 200 ms
// tones once at startup. Remove the play() call in setup() when done.
const BuzzerNote BUZZER_STARTUP_TEST[] = {{1000, 200}, {2000, 200}, {4000, 200}};
constexpr uint16_t BUZZER_STARTUP_TEST_GAP_MS = 100;

void setup() {
  // The UART and the kept log together (DiagnosticLog.h): every line from
  // here on can be read back from the Device page after a crash.
  Log.begin(115200);
  delay(100);
  Log.printf("\n[boot] Pomocube v%s (config schema %lu)\n",
                POMO_FIRMWARE_VERSION,
                static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION));
  Log.recordBoot();
  Log.step(LoopStep::Setup);

  // Before the settings are read: an image that moves the settings schema
  // keeps itself here, before ConfigStore can write a record the image it
  // left would read as a new cube (ROADMAP_V2.md Q3).
  Updates.beginAtBoot(millis());

  settingsRead = configStore.begin();
  if (!settingsRead) {
    Log.println("[boot] Preferences unavailable; using RAM defaults");
    configStore.factoryDefaults();
  }

  if (!boardHardware.begin()) {
    Log.println("[boot] display initialisation failed");
    Log.println("[board] Pomocube runs only on the Waveshare "
                "ESP32-S3-Touch-LCD-1.28 (with touch)");
    while (true) delay(1000);
  }

  if (!historyStore.begin()) {
    Log.println("[boot] history storage unavailable");
  } else {
    // A session left open by a flat battery, a crash or Restart is closed now,
    // before anything can start another one.
    historyStore.recoverCheckpoint();
    Log.keepCrashLog();
  }

  connectivity.begin(configStore, historyStore, boardHardware);
  app.begin(configStore, historyStore, boardHardware, connectivity);

  buzzer.begin(PIN_BUZZER);
  Log.printf("[buzzer] startup test on GPIO%u\n", PIN_BUZZER);
  buzzer.play(BUZZER_STARTUP_TEST,
              sizeof(BUZZER_STARTUP_TEST) / sizeof(BUZZER_STARTUP_TEST[0]),
              BUZZER_STARTUP_TEST_GAP_MS);

  // Last, so nothing slow in setup() counts against it. The core starts the
  // task watchdog at 5 s watching core 0's idle task only; the loop joins it
  // at LOOP_WATCHDOG_MS (CoreLogic.h), and core 0's idle task keeps its watch
  // at the same length rather than being dropped.
  const esp_task_wdt_config_t watchdog = {
      .timeout_ms = LOOP_WATCHDOG_MS,
      .idle_core_mask = 1U << 0,
      .trigger_panic = true,
  };
  if (esp_task_wdt_reconfigure(&watchdog) == ESP_OK) {
    enableLoopWDT();
    Log.printf("[boot] loop watchdog %lu s\n",
               static_cast<unsigned long>(LOOP_WATCHDOG_MS / 1000UL));
  } else {
    Log.println("[boot] loop watchdog unavailable");
  }
}

void loop() {
  const uint32_t now = millis();
  // Each part names itself as it starts (DiagnosticLog::step()), so a pass
  // that never finishes leaves behind the part it stopped in.
  Log.beginPass();
  // Touch is sampled on both sides of the web server's turn, which can take a
  // page's worth of time, so a flick made during one is seen while it travels.
  Log.step(LoopStep::Touch);
  boardHardware.sampleTouch(now);
  Log.step(LoopStep::Network);
  connectivity.loop(now);
  Log.step(LoopStep::Touch);
  boardHardware.sampleTouch(millis());
  Log.step(LoopStep::App);
  app.loop(millis());
  // After the app, so a pass that drew a new frame has already sent it turned
  // and this only sends one where the swing has moved on since.
  Log.step(LoopStep::Swing);
  boardHardware.updateSwing(millis());
  Log.step(LoopStep::Network);
  Updates.loop(millis(), settingsRead, connectivity.reachable(),
               connectivity.radioOff());
  buzzer.update(millis());
  Log.step(LoopStep::Power);
  boardHardware.updateBrightness(now);
  boardHardware.updateBattery(now);
  boardHardware.repeatBoardWarning(now);
  Log.tick(now);
  Log.endPass(millis());
  // Idle time is time both cores spend waiting for an interrupt, which is
  // most of what modem sleep leaves the cube drawing. See loopDelayMs(). On
  // external power the battery is not paying for it (powerProfileFor()).
  delay(loopDelayMs(boardHardware.busy() || app.fastLoop() || buzzer.busy()));
}
