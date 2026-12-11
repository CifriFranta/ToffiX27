#include "ToffiTick.h"       // verejne API tohoto modulu
#include "Core1Stats.h"      // core1Stats - statistika tiku
#include "TickProfile.h"     // rozpad tiku a preruseni zvuku (diagnostika)
#include "Ipc.h"             // ringBuff0to1PopLine - prikazy z core 0, ringBuff1to0Push* - vypis knihovny
#include "hardware/timer.h"  // timer1_hw, timer_hardware_alarm_*, timer_time_us_64
#include "hardware/irq.h"    // irq_set_priority
#include <string.h>          // strcmp, strncmp
#include <stdlib.h>          // atoi
#include "ToffiRobot.h"      // Robot - vrstva pro uzivatele (tick)
#include "hw/Buttons.h"      // hw::buttons - moduly hardwaru z firmware robota
#include "hw/Battery.h"      // hw::battery
#include "hw/Motors.h"       // hw::motors
#include "hw/AnalogMux.h"    // hw::analogMux
#include "hw/LineSensors.h"  // hw::lineSensors
#include "hw/Encoders.h"     // hw::encoders
#include "hw/SensorScan.h"   // hw::sensorScan - cteni cidel na pozadi (od 0.5.5)

/// casovac tiku - TIMER1 nepouziva jadro ani knihovny (TIMER0 ma vychozi fronta alarmu SDK)
static timer_hw_t *const TICK_TIMER = timer1_hw;
/// alarm casovace pro tik
static const uint TICK_ALARM = 0;
/// priorita preruseni tiku: nad vsim na core 1 krome kratkych preruseni zvuku (RobotAudio, nejvyssi priorita 0),
/// ktera musi bezet presne, jinak by tony kazdy tik zkreslil (vychozi priorita SDK je 0x80)
static const uint8_t TICK_IRQ_PRIORITY = 0x40;

/// termin dalsiho tiku v case TIMER1 [us] - TIMER1 ma vlastni citac, nesmichat s time_us_32() (TIMER0)
static uint64_t deadlineUs = 0;

/**
 * @brief Vykona jeden radek prikazu z core 0 (jako core1HandleCommand firmware robota): "r" vynulovat statistiku,
 *        "start" (s odpoctem), "start now" (hned), "stop", "program <cislo>", "test <...>" ze stranky. Do vypisu knihovny (buffer 1->0) pise jen tik.
 * @param line Radek prikazu bez konce radku.
 */
static void tickHandleCommand(const char *line) {
  if (strcmp(line, "r") == 0) {
    core1StatsReset();
    tickProfileReset();
    ringBuff1to0PushStr("statistika tiku vynulovana\n");
  } else if (strcmp(line, "start") == 0) Robot.startWithCountdown();
  else if (strcmp(line, "start now") == 0) Robot.start();
  else if (strcmp(line, "stop") == 0) Robot.stopWithSignal();
  else if (strncmp(line, "program ", 8) == 0) Robot.setProgram(atoi(line + 8));
  else if (strncmp(line, "test ", 5) == 0) Robot.testCommand(line + 5);
  else ringBuff1to0Pushf("neznamy prikaz '%s'\n", line);
}

/**
 * @brief Prace jednoho tiku: prikazy z core 0, obsluha modulu ve stejnem poradi jako core1ServicePoll() firmware
 *        robota a pak vrstva Robot. LED se na konci tiku automaticky neposilaji (rozhodnuti uzivatele 2026-11-25).
 */
