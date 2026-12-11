#include "RobotEncoders.h"   // trida RobotEncoders
#include "hw/Encoders.h"     // hw::encoders - pocty z tiku (modul robota)

// Pocet pulzu leveho kola z tiku.
long RobotEncoders::left() const {
  return hw::encoders.leftCount;
}

// Pocet pulzu praveho kola z tiku.
long RobotEncoders::right() const {
  return hw::encoders.rightCount;
}

// Draha = pulzy / pulzy na otacku * obvod kola.
long RobotEncoders::leftMm() const {
  return (long)((float)left() * PI * WHEEL_DIAMETER_MM / COUNTS_PER_WHEEL_REV);
}

// Draha = pulzy / pulzy na otacku * obvod kola.
long RobotEncoders::rightMm() const {
  return (long)((float)right() * PI * WHEEL_DIAMETER_MM / COUNTS_PER_WHEEL_REV);
}

// Vynulovani v tiku (modul robota si zapamatuje surove pocty jako novou nulu).
void __not_in_flash_func(RobotEncoders::tick)() {
  if (!resetRequest) return;
  resetRequest = false;
  hw::encoders.reset();
}
