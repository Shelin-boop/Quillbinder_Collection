/*
  Quillbinder Token, version 1

  A small ESP32 board that is one of the locks of the encrypted projects on a Quillbinder Server (NAS). While the token has power and is in
  your Wi-Fi, this lock is open. It never sees a key or a text: it only does one step of arithmetic that nobody else can do.

  WHAT YOU DO
  1. Write the name and the password of your Wi-Fi between the brackets below. The board can use 2.4 GHz only.
  2. In the Arduino IDE: Tools > Board > esp32 > "ESP32C3 Dev Module", and Tools > USB CDC On Boot > "Enabled". Then press Upload.
  3. Plug the board into a USB charger anywhere in your home network, but not beside the NAS.
  4. On the page of the server: Locks > Look for a Token. Then press the button BOOT on the board, briefly.

  THE LIGHT
  two short flashes a second   no Wi-Fi: is the name or the password wrong?
  slowly on and off            in the Wi-Fi, not paired with a server yet
  off, a flash now and then    paired; it flashes when the server asks (once a minute)
  blinks quickly               the button was pressed: a server can pair with it for two minutes
  on for five seconds          it has just been paired

  Holding the button for ten seconds (the light goes on after five) makes the token new: it forgets its server and its secret number. No server
  can open its lock with it after that. Another token, another lock, or an Emergency Opening on the server's page then has to do it.

  Part of Quillbinder, https://github.com/Shelin-boop/Quillbinder_Collection
  Copyright (C) 2026 the Quillbinder project. License: GPL-3.0-or-later. No warranty.
  Needs the board package "esp32" by Espressif Systems, 3.3 or 4.0, and nothing else. What it says to the server: nas-server/src/Token.h.
*/

// ---------------------------------------------------------------- your Wi-Fi: write between the brackets, and leave everything else

const char *WIFI_NAME     = R"(the name of your Wi-Fi)";
const char *WIFI_PASSWORD = R"(its password)";

// ---------------------------------------------------------------- the board (this fits the ESP32-C3 Super Mini)

const int BUTTON = 9;       // the button BOOT; pressed = LOW
const int LIGHT = 8;        // the small light
const int LIGHT_ON = LOW;   // some boards: HIGH

// ---------------------------------------------------------------- nothing below has to be changed

#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <sodium.h>

const uint16_t PORT = 50579;
const uint32_t PAIRING_MS = 2 * 60 * 1000;

// what the token keeps when it has no power
uint8_t mySecret[32];                  // the secret number
bool isPaired = false;
struct { uint8_t server[16], key[32]; } mine;  // its server, and the key by which the two know each other

uint8_t myPublic[32], myId[8];
char myName[8];                        // "3F-A2", the same as on the server's page

WiFiUDP udp;
bool isOnline = false;
uint32_t offlineSince = 0, lastTry = 0;
int tries = 0;

bool pairingOpen = false;
uint32_t pairingSince = 0, lightUntil = 0, flashUntil = 0;
struct { bool there; uint8_t nonce[16], server[16], key[32], answer[86]; } asked;  // who wants to pair

void say(const char *text) {
  Serial.print("Token ");
  Serial.print(myName);
  Serial.print(": ");
  Serial.println(text);
}

void light(bool on) { digitalWrite(LIGHT, on ? LIGHT_ON : !LIGHT_ON); }

// something is broken that the token cannot mend: three flashes, again and again
void stopHere(const char *why) {
  for (;;) {
    say(why);
    for (int i = 0; i < 6; i++) {
      light(i % 2 == 0);
      delay(150);
    }
    delay(1500);
  }
}

// ---------------------------------------------------------------- the memory

void computePublic() {
  uint8_t h[32];
  crypto_scalarmult_curve25519_base(myPublic, mySecret);
  crypto_hash_sha256(h, myPublic, 32);
  memcpy(myId, h, 8);
  snprintf(myName, sizeof myName, "%02X-%02X", myId[0], myId[1]);
}

