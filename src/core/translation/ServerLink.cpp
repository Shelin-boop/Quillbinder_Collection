#include "core/translation/ServerLink.h"

#include "core/Paths.h"
#include "core/TestSwitches.h"
#include "core/translation/NamedKeyStore.h"
#include "core/translation/Wire.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QSaveFile>
#include <QThread>

#include <algorithm>
#include <cstring>
#include <utility>

namespace qb {
namespace translation {

using collab::Discovery;
using collab::net::DeviceIdentity;
using collab::net::Frame;
using collab::net::Link;
using collab::net::PairingSession;
using collab::net::PeerInfo;
using collab::net::PeerRecord;
using collab::net::PeerStore;
using collab::net::TlsLink;
using collab::net::TrustPolicy;

// a connection to a translation server (its first message has a number of its own)
static collab::net::TrustPolicy ofTranslation(collab::net::TrustPolicy p)
{
    p.hello = collab::net::kTranslationHello;
    return p;
}

namespace {

QString say(const char *text) { return QCoreApplication::translate("qb::translation", text); }

constexpr int kMaxOthers = 7;         // so many addresses of the server are kept beside the one of the last time
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

thread_local QByteArray t_error;
std::atomic<ServerLink *> s_table{nullptr};

} // namespace

// ---------------------------------------------------------------- the table (tools/QbAi.h)

// What answer() is given as its model: nothing but a name for "the server". The connection behind it comes and goes by itself.
struct RemoteModel {
    ServerLink *link;
};

struct TableCalls {
    static int failed(const QString &why, int status = QBAI_ERROR)
    {
        t_error = why.toUtf8();
        return status;
    }
    static const char *version() { return "Quillbinder Translation Server"; }
    static const char *lastError() { return t_error.constData(); }
    static int deviceCount(int) { return 0; }
    static int deviceGet(int, qbai_device *) { return QBAI_BAD_ARGS; }
    static void setThreads(int) {}
    static int threads() { return 1; }
    static int64_t modelMemory(int, const char *, const char *, int) { return 0; }

    // waits in the calling thread until the main thread has the answer; the caller's cancel is asked 20 times a second
    static int wait(ServerLink *link, const std::shared_ptr<ServerLink::Ask> &ask, int (*cancel)(void *), void *user)
    {
        if (QThread::currentThread() == link->thread())
            return failed(QStringLiteral("the translation server is asked from the program's own thread"));
        QMetaObject::invokeMethod(link, [link, ask] { link->submit(ask); }, Qt::QueuedConnection);
        QMutexLocker l(&ask->mutex);
        while (!ask->done) {
            if ((cancel && cancel(user) != 0) || link->m_closed) {
                l.unlock();
                QMetaObject::invokeMethod(link, [link, n = ask->n] { link->drop(n); }, Qt::QueuedConnection);
                return QBAI_CANCELLED;
            }
            ask->ready.wait(&ask->mutex, 50);
        }
        if (ask->status != QBAI_OK)
            t_error = ask->error.toUtf8();
        return ask->status;
    }

    static qbai_model *load(const qbai_load_params *)
    {
        ServerLink *link = s_table;
        if (!link)
            return nullptr;
        auto ask = std::make_shared<ServerLink::Ask>();
        ask->n = link->m_next++;
        if (wait(link, ask, nullptr, nullptr) != QBAI_OK)
            return nullptr;
        return reinterpret_cast<qbai_model *>(new RemoteModel{link});
    }
    static void unload(qbai_model *model) { delete reinterpret_cast<RemoteModel *>(model); }
    static int modelInfo(qbai_model *, qbai_model_info *out)
    {
        if (!out || out->size < int(sizeof *out))
            return QBAI_BAD_ARGS;
        const int size = out->size;
        std::memset(out, 0, sizeof *out);
        out->size = size;
        out->kind = QBAI_LANGUAGE;
        qstrncpy(out->type, "language", sizeof out->type);
        return QBAI_OK;
    }
    static const char *noName(qbai_model *, int) { return nullptr; }

