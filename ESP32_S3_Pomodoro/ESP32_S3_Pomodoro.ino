#include "AppController.h"
#include "BoardHardware.h"
#include "ConfigStore.h"
#include "Connectivity.h"
#include "DiagnosticLog.h"
#include "HistoryStore.h"
#include "FirmwareInfo.h"

ConfigStore configStore;
HistoryStore historyStore;
BoardHardware boardHardware;
Connectivity connectivity;
AppController app;

void setup() {
  // The UART and the kept log together (DiagnosticLog.h): every line from
  // here on can be read back from the Device page after a crash.
  Log.begin(115200);
  delay(100);
  Log.printf("\n[boot] Pomocube v%s (config schema %lu)\n",
                POMO_FIRMWARE_VERSION,
                static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION));
  Log.recordBoot();

  if (!configStore.begin()) {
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
}

void loop() {
  const uint32_t now = millis();
  // Touch is sampled on both sides of the web server's turn, which can take a
  // page's worth of time, so a flick made during one is seen while it travels.
  boardHardware.sampleTouch(now);
  connectivity.loop(now);
  boardHardware.sampleTouch(millis());
  app.loop(millis());
  // After the app, so a pass that drew a new frame has already sent it turned
  // and this only sends one where the swing has moved on since.
  boardHardware.updateSwing(millis());
  boardHardware.updateBrightness(now);
  boardHardware.updateBattery(now);
  boardHardware.repeatBoardWarning(now);
  Log.tick(now);
  // Idle time is time both cores spend waiting for an interrupt, which is
  // most of what modem sleep leaves the cube drawing. See loopDelayMs(). On
  // external power the battery is not paying for it (powerProfileFor()).
  delay(loopDelayMs(boardHardware.busy() || app.fastLoop()));
}
