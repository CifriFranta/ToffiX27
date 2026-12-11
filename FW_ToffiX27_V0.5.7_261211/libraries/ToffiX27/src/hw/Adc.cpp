#include "Adc.h"            // verejne API tohoto modulu
#include "../ToffiIO.h"     // GPIO_AD, GPIO_MUX, GPIO_VBAT
#include "hardware/adc.h"   // adc_init, adc_gpio_init, adc_select_input, adc_read

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

// ADC a tri analogove piny (deska cidel, mux U6, baterie).
void adcInit() {
  adc_init();
  adc_gpio_init(GPIO_AD);
  adc_gpio_init(GPIO_MUX);
  adc_gpio_init(GPIO_VBAT);
}

// Vyber vstupu a jedno mereni.
uint16_t adcRead(uint8_t input) {
  adc_select_input(input);
  return adc_read();
}

}  // namespace hw
