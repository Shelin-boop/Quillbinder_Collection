/*
  Quillbinder Token, version 1

  A small ESP32 board that is one of the locks of the encrypted projects on a Quillbinder Server (NAS). While the token has power and is in
  your Wi-Fi, this lock is open. It never sees a key or a text: it only does one step of arithmetic that nobody else can do.

  WHAT YOU DO
  1. In the Arduino IDE: Tools > Board > esp32 > "ESP32C3 Dev Module", and Tools > USB CDC On Boot > "Enabled". Then press Upload.
  2. The token opens a Wi-Fi of its own, "Quillbinder Token 3F-A2" or alike. Join it with your phone or computer; its password is quillbinder.
     A page opens; if none does, open http://192.168.4.1 in the browser. Choose your Wi-Fi there and type its password. The token's own Wi-Fi
     is switched off after that. The board can use 2.4 GHz only.
  3. Plug the board into a USB charger anywhere in your home network, but not beside the NAS.
  4. On the page of the server: Locks > Look for a Token. Then press the button BOOT on the board, briefly.

  THE LIGHT
  on, a short gap each second  its own Wi-Fi is open: set it up (step 2)
  two short flashes a second   it looks for your Wi-Fi
  slowly on and off            in the Wi-Fi, not paired with a server yet
  off, a flash now and then    paired; it flashes when the server asks (once a minute)
  blinks quickly               the button was pressed: a server can pair with it for two minutes
  on for five seconds          it has just been paired

  ANOTHER WI-FI: hold the button for five seconds, until the light goes on, and let go. Its own Wi-Fi opens again for ten minutes. The token stays
  paired, and until another Wi-Fi has worked it keeps the old one.

  ALL NEW: hold the button for ten seconds, until the light goes out again. The token then forgets the Wi-Fi, its server, and its secret number. No
  server can open its lock with it after that. Another token, another lock, or an Emergency Opening on the server's page then has to do it.

  Part of Quillbinder, https://github.com/Shelin-boop/Quillbinder_Collection
  Copyright (C) 2026 the Quillbinder project. License: GPL-3.0-or-later. No warranty.
  Needs the board package "esp32" by Espressif Systems, 3.3 or 4.0, and nothing else. What it says to the server: nas-server/src/Token.h.
*/

// ---------------------------------------------------------------- the password of the token's own Wi-Fi, 8 characters or more

const char *SETUP_PASSWORD = "quillbinder";

// ---------------------------------------------------------------- the board (this fits the ESP32-C3 Super Mini)

const int BUTTON = 9;       // the button BOOT; pressed = LOW
const int LIGHT = 8;        // the small light
const int LIGHT_ON = LOW;   // some boards: HIGH

// ---------------------------------------------------------------- nothing below has to be changed

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <sodium.h>

const uint16_t PORT = 50579;
const uint32_t PAIRING_MS = 2 * 60 * 1000;
const uint32_t SETUP_MS = 10 * 60 * 1000;  // how long its own Wi-Fi stays open when it knows a Wi-Fi already

// what the token keeps when it has no power
uint8_t mySecret[32];                  // the secret number
bool isPaired = false;
struct { uint8_t server[16], key[32]; } mine;  // its server, and the key by which the two know each other
struct { char name[33], password[65]; } home;  // the Wi-Fi
bool hasHome = false;

uint8_t myPublic[32], myId[8];
char myName[8];                        // "3F-A2", the same as on the server's page

WiFiUDP udp;
bool isOnline = false;
uint32_t offlineSince = 0, lastTry = 0;
int tries = 0;

bool pairingOpen = false;
uint32_t pairingSince = 0, lightUntil = 0, flashUntil = 0;
struct { bool there; uint8_t nonce[16], server[16], key[32], answer[86]; } asked;  // who wants to pair

enum Setup { NO_SETUP, LOOKS, OPEN, TRIES, WORKED };  // its own Wi-Fi: looks which ones there are; open; tries the one that was chosen; it is in
Setup setupIs = NO_SETUP;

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
  hasHome = p.getBytesLength("wifi") == sizeof home && p.getBytes("wifi", &home, sizeof home) == sizeof home;
  if (!hasHome) setupIs = LOOKS;
  if (p.getBytesLength("setup") > 0) {
    setupIs = LOOKS;
    p.remove("setup");  // (only once: after a power cut it goes to the Wi-Fi it knows)
  }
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

