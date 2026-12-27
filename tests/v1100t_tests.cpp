// The writer's own translation server (0.110.0): the program "Quillbinder Translation Server" and Quillbinder's side of it, over the
// loopback interface with a stand-in for the model (xvfb-run -a ./qb_v1100t_tests /tmp/shots; exit code = number of failed checks):
//   - a new device: the server shows its name and asks; only a yes lets it in, and from then on it is known by its key
//   - nothing is said to a device that is not paired, nor over a connection that is not encrypted, nor to an address of the internet
//   - a question comes back with its answers; several devices take turns; Stop ends a question at the server too
//   - a server that goes away or comes back, a device that is removed, a server without a model: a sentence that says so, no waiting
//   - Quillbinder's own window for it (File > Options > Translation Helper > Set Up) and tool interface 1.7, which the helper uses
//   - the server's window: the three steps, the symbol for off, on, working and a problem; the firewall's question and its command
// With QB_TS_ENGINE=<libqbai.so.1> and QB_TS_MODEL=<a .gguf file> the real engine translates a sentence too (skipped without).
#include "AllowDialog.h"
#include "Autostart.h"
#include "EngineWorker.h"
#include "Firewall.h"
#include "ModelStore.h"
#include "ServerCore.h"
#include "ServerKeys.h"
#include "ServerWindow.h"

#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Discovery.h"
#include "core/collab/net/PeerStore.h"
#include "core/translation/NamedKeyStore.h"
#include "core/translation/ServerLink.h"
#include "core/translation/Wire.h"
#include "ui/ToolHost.h"
#include "ui/TranslationServerDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkProxy>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <thread>

using namespace qb;
using qb::translation::ServerLink;
using namespace qbts;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static bool waitFor(const std::function<bool()> &cond, int ms = 8000)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QEventLoop loop;
        QTimer::singleShot(5, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return cond();
}
static void settle(int ms) { waitFor([] { return false; }, ms); }

// ---------------------------------------------------------------- the stand-ins

class MemoryKeys : public crypto::KeyStore
{
public:
    explicit MemoryKeys(bool there = true) : m_there(there) {}
    QString name() const override { return QStringLiteral("memory"); }
    Status write(const QString &entry, const QByteArray &secret, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        kept[entry] = secret;
        return Status::Ok;
    }
    Status read(const QString &entry, QByteArray *secret, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        if (!kept.contains(entry))
            return Status::NotFound;
        *secret = kept.value(entry);
        return Status::Ok;
    }
    Status remove(const QString &entry, QString *) override
    {
        if (!m_there || fails)
            return fails ? Status::Failed : Status::NoBackend;
        return kept.remove(entry) ? Status::Ok : Status::NotFound;
    }
    bool fails = false;   // (a keyring that was never set up, or one that does not answer)
    QHash<QString, QByteArray> kept;

private:
    bool m_there;
};

// answers "<TEXT IN CAPITALS>" when the test lets it (or at once)
class FakeWorker : public Worker
{
public:
    State state() const override { return m_state; }
    QString modelTitle() const override { return QStringLiteral("Hy-MT3 7B (Tencent)"); }
    QString modelPrompt() const override { return QStringLiteral("hy-mt"); }
    void wake() override { ++wakes; }
    void rest() override { ++rests; }
    void ask(const Question &q) override
    {
        asked << q;
        if (atOnce)
            answerNow();
    }
    void answerNow()
    {
        const Question q = asked.last();
        QMetaObject::invokeMethod(
            this,
            [this, q] {
                if (q.stop->load())
                    return emit answered(q.key, {}, QStringLiteral("STOPPED"));
                QStringList l;
                for (int i = 0; i < qMax(1, q.choices); ++i)
                    l << QString::fromUtf8(q.text).toUpper() + (i ? QString::number(i) : QString());
                emit answered(q.key, l, QString());
            },
            Qt::QueuedConnection);
    }
    void setState(State s)
    {
        m_state = s;
        emit stateChanged();
    }
    QList<Question> asked;
    bool atOnce = true;
    int wakes = 0, rests = 0;

private:
    State m_state = State::Ready;
};

static quint16 udpPort() { return quint16(46100 + (QCoreApplication::applicationPid() % 500)); }
static collab::mdns::UdpOptions loopback()
{
    collab::mdns::UdpOptions o;
    o.port = udpPort();
    o.onlyLoopback = o.includeLoopback = true;
    return o;
}

struct Server {
    QTemporaryDir dir;
    MemoryKeys keys;
    FakeWorker worker;
    std::unique_ptr<ServerCore> core;
    QString device, from, reason;   // the device that asks, and from where; why the last question ended
    int asked = 0, finished = 0, paired = 0;
    QStringList told;               // the addresses that it tells the devices
    explicit Server(const QString &name = QStringLiteral("Tower"), bool discovery = false)
    {
        ServerCore::Config c;
        c.dir = dir.path();
        c.keys = &keys;
        c.name = name;
        c.discovery = discovery;
        c.udp = loopback();
        c.addresses = [this] { return told; };
        core = std::make_unique<ServerCore>(c, &worker);
        QObject::connect(core.get(), &ServerCore::deviceAsks, [this](const QString &d, const QString &a) { ++asked, device = d, from = a; });
        QObject::connect(core.get(), &ServerCore::deviceAnswered, [this](bool ok, const QString &r) { ++finished, paired += ok, reason = r; });
    }
};
struct Device {
    QTemporaryDir dir;
    MemoryKeys keys;
    std::unique_ptr<ServerLink> link;
    QString server, reason;         // whose answer it waits for; why the last attempt ended
    int waits = 0, finished = 0, paired = 0, dialMs = 1500, silentMs = 1500;
    explicit Device(const QString &name = QStringLiteral("Tablet"), bool discovery = false) : m_name(name), m_discovery(discovery) { open(); }
    void open()
    {
        ServerLink::Config c;
        c.dir = dir.path();
        c.keys = &keys;
        c.deviceName = m_name;
        c.discovery = m_discovery;
        c.udp = loopback();
        c.dialMs = dialMs;
        c.searchMs = 2500;
        c.pingMs = 300;
        c.silentMs = silentMs;
        c.pauseMs = 300;
        c.quickMs = 1500;
        link = std::make_unique<ServerLink>(c);
        QObject::connect(link.get(), &ServerLink::pairingWaits, [this](const QString &s) { ++waits, server = s; });
        QObject::connect(link.get(), &ServerLink::pairingFinished, [this](bool ok, const QString &r) { ++finished, paired += ok, reason = r; });
    }

    // started again, with another port (and address) of the server from the last time
    void startAgainWith(quint16 port, const QString &host = QString())
    {
        link.reset();
        QFile f(dir.path() + QStringLiteral("/server.json"));
        f.open(QIODevice::ReadWrite);
        QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        o.insert(QStringLiteral("port"), port);
        if (!host.isEmpty())
            o.insert(QStringLiteral("host"), host);
        f.resize(0);
        f.seek(0);
        f.write(QJsonDocument(o).toJson());
        f.close();
        open();
    }

private:
    QString m_name;
    bool m_discovery;
};

static bool pairUp(Server &s, Device &d)
{
    if (!s.core->isOn())
        s.core->turnOn();
    const int before = d.paired, asked = s.asked, listed = s.paired;
    d.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
    if (!waitFor([&] { return s.asked > asked || d.paired > before; }))
        return false;
    s.core->answerDevice(true);
    // (the device hears of it a moment before the server has it in its list, which the checks remove it from or switch off)
    return waitFor([&] { return d.paired > before && (s.asked == asked || s.paired > listed); });
}

// one question from a thread of its own, as the Translation Helper asks
struct Ask {
    std::atomic_bool done{false}, cancel{false};
    int status = -99;
    QStringList answers;
    QString error;
    std::thread thread;
    Ask(ServerLink *link, const QString &text, int choices = 0, bool loadOnly = false)
    {
        const qbai_api *api = link->table();
        thread = std::thread([this, api, text, choices, loadOnly] {
            qbai_load_params lp{};
            lp.size = int(sizeof lp);
            qbai_model *m = api->load(&lp);
            if (!m) {
                error = QString::fromUtf8(api->last_error());
                status = QBAI_ERROR;
                done = true;
                return;
            }
            if (loadOnly) {
                status = QBAI_OK;
            } else {
                const QByteArray t = text.toUtf8();
                qbai_answer_params p{};
                p.size = int(sizeof p);
                p.text = t.constData();
                p.choices = choices;
                p.user = this;
                p.cancel = [](void *u) { return static_cast<Ask *>(u)->cancel ? 1 : 0; };
                p.answer = [](int, const char *a, void *u) { static_cast<Ask *>(u)->answers << QString::fromUtf8(a); };
                status = api->answer(m, &p);
                if (status != QBAI_OK)
                    error = QString::fromUtf8(api->last_error());
            }
            api->unload(m);
            done = true;
        });
    }
    bool wait(int ms = 8000)
    {
        return waitFor([this] { return done.load(); }, ms);
    }
    ~Ask()
    {
        cancel = true;
        waitFor([this] { return done.load(); }, 10000);
        thread.join();
    }
};

