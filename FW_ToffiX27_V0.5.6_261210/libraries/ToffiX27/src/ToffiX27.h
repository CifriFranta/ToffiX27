#ifndef TOFFIX27_H
#define TOFFIX27_H

// ====== Toffi X27 - zavodni stopar s Raspberry Pi Pico 2 W ======
//
// Program se pise do setup1() a loop1() - bezi na core 1 (cislo 1 v nazvu). Obsluhu hardwaru (tik na core 1)
// a WiFi se strankou (core 0) dela knihovna sama; setup() a loop() pro core 0 jsou soucasti knihovny a ve sketchi
// se nepisou.
//
//   #include <ToffiX27.h>
//
//   void setup1() {
//     Robot.begin();
//   }
//
//   void loop1() {
//     Robot.motors.pwr(30, 30);
//   }

#include "ToffiRobot.h"  // objekt Robot
#include "ToffiWifi.h"   // objekt Wifi
#include "ToffiLog.h"    // objekt Log - zaznam tiku pro stranku (od 0.5.4)

// ====== Verze firmware ======
// Cisla verze dosazuje deska Toffi X27 (boards.txt balicku) - vzdy odpovidaji verzi desky ve spravci desek.
#ifndef TOFFIX27_VERSION_MAJOR
#error "Firmware Toffi X27 se preklada jen pro desku Toffi X27: Nastroje -> Vyvojova deska -> Toffi X27."
#endif

/// Verze jako jedno cislo pro porovnani (0.5.3 = 503).
#define TOFFIX27_VERSION_NUMBER(major, minor, patch) ((major) * 10000L + (minor) * 100L + (patch))
/// Verze firmware, se kterou se sketch prave preklada, jako cislo (TOFFIX27_VERSION_NUMBER).
#define TOFFIX27_VERSION TOFFIX27_VERSION_NUMBER(TOFFIX27_VERSION_MAJOR, TOFFIX27_VERSION_MINOR, TOFFIX27_VERSION_PATCH)
#define TOFFIX27_TEXT_(value) #value
#define TOFFIX27_TEXT(value) TOFFIX27_TEXT_(value)
/// Verze firmware jako text, napr. "0.5.3".
#define TOFFIX27_VERSION_TEXT \
  TOFFIX27_TEXT(TOFFIX27_VERSION_MAJOR) "." TOFFIX27_TEXT(TOFFIX27_VERSION_MINOR) "." TOFFIX27_TEXT(TOFFIX27_VERSION_PATCH)

/**
 * @brief Overi pri prekladu, ze sketch preklada deska Toffi X27 presne v dane verzi; jinak preklad skonci hlaskou.
 *        Psat do sketche hned pod #include <ToffiX27.h>, napr. TOFFIX27_REQUIRE(0, 5, 3);
 * @param major Prvni cislo verze.
 * @param minor Druhe cislo verze.
 * @param patch Treti cislo verze.
 */
#define TOFFIX27_REQUIRE(major, minor, patch)                                                                         \
  static_assert(TOFFIX27_VERSION == TOFFIX27_VERSION_NUMBER(major, minor, patch),                                   \
                "Sketch je pro firmware Toffi X27 " #major "." #minor "." #patch ", deska Toffi X27 ma verzi "      \
                TOFFIX27_VERSION_TEXT " - ve spravci desek nainstalujte verzi " #major "." #minor "." #patch)

// setup1() ve sketchi je ve skutecnosti setupProgram(): skutecne setup1() knihovny v src/ToffiProgram.cpp ji vola,
// az pripravi core 1 a spusti tik obsluhy (ToffiTick). Hlaska prekladace o setupProgram se tedy tyka setup1()
// ve sketchi.
#define setup1 setupProgram

// loop1() ve sketchi je ve skutecnosti loopProgram(): skutecne loop1() knihovny v src/ToffiProgram.cpp ji vola dokola
// a pred kazdym pruchodem zapamatuje Robot.running, started a stopped, aby po cely pruchod platily stejne.
// Hlaska prekladace o loopProgram se tedy tyka loop1() ve sketchi.
#define loop1 loopProgram

#endif // TOFFIX27_H
