#include "RobotAudio.h"        // trida RobotAudio
#include "hw/Motors.h"         // hw::motors - probuzeni driveru pred tonem (modul robota)
#include "hardware/pwm.h"      // pwm_set_gpio_level - EN behem tonu a zvuku
#include "hardware/clocks.h"   // clock_get_hz - rozsah PWM jako hw::Motors
#include "hardware/timer.h"    // timer1_hw, timer_hardware_alarm_* - vlastni alarmy hlasu a zvuku
#include "hardware/irq.h"      // irq_set_priority, PICO_HIGHEST_IRQ_PRIORITY
#include "TickProfile.h"        // audioIsrAdd - delka preruseni zvuku (diagnostika)

/// casovac zvuku - TIMER1 (alarm 0 ma tik obsluhy)
static timer_hw_t *const AUDIO_TIMER = timer1_hw;
/// alarm leveho hlasu; praveho = +1
static const uint VOICE_ALARM_FIRST = 1;
/// alarm nahraneho zvuku
static const uint SOUND_ALARM = 3;
/// stejna frekvence PWM na EN jako hw::Motors
static const uint32_t PWM_FREQUENCY_HZ = 20000;

RobotAudio *RobotAudio::instance = nullptr;

// Vlastni alarm TIMER1 pro kazdy hlas a zvuk (bez fronty alarmu - jeji zalozeni trvalo az 266 us); obsluha na
// volajicim jadru (core 1) s nejvyssi prioritou, nad tikem.
void RobotAudio::init() {
  instance = this;
  pwmWrap = clock_get_hz(clk_sys) / PWM_FREQUENCY_HZ - 1;
  for (uint alarm = VOICE_ALARM_FIRST; alarm <= SOUND_ALARM; alarm++) {
    timer_hardware_alarm_claim(AUDIO_TIMER, alarm);
    timer_hardware_alarm_set_callback(AUDIO_TIMER, alarm, alarmIrq);
    irq_set_priority(timer_hardware_alarm_get_irq_num(AUDIO_TIMER, alarm), PICO_HIGHEST_IRQ_PRIORITY);
  }
}

// Pozadavek se nejdriv zrusi, pak se zapisou hodnoty a nakonec se nastavi - tik nikdy nevezme napul zapsany.
void RobotAudio::requestVoice(uint8_t voice, unsigned int frequency, unsigned long durationMs) {
  voiceRequested[voice] = false;
  voiceFrequency[voice] = (uint16_t)min(frequency, 65535u);
  voiceDurationMs[voice] = durationMs;
  voiceSeq[voice] = requestSeq = requestSeq + 1;
  voiceRequested[voice] = true;
}

// Kazdy motor svuj ton.
void RobotAudio::tone(unsigned int frequencyLeft, unsigned int frequencyRight, unsigned long durationMs) {
  requestVoice(LEFT, frequencyLeft, durationMs);
  requestVoice(RIGHT, frequencyRight, durationMs);
}

// Ton leveho motoru.
void RobotAudio::toneLeft(unsigned int frequency, unsigned long durationMs) {
  requestVoice(LEFT, frequency, durationMs);
}

// Ton praveho motoru.
void RobotAudio::toneRight(unsigned int frequency, unsigned long durationMs) {
  requestVoice(RIGHT, frequency, durationMs);
}

// Ukonceni zrusi i cekajici pozadavky.
void RobotAudio::noTone() {
  voiceRequested[LEFT] = false;
  voiceRequested[RIGHT] = false;
  soundRequested = false;
  stopRequested = true;
}

// Zvuk bez vzorku nebo rychlosti se ignoruje.
void RobotAudio::playSound(const Sound &sound) {
  if (!sound.count || !sound.sampleRate) return;
  soundRequested = false;
  requestedSound = &sound;
  soundSeq = requestSeq = requestSeq + 1;
  soundRequested = true;
}

// Hraje, nebo ceka pozadavek.
bool RobotAudio::playing() const {
  return voiceRequested[LEFT] || voiceRequested[RIGHT] || soundRequested ||
         voices[LEFT].active || voices[RIGHT].active || soundActive;
}

// Ton hraje nebo ceka.
bool RobotAudio::toneActive() const {
  return voiceRequested[LEFT] || voiceRequested[RIGHT] || voices[LEFT].active || voices[RIGHT].active;
}

