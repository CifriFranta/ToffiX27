#ifndef ROBOT_SOUND_H
#define ROBOT_SOUND_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Nahrany zvuk pro Robot.playSound(): vzorky mono 8 bitu se znamenkem (-127..127) a jejich rychlost.
 *        Zvuky jsou v Sound.h ve sketchi.
 */
struct Sound {
  /// nazev pro vypis
  const char *name;
  /// vzorky -127..127
  const int8_t *samples;
  /// pocet vzorku
  uint32_t count;
  /// vzorku za sekundu
  uint16_t sampleRate;
};

#endif // ROBOT_SOUND_H
