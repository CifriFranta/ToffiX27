#ifndef BATTERY_H
#define BATTERY_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Mereni napeti baterie na GPIO_VBAT (ADC2) pres delic 20k/10k.
 *
 * Globalni objekt `hw::battery` tridy Battery (vytvari ho knihovna, dalsi se nevytvari). poll() se vola kazdy tik core 1, meri se kazdych 100 ms
 * (prumer z 8 vzorku) a hodnota se vyhlazuje klouzavym prumerem za 1 s. Vysledky smi cist i core 0.
 * Cte se jen pres analogRead (vypne vstupni buffer pinu - RP2350 A2 erratum E9).
 */
class Battery {
public:
  /// perioda mereni
  static constexpr uint32_t PERIOD_MS = 100;
  /// vzorku ADC na jedno mereni
  static constexpr uint8_t  SAMPLES = 8;
  /// mereni v klouzavem prumeru (1 s)
  static constexpr uint8_t  AVERAGE_COUNT = 10;
  /// pod touto hodnotou baterie odpojena (min/max se nepocita)
  static constexpr uint32_t CONNECTED_MIN_MV = 1000;

  /**
   * @brief Nastavi rozliseni ADC na 12 bitu.
   * @note Volat jednou z core 1 (setup1) pred prvnim poll().
   */
  void init();

  /**
   * @brief Zmeri napeti, kdyz uplynulo PERIOD_MS od posledniho mereni.
   * @param nowMs Aktualni cas v ms (millis()).
   */
  void poll(uint32_t nowMs);

  /** @brief Vynuluje nejnizsi a nejvyssi napeti. */
  void resetMinMax();

  /// vyhlazena hodnota ADC 0..4095
  volatile uint16_t raw = 0;
  /// napeti na pinu GP28 [mV]
  volatile uint32_t pinMv = 0;
  /// napeti baterie [mV]
  volatile uint32_t voltageMv = 0;
  /// nejnizsi napeti od vynulovani (0 = zatim zadne)
  volatile uint32_t minMv = 0;
  /// nejvyssi napeti od vynulovani
  volatile uint32_t maxMv = 0;

private:
  /// posledni mereni pro klouzavy prumer
  uint16_t history[AVERAGE_COUNT] = {0};
  uint8_t  historyNext = 0;
  uint8_t  historyCount = 0;
  uint32_t lastMs = 0;
};

/// Globalni objekt tridy Battery (definovany v Battery.cpp).
extern Battery battery;

}  // namespace hw

#endif // BATTERY_H
