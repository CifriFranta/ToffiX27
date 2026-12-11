#ifndef ROBOT_SENSORS_H
#define ROBOT_SENSORS_H

#include <Arduino.h>  // zakladni typy

/**
 * @brief Deska 16 cidel cary (ITR1502 pres mux CD74HC4067). Cte ji tik obsluhy na core 1 kazde 2 ms (modul hw::lineSensors).
 *
 * Cidlo 0 je pri pohledu shora vpravo, cidlo 15 vlevo. read() vraci 0..1000: vic = svetlejsi podklad,
 * cerna cara dava nizke hodnoty. readRaw() vraci primo nactene ADC (vic svetla = nizsi cislo).
 * Program na hardware nesaha: svetlo jen pozaduje a tik ho prepne, polohu cary a viditelnost pocita tik.
 */
class RobotSensors {
public:
  /// pocet cidel
  static constexpr uint8_t COUNT = 16;
  /// nejmensi rozdil nejsvetlejsiho a nejtmavsiho cidla (v jednotkach ADC), pri kterem je videt cara
  static constexpr uint16_t LINE_CONTRAST = 400;
  /// nejvetsi hodnota read()
  static constexpr int READ_MAX = 1000;

  /**
   * @brief Hodnota jednoho cidla (zatim prepocet celeho rozsahu ADC, po kalibraci z kalibrace).
   * @param index Cislo cidla 0..15 (0 = vpravo).
   * @return Odraz 0..1000, vic = svetlejsi (mimo rozsah 0).
   */
  int read(int index) const;

  /**
   * @brief Primo nactena hodnota cidla z ADC (prumer 2 vzorku).
   * @param index Cislo cidla 0..15 (0 = vpravo).
   * @return ADC 0..4095, vic svetla = nizsi napeti = mensi cislo (mimo rozsah 0).
   */
  int readRaw(int index) const;

  /**
   * @brief Zapne nebo vypne osvetleni cidel (po zapnuti robota je zapnute). Projevi se v dalsim tiku (do 2 ms).
   * @param on true = zapnout.
   * @note Bez osvetleni cidla meri jen okolni svetlo.
   */
  void light(bool on);

  /** @brief Zapne osvetleni cidel (totez co light(true)). */
  void lightOn() { light(true); }

  /** @brief Vypne osvetleni cidel (totez co light(false)); cidla pak meri jen okolni svetlo. */
  void lightOff() { light(false); }

  /**
   * @brief Je zapnute osvetleni?
   * @return true = zapnute.
   */
  bool isLightOn() const;

  /**
   * @brief Poloha cary pod robotem (vazeny prumer tmavosti, pocita tik).
   * @return -100 = cara pod levym krajem, 0 = uprostred, 100 = pod pravym krajem;
   *         kdyz cara neni videt, posledni znama poloha.
   */
  int position() const { return linePosition; }

  /**
   * @brief Je pod cidly videt cara? (pocita tik)
   * @return true kdyz se nejsvetlejsi a nejtmavsi cidlo lisi aspon o LINE_CONTRAST.
   */
  bool lineVisible() const { return lineSeen; }

  /** @brief Prepne svetlo podle pozadavku a spocita polohu cary. Vola tik obsluhy na core 1 po hw::lineSensors.poll(). */
  void tick();

private:
  /// pozadovane osvetleni (zapisuje program, cte tik)
  volatile bool lightWanted = true;
  /// poloha cary -100..100 (zapisuje tik)
  volatile int linePosition = 0;
  /// cara je videt (zapisuje tik)
  volatile bool lineSeen = false;
};

#endif // ROBOT_SENSORS_H
