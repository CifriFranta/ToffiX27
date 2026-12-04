#include "LedStrip.h"       // trida LedStrip + globalni instance
#include "ws2812.pio.h"     // ws2812_program, ws2812_program_init
#include "hardware/pio.h"   // pio_claim_free_sm_and_add_program_for_gpio_range, pio_sm_put_blocking

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

LedStrip ledStrip;

// Zabere volny blok PIO a SM (WiFi cip Pico W jeden PIO pouziva) a spusti program WS2812 na GPIO_LED_DIN.
bool LedStrip::init() {
  uint offset;
  if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &sm, &offset, GPIO_LED_DIN, 1, true)) {
    return false;
  }
  ws2812_program_init(pio, sm, offset, GPIO_LED_DIN, 800000.0f, false);
  clear();
  ready = true;
  return true;
}

// Ulozi barvu LED do framebufferu.
void LedStrip::setPixel(uint8_t i, uint8_t r, uint8_t g, uint8_t b) {
  if (i >= COUNT) return;
  pixels[i] = ((uint32_t)g << 16) | ((uint32_t)r << 8) | (uint32_t)b;
}

// Zhasne vsechny LED ve framebufferu.
void LedStrip::clear() {
  for (uint8_t i = 0; i < COUNT; i++) pixels[i] = 0;
}

// Nastavi vsechny LED na jednu barvu.
void LedStrip::fill(uint8_t r, uint8_t g, uint8_t b) {
  for (uint8_t i = 0; i < COUNT; i++) setPixel(i, r, g, b);
}

// Odesle framebuffer do PIO (24 bit GRB v hornich bitech slova).
void LedStrip::show() {
  if (!ready) return;
  for (uint8_t i = 0; i < COUNT; i++) {
    pio_sm_put_blocking(pio, sm, pixels[i] << 8u);
  }
}

}  // namespace hw
