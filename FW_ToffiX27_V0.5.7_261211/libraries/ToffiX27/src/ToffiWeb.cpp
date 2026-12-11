#include "ToffiWeb.h"         // verejne API tohoto modulu
#include <WiFi.h>             // WiFi.softAP, WiFi.config, WiFi.beginNoBlock
#include <pico/cyw43_arch.h>  // cyw43_wifi_link_status - stav pripojovani cipu (chyby)
#include <lwip/etharp.h>      // etharp_gratuitous - ohlaseni adresy robota v siti
#include <lwip/netif.h>       // netif_default
#include <WebServer.h>        // WebServer: obsluha HTTP pozadavku
#include <LittleFS.h>          // LittleFS - soubory nahrane do souboroveho systemu (vlastni stranka)
#include "WebSocketServer.h"  // wsBegin, wsPoll, wsBroadcast, wsSend
#include "ToffiWifi.h"        // Wifi - nastaveni site a buffery terminalu
#include "ToffiRobot.h"       // Robot - stav pro stranku, start/stop/program
#include "WebFiles.h"         // WEB_FILES - stranka vlozena v programu (extras/Stranka/build-web.mjs)
#include "Core1Stats.h"       // core1Stats - statistika tiku obsluhy na core 1
#include "Ipc.h"              // ringBuff0to1PushLine - prikazy pro tik na core 1
#include "TickProfile.h"      // rozpad tiku a preruseni zvuku (diagnostika)
#include "ToffiLog.h"         // Log - zaznam tiku pro jedno spojeni
#include "hw/SensorScan.h"    // hw::sensorScan - diagnostika cteni cidel na pozadi
#include "ToffiPark.h"        // parkCore1, releaseCore1 - odstaveni core 1 pri nahravani souboru
#include <Updater.h>          // Update - novy program do souboroveho systemu a predani zavadeci jadra (od 0.5.6)
#include <StreamString.h>     // StreamString - text chyby Updateru

static const uint32_t WIFI_CHECK_MS = 500;      ///< jak casto kontrolovat pripojeni do site
static const uint32_t WIFI_RETRY_MS = 3000;     ///< novy pokus nejdriv takhle po neuspesnem pripojeni (cip hlasi chybu)
static const uint32_t WIFI_JOIN_TIMEOUT_MS = 20000; ///< novy pokus, kdyz se cip do teto doby nepripoji (hledani site a prihlaseni trva nekolik sekund)
static const uint32_t WIFI_ANNOUNCE_MS = 5000;  ///< jak casto ohlasit adresu robota v siti (gratuitous ARP)
static const uint16_t WS_PORT = 81;             ///< WebSocket stranky
static const uint32_t STATUS_PERIOD_MS = 100;   ///< stav robota 10x za sekundu
static const uint32_t TERMINAL_PERIOD_MS = 20;  ///< jak casto posilat text terminalu
static const size_t   TERMINAL_CHUNK = 512;     ///< nejvic znaku terminalu v jedne zprave
static const size_t   HISTORY_SIZE = 2048;      ///< kolik posledniho textu dostane nove otevrena stranka
static const size_t   LOG_HISTORY_SIZE = 1024;  ///< kolik posledniho vypisu knihovny dostane nove otevrena stranka
static const uint32_t PAGE_LED_PERIOD_MS = 2000; ///< LED na desce pri otevrene strance: perioda kratkeho zhasnuti
static const uint32_t PAGE_LED_OFF_MS = 200;     ///< LED na desce pri otevrene strance: jak dlouho je zhasnuta
/// adresy souboru ze souboroveho systemu zacinaji timhle (/fs/index.html = soubor /index.html)
static const char    FS_PREFIX[] = "/fs/";
/// vlastni stranka v souborovem systemu; kdyz existuje, "/" ukaze rozcestnik
static const char    USER_PAGE[] = "/index.html";
/// rozcestnik mezi strankou robota a vlastni strankou (soubor vlozeny v programu)
static const char    HUB_PAGE[] = "/rozcestnik.html";
/// po nahrani noveho programu se robot restartuje az po teto dobe (odpoved strance stihne odejit)
static const uint32_t PROGRAM_REBOOT_DELAY_MS = 500;
/// znacka bloku obrazu programu RP2350 (IMAGE_DEF, PICOBIN_BLOCK_MARKER_START) - musi byt na zacatku obrazu
static const uint32_t PROGRAM_BLOCK_MARKER = 0xffffded3;
/// v kolika prvnich bajtech se znacka hleda (v obrazu jadra Philhower je na bajtu 292)
static const size_t   PROGRAM_MARKER_SEARCH_BYTES = 1024;

static WebServer server(80);
/// 0 = WiFi nespustena, 1 = vlastni sit, 2 = pripojeni do site
static uint8_t  activeMode = 0;
static bool     serverStarted = false;
/// souborovy system je pripojeny
static bool     filesMounted = false;
/// v souborovem systemu je vlastni stranka (zjisti se jednou pri startu - souborovy system se meni jen nahranim, po kterem se robot restartuje)
static bool     userPageExists = false;
static uint32_t lastBeginMs = 0;
static uint32_t lastAnnounceMs = 0;
static uint32_t lastCheckMs = 0;
static uint32_t lastStatusMs = 0;
static uint32_t lastTerminalMs = 0;
static uint32_t ledLastMs = 0;
static bool     ledOn = false;
/// posledni text terminalu (kruhove)
static char     history[HISTORY_SIZE];
static size_t   historyStart = 0;
static size_t   historyLength = 0;
/// posledni text vypisu knihovny z core 1 (kruhove)
static char     logHistory[LOG_HISTORY_SIZE];
static size_t   logHistoryStart = 0;
static size_t   logHistoryLength = 0;
/// kolikrat se robot zacal pripojovat do site
static uint32_t wifiJoins = 0;
/// nejdelsi pruchod loop() na core 0 [us]
static uint32_t core0LoopMaxUs = 0;
/// sestaveny stav robota
static char     statusJson[1600];
/// sestavena zprava terminalu (text po escapovani az 6x delsi)
static char     terminalJson[TERMINAL_CHUNK * 6 + 32];