void loadMemory() {
  Preferences p;
  if (!p.begin("qbtoken", false)) stopHere("The memory of the board cannot be used.");
  if (p.getBytesLength("secret") != 32) {
    // (the chip's random numbers are true ones only while its radio is on: setup() has switched it on before)
    uint8_t again[32];
    esp_fill_random(mySecret, 32);
    if (p.putBytes("secret", mySecret, 32) != 32 || p.getBytes("secret", again, 32) != 32 || memcmp(mySecret, again, 32) != 0)
      stopHere("The memory of the board cannot be written.");
    p.remove("server");
  } else {
    p.getBytes("secret", mySecret, 32);
  }
  isPaired = p.getBytesLength("server") == sizeof mine && p.getBytes("server", &mine, sizeof mine) == sizeof mine;
  p.end();
  computePublic();
}

bool keepServer(const uint8_t *server, const uint8_t *key) {
  Preferences p;
  memcpy(mine.server, server, 16);
  memcpy(mine.key, key, 32);
  isPaired = p.begin("qbtoken", false) && p.putBytes("server", &mine, sizeof mine) == sizeof mine;
  p.end();
  return isPaired;
}

void makeNew() {
  Preferences p;
  if (p.begin("qbtoken", false)) p.clear();
  p.end();
  say("It is made new. It starts again when the button is let go.");
  light(false);
  disableLoopWDT();
  while (digitalRead(BUTTON) == LOW) delay(50);  // (with the button held, a board can start in another mode)
  delay(500);
  ESP.restart();
}

// ---------------------------------------------------------------- the conversation

void sign(uint8_t *mac, const uint8_t *text, size_t size, const uint8_t *key) {
  crypto_auth_hmacsha256_state s;
  crypto_auth_hmacsha256_init(&s, key, 32);
  crypto_auth_hmacsha256_update(&s, text, size);
  crypto_auth_hmacsha256_final(&s, mac);
}

bool isSigned(const uint8_t *packet, size_t size, const uint8_t *key) {
  uint8_t mac[32];
  sign(mac, packet, size - 32, key);
  return sodium_memcmp(mac, packet + size - 32, 32) == 0;
}

void begin(uint8_t *packet, uint8_t kind) {
  memcpy(packet, "QBTK\x01", 5);
  packet[5] = kind;
}

void answer(const uint8_t *packet, size_t size) {
  udp.beginPacket(udp.remoteIP(), udp.remotePort());
  udp.write(packet, size);
  udp.endPacket();
}

// HELLO: "QBTK" 1 1, nonce (16), server (16), E (32), zeros (26). Heard only after the button was pressed; the first server counts.
void onHello(const uint8_t *in) {
  if (!pairingOpen) return;
  const uint8_t *nonce = in + 6, *server = in + 22, *point = in + 38;
  if (!asked.there) {
    uint8_t common[32], text[24 + 16 + 16 + 32 + 32];
    if (crypto_scalarmult_curve25519(common, mySecret, point) != 0) return;
    memcpy(text, "Quillbinder token 1 pair", 24);
    memcpy(text + 24, in + 6, 64);  // nonce, server, E
    memcpy(text + 88, myPublic, 32);
    sign(asked.key, text, sizeof text, common);
    sodium_memzero(common, 32);
    memcpy(asked.nonce, nonce, 16);
    memcpy(asked.server, server, 16);
    begin(asked.answer, 2);
    memcpy(asked.answer + 6, nonce, 16);
    memcpy(asked.answer + 22, myPublic, 32);
    sign(asked.answer + 54, asked.answer, 54, asked.key);
    asked.there = true;
    say("A server has answered the button.");
  }
  if (memcmp(asked.nonce, nonce, 16) == 0) answer(asked.answer, 86);
}

// MAKE: "QBTK" 1 3, nonce (16), id (8), mac (32). The server takes this token, so the token takes the server.
void onMake(const uint8_t *in) {
  if (!asked.there || memcmp(in + 6, asked.nonce, 16) != 0 || memcmp(in + 22, myId, 8) != 0 || !isSigned(in, 62, asked.key)) return;
  if (pairingOpen) {
    if (!keepServer(asked.server, asked.key)) stopHere("The memory of the board cannot be written.");
    pairingOpen = false;
    lightUntil = millis() + 5000;
    say("It is paired with the server.");
  }
  uint8_t out[62];
  begin(out, 4);
  memcpy(out + 6, in + 6, 24);
  sign(out + 30, out, 30, asked.key);
  answer(out, 62);
}

