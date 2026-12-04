#ifndef ROBOT_AUDIO_H
#define ROBOT_AUDIO_H

#include <Arduino.h>     // zakladni typy
#include "ToffiIO.h"     // GPIO_PH1, GPIO_EN1, GPIO_PH2, GPIO_EN2
#include "RobotSound.h"  // Sound - nahrany zvuk

/**
 * @brief Tony a nahrany zvuk na motorech (Robot.tone, toneLeft, toneRight, noTone, playSound). Interni cast knihovny.
 *
 * Ton: kazdy motor je jeden hlas, ktery svym alarmem preklapi polaritu PH danou frekvenci se stridou 50/50
 * (kola se netoci), EN na TONE_POWER_PERCENT. Zvuk: alarm 8 kHz pricita vzorky k vykonu z motors.pwr().
 * Kazdy hlas a zvuk ma vlastni hardwarovy alarm TIMER1 (1, 2 = hlasy, 3 = zvuk; 0 ma tik), obsluha na core 1 s nejvyssi
 * prioritou - vyssi nez tik obsluhy, aby tony nebyly kazdy tik zkreslene; obsluha je kratka (prepnout pin, poslat
 * vzorek, nastavit dalsi termin). Fronta alarmu SDK se nepouziva - zalozeni casovace v ni trvalo az 266 us.
 *
 * Program jen zapisuje pozadavky, provede je tik (probudi drivery a spusti casovac). Pravidlo vlastnictvi pinu motoru:
 * kdyz hraje ton nebo zvuk, pise na ne jen preruseni zvuku; tik je zapisuje jen kdyz nic nehraje (RobotMotors::tick).
 */
class RobotAudio {
public:
  /// vykon motoru behem tonu (hlasitost)
  static constexpr int TONE_POWER_PERCENT = 80;
  /// vykon motoru pri nejhlasitejsim vzorku zvuku (hlasitost)
  static constexpr int SOUND_POWER_PERCENT = 100;

  /**
   * @brief Vytvori frontu alarmu na core 1 (TIMER1, alarm 1) s nejvyssi prioritou a spocita rozsah PWM.
   * @note Volat jednou z core 1 pred spustenim tiku.
   */
  void init();

  /**
   * @brief Pozadavek: kazdy motor svuj ton, spolecna delka.
   * @param frequencyLeft Ton leveho motoru v Hz (20..10000, 0 = levy mlci).
   * @param frequencyRight Ton praveho motoru v Hz (0 = pravy mlci).
   * @param durationMs Delka v ms; 0 = hraje, dokud se nezavola noTone().
   */
  void tone(unsigned int frequencyLeft, unsigned int frequencyRight, unsigned long durationMs);

  /**
   * @brief Pozadavek: ton jen leveho motoru, pravy hraje dal svuj.
   * @param frequency Frekvence v Hz (0 = levy zmlkne).
   * @param durationMs Delka v ms; 0 = bez konce.
   */
  void toneLeft(unsigned int frequency, unsigned long durationMs);

  /**
   * @brief Pozadavek: ton jen praveho motoru, levy hraje dal svuj.
   * @param frequency Frekvence v Hz (0 = pravy zmlkne).
   * @param durationMs Delka v ms; 0 = bez konce.
   */
  void toneRight(unsigned int frequency, unsigned long durationMs);

  /** @brief Pozadavek: ukoncit ton i zvuk (zrusi i jeste neprovedene pozadavky). */
  void noTone();

  /**
   * @brief Pozadavek: prehrat nahrany zvuk (ukonci ton).
   * @param sound Zvuk ze Sound.h.
   */
  void playSound(const Sound &sound);

  /**
   * @brief Hraje ton nebo zvuk, nebo na nej ceka pozadavek?
   * @return true = hraje nebo bude hrat (Robot.tone(...); while (Robot.playing()) tak nedobehne driv, nez tik ton spusti).
   */
  bool playing() const;

  /**
   * @brief Hraje ton (nebo na nej ceka pozadavek)? Nenulovy vykon motoru ton ukonci.
   * @return true = ton.
   */
  bool toneActive() const;

  /** @brief Ukonci oba hlasy tonu (EN = 0) a zrusi pozadavky na ton. Jen tik (nenulovy vykon motoru). */
  void stopTones();

  /**
   * @brief Vykon motoru, ke kteremu se pricita zvuk. Vola tik (RobotMotors::tick) kazdy tik.
   * @param left Levy motor -100..100 %.
   * @param right Pravy motor -100..100 %.
   */
  void setBase(int8_t left, int8_t right);

  /** @brief Provede pozadavky (ukonceni, ton, zvuk); kdyz drivery spi, nejdriv je probudi. Jen tik. */
  void tick();

private:
  /// otocit smer leveho motoru (podle testu na desce, jako hw::Motors)
  static constexpr bool LEFT_INVERT = true;
  /// otocit smer praveho motoru
  static constexpr bool RIGHT_INVERT = false;
  /// hlas leveho motoru
  static constexpr uint8_t LEFT = 0;
  /// hlas praveho motoru
  static constexpr uint8_t RIGHT = 1;

