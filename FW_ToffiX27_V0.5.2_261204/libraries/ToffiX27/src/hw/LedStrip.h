#ifndef LED_STRIP_H
#define LED_STRIP_H

#include <Arduino.h>  // zakladni typy
#include "../ToffiIO.h" // LED_COUNT
#include "hardware/pio.h"  // PIO (typ bloku PIO)

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief WS2812 na desce (WS1-WS8, data GPIO_LED_DIN pres prevodnik Q5) rizene pres PIO.
 *
 * Globalni objekt `hw::ledStrip` tridy LedStrip (vytvari ho knihovna, dalsi se nevytvari). Drzi framebuffer; moduly do nej behem tiku zapisuji
 * a na konci tiku core 1 se zavola show(), ktery cely buffer odvysila.
 *
 * @note init() z core 0 setup() pred uvolnenim core 1; setPixel/clear/fill/show z core 1.
 */
class LedStrip {
public:
  /// Pocet LED.
  static constexpr uint8_t COUNT = LED_COUNT;

  /**
   * @brief Zabere volnou PIO state machine, nahraje program WS2812 a nastavi ji na GPIO_LED_DIN.
   * @return true kdyz se PIO podarilo zabrat.
   */
  bool init();

  /**
   * @brief Nastavi barvu jedne LED ve framebufferu (zobrazi se az pri show()).
   * @param i Index LED 0..COUNT-1 (WS1 = 0), mimo rozsah se ignoruje.
   * @param r Cervena 0..255.
   * @param g Zelena 0..255.
   * @param b Modra 0..255.
   */
  void setPixel(uint8_t i, uint8_t r, uint8_t g, uint8_t b);

  /**
   * @brief Zhasne vsechny LED ve framebufferu.
   */
  void clear();

  /**
   * @brief Nastavi vsechny LED framebufferu na jednu barvu.
   * @param r Cervena 0..255.
   * @param g Zelena 0..255.
   * @param b Modra 0..255.
   */
  void fill(uint8_t r, uint8_t g, uint8_t b);

  /**
   * @brief Odesle framebuffer na LED. Volat na konci tiku core 1.
   * @note Cely buffer se vejde do spojeneho TX FIFO (8 slov), takze neblokuje; mezera mezi tiky
   *       (10 ms) splnuje reset WS2812.
   */
  void show();

private:
  /// framebuffer: GRB (g<<16)|(r<<8)|b
  uint32_t pixels[COUNT] = {0};
  /// zabrany blok PIO
  PIO      pio = nullptr;
  /// zabrana state machine
  uint     sm = 0;
  /// true po uspesnem init()
  bool     ready = false;
};

/// Globalni objekt tridy LedStrip (definovany v LedStrip.cpp).
extern LedStrip ledStrip;

}  // namespace hw

#endif // LED_STRIP_H
