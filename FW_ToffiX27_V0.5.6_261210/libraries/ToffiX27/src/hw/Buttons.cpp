#include "Buttons.h"  // trida Buttons + globalni instance
#include "../ToffiIO.h" // GPIO_ENTER

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

Buttons buttons;

// Filtr zakmitu: novy stav se prijme, az je surovy stav DEBOUNCE_MS beze zmeny.
void __not_in_flash_func(Buttons::poll)(uint32_t nowMs) {
  pressEvent = false;
  releaseEvent = false;
  longPressEvent = false;

  bool raw = digitalRead(GPIO_ENTER) == LOW;  // stisk spina na GND
  if (raw != lastRaw) {
    lastRaw = raw;
    rawChangeMs = nowMs;
  }

  if (raw != pressed && nowMs - rawChangeMs >= DEBOUNCE_MS) {
    pressed = raw;
    if (raw) {
      pressStartMs = nowMs;
      longReported = false;
      pressEvent = true;
    } else {
      lastPressMs = nowMs - pressStartMs;
      releaseEvent = true;
    }
  }

  heldMs = pressed ? nowMs - pressStartMs : 0;
  if (pressed && !longReported && heldMs >= LONG_PRESS_MS) {
    longReported = true;
    longPressEvent = true;
  }
}

}  // namespace hw
