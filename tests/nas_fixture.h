#pragma once
// What the suites of Quillbinder Server (nas-server/) share: the real program as a process of its own, a browser for its setup page, the
// writer's devices as Live Sync services in this process, and windows on them. (Out of v0111n_tests.cpp, 0.112.0.) Without QB_NAS_SERVER, the
// path of the server's program, there are the devices and the windows alone.
#ifdef QB_NAS_SERVER
#include "HttpServer.h"
#include "NasServer.h"
#include "PagePassword.h"
#include "SetupPage.h"
#endif

#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/collab/Manifest.h"
#include "core/collab/PutOnServer.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/PutOnServerDialog.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLockFile>
#include <QMainWindow>
#include <QMenu>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>
#include <QTranslator>
#include <QUrl>

#include <csignal>
#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::collab;
#ifdef QB_NAS_SERVER
using namespace qbns;
#endif

static int failures = 0, passes = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    ok ? ++passes : ++failures;
    if (!ok && !detail.isEmpty())
        std::printf("      %s\n", qPrintable(detail.left(3000)));
    std::fflush(stdout);
}
// (what is said about a failure is looked at after the check: a check that waits for something changes it)
static void check(bool ok, const QString &what, const std::function<QString()> &detail) { check(ok, what, ok ? QString() : detail()); }
static void loopFor(int ms)
{
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}
static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
    static const int factor = qBound(1, qEnvironmentVariableIntValue("QB_ST_TIME_FACTOR"), 4); // (an emulated tablet: it waits longer for the same thing)
    ms *= factor;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (cond())
            return true;
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    return cond();
}
static void pause(int ms) { loopFor(ms); }
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
#ifdef QB_NAS_SERVER
static quint16 freePort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost, 0);
    return s.serverPort();
}

// ---------------------------------------------------------------- a browser

struct WebAnswer {
    int status = 0;
    QByteArray head, body;
    QByteArray header(const QByteArray &name) const
    {
        for (const QByteArray &l : head.split('\n'))
            if (l.toLower().startsWith(name.toLower() + ':'))
                return l.mid(name.size() + 1).trimmed();
        return QByteArray();
    }
    QString text() const { return QString::fromUtf8(body); }
};
// sends the bytes as they are and reads until the server closes; `from`: another address of this computer (127.0.0.2 ...)
static WebAnswer raw(quint16 port, const QByteArray &bytes, const char *from = "127.0.0.1", int ms = 15000)
{
    QTcpSocket s;
    s.bind(QHostAddress(QString::fromLatin1(from)));
    s.connectToHost(QHostAddress::LocalHost, port);
    WebAnswer a;
    if (!waitFor([&] { return s.state() == QAbstractSocket::ConnectedState; }, 5000))
        return a;
    s.write(bytes);
    waitFor([&] { return s.state() == QAbstractSocket::UnconnectedState; }, ms);
    const QByteArray all = s.readAll();
    const qsizetype end = all.indexOf("\r\n\r\n");
    a.head = all.left(end);
    a.body = all.mid(end + 4);
    a.status = a.head.split(' ').value(1).toInt();
    return a;
}

