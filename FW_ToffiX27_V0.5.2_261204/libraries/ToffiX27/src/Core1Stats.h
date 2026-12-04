#ifndef CORE1_STATS_H
#define CORE1_STATS_H

#include <Arduino.h>  // uint32_t

/** @brief Statistika ridici smycky core 1. Zapisuje jen core 1, core 0 jen cte. */
struct Core1Stats {
  /// pocet tiku od vynulovani
  volatile uint32_t ticks;
  /// nejvetsi zpozdeni zacatku tiku proti terminu [us]
  volatile uint32_t lateMaxUs;
  /// pocet nestihnutych tiku
  volatile uint32_t missedTicks;
  /// nejdelsi prace uvnitr tiku [us]
  volatile uint32_t workMaxUs;
};

extern Core1Stats core1Stats;

/**
 * @brief Vynuluje statistiku core 1.
 * @note Jen z core 1 (jediny zapisovatel); core 0 o vynulovani zada prikazem 'r' pres ringBuff0to1.
 */
void core1StatsReset();

#endif // CORE1_STATS_H
