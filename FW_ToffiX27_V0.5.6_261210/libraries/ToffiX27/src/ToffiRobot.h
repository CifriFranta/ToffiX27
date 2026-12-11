#ifndef TOFFI_ROBOT_H
#define TOFFI_ROBOT_H

#include <Arduino.h>        // zakladni typy
#include "RobotMotors.h"    // motory
#include "RobotLeds.h"      // barevne LED
#include "RobotSensors.h"   // cidla cary
#include "RobotEncoders.h"  // enkodery kol
#include "RobotButton.h"    // tlacitko ENTER
#include "RobotBattery.h"   // napeti baterie
#include "RobotAudio.h"     // tony a nahrany zvuk na motorech
#include "Tone.h"           // nazvy tonu pro signaly

class ToffiRobot;

/**
 * @brief Cislo programu, ktere se pouziva jako promenna: cteni vrati cislo, prirazeni ho nastavi (s kontrolou rozsahu).
 */
class RobotProgramNumber {
public:
  /**
   * @brief Pripoji cislo programu k robotu.
   * @param owner Robot, ke kteremu cislo patri.
   */
  explicit RobotProgramNumber(ToffiRobot &owner) : robot(owner) {}

  /**
   * @brief Cteni cisla programu.
   * @return Cislo programu 1..programCount().
   */
  operator int() const;

  /**
   * @brief Prepne program (mimo rozsah 1..programCount() se ignoruje).
   * @param number Nove cislo programu.
   * @return Tato promenna.
   */
  RobotProgramNumber &operator=(int number);

private:
  /// robot, ke kteremu cislo patri
  ToffiRobot &robot;
};

/**
 * @brief Robot Toffi X27: jeho casti (motors, leds, sensors, encoders, button, battery), cislo programu a start/stop.
 *
 * Globalni objekt `Robot` tridy ToffiRobot (vytvari ho knihovna, dalsi se nevytvari). Program ve sketchi (setup1 a loop1) bezi na core 1 a zacina Robot.begin().
 * Hardware obsluhuje tik v preruseni na core 1 kazde 2 ms; program jen nastavuje vykon a cte hotove hodnoty.
 * Tlacitko: ve stoji kratky stisk prepne na dalsi cislo programu (dvojzvuk), dlouhy stisk (1 s) zahraje "tutu"
 * a blikne zelene; po pusteni bezi startovni odpocet a teprve po nem se program spusti. Stisk behem odpoctu ho
 * zrusi, stisk za behu program zastavi. Ve stoji LED ukazuji cislo programu, za behu patri programu.
 */
class ToffiRobot {
public:
  /// vychozi pocet programu
  static constexpr int DEFAULT_PROGRAM_COUNT = 8;

  /// motory
  RobotMotors motors;
  /// barevne LED
  RobotLeds leds;
  /// cidla cary
  RobotSensors sensors;
  /// enkodery kol
  RobotEncoders encoders;
  /// tlacitko ENTER
  RobotButton button;
  /// baterie
  RobotBattery battery;

  /**
   * @brief Pocka, az je hardware pripraveny, a zahraje kratkou znelku (na pozadi). Volat jako prvni v setup1().
   */
  void begin();

  /// Zvolene cislo programu 1..programCount(): cteni (switch (Robot.program)) i zapis (Robot.program = 5;
  /// mimo rozsah se ignoruje). Meni ho i kratky stisk tlacitka a stranka robota.
  RobotProgramNumber program{*this};

  /**
   * @brief Nastavi cislo programu (totez co Robot.program = number).
   * @param number Cislo programu 1..programCount() (mimo rozsah se ignoruje).
   */
  void setProgram(int number);

  /**
   * @brief Pocet programu, mezi kterymi se prepina.
   * @return Pocet programu.
   */
  int programCount() const { return programTotal; }

  /**
   * @brief Nastavi pocet programu (vychozi je 8). Volat v setup1().
   * @param count Pocet programu 1..99; kdyz je zvolene cislo vetsi, nastavi se 1.
   */
  void programCount(int count);

  /// Bezi program? (jen cteni) Plati po cely pruchod loop1(): true uz v pruchodu se started a jeste v pruchodu
  /// se stopped, aby program na zastaveni stihl zareagovat. Motory zastavi knihovna az po pruchodu se stopped.
  const bool &running = passRunning;

  /// Program se prave spustil (jen cteni): true po cely prvni pruchod loop1() po spusteni, pak false.
  const bool &started = passStarted;

  /// Program se prave zastavil (jen cteni): true po cely prvni pruchod loop1() po zastaveni (running je v nem jeste true), pak false.
  /// Po tomto pruchodu knihovna jednou zastavi motory (Robot.motors.stop()); ve stoji je pak nemeni.
  const bool &stopped = passStopped;

  /// Okamzity stav programu (jen cteni), i uprostred pruchodu loop1() - pro dlouhe smycky, napr. prehravani skladby.
  const volatile bool &runningNow = isRunning;

  /** @brief Zapamatuje stav programu pro jeden pruchod loop1(). Vola knihovna na zacatku kazdeho pruchodu. */
  void beginPass();