/**
 * @brief Prida znaky na konec zpravy JSON jako obsah retezce (uvozovky, zpetna lomitka a ridici znaky escapuje).
 * @param target Zprava.
 * @param size Velikost zpravy.
 * @param length Aktualni delka zpravy; posune se.
 * @param text Znaky.
 * @param count Pocet znaku.
 */
static void appendEscaped(char *target, size_t size, size_t &length, const char *text, size_t count) {
  for (size_t i = 0; i < count && length + 7 < size; i++) {
    uint8_t c = (uint8_t)text[i];
    if (c == '"' || c == '\\') {
      target[length++] = '\\';
      target[length++] = (char)c;
    } else if (c == '\n') {
      target[length++] = '\\';
      target[length++] = 'n';
    } else if (c < 0x20) {
      length += snprintf(target + length, size - length, "\\u%04x", c);
    } else {
      target[length++] = (char)c;  // UTF-8 projde beze zmeny
    }
  }
  target[length] = 0;
}

/**
 * @brief Posle text jednomu klientovi (client < 0 = vsem) jako {"type":type,"text":...}.
 * @param type Typ zpravy ("term" = terminal programu, "log" = vypis knihovny).
 * @param client Index klienta, nebo -1 pro vsechny.
 * @param text Znaky.
 * @param count Pocet znaku.
 */
static void sendText(const char *type, int client, const char *text, size_t count) {
  size_t length = snprintf(terminalJson, sizeof(terminalJson), "{\"type\":\"%s\",\"text\":\"", type);
  appendEscaped(terminalJson, sizeof(terminalJson), length, text, count);
  snprintf(terminalJson + length, sizeof(terminalJson) - length, "\"}");
  if (client < 0) wsBroadcast(terminalJson);
  else wsSend((uint8_t)client, terminalJson);
}

/**
 * @brief Posle text terminalu jednomu klientovi (client < 0 = vsem).
 * @param client Index klienta, nebo -1 pro vsechny.
 * @param text Znaky.
 * @param count Pocet znaku.
 */
static void sendTerminal(int client, const char *text, size_t count) {
  sendText("term", client, text, count);
}

/**
 * @brief Ulozi text na konec historie terminalu (nejstarsi se prepise).
 * @param text Znaky.
 * @param count Pocet znaku.
 */
static void addHistory(const char *text, size_t count) {
  for (size_t i = 0; i < count; i++) {
    history[(historyStart + historyLength) % HISTORY_SIZE] = text[i];
    if (historyLength < HISTORY_SIZE) historyLength++;
    else historyStart = (historyStart + 1) % HISTORY_SIZE;
  }
}

/** @brief Smaze historii terminalu a vsem strankam rekne, at smazou vypis. */
static void clearHistory() {
  historyStart = 0;
  historyLength = 0;
  wsBroadcast("{\"type\":\"termclear\"}");
}

/**
 * @brief Nove otevrena stranka dostane historii terminalu po kusech.
 * @param client Index klienta.
 */
static void sendHistory(uint8_t client) {
  char chunk[TERMINAL_CHUNK];
  size_t sent = 0;
  while (sent < historyLength) {
    size_t count = 0;
    while (count < TERMINAL_CHUNK && sent < historyLength) {
      chunk[count++] = history[(historyStart + sent) % HISTORY_SIZE];
      sent++;
    }
    sendTerminal(client, chunk, count);
  }
}

/**
 * @brief Ulozi text vypisu knihovny na konec jeho historie (nejstarsi se prepise).
 * @param text Znaky.
 * @param count Pocet znaku.
 */
static void addLogHistory(const char *text, size_t count) {
  for (size_t i = 0; i < count; i++) {
    logHistory[(logHistoryStart + logHistoryLength) % LOG_HISTORY_SIZE] = text[i];
    if (logHistoryLength < LOG_HISTORY_SIZE) logHistoryLength++;
    else logHistoryStart = (logHistoryStart + 1) % LOG_HISTORY_SIZE;
  }
}

/**
 * @brief Nove otevrena stranka dostane historii vypisu knihovny (po kusech TERMINAL_CHUNK).
 * @param client Index klienta.
 */
static void sendLogHistory(uint8_t client) {
  char chunk[TERMINAL_CHUNK];
  size_t sent = 0;
  while (sent < logHistoryLength) {
    size_t count = 0;
    while (count < TERMINAL_CHUNK && sent < logHistoryLength) {
      chunk[count++] = logHistory[(logHistoryStart + sent) % LOG_HISTORY_SIZE];
      sent++;
    }
    sendText("log", client, chunk, count);
  }
}

// Nejdelsi pruchod loop() na core 0.
void webTrackCore0Loop(uint32_t loopUs) {
  if (loopUs > core0LoopMaxUs) core0LoopMaxUs = loopUs;
}