// ASK: "QBTK" 1 5, id (8), nonce (16), X (32), mac (32). The answer is Y = secret * X.
void onAsk(const uint8_t *in) {
  if (!isPaired || memcmp(in + 6, myId, 8) != 0 || !isSigned(in, 94, mine.key)) return;
  uint8_t out[94];
  begin(out, 6);
  memcpy(out + 6, in + 6, 24);
  if (crypto_scalarmult_curve25519(out + 30, mySecret, in + 30) != 0) return;
  sign(out + 62, out, 62, mine.key);
  answer(out, 94);
  flashUntil = millis() + 60;
}

bool listen() {
  int size = udp.parsePacket();
  if (size <= 0) return false;
  uint8_t in[96];
  if (size < 62 || size > (int)sizeof in || udp.read(in, size) != size || memcmp(in, "QBTK\x01", 5) != 0) {
    udp.clear();
    return true;
  }
  if (in[5] == 1 && size == 96) onHello(in);
  if (in[5] == 3 && size == 62) onMake(in);
  if (in[5] == 5 && size == 94) onAsk(in);
  return true;
}

// ---------------------------------------------------------------- Wi-Fi, button, light

void keepWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (isOnline) return;
    isOnline = true;
    tries = 0;
    udp.begin(PORT);
    say("It is in the Wi-Fi. Its address:");
    Serial.println(WiFi.localIP());
    return;
  }
  uint32_t now = millis();
  if (isOnline) {
    isOnline = false;
    udp.stop();
    offlineSince = now;
    lastTry = now;  // (the board first tries to come back by itself)
    say("The Wi-Fi is gone.");
    return;
  }
  if ((tries > 0 || offlineSince > 0) && now - lastTry < 20000) return;
  if (now - offlineSince > 15 * 60 * 1000UL) ESP.restart();
  lastTry = now;
  tries++;
  // Many of these small boards cannot connect with full power, because of the way their antenna is built. So every second try is made with less.
  WiFi.disconnect();
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  WiFi.setTxPower(tries % 2 ? WIFI_POWER_19_5dBm : WIFI_POWER_8_5dBm);
  say(tries % 2 ? "It looks for the Wi-Fi." : "It looks for the Wi-Fi, with less power.");
}

void watchButton() {
  static uint32_t since = 0;
  static bool was = false;
  uint32_t now = millis();
  bool is = digitalRead(BUTTON) == LOW;
  if (is && !was) since = now;
  uint32_t held = now - since;
  if (is && held > 10000) makeNew();
  if (!is && was && held > 40 && held < 5000) {
    pairingOpen = true;
    pairingSince = now;
    asked.there = false;
    lightUntil = 0;
    say("The button was pressed: a server can pair with it for two minutes.");
  }
  was = is;
  if (pairingOpen && now - pairingSince > PAIRING_MS) {
    pairingOpen = false;
    say("No server has paired with it.");
  }
  // the light
  if (is && held > 5000) light(true);
  else if ((int32_t)(lightUntil - now) > 0) light(true);
  else if (!isOnline) light(now % 1000 < 80 || (now % 1000 > 250 && now % 1000 < 330));
  else if (pairingOpen) light(now % 200 < 100);
  else if (!isPaired) light(now % 2000 < 1000);
  else light((int32_t)(flashUntil - now) > 0);
}

void setup() {
  pinMode(LIGHT, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);
  strcpy(myName, "?");
  Serial.begin(115200);
  WiFi.persistent(false);  // (the name and the password are in the program already)
  WiFi.setHostname("quillbinder-token");
  WiFi.mode(WIFI_STA);
  if (sodium_init() < 0) stopHere("The arithmetic of the board does not work.");
  loadMemory();
  enableLoopWDT();  // (should the program ever hang, the board starts again)
  say(isPaired ? "It starts. It is paired with a server." : "It starts. It is not paired with a server yet.");
}

void loop() {
  keepWifi();
  for (int i = 0; i < 50 && isOnline && listen(); i++) {}
  watchButton();
  delay(5);
}
