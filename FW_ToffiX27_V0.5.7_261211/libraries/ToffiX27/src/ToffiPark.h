#ifndef TOFFI_PARK_H
#define TOFFI_PARK_H

#include <Arduino.h>  // zakladni typy

// Odstaveni core 1 na dobu nahravani souboru do flash (od 0.5.5). Interni cast knihovny, jen na cipu.
//
// Zapis do flash (LittleFS) potrebuje, aby core 1 nebezel z flash. Jadro Philhower proto pred KAZDYM zapisem uspi core 1
// (rp2040.idleOtherCore) a po nem ho pusti; pri zapisech tesne za sebou (velky soubor) se zadost obcas ztrati (core 1 ji pri
// probouzeni z predchozi smaze) a core 0 pak ceka navzdy - robot se zasekne. Proto se core 1 na celou dobu nahravani odstavi
// do smycky v RAM s vypnutym prerusenim (tik nebezi) a zadosti o uspani pred kazdym zapisem vyrizuje ta smycka sama
// (nejdriv smaze zadost, pak potvrdi - nic se neztrati).

/**
 * @brief Pripravi odstaveni: zabere zvonek mezi jadry a na core 1 obsluhu jeho preruseni. Volat jednou na core 1.
 */
void parkInit();

/**
 * @brief Odstavi core 1 (nic nedela, kdyz uz je odstaveny). Vola core 0.
 * @param timeoutUs Nejdelsi cekani na potvrzeni (us).
 * @return true kdyz core 1 stoji ve smycce v RAM.
 */
bool parkCore1(uint32_t timeoutUs);

/** @brief Pusti odstaveny core 1 (tik pokracuje, zmeskane tiky se zapocitaji). Vola core 0. */
void releaseCore1();

/**
 * @brief Je core 1 odstaveny?
 * @return true kdyz stoji ve smycce v RAM.
 */
bool core1IsParked();

#endif // TOFFI_PARK_H
