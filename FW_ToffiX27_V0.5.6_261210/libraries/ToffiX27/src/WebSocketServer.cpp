#include "WebSocketServer.h"  // verejne API tohoto modulu
#include <WiFi.h>             // WiFiServer, WiFiClient
#include <string.h>           // memcpy, strlen, strchr, strcmp, strstr

static const char WS_GUID[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
static const uint32_t READ_TIMEOUT_MS = 200;     ///< cekani na zbytek zapocateho ramce / hlavicky
static const uint32_t HANDSHAKE_TIMEOUT_MS = 1000;
static const uint16_t MAX_TEXT = 200;            ///< nejdelsi prijaty prikaz nebo radek terminalu (delsi se orizne)

static WiFiServer *server = nullptr;
static WiFiClient clients[WS_MAX_CLIENTS];
static bool       active[WS_MAX_CLIENTS] = {false};
/// kdy od klienta naposledy neco prislo [ms]; stranka posila kazdou sekundu "ping"
static uint32_t   lastReceiveMs[WS_MAX_CLIENTS] = {0};
/// klient, od ktereho tak dlouho nic neprislo, se povazuje za mrtveho (zavrena nebo zastavena stranka)
static const uint32_t SILENCE_TIMEOUT_MS = 3000;
static WsTextHandler       textHandler = nullptr;
static WsConnectionHandler connectionHandler = nullptr;
static WsBinaryHandler     binaryHandler = nullptr;
/// data prijateho binarniho ramce (jen core 0)
static uint8_t             binaryData[WS_MAX_BINARY];

// ====== SHA1 (pro handshake, prevzato z Robot F1) ======
/**
 * @brief Spocita SHA1 (20 B) ze vstupu do 183 B.
 * @param data Vstupni data.
 * @param len Delka dat.
 * @param digest Vystup: 20 bajtu otisku.
 */
static void sha1(const uint8_t *data, size_t len, uint8_t digest[20]) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  uint8_t buf[192];
  if (len > sizeof(buf) - 9) return;
  memcpy(buf, data, len);
  buf[len] = 0x80;
  size_t paddedLen = ((len + 9 + 63) / 64) * 64;
  memset(buf + len + 1, 0, paddedLen - len - 1 - 8);
  uint64_t bitLen = (uint64_t)len * 8;
  for (int i = 0; i < 8; i++) buf[paddedLen - 8 + i] = (bitLen >> ((7 - i) * 8)) & 0xFF;
  for (size_t chunk = 0; chunk < paddedLen; chunk += 64) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) {
      w[i] = ((uint32_t)buf[chunk + i * 4] << 24) | ((uint32_t)buf[chunk + i * 4 + 1] << 16)
           | ((uint32_t)buf[chunk + i * 4 + 2] << 8) | buf[chunk + i * 4 + 3];
    }
    for (int i = 16; i < 80; i++) {
      uint32_t v = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
      w[i] = (v << 1) | (v >> 31);
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20)      { f = (b & c) | ((~b) & d);          k = 0x5A827999; }
      else if (i < 40) { f = b ^ c ^ d;                     k = 0x6ED9EBA1; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d);   k = 0x8F1BBCDC; }
      else             { f = b ^ c ^ d;                     k = 0xCA62C1D6; }
      uint32_t t = ((a << 5) | (a >> 27)) + f + e + k + w[i];
      e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  for (int i = 0; i < 5; i++) {
    digest[i * 4]     = (h[i] >> 24) & 0xFF;
    digest[i * 4 + 1] = (h[i] >> 16) & 0xFF;
    digest[i * 4 + 2] = (h[i] >> 8) & 0xFF;
    digest[i * 4 + 3] = h[i] & 0xFF;
  }
}

// ====== Base64 ======
static const char BASE64_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
/**
 * @brief Zakoduje bajty do Base64 (out ukonceny nulou).
 * @param in Vstupni data.
 * @param len Delka dat.
 * @param out Vystupni text ukonceny nulou.
 */
static void base64Encode(const uint8_t *in, size_t len, char *out) {
  size_t i = 0, j = 0;
  while (i + 3 <= len) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];
    out[j++] = BASE64_CHARS[(v >> 18) & 0x3F];
    out[j++] = BASE64_CHARS[(v >> 12) & 0x3F];
    out[j++] = BASE64_CHARS[(v >> 6) & 0x3F];
    out[j++] = BASE64_CHARS[v & 0x3F];
    i += 3;
  }
  if (i < len) {
    uint32_t v = (uint32_t)in[i] << 16;
    if (i + 1 < len) v |= (uint32_t)in[i + 1] << 8;
    out[j++] = BASE64_CHARS[(v >> 18) & 0x3F];
    out[j++] = BASE64_CHARS[(v >> 12) & 0x3F];
    out[j++] = (i + 1 < len) ? BASE64_CHARS[(v >> 6) & 0x3F] : '=';
    out[j++] = '=';
  }
  out[j] = 0;
}

