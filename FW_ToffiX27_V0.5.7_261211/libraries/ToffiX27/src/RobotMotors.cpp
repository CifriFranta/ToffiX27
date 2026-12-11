#include "RobotMotors.h"       // trida RobotMotors
#include "RobotAudio.h"        // RobotAudio - ton a zvuk vlastni piny motoru, kdyz hraji
#include "hw/AnalogMux.h"      // hw::analogMux - proudy motoru z tiku (modul robota)
#include "hw/Motors.h"         // hw::motors - motory, ovlada jen tik (modul robota)

// Vykon jen ulozi jako jedno slovo; provede ho tik.
void RobotMotors::pwr(int pwrL, int pwrR) {
  int8_t left = (int8_t)constrain(pwrL, -100, 100);
  int8_t right = (int8_t)constrain(pwrR, -100, 100);
  leftPercent = left;
  rightPercent = right;
  request = ((uint32_t)(uint8_t)left << 8) | (uint8_t)right;
}

// Brzda obou motoru.
void RobotMotors::stop() {
  pwr(0, 0);
}

// Nenulovy povel ukonci ton. Kdyz hraje ton nebo zvuk (nebo na nej ceka pozadavek), piny patri preruseni zvuku:
// tik jen preda vykon pro mixovani a povel posle znovu, az zvuk skonci.
// Nenulovy povel: probudit drivery (hw::motors.enable pokracuje v dalsich tikech), pak poslat vykon pri kazde zmene.
// Nulovy povel po jizde nebo zvuku: zabrzdit a uspat az po SLEEP_DELAY_MS (hw::motors.disable); zrusi i probouzeni.
void __not_in_flash_func(RobotMotors::tick)(RobotAudio &audio) {
  uint32_t command = request;
  int8_t left = (int8_t)(uint8_t)(command >> 8);
  int8_t right = (int8_t)(uint8_t)command;
  bool moving = left != 0 || right != 0;
  audio.setBase(left, right);
  if (moving && audio.toneActive()) audio.stopTones();
  if (audio.playing()) {
    driveActive = true;
    appliedRequest = NOT_APPLIED;
    return;
  }
  if (moving) {
    driveActive = true;
    if (!hw::motors.enabled) {
      hw::motors.enable();
      appliedRequest = NOT_APPLIED;
      return;
    }
    if (command != appliedRequest) {
      hw::motors.set(left, right);
      appliedRequest = command;
    }
  } else if (driveActive) {
    driveActive = false;
    hw::motors.disable();
    appliedRequest = 0;
  }
}

// Proud leveho motoru z tiku (hw::analogMux, 1 mV na IPROPI = 1 mA).
int RobotMotors::leftCurrent() const {
  return (int)hw::analogMux.leftCurrentMa;
}

// Proud praveho motoru z tiku.
int RobotMotors::rightCurrent() const {
  return (int)hw::analogMux.rightCurrentMa;
}