bool keepHome() {
  Preferences p;
  hasHome = p.begin("qbtoken", false) && p.putBytes("wifi", &home, sizeof home) == sizeof home;
  p.end();
  return hasHome;
}

void openSetupAgain() {
  Preferences p;
  uint8_t yes = 1;
  if (p.begin("qbtoken", false)) p.putBytes("setup", &yes, 1);
  p.end();
  say("It opens its own Wi-Fi again.");
  delay(200);
  ESP.restart();
}

void makeNew() {
  Preferences p;
  if (p.begin("qbtoken", false)) p.clear();
  p.end();
  say("It is made new. It starts again when the button is let go.");
  light(false);
  if (setupIs == NO_SETUP) disableLoopWDT();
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
  WiFi.begin(home.name, home.password);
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
  if (!is && was && held >= 5000) openSetupAgain();
  if (!is && was && held > 40 && held < 5000 && setupIs == NO_SETUP) {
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
  else if (setupIs == LOOKS || setupIs == OPEN) light(now % 1000 < 900);
  else if (setupIs == WORKED) light(now % 2000 < 1000);
  else if (!isOnline) light(now % 1000 < 80 || (now % 1000 > 250 && now % 1000 < 330));
  else if (pairingOpen) light(now % 200 < 100);
  else if (!isPaired) light(now % 2000 < 1000);
  else light((int32_t)(flashUntil - now) > 0);
}

// ---------------------------------------------------------------- its own Wi-Fi, with the page that asks for yours

WebServer web(80);
DNSServer names;           // (whatever address the phone asks for, it gets the token's: so the page opens by itself)
String found[20];          // the names of the Wi-Fis that are there, the strongest first
int foundCount = 0;
bool german = false;       // the browser asked for German
const char *problem = "";  // what the page says about the last try
uint32_t setupSince = 0, stepSince = 0;
int setupTry = 0;

const char *t(const char *english, const char *other) { return german ? other : english; }
void readLanguage() { german = web.header("Accept-Language").startsWith("de"); }

// (a name comes through the air from anybody: nothing in it may be read as a part of the page)
String shown(const String &text) {
  String out;
  for (size_t i = 0; i < text.length(); i++) {
    char c = text[i];
    if (c == '<') out += "&lt;";
    else if (c == '&') out += "&amp;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

void showPage() {
  readLanguage();
  String p;
  p.reserve(6000);
  p += "<!DOCTYPE html><html lang=\"";
  p += t("en", "de");
  p += "\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">";
  if (setupIs == TRIES || setupIs == LOOKS) p += "<meta http-equiv=\"refresh\" content=\"3\">";
  p += "<title>Quillbinder Token</title><style>:root{color-scheme:light dark}body{font:17px/1.5 sans-serif;max-width:32em;margin:0 auto;padding:1em}"
       "label{display:block;padding:.45em 0}input[type=text]{font:inherit;width:100%;box-sizing:border-box;padding:.5em}button{font:inherit;padding:.6em 1.2em;margin:1em 0}"
       ".bad{color:#e53935}</style></head><body><h2>Quillbinder Token&nbsp;";
  p += myName;
  p += "</h2>";
  if (setupIs == WORKED) {
    p += "<p><b>";
    p += t("The token is in the Wi-Fi", "Das Token ist im WLAN");
    p += " \"" + shown(home.name) + "\".</b></p><p>";
    p += t("Its own Wi-Fi is switched off in half a minute. Plug the token in where it is to stay, not beside the NAS.",
           "Sein eigenes WLAN wird in einer halben Minute abgeschaltet. Stecken Sie das Token dort ein, wo es bleiben soll, nicht neben dem NAS.");
    p += "</p><p>";
    p += isPaired ? t("It is paired with its server as before.", "Es ist mit seinem Server gekoppelt wie zuvor.")
                  : t("Next, on the page of your server: Encrypted Projects, Set Up Locks..., Look for a Token. Then press BOOT on the token, briefly.",
                      "Weiter auf der Seite Ihres Servers: Verschlüsselte Projekte, Schlösser einrichten..., Token suchen. Dann am Token kurz BOOT drücken.");
    p += "</p>";
  } else if (setupIs == TRIES) {
    p += "<p>";
    p += t("The token tries the Wi-Fi", "Das Token versucht es mit dem WLAN");
    p += " \"" + shown(home.name) + "\". ";
    p += t("This takes up to half a minute.", "Das dauert bis zu einer halben Minute.");
    p += "</p><p>";
    p += t("If this page goes away meanwhile, look at the light: slowly on and off means that it has worked.",
           "Wenn diese Seite dabei verschwindet, sehen Sie auf das Licht: Langsam an und aus heißt, dass es geklappt hat.");
    p += "</p>";
  } else if (setupIs == LOOKS) {
    p += "<p>";
    p += t("The token looks which Wi-Fis there are ...", "Das Token sieht nach, welche WLANs es gibt ...");
    p += "</p>";
  } else {
    if (*problem) {
      p += "<p class=\"bad\" id=\"problem\">";
      p += problem;
      p += "</p>";
    }
    p += "<p>";
    p += t("Which Wi-Fi is the token to use? It has to be the one of the home network that your NAS is in. The token can use 2.4 GHz only; other Wi-Fis are not in the list.",
           "Welches WLAN soll das Token benutzen? Es muss das des Heimnetzes sein, in dem auch Ihr NAS ist. Das Token kann nur 2,4 GHz; andere WLANs stehen nicht in der Liste.");
    p += "</p><form method=\"post\" action=\"/\">";
    // (the one that was chosen the last time is chosen again; else the strongest)
    int chosen = home.name[0] || foundCount == 0 ? -1 : 0;
    for (int i = 0; i < foundCount; i++)
      if (found[i] == home.name) chosen = i;
    for (int i = 0; i < foundCount; i++) {
      p += "<label><input type=\"radio\" name=\"name\" value=\"" + shown(found[i]) + "\"";
      if (i == chosen) p += " checked";
      p += "> " + shown(found[i]) + "</label>";
    }
    p += "<label><input type=\"radio\" name=\"name\" value=\"\" id=\"other\"";
    if (chosen < 0) p += " checked";
    p += "> ";
    p += t("another one, with the name:", "ein anderes, mit dem Namen:");
    p += "<input type=\"text\" name=\"other\" value=\"";
    if (chosen < 0) p += shown(home.name);
    p += "\" maxlength=\"32\" oninput=\"document.getElementById('other').checked=true\" autocapitalize=\"off\" autocorrect=\"off\" autocomplete=\"off\" spellcheck=\"false\"></label><label>";
    p += t("Its password:", "Sein Passwort:");
    p += "<input type=\"text\" name=\"password\" maxlength=\"64\" autocapitalize=\"off\" autocorrect=\"off\" autocomplete=\"off\" spellcheck=\"false\"></label><button>";
    p += t("Connect", "Verbinden");
    p += "</button></form><form method=\"post\" action=\"/look\"><button>";
    p += t("Look Again", "Noch einmal suchen");
    p += "</button></form>";
  }
  p += "</body></html>";
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "text/html; charset=utf-8", p);
}

void toPage() {
  web.sendHeader("Location", "http://192.168.4.1/");
  web.send(302, "text/plain", "");
}

void tryHome() {
  WiFi.disconnect();
  WiFi.begin(home.name, home.password);
  WiFi.setTxPower(setupTry == 0 ? WIFI_POWER_19_5dBm : WIFI_POWER_8_5dBm);  // (keepWifi says why)
  stepSince = millis();
}

void onConnect() {
  readLanguage();
  setupSince = millis();
  if (setupIs == OPEN) {
    String name = web.arg("name"), password = web.arg("password");
    if (name.length() == 0) name = web.arg("other");
    if (name.length() == 0 || name.length() > 32) {
      problem = t("Please choose a Wi-Fi, or type its name.", "Bitte wählen Sie ein WLAN, oder geben Sie seinen Namen ein.");
    } else if (password.length() > 64 || (password.length() > 0 && password.length() < 8)) {
      problem = t("The password of a Wi-Fi has 8 characters or more.", "Das Passwort eines WLANs hat mindestens 8 Zeichen.");
    } else {
      // (the memory keeps the old one until this one has worked)
      memset(&home, 0, sizeof home);
      memcpy(home.name, name.c_str(), name.length());
      memcpy(home.password, password.c_str(), password.length());
      problem = "";
      setupIs = TRIES;
      setupTry = 0;
      say("It tries the Wi-Fi that was chosen.");
      tryHome();
    }
  }
  web.sendHeader("Location", "/");
  web.send(303, "text/plain", "");
}

void onLook() {
  if (setupIs == OPEN) {
    setupIs = LOOKS;
    stepSince = millis();
    WiFi.scanNetworks(true);
  }
  web.sendHeader("Location", "/");
  web.send(303, "text/plain", "");
}

void openOwnWifi(int channel) {
  static const char *wanted[] = {"Accept-Language"};
  String name = String("Quillbinder Token ") + myName;
  WiFi.mode(WIFI_AP_STA);
  // (with WPA3, where the phone can do it, nobody who knows the password can read along; if the board refuses that, WPA2)
  if (!WiFi.softAP(name.c_str(), SETUP_PASSWORD, channel, 0, 4, false, WIFI_AUTH_WPA2_WPA3_PSK) && !WiFi.softAP(name.c_str(), SETUP_PASSWORD, channel))
    stopHere("Its own Wi-Fi cannot be opened. Has SETUP_PASSWORD 8 characters or more?");
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  names.start(53, "*", WiFi.softAPIP());
  web.on("/", HTTP_GET, showPage);
  web.on("/", HTTP_POST, onConnect);
  web.on("/look", HTTP_POST, onLook);
  web.onNotFound(toPage);
  web.collectHeaders(wanted, 1);
  web.begin();
  say("Its own Wi-Fi is open. Join it, and open this page:");
  Serial.println(WiFi.softAPIP());
}

void keepSetup() {
  static bool isOpen = false;
  if (isOpen) web.handleClient();
  uint32_t now = millis();  // (after the page: it sets stepSince)
  if (setupIs == LOOKS) {
    if (stepSince == 0) {
      setupSince = stepSince = now;
      WiFi.scanNetworks(true);
      return;
    }
    int n = WiFi.scanComplete();
    if (n < 0 && now - stepSince < 15000) return;
    foundCount = 0;
    int channel = n > 0 ? WiFi.channel(0) : 1;
    for (int i = 0; i < n && foundCount < 20; i++) {
      String name = WiFi.SSID(i);
      bool isNew = name.length() > 0;
      for (int k = 0; k < foundCount; k++) isNew = isNew && !(found[k] == name);
      if (isNew) found[foundCount++] = name;
    }
    WiFi.scanDelete();
    // (its own Wi-Fi goes to the channel of the strongest one, which most often is the one that is chosen: then it needs not change later)
    if (!isOpen) openOwnWifi(channel);
    isOpen = true;
    setupIs = OPEN;
  }
  if (setupIs == TRIES) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!keepHome()) stopHere("The memory of the board cannot be written.");
      setupIs = WORKED;
      stepSince = now;
      say("It is in the Wi-Fi, and keeps it. Its address there:");
      Serial.println(WiFi.localIP());
    } else if (now - stepSince > 15000) {
      if (setupTry++ == 0) {
        tryHome();
      } else {
        problem = t("The token did not get into this Wi-Fi. Is the password right? Is it a Wi-Fi with 2.4 GHz, and near enough?",
                    "Das Token ist nicht in dieses WLAN gekommen. Stimmt das Passwort? Ist es ein WLAN mit 2,4 GHz, und nah genug?");
        WiFi.disconnect();
        WiFi.setTxPower(WIFI_POWER_8_5dBm);
        setupIs = OPEN;
        say("It did not get into the Wi-Fi.");
      }
    }
  }
  if (setupIs == WORKED && now - stepSince > 30000) ESP.restart();
  if (setupIs == OPEN && hasHome && now - setupSince > SETUP_MS) {
    say("Nobody has set it up. It goes back to the Wi-Fi it knows.");
    ESP.restart();
  }
}

// ---------------------------------------------------------------- the start

void setup() {
  pinMode(LIGHT, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);
  strcpy(myName, "?");
  Serial.begin(115200);
  WiFi.persistent(false);  // (the token keeps the name and the password itself)
  WiFi.setHostname("quillbinder-token");
  WiFi.mode(WIFI_STA);
  if (sodium_init() < 0) stopHere("The arithmetic of the board does not work.");
  loadMemory();
  if (setupIs == NO_SETUP) enableLoopWDT();  // (should the program ever hang, the board starts again; a browser may make it wait longer)
  say(isPaired ? "It starts. It is paired with a server." : "It starts. It is not paired with a server yet.");
}

void loop() {
  if (setupIs == NO_SETUP) keepWifi();
  else keepSetup();
  for (int i = 0; i < 50 && isOnline && listen(); i++) {}
  watchButton();
  delay(5);
}