// Nenulovy vykon motoru ton ukonci (i cekajici pozadavky na ton).
void RobotAudio::stopTones() {
  voiceRequested[LEFT] = false;
  voiceRequested[RIGHT] = false;
  stopVoice(LEFT);
  stopVoice(RIGHT);
}

// Vykon pro mixovani zvuku.
void RobotAudio::setBase(int8_t left, int8_t right) {
  baseLeft = left;
  baseRight = right;
}

// Ukonceni hned; ton a zvuk az s probuzenymi drivery (odlozene uspani zrusi hw::motors.set), v poradi pozadavku.
void __not_in_flash_func(RobotAudio::tick)() {
  if (stopRequested) {
    stopRequested = false;
    stopVoice(LEFT);
    stopVoice(RIGHT);
    stopSound();
  }
  bool voiceWanted = voiceRequested[LEFT] || voiceRequested[RIGHT];
  if (!voiceWanted && !soundRequested) return;
  if (!hw::motors.enabled) {
    hw::motors.enable();  // probouzeni pokracuje v dalsich tikech (hw::motors.poll)
    return;
  }
  // Novy povel rusi odlozene uspani driveru (EN pak nastavi ton nebo zvuk). Kdyz uz neco hraje, uspani naplanovane
  // neni (RobotMotors::tick behem zvuku neuspava) a set() by druhemu hlasu shodil EN - proto jen kdyz nic nehraje.
  if (!voices[LEFT].active && !voices[RIGHT].active && !soundActive) hw::motors.set(0, 0);

  // Zvuk pred tony, kdyz byl pozadovan driv (ton zvuk ukonci), jinak az po nich.
  uint32_t firstVoiceSeq = 0xFFFFFFFF;
  for (uint8_t v = 0; v < 2; v++) {
    if (voiceRequested[v] && voiceSeq[v] < firstVoiceSeq) firstVoiceSeq = voiceSeq[v];
  }
  bool soundFirst = soundRequested && soundSeq < firstVoiceSeq;
  if (soundFirst) {
    soundRequested = false;
    startSound(*requestedSound);
  }
  for (uint8_t v = 0; v < 2; v++) {
    if (!voiceRequested[v]) continue;
    voiceRequested[v] = false;
    startVoice(v, voiceFrequency[v], voiceDurationMs[v]);
  }
  if (soundRequested) {
    soundRequested = false;
    startSound(*requestedSound);
  }
}

// Prvni termin alarmu za dobu period od ted (cas TIMER1); minuly termin = hned dalsi perioda.
static void armAlarm(uint alarm, uint64_t &nextUs, uint32_t periodUs) {
  while (timer_hardware_alarm_set_target(AUDIO_TIMER, alarm, from_us_since_boot(nextUs))) nextUs += periodUs;
}

// EN na TONE_POWER_PERCENT, PH preklapi vlastni alarm hlasu kazdou pulperiodu; frekvence 0 hlas jen zastavi.
void RobotAudio::startVoice(uint8_t voice, unsigned int frequency, unsigned long durationMs) {
  stopSound();  // ton a nahrany zvuk se nemichaji
  stopVoice(voice);
  if (frequency == 0) return;
  frequency = constrain(frequency, 20u, 10000u);
  ToneVoice &v = voices[voice];
  gpio_put(v.phGpio, 0);
  pwm_set_gpio_level(v.enGpio, (uint16_t)((pwmWrap + 1) * TONE_POWER_PERCENT / 100));
  v.endUs = durationMs ? (time_us_32() + durationMs * 1000) | 1 : 0;  // 0 znamena "bez konce"
  v.halfPeriodUs = 500000 / frequency;
  v.nextUs = timer_time_us_64(AUDIO_TIMER) + v.halfPeriodUs;
  v.active = true;
  uint32_t t0 = time_us_32();
  armAlarm(VOICE_ALARM_FIRST + voice, v.nextUs, v.halfPeriodUs);
  uint32_t dt = time_us_32() - t0;
  if (dt > audioAddMaxUs) audioAddMaxUs = dt;  // diagnostika
}

// Priznak driv nez alarm: preruseni, ktere prijde mezi tim, uz nic nezapise ani nenastavi dalsi termin.
void RobotAudio::stopVoice(uint8_t voice) {
  ToneVoice &v = voices[voice];
  if (!v.active) return;
  v.active = false;
  uint32_t t0 = time_us_32();
  timer_hardware_alarm_cancel(AUDIO_TIMER, VOICE_ALARM_FIRST + voice);
  uint32_t dt = time_us_32() - t0;
  if (dt > audioCancelMaxUs) audioCancelMaxUs = dt;  // diagnostika
  pwm_set_gpio_level(v.enGpio, 0);
}

