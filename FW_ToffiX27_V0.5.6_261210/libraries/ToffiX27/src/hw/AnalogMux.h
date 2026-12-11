#ifndef ANALOG_MUX_H
#define ANALOG_MUX_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Mux U6 (TMUX1204) na GPIO_MUX (ADC1): proudy motoru IPROPI1/IPROPI2 a vstupy AN1/AN2 (CN6).
 *
 * Adresa A0/A1 = GPIO_B0/GPIO_B1, sdilena s muxem desky cidel - B2/B3 se nemeni. Jen core 1.
 * Proudy: IPROPI 1000 uA/A na 1k = 1 V/A, za RC filtrem 10k/100n; hodnota je proud motoru, ne proud z baterie.
 */
class AnalogMux {
public:
  /// perioda mereni proudu; kratsi nez tik, takze se meri kazdy tik kvuli zaznamu
  static constexpr uint32_t PERIOD_MS = 1;
  /// vzorku ADC na jedno mereni
  static constexpr uint8_t  SAMPLES = 8;

  /**
   * @brief Zmeri napeti na vstupu muxu.
   * @param channel MUX_IPROPI1, MUX_IPROPI2, MUX_AN1 nebo MUX_AN2.
   * @return Napeti v mV (0..3300).
   */
  uint32_t readMv(uint8_t channel);

  /**
   * @brief Kazdych PERIOD_MS zmeri proudy obou motoru.
   * @param nowMs Aktualni cas v ms (millis()).
   */
  void poll(uint32_t nowMs);

  /**
   * @brief Prevezme proudy zmerene ctenim na pozadi (hw::sensorScan, od 0.5.5) misto poll().
   * @param ipropi1Adc Prumer hodnot ADC kanalu MUX_IPROPI1 (U2 = pravy motor).
   * @param ipropi2Adc Prumer hodnot ADC kanalu MUX_IPROPI2 (U3 = levy motor).
   */
  void store(uint32_t ipropi1Adc, uint32_t ipropi2Adc);

  /// proud leveho motoru [mA]
  volatile uint32_t leftCurrentMa = 0;
  /// proud praveho motoru [mA]
  volatile uint32_t rightCurrentMa = 0;

private:
  uint32_t lastMs = 0;
};

/// Globalni objekt tridy AnalogMux (definovany v AnalogMux.cpp).
extern AnalogMux analogMux;

}  // namespace hw

#endif // ANALOG_MUX_H
