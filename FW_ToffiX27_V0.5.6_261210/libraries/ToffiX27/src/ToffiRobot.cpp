#include "ToffiRobot.h"  // trida ToffiRobot + globalni instance
#include "ToffiIO.h"     // piny desky
#include "hw/Encoders.h" // hw::encoders - enkodery (modul robota)
#include "hw/LedStrip.h" // hw::ledStrip - LED WS2812 (modul robota)
#include "Core1Stats.h" // core1Stats.ticks - Robot.begin() ceka na prvni tik
#include "Ipc.h"        // ringBuff1to0Pushf - vypis knihovny (pise jen tik)
#include "TickProfile.h" // rozpad tiku (diagnostika)
#include <string.h>     // strcmp, strncmp

ToffiRobot Robot;

// ====== Signaly: dvojzvuky (levy motor spodni ton, pravy horni) a LED ======
// Po zapnuti: kratka stoupajici znelka.
const ToffiRobot::SignalStep ToffiRobot::STARTUP_STEPS[] = {
  {T_C5, T_E5, 90, 100, SignalLed::KEEP},
  {T_E5, T_G5, 90, 100, SignalLed::KEEP},
  {T_G5, T_C6, 90, 100, SignalLed::KEEP},
  {T_C6, T_E6, 250, 250, SignalLed::KEEP},
};
// Kratky stisk: prepnuti programu (velka tercie).
const ToffiRobot::SignalStep ToffiRobot::PROGRAM_STEPS[] = {
  {T_C5, T_E5, 120, 120, SignalLed::KEEP},
};
// Drzeni dosahlo dlouheho stisku: "tutu" (kvinta) a zelene bliknuti, pak zpet cislo programu.
const ToffiRobot::SignalStep ToffiRobot::HOLD_STEPS[] = {
  {T_G4, T_D5, 100, 180, SignalLed::GREEN},
  {T_G4, T_D5, 100, 100, SignalLed::GREEN},
  {0, 0, 0, 0, SignalLed::PROGRAM},
};
// Startovni odpocet: 3x kratce (cervene, mezi pipnutimi oranzove cislo programu), dlouhy vyssi ton (zelene), pak start programu.
const ToffiRobot::SignalStep ToffiRobot::COUNTDOWN_STEPS[] = {
  {T_A4, T_E5, 150, 150, SignalLed::RED},     {0, 0, 0, 850, SignalLed::PROGRAM},   // cervene vsechny LED
  {T_A4, T_E5, 150, 150, SignalLed::RED_1_6}, {0, 0, 0, 850, SignalLed::PROGRAM},   // cervene LED 1..6
  {T_A4, T_E5, 150, 150, SignalLed::RED_2_5}, {0, 0, 0, 850, SignalLed::PROGRAM},   // cervene LED 2..5
  {T_A5, T_E6, 600, 600, SignalLed::GREEN},                                         // zelene vsechny - start
};
// Stop za jizdy: mala tercie dole.
const ToffiRobot::SignalStep ToffiRobot::STOP_STEPS[] = {
  {T_C4, T_EB4, 250, 250, SignalLed::KEEP},
};

/// Pocet kroku pole signalu.
#define SIGNAL_COUNT(steps) ((uint8_t)(sizeof(steps) / sizeof(steps[0])))

/**
 * @brief Nastavi pin jako vystup v log. 0.
 * @param gpio Cislo GPIO.
 */
static void outputLow(uint8_t gpio) {
  pinMode(gpio, OUTPUT);
  digitalWrite(gpio, LOW);
}

// Drivery uspat jako prvni, pak ostatni vystupy; enkodery pred LED (program enkoderu musi lezet od adresy 0 bloku PIO).
// Zadny pin se nenastavuje jako INPUT_PULLDOWN (RP2350 A2 erratum E9). Jako boardInit() a PIO v setup() firmware robota;
// zbytek (ADC, baterie, motory, cidla) inicializuje core 1 ve skutecne setup1() knihovny pred tikem.
void ToffiRobot::hardwareInit() {
  outputLow(GPIO_SLEEP);
  outputLow(GPIO_PMODE);
  outputLow(GPIO_EN1);
  outputLow(GPIO_PH1);
  outputLow(GPIO_EN2);
  outputLow(GPIO_PH2);
  outputLow(GPIO_ON);
  outputLow(GPIO_B0);
  outputLow(GPIO_B1);
  outputLow(GPIO_B2);
  outputLow(GPIO_B3);
  outputLow(GPIO_TRIG);
  outputLow(GPIO_LED_DIN);
  pinMode(GPIO_ENTER, INPUT_PULLUP);

  hw::encoders.init();
  hw::ledStrip.init();
  hardwareReady = true;
}

