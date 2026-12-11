#include "RobotLeds.h"       // trida RobotLeds
#include "hw/LedStrip.h"     // hw::ledStrip - WS2812 pres PIO (modul robota), posila jen tik

// Ulozi barvu LED ze tri slozek.
void RobotLeds::setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b) {
  setPixelColor(n, Color(r, g, b));
}

// Ulozi barvu LED 0xRRGGBB (bez jasu, ten se prepocita az pri odeslani).
void RobotLeds::setPixelColor(uint16_t n, uint32_t c) {
  if (n >= COUNT) return;
  pixels[n] = c & 0xFFFFFF;
}

// Nastavi vsechny LED na jednu barvu.
void RobotLeds::fill(uint32_t c) {
  for (uint8_t i = 0; i < COUNT; i++) setPixelColor(i, c);
}

// Zhasne vsechny LED.
void RobotLeds::clear() {
  for (uint8_t i = 0; i < COUNT; i++) pixels[i] = 0;
}

// Jas LED programu.
void RobotLeds::setBrightness(uint8_t b) {
  brightness = b;
}

// Nastaveny jas LED programu.
uint8_t RobotLeds::getBrightness() const {
  return brightness;
}

// Barva nastavena programem.
uint32_t RobotLeds::getPixelColor(uint16_t n) const {
  if (n >= COUNT) return 0;
  return pixels[n];
}

// Pozadavek se nejdriv zrusi, pak se zapisou barvy a nakonec se pozadavek nastavi - tik (prerusi program kdykoli)
// tak nikdy nevezme napul prepsane barvy.
void RobotLeds::requestShow() {
  showRequest = false;
  for (uint8_t i = 0; i < COUNT; i++) pendingPixels[i] = pixels[i];
  pendingBrightness = brightness;
  showRequest = true;
}

// Barvy programu jen kdyz LED patri programu.
void RobotLeds::show() {
  if (!programOwnsLeds) return;
  requestShow();
}

// Po spusteni tik hned ukaze barvy, ktere si program uz pripravil; jinak cislo programu.
void RobotLeds::handOver(bool programOwns, int programNumber) {
  signalShown = false;
  if (!programOwns) shownProgram = programNumber;
  programOwnsLeds = programOwns;
  if (programOwns) requestShow();
  else libraryDirty = true;
}

// Ukazatel WiFi; prekresli se jen pri zmene a jen kdyz LED ukazuji cislo programu (rozhodne tik).
void RobotLeds::setWifiIndicator(bool on) {
  if (on == wifiIndicatorOn) return;
  wifiIndicatorOn = on;
  libraryDirty = true;
}

// Signal knihovny (odpocet, potvrzeni) jen kdyz LED nepatri programu.
void RobotLeds::showSignal(uint8_t red, uint8_t green, uint8_t blue) {
  if (programOwnsLeds) return;
  uint32_t grb = ((uint32_t)green << 16) | ((uint32_t)red << 8) | (uint32_t)blue;
  for (uint8_t i = 0; i < COUNT; i++) signalColors[i] = grb;
  signalShown = true;
  libraryDirty = true;
}

// Signal na casti LED (odpocet se zuzuje ke stredu), ostatni zhasnute.
void RobotLeds::showSignalRange(uint8_t first, uint8_t last, uint8_t red, uint8_t green, uint8_t blue) {
  if (programOwnsLeds) {
    return;
  }
  uint32_t grb = ((uint32_t)green << 16) | ((uint32_t)red << 8) | (uint32_t)blue;
  for (uint8_t i = 0; i < COUNT; i++) {
    signalColors[i] = (i >= first && i <= last) ? grb : 0;
  }
  signalShown = true;
  libraryDirty = true;
}

// Test LED: jedna LED, ostatni zhasnute (stejne jako signal, jen kdyz LED nepatri programu).
void RobotLeds::showOne(uint8_t index, uint8_t red, uint8_t green, uint8_t blue) {
  if (programOwnsLeds) return;
  uint32_t grb = ((uint32_t)green << 16) | ((uint32_t)red << 8) | (uint32_t)blue;
  for (uint8_t i = 0; i < COUNT; i++) signalColors[i] = i == index ? grb : 0;
  signalShown = true;
  libraryDirty = true;
}

// Za behu barvy programu po show() (prepocitane jasem); ve stoji cislo programu, signal nebo ukazatel WiFi pri zmene.
void __not_in_flash_func(RobotLeds::tick)() {
  uint32_t colors[COUNT];
  if (programOwnsLeds) {
    if (!showRequest) return;
    showRequest = false;
    uint32_t scale = (uint32_t)pendingBrightness + 1;  // 255 = beze zmeny
    for (uint8_t i = 0; i < COUNT; i++) {
      uint32_t red = (((pendingPixels[i] >> 16) & 0xFF) * scale) >> 8;
      uint32_t green = (((pendingPixels[i] >> 8) & 0xFF) * scale) >> 8;
      uint32_t blue = ((pendingPixels[i] & 0xFF) * scale) >> 8;
      colors[i] = (green << 16) | (red << 8) | blue;
    }
  } else {
    if (!libraryDirty) return;
    libraryDirty = false;  // zmena behem skladani (WiFi z core 0) se ukaze v dalsim tiku
    if (signalShown) {
      for (uint8_t i = 0; i < COUNT; i++) colors[i] = signalColors[i];
    } else {
      int program = shownProgram;
      for (uint8_t i = 0; i < COUNT; i++) colors[i] = i < program ? PROGRAM_COLOR : 0;
      if (wifiIndicatorOn && program < COUNT) colors[COUNT - 1] = WIFI_COLOR;  // program 8 posledni LED prekryje
    }
  }
  send(colors);
}

// GRB -> slozky pro modul robota, odvysilani a kopie pro stranku.
void RobotLeds::send(const uint32_t *colors) {
  for (uint8_t i = 0; i < COUNT; i++) {
    uint32_t grb = colors[i];
    hw::ledStrip.setPixel(i, (grb >> 8) & 0xFF, (grb >> 16) & 0xFF, grb & 0xFF);
    sent[i] = grb;
  }
  hw::ledStrip.show();
}

// Odeslana barva prevedena z GRB na RGB.
uint32_t RobotLeds::shown(uint16_t n) const {
  if (n >= COUNT) return 0;
  uint32_t grb = sent[n];
  uint32_t green = (grb >> 16) & 0xFF;
  uint32_t red = (grb >> 8) & 0xFF;
  uint32_t blue = grb & 0xFF;
  return (red << 16) | (green << 8) | blue;
}
