#ifndef ROBOT_LEDS_H
#define ROBOT_LEDS_H

#include <Arduino.h>       // zakladni typy
#include "ToffiIO.h"       // LED_COUNT

/**
 * @brief Osm barevnych LED WS2812 na desce (WS1-WS8). Na LED posila jen tik obsluhy na core 1 (modul hw::ledStrip).
 *
 * Metody se jmenuji stejne jako v knihovne Adafruit_NeoPixel.
 * Barvy se nastavuji do pameti (setPixelColor, fill, clear) a show() je preda tiku, ktery je v dalsim tiku (do 2 ms) posle.
 * Kdyz program nebezi, ukazuji LED cislo zvoleneho programu (posledni LED navic stav WiFi) a show() programu se neprojevi;
 * po spusteni LED patri programu. LED se posilaji jen pri zmene, ne v kazdem tiku.
 */
class RobotLeds {
public:
  /**
   * @brief Nastavi barvu jedne LED (rozsviti se az po show()).
   * @param n Cislo LED 0..7 (WS1 = 0), mimo rozsah se ignoruje.
   * @param r Cervena 0..255.
   * @param g Zelena 0..255.
   * @param b Modra 0..255.
   */
  void setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b);

  /**
   * @brief Nastavi barvu jedne LED jednim cislem (rozsviti se az po show()).
   * @param n Cislo LED 0..7 (WS1 = 0), mimo rozsah se ignoruje.
   * @param c Barva 0xRRGGBB, napr. RED nebo Color(255, 120, 0).
   */
  void setPixelColor(uint16_t n, uint32_t c);

  /**
   * @brief Nastavi vsechny LED na jednu barvu (rozsviti se az po show()).
   * @param c Barva 0xRRGGBB, napr. GREEN; bez parametru zhasne.
   */
  void fill(uint32_t c = 0);

  /** @brief Zhasne vsechny LED (projevi se az po show()). */
  void clear();

  /** @brief Preda nastavene barvy tiku, ktery je posle na LED (jen kdyz LED patri programu). */
  void show();

  /**
   * @brief Nastavi jas LED programu (projevi se az po show()); cislo programu a ukazatel WiFi nemeni.
   * @param b Jas 0..255 (0 = zhasnuto, 255 = plny jas, vychozi 40 - plny jas oslnuje).
   */
  void setBrightness(uint8_t b);

  /**
   * @brief Nastaveny jas LED programu.
   * @return Jas 0..255.
   */
  uint8_t getBrightness() const;

  /**
   * @brief Barva LED nastavena programem (bez jasu, nemusi jeste svitit).
   * @param n Cislo LED 0..7.
   * @return Barva 0xRRGGBB (mimo rozsah 0).
   */
  uint32_t getPixelColor(uint16_t n) const;

  /**
   * @brief Slozi barvu z cervene, zelene a modre do jednoho cisla.
   * @param r Cervena 0..255.
   * @param g Zelena 0..255.
   * @param b Modra 0..255.
   * @return Barva 0xRRGGBB.
   */
  static uint32_t Color(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  }

  /**
   * @brief Barva LED tak, jak byla naposledy poslana na LED (i cislo programu). Vola knihovna pro stranku.
   * @param n Cislo LED 0..7.
   * @return Barva 0xRRGGBB (mimo rozsah 0).
   */
  uint32_t shown(uint16_t n) const;

  /**
   * @brief Preda LED programu, nebo je vezme knihovne a ukaze cislo programu (posle tik). Vola knihovna.
   * @param programOwns true = LED ridi program (bezi), false = knihovna ukazuje cislo programu.
   * @param programNumber Cislo programu = pocet rozsvicenych LED (pri programOwns se nepouzije).
   */
  void handOver(bool programOwns, int programNumber);

  /**
   * @brief Rozsviti vsechny LED jednou barvou, jen kdyz LED patri knihovne (program nebezi). Vola knihovna (tik).
   * @param red Cervena 0..255.
   * @param green Zelena 0..255.
   * @param blue Modra 0..255.
   */
  void showSignal(uint8_t red, uint8_t green, uint8_t blue);

  /**
   * @brief Rozsviti LED first..last jednou barvou, ostatni zhasne - jen kdyz LED patri knihovne. Vola knihovna (tik, signaly).
   * @param first Prvni rozsvicena LED 0..7.
   * @param last Posledni rozsvicena LED 0..7.
   * @param red Cervena 0..255.
   * @param green Zelena 0..255.
   * @param blue Modra 0..255.
   */
  void showSignalRange(uint8_t first, uint8_t last, uint8_t red, uint8_t green, uint8_t blue);

  /**
   * @brief Test LED: rozsviti jednu LED barvou, ostatni zhasne - jen kdyz LED patri knihovne. Vola tik (test hardwaru).
   * @param index Cislo LED 0..7.
   * @param red Cervena 0..255.
   * @param green Zelena 0..255.
   * @param blue Modra 0..255.
   */
  void showOne(uint8_t index, uint8_t red, uint8_t green, uint8_t blue);

  /**
   * @brief Ukazatel WiFi na posledni LED (LED 8), kdyz LED patri knihovne (program nebezi). Vola knihovna (core 0).
   * @param on true = rozsvitit (slabe modra), false = zhasnout; u programu 8 sviti LED 8 oranzove a ukazatel se neukazuje.
   * @note Jen ulozi stav; behem signalu se neukaze (signal neprepisuje), ukaze se po navratu na cislo programu.
   */
  void setWifiIndicator(bool on);

  /** @brief Posle LED, kdyz je co poslat (show() programu, zmena cisla programu, signalu nebo WiFi). Vola tik na core 1. */
  void tick();