    static int answer(qbai_model *model, const qbai_answer_params *p)
    {
        if (!model || !p || !p->text || p->size < int(sizeof *p))
            return failed(QStringLiteral("no text"), QBAI_BAD_ARGS);
        ServerLink *link = reinterpret_cast<RemoteModel *>(model)->link;
        const QByteArray text(p->text), begin(p->begin ? p->begin : "");
        if (text.size() + begin.size() > kMaxTextBytes)
            return failed(ServerLink::sentence(fail::tooLong(), link->info().name), QBAI_BAD_ARGS);
        QJsonArray banned;
        for (const char *const *b = p->banned; b && *b && banned.size() < kMaxBanned; ++b)
            banned << QString::fromUtf8(*b);
        auto ask = std::make_shared<ServerLink::Ask>();
        ask->n = link->m_next++;
        ask->message = QJsonObject{{QStringLiteral("t"), QStringLiteral("TS_ASK")},
                                   {QStringLiteral("n"), qint64(ask->n)},
                                   {QStringLiteral("text"), QString::fromUtf8(text)},
                                   {QStringLiteral("begin"), QString::fromUtf8(begin)},
                                   {QStringLiteral("banned"), banned},
                                   {QStringLiteral("max"), p->max_tokens},
                                   {QStringLiteral("lines"), p->lines},
                                   {QStringLiteral("choices"), p->choices}};
        const int status = wait(link, ask, p->cancel, p->user);
        if (status == QBAI_OK && p->answer)
            for (int i = 0; i < ask->answers.size(); ++i)
                p->answer(i, ask->answers.at(i).toUtf8().constData(), p->user);
        return status;
    }

    // what a server does not do: never called for a language model
    static int noTranscribe(qbai_model *, const float *, int64_t, const qbai_transcribe_params *, char **) { return QBAI_UNSUPPORTED; }
    static void noFree(char *) {}
    static int noSynthesize(qbai_model *, const qbai_synth_params *, qbai_pcm *) { return QBAI_UNSUPPORTED; }
    static void noFreePcm(qbai_pcm *) {}
    static int noStretch(const float *, int64_t, int, float, qbai_pcm *) { return QBAI_UNSUPPORTED; }
    static qbai_stretcher *noBegin(int, float) { return nullptr; }
    static int noFeed(qbai_stretcher *, const float *, int64_t, qbai_pcm *) { return QBAI_UNSUPPORTED; }
    static int noEnd(qbai_stretcher *, qbai_pcm *) { return QBAI_UNSUPPORTED; }
    static int noDetect(qbai_model *, const float *, int64_t, const char *const *, int, float *) { return QBAI_UNSUPPORTED; }
    static qbai_output *noOpen(int, int) { return nullptr; }
    static int noWrite(qbai_output *, const float *, int64_t) { return QBAI_UNSUPPORTED; }
    static int noOutput(qbai_output *) { return QBAI_UNSUPPORTED; }
    static void noClose(qbai_output *) {}
    static int64_t noPlayed(qbai_output *) { return 0; }
    static int noPitch(const float *, int64_t, int, float, float, qbai_pcm *) { return QBAI_UNSUPPORTED; }

