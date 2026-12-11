#include "RobotSensors.h"     // trida RobotSensors
#include "hw/LineSensors.h"   // hw::lineSensors - cidla cte tik na core 1 (modul robota)

// Hodnoty cte tik do hw::lineSensors.value (vic = svetlejsi, obracene ADC).

static const uint16_t ADC_MAX = 4095;

// Hodnota cidla 0..1000 (vic = svetlejsi); zatim linearne z celeho rozsahu ADC.
int RobotSensors::read(int index) const {
  if (index < 0 || index >= COUNT) return 0;
  return (int)((uint32_t)hw::lineSensors.value[index] * READ_MAX / ADC_MAX);
}

// Primo nactene ADC (value je obracene ADC).
int RobotSensors::readRaw(int index) const {
  if (index < 0 || index >= COUNT) return 0;
  return ADC_MAX - hw::lineSensors.value[index];
}

// Jen pozadavek - rezim cidel prepne tik.
void RobotSensors::light(bool on) {
  lightWanted = on;
}

// Svetlo sviti v rezimu LIT (a DIFF) modulu robota.
bool RobotSensors::isLightOn() const {
  return hw::lineSensors.mode == hw::LineSensors::Mode::LIT || hw::lineSensors.mode == hw::LineSensors::Mode::DIFF;
}

// Svetlo podle pozadavku (LIT / DARK); poloha cary jako vazeny prumer tmavosti (nejsvetlejsi cidlo = 0),
// cidlo 0 vpravo = +100, cidlo 15 vlevo = -100; bez cary zustava posledni poloha.
void __not_in_flash_func(RobotSensors::tick)() {
  hw::LineSensors::Mode wanted = lightWanted ? hw::LineSensors::Mode::LIT : hw::LineSensors::Mode::DARK;
  if (hw::lineSensors.mode != wanted) hw::lineSensors.setMode(wanted);

  uint16_t lowest = ADC_MAX, highest = 0;
  for (uint8_t k = 0; k < COUNT; k++) {
    uint16_t v = hw::lineSensors.value[k];
    if (v < lowest) lowest = v;
    if (v > highest) highest = v;
  }
  lineSeen = highest - lowest >= LINE_CONTRAST;
  if (!lineSeen) return;

  int32_t weightSum = 0, positionSum = 0;
  for (uint8_t k = 0; k < COUNT; k++) {
    int32_t darkness = highest - hw::lineSensors.value[k];
    int32_t sensorPosition = (15 - 2 * (int32_t)k) * 100 / 15;  // k = 0 -> +100, k = 15 -> -100
    weightSum += darkness;
    positionSum += darkness * sensorPosition;
  }
  if (weightSum > 0) linePosition = (int)(positionSum / weightSum);
}