// Cast tiku obsluhy na core 1 po modulech hw: pozadavky programu (svetlo, vynulovani enkoderu), udalosti tlacitka,
// signaly, start/stop a odpocet, pak motory a LED. Jedine misto, odkud vrstva Robot saha na hardware.
void __not_in_flash_func(ToffiRobot::tick)() {
  uint32_t nowMs = millis();
  uint32_t mark = time_us_32();  // rozpad tiku (diagnostika)
  auto part = [&mark](uint8_t which) {
    uint32_t now = time_us_32();
    tickProfileAdd(which, now - mark);
    mark = now;
  };
  sensors.tick();
  encoders.tick();
  button.tick();
  part(TP_ROBOT_INPUTS);

  // Signal vyzadany programem (Robot.begin, startWithCountdown, stopWithSignal) nebo strankou
  Signal request = requestedSignal;
  if (request != Signal::NONE) {
    requestedSignal = Signal::NONE;
    if (request == Signal::STARTUP) playSignal(STARTUP_STEPS, SIGNAL_COUNT(STARTUP_STEPS), false);
    else if (request == Signal::COUNTDOWN && !isRunning) playSignal(COUNTDOWN_STEPS, SIGNAL_COUNT(COUNTDOWN_STEPS), true);
    else if (request == Signal::STOP && isRunning) stopNowWithSignal();
  }

  // Za behu stisk zastavi, behem odpoctu ho zrusi (pusteni se pak nevyhodnocuje); ve stoji kratky stisk prepne
  // program, dosazeni dlouheho stisku zahraje "tutu" a dlouhe pusteni spusti odpocet.
  if (button.pressEvent && isRunning) {
    stopNowWithSignal();
    ignoreRelease = true;
  } else if (button.pressEvent && startAfterSignal) {
    cancelSignal();
    ignoreRelease = true;
  } else if (button.longHoldEvent && !ignoreRelease && !isRunning) {
    playSignal(HOLD_STEPS, SIGNAL_COUNT(HOLD_STEPS), false);
  } else if (button.shortReleaseEvent || button.longReleaseEvent) {
    if (ignoreRelease) {
      ignoreRelease = false;
    } else if (button.longReleaseEvent) {
      playSignal(COUNTDOWN_STEPS, SIGNAL_COUNT(COUNTDOWN_STEPS), true);
    } else {
      setProgram(programNumber % programTotal + 1);
      playSignal(PROGRAM_STEPS, SIGNAL_COUNT(PROGRAM_STEPS), false);
    }
  }
  pollSignal(nowMs);

  // Vypis knihovny: zmena stavu programu (start a stop z jakehokoli mista); spusteni ukonci test hardwaru.
  bool running = isRunning;
  if (running != loggedRunning) {
    loggedRunning = running;
    ringBuff1to0Pushf("program %d %s\n", (int)programNumber, running ? "start" : "stop");
  }
  if (running && test != Test::NONE) endTest();
  pollTest(nowMs);
  part(TP_ROBOT_LOGIC);

  audio.tick();        // pred motory: pozadavky na ton a zvuk (probuzeni driveru)
  part(TP_AUDIO);
  motors.tick(audio);  // na piny jen kdyz nic nehraje
  part(TP_MOTORS);
  leds.tick();
  part(TP_LEDS);
  tickNumber = tickNumber + 1;  // tik hotov - waitTick() pusti krok programu
}

// Ceka na zmenu citace tiku (program na core 1 mimo preruseni; tik ho prerusi a citac zvysi).
uint32_t ToffiRobot::waitTick() {
  uint32_t started = tickNumber;
  while (tickNumber == started) { }
  uint32_t now = tickNumber;
  uint32_t elapsed = waitedTick == 0 ? 1 : now - waitedTick;
  waitedTick = now;
  return elapsed;
}

