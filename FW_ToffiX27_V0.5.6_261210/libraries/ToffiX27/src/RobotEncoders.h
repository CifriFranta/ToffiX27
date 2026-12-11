#ifndef ROBOT_ENCODERS_H
#define ROBOT_ENCODERS_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Enkodery obou kol citane v PIO (4 hrany na pulz). Pocty cte tik obsluhy na core 1 kazde 2 ms (modul hw::encoders).
 *
 * Jizda vpred = kladne pocty. Levy = ENC2 (GP8/GP9), pravy = ENC1 (GP6/GP7).
 */
class RobotEncoders {
public:
  /// pulzu na otacku kola - zmereno 10 otackami rukou
  static constexpr uint32_t COUNTS_PER_WHEEL_REV = 817;
  /// prumer kola (Pololu 42 mm)
  static constexpr uint32_t WHEEL_DIAMETER_MM = 42;

  /**
   * @brief Pulzy leveho kola od zapnuti nebo od reset().
   * @return Pocet pulzu (vpred = kladne).
   */
  long left() const;

  /**
   * @brief Pulzy praveho kola od zapnuti nebo od reset().
   * @return Pocet pulzu (vpred = kladne).
   */
  long right() const;

  /**
   * @brief Ujeta draha leveho kola od zapnuti nebo od reset().
   * @return Draha v mm (vpred = kladne).
   */
  long leftMm() const;

  /**
   * @brief Ujeta draha praveho kola od zapnuti nebo od reset().
   * @return Draha v mm (vpred = kladne).
   */
  long rightMm() const;

  /** @brief Vynuluje pocty obou kol (provede tik, projevi se do 2 ms). */
  void reset() { resetRequest = true; }

  /** @brief Vyridi pozadavek na vynulovani. Vola tik obsluhy na core 1 po hw::encoders.poll(). */
  void tick();

private:
  /// pozadavek na vynulovani z programu
  volatile bool resetRequest = false;
};

#endif // ROBOT_ENCODERS_H
