#include "RobotBattery.h"  // trida RobotBattery
#include "hw/Battery.h"    // hw::battery - napeti z tiku (modul robota)

// Napeti ve voltech z tiku.
float RobotBattery::voltage() const {
  return hw::battery.voltageMv / 1000.0f;
}

// Napeti v mV z tiku.
int RobotBattery::millivolts() const {
  return (int)hw::battery.voltageMv;
}