// Ton zastavi motory (jako drive): jinak by ho nenulovy vykon programu hned ukoncil (napr. signal stop za jizdy).
void ToffiRobot::tone(unsigned int frequencyLeft, unsigned int frequencyRight, unsigned long durationMs) {
  if (frequencyLeft || frequencyRight) motors.stop();
  audio.tone(frequencyLeft, frequencyRight, durationMs);
}

// Ton leveho motoru; zastavi motory.
void ToffiRobot::toneLeft(unsigned int frequency, unsigned long durationMs) {
  if (frequency) motors.stop();
  audio.toneLeft(frequency, durationMs);
}

// Ton praveho motoru; zastavi motory.
void ToffiRobot::toneRight(unsigned int frequency, unsigned long durationMs) {
  if (frequency) motors.stop();
  audio.toneRight(frequency, durationMs);
}

// Novy signal; predchozi (i odpocet) se ukonci.
void ToffiRobot::playSignal(const SignalStep *steps, uint8_t count, bool startProgram) {
  signal = steps;
  signalCount = count;
  signalIndex = 0;
  signalNextMs = millis();
  startAfterSignal = startProgram;
}

// Krok signalu: dvojzvuk a LED; po poslednim kroku pripadne start programu.
void __not_in_flash_func(ToffiRobot::pollSignal)(uint32_t nowMs) {
  if (!signal || (int32_t)(nowMs - signalNextMs) < 0) return;
  if (signalIndex >= signalCount) {
    bool startProgram = startAfterSignal;
    signal = nullptr;
    startAfterSignal = false;
    if (startProgram) start();
    return;
  }
  const SignalStep &step = signal[signalIndex++];
  if (step.left || step.right) tone(step.left, step.right, step.toneMs);
  switch (step.led) {
    case SignalLed::GREEN:   leds.showSignal(0, 60, 0); break;
    case SignalLed::RED:     leds.showSignal(60, 0, 0); break;
    case SignalLed::RED_1_6: leds.showSignalRange(1, 6, 60, 0, 0); break;
    case SignalLed::RED_2_5: leds.showSignalRange(2, 5, 60, 0, 0); break;
    case SignalLed::OFF:     leds.showSignal(0, 0, 0); break;
    case SignalLed::PROGRAM: leds.handOver(false, programNumber); break;
    case SignalLed::KEEP:    break;
  }
  signalNextMs = nowMs + step.stepMs;
}

// Zruseni signalu (odpoctu): ticho a cislo programu na LED.
void ToffiRobot::cancelSignal() {
  signal = nullptr;
  startAfterSignal = false;
  audio.noTone();
  leds.handOver(false, programNumber);
}

// Odpocet - jen pozadavek, prehraje tik (program, stranka).
void ToffiRobot::startWithCountdown() {
  requestedSignal = Signal::COUNTDOWN;
}

// Zastaveni s nizkym dvojzvukem - jen pozadavek, provede tik (program, stranka).
void ToffiRobot::stopWithSignal() {
  requestedSignal = Signal::STOP;
}

// Zastaveni s nizkym dvojzvukem hned; jen tik (tlacitko, pozadavek).
void ToffiRobot::stopNowWithSignal() {
  stop();
  playSignal(STOP_STEPS, SIGNAL_COUNT(STOP_STEPS), false);
}

// Cteni cisla programu.
RobotProgramNumber::operator int() const {
  return robot.programNumber;
}

// Zapis cisla programu = setProgram (rozsah, LED).
RobotProgramNumber &RobotProgramNumber::operator=(int number) {
  robot.setProgram(number);
  return *this;
}

// Jeden okamzik pro cely pruchod: hrana spusteni a zastaveni proti minulemu pruchodu.
void ToffiRobot::beginPass() {
  bool now = isRunning;
  passStarted = now && !previousRunning;
  passStopped = !now && previousRunning;
  passRunning = now || passStopped;
  previousRunning = now;
}

// Spusteni preda LED programu.
void ToffiRobot::start() {
  isRunning = true;
  leds.handOver(true, programNumber);
}

// Pocka na prvni tik obsluhy (hodnoty cidel a tlacitka uz plati); znelku zahraje tik a oznami, ze robot je pripraveny.
void ToffiRobot::begin() {
  while (!hardwareReady || core1Stats.ticks == 0) delay(1);
  requestedSignal = Signal::STARTUP;
}

