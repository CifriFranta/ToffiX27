#ifndef TOFFI_TICK_H
#define TOFFI_TICK_H

// ====== CORE 1 - tik obsluhy v preruseni ======
// Tik s pevnou periodou jako ridici smycka firmware robota (Core1.ino), jen ho nespousti cekani v loop1() (ta patri
// uzivatelskemu programu), ale preruseni od alarmu 0 casovace TIMER1 s prioritou 0x40 na core 1 (vys jen kratka preruseni zvuku). Preruseni prerusi
// i delay() a smycky uzivatelskeho programu. Statistika tiku je v core1Stats (Core1Stats.h).

#include <Arduino.h>  // uint32_t

/// perioda tiku obsluhy (jako TICK_PERIOD_US firmware robota)
static constexpr uint32_t TICK_PERIOD_US = 2000;

/**
 * @brief Spusti tik obsluhy na core 1: zabere alarm 0 casovace TIMER1, nastavi jeho preruseni na tomto jadru
 *        (priorita 0x40) a naplanuje prvni tik.
 * @note Volat jednou z core 1 (skutecna setup1() v ToffiProgram.cpp) pred uzivatelskym programem.
 */
void tickStart();

#endif // TOFFI_TICK_H
