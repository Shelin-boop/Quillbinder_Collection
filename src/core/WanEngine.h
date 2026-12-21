#pragma once
// 1.0 (item 164): the program's side of libqbwan, the WAN library of Live Sync over the internet (src/tools/QbWan.h). As the
// AI engine (core/AiEngine.h): no link-time dependency; the library is opened with QLibrary only when an endpoint is made,
// which happens only while WAN sync is switched on (off by default; N3 adds the switch). With WAN off nothing of it is
// loaded: no library, no thread, no socket (suite wan1 checks it).
//   where the library is   Linux: the part "wan-sync" (its engine/lib/libqbwan.so, packaging/builtin-addons.txt);
//                          Windows: qbwan.dll beside the program; Android: libqbwan.so inside the APK
//   the device's iroh key  32 bytes in the key store, entry "Live Sync internet key", beside Live Sync's device key; made at
//                          the first use (a new key is a new endpoint id: the host's join code then names the new one)
// An Endpoint lives on the thread that made it (the window's): the library's events come to it through that thread's event
// loop as signals. The library is never unloaded (its threads run until the program ends).
#include "core/crypto/KeyStore.h"
#include "tools/QbWan.h"

#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QString>
#include <atomic>
#include <memory>

class QLibrary;

namespace qb {
namespace wan {

QString partId();   // "wan-sync"
QString keyEntry(); // "Live Sync internet key"

// The library's file ("" when it is not there: the part not installed or switched off). The test switch QB_WAN_LIB names
// another file (the suites use the build's own).
QString libraryPath();

class Engine
{
public:
    static Engine &instance();
    // Loads libqbwan once; false with the reason (for the writer).
    bool ensureLoaded(QString *error = nullptr);
    const qbwan_api *api() const { return m_api; }
    bool isLoaded() const { return m_api != nullptr; }
    QString version() const;
    // Android 0.109.0: the library was given the app's Java VM and Context (qbwan_android_init) when it was loaded, which iroh's DNS
    // resolver and interface list need on Android
    bool androidContextGiven() const { return m_androidContext; }

private:
    Engine() = default;
    QMutex m_mutex;
    QLibrary *m_lib = nullptr;
    const qbwan_api *m_api = nullptr;
    bool m_androidContext = false;
};

// The device's iroh key (32 bytes) from the key store, made and kept there at the first call (loads the library for that).
// false with the reason when the store does not answer or the entry is damaged (never replaced silently).
bool deviceKey(crypto::KeyStore &keys, QByteArray *key, QString *error = nullptr);
// the endpoint id (64 hex digits) of a key
QString endpointIdOf(const QByteArray &key);

class Endpoint : public QObject
{
    Q_OBJECT
public:
    struct Settings {
        QByteArray key;        // 32 bytes
        QString relayUrl;      // "https://host[:port]"
        QString pin;           // 64 hex digits, or empty for the ordinary roots
        QString secret;        // the server's secret
        int quicPort = 0;      // 0: QBWAN_DEFAULT_QUIC_PORT
        int testFlags = 0;     // QBWAN_TEST_* (the suites)
    };
    // Starts an endpoint (loads the library first); nullptr with the reason.
    static std::unique_ptr<Endpoint> create(const Settings &settings, QString *error = nullptr);
    ~Endpoint() override;

    QString id() const { return m_id; }
    // QBWAN_OK when connected to the relay, else a QBWAN_RELAY_* code, with the library's text
    int relayStatus() const { return m_relayStatus; }
    QString relayText() const { return m_relayText; }
    qbwan_endpoint_info info() const;

    // a connection to `peerId` (0 and *error when the id is not one); connected() says how it went
    quint64 connectTo(const QString &peerId, QString *error = nullptr);
    // as QbWan.h: the count, QBWAN_WOULD_BLOCK, QBWAN_CLOSED or QBWAN_UNKNOWN
    qint64 read(quint64 conn, char *buf, qint64 len);
    qint64 write(quint64 conn, const char *data, qint64 len);
    qint64 pending(quint64 conn) const;
    int path(quint64 conn, QString *address = nullptr) const;
    QString peerId(quint64 conn) const;
    void close(quint64 conn);
    void release(quint64 conn);

signals:
    void relayChanged(int status, const QString &text);
    void incoming(quint64 conn, const QString &peer);
    void connected(quint64 conn, int status, const QString &text);
    void readable(quint64 conn);
    void writable(quint64 conn);
    void pathChanged(quint64 conn, int path, const QString &address);
    void closed(quint64 conn, int status, const QString &text);

private:
    Endpoint() = default;
    static void notify(void *user);
    void drain();
    const qbwan_api *m_api = nullptr;
    qbwan_endpoint *m_ep = nullptr;
    QString m_id;
    int m_relayStatus = QBWAN_RELAY_CONNECTING;
    QString m_relayText;
    std::atomic<bool> m_posted{false};
};

} // namespace wan
} // namespace qb
