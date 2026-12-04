#ifndef TOFFI_WIFI_H
#define TOFFI_WIFI_H

#include <Arduino.h>  // Stream, IPAddress

/**
 * @brief WiFi robota a terminal na jeho strance. Pouziva se stejne jako Serial (print, println, printf,
 *        available, read, readLine).
 *
 * Globalni objekt `Wifi` tridy ToffiWifi (vytvari ho knihovna, dalsi se nevytvari). begin() se vola v setup1(); WiFi, stranku a WebSocket obsluhuje knihovna
 * na core 0. Text z print() jde do terminalu vsech otevrenych stranek (posledni 2 kB dostane i stranka
 * otevrena pozdeji); radek napsany v terminalu stranky precte program pres available() a readLine().
 */
class ToffiWifi : public Stream {
public:
  /**
   * @brief Spusti vlastni WiFi sit robota (pristupovy bod bez hesla), adresa robota 192.168.4.1.
   * @param name Jmeno robota = nazev site (napr. "Toffi-07").
   */
  void begin(const char *name);

  /**
   * @brief Pripoji robota do existujici WiFi site s pevnou adresou.
   * @param name Jmeno robota (ukaze se na strance).
   * @param ssid Nazev site.
   * @param password Heslo site.
   * @param ip Adresa robota v siti; brana je stejna adresa s posledni cislici 1.
   */
  void begin(const char *name, const char *ssid, const char *password, IPAddress ip);

  /**
   * @brief Bezi WiFi (vlastni sit spustena, nebo pripojeno do site)?
   * @return true = robot je na WiFi.
   */
  bool connected() const { return isConnected; }

  /**
   * @brief Pocet otevrenych stranek robota.
   * @return Pocet pripojenych prohlizecu.
   */
  int clients() const { return clientCount; }

  /**
   * @brief Precte radek napsany v terminalu stranky.
   * @return Text radku bez konce radku (prazdny, kdyz do 1 s zadny neprisel).
   */
  String readLine();

  /**
   * @brief Pocet prijatych znaku z terminalu, ktere jeste nebyly precteny.
   * @return Pocet znaku.
   */
  int available() override;

  /**
   * @brief Precte jeden znak z terminalu.
   * @return Znak 0..255, nebo -1 kdyz zadny neni.
   */
  int read() override;

  /**
   * @brief Dalsi znak z terminalu bez precteni.
   * @return Znak 0..255, nebo -1 kdyz zadny neni.
   */
  int peek() override;

  /**
   * @brief Zapise jeden znak do terminalu stranky.
   * @param character Znak.
   * @return 1 = zapsano, 0 = plny buffer (znak se zahodil).
   */
  size_t write(uint8_t character) override;

  /**
   * @brief Zapise vic znaku do terminalu stranky.
   * @param buffer Znaky.
   * @param size Pocet znaku.
   * @return Pocet zapsanych znaku (pri plnem bufferu mene).
   */
  size_t write(const uint8_t *buffer, size_t size) override;

  using Print::write;

private:
  /// velikost bufferu textu do terminalu
  static constexpr size_t OUTPUT_SIZE = 4096;
  /// velikost bufferu textu z terminalu
  static constexpr size_t INPUT_SIZE = 512;

  /// buffer program -> stranka (pise core 1, cte core 0)
  char output[OUTPUT_SIZE];
  volatile size_t outputHead = 0;
  volatile size_t outputTail = 0;
  /// buffer stranka -> program (pise core 0, cte core 1)
  char input[INPUT_SIZE];
  volatile size_t inputHead = 0;
  volatile size_t inputTail = 0;

public:
  // ====== Jen pro obsluhu WiFi v knihovne (core 0), program je nepouziva ======
  /// pozadavek z begin(): 0 = zadny, 1 = vlastni sit, 2 = pripojit do site
  volatile uint8_t requestedMode = 0;
  /// jmeno robota
  char robotName[33] = "Toffi X27";
  /// nazev site, do ktere se pripojit
  char networkSsid[33] = "";
  /// heslo site
  char networkPassword[65] = "";
  /// pevna adresa v siti
  IPAddress networkIp;
  volatile bool isConnected = false;
  volatile int  clientCount = 0;

  /**
   * @brief Prida text prijaty z terminalu stranky. Vola knihovna na core 0.
   * @param text Text ukonceny nulou (bez konce radku, ten se prida).
   */
  void pushInput(const char *text);

  /**
   * @brief Vybere text pro terminal stranky. Vola knihovna na core 0.
   * @param target Kam text zapsat.
   * @param size Velikost cile.
   * @return Pocet vybranych znaku.
   */
  size_t takeOutput(char *target, size_t size);

  /**
   * @brief Jmeno robota z begin().
   * @return Jmeno.
   */
  const char *name() const { return robotName; }
};

/// WiFi a terminal - globalni objekt tridy ToffiWifi (vytvari ho knihovna).
extern ToffiWifi Wifi;

#endif // TOFFI_WIFI_H