struct Browser {
    quint16 port = 0;
    QByteArray cookie, language = "en-US,en;q=0.9";
    const char *from = "127.0.0.1";
    QByteArray host() const { return "127.0.0.1:" + QByteArray::number(port); }
    WebAnswer get(const QByteArray &path) const
    {
        return raw(port, "GET " + path + " HTTP/1.1\r\nHost: " + host() + "\r\nAccept-Language: " + language + "\r\n"
                             + (cookie.isEmpty() ? QByteArray() : "Cookie: other=1; " + cookie + "\r\n") + "\r\n", from);
    }
    WebAnswer post(const QByteArray &path, const QList<QPair<QString, QString>> &form, const QByteArray &extra = "ORIGIN") const
    {
        QByteArray body;
        for (const auto &f : form)
            body += (body.isEmpty() ? "" : "&") + QUrl::toPercentEncoding(f.first) + '=' + QUrl::toPercentEncoding(f.second);
        return raw(port, "POST " + path + " HTTP/1.1\r\nHost: " + host() + "\r\nAccept-Language: " + language + "\r\n"
                             + (extra == "ORIGIN" ? "Origin: http://" + host() + "\r\nSec-Fetch-Site: same-origin\r\n" : extra)
                             + (cookie.isEmpty() ? QByteArray() : "Cookie: " + cookie + "\r\n")
                             + "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body, from);
    }
    bool login(const QString &password)
    {
        const WebAnswer a = post("/login", {{QStringLiteral("password"), password}});
        if (a.status != 303)
            return false;
        cookie = a.header("Set-Cookie").split(';').first();
        return !cookie.isEmpty();
    }
    // the token of the page's forms
    QString token() const
    {
        static const QRegularExpression re(QStringLiteral("name=\"token\" value=\"([0-9a-f]+)\""));
        return re.match(get("/").text()).captured(1);
    }
    // presses the button that posts to `path`
    WebAnswer press(const QByteArray &path, QList<QPair<QString, QString>> form = {}) const
    {
        form.append({QStringLiteral("token"), token()});
        return post(path, form);
    }
    QString live() const { return get("/live").text(); }
};

// ---------------------------------------------------------------- the server, as the container starts it

// QB_V0111N_IMAGE=<image>: the part "server" runs with a container of this image instead of the program itself (docker has to run, and the
// image has to be one for the tests: nas-server/packaging/build-image.sh with QB_IMAGE_FOR_TESTS=1). Every start is a new container.
static QString imageName() { return qEnvironmentVariable("QB_V0111N_IMAGE"); }

struct Server {
    QString data, backups, log, box;
    quint16 port = freePort(), page = freePort();
    QList<QPair<QString, QString>> env;
    std::unique_ptr<QProcess> proc;
    explicit Server(const QString &dir) : data(dir + QStringLiteral("/data")), backups(dir + QStringLiteral("/backups"))
    {
        QDir().mkpath(data);
        QDir().mkpath(backups);
    }
    ~Server()
    {
        if (!box.isEmpty())
            QProcess::execute(QStringLiteral("docker"), {QStringLiteral("rm"), QStringLiteral("-f"), box});
        if (proc && proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(3000);
        }
    }
    QStringList containerArguments()
    {
        static int n = 0;
        box = QStringLiteral("qb-v0111n-%1-%2").arg(QCoreApplication::applicationPid()).arg(++n);
        QStringList a{QStringLiteral("run"), QStringLiteral("--rm"), QStringLiteral("--name"), box, QStringLiteral("--network"), QStringLiteral("host"),
                      QStringLiteral("-v"), data + QStringLiteral(":/data"), QStringLiteral("-v"), backups + QStringLiteral(":/backups")};
        const QProcessEnvironment e = environment();
        for (const QString &k : e.keys())
            if (k.startsWith(QLatin1String("QUILLBINDER_")) || k.startsWith(QLatin1String("QB_TEST_NAS")))
                a << QStringLiteral("-e") << k + QLatin1Char('=') + e.value(k);
        return a << imageName();
    }
    // (QB_TEST_NAS_PROGRAM: the server of another version)
    static QString program() { return qEnvironmentVariable("QB_TEST_NAS_PROGRAM", QStringLiteral(QB_NAS_SERVER)); }
    // the container's health check, asked at once
    int health()
    {
        QProcess h;
        h.setProcessEnvironment(environment());
        if (imageName().isEmpty())
            h.start(program(), {QStringLiteral("--health")});
        else
            h.start(QStringLiteral("docker"), {QStringLiteral("exec"), box, QStringLiteral("/opt/quillbinder-server/bin/quillbinder-server"), QStringLiteral("--health")});
        waitFor([&] { return h.state() == QProcess::NotRunning; });
        return h.exitCode();
    }
    QProcessEnvironment environment() const
    {
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.remove(QStringLiteral("DISPLAY"));
        e.remove(QStringLiteral("QT_QPA_PLATFORM"));
        e.insert(QStringLiteral("QB_TEST_NAS_PORT"), QString::number(port));
        e.insert(QStringLiteral("QUILLBINDER_PAGE_PORT"), QString::number(page));
        e.insert(QStringLiteral("QUILLBINDER_NAME"), QStringLiteral("NAS <1>"));
        for (const auto &kv : env)
            e.insert(kv.first, kv.second);
        return e;
    }
    void begin()
    {
        proc = std::make_unique<QProcess>();
        proc->setProcessEnvironment(environment());
        proc->setProcessChannelMode(QProcess::MergedChannels);
        if (imageName().isEmpty())
            proc->start(program(), {QStringLiteral("--data"), data, QStringLiteral("--backups"), backups});
        else
            proc->start(QStringLiteral("docker"), containerArguments());
        proc->waitForStarted(5000);
        proc->closeWriteChannel(); // (nobody is there to answer a question)
    }
    void readLog()
    {
        if (proc)
            log += QString::fromUtf8(proc->readAll());
    }
    bool start()
    {
        log.clear();
        begin();
        const bool up = waitFor([&] {
            readLog();
            return log.contains(QLatin1String("Setup page")) || proc->state() == QProcess::NotRunning;
        }, 20000) && proc->state() == QProcess::Running;
        pause(100);
        readLog();
        return up;
    }
    // SIGTERM, as "docker stop" sends it; the time until it ended, -1 when it did not
    qint64 stop()
    {
        QElapsedTimer t;
        t.start();
        proc->terminate();
        const bool ended = waitFor([&] { return proc->state() == QProcess::NotRunning; }, 20000);
        readLog();
        return ended ? t.elapsed() : -1;
    }
    void killIt()
    {
        if (imageName().isEmpty())
            ::kill(pid_t(proc->processId()), SIGKILL);
        else
            QProcess::execute(QStringLiteral("docker"), {QStringLiteral("kill"), QStringLiteral("--signal"), QStringLiteral("KILL"), box});
        waitFor([&] { return proc->state() == QProcess::NotRunning; }, 5000);
    }
    QString madePassword() const
    {
        static const QRegularExpression re(QStringLiteral("([a-z2-9]{4}(?:-[a-z2-9]{4}){3})"));
        return re.match(log).captured(1);
    }
    // the server's copy of a project
    QString copyOf(const QString &uuid) const
    {
        QDirIterator it(data + QStringLiteral("/projects/") + uuid, {QStringLiteral("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
};

// ---------------------------------------------------------------- a device of the writer
#endif // QB_NAS_SERVER

struct Dev {
    QString name;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QString code;
    bool paired = false, answered = false;
    explicit Dev(const QString &tmp, const QString &n, std::unique_ptr<net::DeviceIdentity> kept = nullptr)
        : name(n), id(kept ? std::move(kept) : net::DeviceIdentity::createEphemeral(n))
    {
        Service::Config c;
        c.dir = tmp + QLatin1Char('/') + n;
        c.identity = id.get();
        c.deviceName = n;
        // (it answers at every address of this computer, as the program does: the server tells the others where it sees a device, and that can be
        // the address of a network card. At 127.0.0.1 alone, a second device then never reached the first one: v0111n, 2026-12-28)
        c.address = QHostAddress::AnyIPv4;
        c.port = 0;
        c.discovery = false;
        c.localSocket = false;
        c.backupDir = [tmp, n] { return tmp + QLatin1Char('/') + n + QStringLiteral("-backups"); };
        svc = std::make_unique<Service>(c);
        QString err;
        if (!svc->start(&err))
            std::printf("      service %s: %s\n", qPrintable(n), qPrintable(err));
        QObject::connect(svc.get(), &Service::pairingCodeReady, svc.get(), [this](const QString &c, const QString &, bool) { code = c; });
        QObject::connect(svc.get(), &Service::pairingFinished, svc.get(), [this](bool ok, const QString &) {
            paired = ok;
            answered = true;
        });
    }
    QString serverId() const
    {
        const QList<net::PeerRecord> l = PutOnServer::servers(*svc->peers());
        return l.isEmpty() ? QString() : l.first().deviceId();
    }
};

struct Made {
    QString folder, ch1, ch2;
};
static Made makeProject(const QString &parent, const QString &name)
{
    Made m;
    QDir().mkpath(parent);
    QString err;
    auto p = Project::create(parent, name, &err);
    if (!p)
        return m;
    BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    BinderItem *b = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"));
    m.ch1 = a->id;
    m.ch2 = b->id;
    p->docs()->text(a->id)->setPlainText(QStringLiteral("The lighthouse keeper counted the ships."));
    p->docs()->text(b->id)->setPlainText(QStringLiteral("The second chapter."));
    p->save(&err);
    m.folder = p->folderPath();
    return m;
}

// a window of a service in this process
struct Win {
    std::unique_ptr<ServiceClient> client;
    std::unique_ptr<Project> project;
    QString error, folder;
    Service *service = nullptr;
    bool stale = false; // the copy was made again from the host's files: the program closes the project then and opens it anew
    bool open(Service &svc, const QString &where)
    {
        project.reset();
        client.reset();
        service = &svc;
        folder = where;
        stale = false;
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        svc.attachWindow(pr.a);
        client = std::make_unique<ServiceClient>(pr.b);
        const ServiceClient::Attached a = client->attach(folder, false);
        if (!a.ok) {
            error = a.code;
            return false;
        }
        project = Project::open(folder, &error, client->follower());
        if (!project)
            return false;
        client->follower()->capture().setListener([c = client.get()] { QMetaObject::invokeMethod(c, [c] { c->sendCaptured(); }, Qt::QueuedConnection); });
        QObject::connect(client.get(), &ServiceClient::eventApplied, client.get(),
                         [this](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &) {
                             if (project)
                                 takeIn(project.get(), client.get(), own, ops, paths);
                         });
        QObject::connect(client.get(), &ServiceClient::replicaReplaced, client.get(), [this] { stale = true; });
        QObject::connect(client.get(), &ServiceClient::lockDenied, client.get(),
                         [this](const QString &r, const QString &holder, const QString &why) { error = r + QStringLiteral(" is not given: ") + holder + QLatin1Char(' ') + why; });
        return true;
    }
    // as the program closes a project: what was saved is handed to the service first (MainWindow's closing). Without it a change that waited for the
    // answer about the one before was gone with this window, and no fault of the program (Windows' complete test of 2027-01-02, v0113s)
    bool close(QString *why = nullptr)
    {
        const bool ok = !client || !project || stale || client->handOver(why, 15000);
        project.reset();
        client.reset();
        return ok;
    }
    bool write(const QString &docId, const QString &text)
    {
        if (stale && !open(*service, folder))
            return false;
        client->lock({"doc:" + docId});
        if (!waitFor([&] { return client->holds("doc:" + docId); })) {
            if (error.isEmpty())
                error = QStringLiteral("no lock, and no answer why");
            return false;
        }
        project->docs()->text(docId)->setPlainText(text);
        QString err;
        return project->save(&err);
    }
};

// the text of a document as the files of a project folder have it
static bool folderHas(const QString &folder, const QString &text)
{
    if (folder.isEmpty())
        return false;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        if (f.contains(QLatin1String("/livesync")))
            continue;
        if (readAll(f).contains(text.toUtf8()))
            return true;
    }
    return false;
}
static QString stateOf(const QString &folder)
{
    Manifest m;
    Manifest::scan(folder, QString(), {}, &m);
    return m.stateHash();
}

// "Put on the Server..." on this device, to its end
static bool putOn(Dev &d, const QString &folder, QString *why)
{
    PutOnServer put(d.svc.get());
    bool ended = false, ok = false;
    QObject::connect(&put, &PutOnServer::finished, &put, [&](bool o, const QString &code) {
        ended = true;
        ok = o;
        *why = code;
    });
    return put.start(folder, d.serverId(), why) && waitFor([&] { return ended; }, 60000) && ok;
}

#ifdef QB_NAS_SERVER
// lets a device in through the page, as the writer does it: both sides look at the digits
static bool letIn(Browser &b, Server &s, Dev &d, QString *problem = nullptr)
{
    auto fail = [&](const QString &w) {
        if (problem)
            *problem = w;
        return false;
    };
    d.code.clear();
    d.answered = d.paired = false;
    if (b.press("/pair").status != 303)
        return fail(QStringLiteral("the button was refused"));
    d.svc->pairWith(QStringLiteral("127.0.0.1"), s.port);
    if (!waitFor([&] { return !d.code.isEmpty(); }))
        return fail(QStringLiteral("no digits on the device"));
    QString shown;
    waitFor([&] {
        static const QRegularExpression re(QStringLiteral("id=\"code\">([0-9 ]+)<"));
        shown = re.match(b.live()).captured(1);
        return !shown.isEmpty();
    }, 3000);
    if (shown != d.code)
        return fail(QStringLiteral("the page shows \"%1\", the device \"%2\"").arg(shown, d.code));
    b.press("/pair/yes", {{QStringLiteral("code"), shown}});
    d.svc->confirmPairing(true);
    return waitFor([&] { return d.answered; }) && d.paired ? true : fail(QStringLiteral("not paired"));
}
#endif