// Alarm zvuku po vzorcich pricita vzorky k vykonu obou motoru (motory muzou pritom jet).
void RobotAudio::startSound(const Sound &sound) {
  stopVoice(LEFT);
  stopVoice(RIGHT);
  stopSound();
  soundSamples = sound.samples;
  soundCount = sound.count;
  soundIndex = 0;
  soundPeriodUs = 1000000 / sound.sampleRate;
  soundNextUs = timer_time_us_64(AUDIO_TIMER) + soundPeriodUs;
  soundActive = true;
  uint32_t t0 = time_us_32();
  armAlarm(SOUND_ALARM, soundNextUs, soundPeriodUs);
  uint32_t dt = time_us_32() - t0;
  if (dt > audioAddMaxUs) audioAddMaxUs = dt;  // diagnostika
}

// Priznak driv nez alarm; vykon motoru posle tik znovu (RobotMotors::tick, hned po tomto tiku zvuku).
void RobotAudio::stopSound() {
  if (!soundActive) return;
  soundActive = false;
  uint32_t t0 = time_us_32();
  timer_hardware_alarm_cancel(AUDIO_TIMER, SOUND_ALARM);
  uint32_t dt = time_us_32() - t0;
  if (dt > audioCancelMaxUs) audioCancelMaxUs = dt;  // diagnostika
  pwm_set_gpio_level(GPIO_EN1, 0);
  pwm_set_gpio_level(GPIO_EN2, 0);
}

// Vykon jednoho motoru se zvukem: k vykonu se pricte vzorek; kmit je tak velky, kolik se vejde mezi vykon a +-100 %.
void RobotAudio::soundOutput(uint8_t phGpio, uint8_t enGpio, int base, int sample, bool invert) {
  int32_t full = (int32_t)pwmWrap + 1;
  int32_t room = 100 - (base >= 0 ? base : -base);
  int32_t value = base * full / 100 + sample * room * full / 127 * SOUND_POWER_PERCENT / 10000;
  bool forward = (value >= 0) != invert;
  gpio_put(phGpio, forward);
  pwm_set_gpio_level(enGpio, (uint16_t)(value >= 0 ? value : -value));
}

// Spolecna obsluha alarmu hlasu a zvuku (alarm 1, 2 = hlasy, 3 = zvuk); meri delku preruseni pro diagnostiku.
void RobotAudio::alarmIrq(uint alarm) {
  uint32_t startUs = time_us_32();
  if (instance) {
    if (alarm == SOUND_ALARM) instance->soundStep();
    else instance->toneStep(alarm - VOICE_ALARM_FIRST);
  }
  audioIsrAdd(time_us_32() - startUs);
}

// Jeden vzorek zvuku a dalsi termin; po poslednim vzorku motory jedou dal jen vykonem.
void RobotAudio::soundStep() {
  if (!soundActive) return;
  int left = baseLeft, right = baseRight;
  if (soundIndex >= soundCount) {
    soundOutput(GPIO_PH2, GPIO_EN2, left, 0, LEFT_INVERT);
    soundOutput(GPIO_PH1, GPIO_EN1, right, 0, RIGHT_INVERT);
    soundActive = false;
    return;
  }
  int sample = soundSamples[soundIndex];
  soundIndex = soundIndex + 1;
  soundOutput(GPIO_PH2, GPIO_EN2, left, sample, LEFT_INVERT);    // U3 = levy motor
  soundOutput(GPIO_PH1, GPIO_EN1, right, sample, RIGHT_INVERT);  // U2 = pravy motor
  soundNextUs += soundPeriodUs;
  armAlarm(SOUND_ALARM, soundNextUs, soundPeriodUs);
}

// Preklopeni polarity jednoho hlasu a dalsi termin (termin + pulperioda, frekvence neujizdi); po uplynuti delky konec.
void RobotAudio::toneStep(uint8_t voice) {
  ToneVoice &v = voices[voice];
  if (!v.active) return;
  if (v.endUs != 0 && (int32_t)(time_us_32() - v.endUs) >= 0) {
    pwm_set_gpio_level(v.enGpio, 0);
    v.active = false;
    return;
  }
  gpio_xor_mask(1u << v.phGpio);
  v.nextUs += v.halfPeriodUs;
  armAlarm(VOICE_ALARM_FIRST + voice, v.nextUs, v.halfPeriodUs);
}
