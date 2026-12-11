// Firmware: deska Toffi X27 0.5.6 (FW_ToffiX27_V0.5.6_261210), vychazi z ToffiX27_V0.3_KRA_261203.
//
// Toffi X27 - zavodni stopar s Raspberry Pi Pico 2 W.
// Tlacitko: kratky stisk = dalsi program (LED ukazuji jeho cislo), dlouhy stisk a pusteni = start, stisk za jizdy = stop.
// Program 1: jizda se zvukem formule. Program 2: Oda na radost. Program 3: Mozartuv Turecky pochod.
// Program 4: V jeskyni krale hor. Program 5: Vilem Tell. Program 6: The Entertainer. Program 7: Maple Leaf Rag.
// Program 8: Torero z Carmen. Skladby jsou v Melody.h.
// Slozka data/: vlastni stranka robota (pohled na cidla pod robotem) - nahrava se pres Nastroje -> Programator ->
// Souborovy system robota (data/) a Projekt -> Nahrat pomoci programatoru; na robotu je pak na "/" rozcestnik.

#include <ToffiX27.h>
TOFFIX27_REQUIRE(0, 5, 6);  // sketch je pro firmware Toffi X27 0.5.6 - s jinou verzi desky se nepreklada
#include "Melody.h"  // skladby pro programy 2 az 8
#include "Sound.h"   // nahrany zvuk formule (program 1)

/**
 * @brief Pripravi robota. Bezi jednou po zapnuti.
 */
void setup1() {
  Robot.begin();
  Wifi.begin("Toffi X27");  // vlastni sit robota "Toffi X27", stranka robota na http://192.168.4.1/
  // Pripojeni do existujici site s pevnou adresou robota (misto radku nahore):
  // Wifi.begin("Toffi X27", "nazev site", "heslo site", IPAddress(192, 168, 1, 50));
  Wifi.println("Ahoj, tady Toffi X27");
}

/**
 * @brief Pocka, az nahrany zvuk dozni (nebo az se program zastavi tlacitkem).
 */
void waitForSound() {
  while (Robot.playing() && Robot.runningNow) delay(5);
}

/**
 * @brief Program 1: robot jede rovne a pri tom hraje zvuk projizdejici formule (zvuk se pricita k vykonu motoru);
 *        po dozneni zastavi motory a program. Stisk tlacitka to kdykoli prerusi.
 */
void driveWithFormula() {
  Robot.motors.pwr(0, 0);
  Robot.playSound(formula);
  waitForSound();
  Robot.noTone();
  Robot.motors.stop();
  Robot.stop();
}

/**
 * @brief Zelena LED ukazuje, kde je pod robotem cara (puvodni program 1, ted se nevola).
 */
void showLinePosition() {
  int led = (Robot.sensors.position() + 100) * 7 / 200;  // -100 vlevo = LED 0 (vlevo), +100 vpravo = LED 7
  Robot.leds.clear();
  Robot.leds.setPixelColor(led, GREEN);
  Robot.leds.show();
  delay(20);
}

/**
 * @brief Za behu spusti zvoleny program (motory po zastaveni zastavi knihovna).
 */
void loop1() {
  if (Robot.running) {
    switch (Robot.program) {
      case 1:
        driveWithFormula();
        break;
      case 2:
        playMelody(ode);
        break;
      case 3:
        playMelody(turkish);
        break;
      case 4:
        playMelody(king);
        break;
      case 5:
        playMelody(tell);
        break;
      case 6:
        playMelody(entertainer);
        break;
      case 7:
        playMelody(mapleleaf);
        break;
      case 8:
        playMelody(toreador);
        break;
      default:
        delay(20);
        break;
    }
  } else {
    delay(20);
  }

  if (Wifi.available()) {
    String line = Wifi.readLine();
    Wifi.print("Dostal jsem: ");
    Wifi.println(line);
  }
}
