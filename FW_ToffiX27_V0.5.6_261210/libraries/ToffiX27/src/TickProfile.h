#ifndef TICK_PROFILE_H
#define TICK_PROFILE_H

// ====== Rozpad tiku obsluhy (diagnostika) ======
// Nejdelsi doba jednotlivych casti tiku a preruseni zvuku od vynulovani statistiky. Zapisuje jen core 1 (tik a preruseni
// zvuku), core 0 jen cte pro stranku Diagnostika. Doba casti je skutecny cas vcetne preruseni zvuku, ktera ji prerusila.

#include <Arduino.h>  // uint32_t

/// Casti tiku v poradi, jak se vykonavaji.
enum TickPart : uint8_t {
  TP_COMMANDS,      ///< prikazy z core 0
  TP_BUTTONS,       ///< hw::buttons.poll
  TP_BATTERY,       ///< hw::battery.poll
  TP_MOTORS_HW,     ///< hw::motors.poll
  TP_MUX,           ///< hw::analogMux.poll (proudy motoru)
  TP_SENSORS,       ///< 16 cidel: prevzeti hodnot ze cteni na pozadi spusteneho na konci minuleho tiku (od 0.5.5 prvni cast tiku)
  TP_ENCODERS,      ///< hw::encoders.poll
  TP_ROBOT_INPUTS,  ///< Robot: cidla, enkodery, tlacitko (pozadavky, poloha cary)
  TP_ROBOT_LOGIC,   ///< Robot: signaly, tlacitko robota, vypis, testy
  TP_AUDIO,         ///< Robot: RobotAudio::tick
  TP_MOTORS,        ///< Robot: RobotMotors::tick
  TP_LEDS,          ///< Robot: RobotLeds::tick (odeslani LED)
  TP_COUNT
};

/// nejdelsi doba casti tiku [us]
extern volatile uint32_t tickPartMaxUs[TP_COUNT];
/// nejdelsi jedno preruseni tonu nebo zvuku (jen callback, bez rezie fronty alarmu) [us]
extern volatile uint32_t audioIsrMaxUs;
/// cas preruseni zvuku v prave bezicim tiku [us] (nuluje tik na zacatku)
extern volatile uint32_t audioIsrTickUs;
/// nejvetsi soucet preruseni zvuku behem jednoho tiku [us]
extern volatile uint32_t audioIsrTickMaxUs;
/// nejdelsi zalozeni casovace tonu nebo zvuku ve fronte alarmu (alarm_pool_add_repeating_timer_us) [us]
extern volatile uint32_t audioAddMaxUs;
/// nejdelsi zruseni casovace tonu nebo zvuku (cancel_repeating_timer) [us]
extern volatile uint32_t audioCancelMaxUs;

/**
 * @brief Zapamatuje dobu casti tiku, kdyz je nejdelsi.
 * @param part Cast tiku.
 * @param us Doba [us].
 */
static inline void tickProfileAdd(uint8_t part, uint32_t us) {
  if (us > tickPartMaxUs[part]) tickPartMaxUs[part] = us;
}

/**
 * @brief Zapamatuje dobu jednoho preruseni zvuku. Vola preruseni tonu a zvuku.
 * @param us Doba [us].
 */
static inline void audioIsrAdd(uint32_t us) {
  audioIsrTickUs = audioIsrTickUs + us;
  if (us > audioIsrMaxUs) audioIsrMaxUs = us;
}

/** @brief Vynuluje rozpad tiku. Jen core 1 (prikaz "r" v tiku). */
void tickProfileReset();

#endif // TICK_PROFILE_H
