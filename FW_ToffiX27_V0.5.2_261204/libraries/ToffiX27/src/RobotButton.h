#ifndef ROBOT_BUTTON_H
#define ROBOT_BUTTON_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Tlacitko ENTER s filtrem zakmitu. Cte ho tik obsluhy na core 1 kazde 2 ms (modul hw::buttons).
 *
 * Tlacitko zaroven ovlada program (viz Robot): kratky stisk prepne cislo programu, dlouhy stisk po pusteni
 * program spusti, stisk za behu ho zastavi.
 */
class RobotButton {
public:
  /// od jake delky je stisk dlouhy (jako hw::Buttons::LONG_PRESS_MS)
  static constexpr uint32_t LONG_PRESS_MS = 1000;

  /**
   * @brief Je tlacitko prave stisknute?
   * @return true = stisknute.
   */
  bool pressed() const;

  /**
   * @brief Bylo tlacitko od posledniho volani stisknuto?
   * @return true jednou za kazdy stisk.
   */
  bool wasPressed();

  /** @brief Prevezme udalosti z hw::buttons a pocita stisky. Vola tik obsluhy na core 1 po hw::buttons.poll(). */
  void tick();

  /// v tomto tiku stisknuto (jen pro tik)
  bool pressEvent = false;
  /// v tomto tiku uvolneno po kratkem stisku (jen pro tik)
  bool shortReleaseEvent = false;
  /// v tomto tiku uvolneno po dlouhem stisku (jen pro tik)
  bool longReleaseEvent = false;
  /// v tomto tiku drzeni dosahlo LONG_PRESS_MS, tlacitko je jeste stisknute (jen pro tik)
  bool longHoldEvent = false;

private:
  /// pocet stisku od zapnuti (zvysuje tik)
  volatile uint32_t pressCount = 0;
  /// pocet stisku, ktere uz program videl
  uint32_t seenCount = 0;
};

#endif // ROBOT_BUTTON_H