static void __not_in_flash_func(tickWork)() {
  static bool announced = false;
  if (!announced) {
    announced = true;
    ringBuff1to0Pushf("tik obsluhy bezi (%lu us)\n", (unsigned long)TICK_PERIOD_US);
  }
  // Rozpad tiku (diagnostika): doba kazde casti od konce predchozi.
  uint32_t mark = time_us_32();
  auto part = [&mark](uint8_t which) {
    uint32_t now = time_us_32();
    tickProfileAdd(which, now - mark);
    mark = now;
  };

  char command[64];
  while (ringBuff0to1PopLine(command, sizeof(command))) tickHandleCommand(command);
  part(TP_COMMANDS);

  uint32_t nowMs = millis();

  // cidla: hodnoty ze cteni na pozadi, ktere spustil konec minuleho tiku (od 0.5.5; behem programu dobehlo, neceka se);
  // kdyz zadne nebezelo (prvni tik, rezim OFF) nebo se nepodarilo, precte je procesor jako do 0.5.4
  // proudy motoru jdou ve stejnem cteni na pozadi; zalozne je precte procesor
  static bool scanStarted = false;
  uint16_t raw[hw::LineSensors::COUNT];
  uint32_t currents[2];
  const bool scanned = scanStarted && hw::sensorScan.finish(raw, currents);
  if (scanned) {
    hw::lineSensors.store(raw);
  } else {
    hw::lineSensors.poll();
  }
  part(TP_SENSORS);

  // baterie synchronne (jen kdyz je cas), cteni na pozadi ted nebezi
  hw::battery.poll(nowMs);
  part(TP_BATTERY);
  if (scanned) {
    hw::analogMux.store(currents[0], currents[1]);
  } else {
    hw::analogMux.poll(nowMs);
  }
  part(TP_MUX);

  hw::buttons.poll(nowMs);
  part(TP_BUTTONS);
  hw::motors.poll(nowMs);      // probuzeni (odchylka 3) a odlozene uspani driveru
  part(TP_MOTORS_HW);
  hw::encoders.poll(nowMs);
  part(TP_ENCODERS);

  Robot.tick();                // vrstva Robot: pozadavky programu, tlacitko, signaly, motory, LED (rozpad uvnitr)

  // cidla: start cteni na pozadi pro dalsi tik - bezi mezi tiky (behem programu), ADC a adresni piny do te doby nikdo nepouziva
  scanStarted = hw::lineSensors.mode != hw::LineSensors::Mode::OFF && hw::sensorScan.start();
}

/**
 * @brief Obsluha preruseni tiku: statistika jako loop1() firmware robota, prace tiku a naplanovani dalsiho terminu.
 * @param alarmNum Cislo alarmu (nepouziva se).
 */
static void __not_in_flash_func(tickIrq)(uint alarmNum) {
  (void)alarmNum;
  uint64_t start = timer_time_us_64(TICK_TIMER);
  uint32_t late = (uint32_t)(start - deadlineUs);
  if (late >= TICK_PERIOD_US) {
    core1Stats.missedTicks = core1Stats.missedTicks + late / TICK_PERIOD_US;
    deadlineUs = start + TICK_PERIOD_US;  // zmeskane tiky se nedohaneji
  } else {
    deadlineUs += TICK_PERIOD_US;
  }
  if (late > core1Stats.lateMaxUs) core1Stats.lateMaxUs = late;
  core1Stats.ticks = core1Stats.ticks + 1;

  audioIsrTickUs = 0;  // preruseni zvuku behem tohoto tiku (diagnostika)
  tickWork();

  uint32_t work = (uint32_t)(timer_time_us_64(TICK_TIMER) - start);
  if (work > core1Stats.workMaxUs) core1Stats.workMaxUs = work;
  if (audioIsrTickUs > audioIsrTickMaxUs) audioIsrTickMaxUs = audioIsrTickUs;

  // Termin uz minul (prace delsi nez perioda): zmeskany tik a dalsi termin.
  while (timer_hardware_alarm_set_target(TICK_TIMER, TICK_ALARM, from_us_since_boot(deadlineUs))) {
    core1Stats.missedTicks = core1Stats.missedTicks + 1;
    deadlineUs += TICK_PERIOD_US;
  }
}

// Alarm 0 TIMER1, preruseni na volajicim jadru (core 1) s prioritou TICK_IRQ_PRIORITY, prvni tik za jednu periodu.
void tickStart() {
  timer_hardware_alarm_claim(TICK_TIMER, TICK_ALARM);
  timer_hardware_alarm_set_callback(TICK_TIMER, TICK_ALARM, tickIrq);
  irq_set_priority(timer_hardware_alarm_get_irq_num(TICK_TIMER, TICK_ALARM), TICK_IRQ_PRIORITY);
  deadlineUs = timer_time_us_64(TICK_TIMER) + TICK_PERIOD_US;
  timer_hardware_alarm_set_target(TICK_TIMER, TICK_ALARM, from_us_since_boot(deadlineUs));
}
