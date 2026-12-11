#ifndef HW_ADC_H
#define HW_ADC_H

#include <Arduino.h>  // uint16_t

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

// ADC primo pres Pico SDK (adc_select_input / adc_read) misto analogRead(): analogRead() v jadru Philhower
// pouziva zamek (CoreMutex), ktery v preruseni tiku nesmi byt. ADC patri jen tiku na core 1 (odchylka 2 od robota).

/**
 * @brief Zapne ADC a nastavi piny GPIO_AD, GPIO_MUX a GPIO_VBAT jako analogove vstupy.
 * @note Volat jednou z core 1 pred spustenim tiku.
 */
void adcInit();

/**
 * @brief Jedno mereni ADC (12 bitu).
 * @param input Vstup ADC (ADC_AD, ADC_MUX, ADC_VBAT z ToffiIO.h).
 * @return Hodnota 0..4095.
 * @note Jen z tiku na core 1.
 */
uint16_t adcRead(uint8_t input);

}  // namespace hw

#endif // HW_ADC_H
