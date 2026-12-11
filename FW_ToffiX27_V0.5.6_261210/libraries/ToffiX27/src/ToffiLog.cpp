#include "ToffiLog.h"         // verejne API tohoto modulu
#include "ToffiRobot.h"       // Robot.tickCount - tik, na ktery naposledy cekal waitTick
#include "hardware/sync.h"    // __dmb - poradi zapisu mezi jadry
#include <string.h>           // memcpy, memset, strcmp, strncmp
#include <stdlib.h>           // atol

ToffiLog Log;

/// rezerva zaznamu, ktere core 0 pri preteceni prenecha programu (aby nevybiral zaznam, ktery se prave prepisuje)
static constexpr uint32_t SAFETY_RECORDS = 64;
/// strop zasoby prenosu (ramcu) - po dlouhe pauze se neposle naraz vic
static constexpr uint32_t BUDGET_FRAMES = 4;

// ====== Program (core 1) ======

// Nove zapnuti (jine cislo zapnuti): tik pri zapnuti je tik posledniho waitTick.
bool ToffiLog::enabled() {
  if (!on) {
    return false;
  }
  const uint32_t current = session;
  if (current != seenSession) {
    seenSession = current;
    startTick = Robot.tickCount();
  }
  return true;
}

// Tik od zapnuti.
uint32_t ToffiLog::tick() {
  return Robot.tickCount() - startTick;
}

// Zaznam do kruhoveho bufferu; citac az po datech (core 0 cte jen zapsane zaznamy).
void ToffiLog::write(const void *data, size_t length) {
  if (!enabled()) {
    return;
  }
  if (length > RECORD_BYTES) {
    length = RECORD_BYTES;
  }
  uint8_t *slot = records[writeCount % CAPACITY];
  memcpy(slot, data, length);
  memset(slot + length, 0, RECORD_BYTES - length);
  __dmb();
  writeCount = writeCount + 1;
}

// ====== Knihovna (core 0) ======

// on / off / rate / test.
bool ToffiLog::command(uint8_t client, const char *text) {
  if (strcmp(text, "on") == 0) {
    on = false;
    target = client;
    clientSet = true;
    readCount = writeCount;
    baseCount = readCount;
    sentCount = 0;
    lostCount = 0;
    budgetBytes = 0;
    budgetMs = millis();
    session = session + 1;
    __dmb();
    on = true;
    return true;
  }
  if (strcmp(text, "off") == 0) {
    // vypnout smi jen spojeni, ktere zaznam drzi (jinak by jedna stranka vypnula zaznam druhe)
    if (clientSet && client == target) {
      on = false;   // neodeslany zbytek se jeste dopise (frameBytes)
    }
    return true;
  }
  if (strncmp(text, "rate ", 5) == 0) {
    const long rate = atol(text + 5);
    rateKilobytes = rate < 1 ? 1 : (uint32_t)rate;
    return true;
  }
  if (strncmp(text, "test ", 5) == 0) {
    const long rate = atol(text + 5);
    testKilobytes = rate < 0 ? 0 : (uint32_t)rate;
    testBytes = 0;
    if (testKilobytes > 0) {
      target = client;
      clientSet = true;
      budgetBytes = 0;
      budgetMs = millis();
    }
    return true;
  }
  return false;
}

// Adresat odesel: zaznam i test konci, neodeslane zaznamy se zahodi.
void ToffiLog::clientDisconnected(uint8_t client) {
  if (!clientSet || target != client) {
    return;
  }
  on = false;
  testKilobytes = 0;
  clientSet = false;
  readCount = writeCount;
}

// Zaznamy pro dalsi ramec: za behu jen plny ramec, po vypnuti i zbytek.
uint32_t ToffiLog::recordsReady() const {
  const uint32_t waiting = writeCount - readCount;
  if (waiting == 0) {
    return 0;
  }
  if (waiting >= RECORDS_PER_FRAME) {
    return RECORDS_PER_FRAME;
  }
  return on ? 0 : waiting;
}