  /**
   * @brief Pocka, az skonci dalsi tik obsluhy (kazde 2 ms), a vrati, kolik tiku od minuleho volani probehlo.
   *
   * Pro program s pevnym taktem: zavolat na zacatku kazdeho pruchodu loop1() a pak udelat jeden krok s cerstvymi
   * daty z prave skonceneho tiku (cidla, enkodery, proudy). Vykon motoru nastaveny v kroku provede az dalsi tik
   * (zpozdeni jeden tik). Kdyz krok trva dele nez tik, zadny tik obsluhy se nevynecha - jen vrati vic nez 1.
   * @return Pocet tiku od minuleho volani (1 = krok stihl tik; prvni volani vraci 1).
   * @note Jen z programu na core 1 (setup1, loop1), ne z preruseni.
   */
  uint32_t waitTick();

  /**
   * @brief Cislo tiku obsluhy, na ktery naposledy cekal waitTick() (pocet tiku od startu knihovny).
   * @return Cislo tiku; 0 = waitTick jeste necekal.
   * @note Jen z programu na core 1.
   */
  uint32_t tickCount() const { return waitedTick; }

  /** @brief Spusti program hned (bez odpoctu) a preda mu LED. */
  void start();

  /** @brief Spusti startovni odpocet (provede tik); program se spusti po poslednim tonu (jako dlouhy stisk tlacitka). */
  void startWithCountdown();

  /** @brief Zastavi program jako tlacitko za jizdy: nizky dvojzvuk a LED zpet na cislo programu (provede tik do 2 ms). */
  void stopWithSignal();

  /** @brief Zastavi program; LED zacnou ukazovat cislo programu. Motory zastavi knihovna po nasledujicim pruchodu se stopped. */
  void stop();

  /**
   * @brief Pipne motory jako funkce tone() v Arduinu: oba motory stridaji polaritu danou frekvenci (strida 50/50), kola stoji.
   * @param frequency Frekvence tonu v Hz (20..10000, 0 = ticho).
   * @param durationMs Delka tonu v ms; 0 = hraje, dokud se nezavola noTone().
   * @note Nebrzdi program - ton hraje na pozadi (spusti ho tik do 2 ms). Zastavi motory; nenulovy vykon v motors.pwr()
   *       ton ukonci, pwr(0, 0) a stop() ne.
   */
  void tone(unsigned int frequency, unsigned long durationMs = 0) { tone(frequency, frequency, durationMs); }

  /**
   * @brief Dvouhlasy ton: kazdy motor hraje svou frekvenci (napr. melodie a doprovod).
   * @param frequencyLeft Ton leveho motoru v Hz (0 = levy mlci).
   * @param frequencyRight Ton praveho motoru v Hz (0 = pravy mlci).
   * @param durationMs Delka tonu v ms; 0 = hraje, dokud se nezavola noTone().
   */
  void tone(unsigned int frequencyLeft, unsigned int frequencyRight, unsigned long durationMs);

  /**
   * @brief Ton jen leveho motoru; pravy hraje dal svuj (doprovod a melodie s ruznym rytmem).
   * @param frequency Frekvence v Hz (0 = levy zmlkne).
   * @param durationMs Delka tonu v ms; 0 = hraje, dokud se nezavola noTone().
   */
  void toneLeft(unsigned int frequency, unsigned long durationMs = 0);

  /**
   * @brief Ton jen praveho motoru; levy hraje dal svuj.
   * @param frequency Frekvence v Hz (0 = pravy zmlkne).
   * @param durationMs Delka tonu v ms; 0 = hraje, dokud se nezavola noTone().
   */
  void toneRight(unsigned int frequency, unsigned long durationMs = 0);

  /** @brief Ukonci ton i zvuk obou motoru. */
  void noTone() { audio.noTone(); }

  /**
   * @brief Zahraje nahrany zvuk ze Sound.h na obou motorech (na pozadi, nebrzdi program). Zvuk se pricita
   *        k vykonu z motors.pwr(), takze robot muze pri zvuku jet (cim pomaleji, tim hlasiteji).
   * @param sound Zvuk, napr. formula.
   * @note Ukonci ho ton nebo noTone(); motors.pwr() ho neukonci. Konec pozna playing().
   */
  void playSound(const Sound &sound) { audio.playSound(sound); }

  /**
   * @brief Hraje prave ton nebo zvuk (nebo ho tik prave spousti)?
   * @return true = hraje.
   */
  bool playing() const { return audio.playing(); }

  /** @brief Pripravi casti, ktere bezi na core 1 (fronta casovacu tonu a zvuku). Vola knihovna ve skutecne setup1() knihovny pred tikem. */
  void core1Init() { audio.init(); }

  /** @brief Nastavi desku do bezpecneho stavu a spusti PIO. Vola knihovna v setup() na core 0. */
  void hardwareInit();

  /** @brief Cast tiku obsluhy: pozadavky programu, tlacitko, signaly, start/stop, testy, motory a LED. Vola tik na core 1 po modulech hw. */
  void tick();

