#ifndef ROBOT_MOTORS_H
#define ROBOT_MOTORS_H

#include <Arduino.h>  // zakladni typy

class RobotAudio;

/**
 * @brief Dva motory pres DRV8876 v rezimu PH/EN: smer na PH, hardwarove PWM 20 kHz na EN.
 *
 * Na hardware saha jen tik obsluhy na core 1 (modul hw::motors): pwr() vykon jen ulozi a tik ho do 2 ms provede.
 * Drivery se probudi samy pri prvnim nenulovem vykonu a usnou samy, kdyz oba motory stoji
 * dele nez SLEEP_DELAY_MS. Levy motor = U3 (GP4/GP5), pravy = U2 (GP2/GP3).
 * Motory umi i pipat a hrat zvuk (Robot.tone, Robot.playSound - RobotAudio); nenulovy vykon ton ukonci, zvuk ne.
 */
class RobotMotors {
public:
  /// po zastaveni obou motoru se drivery uspi az po teto dobe (motory brzdi), jako hw::Motors::SLEEP_DELAY_MS
  static constexpr uint32_t SLEEP_DELAY_MS = 500;

  /**
   * @brief Nastavi vykon obou motoru (provede tik do 2 ms).
   * @param pwrL Levy motor -100..100 % (kladne = vpred, mimo rozsah se omezi).
   * @param pwrR Pravy motor -100..100 % (kladne = vpred, mimo rozsah se omezi).
   * @note Nenulovy vykon ukonci ton (Robot.tone), pwr(0, 0) a stop() ne. Nahrany zvuk neukonci - pricita se k vykonu.
   */
  void pwr(int pwrL, int pwrR);

  /** @brief Zastavi oba motory brzdou (totez co pwr(0, 0)). */
  void stop();

  /**
   * @brief Nastaveny vykon leveho motoru.
   * @return Vykon -100..100 %.
   */
  int left() const { return leftPercent; }

  /**
   * @brief Nastaveny vykon praveho motoru.
   * @return Vykon -100..100 %.
   */
  int right() const { return rightPercent; }

  /**
   * @brief Proud leveho motoru.
   * @return Proud v mA.
   */
  int leftCurrent() const;

  /**
   * @brief Proud praveho motoru.
   * @return Proud v mA.
   */
  int rightCurrent() const;

  /**
   * @brief Provede pozadovany vykon pres hw::motors: pri nenulovem probudi drivery (pres nekolik tiku) a nastavi vykon,
   *        pri nulovem zabrzdi a drivery uspi az po SLEEP_DELAY_MS. Kdyz hraje ton nebo zvuk, na piny nesaha
   *        (pise je preruseni zvuku); nenulovy vykon ton ukonci. Vola tik obsluhy na core 1 po RobotAudio::tick().
   * @param audio Tony a zvuk.
   */
  void tick(RobotAudio &audio);

private:
  /// pozadovany vykon (levy << 8) | pravy jako bajty se znamenkem - jedno slovo, tik nikdy nevidi napul novy povel
  volatile uint32_t request = 0;
  /// nastaveny vykon leveho motoru (pro left())
  volatile int8_t leftPercent = 0;
  /// nastaveny vykon praveho motoru (pro right())
  volatile int8_t rightPercent = 0;
  /// povel, ktery tik naposledy poslal do hw::motors (NOT_APPLIED = je potreba poslat znovu)
  uint32_t appliedRequest = 0;
  /// motory jedou, probouzeji se nebo hral zvuk - pri nule je potreba zabrzdit a uspat
  bool driveActive = false;
  /// appliedRequest: povel se musi poslat znovu (po probuzeni driveru nebo po zvuku)
  static constexpr uint32_t NOT_APPLIED = 0xFFFFFFFF;
};

#endif // ROBOT_MOTORS_H
