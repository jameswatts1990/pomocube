#include "AppController.h"
#include "BoardHardware.h"
#include "ConfigStore.h"
#include "Connectivity.h"
#include "HistoryStore.h"
#include "FirmwareInfo.h"

ConfigStore configStore;
HistoryStore historyStore;
BoardHardware boardHardware;
Connectivity connectivity;
AppController app;

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.printf("\n[boot] Pomo Cube v%s (config schema %lu)\n",
                POMO_FIRMWARE_VERSION,
                static_cast<unsigned long>(POMO_CONFIG_SCHEMA_VERSION));

  if (!configStore.begin()) {
    Serial.println("[boot] Preferences unavailable; using RAM defaults");
    configStore.factoryDefaults();
  }

  if (!boardHardware.begin(configStore.data())) {
    Serial.println("[boot] display initialisation failed");
    while (true) delay(1000);
  }

  if (!historyStore.begin()) {
    Serial.println("[boot] history storage unavailable");
  } else {
    // A session left open by a flat battery, a crash or Restart is closed now,
    // before anything can start another one.
    historyStore.recoverCheckpoint();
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
  boardHardware.updateBrightness(now);
  boardHardware.updateBattery(now);
  // Idle time is time both cores spend waiting for an interrupt, which is
  // most of what modem sleep leaves the cube drawing. See loopDelayMs().
  delay(loopDelayMs(boardHardware.busy()));
}