static void shot(QWidget *w, const QString &name)
{
    settle(120);
    QStringList cut;
    for (const QLabel *l : w->findChildren<QLabel *>())
        if (l->isVisible() && l->wordWrap() && l->height() < l->heightForWidth(l->width()))
            cut << l->text();
    check(cut.isEmpty(), name + QStringLiteral(": every text is whole"), cut.join(QLatin1Char('\n')));
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}

// ---------------------------------------------------------------- the connection

static void testPairing()
{
    std::printf("\n-- pairing\n");
    Server s;
    Device d;
    QString why;
    check(s.core->turnOn(&why) && s.core->port() != 0, QStringLiteral("the server listens"), why);
    check(!d.link->info().isSet(), QStringLiteral("a new device has no server"));
    {
        Ask a(d.link.get(), QStringLiteral("hello"));
        check(a.wait(2000) && a.status != QBAI_OK && a.error.contains(QLatin1String("not connected with a translation server")),
              QStringLiteral("asking without a server says so at once"), a.error);
    }
    d.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
    check(waitFor([&] { return s.asked == 1 && d.waits == 1; }) && s.device == QLatin1String("Tablet") && s.from == QLatin1String("127.0.0.1") && d.server == QLatin1String("Tower"),
          QStringLiteral("the server asks about the device, by its name and address; the device knows whose answer it waits for"), s.device + s.from + d.server);
    settle(300);
    check(s.core->devices().isEmpty() && !d.link->info().isSet() && !d.finished && s.core->askingDevice() == QLatin1String("Tablet"), QStringLiteral("nobody is let in before the answer"));
    {
        Device e(QStringLiteral("Phone"));
        e.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
        check(waitFor([&] { return e.finished == 1; }) && e.reason == QLatin1String("PAIRING_BUSY") && s.asked == 1, QStringLiteral("one question at a time: another device is told so"), e.reason);
    }
    s.core->answerDevice(false);
    check(waitFor([&] { return s.finished == 1 && d.finished == 1; }) && !s.paired && !d.paired && s.core->devices().isEmpty() && !d.link->info().isSet()
              && d.reason == QLatin1String("MISMATCH") && s.core->askingDevice().isEmpty(),
          QStringLiteral("a no: not paired on either side"), d.reason);
    d.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
    waitFor([&] { return s.asked == 2; });
    d.link->cancelPairing();
    check(waitFor([&] { return s.finished == 2; }) && s.core->askingDevice().isEmpty(), QStringLiteral("the device takes its question back: the server asks no longer"));
    s.core->answerDevice(true);
    settle(200);
    check(s.core->devices().isEmpty() && !d.paired, QStringLiteral("a yes that comes too late lets nobody in"));

    check(pairUp(s, d), QStringLiteral("a yes: paired"), d.reason + s.reason);
    check(s.core->devices().size() == 1 && s.core->devices().first().name == QLatin1String("Tablet"), QStringLiteral("the server lists the device"));
    check(waitFor([&] { return d.link->info().model == QLatin1String("Hy-MT3 7B (Tencent)"); }) && d.link->info().prompt == QLatin1String("hy-mt")
              && d.link->info().name == QLatin1String("Tower"),
          QStringLiteral("the device knows the server's name and model"), d.link->info().model);
    // a second start of both
    const quint16 port = s.core->port();
    d.link.reset();
    d.open();
    check(d.link->info().isSet() && d.link->info().port == port && d.link->info().name == QLatin1String("Tower"),
          QStringLiteral("after a new start the device still has its server"));
    Ask a(d.link.get(), QStringLiteral("after the start"));
    check(a.wait() && a.answers == QStringList{QStringLiteral("AFTER THE START")}, QStringLiteral("and is answered"), a.error);
    check(d.link->forget() && !d.link->info().isSet(), QStringLiteral("the device can forget its server"));
}

static void testStrangers()
{
    std::printf("\n-- who is not let in\n");
    Server s;
    Device d, other(QStringLiteral("Stranger"));
    check(pairUp(s, d), QStringLiteral("(one device is paired)"));
    const quint16 port = s.core->port();
    // no encryption: plain text and plain HTTP
    for (const QByteArray &words : {QByteArray("{\"t\":\"TS_HELLO\",\"v\":1}\n"), QByteArray("GET / HTTP/1.1\r\nHost: x\r\n\r\n")}) {
        QTcpSocket t;
        QByteArray got;
        t.connectToHost(QHostAddress::LocalHost, port);
        waitFor([&] { return t.state() == QAbstractSocket::ConnectedState; });
        t.write(words);
        const bool ended = waitFor([&] {
            got += t.readAll();
            return t.state() == QAbstractSocket::UnconnectedState;
        }, 15000);
        check(ended && !got.contains("TS_") && !got.contains("Tower") && !got.contains("Hy-MT3"),
              QStringLiteral("a connection without encryption ends without an answer (%1)").arg(QString::fromLatin1(words.left(8))), QString::fromLatin1(got.toHex()));
    }
    // encrypted, but not paired
    {
        Device spy(QStringLiteral("Spy"));
        spy.link->pair(QStringLiteral("127.0.0.1"), port);
        waitFor([&] { return s.device == QLatin1String("Spy"); });
        s.core->answerDevice(false);
        check(waitFor([&] { return spy.finished == 1; }) && !spy.paired, QStringLiteral("a device that is not allowed is not paired"));
        // it claims to be paired: the file of a paired device, with another key
        QFile::remove(spy.dir.path() + QStringLiteral("/peers.json"));
        for (const char *f : {"peers.json", "server.json"})
            QFile::copy(d.dir.path() + QLatin1Char('/') + QLatin1String(f), spy.dir.path() + QLatin1Char('/') + QLatin1String(f));
        spy.link.reset();
        spy.open();
        check(spy.link->info().isSet(), QStringLiteral("(a device that pretends to be paired)"));
        const int before = s.worker.asked.size();
        Ask a(spy.link.get(), QStringLiteral("let me in"));
        check(a.wait(12000) && a.status != QBAI_OK && s.worker.asked.size() == before, QStringLiteral("is refused, and its text reaches no model"), a.error);
        check(!a.error.isEmpty() && a.error.contains(QLatin1String("Tower")), QStringLiteral("and is told why"), a.error);
    }
    check(s.core->devices().size() == 1, QStringLiteral("the list of devices is as before"));
    // what is not in the local network
    using translation::isLocalAddress;
    bool ok = true;
    for (const char *a : {"127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.178.20", "169.254.3.4", "100.64.0.1", "100.127.1.1", "fe80::1", "fd12::1", "::1", "::ffff:192.168.1.2"})
        ok = ok && isLocalAddress(QHostAddress(QString::fromLatin1(a)));
    check(ok, QStringLiteral("addresses of a home network are taken"));
    ok = true;
    for (const char *a : {"8.8.8.8", "172.32.0.1", "172.15.0.1", "192.169.0.1", "100.63.0.1", "100.128.0.1", "2001:db8::1", "::ffff:8.8.8.8", "11.0.0.1"})
        ok = ok && !isLocalAddress(QHostAddress(QString::fromLatin1(a)));
    check(ok, QStringLiteral("addresses of the internet are not"));
}