private:
  /// pocet LED
  static constexpr uint8_t COUNT = LED_COUNT;
  /// barva LED pri ukazovani cisla programu, GRB
  static constexpr uint32_t PROGRAM_COLOR = 0x081800;  // slabe oranzova (R 24, G 8)
  /// barva ukazatele WiFi na posledni LED, GRB
  static constexpr uint32_t WIFI_COLOR = 0x000008;     // slabe modra (B 8)

  /// barvy nastavene programem, 0xRRGGBB bez jasu (pise program)
  uint32_t pixels[COUNT] = {0};
  /// jas LED programu 0..255 (pise program)
  uint8_t brightness = 40;
  /// barvy predane show(), 0xRRGGBB bez jasu (pise program, cte tik)
  uint32_t pendingPixels[COUNT] = {0};
  /// jas predany show()
  uint8_t pendingBrightness = 40;
  /// program zavolal show() a tik barvy jeste neposlal (nastavi se az po zapisu barev)
  volatile bool showRequest = false;

  /// LED ridi program
  volatile bool programOwnsLeds = false;
  /// cislo programu, ktere knihovna ukazuje
  volatile int shownProgram = 1;
  /// ukazatel WiFi sviti (pise core 0)
  volatile bool wifiIndicatorOn = false;
  /// knihovna prave ukazuje signal - ukazatel WiFi ho neprepisuje
  volatile bool signalShown = false;
  /// barvy signalu nebo testu, GRB
  volatile uint32_t signalColors[COUNT] = {0};
  /// knihovna ma co poslat (cislo programu, signal, WiFi)
  volatile bool libraryDirty = true;

  /// barvy naposledy odeslane, GRB (pise tik, cte stranka na core 0)
  volatile uint32_t sent[COUNT] = {0};

  /** @brief Zkopiruje barvy a jas programu pro tik a nastavi pozadavek na odeslani. */
  void requestShow();

  /**
   * @brief Posle barvy GRB na LED pres hw::ledStrip. Jen tik.
   * @param colors Barvy GRB, COUNT polozek.
   */
  void send(const uint32_t *colors);
};

// Pojmenovane barvy 0xRRGGBB pro setPixelColor a fill (plny jas, ztlumit pres setBrightness).
constexpr uint32_t BLACK  = 0x000000;  ///< zhasnuto
constexpr uint32_t RED    = 0xFF0000;  ///< cervena
constexpr uint32_t GREEN  = 0x00FF00;  ///< zelena
constexpr uint32_t BLUE   = 0x0000FF;  ///< modra
constexpr uint32_t YELLOW = 0xFFC000;  ///< zluta
constexpr uint32_t ORANGE = 0xFF5000;  ///< oranzova
constexpr uint32_t PURPLE = 0xA000FF;  ///< fialova
constexpr uint32_t CYAN   = 0x00FFFF;  ///< tyrkysova
constexpr uint32_t PINK   = 0xFF2060;  ///< ruzova
constexpr uint32_t WHITE  = 0xFFFFFF;  ///< bila

#endif // ROBOT_LEDS_H
