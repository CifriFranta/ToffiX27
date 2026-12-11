#ifndef ROBOT_BATTERY_H
#define ROBOT_BATTERY_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Napeti baterie na GPIO_VBAT (ADC2) pres delic 20k/10k. Meri tik obsluhy na core 1 kazdych 100 ms
 *        (modul hw::battery), hodnota je klouzavy prumer za 1 s.
 */
class RobotBattery {
public:
  /**
   * @brief Napeti baterie.
   * @return Napeti ve voltech (2S Li-ion: 6,0 az 8,4 V).
   */
  float voltage() const;

  /**
   * @brief Napeti baterie v milivoltech.
   * @return Napeti v mV.
   */
  int millivolts() const;
};

#endif // ROBOT_BATTERY_H
