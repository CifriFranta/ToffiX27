#include "Encoders.h"               // trida Encoders + globalni instance
#include "../ToffiIO.h"               // GPIO_ENC1_A, GPIO_ENC2_A
#include "quadrature_encoder.pio.h" // quadrature_encoder_program, _program_init, _get_count

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

Encoders encoders;

// Program od adresy 0 v bloku PIO, kde je misto; druhou SM ve stejnem bloku.
bool Encoders::init() {
  uint offset;
  if (!pio_claim_free_sm_and_add_program_for_gpio_range(&quadrature_encoder_program, &pio, &leftSm, &offset,
                                                        GPIO_ENC1_A, 4, true)) {
    return false;
  }
  int sm = pio_claim_unused_sm(pio, false);
  if (sm < 0) return false;
  rightSm = (uint)sm;
  quadrature_encoder_program_init(pio, leftSm, GPIO_ENC2_A, 0);   // levy = ENC2 (GP8/GP9)
  quadrature_encoder_program_init(pio, rightSm, GPIO_ENC1_A, 0);  // pravy = ENC1 (GP6/GP7)
  ready = true;
  return true;
}

// Aktualni pocet z PIO se znamenkem podle smeru montaze.
int32_t Encoders::readRaw(uint sm, bool invert) {
  int32_t count = quadrature_encoder_get_count(pio, sm);
  return invert ? -count : count;
}

// Pocty kazdy tik, rychlost kazdych SPEED_PERIOD_MS.
void __not_in_flash_func(Encoders::poll)(uint32_t nowMs) {
  if (!ready) return;
  int32_t left = readRaw(leftSm, LEFT_INVERT) - leftOffset;
  int32_t right = readRaw(rightSm, RIGHT_INVERT) - rightOffset;
  leftCount = left;
  rightCount = right;

  uint32_t elapsed = nowMs - lastSpeedMs;
  if (elapsed >= SPEED_PERIOD_MS) {
    leftSpeed = (left - leftLast) * 1000 / (int32_t)elapsed;
    rightSpeed = (right - rightLast) * 1000 / (int32_t)elapsed;
    leftLast = left;
    rightLast = right;
    lastSpeedMs = nowMs;
  }
}

// Vynulovani: zapamatuje surove pocty jako novou nulu.
void Encoders::reset() {
  if (!ready) return;
  leftOffset = readRaw(leftSm, LEFT_INVERT);
  rightOffset = readRaw(rightSm, RIGHT_INVERT);
  leftCount = rightCount = 0;
  leftLast = rightLast = 0;
}

}  // namespace hw