// Cislo programu v rozsahu.
void ToffiRobot::setProgram(int number) {
  if (number < 1 || number > programTotal) return;
  programNumber = number;
  if (!isRunning) leds.handOver(false, programNumber);
}

// Pocet programu; zvolene cislo musi zustat v rozsahu.
void ToffiRobot::programCount(int count) {
  if (count < 1 || count > 99) return;
  programTotal = count;
  if (programNumber > count) setProgram(1);
}

// Zastaveni vezme LED zpet na cislo programu; motory ridi program.
void ToffiRobot::stop() {
  isRunning = false;
  leds.handOver(false, programNumber);
}

// Testy jdou pres stejne pozadavky jako program (motory, LED, tony); jen ve stoji, za jizdy se odmitnou.
void ToffiRobot::testCommand(const char *args) {
  if (isRunning) {
    ringBuff1to0Pushf("test odmitnut - program bezi (%s)\n", args);
    return;
  }
  uint32_t nowMs = millis();
  if (strncmp(args, "motor ", 6) == 0) {
    const char *which = args + 6;
    const int power = 30;
    if (strcmp(which, "left fwd") == 0) motors.pwr(power, 0);
    else if (strcmp(which, "left back") == 0) motors.pwr(-power, 0);
    else if (strcmp(which, "right fwd") == 0) motors.pwr(0, power);
    else if (strcmp(which, "right back") == 0) motors.pwr(0, -power);
    else if (strcmp(which, "stop") == 0) {
      if (test == Test::NONE) motors.stop();
      endTest();
      ringBuff1to0Pushf("test motor stop\n");
      return;
    } else {
      ringBuff1to0Pushf("neznamy test '%s'\n", args);
      return;
    }
    test = Test::MOTOR;
    testNextMs = nowMs + 1000;  // motor 30 % na 1 s
  } else if (strcmp(args, "leds cycle") == 0) {
    test = Test::LEDS_CYCLE;
    testStep = 0;
    testNextMs = nowMs;
  } else if (strcmp(args, "leds each") == 0) {
    test = Test::LEDS_EACH;
    testStep = 0;
    testNextMs = nowMs;
  } else if (strcmp(args, "leds off") == 0) {
    endTest();
  } else if (strcmp(args, "tone left") == 0) {
    toneLeft(440, 500);
  } else if (strcmp(args, "tone right") == 0) {
    toneRight(660, 500);
  } else if (strcmp(args, "tone both") == 0) {
    tone(440, 660, 500);
  } else if (strcmp(args, "light on") == 0) {
    sensors.light(true);
  } else if (strcmp(args, "light off") == 0) {
    sensors.light(false);
  } else if (strcmp(args, "encoders reset") == 0) {
    encoders.reset();
  } else {
    ringBuff1to0Pushf("neznamy test '%s'\n", args);
    return;
  }
  ringBuff1to0Pushf("test %s\n", args);
}

// Motor: po 1 s stop. LED dokola: vsechny cervene, zelene, modre, bile po 0,5 s. LED zvlast: 0..7 bile po 0,25 s.
void ToffiRobot::pollTest(uint32_t nowMs) {
  if (test == Test::NONE || (int32_t)(nowMs - testNextMs) < 0) return;
  if (test == Test::MOTOR) {
    endTest();
    return;
  }
  if (test == Test::LEDS_CYCLE) {
    static const uint8_t CYCLE[4][3] = {{60, 0, 0}, {0, 60, 0}, {0, 0, 60}, {40, 40, 40}};
    if (testStep >= 4) {
      endTest();
      return;
    }
    leds.showSignal(CYCLE[testStep][0], CYCLE[testStep][1], CYCLE[testStep][2]);
    testStep++;
    testNextMs = nowMs + 500;
    return;
  }
  if (testStep >= 8) {
    endTest();
    return;
  }
  leds.showOne(testStep, 40, 40, 40);
  testStep++;
  testNextMs = nowMs + 250;
}

// Konec testu: po testu motoru motory stoji, po testu LED zpet cislo programu.
void ToffiRobot::endTest() {
  if (test == Test::MOTOR) motors.stop();
  if (test == Test::LEDS_CYCLE || test == Test::LEDS_EACH) leds.handOver(isRunning, programNumber);
  test = Test::NONE;
}
