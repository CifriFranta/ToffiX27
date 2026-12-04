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

// setup1() ve sketchi je ve skutecnosti setupProgram(): skutecne setup1() knihovny v src/ToffiProgram.cpp ji vola,
// az pripravi core 1 a spusti tik obsluhy (ToffiTick). Hlaska prekladace o setupProgram se tedy tyka setup1()
// ve sketchi.
#define setup1 setupProgram

// loop1() ve sketchi je ve skutecnosti loopProgram(): skutecne loop1() knihovny v src/ToffiProgram.cpp ji vola dokola
// a pred kazdym pruchodem zapamatuje Robot.running, started a stopped, aby po cely pruchod platily stejne.
// Hlaska prekladace o loopProgram se tedy tyka loop1() ve sketchi.
#define loop1 loopProgram

#endif // TOFFIX27_H