static void testAsking()
{
    std::printf("\n-- asking\n");
    Server s;
    Device d, e(QStringLiteral("Laptop"));
    check(pairUp(s, d) && pairUp(s, e), QStringLiteral("(two devices are paired)"));
    {
        Ask a(d.link.get(), QStringLiteral("gr\u00fc\u00df dich, \u201eWelt\u201c"));
        check(a.wait() && a.status == QBAI_OK && a.answers == QStringList{QStringLiteral("GR\u00dcSS DICH, \u201eWELT\u201c")}, QStringLiteral("a question is answered, every letter right"),
              a.answers.join(QLatin1Char('|')) + a.error);
        check(s.worker.wakes > 0, QStringLiteral("the model was woken when the device connected"));
        Ask b(d.link.get(), QStringLiteral("word"), 4);
        check(b.wait() && b.answers == QStringList({QStringLiteral("WORD"), QStringLiteral("WORD1"), QStringLiteral("WORD2"), QStringLiteral("WORD3")}),
              QStringLiteral("other choices come in their order"), b.answers.join(QLatin1Char('|')));
    }
    // two devices ask at the same time: one after the other at the model, and they take turns
    s.worker.atOnce = false;
    s.worker.asked.clear();
    {
        Ask a1(d.link.get(), QStringLiteral("a1"));
        waitFor([&] { return s.worker.asked.size() == 1; });
        Ask a2(d.link.get(), QStringLiteral("a2"));
        Ask a3(d.link.get(), QStringLiteral("a3"));
        waitFor([&] { return s.core->waiting() == 2; });
        Ask b1(e.link.get(), QStringLiteral("b1"));
        check(waitFor([&] { return s.core->waiting() == 3; }) && s.worker.asked.size() == 1, QStringLiteral("one question at a time is with the model, three wait"));
        check(s.core->isWorking() && s.core->workingFor() == QLatin1String("Tablet"), QStringLiteral("the server knows for whom it works"), s.core->workingFor());
        for (int i = 1; i <= 4; ++i) {
            waitFor([&] { return s.worker.asked.size() == i; });
            s.worker.answerNow();
        }
        check(a1.wait() && a2.wait() && a3.wait() && b1.wait(), QStringLiteral("all four are answered"));
        QStringList order;
        for (const Question &q : s.worker.asked)
            order << QString::fromUtf8(q.text);
        check(order.size() == 4 && order.at(1) == QLatin1String("b1") && order.first() == QLatin1String("a1"), QStringLiteral("the second device did not wait for all of the first one's"), order.join(QLatin1Char(' ')));
        check(b1.answers == QStringList{QStringLiteral("B1")} && !(a2.answers == a3.answers), QStringLiteral("each has its own answer"));
        check(waitFor([&] { return !s.core->isWorking(); }) && s.core->workingFor().isEmpty(), QStringLiteral("afterwards the server is at rest"));
    }
    // Stop
    s.worker.asked.clear();
    {
        Ask a(d.link.get(), QStringLiteral("long text"));
        waitFor([&] { return s.worker.asked.size() == 1; });
        Ask w(d.link.get(), QStringLiteral("waits"));
        waitFor([&] { return s.core->waiting() == 1; });
        w.cancel = true;
        check(w.wait(1000) && w.status == QBAI_CANCELLED && waitFor([&] { return s.core->waiting() == 0; }), QStringLiteral("a stopped question that waits is taken out at the server"));
        a.cancel = true;
        check(a.wait(1000) && a.status == QBAI_CANCELLED, QStringLiteral("Stop lets the device go on at once"));
        check(waitFor([&] { return s.worker.asked.last().stop->load(); }), QStringLiteral("and the model is told to stop"));
        s.worker.answerNow();
        check(waitFor([&] { return !s.core->isWorking(); }), QStringLiteral("then the server is free again"));
    }
    s.worker.atOnce = true;
    // limits
    {
        Ask a(d.link.get(), QString(translation::kMaxTextBytes + 1, QLatin1Char('x')));
        check(a.wait() && a.status != QBAI_OK && a.error.contains(QLatin1String("too long")), QStringLiteral("a text that is too long is not sent"), a.error);
        Ask b(d.link.get(), QString(translation::kMaxTextBytes - 100, QLatin1Char('x')));
        check(b.wait() && b.status == QBAI_OK && b.answers.value(0).size() == translation::kMaxTextBytes - 100, QStringLiteral("the longest one is"), b.error);
    }
    // nothing of the texts is kept
    bool kept = false;
    for (const QString &dir : {s.dir.path(), d.dir.path()})
        for (const QFileInfo &f : QDir(dir).entryInfoList(QDir::Files)) {
            QFile file(f.filePath());
            file.open(QIODevice::ReadOnly);
            const QByteArray all = file.readAll();
            kept = kept || all.contains("long text") || all.contains("LONG TEXT") || all.contains("grüß");
        }
    check(!kept, QStringLiteral("no text is in a file of the server or the device"));
}

static void testTrouble()
{
    std::printf("\n-- trouble\n");
    Server s;
    Device d;
    check(pairUp(s, d), QStringLiteral("(paired)"));
    const quint16 port = s.core->port();
    {
        Ask a(d.link.get(), QStringLiteral("one"));
        check(a.wait() && a.status == QBAI_OK, QStringLiteral("(it works)"), a.error);
    }
    // off in the middle of a question
    s.worker.atOnce = false;
    {
        Ask a(d.link.get(), QStringLiteral("two"));
        waitFor([&] { return s.core->isWorking(); });
        QElapsedTimer t;
        t.start();
        s.core->turnOff();
        check(a.wait(12000) && a.status != QBAI_OK && a.error.contains(QLatin1String("Tower")), QStringLiteral("switched off in the middle: the device is told, in %1 ms").arg(t.elapsed()), a.error);
        check(!s.core->isOn() && s.worker.asked.last().stop->load(), QStringLiteral("the server is off, and its model is told to stop"));
        s.worker.answerNow();
    }
    {
        QTcpSocket p;
        p.connectToHost(QHostAddress::LocalHost, port);
        check(!waitFor([&] { return p.state() == QAbstractSocket::ConnectedState; }, 700), QStringLiteral("off: nobody can connect"));
    }
    // it comes back at the same address
    s.worker.atOnce = true;
    s.core->setPort(port);
    QString why;
    check(s.core->turnOn(&why) && s.core->port() == port, QStringLiteral("switched on again at the same port"), why);
    {
        Ask a(d.link.get(), QStringLiteral("three"));
        check(a.wait() && a.answers == QStringList{QStringLiteral("THREE")}, QStringLiteral("the device finds it again by itself"), a.error);
    }
    // a short break while a question is out: asked again without a word
    s.worker.atOnce = false;
    s.worker.asked.clear();
    {
        Ask a(d.link.get(), QStringLiteral("four"));
        waitFor([&] { return s.core->isWorking(); });
        s.core->turnOff();
        s.worker.answerNow();
        s.worker.atOnce = true;
        s.core->turnOn();
        check(a.wait(10000) && a.answers == QStringList{QStringLiteral("FOUR")}, QStringLiteral("a short break in the middle: the question is asked again and answered"), a.error);
    }
    // another program has the port
    {
        Server t(QStringLiteral("Second"));
        t.core->setPort(port);
        check(!t.core->turnOn(&why) && !why.isEmpty() && !t.core->isOn(), QStringLiteral("a port that is taken: the server says why it is not on"), why);
    }
    // no model
    s.worker.setState(Worker::State::NoModel);
    {
        Ask a(d.link.get(), QStringLiteral("five"));
        check(a.wait() && a.status != QBAI_OK && a.error.contains(QLatin1String("has no model yet")), QStringLiteral("a server without a model: the device is told so"), a.error);
    }
    s.worker.setState(Worker::State::Ready);
    // removed at the server
    const QByteArray pin = s.core->devices().first().pin;
    check(s.core->removeDevice(pin, &why) && s.core->devices().isEmpty(), QStringLiteral("a device is removed at the server"), why);
    const int before = s.worker.asked.size();
    {
        Ask a(d.link.get(), QStringLiteral("six"));
        check(a.wait(12000) && a.status != QBAI_OK && s.worker.asked.size() == before, QStringLiteral("it can ask nothing any more"));
        check(a.error.contains(QLatin1String("does not know this device any more")), QStringLiteral("and is told to connect again"), a.error);
    }
    check(pairUp(s, d) && s.core->devices().size() == 1, QStringLiteral("and can be paired again"));
    // the program ends while a question is out
    s.worker.atOnce = false;
    {
        Ask a(d.link.get(), QStringLiteral("seven"));
        waitFor([&] { return s.core->isWorking(); });
        d.link->closeForExit();
        check(a.wait(1000) && a.status != QBAI_OK, QStringLiteral("the program's end does not wait for an answer"));
    }
}

static void testFinding()
{
    std::printf("\n-- finding it in the network\n");
    Server s(QStringLiteral("Tower"), true);
    Device d(QStringLiteral("Tablet"), true);
    QString why;
    d.link->startSearch();
    check(!waitFor([&] { return !d.link->found().isEmpty(); }, 1500), QStringLiteral("a server that is off is not in the list"));
    s.core->turnOn(&why);
    if (!waitFor([&] { return !d.link->found().isEmpty(); }, 9000)) {
        std::printf("SKIP  finding over multicast on the loopback interface (not possible here)\n");
        return;
    }
    check(d.link->found().size() == 1 && d.link->found().first().port == s.core->port(), QStringLiteral("the server appears when it is on"));
    d.link->pair(d.link->found().first().host, d.link->found().first().port);
    waitFor([&] { return s.asked == 1; });
    s.core->answerDevice(true);
    check(waitFor([&] { return d.paired && s.paired; }), QStringLiteral("and can be connected with from the list"));
    d.link->stopSearch();
    check(waitFor([&] { return d.link->info().isSet(); }), QStringLiteral("(it is the device's server now)"));
    // another port: the device looks for it and finds it
    s.core->turnOff();
    waitFor([&] { return !d.link->isConnected(); });
    s.core->setPort(0);
    s.core->turnOn();
    Ask a(d.link.get(), QStringLiteral("where are you"));
    check(a.wait(12000) && a.status == QBAI_OK, QStringLiteral("a server with a new address is found by itself"), a.error);
    check(d.link->info().port == s.core->port(), QStringLiteral("and the new address is kept"));
}

