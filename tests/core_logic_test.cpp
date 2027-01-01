// The host core-logic tests. Each topic header of CoreLogic.h has its own file
// of tests in tests/core_logic/, built together with this one:
//
//   g++ -std=c++17 -Wall -Wextra -Werror
//       tests/core_logic_test.cpp tests/core_logic/*.cpp -o core_logic_test

#include "core_logic_test.h"

int main() {
  testSides();
  testColour();
  testTimer();
  testReminders();
  testSettings();
  testTime();
  testNetwork();
  testLayout();
  testBattery();
  testPip();
  testPower();
  testDiagnostics();
  testHistory();
  testMarks();
  testTargets();
  testQr();
  testBackup();
  testUpdate();
  testCompat();
  return 0;
}