/** @brief Slozi stav robota do statusJson. */
static void buildStatus() {
  size_t n = 0;
  size_t size = sizeof(statusJson);
  n += snprintf(statusJson + n, size - n,
                "{\"type\":\"status\",\"name\":\"%s\",\"userPage\":%s,\"ms\":%lu,\"program\":%d,\"programCount\":%d,\"running\":%s,"
                "\"rssi\":%ld,\"button\":%s,\"batteryMv\":%d,\"light\":%s,\"position\":%d,\"lineVisible\":%s,"
                "\"core1Ticks\":%lu,\"core1LateMaxUs\":%lu,\"core1MissedTicks\":%lu,\"core1WorkMaxUs\":%lu,"
                "\"clients\":%d,\"freeHeap\":%lu,\"wifiJoins\":%lu,\"core0LoopMaxUs\":%lu,"
                "\"ringOverrun0to1\":%lu,\"ringOverrun1to0\":%lu,\"sensors\":[",
                Wifi.name(), userPageExists ? "true" : "false", (unsigned long)millis(), (int)Robot.program, Robot.programCount(),
                Robot.runningNow ? "true" : "false", Wifi.requestedMode == 2 ? (long)WiFi.RSSI() : 0L, Robot.button.pressed() ? "true" : "false",
                Robot.battery.millivolts(), Robot.sensors.isLightOn() ? "true" : "false", Robot.sensors.position(),
                Robot.sensors.lineVisible() ? "true" : "false",
                (unsigned long)core1Stats.ticks, (unsigned long)core1Stats.lateMaxUs,
                (unsigned long)core1Stats.missedTicks, (unsigned long)core1Stats.workMaxUs,
                (int)wsClientCount(), (unsigned long)rp2040.getFreeHeap(), (unsigned long)wifiJoins,
                (unsigned long)core0LoopMaxUs, (unsigned long)ringBuff0to1GetOverrun(), (unsigned long)ringBuff1to0GetOverrun());
  for (int k = 0; k < RobotSensors::COUNT; k++) {
    n += snprintf(statusJson + n, size - n, k ? ",%d" : "%d", Robot.sensors.read(k));
  }
  n += snprintf(statusJson + n, size - n, "],\"raw\":[");
  for (int k = 0; k < RobotSensors::COUNT; k++) {
    n += snprintf(statusJson + n, size - n, k ? ",%d" : "%d", Robot.sensors.readRaw(k));
  }
  // Rozpad tiku (nejdelsi doba casti) a preruseni zvuku - diagnostika
  n += snprintf(statusJson + n, size - n, "],\"profile\":[");
  for (int p = 0; p < TP_COUNT; p++) {
    n += snprintf(statusJson + n, size - n, p ? ",%lu" : "%lu", (unsigned long)tickPartMaxUs[p]);
  }
  n += snprintf(statusJson + n, size - n,
                "],\"audioIsrMaxUs\":%lu,\"audioIsrTickMaxUs\":%lu,\"audioAddMaxUs\":%lu,\"audioCancelMaxUs\":%lu",
                (unsigned long)audioIsrMaxUs, (unsigned long)audioIsrTickMaxUs,
                (unsigned long)audioAddMaxUs, (unsigned long)audioCancelMaxUs);
  n += snprintf(statusJson + n, size - n,
                ",\"motors\":[%d,%d],\"currentMa\":[%d,%d],\"encoders\":[%ld,%ld],\"distanceMm\":[%ld,%ld],\"leds\":[",
                Robot.motors.left(), Robot.motors.right(), Robot.motors.leftCurrent(), Robot.motors.rightCurrent(),
                Robot.encoders.left(), Robot.encoders.right(), Robot.encoders.leftMm(), Robot.encoders.rightMm());
  for (int i = 0; i < LED_COUNT; i++) {
    n += snprintf(statusJson + n, size - n, i ? ",\"#%06lx\"" : "\"#%06lx\"", (unsigned long)Robot.leds.shown(i));
  }

  // stav zaznamu tiku (Log)
  // cteni cidel na pozadi (od 0.5.5): pripraveno, nejdelsi cekani na konec (us), pocet nedobehnutych cteni
  n += snprintf(statusJson + n, size - n, "],\"sensorScan\":{\"ready\":%s,\"waitMaxUs\":%lu,\"timeouts\":%lu}",
                hw::sensorScan.ready ? "true" : "false", (unsigned long)hw::sensorScan.waitMaxUs,
                (unsigned long)hw::sensorScan.timeouts);
  n += snprintf(statusJson + n, size - n, ",\"log\":");
  if (n < size) n += Log.statusJson(statusJson + n, size - n);
  if (n < size) snprintf(statusJson + n, size - n, "}");
}

/**
 * @brief Prikaz ze stranky: "start" (s odpoctem), "start now" (hned), "stop", "program <cislo>", "term <text>",
 *        "termclear" (smazat terminal), "statsreset" (vynulovat statistiku tiku), "ping", "log on|off|rate N|test N"
 *        (zaznam tiku pro toto spojeni). Start, stop, program a statsreset jdou pres buffer 0->1 do tiku na core 1,
 *        na hardware ani stav programu core 0 nesaha.
 * @param client Index klienta.
 * @param text Text prikazu.
 */