// A computer in between that hands on every byte a moment later: a slow way to a server.
class SlowWay : public QTcpServer
{
public:
    SlowWay(quint16 to, int ms) : m_to(to), m_ms(ms) { listen(QHostAddress::LocalHost); }

protected:
    void incomingConnection(qintptr handle) override
    {
        auto *in = new QTcpSocket(this), *out = new QTcpSocket(this);
        in->setSocketDescriptor(handle);
        out->setProxy(QNetworkProxy::NoProxy);
        for (auto [from, to] : {std::pair{in, out}, {out, in}}) {
            connect(from, &QTcpSocket::readyRead, this, [this, from, to] {
                const QByteArray data = from->readAll();
                QTimer::singleShot(m_ms, to, [to, data] { to->write(data); });
            });
            connect(from, &QTcpSocket::disconnected, to, &QTcpSocket::disconnectFromHost);
        }
        out->connectToHost(QHostAddress::LocalHost, m_to);
    }

private:
    quint16 m_to;
    int m_ms;
};

// 0.110.0, found when a device changed its network: with no way to the server's address (here one that no system connects to) the
// attempt failed before anybody listened, the question never ended, and none after it did either
static void testNoWay()
{
    std::printf("\n-- a device that has no way to the server\n");
    const QString nowhere = QStringLiteral("255.255.255.255");
    Server s(QStringLiteral("Tower"), true);
    Device d(QStringLiteral("Tablet"), true);
    check(pairUp(s, d), QStringLiteral("(paired)"));
    d.dialMs = 1000;
    d.startAgainWith(s.core->port(), nowhere);
    s.core->turnOff();
    {
        Ask a(d.link.get(), QStringLiteral("one"));
        check(a.wait(6000) && a.status == QBAI_ERROR && a.error.contains(QLatin1String("cannot be reached")), QStringLiteral("the question ends and says why"), a.error);
    }
    {
        Ask a(d.link.get(), QStringLiteral("two"));
        check(a.wait(6000) && a.status == QBAI_ERROR, QStringLiteral("the next one too"), a.error);
    }
    s.core->turnOn();
    {
        Ask a(d.link.get(), QStringLiteral("three"));
        check(a.wait(8000) && a.answers == QStringList{QStringLiteral("THREE")}, QStringLiteral("and when the server can be reached again, the same program gets its answer"), a.error);
    }
    const int before = d.finished;
    d.link->pair(nowhere, 50574);
    check(waitFor([&] { return d.finished > before; }, 6000) && !d.link->isPairing(), QStringLiteral("a pairing with such an address ends too"), d.reason);
    settle(300);
    check(d.finished == before + 1, QStringLiteral("... and is told once"), QString::number(d.finished - before));
}

// 0.110.0: a device that was allowed once is known by its key: nobody is asked about it again, whatever became of it or of the address
static void testKnownAgain()
{
    std::printf("\n-- a device that is known\n");
    {
        Server s;
        Device d;
        check(pairUp(s, d) && s.asked == 1, QStringLiteral("(allowed)"));
        waitFor([&] { return d.link->isConnected(); });
        check(d.link->forget() && s.core->devices().size() == 1, QStringLiteral("(the device forgets the server, which still lists it)"));
        d.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
        check(waitFor([&] { return d.paired == 2; }) && s.asked == 1 && s.core->devices().size() == 1, QStringLiteral("it connects again without a question, and is listed once"),
              d.reason + QLatin1Char('/') + s.reason);
        Ask a(d.link.get(), QStringLiteral("one"));
        check(a.wait() && a.answers == QStringList{QStringLiteral("ONE")}, QStringLiteral("and is answered"), a.error);
        // typed in: another address of the same server (as in a VPN)
        d.link->pair(QStringLiteral("127.0.0.2"), s.core->port());
        check(waitFor([&] { return d.paired == 3; }) && s.asked == 1 && d.link->info().host == QLatin1String("127.0.0.2")
                  && d.link->info().others.contains(QStringLiteral("127.0.0.1:%1").arg(s.core->port())),
              QStringLiteral("another address of its server is taken without a question, and the one before is kept"), d.link->info().host + QLatin1Char(' ') + d.link->info().others.join(QLatin1Char(' ')));
        Ask b(d.link.get(), QStringLiteral("two"));
        check(b.wait() && b.answers == QStringList{QStringLiteral("TWO")} && d.link->info().host == QLatin1String("127.0.0.2"), QStringLiteral("and is used"), b.error);
    }
    {
        Server s, t(QStringLiteral("Second"));
        Device d;
        check(pairUp(s, d) && s.core->removeDevice(s.core->devices().first().pin), QStringLiteral("(allowed, and removed at the server)"));
        d.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
        check(waitFor([&] { return s.asked == 2; }), QStringLiteral("a device that was removed is asked about again"));
        s.core->answerDevice(false);
        waitFor([&] { return !d.link->isPairing(); });
        check(pairUp(t, d) && t.asked == 1 && d.link->info().name == QLatin1String("Second") && d.link->info().others.isEmpty(),
              QStringLiteral("another server asks, takes the first one's place, and has none of its addresses"), d.link->info().others.join(QLatin1Char(' ')));
    }
    // a program that asks again and again
    {
        Server s;
        for (int i = 0; i < 5; ++i) {
            Device e(QStringLiteral("Phone"));
            e.link->pair(QStringLiteral("127.0.0.1"), (s.core->turnOn(), s.core->port()));
            waitFor([&] { return s.asked == i + 1; });
            s.core->answerDevice(false);
            waitFor([&] { return e.finished == 1; });
        }
        Device e(QStringLiteral("Phone"));
        e.link->pair(QStringLiteral("127.0.0.1"), s.core->port());
        check(waitFor([&] { return e.finished == 1; }) && s.asked == 5 && e.reason == QLatin1String("PAIRING_LIMIT"), QStringLiteral("after five questions in ten minutes nobody is asked any more"),
              QStringLiteral("%1 %2").arg(s.asked).arg(e.reason));
    }
}

// 0.110.0: the server tells its addresses, and the device tries them all: in a VPN the server has another one than at home
static void testAddresses()
{
    std::printf("\n-- a server with several addresses\n");
    Server s;
    Device d;
    s.told = {QStringLiteral("127.0.0.2"), QStringLiteral("127.0.0.3"), QStringLiteral("8.8.8.8"), QStringLiteral("tower"), QString()};
    check(pairUp(s, d), QStringLiteral("(allowed)"));
    const QString port = QLatin1Char(':') + QString::number(s.core->port());
    check(waitFor([&] { return d.link->info().others == QStringList{QLatin1String("127.0.0.2") + port, QLatin1String("127.0.0.3") + port}; }),
          QStringLiteral("the device keeps the server's other addresses, none of the internet and nothing that is no address"), d.link->info().others.join(QLatin1Char(' ')));
    // away: the address of the last time and another one take a connection and say nothing, as a foreign network's may
    QTcpServer dead, dead2;
    dead.listen(QHostAddress(QStringLiteral("127.0.0.4")));
    dead2.listen(QHostAddress(QStringLiteral("127.0.0.5")));
    d.link.reset();
    {
        QFile f(d.dir.path() + QStringLiteral("/server.json"));
        f.open(QIODevice::ReadWrite);
        QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        o.insert(QStringLiteral("host"), QStringLiteral("127.0.0.4"));
        o.insert(QStringLiteral("port"), dead.serverPort());
        o.insert(QStringLiteral("others"), QJsonArray{QStringLiteral("127.0.0.5:%1").arg(dead2.serverPort()), QStringLiteral("nonsense"), QStringLiteral("127.0.0.3") + port, QStringLiteral("127.0.0.2") + port});
        f.resize(0);
        f.seek(0);
        f.write(QJsonDocument(o).toJson());
    }
    d.dialMs = 8000;
    d.open();
    QElapsedTimer t;
    t.start();
    Ask a(d.link.get(), QStringLiteral("from far away"));
    check(a.wait(12000) && a.answers == QStringList{QStringLiteral("FROM FAR AWAY")} && t.elapsed() < 7000, QStringLiteral("it is found at another one, without waiting for the silent ones"),
          a.error + QStringLiteral(" %1 ms").arg(t.elapsed()));
    check(d.link->info().host == QLatin1String("127.0.0.3") && d.link->info().others.contains(QStringLiteral("127.0.0.4:%1").arg(dead.serverPort())),
          QStringLiteral("this one is tried first the next time, and the one before is kept"), d.link->info().host + QLatin1Char(' ') + d.link->info().others.join(QLatin1Char(' ')));
    settle(400);
    check(s.core->devices().size() == 1 && d.link->isConnected(), QStringLiteral("one connection stays"));
    d.link.reset();
    d.open();
    check(d.link->info().host == QLatin1String("127.0.0.3") && d.link->info().others.size() >= 2, QStringLiteral("all of it is there after a new start"), d.link->info().others.join(QLatin1Char(' ')));
}

