#include "AnalogMux.h"  // trida AnalogMux + globalni instance
#include "../ToffiIO.h"  // GPIO_B0, GPIO_B1, ADC_MUX, MUX_*
#include "Adc.h"         // adcRead - ADC primo (odchylka 2)

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

AnalogMux analogMux;

static const uint32_t ADC_REFERENCE_MV = 3300;  ///< reference ADC Pico (3V3)
static const uint32_t ADC_MAX = 4095;           ///< 12 bitu
static const uint32_t SETTLE_US = 5;            ///< ustaleni po prepnuti (filtr je pred muxem, ADC vidi rovnou kondenzator)

// Nastavi adresu B1 B0 a zmeri prumer SAMPLES vzorku.
uint32_t AnalogMux::readMv(uint8_t channel) {
  digitalWrite(GPIO_B0, (channel & 1) ? HIGH : LOW);
  digitalWrite(GPIO_B1, (channel & 2) ? HIGH : LOW);
  delayMicroseconds(SETTLE_US);
  uint32_t sum = 0;
  for (uint8_t i = 0; i < SAMPLES; i++) sum += adcRead(ADC_MUX);  // odchylka 2: ADC primo, ne analogRead
  return sum / SAMPLES * ADC_REFERENCE_MV / ADC_MAX;
}

// Proudy motoru: 1 mV na IPROPI = 1 mA.
void AnalogMux::poll(uint32_t nowMs) {
  if (nowMs - lastMs < PERIOD_MS) return;
  lastMs = nowMs;
  leftCurrentMa = readMv(MUX_IPROPI2);   // U3 = levy motor
  rightCurrentMa = readMv(MUX_IPROPI1);  // U2 = pravy motor
}

// Proudy ze cteni na pozadi: stejny prepocet jako readMv (1 mV na IPROPI = 1 mA).
void __not_in_flash_func(AnalogMux::store)(uint32_t ipropi1Adc, uint32_t ipropi2Adc) {
  leftCurrentMa = ipropi2Adc * ADC_REFERENCE_MV / ADC_MAX;    // U3 = levy motor
  rightCurrentMa = ipropi1Adc * ADC_REFERENCE_MV / ADC_MAX;   // U2 = pravy motor
}

}  // namespace hw
