#include "Battery.h"  // trida Battery + globalni instance
#include "../ToffiIO.h"  // ADC_VBAT, VBAT_DIVIDER
#include "Adc.h"         // adcRead - ADC primo (odchylka 2)

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

Battery battery;

static const uint32_t ADC_REFERENCE_MV = 3300;  ///< reference ADC Pico (3V3)
static const uint32_t ADC_MAX = 4095;           ///< 12 bitu

// ADC zapina adcInit() a cte vzdy 12 bitu (odchylka 2 - analogReadResolution plati jen pro analogRead).
void Battery::init() {
}

// Mereni kazdych PERIOD_MS: prumer SAMPLES vzorku, klouzavy prumer AVERAGE_COUNT mereni.
void __not_in_flash_func(Battery::poll)(uint32_t nowMs) {
  if (nowMs - lastMs < PERIOD_MS) return;
  lastMs = nowMs;

  uint32_t sum = 0;
  for (uint8_t i = 0; i < SAMPLES; i++) sum += adcRead(ADC_VBAT);  // odchylka 2: ADC primo, ne analogRead
  history[historyNext] = (uint16_t)(sum / SAMPLES);
  historyNext = (historyNext + 1) % AVERAGE_COUNT;
  if (historyCount < AVERAGE_COUNT) historyCount++;

  uint32_t total = 0;
  for (uint8_t i = 0; i < historyCount; i++) total += history[i];
  raw = (uint16_t)(total / historyCount);
  pinMv = raw * ADC_REFERENCE_MV / ADC_MAX;
  voltageMv = pinMv * VBAT_DIVIDER;

  if (voltageMv >= CONNECTED_MIN_MV && historyCount == AVERAGE_COUNT) {
    if (minMv == 0 || voltageMv < minMv) minMv = voltageMv;
    if (voltageMv > maxMv) maxMv = voltageMv;
  }
}

// Vynuluje nejnizsi a nejvyssi napeti.
void Battery::resetMinMax() {
  minMv = 0;
  maxMv = 0;
}

}  // namespace hw