// a way to the server that can go dead, as when a device leaves a network: nothing comes through any more, and nothing says so
struct Way : QTcpServer {
    QList<QPair<QTcpSocket *, QTcpSocket *>> pairs;
    QList<QTcpSocket *> dead;
    explicit Way(quint16 to)
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this, to] {
            while (QTcpSocket *a = nextPendingConnection()) {
                auto *b = new QTcpSocket(this);
                b->connectToHost(QHostAddress(QHostAddress::LocalHost), to);
                pairs << qMakePair(a, b);
                connect(a, &QTcpSocket::readyRead, this, [this, a, b] { pass(a, b); });
                connect(b, &QTcpSocket::readyRead, this, [this, a, b] { pass(b, a); });
                connect(b, &QTcpSocket::connected, this, [this, a, b] { pass(a, b); });
                connect(a, &QTcpSocket::disconnected, this, [this, a, b] { if (!dead.contains(a)) b->disconnectFromHost(); });
                connect(b, &QTcpSocket::disconnected, this, [this, a, b] { if (!dead.contains(a)) a->disconnectFromHost(); });
            }
        });
    }
    void pass(QTcpSocket *from, QTcpSocket *to)
    {
        if (!dead.contains(from) && !dead.contains(to) && to->state() == QAbstractSocket::ConnectedState)
            to->write(from->readAll());
    }
    void die()
    {
        for (const auto &p : std::as_const(pairs))
            dead << p.first << p.second;
    }
};

// 0.110.0 (tried with two networks): the program goes on running while the device is carried into another network
static void testCarriedAway()
{
    std::printf("\n-- the device changes its network while it is connected\n");
    Server s;
    s.core->turnOn();
    Way way(s.core->port());
    Device d;
    d.silentMs = 20000;
    d.link.reset();
    d.open();
    d.link->pair(QStringLiteral("127.0.0.1"), way.serverPort());
    waitFor([&] { return s.asked == 1; });
    s.core->answerDevice(true);
    check(waitFor([&] { return d.paired == 1 && d.link->isConnected(); }), QStringLiteral("(connected)"), d.reason + QLatin1Char('/') + s.reason + QStringLiteral("/%1/%2").arg(s.asked).arg(way.pairs.size()));
    Ask a(d.link.get(), QStringLiteral("one"));
    check(a.wait() && a.status == QBAI_OK, QStringLiteral("(answered)"), a.error);
    settle(600);
    way.die();
    QElapsedTimer t;
    t.start();
    Ask b(d.link.get(), QStringLiteral("two"));
    check(b.wait(6000) && b.answers == QStringList{QStringLiteral("TWO")}, QStringLiteral("the first question after a pause notices that the old connection is dead, and is answered on a new one"),
          b.error + QStringLiteral(" %1 ms").arg(t.elapsed()));
    settle(600);
    Ask c(d.link.get(), QStringLiteral("three"));
    check(c.wait() && c.answers == QStringList{QStringLiteral("THREE")} && way.pairs.size() == 3, QStringLiteral("a connection that lives is kept after a pause"), QString::number(way.pairs.size()));
}

// Found with the packed program (2026-12-24): the network named an address of the server that does not work, and the one that does was
// given up for it.
static void testTwoAddresses()
{
    std::printf("\n-- a server with an address that does not work\n");
    Server s;
    Device d(QStringLiteral("Tablet"), true);
    check(pairUp(s, d), QStringLiteral("(paired)"));
    waitFor([&] { return d.link->isConnected(); });
    s.core->turnOff();
    waitFor([&] { return !d.link->isConnected(); });
    s.core->setPort(0);
    s.core->turnOn();
    SlowWay slow(s.core->port(), 150), slower(s.core->port(), 450);
    // an address that takes the connection and says nothing, announced as the server's
    QTcpServer dead;
    dead.listen(QHostAddress::LocalHost);
    std::unique_ptr<qb::collab::Discovery> net(qb::collab::Discovery::createUdp(loopback()));
    net->setService(collab::mdns::translationServiceName());
    net->setAcceptLoopback(true);
    net->startAndKeep();
    const auto peers = qb::collab::net::PeerStore(s.dir.path()).peers();
    const QString id = peers.isEmpty() ? QString() : peers.first().announcedFor(QDateTime::currentMSecsSinceEpoch() / 3600000);
    if (!waitFor([&] { return net->running(); }, 3000) || id.isEmpty() || !net->publishSet({{id, false}}, dead.serverPort())) {
        std::printf("SKIP  announcing over multicast on the loopback interface (not possible here)\n");
        return;
    }
    d.dialMs = 3000;   // (three ways of 450 ms are longer than the moment the address has alone, and shorter than this)
    for (SlowWay *way : {&slow, &slower}) {
        d.startAgainWith(way->serverPort());
        QElapsedTimer t;
        t.start();
        Ask a(d.link.get(), QStringLiteral("which way"));
        const bool ok = a.wait(15000) && a.status == QBAI_OK;
        check(ok, way == &slow ? QStringLiteral("the address of the last time works: it is not given up for a found one") : QStringLiteral("a very slow one is tried again when the found one does not answer"),
              a.error + QStringLiteral(" after %1 ms").arg(t.elapsed()));
        check(d.link->info().port == way->serverPort(), QStringLiteral("... and stays the server's address"));
    }
    check(dead.hasPendingConnections(), QStringLiteral("(the address that does not work was tried)"));
}

// ---------------------------------------------------------------- Quillbinder's window

static void testDialog(bool german)
{
    std::printf("\n-- Quillbinder's window%s\n", german ? " (German)" : "");
    const QString lang = german ? QStringLiteral("-de") : QString();
    QString host;
    quint16 port = 0;
    if (!german) {
        using D = TranslationServerDialog;
        check(D::parseAddress(QStringLiteral(" 192.168.1.20 "), &host, &port) && host == QLatin1String("192.168.1.20") && port == translation::kServerPort,
              QStringLiteral("an address without a port has the server's own"));
        check(D::parseAddress(QStringLiteral("tower.local:1234"), &host, &port) && host == QLatin1String("tower.local") && port == 1234, QStringLiteral("a name with a port"));
        bool none = true;
        for (const char *t : {"", "192.168.1", "192.168.1.999", "192.168.1.20:0", "192.168.1.20:99999", "a b", "http://tower", "192.168.1.20:", "-x"})
            none = none && !D::parseAddress(QString::fromLatin1(t), &host, &port);
        check(none, QStringLiteral("what is no address is not taken"));
    }
    Server s;
    s.core->turnOn();
    Device d;
    TranslationServerDialog w(d.link.get());
    w.show();
    auto *find = w.findChild<QGroupBox *>(QStringLiteral("tsFind")), *mine = w.findChild<QGroupBox *>(QStringLiteral("tsMine")),
         *waitBox = w.findChild<QGroupBox *>(QStringLiteral("tsWaitBox"));
    auto *address = w.findChild<QLineEdit *>(QStringLiteral("tsAddress"));
    auto *go = w.findChild<QPushButton *>(QStringLiteral("tsConnect")), *cancel = w.findChild<QPushButton *>(QStringLiteral("tsCancel"));
    auto *message = w.findChild<QLabel *>(QStringLiteral("tsMessage")), *waitText = w.findChild<QLabel *>(QStringLiteral("tsWaitText")),
         *state = w.findChild<QLabel *>(QStringLiteral("tsMineState"));
    check(find->isVisible() && !mine->isVisible() && !waitBox->isVisible() && !go->isEnabled(), QStringLiteral("no server yet: the window offers to find one"));
    shot(&w, QStringLiteral("dialog-1-find") + lang);
    const quint16 at = s.core->port();
    s.core->turnOff();
    address->setText(QStringLiteral("127.0.0.1:%1").arg(at));
    check(go->isEnabled(), QStringLiteral("an address can be typed in"));
    go->click();
    check(waitFor([&] { return go->isEnabled(); }) && message->text().contains(QLatin1String("127.0.0.1")) && !d.link->info().isSet(),
          QStringLiteral("the server is off: the message says what to look at"), message->text());
    shot(&w, QStringLiteral("dialog-2-refused") + lang);
    s.core->setPort(at);
    s.core->turnOn();
    go->click();
    check(waitFor([&] { return waitBox->isVisible() && s.asked == 1; }) && waitText->text().contains(QLatin1String("Tower")) && !find->isVisible(),
          QStringLiteral("the window says that the server asks now"), waitText->text());
    shot(&w, QStringLiteral("dialog-3-waiting") + lang);
    cancel->click();
    check(find->isVisible() && !waitBox->isVisible() && waitFor([&] { return s.finished == 1; }) && s.core->askingDevice().isEmpty(), QStringLiteral("Cancel takes the question back"));
    go->click();
    waitFor([&] { return s.asked == 2 && waitBox->isVisible(); });
    s.core->answerDevice(false);
    check(waitFor([&] { return find->isVisible(); }) && !d.link->info().isSet() && s.core->devices().isEmpty(), QStringLiteral("not allowed: nobody is paired"), message->text());
    shot(&w, QStringLiteral("dialog-3b-not-allowed") + lang);
    go->click();
    waitFor([&] { return s.asked == 3; });
    s.core->answerDevice(true);
    check(waitFor([&] { return mine->isVisible() && !find->isVisible() && !waitBox->isVisible(); }) && d.link->info().name == QLatin1String("Tower"), QStringLiteral("allowed: this is the server now"),
          message->text() + QLatin1Char('/') + s.reason + QStringLiteral("/%1/%2").arg(s.paired).arg(d.paired));
    check(waitFor([&] { return state->text().contains(QLatin1String("Hy-MT3 7B")); }), QStringLiteral("and the connection is tried at once"), state->text());
    shot(&w, QStringLiteral("dialog-4-paired") + lang);
    w.close();
    // opened again: it says whether the server is there
    s.core->turnOff();
    waitFor([&] { return !d.link->isConnected(); });
    TranslationServerDialog again(d.link.get());
    again.show();
    auto *state2 = again.findChild<QLabel *>(QStringLiteral("tsMineState"));
    check(waitFor([&] { return state2->text().contains(german ? QLatin1String("nicht erreichbar") : QLatin1String("cannot be reached")); }, 12000),
          QStringLiteral("a server that is off: the window says so"), state2->text());
    shot(&again, QStringLiteral("dialog-5-gone") + lang);
    again.findChild<QPushButton *>(QStringLiteral("tsOther"))->click();
    check(again.findChild<QGroupBox *>(QStringLiteral("tsFind"))->isVisible(), QStringLiteral("another server can be looked for"));
}

