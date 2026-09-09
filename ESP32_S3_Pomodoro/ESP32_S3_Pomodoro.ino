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
  }

  connectivity.begin(configStore, historyStore, boardHardware);
  app.begin(configStore, historyStore, boardHardware, connectivity);
}

void loop() {
  const uint32_t now = millis();
  connectivity.loop(now);
  app.loop(now);
  boardHardware.updateBrightness(now);
  boardHardware.updateBattery(now);
  delay(2);
}
