#include "ToffiWifi.h"  // trida ToffiWifi + globalni instance
#include <string.h>     // strncpy

ToffiWifi Wifi;

// Pozadavek na vlastni sit; WiFi spusti core 0.
void ToffiWifi::begin(const char *name) {
  strncpy(robotName, name, sizeof(robotName) - 1);
  requestedMode = 1;
}

// Pozadavek na pripojeni do site; WiFi spusti core 0.
void ToffiWifi::begin(const char *name, const char *ssid, const char *password, IPAddress ip) {
  strncpy(robotName, name, sizeof(robotName) - 1);
  strncpy(networkSsid, ssid, sizeof(networkSsid) - 1);
  strncpy(networkPassword, password, sizeof(networkPassword) - 1);
  networkIp = ip;
  requestedMode = 2;
}

// Kruhovy buffer: head = kam se zapise, tail = odkud se cte; jeden zapisovatel a jeden ctenar na ruznych jadrech.
size_t ToffiWifi::write(uint8_t character) {
  size_t next = (outputHead + 1) % OUTPUT_SIZE;
  if (next == outputTail) return 0;  // plno - program se nesmi zastavit kvuli pomale strance
  output[outputHead] = (char)character;
  outputHead = next;
  return 1;
}

// Zapis po znacich, skonci u plneho bufferu.
size_t ToffiWifi::write(const uint8_t *buffer, size_t size) {
  size_t written = 0;
  while (written < size && write(buffer[written])) written++;
  return written;
}

// Vybere text pro stranku.
size_t ToffiWifi::takeOutput(char *target, size_t size) {
  size_t count = 0;
  while (count < size && outputTail != outputHead) {
    target[count++] = output[outputTail];
    outputTail = (outputTail + 1) % OUTPUT_SIZE;
  }
  return count;
}

// Radek z terminalu + konec radku; co se nevejde, zahodi se.
void ToffiWifi::pushInput(const char *text) {
  for (const char *p = text;; p++) {
    char character = *p ? *p : '\n';
    size_t next = (inputHead + 1) % INPUT_SIZE;
    if (next == inputTail) return;
    input[inputHead] = character;
    inputHead = next;
    if (!*p) return;
  }
}

// Pocet neprectenych znaku.
int ToffiWifi::available() {
  return (int)((inputHead + INPUT_SIZE - inputTail) % INPUT_SIZE);
}

// Jeden znak z terminalu.
int ToffiWifi::read() {
  if (inputTail == inputHead) return -1;
  uint8_t character = (uint8_t)input[inputTail];
  inputTail = (inputTail + 1) % INPUT_SIZE;
  return character;
}

// Dalsi znak bez precteni.
int ToffiWifi::peek() {
  if (inputTail == inputHead) return -1;
  return (uint8_t)input[inputTail];
}

// Radek do konce radku (stranka posila cely radek najednou).
String ToffiWifi::readLine() {
  String line = readStringUntil('\n');
  line.trim();
  return line;
}

// Zprava do fronty pro stranky; plna fronta zpravu odmitne (program nikdy neceka).
bool ToffiWifi::writeData(const void *data, size_t length) {
  return dataOut.push(data, length, DATA_MAX);
}

// Delka dalsi prijate zpravy.
size_t ToffiWifi::dataAvailable() {
  return dataIn.nextLength();
}

// Dalsi prijata zprava; delsi nez buffer se zkrati.
size_t ToffiWifi::readData(void *buffer, size_t size) {
  return dataIn.read(buffer, size, true);
}
