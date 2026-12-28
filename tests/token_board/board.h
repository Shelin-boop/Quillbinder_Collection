#pragma once
// A token on this computer (0.112.0): the program of the ESP32 board, nas-server/token/quillbinder-token/quillbinder-token.ino, as it is, with
// this file in place of the board and of its package. So the checks of the server (tests/v0112t_tests.cpp) speak with the real program of the
// token. What is not the same: the arithmetic comes from Monocypher and Qt instead of libsodium, and there is no Wi-Fi.
//
// The board is told what happens to it by lines on its standard input: "press", "hold <ms>" (of its own clock) or "hold" (until "free"),
// "wifi off", "wifi on", "power" (it starts again). It writes what the real one writes on its serial port, and "light <pattern>" when it is
// asked with "light".
//
// The Wi-Fis around it stand in the file "air" in its folder, a line for each, the strongest first: name, password, channel, with tabs between
// them (without the file: "Home", "home password", 6). Its own setup page is on its address, at the TCP port with the number of its UDP port.
#include <arpa/inet.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <netinet/in.h>
#include <string>
#include <vector>

constexpr int HIGH = 1, LOW = 0, OUTPUT = 1, INPUT_PULLUP = 2;
uint32_t millis();
void delay(uint32_t ms);
void pinMode(int pin, int mode);
void digitalWrite(int pin, int value);
int digitalRead(int pin);
void esp_fill_random(void *to, size_t size);
void enableLoopWDT();
void disableLoopWDT();

// (of the package's String what the sketch uses)
struct String {
    std::string s;
    String(const char *t = "") : s(t) {}
    String(const std::string &t) : s(t) {}
    size_t length() const { return s.size(); }
    char operator[](size_t i) const { return s[i]; }
    const char *c_str() const { return s.c_str(); }
    void reserve(size_t n) { s.reserve(n); }
    bool startsWith(const char *t) const { return s.rfind(t, 0) == 0; }
    String &operator+=(const String &t) { return s += t.s, *this; }
    String &operator+=(const char *t) { return s += t, *this; }
    String &operator+=(char c) { return s += c, *this; }
    bool operator==(const String &t) const { return s == t.s; }
    bool operator==(const char *t) const { return s == t; }
};
inline String operator+(const String &a, const String &b) { return String(a.s + b.s); }
inline String operator+(const String &a, const char *b) { return String(a.s + b); }
inline String operator+(const char *a, const String &b) { return String(a + b.s); }

struct IPAddress {
    in_addr_t v = 0;
};

struct SerialPort {
    void begin(int) {}
    void print(const char *s) { std::printf("%s", s); }
    void println(const char *s) { std::printf("%s\n", s), std::fflush(stdout); }
    void println(IPAddress a)
    {
        in_addr i{a.v};
        println(inet_ntoa(i));
    }
};
extern SerialPort Serial;

struct Chip {
    [[noreturn]] void restart();
};
extern Chip ESP;

// the memory that stays: one file for each value, in the token's folder
struct Preferences {
    std::string space;
    bool begin(const char *name, bool readOnly);
    void end() {}
    size_t getBytesLength(const char *key);
    size_t getBytes(const char *key, void *to, size_t size);
    size_t putBytes(const char *key, const void *from, size_t size);
    bool remove(const char *key);
    bool clear();
};

enum { WL_DISCONNECTED = 6, WL_CONNECTED = 3, WIFI_STA = 1, WIFI_AP_STA = 3, WIFI_POWER_19_5dBm = 78, WIFI_POWER_8_5dBm = 34, WIFI_AUTH_WPA2_PSK = 3, WIFI_AUTH_WPA2_WPA3_PSK = 7 };
struct Radio {
    void persistent(bool) {}
    void mode(int) {}
    void setHostname(const char *) {}
    void disconnect() {}
    void begin(const char *name, const char *password);
    void setTxPower(int) {}
    int status();
    IPAddress localIP();
    void scanNetworks(bool async);
    int scanComplete();
    void scanDelete() {}
    String SSID(int i);
    int channel(int i);
    bool softAP(const char *name, const char *password, int channel, int hidden = 0, int most = 4, bool ftm = false, int auth = WIFI_AUTH_WPA2_PSK);
    IPAddress softAPIP() { return {inet_addr("192.168.4.1")}; }
};
extern Radio WiFi;

struct DNSServer {
    bool start(uint16_t port, const char *name, IPAddress to);
};

// a small server for the pages of the sketch, one request after the other
enum HTTPMethod { HTTP_GET, HTTP_POST };
struct WebServer {
    explicit WebServer(int) {}
    void on(const char *path, HTTPMethod method, std::function<void()> f) { pages[{path, method}] = std::move(f); }
    void onNotFound(std::function<void()> f) { other = std::move(f); }
    void collectHeaders(const char *names[], size_t count) { wanted.assign(names, names + count); }
    void begin();
    void handleClient();
    String header(const char *name) { return value(headers, name); }
    String arg(const char *name) { return value(args, name); }
    void sendHeader(const char *name, const char *value) { out += std::string(name) + ": " + value + "\r\n"; }
    void send(int code, const char *type, const String &text);

private:
    using Values = std::map<std::string, std::string>;
    static String value(const Values &v, const char *name)
    {
        const auto it = v.find(name);
        return it == v.end() ? String() : String(it->second);
    }
    std::map<std::pair<std::string, HTTPMethod>, std::function<void()>> pages;
    std::function<void()> other;
    std::vector<std::string> wanted;
    Values headers, args;
    std::string out;
    int own = -1, client = -1;
};

struct WiFiUDP {
    int own = -1, all = -1; // the token's own address, and what is sent to everybody
    sockaddr_in from{};
    std::string in, out;
    void begin(uint16_t port);
    void stop();
    int parsePacket();
    int read(uint8_t *to, size_t size);
    void clear() { in.clear(); }
    IPAddress remoteIP() { return {from.sin_addr.s_addr}; }
    uint16_t remotePort() { return ntohs(from.sin_port); }
    void beginPacket(IPAddress, uint16_t) { out.clear(); }
    void write(const uint8_t *data, size_t size) { out.append(reinterpret_cast<const char *>(data), size); }
    void endPacket();
};

// ---- of libsodium
int sodium_init();
int sodium_memcmp(const void *a, const void *b, size_t size);
void sodium_memzero(void *to, size_t size);
int crypto_scalarmult_curve25519(uint8_t *out, const uint8_t *secret, const uint8_t *point);
int crypto_scalarmult_curve25519_base(uint8_t *out, const uint8_t *secret);
int crypto_hash_sha256(uint8_t *out, const uint8_t *text, unsigned long long size);
struct crypto_auth_hmacsha256_state {
    std::string key, text;
};
int crypto_auth_hmacsha256_init(crypto_auth_hmacsha256_state *s, const uint8_t *key, size_t size);
int crypto_auth_hmacsha256_update(crypto_auth_hmacsha256_state *s, const uint8_t *text, unsigned long long size);
int crypto_auth_hmacsha256_final(crypto_auth_hmacsha256_state *s, uint8_t *mac);