    static const qbai_api *table()
    {
        static const qbai_api api = [] {
            qbai_api a{};
            a.version = 4;
            a.size = int(sizeof a);
            a.engine_version = version;
            a.last_error = lastError;
            a.device_count = deviceCount;
            a.device_get = deviceGet;
            a.set_threads = setThreads;
            a.threads = threads;
            a.model_memory = modelMemory;
            a.load = load;
            a.unload = unload;
            a.model_info = modelInfo;
            a.voice_name = noName;
            a.language_name = noName;
            a.transcribe = noTranscribe;
            a.free_text = noFree;
            a.synthesize = noSynthesize;
            a.free_pcm = noFreePcm;
            a.stretch = noStretch;
            a.stretch_begin = noBegin;
            a.stretch_feed = noFeed;
            a.stretch_end = noEnd;
            a.detect_language = noDetect;
            a.output_open = noOpen;
            a.output_write = noWrite;
            a.output_pause = noOutput;
            a.output_resume = noOutput;
            a.output_stop = noOutput;
            a.output_close = noClose;
            a.output_played = noPlayed;
            a.stretch_pitch = noPitch;
            a.answer = answer;
            return a;
        }();
        return &api;
    }
};

const qbai_api *ServerLink::table() const
{
    s_table = const_cast<ServerLink *>(this);
    return TableCalls::table();
}

void ServerLink::Ask::finish(int withStatus, const QStringList &withAnswers, const QString &withError)
{
    {
        QMutexLocker l(&mutex);
        if (done)
            return;
        done = true;
        status = withStatus;
        answers = withAnswers;
        error = withError;
        ready.wakeAll();
    }
    if (then)
        then();
}

// ---------------------------------------------------------------- what is kept

QString ServerLink::deviceKeyEntry() { return QStringLiteral("Translation server device key"); }

static ServerLink *s_own = nullptr;   // (main thread)

void ServerLink::shutdownInstance()
{
    if (s_own)
        s_own->closeForExit();
}

ServerLink &ServerLink::instance()
{
    static ServerLink *link = [] {
        Config c;
#ifdef QB_TEST_SWITCHES
        // (test builds: a server on this very computer, found without the network)
        c.udp.onlyLoopback = c.udp.includeLoopback = QB_TEST_ENV_SET("QB_TEST_TS_LOOPBACK");
        if (QB_TEST_ENV_SET("QB_TEST_TS_MDNS_PORT"))
            c.udp.port = quint16(QB_TEST_ENV_INT("QB_TEST_TS_MDNS_PORT", nullptr));
#endif
        s_own = new ServerLink(c);   // (never deleted: a work thread may still be on its way out of the table's functions)
        return s_own;
    }();
    return *link;
}

ServerLink::ServerLink(const Config &config, QObject *parent)
    : QObject(parent)
    , m_cfg(config)
    , m_id(config.identity)
{
    for (QTimer *t : {&m_stepTimer, &m_searchTimer, &m_quickTimer, &m_idleTimer})
        t->setSingleShot(true);
    m_searchTimer.setInterval(m_cfg.searchMs);
    m_pingTimer.setInterval(m_cfg.pingMs);
    m_quickTimer.setInterval(m_cfg.quickMs);
    m_idleTimer.setInterval(m_cfg.idleMs);
    connect(&m_stepTimer, &QTimer::timeout, this, &ServerLink::dialNext);
    connect(&m_searchTimer, &QTimer::timeout, this, [this] {
        m_locating = false;
        releaseDiscovery();
        dialNext();   // (or gives up)
    });
    connect(&m_pingTimer, &QTimer::timeout, this, [this] {
        if (!m_link)
            return;
        if (nowMs() - m_lastHeard > m_cfg.silentMs)
            m_link->close(QStringLiteral("SILENT"));   // (onLost asks once more on a new connection)
        else
            m_link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_PING")}});
    });
    connect(&m_quickTimer, &QTimer::timeout, this, [this] {
        if (m_link)
            m_link->close(QStringLiteral("SILENT"));
    });
    connect(&m_idleTimer, &QTimer::timeout, this, [this] {
        if (m_link && m_asks.isEmpty())
            m_link->close();
    });
    m_peers = std::make_unique<PeerStore>(dir());
    readServer();
}

ServerLink::~ServerLink()
{
    if (s_table == this)
        s_table = nullptr;
    closeForExit();
    for (const QPointer<TlsLink> &l : QList<QPointer<TlsLink>>{m_link, m_pairLink} + m_dialing)
        if (l) {
            l->disconnect(this);
            l->close();
        }
}

QString ServerLink::dir() const
{
    return m_cfg.dir.isEmpty() ? QDir::cleanPath(dataDir() + QStringLiteral("/translation-server")) : m_cfg.dir;
}

ServerLink::Info ServerLink::info() const
{
    QMutexLocker l(&m_infoMutex);
    return m_info;
}

// the paired server's record (one with an empty pin: none)
PeerRecord ServerLink::record() const
{
    const QList<PeerRecord> all = m_peers->peers();
    return all.isEmpty() ? PeerRecord() : all.last();
}

void ServerLink::readServer()
{
    const PeerRecord r = record();
    Info i;
    if (!r.pin.isEmpty()) {
        QFile f(dir() + QStringLiteral("/server.json"));
        const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        i.name = r.name;
        if (o.value(QStringLiteral("pin")).toString() == QString::fromLatin1(r.pin.toHex())) {
            i.host = o.value(QStringLiteral("host")).toString();
            i.port = quint16(o.value(QStringLiteral("port")).toInt());
            for (const QJsonValue &v : o.value(QStringLiteral("others")).toArray())
                if (i.others.size() < kMaxOthers)
                    i.others << v.toString();
            i.model = o.value(QStringLiteral("model")).toString();
            i.prompt = o.value(QStringLiteral("prompt")).toString();
        }
    }
    QMutexLocker l(&m_infoMutex);
    m_info = i;
}

void ServerLink::writeServer(const Info &i)
{
    QSaveFile f(dir() + QStringLiteral("/server.json"));
    if (!f.open(QIODevice::WriteOnly))
        return;   // (the next connection finds the server by its announcement)
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("pin"), QString::fromLatin1(record().pin.toHex())},
                                      {QStringLiteral("host"), i.host},
                                      {QStringLiteral("port"), int(i.port)},
                                      {QStringLiteral("others"), QJsonArray::fromStringList(i.others)},
                                      {QStringLiteral("model"), i.model},
                                      {QStringLiteral("prompt"), i.prompt}})
                .toJson());
    f.commit();
}

