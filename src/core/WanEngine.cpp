#include "core/WanEngine.h"

#include "core/AiEngine.h"
#include "core/Launcher.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLibrary>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QtCore/qcoreapplication_platform.h>
#include <QJniObject>
#endif
#include <QMetaObject>
#include <QMutexLocker>
#include <cstring>

namespace qb {
namespace wan {

namespace {

QString say(const char *text) { return QCoreApplication::translate("qb::wan", text); }

QString fromC(const char *s, int maxLen)
{
    return QString::fromUtf8(s, int(qstrnlen(s, size_t(maxLen))));
}

} // namespace

QString partId() { return QStringLiteral("wan-sync"); }
QString keyEntry() { return QStringLiteral("Live Sync internet key"); }

QString libraryPath()
{
    if (QB_TEST_ENV_SET("QB_WAN_LIB")) {
        const QString f = QB_TEST_ENV("QB_WAN_LIB");
        if (!f.contains(QLatin1Char('/')))
            return f;   // (the suites' app: a library of the APK, by its name)
        return QFileInfo::exists(f) ? QFileInfo(f).absoluteFilePath() : QString();
    }
    return QStringLiteral("qbwan");   // libqbwan.so among the APK's libraries; QLibrary finds it by its name
}

Engine &Engine::instance()
{
    static Engine e;
    return e;
}

bool Engine::ensureLoaded(QString *error)
{
    QMutexLocker g(&m_mutex);
    if (m_api)
        return true;
    auto failed = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    const QString path = libraryPath();
    if (path.isEmpty())
        return failed(say(QT_TRANSLATE_NOOP("qb::wan", "The part \"Live Sync over the Internet\" is not installed or switched off (Add-on Manager).")));
    auto *lib = new QLibrary(path);
    if (!lib->load()) {
        const QString e = lib->errorString();
        delete lib;
        return failed(say(QT_TRANSLATE_NOOP("qb::wan", "The library of Live Sync over the internet could not be loaded: %1")).arg(e));
    }
    auto get = reinterpret_cast<qbwan_get_api_fn>(lib->resolve("qbwan_get_api"));
    const qbwan_api *api = get ? get(QBWAN_API_VERSION) : nullptr;
    if (!api || api->version < QBWAN_API_VERSION || api->size < int(sizeof(qbwan_api))) {
        lib->unload();
        delete lib;
        return failed(say(QT_TRANSLATE_NOOP("qb::wan", "The library of Live Sync over the internet is older than this version of Quillbinder needs.")));
    }
    m_lib = lib;
    m_api = api;
#ifdef Q_OS_ANDROID
    // (Android 0.109.0) iroh's DNS resolver and its list of network interfaces ask Android through the app's Java VM and a Context:
    // given once, before the first endpoint (the application's Context, which lives as long as the app; kept referenced here)
    using AndroidInit = int (*)(void *, void *);
    if (auto init = reinterpret_cast<AndroidInit>(lib->resolve("qbwan_android_init"))) {
        // (Qt 6.12: context() gives a typed object; QJniObject calls its methods, as in JoinLinks.cpp)
        static const QJniObject appContext = QJniObject(QNativeInterface::QAndroidApplication::context()).callObjectMethod(
            "getApplicationContext", "()Landroid/content/Context;");
        m_androidContext = appContext.isValid() && init(QJniEnvironment::javaVM(), appContext.object()) == 0;
    }
#endif
    return true;
}

QString Engine::version() const
{
    return m_api ? QString::fromUtf8(m_api->library_version()) : QString();
}

bool deviceKey(crypto::KeyStore &keys, QByteArray *key, QString *error)
{
    using Status = crypto::KeyStore::Status;
    auto failed = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QByteArray stored;
    QString why;
    const Status st = keys.read(keyEntry(), &stored, &why);
    if (st == Status::Ok) {
        QByteArray raw = QByteArray::fromBase64(stored);
        stored.fill('\0');
        if (raw.size() != 32)
            return failed(say(QT_TRANSLATE_NOOP("qb::wan", "The internet key of Live Sync in the key store is damaged.")));
        *key = raw;
        raw.fill('\0');
        return true;
    }
    if (st != Status::NotFound)
        return failed(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::wan", "The key store does not answer.")) : why);
    if (!Engine::instance().ensureLoaded(error))
        return false;
    QByteArray made(32, '\0');
    if (Engine::instance().api()->new_secret_key(reinterpret_cast<uint8_t *>(made.data())) != QBWAN_OK)
        return failed(say(QT_TRANSLATE_NOOP("qb::wan", "No new internet key could be made.")));
    QByteArray b64 = made.toBase64();
    QString werr;
    const Status ws = keys.write(keyEntry(), b64, &werr);
    b64.fill('\0');
    if (ws != Status::Ok) {
        made.fill('\0');
        return failed(werr.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::wan", "The internet key of Live Sync cannot be kept in the key store.")) : werr);
    }
    *key = made;
    made.fill('\0');
    return true;
}

QString endpointIdOf(const QByteArray &key)
{
    if (key.size() != 32 || !Engine::instance().ensureLoaded())
        return QString();
    char out[65] = {};
    if (Engine::instance().api()->endpoint_id_of(reinterpret_cast<const uint8_t *>(key.constData()), out) != QBWAN_OK)
        return QString();
    return fromC(out, 65);
}

std::unique_ptr<Endpoint> Endpoint::create(const Settings &s, QString *error)
{
    auto failed = [&](const QString &why) -> std::unique_ptr<Endpoint> {
        if (error)
            *error = why;
        return nullptr;
    };
    if (s.key.size() != 32)
        return failed(say(QT_TRANSLATE_NOOP("qb::wan", "The internet key is missing.")));
    if (!Engine::instance().ensureLoaded(error))
        return nullptr;
    std::unique_ptr<Endpoint> e(new Endpoint());
    e->m_api = Engine::instance().api();
    const QByteArray url = s.relayUrl.toUtf8(), pin = s.pin.toUtf8(), secret = s.secret.toUtf8();
    qbwan_endpoint_params p{};
    p.size = int(sizeof(p));
    p.secret_key = reinterpret_cast<const uint8_t *>(s.key.constData());
    p.relay_url = url.constData();
    p.relay_pin = pin.isEmpty() ? nullptr : pin.constData();
    p.relay_secret = secret.isEmpty() ? nullptr : secret.constData();
    p.relay_quic_port = s.quicPort;
    p.test_flags = s.testFlags;
    p.notify = &Endpoint::notify;
    p.user = e.get();
    const int rc = e->m_api->endpoint_new(&p, &e->m_ep);
    if (rc != QBWAN_OK || !e->m_ep) {
        e->m_ep = nullptr;
        return failed(rc == QBWAN_BAD_ARGS ? say(QT_TRANSLATE_NOOP("qb::wan", "The sync server's address or its key fingerprint is not valid."))
                                           : say(QT_TRANSLATE_NOOP("qb::wan", "Live Sync over the internet could not start: %1"))
                                                 .arg(QString::fromUtf8(e->m_api->last_error(nullptr))));
    }
    const qbwan_endpoint_info i = e->info();
    e->m_id = fromC(i.id, int(sizeof(i.id)));
    return e;
}

Endpoint::~Endpoint()
{
    if (m_ep)
        m_api->endpoint_free(m_ep);   // (no notify runs after it returns; events posted before are dropped with this object)
}

void Endpoint::notify(void *user)
{
    auto *self = static_cast<Endpoint *>(user);
    if (!self->m_posted.exchange(true))
        QMetaObject::invokeMethod(self, &Endpoint::drain, Qt::QueuedConnection);
}

void Endpoint::drain()
{
    m_posted = false;
    if (!m_ep)
        return;
    qbwan_event ev{};
    ev.size = int(sizeof(ev));
    while (m_ep && m_api->poll_event(m_ep, &ev)) {
        const QString text = fromC(ev.text, int(sizeof(ev.text)));
        switch (ev.kind) {
        case QBWAN_EV_RELAY:
            m_relayStatus = ev.status;
            m_relayText = text;
            emit relayChanged(ev.status, text);
            break;
        case QBWAN_EV_INCOMING:
            emit incoming(ev.conn, text);
            break;
        case QBWAN_EV_CONNECTED:
            emit connected(ev.conn, ev.status, text);
            break;
        case QBWAN_EV_READABLE:
            emit readable(ev.conn);
            break;
        case QBWAN_EV_WRITABLE:
            emit writable(ev.conn);
            break;
        case QBWAN_EV_PATH:
            emit pathChanged(ev.conn, ev.path, text);
            break;
        case QBWAN_EV_CLOSED:
            emit closed(ev.conn, ev.status, text);
            break;
        default:
            break;
        }
        ev = qbwan_event{};
        ev.size = int(sizeof(ev));
    }
}

qbwan_endpoint_info Endpoint::info() const
{
    qbwan_endpoint_info i{};
    i.size = int(sizeof(i));
    if (m_ep)
        m_api->endpoint_info(m_ep, &i);
    return i;
}

quint64 Endpoint::connectTo(const QString &peerId, QString *error)
{
    uint64_t conn = 0;
    const QByteArray id = peerId.trimmed().toLatin1();
    if (!m_ep || m_api->connect(m_ep, id.constData(), &conn) != QBWAN_OK) {
        if (error)
            *error = m_ep ? QString::fromUtf8(m_api->last_error(m_ep)) : QString();
        return 0;
    }
    return conn;
}

qint64 Endpoint::read(quint64 conn, char *buf, qint64 len)
{
    return m_ep ? m_api->read(m_ep, conn, reinterpret_cast<uint8_t *>(buf), len) : QBWAN_UNKNOWN;
}

qint64 Endpoint::write(quint64 conn, const char *data, qint64 len)
{
    return m_ep ? m_api->write(m_ep, conn, reinterpret_cast<const uint8_t *>(data), len) : QBWAN_UNKNOWN;
}

qint64 Endpoint::pending(quint64 conn) const
{
    return m_ep ? m_api->pending(m_ep, conn) : QBWAN_UNKNOWN;
}

int Endpoint::path(quint64 conn, QString *address) const
{
    if (!m_ep)
        return QBWAN_PATH_NONE;
    char addr[256] = {};
    const int p = m_api->path(m_ep, conn, addr, int(sizeof(addr)));
    if (address)
        *address = fromC(addr, int(sizeof(addr)));
    return p;
}

QString Endpoint::peerId(quint64 conn) const
{
    char out[65] = {};
    if (!m_ep || m_api->peer_id(m_ep, conn, out) != QBWAN_OK)
        return QString();
    return fromC(out, 65);
}

void Endpoint::close(quint64 conn)
{
    if (m_ep)
        m_api->close(m_ep, conn);
}

void Endpoint::release(quint64 conn)
{
    if (m_ep)
        m_api->conn_free(m_ep, conn);
}

} // namespace wan
} // namespace qb
