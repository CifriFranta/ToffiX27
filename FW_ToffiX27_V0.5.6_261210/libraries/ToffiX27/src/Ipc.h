#ifndef IPC_H
#define IPC_H

#include <Arduino.h>  // uint32_t, size_t

// Kruhove buffery mezi jadry (podle Robot F1):
//   ringBuff0to1 (128 B) - core 0 vklada textove prikazy po radcich (Serial/web), core 1 je vybira v tiku
//   ringBuff1to0 (512 B) - core 1 vklada log zpravy ukoncene '\n', core 0 je vybira (Core1Log)
// Jeden zapisovatel a jeden ctenar, bez zamku; velikost je mocnina 2.

/**
 * @brief Vynuluje oba buffery (zacatek, konec, citace preteceni).
 * @note Volat jednou z core 0 setup() pred uvolnenim core 1.
 */
void ipcInit();

/**
 * @brief Uvolni core 1 - inicializace desky je hotova.
 * @note Jen z core 0, na konci inicializace desky v setup().
 */
void ipcReleaseCore1();

/**
 * @brief Ceka, dokud core 0 neuvolni core 1.
 * @note Jen z core 1, na zacatku setup1().
 */
void ipcWaitForRelease();

// ====== Buffer 0 -> 1: prikazy do ridici smycky ======

/**
 * @brief Vlozi cely radek prikazu (bez '\n') do bufferu 0->1.
 * @param line Prikaz, napr. "r" nebo "test ws2812 colors".
 * @return true kdyz se radek vesel cely; jinak se nevlozi nic a zvysi se citac preteceni.
 * @note Jen z core 0.
 */
bool ringBuff0to1PushLine(const char *line);

/**
 * @brief Vybere jeden radek prikazu z bufferu 0->1.
 * @param line Buffer pro radek (bez '\n', ukonceny nulou); delsi radek se orizne.
 * @param size Velikost bufferu.
 * @return true kdyz byl vybran radek, false kdyz je buffer prazdny.
 * @note Jen z core 1.
 */
bool ringBuff0to1PopLine(char *line, size_t size);

/**
 * @brief Vrati pocet znaku zahozenych pri plnem bufferu 0->1.
 * @return Citac preteceni.
 */
uint32_t ringBuff0to1GetOverrun();

// ====== Buffer 1 -> 0: log zpravy z ridici smycky ======

/**
 * @brief Vlozi znak log zpravy do bufferu 1->0.
 * @param c Znak zpravy.
 * @note Jen z core 1. Pri plnem bufferu se znak zahodi a zvysi citac preteceni.
 */
void ringBuff1to0PushChar(char c);

/**
 * @brief Vlozi retezec do bufferu 1->0.
 * @param s Retezec ukonceny nulou.
 * @note Jen z core 1.
 */
void ringBuff1to0PushStr(const char *s);

/**
 * @brief Naformatuje zpravu (jako printf) a vlozi ji do bufferu 1->0.
 * @param fmt Formatovaci retezec.
 * @param ... Argumenty podle formatu.
 * @note Jen z core 1. Zprava se formatuje do 128 B, delsi se orizne.
 */
void ringBuff1to0Pushf(const char *fmt, ...);

/**
 * @brief Vybere jeden znak z bufferu 1->0.
 * @return Znak 0..255, nebo -1 kdyz je buffer prazdny.
 * @note Jen z core 0.
 */
int32_t ringBuff1to0Pop();

/**
 * @brief Vrati pocet znaku zahozenych pri plnem bufferu 1->0.
 * @return Citac preteceni.
 */
uint32_t ringBuff1to0GetOverrun();

#endif // IPC_H
