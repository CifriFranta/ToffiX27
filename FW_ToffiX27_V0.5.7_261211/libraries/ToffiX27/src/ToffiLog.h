#ifndef TOFFI_LOG_H
#define TOFFI_LOG_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Zaznam tiku: program kazdy tik zapise jeden zaznam, knihovna ho posle jedne strance (te, ktera zaznam zapnula).
 *
 * Globalni objekt `Log` tridy ToffiLog (vytvari ho knihovna, dalsi se nevytvari).
 *
 * Program (core 1):
 *   if (Log.enabled()) {
 *     MujZaznam zaznam;                     // tvar urcuje program, nejvic ToffiLog::RECORD_BYTES
 *     zaznam.tick = Log.tick();             // tik od zapnuti zaznamu (vynechany tik = mezera)
 *     ...
 *     Log.write(&zaznam, sizeof(zaznam));
 *   }
 *
 * Stranka (WebSocket na portu 81, textove prikazy): "log on" zapne zaznam a data posila jen tomuto spojeni (od jineho
 * spojeni zaznam prevezme), "log off" vypne (jen spojeni, ktere zaznam drzi; neodeslany zbytek se dopise), "log rate <kB/s>" limit prenosu, "log test <kB/s>" zkusebni data
 * (0 = konec). Odpojenim stranky se zaznam vypne. Data jdou jako binarni ramce: 4 B hlavicka
 * [typ (1 = zaznamy, 2 = test), 0, pocet lo, pocet hi] a za ni pocet zaznamu po RECORD_BYTES. Stav zaznamu je ve stavu
 * robota jako "log":{...}; "session" je cislo zapnuti - stranka podle nej pozna, jestli zaznam drzi ona.
 *
 * Program jen zapisuje a nikdy neceka; kdyz stranka nestiha, prepisou se nejstarsi neodeslane zaznamy a roste citac
 * ztracenych. Cast pro core 0 (command, frameBytes, takeFrame, ...) vola knihovna, ne program.
 */
class ToffiLog {
public:
  /// velikost jednoho zaznamu (B); kratsi zaznam se doplni nulami
  static constexpr size_t   RECORD_BYTES = 128;
  /// pocet zaznamu v bufferu (4 s pri tiku 2 ms)
  static constexpr uint32_t CAPACITY = 2048;
  /// nejvic zaznamu v jednom ramci
  static constexpr uint32_t RECORDS_PER_FRAME = 16;
  /// hlavicka ramce (B)
  static constexpr size_t   FRAME_HEADER_BYTES = 4;
  /// nejvetsi ramec (B)
  static constexpr size_t   FRAME_MAX_BYTES = FRAME_HEADER_BYTES + RECORDS_PER_FRAME * RECORD_BYTES;
  /// typ ramce: zaznamy
  static constexpr uint8_t  FRAME_RECORDS = 1;
  /// typ ramce: zkusebni data
  static constexpr uint8_t  FRAME_TEST = 2;
  /// vychozi limit prenosu (kB/s)
  static constexpr uint32_t DEFAULT_RATE_KILOBYTES = 128;

  // ====== Program (core 1) ======

  /**
   * @brief Je zaznam zapnuty? Program plni zaznam jen tehdy (setri cas tiku).
   * @return true = zaznam bezi.
   */
  bool enabled();

  /**
   * @brief Cislo tiku od zapnuti zaznamu: tik, na ktery naposledy cekal Robot.waitTick(), minus tik pri zapnuti.
   *        Vynechany tik programu je v zaznamu mezera.
   * @return Cislo tiku (0 = prvni tik zaznamu).
   */
  uint32_t tick();

  /**
   * @brief Zapise jeden zaznam; nikdy neceka. Bez zapnuteho zaznamu nedela nic.
   * @param data Zaznam (tvar urcuje program).
   * @param length Delka (B), nejvic RECORD_BYTES; delsi se orizne.
   */
  void write(const void *data, size_t length);

  // ====== Knihovna (core 0) ======

