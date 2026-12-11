#ifndef LINE_SENSORS_H
#define LINE_SENSORS_H

#include <Arduino.h>  // zakladni typy

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

/**
 * @brief Deska cidel cary (16x ITR1502 pres mux CD74HC4067): adresa GPIO_B0..B3, vystup GPIO_AD (ADC0), osvetleni GPIO_ON.
 *
 * Globalni objekt `hw::lineSensors` tridy LineSensors (vytvari ho knihovna, dalsi se nevytvari). Cidlo k = vstup muxu I_k, pri pohledu shora je cidlo 0 vpravo.
 * Fototranzistor s pull-upem: vic svetla = nizsi napeti. Kazdy kanal ma filtr 47k/2,2 nF (~0,1 ms), proto se
 * osvetleni prepina na konci tiku a cte se az v dalsim tiku. Ovlada jen core 1; hodnoty smi cist i core 0.
 */
class LineSensors {
public:
  /// pocet cidel
  static constexpr uint8_t COUNT = 16;

  /// Rezim mereni.
  enum class Mode : uint8_t {
    /// necte se, osvetleni vypnute
    OFF,
    /// cte se se zapnutym osvetlenim
    LIT,
    /// cte se s vypnutym osvetlenim (jen okolni svetlo)
    DARK,
    /// stridave se svetlem a bez nej, hodnota = rozdil (potlaci okolni svetlo)
    DIFF,
  };

  /**
   * @brief Nastavi rezim mereni (osvetleni se prepne na konci tiku).
   * @param newMode Novy rezim.
   */
  void setMode(Mode newMode);

  /**
   * @brief Precte vsech 16 cidel podle rezimu a pripravi osvetleni na dalsi tik.
   * @note Jen core 1, kazdy tik (po merenich, ktera taky meni adresu B0/B1).
   */
  void poll();

  /**
   * @brief Zpracuje 16 hodnot prectenych ctenim na pozadi (hw::sensorScan) podle rezimu a pripravi osvetleni na dalsi tik
   *        - stejne jako poll(), jen bez cteni.
   * @param raw Hodnoty ADC kanalu muxu 0..15.
   * @note Jen core 1, kazdy tik misto poll().
   */
  void store(const uint16_t *raw);

  volatile Mode     mode = Mode::OFF;
  /// posledni mereni se svetlem (ADC 0..4095, vic svetla = mene)
  volatile uint16_t lit[COUNT] = {0};
  /// posledni mereni bez svetla
  volatile uint16_t dark[COUNT] = {0};
  /// odraz podle rezimu: vic = svetlejsi podklad (0..4095)
  volatile uint16_t value[COUNT] = {0};

private:
  /// osvetleni zapnute pro tento tik
  bool ledOn = false;
  /**
   * @brief Precte vsech 16 kanalu muxu.
   * @param target Vystup: pole hodnot ADC.
   */
  void readAll(uint16_t *target);
  /**
   * @brief Rozsviti nebo zhasne osvetleni cidel.
   * @param on true = rozsvitit.
   */
  void setLed(bool on);
};

/// Globalni objekt tridy LineSensors (definovany v LineSensors.cpp).
extern LineSensors lineSensors;

}  // namespace hw

#endif // LINE_SENSORS_H
