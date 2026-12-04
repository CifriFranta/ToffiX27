#ifndef ENCODERS_H
#define ENCODERS_H

#include <Arduino.h>       // zakladni typy
#include "hardware/pio.h"  // PIO (typ bloku PIO)

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Kvadraturni enkodery obou kol citane v PIO (program quadrature_encoder z pico-examples, 4 hrany na pulz).
 *
 * Globalni objekt `hw::encoders` tridy Encoders (vytvari ho knihovna, dalsi se nevytvari). Levy = ENC2 (GP8/GP9, CN13, motor U3), pravy = ENC1 (GP6/GP7, CN12, motor U2).
 * Program musi lezet od adresy 0 bloku PIO (24 instrukci) - init() proto volat pred ledStrip.init().
 * Hodnoty (pocty, rychlosti) smi cist i core 0.
 */
class Encoders {
public:
  /// perioda vypoctu rychlosti
  static constexpr uint32_t SPEED_PERIOD_MS = 100;
  /// otocit znamenko leveho enkoderu (vpred = kladne, overeno)
  static constexpr bool     LEFT_INVERT = false;
  /// otocit znamenko praveho enkoderu (overeno na desce)
  static constexpr bool     RIGHT_INVERT = true;
  /// pulzu (x4) na otacku kola - zmereno 10 otackami rukou
  static constexpr uint32_t COUNTS_PER_WHEEL_REV = 817;
  /// prumer kola (Pololu 42 mm)
  static constexpr uint32_t WHEEL_DIAMETER_MM = 42;

  /**
   * @brief Zabere blok PIO s volnou adresou 0, nahraje program a spusti dve SM.
   * @return true kdyz se PIO podarilo zabrat.
   * @note Volat z core 0 setup() pred ledStrip.init() a pred uvolnenim core 1.
   */
  bool init();

  /**
   * @brief Precte pocty z PIO a kazdych SPEED_PERIOD_MS spocita rychlost.
   * @param nowMs Aktualni cas v ms (millis()).
   * @note Jen core 1, kazdy tik.
   */
  void poll(uint32_t nowMs);

  /** @brief Vynuluje pocty obou kol (jen core 1). */
  void reset();

  /// pulzy leveho kola od vynulovani (vpred = kladne)
  volatile int32_t leftCount = 0;
  /// pulzy praveho kola od vynulovani
  volatile int32_t rightCount = 0;
  /// rychlost leveho kola [pulzy/s]
  volatile int32_t leftSpeed = 0;
  /// rychlost praveho kola [pulzy/s]
  volatile int32_t rightSpeed = 0;

private:
  PIO      pio = nullptr;
  uint     leftSm = 0;
  uint     rightSm = 0;
  bool     ready = false;
  /// surovy pocet pri vynulovani
  int32_t  leftOffset = 0;
  int32_t  rightOffset = 0;
  /// pocet pri poslednim vypoctu rychlosti
  int32_t  leftLast = 0;
  int32_t  rightLast = 0;
  uint32_t lastSpeedMs = 0;
  /**
   * @brief Aktualni pocet pulzu z PIO se znamenkem podle smeru montaze.
   * @param sm Stavovy automat PIO.
   * @param invert true = otocit znamenko.
   * @return Pocet pulzu.
   */
  int32_t  readRaw(uint sm, bool invert);
};

/// Globalni objekt tridy Encoders (definovany v Encoders.cpp).
extern Encoders encoders;

}  // namespace hw

#endif // ENCODERS_H
