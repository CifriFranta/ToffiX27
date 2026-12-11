#ifndef MESSAGE_QUEUE_H
#define MESSAGE_QUEUE_H

#include <Arduino.h>          // size_t, uint8_t
#include "hardware/sync.h"    // __dmb - poradi zapisu do pameti mezi jadry

/**
 * @brief Fronta zprav mezi dvema jadry bez zamku: jeden zapisovatel (push) a jeden ctenar (nextLength, read, drop)
 *        na ruznych jadrech. Zprava = 2 B delky + data, v kruhovem bufferu (muze pretekat pres konec).
 *
 * Zapisovatel nejdriv zapise celou zpravu a teprve pak posune hlavu, ctenar nejdriv precte celou zpravu a teprve pak
 * posune ocas (mezi tim pametova bariera) - druhe jadro nikdy nevidi zpravu napul. Plna fronta zpravu odmitne
 * (zapisovatel nikdy neceka).
 * @tparam SIZE Velikost bufferu (B) vcetne 2 B delky kazde zpravy.
 */
template <size_t SIZE>
class MessageQueue {
public:
  /**
   * @brief Prida zpravu (jen zapisovatel).
   * @param data Data zpravy.
   * @param length Delka (B), 1 az maxLength.
   * @param maxLength Nejdelsi povolena zprava (B).
   * @return true = zprava je ve fronte; false = prazdna, prilis dlouha nebo se nevejde.
   */
  bool push(const void *data, size_t length, size_t maxLength) {
    if (length == 0 || length > maxLength || length + 2 > SIZE - 1) return false;
    size_t head = this->head, tail = this->tail;
    size_t free = (tail + SIZE - head - 1) % SIZE;
    if (free < length + 2) return false;
    put(head, (uint8_t)(length & 0xFF));
    put(head + 1, (uint8_t)(length >> 8));
    const uint8_t *bytes = (const uint8_t *)data;
    for (size_t k = 0; k < length; k++) put(head + 2 + k, bytes[k]);
    __dmb();  // data zpravy drive nez nova hlava
    this->head = (head + 2 + length) % SIZE;
    return true;
  }

  /**
   * @brief Delka dalsi zpravy (jen ctenar).
   * @return Delka (B), 0 = fronta je prazdna.
   */
  size_t nextLength() const {
    size_t tail = this->tail;
    if (tail == head) return 0;
    __dmb();  // hlava drive nez data zpravy
    return (size_t)get(tail) | ((size_t)get(tail + 1) << 8);
  }

  /**
   * @brief Zkopiruje dalsi zpravu (jen ctenar); z fronty ji odebere jen pri remove.
   * @param target Kam zkopirovat.
   * @param size Velikost cile (B); delsi zprava se zkopiruje jen do velikosti cile.
   * @param remove true = zpravu z fronty odebrat.
   * @return Pocet zkopirovanych bajtu (0 = fronta je prazdna).
   */
  size_t read(void *target, size_t size, bool remove) {
    size_t length = nextLength();
    if (length == 0) return 0;
    size_t tail = this->tail;
    size_t count = length < size ? length : size;
    uint8_t *bytes = (uint8_t *)target;
    for (size_t k = 0; k < count; k++) bytes[k] = get(tail + 2 + k);
    if (remove) drop();
    return count;
  }

  /** @brief Odebere dalsi zpravu bez kopirovani (jen ctenar). */
  void drop() {
    size_t length = nextLength();
    if (length == 0) return;
    __dmb();  // dokoncit cteni zpravy drive, nez misto uvolni novy ocas
    tail = (tail + 2 + length) % SIZE;
  }

private:
  /// kruhovy buffer
  uint8_t buffer[SIZE];
  /// kam zapisovatel zapise dalsi zpravu
  volatile size_t head = 0;
  /// odkud ctenar cte dalsi zpravu
  volatile size_t tail = 0;

  /**
   * @brief Zapise bajt na pozici v kruhu.
   * @param position Pozice (pretece pres konec).
   * @param value Bajt.
   */
  void put(size_t position, uint8_t value) { buffer[position % SIZE] = value; }

  /**
   * @brief Precte bajt z pozice v kruhu.
   * @param position Pozice (pretece pres konec).
   * @return Bajt.
   */
  uint8_t get(size_t position) const { return buffer[position % SIZE]; }
};

#endif // MESSAGE_QUEUE_H
