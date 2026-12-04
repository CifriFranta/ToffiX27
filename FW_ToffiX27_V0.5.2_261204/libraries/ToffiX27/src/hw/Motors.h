#ifndef MOTORS_H
#define MOTORS_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Dva motory pres DRV8876 v rezimu PH/EN: smer na PH, hardwarove PWM 20 kHz na EN.
 *        Levy motor = U3 (GP4/GP5), pravy = U2 (GP2/GP3) - overeno na desce 2026-10-22.
 *
 * Globalni objekt `hw::motors` tridy Motors (vytvari ho knihovna, dalsi se nevytvari). Drivery maji spolecne nSLEEP (GPIO_SLEEP) a PMODE (GPIO_PMODE);
 * PMODE se zachyti pri probuzeni, proto enable() vzdy: uspat -> PMODE = 0 -> probudit (DRV8876: tSLEEP, tWAKE max. 1 ms).
 * Ovlada jen core 1; stav (enabled, leftPercent, rightPercent) smi cist i core 0.
 */
class Motors {
public:
  /// nad slysitelnym pasmem, DRV8876 do 100 kHz
  static constexpr uint32_t PWM_FREQUENCY_HZ = 20000;
  /// otocit smer leveho motoru (podle testu na desce)
  static constexpr bool LEFT_INVERT = true;
  /// otocit smer praveho motoru (podle testu na desce)
  static constexpr bool RIGHT_INVERT = false;

  /**
   * @brief Nastavi PWM na EN pinech (strida 0), drivery zustanou uspane.
   * @note Volat jednou z core 1 (setup1).
   */
  void init();

  /// po zastaveni se drivery uspi az po teto dobe (motory brzdi)
  static constexpr uint32_t SLEEP_DELAY_MS = 500;

  /**
   * @brief Zacne probuzeni driveru v rezimu PH/EN (kdyz jeste neusnuly, jen zrusi uspani); motory stoji.
   *        Neceka: uspat -> PMODE = 0 -> probudit dokonci poll() v dalsich tikech, vzdy po >= 1 ms (tSLEEP, tWAKE).
   * @note Odchylka 3 od firmware robota: tam enable() blokuje 2x delayMicroseconds(1000), v preruseni tiku nesmi.
   */
  void enable();

  /** @brief Zastavi motory brzdou a drivery uspi az za SLEEP_DELAY_MS (v poll()). */
  void disable();

  /**
   * @brief Pokracuje v probuzeni driveru (enable) a uspi drivery, kdyz uplynula doba od disable().
   * @param nowMs Aktualni cas v ms (millis()).
   * @note Jen core 1, kazdy tik.
   */
  void poll(uint32_t nowMs);

  /**
   * @brief Nastavi vykon motoru.
   * @param left Levy motor -100..+100 % (+ = vpred).
   * @param right Pravy motor -100..+100 % (+ = vpred).
   * @note Bez enable() se nic nedeje.
   */
  void set(int8_t left, int8_t right);

  /** @brief Brzda obou motoru (EN = 0), drivery zustanou probuzene. */
  void stop();

  /// drivery probuzene
  volatile bool   enabled = false;
  /// nastaveny vykon leveho motoru
  volatile int8_t leftPercent = 0;
  /// nastaveny vykon praveho motoru
  volatile int8_t rightPercent = 0;

private:
  /// hodnota citace PWM pro 100 %
  uint32_t pwmWrap = 0;
  /// po disable() se ceka na uspani
  bool     sleepPending = false;
  /// kdy uspat
  uint32_t sleepAtMs = 0;
  /// Krok probuzeni driveru (odchylka 3).
  enum class WakeStep : uint8_t { NONE, SLEEPING, WAKING };
  /// probihajici krok probuzeni
  WakeStep wakeStep = WakeStep::NONE;
  /// kdy smi nasledovat dalsi krok probuzeni [us, time_us_32()]
  uint32_t wakeStepAtUs = 0;
  /**
   * @brief Nastavi smer a stridu jednoho motoru.
   * @param phGpio Pin PH driveru.
   * @param enGpio Pin EN driveru.
   * @param percent Vykon -100..100 %.
   * @param invert true = otocit smer.
   */
  void apply(uint8_t phGpio, uint8_t enGpio, int8_t percent, bool invert);
};

/// Globalni objekt tridy Motors (definovany v Motors.cpp).
extern Motors motors;

}  // namespace hw

#endif // MOTORS_H
