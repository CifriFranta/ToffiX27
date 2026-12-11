#include "Ipc.h"             // verejne API tohoto modulu
#include <stdarg.h>          // va_list pro ringBuff1to0Pushf
#include <stdio.h>           // vsnprintf
#include <string.h>          // strlen
#include "hardware/sync.h"   // __dmb: pametova bariera mezi jadry

// ====== Buffer 0 -> 1 (prikazy po radcich: Serial/web -> ridici smycka) ======
/// Kapacita bufferu 0->1 v bajtech (mocnina 2).
#define RING_BUFF_0TO1_SIZE 128
static volatile char     ringBuff0to1[RING_BUFF_0TO1_SIZE];
static volatile uint16_t ringBuff0to1Head = 0;   // pise core 0
static volatile uint16_t ringBuff0to1Tail = 0;   // cte core 1
/// Maska indexu bufferu 0->1.
static const    uint16_t RING_BUFF_0TO1_MASK = RING_BUFF_0TO1_SIZE - 1;
static volatile uint32_t ringBuff0to1Overrun = 0;

// ====== Buffer 1 -> 0 (log: ridici smycka -> core 0) ======
/// Kapacita bufferu 1->0 v bajtech (mocnina 2).
#define RING_BUFF_1TO0_SIZE 512
static volatile char     ringBuff1to0[RING_BUFF_1TO0_SIZE];
static volatile uint16_t ringBuff1to0Head = 0;   // pise core 1
static volatile uint16_t ringBuff1to0Tail = 0;   // cte core 0
/// Maska indexu bufferu 1->0.
static const    uint16_t RING_BUFF_1TO0_MASK = RING_BUFF_1TO0_SIZE - 1;
static volatile uint32_t ringBuff1to0Overrun = 0;

/// Core 1 ceka v setup1(), dokud core 0 nedokonci inicializaci desky.
static volatile bool core1Released = false;

// Vynuluje oba buffery; volat z core 0 pred uvolnenim core 1.
void ipcInit() {
  ringBuff0to1Head = 0;
  ringBuff0to1Tail = 0;
  ringBuff0to1Overrun = 0;
  ringBuff1to0Head = 0;
  ringBuff1to0Tail = 0;
  ringBuff1to0Overrun = 0;
}

// Core 0: inicializace desky hotova, bariera zajisti, ze core 1 uvidi vse zapsane predtim.
void ipcReleaseCore1() {
  __dmb();
  core1Released = true;
}

// Core 1: ceka na uvolneni od core 0.
void ipcWaitForRelease() {
  while (!core1Released) { }
  __dmb();
}

// ====== 0 -> 1 ======
// Core 0: vlozi cely radek i s '\n' najednou (core 1 tak nikdy neuvidi pulku radku).
bool ringBuff0to1PushLine(const char *line) {
  uint16_t length = (uint16_t)strlen(line) + 1;  // + '\n'
  uint16_t used = (ringBuff0to1Head - ringBuff0to1Tail) & RING_BUFF_0TO1_MASK;
  if (length > RING_BUFF_0TO1_SIZE - 1 - used) {
    ringBuff0to1Overrun = ringBuff0to1Overrun + length;
    return false;
  }
  uint16_t head = ringBuff0to1Head;
  for (const char *p = line; *p; p++) {
    ringBuff0to1[head] = *p;
    head = (head + 1) & RING_BUFF_0TO1_MASK;
  }
  ringBuff0to1[head] = '\n';
  head = (head + 1) & RING_BUFF_0TO1_MASK;
  __dmb();  // data zapsana driv, nez se posune zacatek
  ringBuff0to1Head = head;
  return true;
}

// Core 1: vybere jeden radek (radky se vkladaji vcelku, takze kazdy znak v bufferu patri k celemu radku).
bool __not_in_flash_func(ringBuff0to1PopLine)(char *line, size_t size) {
  if (ringBuff0to1Tail == ringBuff0to1Head) return false;
  __dmb();  // cist data az po zjisteni posunu zacatku
  size_t length = 0;
  uint16_t tail = ringBuff0to1Tail;
  while (tail != ringBuff0to1Head) {
    char c = ringBuff0to1[tail];
    tail = (tail + 1) & RING_BUFF_0TO1_MASK;
    if (c == '\n') break;
    if (length + 1 < size) line[length++] = c;
  }
  line[length] = '\0';
  __dmb();
  ringBuff0to1Tail = tail;
  return true;
}

// Vrati pocet znaku zahozenych pri plnem bufferu 0->1.
uint32_t ringBuff0to1GetOverrun() { return ringBuff0to1Overrun; }

// ====== 1 -> 0 ======
// Core 1: vlozi znak; pri plnem bufferu ho zahodi a zvysi citac preteceni.
void ringBuff1to0PushChar(char c) {
  uint16_t next = (ringBuff1to0Head + 1) & RING_BUFF_1TO0_MASK;
  if (next == ringBuff1to0Tail) { ringBuff1to0Overrun = ringBuff1to0Overrun + 1; return; }
  ringBuff1to0[ringBuff1to0Head] = c;
  __dmb();
  ringBuff1to0Head = next;
}

// Core 1: vlozi retezec znak po znaku.
void ringBuff1to0PushStr(const char *s) {
  while (*s) ringBuff1to0PushChar(*s++);
}

// Core 1: naformatuje zpravu do 128 B a vlozi ji.
void ringBuff1to0Pushf(const char *fmt, ...) {
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  int32_t n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if (n > (int32_t)sizeof(buf) - 1) n = sizeof(buf) - 1;
  for (int32_t i = 0; i < n; i++) ringBuff1to0PushChar(buf[i]);
}

// Core 0: vybere jeden znak, nebo -1 kdyz je buffer prazdny.
int32_t ringBuff1to0Pop() {
  if (ringBuff1to0Tail == ringBuff1to0Head) return -1;
  __dmb();
  char c = ringBuff1to0[ringBuff1to0Tail];
  __dmb();
  ringBuff1to0Tail = (ringBuff1to0Tail + 1) & RING_BUFF_1TO0_MASK;
  return (unsigned char)c;
}

// Vrati pocet znaku zahozenych pri plnem bufferu 1->0.
uint32_t ringBuff1to0GetOverrun() { return ringBuff1to0Overrun; }