static void onWsText(uint8_t client, const char *text) {
  // start, stop a cislo programu vyridi tik na core 1 (jako prikazy programu u firmware robota)
  if (strcmp(text, "start") == 0 || strcmp(text, "start now") == 0 || strcmp(text, "stop") == 0 ||
      strncmp(text, "program ", 8) == 0) ringBuff0to1PushLine(text);
  else if (strncmp(text, "log ", 4) == 0) {
    if (!Log.command(client, text + 4)) Serial.printf("web: neznamy prikaz zaznamu '%s'\n", text);
  }
  else if (strncmp(text, "term ", 5) == 0) Wifi.pushInput(text + 5);
  else if (strcmp(text, "termclear") == 0) clearHistory();
  else if (strcmp(text, "ping") == 0) return;  // stranka zije (hlida WebSocketServer)
  else if (strcmp(text, "statsreset") == 0) {
    ringBuff0to1PushLine("r");  // statistiku tiku nuluje jen core 1
    core0LoopMaxUs = 0;         // nejdelsi pruchod core 0 nuluje core 0
  }
  else if (strncmp(text, "test ", 5) == 0) ringBuff0to1PushLine(text);  // test hardwaru vykona tik na core 1
  else Serial.printf("web: neznamy prikaz '%s'\n", text);
}

/**
 * @brief Binarni ramec od stranky = zprava datoveho kanalu pro program (Wifi.readData na core 1).
 * @param client Index klienta.
 * @param data Data zpravy.
 * @param length Delka (B).
 */
static void onWsBinary(uint8_t client, const uint8_t *data, size_t length) {
  (void)client;
  if (!Wifi.pushIncomingData(data, length)) Serial.printf("web: zprava pro program (%u B) zahozena - plna fronta\n", (unsigned)length);
}

/**
 * @brief Zpravy datoveho kanalu od programu (Wifi.writeData) posle vsem otevrenym strankam jako binarni ramce.
 *        Zpravu posle, az maji vsechny stranky v odesilaci fronte misto (zapis tak nikdy neblokuje core 0);
 *        bez otevrene stranky zpravy zahodi. Nejvic MAX_DATA_PER_POLL zprav za jeden pruchod.
 */
static void sendProgramData() {
  static const int MAX_DATA_PER_POLL = 8;
  static uint8_t message[ToffiWifi::DATA_MAX];
  for (int n = 0; n < MAX_DATA_PER_POLL; n++) {
    size_t length = Wifi.outgoingDataLength();
    if (length == 0) return;
    if (!serverStarted || wsClientCount() == 0) {
      Wifi.dropOutgoingData();
      continue;
    }
    for (uint8_t client = 0; client < WS_MAX_CLIENTS; client++) {
      if (wsActive(client) && wsWritable(client) < (int)length + 4) return;  // nektera stranka nestiha - pozdeji
    }
    Wifi.takeOutgoingData(message, sizeof(message), true);
    for (uint8_t client = 0; client < WS_MAX_CLIENTS; client++) {
      if (wsActive(client)) wsSendBinary(client, message, length);
    }
  }
}

/**
 * @brief Zaznam tiku (Log) posle jen spojeni, ktere ho zapnulo; ramec jen kdyz se vejde do odesilaci fronty spojeni
 *        (zapis tak nikdy neblokuje core 0). Nejvic MAX_LOG_FRAMES_PER_POLL ramcu za jeden pruchod.
 * @param nowMs Cas (ms).
 */
static void sendLogFrames(uint32_t nowMs) {
  static const int MAX_LOG_FRAMES_PER_POLL = 4;
  static uint8_t frame[ToffiLog::FRAME_MAX_BYTES];
  for (int n = 0; n < MAX_LOG_FRAMES_PER_POLL; n++) {
    const size_t bytes = Log.frameBytes(nowMs);
    if (bytes == 0) return;
    const uint8_t client = Log.client();
    if (!serverStarted || !wsActive(client)) {
      Log.clientDisconnected(client);
      return;
    }
    if (wsWritable(client) < (int)bytes + 8) return;  // spojeni nestiha - pozdeji
    const size_t length = Log.takeFrame(frame, sizeof(frame));
    if (length > 0) wsSendBinary(client, frame, length);
  }
}

/**
 * @brief Po pripojeni stranky poslat historii terminalu a hned stav.
 * @param client Index klienta.
 * @param connected true = pripojen, false = odpojen.
 */
static void onWsConnection(uint8_t client, bool connected) {
  Wifi.clientCount = wsClientCount();
  if (!connected) {
    Log.clientDisconnected(client);  // odesel adresat zaznamu tiku: zaznam konci
    return;
  }
  sendHistory(client);
  sendLogHistory(client);
  buildStatus();
  wsSend(client, statusJson);
}

/**
 * @brief Typ obsahu souboru podle pripony (pro soubory ze souboroveho systemu).
 * @param path Cesta k souboru.
 * @return Typ obsahu pro hlavicku Content-Type.
 */
