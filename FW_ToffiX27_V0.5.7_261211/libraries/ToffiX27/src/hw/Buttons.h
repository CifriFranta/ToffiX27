#ifndef BUTTONS_H
#define BUTTONS_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Tlacitko ENTER (GPIO_ENTER, na GND, interni pull-up) s filtrem zakmitu a rozpoznanim dlouheho stisku.
 *
 * Globalni objekt `hw::buttons` tridy Buttons (vytvari ho knihovna, dalsi se nevytvari). poll() se vola kazdy tik core 1; udalosti (stisk, uvolneni,
 * dlouhy stisk) plati jen v tiku, kdy nastaly. Stav (pressed, heldMs, lastPressMs) smi cist i core 0.
 */
class Buttons {
public:
  /// jak dlouho musi byt stav stabilni
  static constexpr uint32_t DEBOUNCE_MS = 20;
  /// od jake delky je stisk dlouhy
  static constexpr uint32_t LONG_PRESS_MS = 1000;

  /**
   * @brief Precte tlacitko a vyhodnoti udalosti.
   * @param nowMs Aktualni cas v ms (millis()).
   * @note Volat kazdy tik core 1.
   */
  void poll(uint32_t nowMs);

  /// v tomto tiku stisknuto
  bool pressEvent = false;
  /// v tomto tiku uvolneno
  bool releaseEvent = false;
  /// v tomto tiku stisk dosahl LONG_PRESS_MS
  bool longPressEvent = false;

  /// stav po filtru zakmitu
  volatile bool     pressed = false;
  /// jak dlouho je drzeno (0 = uvolneno)
  volatile uint32_t heldMs = 0;
  /// delka posledniho dokonceneho stisku
  volatile uint32_t lastPressMs = 0;

private:
  /// posledni surovy stav
  bool     lastRaw = false;
  /// kdy se surovy stav naposledy zmenil
  uint32_t rawChangeMs = 0;
  /// kdy zacal aktualni stisk
  uint32_t pressStartMs = 0;
  /// dlouhy stisk uz byl ohlasen
  bool     longReported = false;
};

/// Globalni objekt tridy Buttons (definovany v Buttons.cpp).
extern Buttons buttons;

}  // namespace hw

#endif // BUTTONS_H
