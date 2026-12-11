#ifndef TOFFI_WEB_H
#define TOFFI_WEB_H

#include <Arduino.h>  // uint32_t

// Stranka robota na core 0: WiFi podle Wifi.begin(), HTTP na portu 80 a WebSocket na portu 81
// (stav robota 10x za sekundu, terminal, prikazy start/stop/program ze stranky).
// Stranky firmware jsou vlozene v programu (WebFiles.h); soubory nahrane do souboroveho systemu (LittleFS) jsou na
// adresach /fs/... Kdyz je v souborovem systemu index.html, ukaze "/" rozcestnik (stranka robota / vlastni stranka),
// jinak stranku robota.

/**
 * @brief Pripoji souborovy system (nikdy ho neformatuje) a zjisti, jestli je v nem vlastni stranka index.html.
 *        Vola se v setup() na core 0 pred uvolnenim core 1.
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
