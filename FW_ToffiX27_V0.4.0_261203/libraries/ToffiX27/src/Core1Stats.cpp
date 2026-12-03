#include "Core1Stats.h"  // verejne API tohoto modulu

Core1Stats core1Stats = {};

// Vynuluje statistiku (jen z core 1).
void core1StatsReset() {
  core1Stats.ticks = 0;
  core1Stats.lateMaxUs = 0;
  core1Stats.missedTicks = 0;
  core1Stats.workMaxUs = 0;
}