/**
 * @brief Precte bajt s casovym limitem; -1 pri odpojeni nebo vyprseni.
 * @param c Spojeni s klientem.
 * @param timeoutMs Jak dlouho cekat (ms).
 * @return Bajt 0..255, nebo -1 po vyprseni casu nebo odpojeni.
 */
static int readByte(WiFiClient &c, uint32_t timeoutMs) {
  uint32_t start = millis();
  while (!c.available()) {
    if (!c.connected() || millis() - start > timeoutMs) return -1;
    delay(1);
  }
  return c.read();
}

/**
 * @brief Handshake: precte hlavicky, z klice spocita Accept a posle 101.
 * @param c Spojeni s klientem.
 * @return true kdyz se spojeni WebSocket podarilo navazat.
 */
static bool handshake(WiFiClient &c) {
  char key[64] = {0};
  bool wantUpgrade = false;
  bool firstLine = true;
  char line[160];
  uint32_t start = millis();
  while (c.connected() && millis() - start < HANDSHAKE_TIMEOUT_MS) {
    uint16_t len = 0;
    while (len < sizeof(line) - 1) {
      int b = readByte(c, READ_TIMEOUT_MS);
      if (b < 0) return false;
      if (b == '\r') continue;
      if (b == '\n') break;
      line[len++] = (char)b;
    }
    line[len] = 0;
    if (len == 0) break;                          // prazdna radka = konec hlavicek
    if (firstLine) { firstLine = false; continue; }  // GET / HTTP/1.1
    char *colon = strchr(line, ':');
    if (!colon) continue;
    *colon = 0;
    for (char *p = line; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    char *value = colon + 1;
    while (*value == ' ' || *value == '\t') value++;
    if (strcmp(line, "upgrade") == 0 && (strstr(value, "websocket") || strstr(value, "WebSocket"))) wantUpgrade = true;
    else if (strcmp(line, "sec-websocket-key") == 0 && strlen(value) < sizeof(key)) strcpy(key, value);
  }
  if (!wantUpgrade || !key[0]) return false;

  char joined[128];
  size_t keyLen = strlen(key), guidLen = sizeof(WS_GUID) - 1;
  if (keyLen + guidLen >= sizeof(joined)) return false;
  memcpy(joined, key, keyLen);
  memcpy(joined + keyLen, WS_GUID, guidLen);
  uint8_t digest[20];
  sha1((const uint8_t *)joined, keyLen + guidLen, digest);
  char accept[32];
  base64Encode(digest, 20, accept);

  char response[160];
  int n = snprintf(response, sizeof(response),
                   "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                   "Sec-WebSocket-Accept: %s\r\n\r\n", accept);
  return c.write((const uint8_t *)response, n) == (size_t)n;
}

/**
 * @brief Odpoji klienta, duvod vypise na Serial a ohlasi to.
 * @param i Index klienta.
 * @param reason Duvod zavreni pro vypis.
 */
static void closeClient(uint8_t i, const char *reason) {
  if (!active[i]) return;
  Serial.printf("ws: klient %u odpojen - %s\n", (unsigned)i, reason);
  clients[i].stop();
  active[i] = false;
  if (connectionHandler) connectionHandler(i, false);
}

/**
 * @brief Posle jeden textovy ramec; false kdyz se nepodarilo odeslat cely.
 * @param c Spojeni s klientem.
 * @param text Text zpravy.
 * @return true kdyz se ramec podarilo zapsat.
 */
static bool sendFrame(WiFiClient &c, const char *text) {
  size_t len = strlen(text);
  uint8_t header[4];
  size_t headerLen;
  header[0] = 0x81;  // FIN + text
  if (len < 126) { header[1] = (uint8_t)len; headerLen = 2; }
  else if (len < 65536) { header[1] = 126; header[2] = (len >> 8) & 0xFF; header[3] = len & 0xFF; headerLen = 4; }
  else return false;
  if (c.write(header, headerLen) != headerLen) return false;
  return c.write((const uint8_t *)text, len) == len;
}

/**
 * @brief Precte jeden ramec od klienta (zacne se cist, az je k dispozici hlavicka); text nebo binarni data preda obsluze.
 * @param i Index klienta.
 */
static void readFrame(uint8_t i) {
  WiFiClient &c = clients[i];
  if (c.available() < 2) return;
  lastReceiveMs[i] = millis();
  int b0 = c.read(), b1 = c.read();
  uint8_t opcode = b0 & 0x0F;
  bool masked = (b1 & 0x80) != 0;
  uint32_t len = b1 & 0x7F;
  if (len == 126) {
    int high = readByte(c, READ_TIMEOUT_MS), low = readByte(c, READ_TIMEOUT_MS);
    if (high < 0 || low < 0) { closeClient(i, "cteni delky vyprselo"); return; }
    len = ((uint32_t)high << 8) | low;
  } else if (len == 127) {
    closeClient(i, "prilis dlouhy ramec");  // tak dlouhe ramce web neposila
    return;
  }
  uint8_t mask[4] = {0, 0, 0, 0};
  if (masked) {
    for (int k = 0; k < 4; k++) {
      int m = readByte(c, READ_TIMEOUT_MS);
      if (m < 0) { closeClient(i, "cteni masky vyprselo"); return; }
      mask[k] = (uint8_t)m;
    }
  }
  const bool binary = opcode == 0x2;  // binarni ramec = datovy kanal programu
  char text[MAX_TEXT + 1];
  uint16_t textLen = 0;
  for (uint32_t k = 0; k < len; k++) {
    int b = readByte(c, READ_TIMEOUT_MS);
    if (b < 0) { closeClient(i, "cteni dat vyprselo"); return; }
    uint8_t value = masked ? ((uint8_t)b ^ mask[k & 3]) : (uint8_t)b;
    if (binary) { if (k < WS_MAX_BINARY) binaryData[k] = value; }
    else if (textLen < MAX_TEXT) text[textLen++] = (char)value;
  }
  text[textLen] = 0;

  if (binary) {
    if (len > WS_MAX_BINARY) Serial.printf("ws: binarni ramec %lu B je delsi nez %u B, zahozen\n", (unsigned long)len, (unsigned)WS_MAX_BINARY);
    else if (binaryHandler) binaryHandler(i, binaryData, len);
    return;
  }

  if (opcode == 0x8) { closeClient(i, "ramec close od prohlizece"); return; }   // close
  if (opcode == 0x9) {                             // ping -> pong se stejnymi daty
    uint8_t header[2] = {0x8A, (uint8_t)textLen};
    c.write(header, 2);
    c.write((const uint8_t *)text, textLen);
    return;
  }
  if (opcode == 0x1 && textHandler) textHandler(i, text);
}

void wsBegin(uint16_t port, WsTextHandler onText, WsConnectionHandler onConnection) {
  textHandler = onText;
  connectionHandler = onConnection;
  static WiFiServer instance(port);
  server = &instance;
  server->begin();
}

void wsOnBinary(WsBinaryHandler onBinary) {
  binaryHandler = onBinary;
}

void wsPoll() {
  if (!server) return;
  WiFiClient incoming = server->accept();
  if (incoming) {
    int slot = -1;
    for (uint8_t i = 0; i < WS_MAX_CLIENTS; i++) if (!active[i]) { slot = i; break; }
    if (slot >= 0 && handshake(incoming)) {
      incoming.setNoDelay(true);
      clients[slot] = incoming;
      active[slot] = true;
      lastReceiveMs[slot] = millis();
      if (connectionHandler) connectionHandler(slot, true);
    } else {
      incoming.stop();  // plno nebo neplatny handshake
    }
  }
  for (uint8_t i = 0; i < WS_MAX_CLIENTS; i++) {
    if (!active[i]) continue;
    if (!clients[i].connected()) { closeClient(i, "spojeni ukonceno"); continue; }
    if (millis() - lastReceiveMs[i] > SILENCE_TIMEOUT_MS) { closeClient(i, "ticho, stranka se neozyva"); continue; }
    readFrame(i);
  }
}

void wsBroadcast(const char *text) {
  for (uint8_t i = 0; i < WS_MAX_CLIENTS; i++) wsSend(i, text);
}

void wsSend(uint8_t client, const char *text) {
  if (client >= WS_MAX_CLIENTS || !active[client]) return;
  if (!sendFrame(clients[client], text)) closeClient(client, "zapis selhal");
}

bool wsSendBinary(uint8_t client, const uint8_t *data, size_t length) {
  if (client >= WS_MAX_CLIENTS || !active[client]) return false;
  if (length >= 65536) return false;
  uint8_t header[4];
  size_t headerLength = 2;
  header[0] = 0x82;  // FIN + binarni data
  if (length < 126) {
    header[1] = (uint8_t)length;
  } else {
    header[1] = 126;
    header[2] = (length >> 8) & 0xFF;
    header[3] = length & 0xFF;
    headerLength = 4;
  }
  WiFiClient &c = clients[client];
  if (c.write(header, headerLength) != headerLength || c.write(data, length) != length) {
    closeClient(client, "zapis selhal");
    return false;
  }
  return true;
}

int wsWritable(uint8_t client) {
  if (client >= WS_MAX_CLIENTS || !active[client]) return 0;
  return clients[client].availableForWrite();
}

bool wsActive(uint8_t client) {
  return client < WS_MAX_CLIENTS && active[client];
}

uint8_t wsClientCount() {
  uint8_t count = 0;
  for (uint8_t i = 0; i < WS_MAX_CLIENTS; i++) if (active[i]) count++;
  return count;
}
