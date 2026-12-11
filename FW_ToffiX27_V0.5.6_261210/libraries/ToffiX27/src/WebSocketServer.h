#ifndef WEB_SOCKET_SERVER_H
#define WEB_SOCKET_SERVER_H

#include <Arduino.h>  // zakladni typy

// WebSocket server (RFC 6455, textove a binarni ramce) pro web robota - jen core 0.
// Vlastni implementace podle Robot F1 (bez knihovny): handshake se SHA1 + Base64, az WS_MAX_CLIENTS klientu naraz.

/// kolik spojeni muze byt soucasne; stranka Zaznam ma dve (stav a data)
static const uint8_t WS_MAX_CLIENTS = 4;

/// Volano s textem prijateho ramce (prikaz z prohlizece).
typedef void (*WsTextHandler)(uint8_t client, const char *text);
/// Volano po pripojeni (connected = true) nebo odpojeni klienta.
typedef void (*WsConnectionHandler)(uint8_t client, bool connected);
/// Volano s daty prijateho binarniho ramce (datovy kanal programu).
typedef void (*WsBinaryHandler)(uint8_t client, const uint8_t *data, size_t length);

/// nejdelsi prijaty binarni ramec (B); delsi se zahodi
static const size_t WS_MAX_BINARY = 4096;

/**
 * @brief Spusti server na danem portu.
 * @param port TCP port (napr. 81).
 * @param onText Obsluha prijateho textu.
 * @param onConnection Obsluha pripojeni a odpojeni.
 * @note Volat az po pripojeni WiFi.
 */
void wsBegin(uint16_t port, WsTextHandler onText, WsConnectionHandler onConnection);

/**
 * @brief Nastavi obsluhu prijatych binarnich ramcu (bez ni se binarni ramce zahazuji).
 * @param onBinary Obsluha prijatych dat.
 */
void wsOnBinary(WsBinaryHandler onBinary);

/**
 * @brief Prijme nove klienty, precte prichozi ramce a odhali odpojene klienty (i ty, od kterych 3 s nic neprislo).
 * @note Volat v kazdem pruchodu loop() core 0.
 */
void wsPoll();

/**
 * @brief Posle text vsem pripojenym klientum.
 * @param text Text ukonceny nulou.
 * @note Klient, kteremu se ramec nepodari cely odeslat, se odpoji (nebrzdi ostatni).
 */
void wsBroadcast(const char *text);

/**
 * @brief Posle text jednomu klientovi.
 * @param client Index klienta 0..WS_MAX_CLIENTS-1.
 * @param text Text ukonceny nulou.
 */
void wsSend(uint8_t client, const char *text);

/**
 * @brief Posle binarni ramec jednomu klientovi.
 * @param client Index klienta 0..WS_MAX_CLIENTS-1.
 * @param data Data ramce.
 * @param length Delka dat (B), mene nez 65536.
 * @return true kdyz se ramec podarilo zapsat; pri chybe se klient odpoji.
 */
bool wsSendBinary(uint8_t client, const uint8_t *data, size_t length);

/**
 * @brief Volne misto v odesilaci fronte spojeni; hlida se pred posilanim dat, aby zapis neblokoval core 0.
 * @param client Index klienta 0..WS_MAX_CLIENTS-1.
 * @return Pocet bajtu, nebo 0 kdyz klient neni pripojeny.
 */
int wsWritable(uint8_t client);

/**
 * @brief Je klient pripojeny?
 * @param client Index klienta 0..WS_MAX_CLIENTS-1.
 * @return true = spojeni je otevrene.
 */
bool wsActive(uint8_t client);

/**
 * @brief Pocet pripojenych klientu.
 * @return 0..WS_MAX_CLIENTS.
 */
uint8_t wsClientCount();

#endif // WEB_SOCKET_SERVER_H
