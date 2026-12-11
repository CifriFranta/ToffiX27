#ifndef SENSOR_SCAN_H
#define SENSOR_SCAN_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Cteni 16 cidel desky a proudu motoru na pozadi (od 0.5.5): procesor cteni jen spusti a pozdeji si vezme hotove
 *        hodnoty.
 *
 * ADC bezi sam dokola a stridave prevadi vstup cidel (ADC_AD) a vstup muxu proudu (ADC_MUX), DMA uklada vzorky do pole;
 * adresu multiplexeru (GPIO_B0..B3) prepina PIO (sensor_mux.pio). ADC i PIO maji takt systemove hodiny / 4, takze
 * adresa a prevody drzi fazi. Na kanal 8 prevodu po 2,56 us (4 cidla, 4 proudy): prvni dva kazdeho vstupu se zahodi
 * (ustaleni), dalsi dva se zprumeruji. Mux proudu U6 ma adresu z GPIO_B0/B1, takze pri kanalech cidel s nejnizsimi bity
 * 00 / 01 ukazuje IPROPI1 / IPROPI2 - kazdy proud ma 8 prevodu jako AnalogMux::readMv.
 * Cele cteni asi 328 us. Tik ho spousti na svem konci a hodnoty si vezme na zacatku dalsiho tiku (o tik starsi,
 * bez cekani). Behem cteni patri adresni piny PIO a ADC je ve volnem behu - nic jineho je nesmi pouzit (baterie se cte
 * v tiku, kdy cteni nebezi). Jen core 1 (tik obsluhy). Na cipu; simulator ho nepreklada (ma vlastni nahradu tiku).
 */
class SensorScan {
public:
  /**
   * @brief Pripravi hodiny ADC, PIO a DMA. Volat jednou na core 1 po adcInit().
   * @return false kdyz neni volny stavovy automat PIO nebo kanal DMA (pak se cte procesorem).
   */
  bool begin();

  /**
   * @brief Spusti cteni na pozadi.
   * @return false kdyz modul neni pripraveny (begin selhal).
   */
  bool start();

  /**
   * @brief Pocka na konec cteni a vrati prumery; vrati adresni piny a ADC do bezneho rezimu.
   * @param raw Vystup: 16 hodnot ADC cidel (kanal muxu 0..15).
   * @param currents Vystup: prumer ADC proudu [0] = MUX_IPROPI1, [1] = MUX_IPROPI2 (pro AnalogMux::store).
   * @return false kdyz cteni nedobehlo vcas (hodnoty neplati, cist procesorem).
   */
  bool finish(uint16_t *raw, uint32_t *currents);

  /// pripraveno (begin uspel)
  bool ready = false;
  /// nejdelsi cekani ve finish (us) - diagnostika
  volatile uint32_t waitMaxUs = 0;
  /// pocet cteni, ktera nedobehla vcas
  volatile uint32_t timeouts = 0;
};

/// Globalni objekt tridy SensorScan (definovany v SensorScan.cpp).
extern SensorScan sensorScan;

}  // namespace hw

#endif // SENSOR_SCAN_H