  /**
   * @brief Test hardwaru ze stranky Diagnostika (jen ve stoji, jinak se odmitne). Vola tik (prikaz z core 0).
   * @param args Text za "test ": "motor left fwd|left back|right fwd|right back|stop", "leds cycle|each|off",
   *             "tone left|right|both", "light on|off", "encoders reset".
   */
  void testCommand(const char *args);

private:
  /// tony a nahrany zvuk (Robot.tone, playSound) - interni, program pouziva funkce Robot
  RobotAudio audio;
  volatile int  programNumber = 1;
  volatile int  programTotal = DEFAULT_PROGRAM_COUNT;
  friend class RobotProgramNumber;  // cte programNumber
  volatile bool isRunning = false;
  /// pocet dokoncenych tiku obsluhy (zvysuje tik na konci, cte waitTick)
  volatile uint32_t tickNumber = 0;
  /// tik, na ktery naposledy cekal waitTick (0 = jeste necekal)
  uint32_t waitedTick = 0;
  /// stav pro aktualni pruchod loop1() (jen core 1)
  bool passRunning = false;
  bool passStarted = false;
  bool passStopped = false;
  /// isRunning na zacatku minuleho pruchodu
  bool previousRunning = false;
  /// deska nastavena (nastavuje core 0 pred uvolnenim core 1)
  volatile bool hardwareReady = false;
  /// pusteni tlacitka po zastaveni se nevyhodnocuje
  bool ignoreRelease = false;

  /// Co udelat s LED na zacatku kroku signalu.
  /// RED_1_6 a RED_2_5 = cervene jen LED 1..6 / 2..5 (odpocet se zuzuje ke stredu, od 0.5.5).
  enum class SignalLed : uint8_t { KEEP, GREEN, RED, RED_1_6, RED_2_5, OFF, PROGRAM };
  /// Jeden krok signalu: dvojzvuk (0 = ticho) a co s LED.
  struct SignalStep {
    /// ton leveho motoru (spodni)
    uint16_t left;
    /// ton praveho motoru (horni)
    uint16_t right;
    /// jak dlouho ton zni [ms]
    uint16_t toneMs;
    /// za jak dlouho dalsi krok [ms]
    uint16_t stepMs;
    /// LED na zacatku kroku
    SignalLed led;
  };
  /// znelka po zapnuti
  static const SignalStep STARTUP_STEPS[];
  /// kratky stisk - prepnuti programu
  static const SignalStep PROGRAM_STEPS[];
  /// drzeni dosahlo dlouheho stisku
  static const SignalStep HOLD_STEPS[];
  /// startovni odpocet
  static const SignalStep COUNTDOWN_STEPS[];
  /// stop za jizdy
  static const SignalStep STOP_STEPS[];
  /// Signaly, ktere jde vyzadat z jineho jadra nebo ze stranky.
  enum class Signal : uint8_t { NONE, STARTUP, COUNTDOWN, STOP };

  /// prehravany signal (jen tik)
  const SignalStep *signal = nullptr;
  /// pocet kroku signalu
  uint8_t signalCount = 0;
  /// aktualni krok
  uint8_t signalIndex = 0;
  /// kdy zacne dalsi krok [ms]
  uint32_t signalNextMs = 0;
  /// po dohrani signalu spustit program (odpocet)
  bool startAfterSignal = false;
  /// signal vyzadany programem nebo strankou (provede tik)
  volatile Signal requestedSignal = Signal::NONE;

  /**
   * @brief Zacne prehravat signal (predchozi ukonci). Jen tik.
   * @param steps Kroky signalu.
   * @param count Pocet kroku.
   * @param startProgram true = po dohrani spustit program.
   */
  void playSignal(const SignalStep *steps, uint8_t count, bool startProgram);

  /**
   * @brief Prehraje dalsi krok signalu, kdyz na nej prisel cas. Jen tik, kazdy tik.
   * @param nowMs Aktualni cas v ms.
   */
  void pollSignal(uint32_t nowMs);

  /** @brief Ukonci signal (ticho, LED na cislo programu). Jen tik. */
  void cancelSignal();

  /** @brief Zastavi program hned s nizkym dvojzvukem. Jen tik (tlacitko, pozadavek stopWithSignal). */
  void stopNowWithSignal();

  /// Bezici test hardwaru (stranka Diagnostika).
  enum class Test : uint8_t { NONE, MOTOR, LEDS_CYCLE, LEDS_EACH };
  /// bezici test (jen tik)
  Test test = Test::NONE;
  /// krok testu LED
  uint8_t testStep = 0;
  /// kdy dalsi krok testu, u motoru konec [ms]
  uint32_t testNextMs = 0;
  /// stav programu, ktery uz byl zapsany do vypisu knihovny (jen tik)
  bool loggedRunning = false;

  /**
   * @brief Dalsi krok bezici test, kdyz na nej prisel cas. Jen tik.
   * @param nowMs Aktualni cas v ms.
   */
  void pollTest(uint32_t nowMs);

  /** @brief Ukonci bezici test (motory stop, LED zpet na cislo programu). Jen tik. */
  void endTest();
};

/// Robot - globalni objekt tridy ToffiRobot (vytvari ho knihovna).
extern ToffiRobot Robot;

#endif // TOFFI_ROBOT_H