static const char *contentTypeFor(const String &path) {
  static const struct { const char *extension; const char *type; } TYPES[] = {
    {".html", "text/html; charset=utf-8"}, {".htm", "text/html; charset=utf-8"}, {".css", "text/css"},
    {".js", "text/javascript"}, {".json", "application/json"}, {".txt", "text/plain; charset=utf-8"},
    {".svg", "image/svg+xml"}, {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"},
    {".gif", "image/gif"}, {".ico", "image/x-icon"}, {".woff2", "font/woff2"}, {".woff", "font/woff"},
  };
  String lower = path;
  lower.toLowerCase();
  for (const auto &entry : TYPES) {
    if (lower.endsWith(entry.extension)) return entry.type;
  }
  return "application/octet-stream";
}

/**
 * @brief Posle soubor ze souboroveho systemu (adresa /fs/...; /fs/ = /fs/index.html).
 * @param uri Adresa pozadavku zacinajici FS_PREFIX.
 * @return true kdyz soubor existuje a byl poslan.
 */
static bool sendUserFile(const String &uri) {
  if (!filesMounted) return false;
  String path = uri.substring(sizeof(FS_PREFIX) - 2);  // "/fs/x" -> "/x"
  if (path.endsWith("/")) path += "index.html";
  File file = LittleFS.open(path, "r");
  if (!file || file.isDirectory()) return false;
  server.sendHeader("Cache-Control", "no-cache");
  server.streamFile(file, contentTypeFor(path));
  file.close();
  return true;
}

/**
 * @brief Soubor stranky podle adresy: "/" = rozcestnik (je-li vlastni stranka) nebo stranka robota, /fs/... = soubor
 *        ze souboroveho systemu, jinak soubor vlozeny v programu; neznamy = 404.
 */
static void handleFile() {
  String path = server.uri();
  if (path.startsWith(FS_PREFIX)) {
    if (!sendUserFile(path)) server.send(404, "text/plain", "Nenalezeno");
    return;
  }
  if (path == "/") path = userPageExists ? HUB_PAGE : "/index.html";
  for (size_t i = 0; i < WEB_FILE_COUNT; i++) {
    if (path == WEB_FILES[i].path) {
      server.sendHeader("Cache-Control", "no-cache");
      server.send_P(200, WEB_FILES[i].contentType, (const char *)WEB_FILES[i].data, WEB_FILES[i].size);
      return;
    }
  }
  server.send(404, "text/plain", "Nenalezeno");
}

// ====== Soubory souboroveho systemu ze stranky soubory.html (od 0.5.5) ======
// Zapis do flash pozastavi core 1 (tik obsluhy) - meni se jen ve stoji (program nebezi).

/// nejdelsi cesta souboru (vcetne lomitek)
static const size_t FILE_PATH_MAX = 96;
/// nejdelsi cekani na odstaveni core 1 (us) - core 1 muze byt prave v tiku obsluhy
static const uint32_t PARK_TIMEOUT_US = 5000;
/// po teto dobe bez nahravani a mazani se core 1 pusti sam (stranka spadla nebo neposlala konec)
static const uint32_t PARK_IDLE_RELEASE_MS = 2000;
/// posledni nahravani nebo mazani (ms)
static uint32_t lastFileActivityMs = 0;
/// rozpracovany nahravany soubor
static File   uploadFile;
/// chyba nahravani (prazdna = v poradku)
static String uploadError;

/**
 * @brief Smi se soubory menit?
 * @param why Vystup: proc ne.
 * @return true kdyz je souborovy system pripojeny a program nebezi.
 */
static bool filesWritable(String &why) {
  if (!filesMounted) {
    why = "souborovy system robota neni pripraveny (Pripravit souborovy system na strance Soubory)";
    return false;
  }
  if (Robot.runningNow) {
    why = "robot jede - soubory jdou menit jen ve stoji";
    return false;
  }
  return true;
}

/**
 * @brief Odstavi core 1 na dobu nahravani (ToffiPark) a zapamatuje cas posledni prace se soubory.
 * @param why Vystup: proc ne.
 * @return true kdyz core 1 stoji a do flash se smi zapisovat.
 */
static bool parkForFiles(String &why) {
  lastFileActivityMs = millis();
  if (parkCore1(PARK_TIMEOUT_US)) {
    return true;
  }
  why = "jadro programu nejde odstavit - zkus znovu";
  return false;
}

/**
 * @brief Je cesta souboru pouzitelna? Zacina lomitkem, bez "..", ne prilis dlouha.
 * @param path Cesta.
 * @return true kdyz ano.
 */
static bool filePathValid(const String &path) {
  return path.length() > 1 && path.length() <= FILE_PATH_MAX && path[0] == '/' && path.indexOf("..") < 0 && !path.endsWith("/");
}

/**
 * @brief Pripoji do JSON vsechny soubory slozky a podslozek ({"path":"/a.js","size":12},...).
 * @param folder Slozka ("/" nebo "/podslozka").
 * @param json Vystup.
 * @param first Je dalsi polozka prvni (bez carky)?
 */
static void listFolder(const String &folder, String &json, bool &first) {
  Dir dir = LittleFS.openDir(folder);
  while (dir.next()) {
    String path = folder == "/" ? "/" + dir.fileName() : folder + "/" + dir.fileName();
    if (dir.isDirectory()) {
      listFolder(path, json, first);
      continue;
    }
    if (!first) json += ",";
    first = false;
    json += "{\"path\":\"" + path + "\",\"size\":" + String((unsigned long)dir.fileSize()) + "}";
  }
}

/** @brief Seznam souboru, misto ve flash a jestli jdou menit (GET /api/files). */
static void handleFileList() {
  String why;
  const bool writable = filesWritable(why);
  String json = "{\"mounted\":";
  json += filesMounted ? "true" : "false";
  json += ",\"writable\":";
  json += writable ? "true" : "false";
  json += ",\"why\":\"" + why + "\"";
  if (filesMounted) {
    FSInfo info;
    LittleFS.info(info);
    json += ",\"totalBytes\":" + String((unsigned long)info.totalBytes) + ",\"usedBytes\":" + String((unsigned long)info.usedBytes);
  }
  json += ",\"files\":[";
  if (filesMounted) {
    bool first = true;
    listFolder("/", json, first);
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-cache");
  server.send(200, "application/json", json);
}

/** @brief Data nahravaneho souboru po castech (POST /api/upload?path=/cesta, telo multipart). */
static void handleUploadData() {
  HTTPUpload &upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    uploadError = "";
    const String path = server.arg("path");
    if (!filesWritable(uploadError)) return;
    if (!filePathValid(path)) {
      uploadError = "neplatna cesta souboru";
      return;
    }
    if (!parkForFiles(uploadError)) return;   // core 1 stoji po celou dobu nahravani (pusti ho /api/files-done)
    uploadFile = LittleFS.open(path, "w");   // chybejici slozky LittleFS zalozi sam
    if (!uploadFile) uploadError = "soubor nejde zalozit";
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    lastFileActivityMs = millis();
    if (uploadFile && uploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
      uploadError = "zapis selhal (plno?)";
      uploadFile.close();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (uploadFile) uploadFile.close();
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (uploadFile) uploadFile.close();
    uploadError = "nahravani preruseno";
  }
}

/** @brief Odpoved po nahrani souboru; vlastni stranka (index.html) se zjisti znovu. */
static void handleUploadDone() {
  userPageExists = filesMounted && LittleFS.exists(USER_PAGE);
  if (uploadError.length() > 0) {
    server.send(409, "text/plain", uploadError);
    return;
  }
  server.send(200, "text/plain", "ok");
}

/** @brief Smaze soubor (POST /api/delete?path=/cesta); vlastni stranka se zjisti znovu. */
static void handleFileDelete() {
  String why;
  const String path = server.arg("path");
  if (!filesWritable(why) || !parkForFiles(why)) {
    server.send(409, "text/plain", why);
    return;
  }
  if (!filePathValid(path) || !LittleFS.remove(path)) {
    server.send(404, "text/plain", "soubor nejde smazat");
    return;
  }
  userPageExists = LittleFS.exists(USER_PAGE);
  server.send(200, "text/plain", "ok");
}

/** @brief Konec nahravani a mazani (POST /api/files-done): pusti odstaveny core 1. */
static void handleFilesDone() {
  releaseCore1();
  server.send(200, "text/plain", "ok");
}

/**
 * @brief Pripravi souborovy system znovu (POST /api/format, od 0.5.7): smaze vsechny soubory a zalozi prazdny system.
 *        Pro nove Pico (system jeste neni) nebo vymazani vseho. Jen ve stoji, core 1 stoji po dobu zapisu.
 */
static void handleFormat() {
  if (Robot.runningNow) {
    server.send(409, "text/plain", "robot jede - souborovy system jde pripravit jen ve stoji");
    return;
  }
  String why;
  if (!parkForFiles(why)) {
    server.send(409, "text/plain", why);
    return;
  }
  if (filesMounted) {
    LittleFS.end();
  }
  const bool formatted = LittleFS.format();
  filesMounted = formatted && LittleFS.begin();
  userPageExists = false;
  releaseCore1();
  if (!filesMounted) {
    server.send(500, "text/plain", "souborovy system se nepodarilo pripravit");
    return;
  }
  Serial.println("souborovy system pripraven (prazdny)");
  server.send(200, "text/plain", "ok");
}

// ====== Novy program pres stranku (od 0.5.6) ======

/// chyba nahravani programu (prazdna = v poradku)
static String programError;
/// prvni blok programu uz prosel kontrolou
static bool   programChecked = false;
/// kdy se robot restartuje s novym programem (0 = nerestartuje se)
static uint32_t programRebootAtMs = 0;

/**
 * @brief Je zacatek souboru program pro tento cip? Bud zabaleny gzip (rozbali zavadec jadra), nebo obraz RP2350:
 *        prvni slovo je adresa zasobniku v RAM (0x2000xxxx) a v prvnich bajtech je znacka bloku obrazu.
 * @param data Prvni blok souboru.
 * @param length Delka bloku (B).
 * @return true kdyz soubor vypada jako program.
 */
static bool programHeaderValid(const uint8_t *data, size_t length) {
  if (length >= 2 && data[0] == 0x1f && data[1] == 0x8b) {
    return true;
  }
  if (length < 8 || data[3] != 0x20) {
    return false;
  }
  const size_t searchBytes = length < PROGRAM_MARKER_SEARCH_BYTES ? length : PROGRAM_MARKER_SEARCH_BYTES;
  for (size_t i = 0; i + 4 <= searchBytes; i += 4) {
    const uint32_t word = (uint32_t)data[i] | ((uint32_t)data[i + 1] << 8) | ((uint32_t)data[i + 2] << 16) | ((uint32_t)data[i + 3] << 24);
    if (word == PROGRAM_BLOCK_MARKER) {
      return true;
    }
  }
  return false;
}

/**
 * @brief Text chyby Updateru jadra.
 * @return Popis chyby.
 */
static String updaterErrorText() {
  StreamString text;
  Update.printError(text);
  text.trim();
  return "zapis programu selhal: " + text;
}

/**
 * @brief Data noveho programu po castech (POST /api/program, telo multipart, soubor .bin nebo .bin.gz): kontrola zacatku,
 *        zapis do souboroveho systemu (firmware.bin), na konci predani zavadeci jadra. Core 1 stoji po celou dobu.
 */
static void handleProgramData() {
  HTTPUpload &upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    programError = "";
    programChecked = false;
    if (!filesWritable(programError)) {
      return;
    }
    if (!parkForFiles(programError)) {
      return;
    }
    FSInfo info;
    LittleFS.info(info);
    if (!Update.begin(info.totalBytes - info.usedBytes, U_FLASH)) {
      programError = updaterErrorText();
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    lastFileActivityMs = millis();
    if (programError.length() > 0) {
      return;
    }
    if (!programChecked) {
      programChecked = true;
      if (!programHeaderValid(upload.buf, upload.currentSize)) {
        programError = "soubor neni program pro Toffi X27 (.bin nebo .bin.gz z prekladu)";
        Update.end();   // zrusi rozpracovany zapis, zavadec nic nedostane
        return;
      }
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      programError = updaterErrorText();
      Update.end();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (programError.length() > 0) {
      return;
    }
    if (!programChecked) {
      programError = "prazdny soubor";
      Update.end();
      return;
    }
    if (!Update.end(true)) {   // true = velikost podle prijatych dat; pri uspechu preda soubor zavadeci (picoOTA)
      programError = updaterErrorText();
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    programError = "nahravani preruseno";
  }
}

/** @brief Odpoved po nahrani programu; pri uspechu robot za chvili restartuje a zavadec program prepise. */
static void handleProgramDone() {
  if (programError.length() > 0) {
    releaseCore1();
    server.send(409, "text/plain", programError);
    return;
  }
  server.send(200, "text/plain", "ok");
  programRebootAtMs = millis() + PROGRAM_REBOOT_DELAY_MS;
  Serial.println("novy program prijat, restart");
}

/** @brief Stav robota jako JSON. */
static void handleStatus() {
  buildStatus();
  server.sendHeader("Cache-Control", "no-cache");
  server.send(200, "application/json", statusJson);
}

/** @brief Spusti HTTP a WebSocket (jednou, az je WiFi). */
static void startServer() {
  if (serverStarted) return;
  server.on("/status", handleStatus);
  server.on("/api/files", HTTP_GET, handleFileList);                         // soubory.html (od 0.5.5)
  server.on("/api/upload", HTTP_POST, handleUploadDone, handleUploadData);
  server.on("/api/delete", HTTP_POST, handleFileDelete);
  server.on("/api/files-done", HTTP_POST, handleFilesDone);
  server.on("/api/program", HTTP_POST, handleProgramDone, handleProgramData);  // novy program (od 0.5.6)
  server.on("/api/format", HTTP_POST, handleFormat);                          // pripravit souborovy system (od 0.5.7)
  server.onNotFound(handleFile);
  server.begin();
  wsBegin(WS_PORT, onWsText, onWsConnection);
  wsOnBinary(onWsBinary);
  serverStarted = true;
}

/** @brief Zahaji pripojeni do site s pevnou adresou bez blokovani; brana = adresa s posledni cislici 1. */
static void beginStation() {
  IPAddress gateway(Wifi.networkIp[0], Wifi.networkIp[1], Wifi.networkIp[2], 1);
  WiFi.config(Wifi.networkIp, gateway, gateway, IPAddress(255, 255, 255, 0));
  WiFi.beginNoBlock(Wifi.networkSsid, Wifi.networkPassword);
  // Bez usporneho rezimu: jinak cip bez provozu (zadna stranka) uspava radio a hotspot ho obcas odpoji.
  WiFi.noLowPowerMode();
  lastBeginMs = millis();
  wifiJoins++;
}

/**
 * @brief Ohlasi adresu robota v siti (gratuitous ARP). S pevnou adresou robot po pripojeni sam nic neposila a WiFi,
 *        ktera na dotazy ARP odpovida za klienty, by o nem nevedela - stranka by se neotevrela.
 *        Prevzato z drivejsi verze.
 */
static void announceAddress() {
  lastAnnounceMs = millis();
  if (!netif_default) return;
  cyw43_arch_lwip_begin();
  etharp_gratuitous(netif_default);
  cyw43_arch_lwip_end();
}

/** @brief Spusti WiFi podle pozadavku z Wifi.begin(). */
static void startWifi() {
  activeMode = Wifi.requestedMode;
  WiFi.setHostname(Wifi.robotName);
  if (activeMode == 1) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(Wifi.robotName);
    Serial.printf("WiFi: vlastni sit %s, adresa %s\n", Wifi.robotName, WiFi.softAPIP().toString().c_str());
    Wifi.isConnected = true;
    startServer();
  } else {
    WiFi.mode(WIFI_STA);
    beginStation();
    Serial.printf("WiFi: pripojuji k %s, adresa %s\n", Wifi.networkSsid, Wifi.networkIp.toString().c_str());
  }
}

/**
 * @brief Nazev stavu spojeni cipu CYW43 pro vypis.
 * @param link Vysledek cyw43_wifi_link_status().
 * @return Nazev stavu.
 */
static const char *linkName(int link) {
  switch (link) {
    case CYW43_LINK_DOWN:    return "nepripojeno nebo se pripojuje";
    case CYW43_LINK_JOIN:    return "pripojeno";
    case CYW43_LINK_FAIL:    return "pripojeni selhalo";
    case CYW43_LINK_NONET:   return "sit nenalezena";
    case CYW43_LINK_BADAUTH: return "spatne heslo";
    default:                 return "neznamy";
  }
}

/**
 * @brief Hlida pripojeni do site podle sily signalu (WiFi.status() s pevnou adresou hlasi "pripojeno",
 *        jakmile je nastavena IP, i bez hotspotu); hlasi zmeny a pripojuje znovu.
 */
static void checkStation() {
  int link = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
  // WiFi.connected() (doporuceni knihovny u beginNoBlock) i netif_is_link_up() jsou s pevnou adresou pravda uz od
  // startu (overeno 2026-11-24). Skutecne spojeni pozna radio: sila signalu je pri pripojovani 0, pri chybe -255
  // a jen se spojenim s hotspotem skutecna zaporna hodnota (napr. -40 dBm) - overeno vypisem.
  long rssiNow = WiFi.RSSI();
  bool connected = WiFi.connected() && rssiNow < 0 && rssiNow > -200;
  static int lastLink = 99;      // posledni vypsany stav cipu
  static long lastRssi = 0;      // posledni zmerena sila signalu za pripojeni (pro vypis pri ztrate)
  static uint32_t connectedAtMs = 0;
  // pro vypis: JOIN bez signalu je jeste pripojovani
  int shownLink = connected ? CYW43_LINK_JOIN : (link == CYW43_LINK_JOIN ? CYW43_LINK_DOWN : link);
  if (shownLink != lastLink) {
    Serial.printf("WiFi: stav cipu %d (%s), signal %ld dBm\n", shownLink, linkName(shownLink), rssiNow);
    lastLink = shownLink;
  }
  if (connected) lastRssi = rssiNow;
  if (connected && !Wifi.isConnected) {
    connectedAtMs = millis();
    Serial.printf("WiFi pripojeno za %lu ms, adresa %s, signal %ld dBm\n", (unsigned long)(millis() - lastBeginMs),
                  WiFi.localIP().toString().c_str(), lastRssi);
    startServer();
    announceAddress();
  } else if (connected && millis() - lastAnnounceMs >= WIFI_ANNOUNCE_MS) {
    announceAddress();
  } else if (!connected && Wifi.isConnected) {
    Serial.printf("WiFi spojeni ztraceno po %lu s, posledni signal %ld dBm\n",
                  (unsigned long)((millis() - connectedAtMs) / 1000), lastRssi);
    lastBeginMs = millis();
  } else if (!connected && millis() - lastBeginMs >= (link < 0 ? WIFI_RETRY_MS : WIFI_JOIN_TIMEOUT_MS)) {
    Serial.println("WiFi znovu pripojuji");
    WiFi.disconnect();
    beginStation();
  }
  Wifi.isConnected = connected;
}

// Bez formatovani: formatovani zapisuje do flash, a to by zastavilo core 1. Nenaformatovany system = zadna vlastni stranka.
void webInit() {
  LittleFSConfig config;
  config.setAutoFormat(false);
  LittleFS.setConfig(config);
  filesMounted = LittleFS.begin();
  userPageExists = filesMounted && LittleFS.exists(USER_PAGE);
}

// WiFi az na pozadani programu; terminal se vybira vzdy (bez stranky jen do historie), stav jen pro otevrene stranky.
void webPoll() {
  uint32_t nowMs = millis();
  if (activeMode == 0 && Wifi.requestedMode != 0) startWifi();
  if (activeMode == 2 && nowMs - lastCheckMs >= WIFI_CHECK_MS) {
    lastCheckMs = nowMs;
    checkStation();
  }

  if (serverStarted) {
    server.handleClient();
    wsPoll();
  }

  // novy program prijat: po odeslani odpovedi restart, zavadec jadra program prepise (core 1 zustava odstaveny)
  if (programRebootAtMs != 0 && (int32_t)(nowMs - programRebootAtMs) >= 0) {
    rp2040.reboot();
  }

  // odstaveny core 1 (nahravani souboru) pustit, kdyz uz se dlouho nenahrava - stranka mohla spadnout
  if (programRebootAtMs == 0 && core1IsParked() && nowMs - lastFileActivityMs > PARK_IDLE_RELEASE_MS) releaseCore1();

  if (nowMs - lastTerminalMs >= TERMINAL_PERIOD_MS) {
    lastTerminalMs = nowMs;
    char chunk[TERMINAL_CHUNK];
    size_t count;
    while ((count = Wifi.takeOutput(chunk, sizeof(chunk))) > 0) {
      addHistory(chunk, count);
      if (serverStarted && wsClientCount() > 0) sendTerminal(-1, chunk, count);
    }

    // Vypis knihovny z core 1 (buffer 1->0): po USB, do historie a strankam
    count = 0;
    int32_t c;
    while (count < sizeof(chunk) && (c = ringBuff1to0Pop()) >= 0) chunk[count++] = (char)c;
    if (count > 0) {
      Serial.write(chunk, count);
      addLogHistory(chunk, count);
      if (serverStarted && wsClientCount() > 0) sendText("log", -1, chunk, count);
    }
  }

  sendProgramData();     // datovy kanal programu (Wifi.writeData)
  sendLogFrames(nowMs);  // zaznam tiku (Log) jednomu spojeni

  if (serverStarted && wsClientCount() > 0 && nowMs - lastStatusMs >= STATUS_PERIOD_MS) {
    lastStatusMs = nowMs;
    buildStatus();
    wsBroadcast(statusJson);
  }

  // Stav WiFi na LED 8 (posledni LED pasku, jen kdyz program nebezi): rychle blika = pripojuje se, pomalu = na WiFi,
  // sviti a kazde 2 s na 200 ms zhasne = otevrena stranka, nesviti = WiFi nepozadovana.
  // LED primo na desce Pico W se nepouziva - ovlada ji WiFi cip a jeji prepinani muze rusit WiFi.
  if (activeMode == 0) return;
  bool on;
  if (Wifi.isConnected && wsClientCount() > 0) {
    on = nowMs % PAGE_LED_PERIOD_MS >= PAGE_LED_OFF_MS;
  } else {
    uint32_t halfPeriodMs = Wifi.isConnected ? 500 : 100;
    if (nowMs - ledLastMs >= halfPeriodMs) {
      ledLastMs = nowMs;
      ledOn = !ledOn;
    }
    on = ledOn;
  }
  Robot.leds.setWifiIndicator(on);
}
