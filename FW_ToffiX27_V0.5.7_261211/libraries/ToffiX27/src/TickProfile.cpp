#include "TickProfile.h"  // verejne API tohoto modulu

volatile uint32_t tickPartMaxUs[TP_COUNT] = {0};
volatile uint32_t audioIsrMaxUs = 0;
volatile uint32_t audioIsrTickUs = 0;
volatile uint32_t audioIsrTickMaxUs = 0;
volatile uint32_t audioAddMaxUs = 0;
volatile uint32_t audioCancelMaxUs = 0;

// Vynuluje maxima (jen core 1).
void tickProfileReset() {
  for (uint8_t i = 0; i < TP_COUNT; i++) tickPartMaxUs[i] = 0;
  audioIsrMaxUs = 0;
  audioIsrTickMaxUs = 0;
  audioAddMaxUs = 0;
  audioCancelMaxUs = 0;
}
