// ====== CORE 1 - start a pruchod programu ======
// Uzivatelsky program pise setup1() a loop1(); ToffiX27.h je makry prejmenuje na setupProgram a loopProgram
// a tady je skutecne setup1() a loop1() knihovny na core 1, ktere je volaji.
// setup1() knihovny pred uzivatelskym programem spusti tik obsluhy na core 1.
// loop1() knihovny na zacatku kazdeho pruchodu zapamatuje stav programu (running, started, stopped) a pak zavola uzivatelsky
// program; po pruchodu se stopped jednou zastavi motory (ve stoji je pak knihovna nemeni - muze je ovladat stranka).

#include "ToffiRobot.h"  // Robot
#include "ToffiTick.h"   // tickStart - tik obsluhy v preruseni
#include "Ipc.h"         // ipcWaitForRelease - cekani na core 0
#include "hw/Adc.h"          // hw::adcInit - ADC primo pro tik
#include "hw/Battery.h"      // hw::battery
#include "hw/Motors.h"       // hw::motors
#include "hw/LineSensors.h"  // hw::lineSensors
#include "hw/SensorScan.h"   // hw::sensorScan - cteni cidel na pozadi
#include "ToffiPark.h"       // parkInit - odstaveni core 1 pri nahravani souboru

/**
 * @brief Start uzivatelskeho programu (ve sketchi napsany jako setup1).
 */
void setupProgram();

/**
 * @brief Uzivatelsky program (ve sketchi napsany jako loop1).
 */
void loopProgram();

/**
 * @brief Core 1: pocka, az core 0 nastavi desku a uvolni core 1, spusti tik obsluhy (preruseni na tomto jadru),
 *        pak start uzivatelskeho programu.
 */
void setup1() {
  ipcWaitForRelease();
  parkInit();              // odstaveni core 1 pri nahravani souboru ze stranky (ToffiPark)
  // Jako setup1() firmware robota: baterie, motory a cidla se svetlem; ADC primo (odchylka 2).
  hw::adcInit();
  hw::sensorScan.begin();  // cteni cidel na pozadi (PIO, DMA; hodiny ADC = systemove / 4); kdyz selze, cte procesor
  hw::battery.init();
  hw::motors.init();
  hw::lineSensors.setMode(hw::LineSensors::Mode::LIT);
  Robot.core1Init();   // fronta casovacu tonu a zvuku na core 1
  tickStart();
  setupProgram();
}

/**
 * @brief Core 1: jeden pruchod uzivatelskeho programu se stalym stavem Robot.running, started a stopped;
 *        po pruchodu se stopped zastavi motory.
 */
void loop1() {
  Robot.beginPass();
  loopProgram();
  if (Robot.stopped) Robot.motors.stop();  // jednou po zastaveni programu, pred dalsim pruchodem
}
