// ====== CORE 0 - WiFi a stranka ======
// Skutecne setup() a loop() jsou soucasti knihovny; uzivatelsky program ve sketchi (setup1 a loop1, makry prejmenovane
// na setupProgram a loopProgram) bezi na core 1 ze skutecnych setup1/loop1 knihovny v ToffiProgram.cpp a obsluha
// hardwaru v tiku na core 1 (ToffiTick). Core 0 na hardware nesaha - jen WiFi, stranka a vypis po USB.

#include <Arduino.h>      // setup, loop, Serial
#include "ToffiRobot.h"   // Robot
#include "ToffiWeb.h"     // webInit, webPoll - WiFi a stranka
#include "Core1Stats.h"   // core1Stats - statistika tiku obsluhy na core 1
#include "Ipc.h"          // ipcInit, ipcReleaseCore1 - buffery mezi jadry a uvolneni core 1

/// jak casto vypsat statistiku tiku core 1 po USB
static const uint32_t STATS_PRINT_MS = 5000;
/// kdy se statistika naposledy vypsala
static uint32_t lastStatsPrintMs = 0;

/**
 * @brief Core 0: vynuluje buffery mezi jadry, nastavi desku, spusti PIO, pripoji souborovy system a uvolni core 1
 *        (jako firmware robota).
 */
void setup() {
  Serial.begin(115200);
  ipcInit();
  Robot.hardwareInit();
  webInit();          // souborovy system jeste pred tikem - cteni flash pri pripojovani tik nezdrzi
  ipcReleaseCore1();  // core 1 (tik obsluhy a uzivatelsky program) ceka v setup1() na tohle
}

/**
 * @brief Core 0: WiFi a stranka (i vypis knihovny z core 1), kazdych 5 s statistika tiku core 1 po USB.
 */
void loop() {
  static uint32_t lastLoopUs = time_us_32();
  uint32_t nowUs = time_us_32();
  webTrackCore0Loop(nowUs - lastLoopUs);  // nejdelsi pruchod core 0 pro stranku Diagnostika (jako firmware robota)
  lastLoopUs = nowUs;

  webPoll();

  uint32_t nowMs = millis();
  if (nowMs - lastStatsPrintMs >= STATS_PRINT_MS) {
    lastStatsPrintMs = nowMs;
    Serial.printf("core1 tik: %lu tiku, zpozdeni max %lu us, zmeskano %lu, prace max %lu us\n",
                  (unsigned long)core1Stats.ticks, (unsigned long)core1Stats.lateMaxUs,
                  (unsigned long)core1Stats.missedTicks, (unsigned long)core1Stats.workMaxUs);
  }
}