// tool interface 1.7, as the Translation Helper uses it
static void testHost()
{
    std::printf("\n-- tool interface 1.7\n");
    toolhost::Host &h = toolhost::host();
    check(h.apiVersion() >= 170, QStringLiteral("the program offers tool interface 1.7 or later"), QString::number(h.apiVersion()));
    check(h.translationServer().isEmpty(), QStringLiteral("no server is paired"));
    check(h.translationServerEngine(5) == nullptr && h.translationServerEngine(4) && h.translationServerEngine(4)->version == 4, QStringLiteral("its table is version 4"));
    Server s;
    s.core->turnOn();
    ServerLink &own = ServerLink::instance();
    int changed = 0;
    QObject::connect(&h, &toolhost::Host::translationServerChanged, &own, [&changed] { ++changed; });
    QObject::connect(s.core.get(), &ServerCore::deviceAsks, s.core.get(), [&] { QTimer::singleShot(100, s.core.get(), [&] { s.core->answerDevice(true); }); });
    own.pair(QStringLiteral("127.0.0.1"), s.core->port());
    check(waitFor([&] { return h.translationServer().value(QStringLiteral("model")).toString() == QLatin1String("Hy-MT3 7B (Tencent)"); })
              && h.translationServer().value(QStringLiteral("name")).toString() == QLatin1String("Tower")
              && h.translationServer().value(QStringLiteral("prompt")).toString() == QLatin1String("hy-mt") && changed > 0,
          QStringLiteral("a paired server is told to the tools"));
    Ask a(&own, QStringLiteral("through the interface"));
    check(a.wait() && a.answers == QStringList{QStringLiteral("THROUGH THE INTERFACE")}, QStringLiteral("and answers them"), a.error);
    QObject::disconnect(&h, nullptr, &own, nullptr);
    check(own.forget() && h.translationServer().isEmpty(), QStringLiteral("forgotten again"));
}

// ---------------------------------------------------------------- the server's own parts

static void testKeys()
{
    std::printf("\n-- the server's key\n");
    QTemporaryDir dir;
    MemoryKeys none(false), some;
    ServerKeys a(dir.path(), some);
    QByteArray got;
    check(a.write(QStringLiteral("k"), "secret") == crypto::KeyStore::Status::Ok && some.kept.value(QStringLiteral("k")) == "secret"
              && QDir(dir.path()).isEmpty(),
          QStringLiteral("the key is in the system's key store, in no file"));
    ServerKeys b(dir.path(), none);
    check(b.read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::NotFound, QStringLiteral("no key store: no key yet"));
    check(b.write(QStringLiteral("k"), "secret") == crypto::KeyStore::Status::Ok && b.read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::Ok && got == "secret",
          QStringLiteral("it is kept in a file then"));
    const auto rights = QFile::permissions(dir.path() + QStringLiteral("/server.key"));
    check(!(rights & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther)), QStringLiteral("which only this user may read"));
    check(ServerKeys(dir.path(), some).read(QStringLiteral("k"), &got) == crypto::KeyStore::Status::Ok && got == "secret", QStringLiteral("and is used on, also when a key store is there later"));

    // a key store that is there and fails (found with the packed program, 2026-12-24)
    QTemporaryDir fresh, used;
    MemoryKeys broken;
    broken.fails = true;
    ServerKeys c(fresh.path(), broken);
    QString why;
    qb::translation::NamedKeyStore named(c, QStringLiteral("k"));
    const auto first = qb::collab::net::DeviceIdentity::loadOrCreate(fresh.path(), named, &why);
    check(first && QFileInfo::exists(fresh.path() + QStringLiteral("/server.key")), QStringLiteral("a key store that fails at the first start: the key is in the file, the server starts"), why);
    const auto again = qb::collab::net::DeviceIdentity::loadOrCreate(fresh.path(), named, &why);
    check(first && again && first->pin() == again->pin(), QStringLiteral("... and has the same key at the next start"));
    MemoryKeys sometimes;
    ServerKeys d(used.path(), sometimes);
    qb::translation::NamedKeyStore other(d, QStringLiteral("k"));
    const auto kept = qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why);
    sometimes.fails = true;
    check(kept && !qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why) && !QFileInfo::exists(used.path() + QStringLiteral("/server.key")),
          QStringLiteral("a server that has its key in the store gets no other one because the store does not answer once"));
    sometimes.fails = false;
    const auto back = qb::collab::net::DeviceIdentity::loadOrCreate(used.path(), other, &why);
    check(kept && back && kept->pin() == back->pin(), QStringLiteral("... and has it again when it answers"));
}

static void testFirewall()
{
    std::printf("\n-- the firewall\n");
    // firewalld as on Fedora: a stand-in that keeps what is opened
    Firewall f;
    bool open = false, active = true;
    QStringList ran;
    f.setRunForTest([&](const QString &program, const QStringList &args, std::function<void(int, const QString &)> done) {
        const QString line = program + QLatin1Char(' ') + args.join(QLatin1Char(' '));
        ran << line;
        if (line.contains(QLatin1String("pkexec"))) {
            open = true;
            return done(0, QString());
        }
        if (line.contains(QLatin1String("--state")))
            return done(active ? 0 : 252, active ? QStringLiteral("running") : QStringLiteral("not running"));
        if (line.contains(QLatin1String("--query-port")))
            return done(open ? 0 : 1, open ? QStringLiteral("yes") : QStringLiteral("no"));
        done(1, QString());
    });
    f.refresh(50574);
    check(waitFor([&] { return f.state() == Firewall::State::Closed; }, 2000) && f.name() == QLatin1String("firewalld"), QStringLiteral("firewalld: the port is closed"), ran.join(QLatin1Char('\n')));
    f.open(50574);
    check(waitFor([&] { return f.state() == Firewall::State::Open; }, 2000), QStringLiteral("opened, and asked again"), ran.join(QLatin1Char('\n')));
    const QString all = ran.join(QLatin1Char('\n'));
    check(all.contains(QLatin1String("--add-port=50574/tcp")) && all.contains(QLatin1String("--permanent")), QStringLiteral("for this port only, and for good"), all);
    check(!all.contains(QLatin1String("--disable")) && !all.contains(QLatin1String("stop")), QStringLiteral("the firewall itself is not touched"));
    for (const QString &c : Firewall::commands(QStringLiteral("firewalld"), 50574))
        std::printf("      %s\n", qPrintable(c));
}

static void testAutostart()
{
    std::printf("\n-- the start with the computer\n");
    check(!autostart::isOn(), QStringLiteral("off at first"));
    QString why;
    qputenv("APPIMAGE", "/home/a b/50% \"new\"/$x.AppImage");
    check(autostart::set(true, &why) && autostart::isOn(), QStringLiteral("switched on"), why);
    QFile f(autostart::file());
    f.open(QIODevice::ReadOnly);
    const QByteArray text = f.readAll();
    f.close();
    check(text.contains("Exec=\"/home/a b/50%% \\\\\"new\\\\\"/\\\\$x.AppImage\" --background\n"), QStringLiteral("the entry holds the AppImage's path, quoted"), QString::fromUtf8(text));
    qputenv("APPIMAGE", "/opt/new.AppImage");
    autostart::refresh();
    f.open(QIODevice::ReadOnly);
    check(f.readAll().contains("Exec=\"/opt/new.AppImage\" --background\n"), QStringLiteral("a program that was moved corrects it"));
    f.close();
    qunsetenv("APPIMAGE");
    check(autostart::set(false) && !autostart::isOn(), QStringLiteral("switched off again"));
    autostart::refresh();
    check(!autostart::isOn(), QStringLiteral("and it stays off"));
}

