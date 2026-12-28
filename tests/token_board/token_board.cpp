// The board on which the token's program runs in the checks: see board.h.
//   qb_token_board <folder of its memory> <address, 127.0.0.2 ...> <port> [speed: its clock runs so many times faster]
#include "board.h"

#include "core/third_party/monocypher/monocypher.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "../../nas-server/token/quillbinder-token/quillbinder-token.ino"

SerialPort Serial;
Chip ESP;
Radio WiFi;

namespace {
std::string g_dir, g_address = "127.0.0.2";
char **g_argv = nullptr;
uint16_t g_port = 0;
double g_speed = 1;
bool g_wifi = true, g_down = false, g_light = false;
int g_changes = 0; // of the light, since it was asked about
uint32_t g_freeAt = 0;
std::string g_line;

// the Wi-Fis around it, and the one that it is told to go into
struct Net {
    std::string name, password;
    int channel;
};
std::vector<Net> g_air;
std::string g_name, g_password;
uint32_t g_begun = 0, g_scan = 0;
void readAir()
{
    std::ifstream f(g_dir + "/air");
    for (std::string line; std::getline(f, line);) {
        const size_t a = line.find('\t'), b = line.rfind('\t');
        g_air.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1), std::atoi(line.c_str() + b + 1)});
    }
    if (g_air.empty())
        g_air.push_back({"Home", "home password", 6});
}

double now()
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1e6;
}
const double g_start = now();

