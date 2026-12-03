#ifndef TOFFI_WEB_H
#define TOFFI_WEB_H

#include <Arduino.h>  // uint32_t

// Stranka robota na core 0: WiFi podle Wifi.begin(), HTTP na portu 80 a WebSocket na portu 81
// (stav robota 10x za sekundu, terminal, prikazy start/stop/program ze stranky).

/**
 * @brief Priprava stranky (zatim nic; stav WiFi ukazuje LED 8 pasku). Vola se v setup() na core 0.
 */
void webInit();

/**
 * @brief Spusti WiFi, az o ni program pozada, obslouzi stranky a posle stav a terminal.
 * @note Volat v kazdem pruchodu loop() core 0.
 */
void webPoll();

/**
 * @brief Zapamatuje nejdelsi pruchod loop() na core 0 (pro stranku Diagnostika; nuluje se s prikazem statsreset).
 * @param loopUs Doba od zacatku minuleho pruchodu [us].
 * @note Volat na zacatku kazdeho pruchodu loop() na core 0.
 */
void webTrackCore0Loop(uint32_t loopUs);

#endif // TOFFI_WEB_H