// Doplni zasobu prenosu, zapocte prepsane zaznamy a rekne velikost dalsiho ramce.
size_t ToffiLog::frameBytes(uint32_t nowMs) {
  if (!clientSet) {
    return 0;
  }

  // zasoba prenosu: 1 kB/s = 1 B/ms
  const uint32_t rate = testKilobytes > 0 ? testKilobytes : rateKilobytes;
  const uint32_t elapsedMs = nowMs - budgetMs;
  budgetMs = nowMs;
  budgetBytes += elapsedMs * rate;
  if (budgetBytes > BUDGET_FRAMES * FRAME_MAX_BYTES) {
    budgetBytes = BUDGET_FRAMES * FRAME_MAX_BYTES;
  }

  // zkusebni data: plne ramce
  if (testKilobytes > 0) {
    return budgetBytes >= FRAME_MAX_BYTES ? FRAME_MAX_BYTES : 0;
  }

  // program zapisuje rychleji, nez se odesila: nejstarsi zaznamy se prepisuji, preskocit je a zapocitat
  const uint32_t waiting = writeCount - readCount;
  if (waiting > CAPACITY - SAFETY_RECORDS) {
    const uint32_t skipped = waiting - (CAPACITY - SAFETY_RECORDS);
    readCount = readCount + skipped;
    lostCount += skipped;
  }

  const uint32_t count = recordsReady();
  if (count == 0) {
    // po vypnuti a dopsani zbytku uz neni komu posilat
    if (!on && writeCount == readCount) {
      clientSet = false;
    }
    return 0;
  }
  const size_t bytes = FRAME_HEADER_BYTES + count * RECORD_BYTES;
  return budgetBytes >= bytes ? bytes : 0;
}

// Ramec do bufferu; kdyz ho program mezitim prepsal, zahodi se.
size_t ToffiLog::takeFrame(uint8_t *frame, size_t size) {
  if (size < FRAME_MAX_BYTES) {
    return 0;
  }

  // zkusebni data: nuly
  if (testKilobytes > 0) {
    memset(frame, 0, FRAME_MAX_BYTES);
    frame[0] = FRAME_TEST;
    frame[2] = (uint8_t)(RECORDS_PER_FRAME & 0xFF);
    frame[3] = (uint8_t)(RECORDS_PER_FRAME >> 8);
    budgetBytes -= FRAME_MAX_BYTES;
    testBytes += FRAME_MAX_BYTES;
    return FRAME_MAX_BYTES;
  }

  const uint32_t count = recordsReady();
  if (count == 0) {
    return 0;
  }
  const uint32_t first = readCount;
  frame[0] = FRAME_RECORDS;
  frame[1] = 0;
  frame[2] = (uint8_t)(count & 0xFF);
  frame[3] = (uint8_t)(count >> 8);
  for (uint32_t k = 0; k < count; k++) {
    memcpy(frame + FRAME_HEADER_BYTES + k * RECORD_BYTES, records[(first + k) % CAPACITY], RECORD_BYTES);
  }
  __dmb();

  // program mezitim zapsal tolik, ze kopirovane zaznamy prepsal: ramec zahodit
  readCount = first + count;
  if (writeCount - first > CAPACITY) {
    lostCount += count;
    return 0;
  }
  sentCount += count;
  const size_t bytes = FRAME_HEADER_BYTES + count * RECORD_BYTES;
  budgetBytes -= bytes;
  return bytes;
}

// Stav pro stavovou zpravu stranky.
int ToffiLog::statusJson(char *json, size_t size) const {
  return snprintf(json, size,
                  "{\"on\":%s,\"session\":%lu,\"collected\":%lu,\"sent\":%lu,\"lost\":%lu,\"waiting\":%lu,\"capacity\":%lu,"
                  "\"recordBytes\":%u,\"rate\":%lu,\"test\":%lu,\"testBytes\":%lu}",
                  on ? "true" : "false",
                  (unsigned long)session,
                  (unsigned long)(writeCount - baseCount),
                  (unsigned long)sentCount,
                  (unsigned long)lostCount,
                  (unsigned long)(writeCount - readCount),
                  (unsigned long)CAPACITY,
                  (unsigned)RECORD_BYTES,
                  (unsigned long)rateKilobytes,
                  (unsigned long)testKilobytes,
                  (unsigned long)testBytes);
}