void command(const std::string &c)
{
    if (c == "press")
        g_down = true, g_freeAt = millis() + 200;
    else if (c.rfind("hold ", 0) == 0)
        g_down = true, g_freeAt = millis() + uint32_t(std::atoi(c.c_str() + 5));
    else if (c == "hold")
        g_down = true, g_freeAt = 0;
    else if (c == "free")
        g_down = false;
    else if (c == "wifi off")
        g_wifi = false;
    else if (c == "wifi on")
        g_wifi = true;
    else if (c == "power")
        ESP.restart();
    else if (c == "light")
        std::printf("light %s %d\n", g_light ? "on" : "off", g_changes), std::fflush(stdout), g_changes = 0;
}
void listenToCommands()
{
    fd_set s;
    FD_ZERO(&s);
    FD_SET(0, &s);
    timeval none{};
    if (select(1, &s, nullptr, nullptr, &none) == 1) {
        char b[256];
        const ssize_t n = ::read(0, b, sizeof b);
        if (n <= 0)
            std::exit(0); // (whoever started it is gone)
        g_line.append(b, size_t(n));
        for (size_t at; (at = g_line.find('\n')) != std::string::npos; g_line.erase(0, at + 1))
            command(g_line.substr(0, at));
    }
    if (g_down && g_freeAt && int32_t(millis() - g_freeAt) > 0)
        g_down = false;
}
int openPort(const std::string &address, uint16_t port)
{
    const int f = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    const int one = 1;
    ::setsockopt(f, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = inet_addr(address.c_str());
    if (::bind(f, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0)
        std::perror("bind"), std::exit(2);
    return f;
}
QByteArray bytes(const void *p, size_t n) { return QByteArray(static_cast<const char *>(p), qsizetype(n)); }
} // namespace

uint32_t millis() { return uint32_t((now() - g_start) * g_speed); }
void delay(uint32_t ms)
{
    listenToCommands();
    ::usleep(useconds_t(std::min(double(ms), ms / g_speed * 4 + 1) * 1000));
}
void pinMode(int, int) {}
void digitalWrite(int, int value)
{
    const bool on = value == LIGHT_ON;
    if (on != g_light)
        ++g_changes;
    g_light = on;
}
int digitalRead(int) { return g_down ? LOW : HIGH; }
void esp_fill_random(void *to, size_t size)
{
    if (::getrandom(to, size, 0) != ssize_t(size))
        std::abort();
}
void enableLoopWDT() {}
void disableLoopWDT() {}
void Chip::restart()
{
    ::execv("/proc/self/exe", g_argv);
    std::abort();
}

bool Preferences::begin(const char *name, bool)
{
    space = g_dir + '/' + name;
    std::error_code e;
    std::filesystem::create_directories(space, e);
    return !e;
}
size_t Preferences::getBytesLength(const char *key)
{
    std::error_code e;
    const auto n = std::filesystem::file_size(space + '/' + key, e);
    return e ? 0 : size_t(n);
}
size_t Preferences::getBytes(const char *key, void *to, size_t size)
{
    std::ifstream f(space + '/' + key, std::ios::binary);
    f.read(static_cast<char *>(to), std::streamsize(size));
    return size_t(f.gcount());
}
size_t Preferences::putBytes(const char *key, const void *from, size_t size)
{
    std::ofstream f(space + '/' + key, std::ios::binary | std::ios::trunc);
    f.write(static_cast<const char *>(from), std::streamsize(size));
    f.close();
    return f ? size : 0;
}
bool Preferences::remove(const char *key) { return std::filesystem::remove(space + '/' + key); }
bool Preferences::clear() { return std::filesystem::remove_all(space) > 0; }

void Radio::begin(const char *name, const char *password) { g_name = name, g_password = password, g_begun = millis(); }
int Radio::status()
{
    if (!g_wifi || millis() - g_begun < 300)
        return WL_DISCONNECTED;
    for (const Net &n : g_air)
        if (n.name == g_name && n.password == g_password)
            return WL_CONNECTED;
    return WL_DISCONNECTED;
}
void Radio::scanNetworks(bool) { g_scan = millis(); }
int Radio::scanComplete() { return millis() - g_scan < 5000 ? -1 : int(g_air.size()); }
String Radio::SSID(int i) { return g_air.at(size_t(i)).name; }
int Radio::channel(int i) { return g_air.at(size_t(i)).channel; }
bool Radio::softAP(const char *name, const char *password, int channel, int, int, bool, int auth)
{
    std::printf("[own Wi-Fi: %s, channel %d, %s]\n", name, channel, auth == WIFI_AUTH_WPA2_WPA3_PSK ? "WPA2 and WPA3" : "WPA2");
    return strlen(password) >= 8;
}
bool DNSServer::start(uint16_t, const char *name, IPAddress to) { return std::printf("[every name (%s) is %s]\n", name, inet_ntoa(in_addr{to.v})) > 0; }

void WebServer::begin()
{
    own = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    const int one = 1;
    ::setsockopt(own, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(g_port);
    a.sin_addr.s_addr = inet_addr(g_address.c_str());
    if (::bind(own, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || ::listen(own, 5) != 0)
        std::perror("bind"), std::exit(2);
}
void WebServer::handleClient()
{
    client = ::accept4(own, nullptr, nullptr, SOCK_CLOEXEC);
    if (client < 0)
        return;
    const timeval wait{2, 0};
    ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    std::string in;
    size_t head = std::string::npos, size = 0;
    char b[4096];
    while (head == std::string::npos || in.size() < head + 4 + size) {
        const ssize_t n = ::recv(client, b, sizeof b, 0);
        if (n <= 0)
            break;
        in.append(b, size_t(n));
        if (head == std::string::npos && (head = in.find("\r\n\r\n")) != std::string::npos)
            for (const char *key : {"\r\nContent-Length: ", "\r\ncontent-length: "})
                if (const size_t at = in.find(key); at < head)
                    size = size_t(std::atoi(in.c_str() + at + strlen(key)));
    }
    headers.clear();
    args.clear();
    out.clear();
    if (head != std::string::npos) {
        for (const std::string &w : wanted)
            for (size_t at = in.find("\r\n"); at < head; at = in.find("\r\n", at + 2))
                if (strncasecmp(in.c_str() + at + 2, (w + ": ").c_str(), w.size() + 2) == 0)
                    headers[w] = in.substr(at + 4 + w.size(), in.find("\r\n", at + 2) - at - 4 - w.size());
        const auto decoded = [](const std::string &t) {
            std::string d;
            for (size_t i = 0; i < t.size(); ++i)
                if (t[i] == '%' && i + 2 < t.size())
                    d += char(std::strtol(t.substr(i + 1, 2).c_str(), nullptr, 16)), i += 2;
                else
                    d += t[i] == '+' ? ' ' : t[i];
            return d;
        };
        const std::string body = in.substr(head + 4);
        for (size_t at = 0; at < body.size();) {
            const size_t end = std::min(body.find('&', at), body.size()), is = body.find('=', at);
            if (is < end)
                args[decoded(body.substr(at, is - at))] = decoded(body.substr(is + 1, end - is - 1));
            at = end + 1;
        }
        const size_t from = in.find(' ') + 1;
        const auto page = pages.find({in.substr(from, in.find(' ', from) - from), in[0] == 'P' ? HTTP_POST : HTTP_GET});
        page != pages.end() ? page->second() : other();
    }
    ::close(client);
}
void WebServer::send(int code, const char *type, const String &text)
{
    const std::string all = "HTTP/1.1 " + std::to_string(code) + " x\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(text.length()) + "\r\nConnection: close\r\n" + out + "\r\n" + text.s;
    for (size_t at = 0; at < all.size();) {
        const ssize_t n = ::send(client, all.data() + at, all.size() - at, MSG_NOSIGNAL);
        if (n <= 0)
            return;
        at += size_t(n);
    }
}

IPAddress Radio::localIP() { return {inet_addr(g_address.c_str())}; }

void WiFiUDP::begin(uint16_t)
{
    own = openPort(g_address, g_port);
    all = openPort("127.255.255.255", g_port);
}
void WiFiUDP::stop()
{
    ::close(own);
    ::close(all);
    own = all = -1;
}
int WiFiUDP::parsePacket()
{
    if (!in.empty())
        return 0; // (as on the board: the one before has to be read first)
    char b[1500];
    for (const int f : {own, all}) {
        socklen_t l = sizeof from;
        const ssize_t n = ::recvfrom(f, b, sizeof b, 0, reinterpret_cast<sockaddr *>(&from), &l);
        if (n > 0) {
            in.assign(b, size_t(n));
            return int(n);
        }
    }
    return 0;
}
int WiFiUDP::read(uint8_t *to, size_t size)
{
    const size_t n = std::min(size, in.size());
    memcpy(to, in.data(), n);
    in.erase(0, n);
    return int(n);
}
void WiFiUDP::endPacket() { ::sendto(own, out.data(), out.size(), 0, reinterpret_cast<sockaddr *>(&from), sizeof from); }

int sodium_init() { return 0; }
int sodium_memcmp(const void *a, const void *b, size_t size) { return memcmp(a, b, size); }
void sodium_memzero(void *to, size_t size) { crypto_wipe(to, size); }
int crypto_scalarmult_curve25519(uint8_t *out, const uint8_t *secret, const uint8_t *point)
{
    crypto_x25519(out, secret, point);
    static const uint8_t zero[32] = {};
    return memcmp(out, zero, 32) == 0 ? -1 : 0;
}
int crypto_scalarmult_curve25519_base(uint8_t *out, const uint8_t *secret) { return crypto_x25519_public_key(out, secret), 0; }
int crypto_hash_sha256(uint8_t *out, const uint8_t *text, unsigned long long size)
{
    memcpy(out, QCryptographicHash::hash(bytes(text, size), QCryptographicHash::Sha256).constData(), 32);
    return 0;
}
int crypto_auth_hmacsha256_init(crypto_auth_hmacsha256_state *s, const uint8_t *key, size_t size)
{
    s->key.assign(reinterpret_cast<const char *>(key), size);
    s->text.clear();
    return 0;
}
int crypto_auth_hmacsha256_update(crypto_auth_hmacsha256_state *s, const uint8_t *text, unsigned long long size)
{
    s->text.append(reinterpret_cast<const char *>(text), size);
    return 0;
}
int crypto_auth_hmacsha256_final(crypto_auth_hmacsha256_state *s, uint8_t *mac)
{
    memcpy(mac, QMessageAuthenticationCode::hash(bytes(s->text.data(), s->text.size()), bytes(s->key.data(), s->key.size()), QCryptographicHash::Sha256).constData(), 32);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 4)
        return 1;
    g_argv = argv;
    g_dir = argv[1];
    g_address = argv[2];
    g_port = uint16_t(std::atoi(argv[3]));
    if (argc > 4)
        g_speed = std::atof(argv[4]);
    readAir();
    setup();
    for (;;)
        loop();
}