static void testWindow(bool german)
{
    std::printf("\n-- the window%s\n", german ? " (German)" : "");
    QTemporaryDir dir;
    MemoryKeys keys;
    ServerCore::Config c;
    c.dir = dir.path();
    c.keys = &keys;
    c.name = QStringLiteral("Tower");
    c.discovery = false;
    EngineWorker real(qEnvironmentVariable("QB_TS_ENGINE", QStringLiteral(QB_TEST_ENGINE)));
    FakeWorker fake;
    ServerCore core(c, &fake);
    tp::ModelStore store;
    store.setDataDir(dir.path());
    Firewall fire;
    bool open = false;
    fire.setRunForTest([&](const QString &program, const QStringList &args, std::function<void(int, const QString &)> done) {
        const QString line = program + QLatin1Char(' ') + args.join(QLatin1Char(' '));
        if (line.contains(QLatin1String("pkexec"))) {
            open = true;
            return done(0, QString());
        }
        if (line.contains(QLatin1String("--state")))
            return done(0, QStringLiteral("running"));
        done(open ? 0 : 1, open ? QStringLiteral("yes") : QStringLiteral("no"));
    });
    QSettings settings(dir.path() + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    const QString lang = german ? QStringLiteral("-de") : QString();
    ServerWindow w(&core, &real, &store, &fire, &settings);
    w.show();
    check(w.height() + 40 <= w.screen()->availableGeometry().height(), QStringLiteral("the whole window fits on a small screen, its title bar too"),
          QStringLiteral("%1 of %2").arg(w.height()).arg(w.screen()->availableGeometry().height()));
    check(waitFor([&] { return real.areDevicesKnown(); }, 30000), QStringLiteral("the engine lists this computer's devices"));
    check(w.status() == Status::Off, QStringLiteral("a new server is off until it is turned on"));
    shot(&w, QStringLiteral("server-1-off") + lang);
    auto *on = w.findChild<QPushButton *>(QStringLiteral("turnOnOff"));
    on->click();
    check(core.isOn() && w.status() == Status::Setup && settings.value(QStringLiteral("on")).toBool(), QStringLiteral("Turn On; the model is missing"));
    shot(&w, QStringLiteral("server-2-setup") + lang);
    auto *model = w.findChild<QComboBox *>(QStringLiteral("model"));
    check(model->count() == 2 && model->itemData(0).toString() == QLatin1String("hy-mt3-7b"), QStringLiteral("the two models that translate, the better one first"), QString::number(model->count()));
    auto *openIt = w.findChild<QPushButton *>(QStringLiteral("openFirewall"));
    auto *fireBox = w.findChild<QGroupBox *>(QStringLiteral("stepFirewall"));
    check(openIt->isVisible() && !fireBox->title().contains(QChar(0x2713)), QStringLiteral("the closed firewall is an open step"));
    openIt->click();
    check(waitFor([&] { return !openIt->isVisible() && fireBox->title().contains(QChar(0x2713)); }, 2000), QStringLiteral("the button opens it: the step is done"), fireBox->title());

    // pairing at the window
    Device d;
    QString atFirst;   // the window's line under "On" at the moment the first device is there
    QFile noModel(dir.path() + QStringLiteral("/no-model.gguf"));
    noModel.open(QIODevice::WriteOnly);
    real.setModel({QStringLiteral("hy-mt3-7b"), QStringLiteral("Hy-MT3 7B"), QStringLiteral("hy-mt"), noModel.fileName()});
    const QString before = w.findChild<QLabel *>(QStringLiteral("statusLine"))->text();
    QObject::connect(&core, &ServerCore::devicesChanged, &w, [&] {
        if (atFirst.isEmpty() && !core.devices().isEmpty())
            atFirst = w.findChild<QLabel *>(QStringLiteral("statusLine"))->text();
    });
    AllowDialog *question = nullptr;
    for (QWidget *q : QApplication::topLevelWidgets())
        if (auto *a = qobject_cast<AllowDialog *>(q))
            question = a;
    check(question && !question->isVisible(), QStringLiteral("(the question's window waits)"));
    w.hide();
    d.link->pair(QStringLiteral("127.0.0.1"), core.port());
    check(waitFor([&] { return question->isVisible(); }) && question->textLabel()->text().contains(QLatin1String("Tablet")) && question->textLabel()->text().contains(QLatin1String("127.0.0.1")),
          QStringLiteral("a device asks: the question comes up, with the server's window closed too"), question->textLabel()->text());
    // (what a writer types goes to the part of the question that has the keyboard)
    const auto type = [question] {
        for (const int key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space})
            for (const QEvent::Type t : {QEvent::KeyPress, QEvent::KeyRelease}) {
                QKeyEvent e(t, key, Qt::NoModifier, key == Qt::Key_Space ? QStringLiteral(" ") : QStringLiteral("\r"));
                QApplication::sendEvent(question->focusWidget() ? question->focusWidget() : question, &e);
            }
    };
    check(!question->allowButton()->isEnabled() && !question->refuseButton()->isEnabled(), QStringLiteral("a click that was meant for something else answers nothing"));
    type();
    waitFor([&] { return question->allowButton()->isEnabled(); }, 3000);
    type();
    settle(100);
    check(question->isVisible() && question->allowButton()->isEnabled() && core.devices().isEmpty(), QStringLiteral("Enter and the space bar answer nothing either"));
    shot(question, QStringLiteral("server-3-question") + lang);
    question->allowButton()->click();
    check(waitFor([&] { return d.paired == 1; }) && !question->isVisible(), QStringLiteral("Allow lets it in"));
    w.show();
    settle(100);
    shot(&w, QStringLiteral("server-4-allowed") + lang);
    check(!atFirst.isEmpty() && atFirst != before, QStringLiteral("the line under \"On\" asks no longer for a device"), before + QStringLiteral(" / ") + atFirst);
    real.setModel({});
    auto *list = w.findChild<QListWidget *>(QStringLiteral("devices"));
    check(waitFor([&] { return list->count() == 1 && list->item(0)->text().startsWith(QLatin1String("Tablet")); }), QStringLiteral("the device is in the list"));
    // closing the question is no yes, and it goes with its device
    {
        Device e(QStringLiteral("Phone"));
        e.link->pair(QStringLiteral("127.0.0.1"), core.port());
        waitFor([&] { return question->isVisible(); });
        question->close();
        check(waitFor([&] { return e.finished == 1; }) && !e.paired && core.devices().size() == 1, QStringLiteral("closing the question lets nobody in"));
        e.link->pair(QStringLiteral("127.0.0.1"), core.port());
        waitFor([&] { return question->isVisible() && e.waits == 2; });
        e.link->cancelPairing();
        check(waitFor([&] { return !question->isVisible(); }) && core.devices().size() == 1, QStringLiteral("the question goes when the device takes it back"));
    }
    // the symbol while it works. (The window looks at the real worker for the model's state; it has none here, so the step stays
    // open: the working state is checked at the picture.)
    const QImage off = statusIcon(Status::Off).pixmap(22, 22).toImage(), ready = statusIcon(Status::On).pixmap(22, 22).toImage(),
                 work = statusIcon(Status::Working).pixmap(22, 22).toImage(), work2 = statusIcon(Status::Working, 1).pixmap(22, 22).toImage(),
                 bad = statusIcon(Status::Problem).pixmap(22, 22).toImage();
    check(off != ready && ready != work && work != work2 && bad != work && bad != ready, QStringLiteral("off, on, working (two pictures) and a problem differ in the symbol"));
    QImage row(5 * 72, 72, QImage::Format_ARGB32_Premultiplied);
    row.fill(QColor(60, 60, 60));
    {
        QPainter p(&row);
        int x = 4;
        for (const QIcon &i : {statusIcon(Status::Off), statusIcon(Status::Setup), statusIcon(Status::On), statusIcon(Status::Working), statusIcon(Status::Problem)}) {
            p.drawPixmap(x, 4, i.pixmap(64, 64));
            x += 72;
        }
    }
    row.save(outDir + QStringLiteral("/server-6-symbols.png"));
    on->click();
    check(!core.isOn() && w.status() == Status::Off && !settings.value(QStringLiteral("on")).toBool(), QStringLiteral("Turn Off; kept for the next start"));
    check(waitFor([&] { return !d.link->isConnected(); }, 3000), QStringLiteral("the device's connection has ended"));
    // an engine that is not there: the window says so instead of staying silent
    {
        EngineWorker none(QStringLiteral("/nowhere/libqbai.so.1"));
        ServerCore::Config c2 = c;
        QTemporaryDir other;
        c2.dir = other.path();
        ServerCore core2(c2, &none);
        ServerWindow w2(&core2, &none, &store, &fire, &settings);
        w2.turn(true);
        check(waitFor([&] { return w2.status() == Status::Problem; }), QStringLiteral("an engine that is missing is a problem that the window shows"));
        check(!w2.findChild<QLabel *>(QStringLiteral("modelText"))->text().contains(QLatin1String("Hugging")), QStringLiteral("and step 1 says why"),
              w2.findChild<QLabel *>(QStringLiteral("modelText"))->text());
        w2.turn(false);
    }
    // without a symbol in the taskbar the window does not vanish
    w.tray()->hide();
    w.close();
    check(w.isVisible() && w.isMinimized(), QStringLiteral("no symbol in the taskbar: closing makes the window small, the server does not vanish"));
    // ... but Quit ends it (found with the packed program: Qt asks the window, which said no)
    w.showNormal();
    QTimer late;
    late.setSingleShot(true);
    QObject::connect(&late, &QTimer::timeout, [] { QCoreApplication::exit(7); });
    late.start(3000);
    QTimer::singleShot(0, w.findChild<QPushButton *>(QStringLiteral("quit")), &QPushButton::click);
    check(QApplication::exec() == 0, QStringLiteral("Quit ends the program, also without a symbol in the taskbar"));
}