  /// Jeden hlas tonu = jeden motor se svym alarmem.
  struct ToneVoice {
    /// hlas hraje (pise tik a preruseni hlasu)
    volatile bool active;
    /// pin PH motoru
    uint8_t phGpio;
    /// pin EN motoru
    uint8_t enGpio;
    /// kdy hlas skonci [us, time_us_32()] (0 = bez konce)
    volatile uint32_t endUs;
    /// pulperioda tonu [us]
    uint32_t halfPeriodUs;
    /// dalsi termin preklopeni [us, cas TIMER1]
    uint64_t nextUs;
  };
  /// hlasy: LEFT = levy motor (U3), RIGHT = pravy motor (U2)
  ToneVoice voices[2] = {{false, GPIO_PH2, GPIO_EN2, 0, 0, 0}, {false, GPIO_PH1, GPIO_EN1, 0, 0, 0}};

  /// jedina instance (pro obsluhu alarmu)
  static RobotAudio *instance;
  /// hodnota citace PWM pro 100 % (jako hw::Motors)
  uint32_t pwmWrap = 0;

  // ---- Pozadavky z programu (nastavi se az po zapisu hodnot); poradi urcuje citac requestSeq ----
  /// citac poradi pozadavku
  volatile uint32_t requestSeq = 0;
  /// ceka pozadavek na hlas
  volatile bool voiceRequested[2] = {false, false};
  /// pozadovana frekvence hlasu [Hz]
  volatile uint16_t voiceFrequency[2] = {0, 0};
  /// pozadovana delka hlasu [ms]
  volatile uint32_t voiceDurationMs[2] = {0, 0};
  /// poradi pozadavku na hlas
  volatile uint32_t voiceSeq[2] = {0, 0};
  /// ceka pozadavek na zvuk
  volatile bool soundRequested = false;
  /// pozadovany zvuk
  const Sound *volatile requestedSound = nullptr;
  /// poradi pozadavku na zvuk
  volatile uint32_t soundSeq = 0;
  /// ceka pozadavek na ukonceni
  volatile bool stopRequested = false;

  // ---- Zvuk (pise tik a preruseni zvuku) ----
  /// perioda vzorku [us]
  uint32_t soundPeriodUs = 125;
  /// dalsi termin vzorku [us, cas TIMER1]
  uint64_t soundNextUs = 0;
  /// zvuk hraje
  volatile bool soundActive = false;
  /// prehravane vzorky
  const int8_t *volatile soundSamples = nullptr;
  /// pocet vzorku
  volatile uint32_t soundCount = 0;
  /// dalsi vzorek
  volatile uint32_t soundIndex = 0;
  /// vykon leveho motoru, ke kteremu se pricita zvuk
  volatile int8_t baseLeft = 0;
  /// vykon praveho motoru
  volatile int8_t baseRight = 0;

  /**
   * @brief Zapise pozadavek na jeden hlas.
   * @param voice LEFT nebo RIGHT.
   * @param frequency Frekvence v Hz (0 = zmlknout).
   * @param durationMs Delka v ms (0 = bez konce).
   */
  void requestVoice(uint8_t voice, unsigned int frequency, unsigned long durationMs);

  /**
   * @brief Spusti hlas (predchozi ton hlasu i zvuk ukonci). Jen tik, drivery probuzene.
   * @param voice LEFT nebo RIGHT.
   * @param frequency Frekvence v Hz (0 = hlas jen zmlkne).
   * @param durationMs Delka v ms (0 = bez konce).
   */
  void startVoice(uint8_t voice, unsigned int frequency, unsigned long durationMs);

  /**
   * @brief Zastavi hlas (EN = 0). Jen tik.
   * @param voice LEFT nebo RIGHT.
   */
  void stopVoice(uint8_t voice);

  /**
   * @brief Spusti zvuk (tony ukonci). Jen tik, drivery probuzene.
   * @param sound Zvuk.
   */
  void startSound(const Sound &sound);

  /** @brief Zastavi zvuk (EN = 0, vykon motoru posle tik znovu). Jen tik. */
  void stopSound();

  /**
   * @brief Nastavi jeden motor na vykon s prictenym vzorkem zvuku. Vola preruseni zvuku.
   * @param phGpio Pin PH driveru.
   * @param enGpio Pin EN driveru.
   * @param base Vykon motoru -100..100 %.
   * @param sample Vzorek -127..127 (0 = jen vykon).
   * @param invert true = otocit smer.
   */
  void soundOutput(uint8_t phGpio, uint8_t enGpio, int base, int sample, bool invert);

  /**
   * @brief Spolecna obsluha alarmu hlasu a zvuku na core 1; meri delku preruseni (diagnostika).
   * @param alarm Cislo alarmu TIMER1 (1, 2 = hlasy, 3 = zvuk).
   */
  static void alarmIrq(uint alarm);

  /**
   * @brief Preklopi polaritu jednoho hlasu a nastavi dalsi termin; po uplynuti delky hlas ukonci. Preruseni hlasu.
   * @param voice LEFT nebo RIGHT.
   */
  void toneStep(uint8_t voice);

  /** @brief Posle dalsi vzorek zvuku na motory a nastavi dalsi termin; po poslednim zvuk ukonci. Preruseni zvuku. */
  void soundStep();
};

#endif // ROBOT_AUDIO_H
