#pragma once

// The host core-logic tests, one function per topic header of CoreLogic.h,
// each in tests/core_logic/<topic>_test.cpp. main() in core_logic_test.cpp
// runs them all; a failed assert stops the run.

void testSides();
void testColour();
void testTimer();
void testReminders();
void testSettings();
void testTime();
void testNetwork();
void testLayout();
void testBattery();
void testPip();
void testPower();
void testDiagnostics();
void testHistory();
void testMarks();
void testQr();
void testTargets();
void testBackup();
void testUpdate();
void testCompat();