// ---------------------------------------------------------------- the release's tools

// The server's AppImage lies beside the program's on a release: the check for updates must never offer it as Quillbinder.
static void testRelease()
{
    std::printf("\n-- the release's tools\n");
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR), version = QStringLiteral(QB_APP_VERSION);
    const QString full = QStringLiteral("Quillbinder-%1-full-beta-x86_64.AppImage").arg(version), server = QStringLiteral("Quillbinder-Translation-Server-%1-beta-x86_64.AppImage").arg(version);
    QTemporaryDir dir;
    QDir(dir.path()).mkpath(QStringLiteral("dist"));
    for (const QString &name : {full, server}) {
        QFile f(dir.path() + QStringLiteral("/dist/") + name);
        f.open(QIODevice::WriteOnly);
        f.write(name.toUtf8());
    }
    const auto run = [&](const QStringList &args) {
        QProcess p;
        p.setWorkingDirectory(src);
        p.start(QStringLiteral("python3"), QStringList{QStringLiteral("-I")} + args);
        p.waitForFinished(30000);
        return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
    };
    const auto read = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString tag = QStringLiteral("v%1-beta").arg(version), dist = dir.path() + QStringLiteral("/dist"), feed = dir.path() + QStringLiteral("/feed.json");
    QString said = run({src + QStringLiteral("/tools/update-feed.py"), QStringLiteral("--dist"), dist, QStringLiteral("--tag"), tag, QStringLiteral("--repo"), QStringLiteral("a/b"), QStringLiteral("--out"), feed});
    check(read(feed).contains(full) && !read(feed).contains(QLatin1String("Translation-Server")), QStringLiteral("the update file offers the program and not the server"), said);
    said = run({src + QStringLiteral("/tools/release-notes.py"), dist, QStringLiteral("--test")});
    const QString row = QStringLiteral("| %1 | Quillbinder Translation Server").arg(server);
    check(said.contains(row) && said.count(server) == 1 && said.contains(QStringLiteral("1. Download **%1**").arg(full)), QStringLiteral("the release text names it once, as a program of its own"), said.left(1500));
    said = run({src + QStringLiteral("/tools/download-page.py"), dist, tag, dir.path() + QStringLiteral("/site")});
    const QString page = read(dir.path() + QStringLiteral("/site/index.html"));
    // (2026-12-25: on the page's card "Servers", below the systems)
    const qsizetype servers = page.indexOf(QLatin1String("id=\"servers\""));
    check(page.contains(full) && servers > page.indexOf(full) && page.indexOf(server) > servers && !page.contains(QLatin1String("The program alone (the small AppImage)")),
          QStringLiteral("the download page has it under Servers, not as the small program"), said);
    // (a release of Windows: the server's setup program is there too, and not the file with the checksums)
    const QString winFull = QStringLiteral("Quillbinder-%1-full-beta-windows-x64-setup.exe").arg(version), winServer = QStringLiteral("Quillbinder-Translation-Server-%1-beta-windows-x64-setup.exe").arg(version);
    QDir(dir.path()).mkpath(QStringLiteral("win"));
    for (const QString &name : {winFull, winServer, winServer + QStringLiteral(".sha256")}) {
        QFile f(dir.path() + QStringLiteral("/win/") + name);
        f.open(QIODevice::WriteOnly);
        f.write(name.toUtf8());
    }
    said = run({src + QStringLiteral("/tools/download-page.py"), dir.path() + QStringLiteral("/win"), QStringLiteral("v%1-windows-beta").arg(version), dir.path() + QStringLiteral("/both"), QStringLiteral("--also"), dist, tag});
    const QString both = read(dir.path() + QStringLiteral("/both/index.html"));
    const qsizetype bothServers = both.indexOf(QLatin1String("id=\"servers\""));
    check(bothServers > both.indexOf(winFull) && both.indexOf(winServer) > bothServers && both.indexOf(server) > bothServers, QStringLiteral("Servers has the files of both systems"), said);
    check(!both.contains(winServer + QStringLiteral(".sha256")) && !both.contains(QLatin1String("The program alone (setup program)")), QStringLiteral("not its checksums, and not as the small program"), said);
}

// ---------------------------------------------------------------- the real engine

static void testReal()
{
    const QString lib = qEnvironmentVariable("QB_TS_ENGINE"), file = qEnvironmentVariable("QB_TS_MODEL");
    if (lib.isEmpty() || file.isEmpty()) {
        std::printf("\nSKIP  the real engine (QB_TS_ENGINE, QB_TS_MODEL)\n");
        return;
    }
    std::printf("\n-- the real engine\n");
    QTemporaryDir dir;
    MemoryKeys keys;
    ServerCore::Config c;
    c.dir = dir.path();
    c.keys = &keys;
    c.name = QStringLiteral("Tower");
    c.discovery = false;
    EngineWorker worker(lib);
    ServerCore core(c, &worker);
    check(waitFor([&] { return worker.areDevicesKnown(); }, 30000) && !worker.devices().isEmpty(), QStringLiteral("the engine lists this computer's devices"));
    for (const ai::Device &d : worker.devices())
        std::printf("      %s\n", qPrintable(d.name));
    worker.setModel({QStringLiteral("hy-mt3-7b"), QStringLiteral("Hy-MT3 7B (Tencent)"), QStringLiteral("hy-mt"), file});
    core.turnOn();
    Device d;
    QObject::connect(&core, &ServerCore::deviceAsks, &core, [&] { core.answerDevice(true); });
    d.link->pair(QStringLiteral("127.0.0.1"), core.port());
    check(waitFor([&] { return d.paired == 1; }), QStringLiteral("(paired)"));
    QElapsedTimer t;
    t.start();
    Ask a(d.link.get(), QStringLiteral("Translate the following segment into English, without additional explanation.\n\nWie kann es dir so egal sein?"));
    check(a.wait(400000) && a.status == QBAI_OK && !a.answers.value(0).trimmed().isEmpty(), QStringLiteral("a real translation comes back"), a.error);
    std::printf("      %s   (%lld ms with loading, on %s)\n", qPrintable(a.answers.value(0)), static_cast<long long>(t.elapsed()), qPrintable(worker.deviceName()));
    worker.rest();
    check(waitFor([&] { return worker.state() == Worker::State::Resting; }), QStringLiteral("the model can be put to rest"));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setQuitOnLastWindowClosed(false);
    qRegisterMetaType<qbts::Question>();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("/tmp/shots");
    QDir().mkpath(outDir);
    testPairing();
    testStrangers();
    testAsking();
    testTrouble();
    testFinding();
    testTwoAddresses();
    testNoWay();
    testKnownAgain();
    testAddresses();
    testCarriedAway();
    testDialog(false);
    testHost();
    testKeys();
    testFirewall();
    testAutostart();
    testWindow(false);
    {
        QTranslator t, h, q, p;
        const bool ok = p.load(QStringLiteral(":/translations/quillbinder_de.qm")) && q.load(QStringLiteral(":/server/translations/qt_de.qm")) && h.load(QStringLiteral(":/server/translations/tp_de.qm"))
                        && t.load(QStringLiteral(":/server/translations/server_de.qm"));
        check(ok, QStringLiteral("the German texts are in the program"));
        for (QTranslator *x : {&q, &h, &t, &p})
            app.installTranslator(x);
        testWindow(true);
        testDialog(true);
        for (QTranslator *x : {&q, &h, &t, &p})
            app.removeTranslator(x);
    }
    testRelease();
    testReal();
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
