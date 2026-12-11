#include "Motors.h"            // trida Motors + globalni instance
#include "../ToffiIO.h"          // GPIO_PH1, GPIO_EN1, GPIO_PH2, GPIO_EN2, GPIO_SLEEP, GPIO_PMODE
#include "hardware/pwm.h"      // pwm_gpio_to_slice_num, pwm_set_wrap, pwm_set_gpio_level
#include "hardware/clocks.h"   // clock_get_hz - kmitocet systemovych hodin

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

Motors motors;

/**
 * @brief Nastavi PWM slice pro EN pin: 20 kHz, strida 0.
 * @param enGpio Pin EN driveru.
 * @param wrap Hodnota citace PWM pro 100 %.
 */
static void setupPwm(uint8_t enGpio, uint32_t wrap) {
  uint slice = pwm_gpio_to_slice_num(enGpio);
  pwm_set_clkdiv(slice, 1.0f);
  pwm_set_wrap(slice, wrap);
  pwm_set_gpio_level(enGpio, 0);
  pwm_set_enabled(slice, true);
  gpio_set_function(enGpio, GPIO_FUNC_PWM);
}

// PWM na EN pinech se stridou 0; PH a SLEEP/PMODE uz nastavil boardInit() jako vystupy v 0.
void Motors::init() {
  pwmWrap = clock_get_hz(clk_sys) / PWM_FREQUENCY_HZ - 1;
  setupPwm(GPIO_EN1, pwmWrap);
  setupPwm(GPIO_EN2, pwmWrap);
}

// Uspat -> PMODE = 0 (PH/EN) -> probudit; PMODE se zachyti pri probuzeni. Kdyz drivery jeste neusnuly, jen zrusi uspani.
// Odchylka 3: tady jen uspat, zbytek v poll() po >= 1 ms (robot: delayMicroseconds(1000) dvakrat).
void Motors::enable() {
  stop();
  if (enabled && sleepPending) {
    sleepPending = false;
    return;
  }
  if (wakeStep != WakeStep::NONE) return;  // probuzeni uz bezi
  digitalWrite(GPIO_SLEEP, LOW);
  enabled = false;
  wakeStep = WakeStep::SLEEPING;
  wakeStepAtUs = time_us_32() + 1000;      // tSLEEP max. 1 ms
}

// Zastavit brzdou; uspani az za SLEEP_DELAY_MS. Rozbehnute probuzeni se zrusi a drivery zustanou uspane.
void Motors::disable() {
  stop();
  if (wakeStep != WakeStep::NONE) {
    wakeStep = WakeStep::NONE;
    digitalWrite(GPIO_SLEEP, LOW);
    return;
  }
  if (!enabled) return;
  sleepPending = true;
  sleepAtMs = millis() + SLEEP_DELAY_MS;
}

// Kroky probuzeni (po >= 1 ms) a uspani driveru po uplynuti doby od disable().
void __not_in_flash_func(Motors::poll)(uint32_t nowMs) {
  if (wakeStep != WakeStep::NONE && (int32_t)(time_us_32() - wakeStepAtUs) >= 0) {
    if (wakeStep == WakeStep::SLEEPING) {
      digitalWrite(GPIO_PMODE, LOW);
      delayMicroseconds(10);
      digitalWrite(GPIO_SLEEP, HIGH);
      wakeStep = WakeStep::WAKING;
      wakeStepAtUs = time_us_32() + 1000;  // tWAKE max. 1 ms
    } else {
      wakeStep = WakeStep::NONE;
      enabled = true;
    }
  }
  if (!sleepPending || (int32_t)(nowMs - sleepAtMs) < 0) return;
  sleepPending = false;
  digitalWrite(GPIO_SLEEP, LOW);
  enabled = false;
}

// Smer na PH, strida na EN; invert otoci smer motoru.
void Motors::apply(uint8_t phGpio, uint8_t enGpio, int8_t percent, bool invert) {
  if (percent > 100) percent = 100;
  if (percent < -100) percent = -100;
  bool forward = (percent >= 0) != invert;
  digitalWrite(phGpio, forward ? HIGH : LOW);
  uint32_t magnitude = percent >= 0 ? percent : -percent;
  pwm_set_gpio_level(enGpio, (uint16_t)((pwmWrap + 1) * magnitude / 100));
}

// Nastavi vykon obou motoru.
void Motors::set(int8_t left, int8_t right) {
  if (!enabled) return;
  sleepPending = false;  // novy povel rusi odlozene uspani
  apply(GPIO_PH2, GPIO_EN2, left, LEFT_INVERT);    // U3 = levy motor
  apply(GPIO_PH1, GPIO_EN1, right, RIGHT_INVERT);  // U2 = pravy motor
  leftPercent = left;
  rightPercent = right;
}

// Brzda: EN = 0 (PH/EN: nizka strana sepnuta).
void Motors::stop() {
  pwm_set_gpio_level(GPIO_EN1, 0);
  pwm_set_gpio_level(GPIO_EN2, 0);
  leftPercent = 0;
  rightPercent = 0;
}

}  // namespace hw