void ServerLink::setInfo(const Info &i)
{
    {
        QMutexLocker l(&m_infoMutex);
        if (m_info.name == i.name && m_info.host == i.host && m_info.port == i.port && m_info.others == i.others && m_info.model == i.model && m_info.prompt == i.prompt)
            return;
        m_info = i;
    }
    if (i.isSet())
        writeServer(i);
    emit infoChanged();
}

bool ServerLink::ensureIdentity(QString *error)
{
    if (m_id)
        return true;
    QDir().mkpath(dir());
    // (the pairing's secrets are in this folder: for this user alone)
    QFile::setPermissions(dir(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    NamedKeyStore keys(m_cfg.keys ? *m_cfg.keys : crypto::KeyStore::system(), deviceKeyEntry());
    m_ownId = DeviceIdentity::loadOrCreate(dir(), keys, error);
    m_id = m_ownId.get();
    return m_id != nullptr;
}

// ---------------------------------------------------------------- finding

Discovery *ServerLink::discovery()
{
    if (!m_cfg.discovery)
        return nullptr;
    if (!m_discovery) {
        m_discovery.reset(Discovery::createUdp(m_cfg.udp));
        m_discovery->setService(collab::mdns::translationServiceName());
        m_discovery->setAcceptLoopback(m_cfg.udp.onlyLoopback);
        for (auto signal : {&Discovery::peerFound, &Discovery::peerChanged})
            connect(m_discovery.get(), signal, this, [this] {
                lookThroughFound();
                emit foundChanged();
            });
        connect(m_discovery.get(), &Discovery::peerLost, this, &ServerLink::foundChanged);
        m_discovery->startAndKeep();
        m_discovery->setEager(true);
    }
    return m_discovery.get();
}

// the search costs power (and on Android holds a lock of the Wi-Fi): it runs only while something is looked for
void ServerLink::releaseDiscovery()
{
    if (m_searching || m_locating || !m_discovery)
        return;
    m_discovery->disconnect(this);
    m_discovery->stop();
    m_discovery.release()->deleteLater();   // (this may be called from one of its signals)
}

void ServerLink::startSearch()
{
    m_searching = true;
    discovery();
}

void ServerLink::stopSearch()
{
    m_searching = false;
    releaseDiscovery();
}

QList<ServerLink::Found> ServerLink::found() const
{
    QList<Found> out;
    if (m_discovery)
        for (const collab::mdns::PeerInfo &p : m_discovery->peers())
            if (p.pairingOpen && !p.addresses.isEmpty())
                out << Found{p.id, p.addresses.first().toString(), p.port};
    return out;
}

// "192.168.1.20:50574" (a name or an IPv4 address: there is one colon)
static QString place(const QString &host, quint16 port) { return host + QLatin1Char(':') + QString::number(port); }

// the paired server announces itself with an id that only this device knows (it changes every hour): its address now
void ServerLink::lookThroughFound()
{
    if (!m_locating || !m_discovery || m_link)
        return;
    const PeerRecord r = record();
    const qint64 hour = nowMs() / 3600000;
    QStringList now;
    for (const collab::mdns::PeerInfo &p : m_discovery->peers())
        if (r.announces(p.id, hour))
            for (const QHostAddress &a : p.addresses)
                if (const QString at = place(a.toString(), p.port); !m_tried.contains(at) && !m_queue.contains(at))
                    now << at;
    if (now.isEmpty())
        return;
    m_queue = now + m_queue;   // (what the network says now comes before what is remembered)
    if (!m_stepTimer.isActive())
        dialNext();
}

// ---------------------------------------------------------------- the connection

void ServerLink::connectNow()
{
    if (m_link || m_connecting)
        return;
    const PeerRecord r = record();
    if (r.pin.isEmpty())
        return giveUp(QStringLiteral("NONE"));
    QString why;
    if (!ensureIdentity(&why)) {
        const auto waiting = std::exchange(m_asks, {});
        for (const auto &a : waiting)
            a->finish(QBAI_ERROR, {}, why);
        return settle();
    }
    m_connecting = true;
    m_refusal = QStringLiteral("UNREACHABLE");
    const Info i = info();
    m_queue.clear();
    m_tried.clear();
    if (!i.host.isEmpty() && i.port)
        m_queue << place(i.host, i.port);
    m_queue << i.others;
    if (Discovery *d = discovery(); d && d->running()) {
        m_locating = true;
        m_searchTimer.start();
        lookThroughFound();
    }
    if (!m_stepTimer.isActive())
        dialNext();
}

// The next address, while the ones before it are still being tried: in a foreign network the addresses of home answer nothing at all,
// and waiting for each would take a long time. With nothing left to try and nothing to wait for, it is given up.
void ServerLink::dialNext()
{
    if (!m_connecting)
        return;
    while (!m_queue.isEmpty()) {
        const QString at = m_queue.takeFirst();
        const qsizetype colon = at.lastIndexOf(QLatin1Char(':'));
        const quint16 port = at.mid(colon + 1).toUShort();
        if (colon < 1 || !port || m_tried.contains(at))
            continue;
        const bool first = m_tried.isEmpty();
        m_tried << at;
        dial(at.left(colon), port);
        m_stepTimer.start(first ? m_cfg.firstMs : m_cfg.stepMs);
        return;
    }
    m_stepTimer.stop();
    if (m_dialing.isEmpty() && !m_locating) {
        endDialing();
        giveUp(m_refusal);
    }
}

void ServerLink::endDialing()
{
    m_connecting = false;
    m_queue.clear();
    m_stepTimer.stop();
    const auto all = std::exchange(m_dialing, {});
    for (const QPointer<TlsLink> &l : all)
        if (l) {
            l->disconnect(this);
            l->close();
            l->deleteWhenDone();
        }
}

void ServerLink::dial(const QString &host, quint16 port)
{
    TlsLink *link = TlsLink::connectTo(host, port, m_id, ofTranslation(TrustPolicy::pinned(record().pin, m_peers.get())), this);
    m_dialing << link;
    QTimer::singleShot(m_cfg.dialMs, link, [this, link] {
        if (m_dialing.contains(link))
            link->close(QStringLiteral("TIMEOUT"));
    });
    connect(link, &Link::stateChanged, this, [this, link, host, port](Link::State st) {
        if (st != Link::State::Ready || !m_dialing.contains(link))
            return;
        m_dialing.removeAll(link);
        Info i = info();
        const QString at = place(host, port);
        if (const QString last = place(i.host, i.port); !i.host.isEmpty() && last != at)
            i.others.prepend(last);
        i.others.removeAll(at);
        i.others = i.others.mid(0, kMaxOthers);
        i.host = host;
        i.port = port;
        setInfo(i);
        onReady(link);
    });
    connect(link, &Link::closed, this, [this, link](const QString &code) {
        link->deleteWhenDone();
        if (m_dialing.removeAll(link))
            dialFailed(code);
        else if (link == m_link)
            onLost(code);
    });
}

void ServerLink::dialFailed(const QString &code)
{
    // (what a computer at the server's old address says is told only when the server is found nowhere else)
    if (code == QLatin1String("NOT_PAIRED") || code == QLatin1String("PROTOCOL_VERSION"))
        m_refusal = code;
    dialNext();
}

void ServerLink::onReady(TlsLink *link)
{
    endDialing();
    m_searchTimer.stop();
    m_locating = false;
    m_link = link;
    m_greeted = false;
    m_state.clear();
    m_lastHeard = nowMs();
    releaseDiscovery();
    connect(link, &Link::frameReceived, this, &ServerLink::onFrame);
    link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_HELLO")}, {QStringLiteral("v"), kWireVersion}});
    settle();
    emit connectedChanged();
}

void ServerLink::onFrame(const Frame &frame)
{
    if (sender() != m_link)
        return;
    m_lastHeard = nowMs();
    m_quickTimer.stop();
    bool ok = false;
    const QJsonObject o = frame.object(&ok);
    const QString t = o.value(QStringLiteral("t")).toString();
    if (!ok)
        return m_link->close(QStringLiteral("BAD_FRAME"));
    if (t == QLatin1String("TS_STATE")) {
        if (o.value(QStringLiteral("v")).toInt() != kWireVersion) {
            giveUp(QStringLiteral("PROTOCOL_VERSION"));
            return m_link->close(QStringLiteral("PROTOCOL_VERSION"));
        }
        Info i = info();
        i.name = o.value(QStringLiteral("name")).toString().left(100);
        if (i.name.trimmed().isEmpty())
            i.name = record().name;
        i.model = o.value(QStringLiteral("model")).toString().left(100);
        i.prompt = o.value(QStringLiteral("prompt")).toString().left(20);
        // its addresses now, before the ones it had (a VPN that is off at the moment has its address again later)
        if (const int port = o.value(QStringLiteral("port")).toInt(); port > 0 && port < 65536) {
            QStringList now;
            for (const QJsonValue &v : o.value(QStringLiteral("addrs")).toArray())
                if (const QHostAddress a(v.toString()); a.protocol() == QAbstractSocket::IPv4Protocol && isLocalAddress(a) && (!a.isLoopback() || m_cfg.udp.onlyLoopback))
                    now << place(a.toString(), quint16(port));
            i.others = now + i.others;
            i.others.removeAll(place(i.host, i.port));
            i.others.removeDuplicates();
            i.others = i.others.mid(0, kMaxOthers);
        }
        setInfo(i);
        m_state = o.value(QStringLiteral("state")).toString();
        m_greeted = true;
        flush();
    } else if (t == QLatin1String("TS_ANSWER") || t == QLatin1String("TS_FAIL")) {
        const std::shared_ptr<Ask> ask = m_asks.take(quint64(o.value(QStringLiteral("n")).toInteger()));
        if (!ask)
            return;   // (stopped meanwhile)
        if (t == QLatin1String("TS_ANSWER")) {
            QStringList answers;
            for (const QJsonValue &v : o.value(QStringLiteral("answers")).toArray())
                answers << v.toString();
            ask->finish(QBAI_OK, answers, QString());
        } else {
            ask->finish(QBAI_ERROR, {}, sentence(o.value(QStringLiteral("code")).toString(), info().name));
        }
        settle();
    }
}

// what waits goes out, once the server has told its state
void ServerLink::flush()
{
    if (!m_link || !m_greeted)
        return;
    QList<quint64> order = m_asks.keys();
    std::sort(order.begin(), order.end());
    for (const quint64 n : std::as_const(order)) {
        const std::shared_ptr<Ask> ask = m_asks.value(n);
        if (!ask || ask->sent)
            continue;
        if (ask->message.isEmpty()) {   // (only the connection was asked for; a server without a model says so to a question)
            m_asks.remove(n);
            ask->finish(QBAI_OK, {}, QString());
            continue;
        }
        ask->sent = true;
        if (!m_link || !m_link->sendJson(ask->message)) {
            m_asks.remove(n);
            ask->finish(QBAI_ERROR, {}, sentence(m_link ? fail::tooLong() : QStringLiteral("LOST"), info().name));
        }
    }
    settle();
}

// The connection ended. A question that was out is asked once more on a new one (the same question has the same answer, and nothing at
// the server depends on it); the second time it comes back.
void ServerLink::onLost(const QString &code)
{
    m_link = nullptr;
    m_greeted = false;
    m_quickTimer.stop();
    m_pingTimer.stop();
    m_idleTimer.stop();
    const QList<quint64> all = m_asks.keys();
    for (const quint64 n : all) {
        const std::shared_ptr<Ask> ask = m_asks.value(n);
        if (!ask)
            continue;
        ask->sent = false;
        if (++ask->lost < 2 && !m_closed)
            continue;
        m_asks.remove(n);
        ask->finish(QBAI_ERROR, {}, sentence(code == QLatin1String("REMOVED") ? QStringLiteral("NOT_PAIRED") : QStringLiteral("LOST"), info().name));
    }
    emit connectedChanged();
    if (!m_asks.isEmpty())
        connectNow();
}

void ServerLink::giveUp(const QString &code)
{
    const auto waiting = std::exchange(m_asks, {});
    const QString why = sentence(code, info().name);
    for (const auto &a : waiting)
        a->finish(QBAI_ERROR, {}, why);
    settle();
}

void ServerLink::settle()
{
    if (!m_link) {
        m_pingTimer.stop();
        m_idleTimer.stop();
    } else if (m_asks.isEmpty()) {
        m_pingTimer.stop();
        m_idleTimer.start();
    } else {
        m_idleTimer.stop();
        if (!m_pingTimer.isActive()) {
            // The first question after a pause: the device may have changed into another network meanwhile (a tablet that was taken
            // along), and nothing tells that the old connection is dead. So the server is asked for a sign of life at once.
            if (m_greeted && nowMs() - m_lastHeard > m_cfg.pauseMs && m_link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_PING")}}))
                m_quickTimer.start();
            m_lastHeard = nowMs();
            m_pingTimer.start();
        }
    }
}

void ServerLink::submit(const std::shared_ptr<Ask> &ask)
{
    if (m_closed)
        return ask->finish(QBAI_CANCELLED, {}, QString());
    m_asks.insert(ask->n, ask);
    if (m_link)
        flush();
    else
        connectNow();
}

void ServerLink::drop(quint64 n)
{
    const std::shared_ptr<Ask> ask = m_asks.take(n);
    if (ask && ask->sent && m_link)
        m_link->sendJson({{QStringLiteral("t"), QStringLiteral("TS_STOP")}, {QStringLiteral("n"), qint64(n)}});
    settle();
}

void ServerLink::check()
{
    auto ask = std::make_shared<Ask>();
    ask->n = m_next++;
    ask->then = [this, a = std::weak_ptr<Ask>(ask)] {
        const auto done = a.lock();
        const Info i = info();
        if (done && done->status == QBAI_OK && (m_state == state::noModel() || m_state == state::problem()))
            return emit checked(false, sentence(m_state == state::noModel() ? fail::noModel() : fail::engine(), i.name));
        emit checked(done && done->status == QBAI_OK,
                     done && done->status != QBAI_OK
                         ? done->error
                         : i.model.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::translation", "The connection to %1 works.")).arg(i.name)
                                             : say(QT_TRANSLATE_NOOP("qb::translation", "The connection to %1 works. It translates with %2.")).arg(i.name, i.model));
    };
    submit(ask);
}

void ServerLink::closeForExit()
{
    m_closed = true;
    const auto waiting = std::exchange(m_asks, {});
    for (const auto &a : waiting)
        a->finish(QBAI_CANCELLED, {}, QString());
}

// ---------------------------------------------------------------- pairing

void ServerLink::pair(const QString &host, quint16 port)
{
    if (m_pairLink)
        return;
    QString why;
    if (!ensureIdentity(&why)) {
        emit pairingFinished(false, why);
        return;
    }
    m_pairHost = host;
    m_pairPort = port;
    if (record().pin.isEmpty())
        return askToPair();
    // the paired server at another address? Then its key says so, and nobody has to be asked
    TlsLink *link = TlsLink::connectTo(host, port, m_id, ofTranslation(TrustPolicy::pinned(record().pin, m_peers.get())), this);
    m_pairLink = link;
    QTimer::singleShot(m_cfg.dialMs, link, [this, link] {
        if (link == m_pairLink)
            link->close(QStringLiteral("TIMEOUT"));
    });
    connect(link, &Link::stateChanged, this, [this, link](Link::State st) {
        if (st != Link::State::Ready || link != m_pairLink)
            return;
        m_pairLink = nullptr;
        Info i = info();
        const QString last = place(i.host, i.port), at = place(m_pairHost, m_pairPort);
        if (!i.host.isEmpty() && last != at)
            i.others.prepend(last);
        i.others.removeAll(at);
        i.others = i.others.mid(0, kMaxOthers);
        i.host = m_pairHost;
        i.port = m_pairPort;
        setInfo(i);
        link->close();
        if (m_link)
            m_link->close();   // (the next connection takes the new address)
        emit pairingFinished(true, QString());
        QTimer::singleShot(0, this, &ServerLink::check);
    });
    connect(link, &Link::closed, this, [this, link] {
        QTimer::singleShot(0, link, [link] { link->deleteWhenDone(); });
        if (link != m_pairLink)
            return;
        m_pairLink = nullptr;
        askToPair();
    });
}

void ServerLink::askToPair()
{
    if (m_pairing)
        m_pairing->disconnect(this);   // (one that has ended goes with its connection, a moment later)
    m_pairing = nullptr;
    TlsLink *link = TlsLink::connectTo(m_pairHost, m_pairPort, m_id, ofTranslation(TrustPolicy::pairing()), this);
    m_pairLink = link;
    connect(link, &Link::stateChanged, this, [this, link](Link::State st) {
        if (st != Link::State::Ready || link != m_pairLink || m_pairing)
            return;
        m_pairing = new PairingSession(PairingSession::Role::Guest, link, m_id, m_peers.get(), nullptr, link, m_cfg.deviceName);
        // (the writer pressed "Connect": that is this side's yes; the other one is given at the server)
        connect(m_pairing.data(), &PairingSession::codeReady, this, [this] {
            if (!m_pairing)
                return;
            emit pairingWaits(m_pairing->peerName());
            m_pairing->confirm(true);
        });
        connect(m_pairing.data(), &PairingSession::finished, this, [this, link](bool ok, const QString &reason) {
            if (link != m_pairLink)
                return;   // (told already: the link closed first)
            if (ok) {
                // one server at a time: the new one takes the place of the one before
                const QByteArray pin = link->peer().pin;
                for (const PeerRecord &r : m_peers->peers())
                    if (r.pin != pin)
                        m_peers->remove(r.pin);
                if (m_link)
                    m_link->close();
                Info i;
                i.name = m_pairing ? m_pairing->peerName() : QString();
                i.host = m_pairHost;
                i.port = m_pairPort;
                setInfo(i);
            }
            m_pairLink = nullptr;   // (the link closes itself when the last words are sent)
            emit pairingFinished(ok, reason);
            if (ok)   // the server tells its model, which the Translation Helper has to know, and gets it ready
                QTimer::singleShot(300, this, [this] {
                    if (info().isSet())
                        check();
                });
        });
    });
    connect(link, &Link::closed, this, [this, link](const QString &code) {
        const bool open = link == m_pairLink;
        if (open)
            m_pairLink = nullptr;
        QTimer::singleShot(0, link, [link] { link->deleteWhenDone(); });
        if (open)
            emit pairingFinished(false, code == QLatin1String("PROTOCOL_VERSION") || code == QLatin1String("NOT_PAIRED") ? code : QStringLiteral("LINK"));
    });
}

void ServerLink::cancelPairing()
{
    const QPointer<TlsLink> link = m_pairLink;
    m_pairLink = nullptr;
    if (link) {
        if (m_pairing)
            m_pairing->disconnect(this);
        link->close();
    }
}

bool ServerLink::forget(QString *error)
{
    for (const PeerRecord &r : m_peers->peers())
        if (!m_peers->remove(r.pin, error))
            return false;
    QFile::remove(dir() + QStringLiteral("/server.json"));
    if (m_link)
        m_link->close();
    setInfo(Info());
    return true;
}

// ---------------------------------------------------------------- the writer's sentences

QString ServerLink::sentence(const QString &code, const QString &name)
{
    if (code == QLatin1String("NONE"))
        return say(QT_TRANSLATE_NOOP("qb::translation", "This device is not connected with a translation server: File > Options > Translation Helper."));
    if (code == QLatin1String("UNREACHABLE"))
        return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 cannot be reached. Is that computer on, in the same network, and its server switched on?")).arg(name);
    if (code == QLatin1String("LOST"))
        return say(QT_TRANSLATE_NOOP("qb::translation", "The connection to the translation server %1 was lost.")).arg(name);
    if (code == QLatin1String("NOT_PAIRED"))
        return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 does not know this device any more. Connect with it again: File > Options > Translation Helper.")).arg(name);
    if (code == QLatin1String("PROTOCOL_VERSION"))
        return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 is of another version. Update the server and Quillbinder.")).arg(name);
    if (code == fail::noModel())
        return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 has no model yet: download one in its window.")).arg(name);
    if (code == fail::tooLong())
        return say(QT_TRANSLATE_NOOP("qb::translation", "The text is too long for the translation server."));
    if (code == fail::busy())
        return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 has too much to do. Try again in a while.")).arg(name);
    return say(QT_TRANSLATE_NOOP("qb::translation", "The translation server %1 could not translate this. Its window says why.")).arg(name);
}

} // namespace translation
} // namespace qb
