#include "RobotButton.h"  // trida RobotButton
#include "hw/Buttons.h"   // hw::buttons - tlacitko z tiku (modul robota)

// Stav po filtru zakmitu z tiku.
bool RobotButton::pressed() const {
  return hw::buttons.pressed;
}

// Novy stisk od posledniho dotazu; pocitadlo misto priznaku, aby se zadny stisk neztratil.
bool RobotButton::wasPressed() {
  uint32_t count = pressCount;
  if (count == seenCount) return false;
  seenCount = count;
  return true;
}

// Udalosti modulu robota: stisk, pusteni (podle delky kratke / dlouhe) a dosazeni dlouheho stisku.
void __not_in_flash_func(RobotButton::tick)() {
  pressEvent = hw::buttons.pressEvent;
  bool released = hw::buttons.releaseEvent;
  shortReleaseEvent = released && hw::buttons.lastPressMs < LONG_PRESS_MS;
  longReleaseEvent = released && hw::buttons.lastPressMs >= LONG_PRESS_MS;
  longHoldEvent = hw::buttons.longPressEvent;
  if (pressEvent) pressCount = pressCount + 1;
}