  /**
   * @brief Prikaz zaznamu ze stranky (text za "log ").
   * @param client Index spojeni, ze ktereho prikaz prisel.
   * @param text "on", "off", "rate <kB/s>", "test <kB/s>".
   * @return false kdyz prikaz nezna.
   */
  bool command(uint8_t client, const char *text);

  /**
   * @brief Spojeni se odpojilo; kdyz to byl adresat zaznamu, zaznam i test vypne.
   * @param client Index spojeni.
   */
  void clientDisconnected(uint8_t client);

  /**
   * @brief Ma nekoho, komu posilat (zaznam nebo test bezi, nebo zbyva neodeslany zbytek)?
   * @return true = je adresat.
   */
  bool hasClient() const { return clientSet; }

  /**
   * @brief Index spojeni, kteremu jdou data.
   * @return Index spojeni WebSocketu.
   */
  uint8_t client() const { return target; }

  /**
   * @brief Velikost dalsiho ramce, ktery jde poslat (doplni limit prenosu podle casu, zapocte ztracene zaznamy).
   * @param nowMs Cas (ms).
   * @return Delka ramce (B); 0 = ted nic.
   */
  size_t frameBytes(uint32_t nowMs);

  /**
   * @brief Vybere dalsi ramec (po frameBytes) do bufferu.
   * @param frame Buffer, aspon FRAME_MAX_BYTES.
   * @param size Velikost bufferu.
   * @return Delka ramce (B); 0 = ramec se zahodil (program mezitim zaznamy prepsal, zapocitaji se jako ztracene).
   */
  size_t takeFrame(uint8_t *frame, size_t size);

  /**
   * @brief Zapise stav zaznamu jako objekt JSON ({"on":true,"collected":...}).
   * @param json Vystupni buffer.
   * @param size Velikost bufferu.
   * @return Pocet zapsanych znaku.
   */
  int statusJson(char *json, size_t size) const;

private:
  /**
   * @brief Pocet zaznamu v ramci, ktery jde ted poslat.
   * @return Pocet zaznamu; 0 = nic.
   */
  uint32_t recordsReady() const;

  /// zaznamy, kruhovy buffer
  uint8_t records[CAPACITY][RECORD_BYTES];
  /// pocet zapsanych zaznamu (zvysuje jen core 1)
  volatile uint32_t writeCount = 0;
  /// pocet vybranych zaznamu (zvysuje jen core 0)
  volatile uint32_t readCount = 0;
  /// zaznam bezi (zapina a vypina core 0)
  volatile bool on = false;
  /// cislo zapnuti (zvysi core 0 pri "log on"); core 1 podle nej pozna nove zapnuti a zapamatuje si tik
  volatile uint32_t session = 0;
  /// cislo zapnuti, ke kteremu patri startTick (jen core 1)
  uint32_t seenSession = 0;
  /// tik Robot.waitTick() pri zapnuti (jen core 1)
  uint32_t startTick = 0;

  /// je komu posilat (jen core 0)
  bool     clientSet = false;
  /// index spojeni adresata (jen core 0)
  uint8_t  target = 0;
  /// writeCount pri zapnuti - od nej se pocita sebrano
  uint32_t baseCount = 0;
  /// odeslane zaznamy od zapnuti
  uint32_t sentCount = 0;
  /// ztracene zaznamy od zapnuti (prepsane drive, nez se odeslaly)
  uint32_t lostCount = 0;
  /// limit prenosu (kB/s)
  uint32_t rateKilobytes = DEFAULT_RATE_KILOBYTES;
  /// zkusebni data (kB/s), 0 = vypnuto
  uint32_t testKilobytes = 0;
  /// odeslana zkusebni data (B)
  uint32_t testBytes = 0;
  /// zasoba prenosu (B) podle limitu
  uint32_t budgetBytes = 0;
  /// cas posledniho doplneni zasoby (ms)
  uint32_t budgetMs = 0;
};

/// Jediny objekt zaznamu (vytvari ho knihovna).
extern ToffiLog Log;

#endif // TOFFI_LOG_H
