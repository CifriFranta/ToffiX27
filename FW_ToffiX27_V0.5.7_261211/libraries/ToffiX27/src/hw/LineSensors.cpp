#include "LineSensors.h"  // trida LineSensors + globalni instance
#include "../ToffiIO.h"  // GPIO_B0..B3, ADC_AD, GPIO_ON
#include "Adc.h"         // adcRead - ADC primo (odchylka 2)

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

LineSensors lineSensors;

static const uint32_t SETTLE_US = 5;   ///< ustaleni po prepnuti muxu (kondenzator kanalu je pred muxem)
static const uint8_t  SAMPLES = 2;     ///< vzorku ADC na cidlo
static const uint16_t ADC_MAX = 4095;

// Rozsviti nebo zhasne osvetleni cidel.
void LineSensors::setLed(bool on) {
  ledOn = on;
  digitalWrite(GPIO_ON, on ? HIGH : LOW);
}

// Novy rezim; osvetleni pro prvni mereni.
void LineSensors::setMode(Mode newMode) {
  mode = newMode;
  setLed(newMode == Mode::LIT || newMode == Mode::DIFF);
}

// Precte vsech 16 kanalu muxu do pole.
void LineSensors::readAll(uint16_t *target) {
  for (uint8_t k = 0; k < COUNT; k++) {
    digitalWrite(GPIO_B0, (k & 1) ? HIGH : LOW);
    digitalWrite(GPIO_B1, (k & 2) ? HIGH : LOW);
    digitalWrite(GPIO_B2, (k & 4) ? HIGH : LOW);
    digitalWrite(GPIO_B3, (k & 8) ? HIGH : LOW);
    delayMicroseconds(SETTLE_US);
    uint32_t sum = 0;
    for (uint8_t i = 0; i < SAMPLES; i++) sum += adcRead(ADC_AD);  // odchylka 2: ADC primo, ne analogRead
    target[k] = (uint16_t)(sum / SAMPLES);
  }
}

// Mereni podle rezimu (cteni procesorem; na cipu se pouziva cteni na pozadi hw::sensorScan a store()).
void LineSensors::poll() {
  if (mode == Mode::OFF) {
    return;
  }
  uint16_t raw[COUNT];
  readAll(raw);
  store(raw);
}

// Hodnoty podle rezimu; v DIFF se osvetleni na konci tiku prepne pro dalsi mereni.
void __not_in_flash_func(LineSensors::store)(const uint16_t *raw) {
  switch (mode) {
    case Mode::OFF:
      return;
    case Mode::LIT:
      for (uint8_t k = 0; k < COUNT; k++) {
        lit[k] = raw[k];
        value[k] = ADC_MAX - raw[k];
      }
      return;
    case Mode::DARK:
      for (uint8_t k = 0; k < COUNT; k++) {
        dark[k] = raw[k];
        value[k] = ADC_MAX - raw[k];
      }
      return;
    case Mode::DIFF:
      for (uint8_t k = 0; k < COUNT; k++) {
        if (ledOn) {
          lit[k] = raw[k];
        } else {
          dark[k] = raw[k];
        }
        value[k] = dark[k] > lit[k] ? dark[k] - lit[k] : 0;
      }
      setLed(!ledOn);
      return;
  }
}

}  // namespace hw
