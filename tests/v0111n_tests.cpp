// 0.111.0: Quillbinder Server (nas-server/), the server for a NAS. The real program runs as a process of its own with two empty folders,
// as the container starts it; the writer's devices are Live Sync services in this process, and the setup page is asked over real HTTP, as
// a browser does. Checks: the page's small HTTP server and its rules (what is refused, wrong passwords, forms of other sites, the
// language), the start with empty folders, letting a device in with six digits, "Put on the Server", a second device, edits that arrive
// and survive kill -9 and a restart, the stop (the lead goes to a device, in time), a backup, a full NAS (nothing is lost), encrypted
// projects, and the command and its window in the program.
//   xvfb-run -a ./qb_v0111n_tests /tmp/shots
#include "HttpServer.h"
#include "NasServer.h"
#include "PagePassword.h"
#include "SetupPage.h"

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
#include "ui/AppSettings.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/PutOnServerDialog.h"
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
using namespace qbns;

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
static bool waitFor(const std::function<bool()> &cond, int ms = 10000)
{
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
static void pause(int ms) { waitFor([] { return false; }, ms); }
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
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
    // the container's health check, asked at once
    int health()
    {
        QProcess h;
        h.setProcessEnvironment(environment());
        if (imageName().isEmpty())
            h.start(QStringLiteral(QB_NAS_SERVER), {QStringLiteral("--health")});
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
            proc->start(QStringLiteral(QB_NAS_SERVER), {QStringLiteral("--data"), data, QStringLiteral("--backups"), backups});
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

struct Dev {
    QString name;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    QString code;
    bool paired = false, answered = false;
    explicit Dev(const QString &tmp, const QString &n) : name(n), id(net::DeviceIdentity::createEphemeral(n))
    {
        Service::Config c;
        c.dir = tmp + QLatin1Char('/') + n;
        c.identity = id.get();
        c.deviceName = n;
        c.address = QHostAddress::LocalHost;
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
        return true;
    }
    bool write(const QString &docId, const QString &text)
    {
        if (stale && !open(*service, folder))
            return false;
        client->lock({"doc:" + docId});
        if (!waitFor([&] { return client->holds("doc:" + docId); }))
            return false;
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

// ================================================================ the pieces

static void testPieces(const QString &tmp)
{
    std::printf("== the page's HTTP server and its rules\n");
    HttpRequest r;
    const auto status = [&](const QByteArray &b) { return HttpServer::parse(b, &r); };
    check(status("GET / HTTP/1.1\r\nHost: nas\r\n") == 0 && status("GET / HTTP/1.1\r\nHost: nas\r\n\r\n") == 200 && r.path == "/" && r.header("host") == "nas",
          QStringLiteral("a request is taken when its head is whole"));
    check(status("POST /login HTTP/1.1\r\nHost: nas\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 21\r\n\r\npassword=a%26b+c%C3") == 0
              && status("POST /login HTTP/1.1\r\nHost: nas\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 21\r\n\r\npassword=a%26b+c%C3%B") == 200,
          QStringLiteral("a form is taken when its body is whole"));
    check(status("POST /login HTTP/1.1\r\nHost: nas\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 22\r\n\r\npassword=a%26b+c%C3%BC") == 200
              && r.form.value(QStringLiteral("password")) == QStringLiteral("a&b cü"), QStringLiteral("... with every letter of a password"), r.form.value(QStringLiteral("password")));
    check(status("GET /?token=1 HTTP/1.1\r\n\r\n") == 404 && status("GET /../keys HTTP/1.1\r\n\r\n") == 200 && status("GET /%2e%2e/ HTTP/1.1\r\n\r\n") == 404,
          QStringLiteral("nothing is read from the address: a query and escapes are refused"));
    check(status("PUT / HTTP/1.1\r\n\r\n") == 405 && status("nonsense\r\n\r\n") == 400 && status("GET / HTTP/1.1\r\nbad line\r\n\r\n") == 400
              && status("GET / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n") == 501, QStringLiteral("what a browser does not send for this page is refused"));
    check(status("POST / HTTP/1.1\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\n12345") == 400 && status("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n") == 400
              && status("POST / HTTP/1.1\r\nContent-Length: 9000\r\n\r\n") == 413 && status("POST / HTTP/1.1\r\nContent-Type: text/plain\r\nContent-Length: 1\r\n\r\na") == 415,
          QStringLiteral("a length that is doubled, negative or too large, and another kind of body, are refused"));
    check(status("GET / HTTP/1.1\r\nX: " + QByteArray(HttpServer::kMaxHead, 'a')) == 431 && status("GET / HTTP/1.1\r\n" + QByteArray("A: b\r\n").repeated(200) + "\r\n") == 431,
          QStringLiteral("a head that is too long is refused before it is whole"));

    check(SetupPage::languageOf("de-DE,de;q=0.9,en-US;q=0.8") == QLatin1String("de") && SetupPage::languageOf("en-US,en;q=0.9,de;q=0.8") == QLatin1String("en")
              && SetupPage::languageOf("fr,de;q=0.5,en;q=0.3") == QLatin1String("de") && SetupPage::languageOf("fr") == QLatin1String("en") && SetupPage::languageOf("") == QLatin1String("en"),
          QStringLiteral("the language is the browser's: German or English"));
    check(SetupPage::allowedHost("192.168.1.20:50575") && SetupPage::allowedHost("[fd00::1]:50575") && SetupPage::allowedHost("nas:50575") && SetupPage::allowedHost("DXP2800.local:50575")
              && SetupPage::allowedHost("nas.fritz.box") && !SetupPage::allowedHost("evil.example.com:50575") && !SetupPage::allowedHost("fritz.box.example.com") && !SetupPage::allowedHost(""),
          QStringLiteral("a name of the internet that leads to the server gets no page (DNS rebinding)"));
    check(SetupPage::allowedFrom(QHostAddress(QStringLiteral("192.168.1.5"))) && SetupPage::allowedFrom(QHostAddress(QStringLiteral("100.100.1.5")))
              && !SetupPage::allowedFrom(QHostAddress(QStringLiteral("93.184.216.34"))), QStringLiteral("only addresses of the home network or a VPN are answered"));
    HttpRequest f;
    f.headers = {{"host", "nas:1"}, {"origin", "http://nas:1"}};
    bool own = SetupPage::ownForm(f);
    f.headers["origin"] = "http://other:1";
    own = own && !SetupPage::ownForm(f);
    f.headers["origin"] = "null";
    own = own && !SetupPage::ownForm(f);
    f.headers.remove("origin");
    own = own && !SetupPage::ownForm(f);
    f.headers = {{"host", "nas:1"}, {"origin", "http://nas:1"}, {"sec-fetch-site", "cross-site"}};
    check(own && !SetupPage::ownForm(f), QStringLiteral("a form counts only when the browser says that this page sent it"));

    std::printf("== the password\n");
    const QString file = tmp + QStringLiteral("/page-password.json");
    bool tooShort = true;
    QString err;
    PagePassword p1(file);
    const QString first = p1.prepare(QString(), &tooShort, &err);
    check(first.size() == 19 && !tooShort && err.isEmpty() && p1.check(first) && !p1.check(first + QLatin1Char(' ')) && !p1.check(QString()), QStringLiteral("without one in the settings the server makes a password"));
    check(!readAll(file).contains(first.toUtf8()) && (QFile::permissions(file) & (QFile::ReadGroup | QFile::ReadOther)) == 0, QStringLiteral("... keeps only a hash of it, readable by the server alone"));
    PagePassword p2(file);
    const QString second = p2.prepare(QString(), &tooShort, &err);
    check(!second.isEmpty() && second != first && !p2.check(first) && p2.check(second), QStringLiteral("one that nobody has used is made anew at the next start, so that the log always shows a valid one"));
    p2.used();
    PagePassword p3(file);
    check(p3.prepare(QString(), &tooShort, &err).isEmpty() && p3.check(second), QStringLiteral("one that was used stays, and is not shown again"));
    PagePassword p4(file);
    check(p4.prepare(QStringLiteral("a good password"), &tooShort, &err).isEmpty() && !tooShort && p4.check(QStringLiteral("a good password")) && !p4.check(second), QStringLiteral("the password of the settings wins"));
    PagePassword p5(tmp + QStringLiteral("/other.json"));
    check(!p5.prepare(QStringLiteral("short"), &tooShort, &err).isEmpty() && tooShort && !p5.check(QStringLiteral("short")), QStringLiteral("one of fewer than eight characters is not taken: the server makes one"));
    LoginLimit limit;
    const QHostAddress a1(QStringLiteral("192.168.1.5")), a2(QStringLiteral("192.168.1.6"));
    for (int i = 0; i < 4; ++i)
        limit.wrong(a1, 1000);
    const bool four = limit.waitMs(a1, 1000) == 0;
    limit.wrong(a1, 2000);
    check(four && limit.waitMs(a1, 2000) == LoginLimit::kWaitMs && limit.waitMs(a2, 2000) == 0 && limit.waitMs(a1, 2000 + LoginLimit::kWaitMs) == 0,
          QStringLiteral("after five wrong passwords an address waits five minutes; the others do not"));
    for (int i = 0; i < 40; ++i)
        limit.wrong(QHostAddress(QStringLiteral("192.168.2.%1").arg(i + 1)), 3000);
    check(limit.waitMs(a2, 3000) > 0, QStringLiteral("many wrong ones from many addresses stop every login for a while"));

    std::printf("== folders and names\n");
    const QByteArray mounts = "22 1 0:20 / / rw - overlay overlay rw\n30 22 8:1 /volume1/docker/quillbinder/data /data rw,relatime - ext4 /dev/md1 rw\n31 22 8:1 /a\\040b /my\\040data rw - ext4 /dev/md1 rw\n";
    check(NasServer::isMounted(QStringLiteral("/data"), mounts) && NasServer::isMounted(QStringLiteral("/my data"), mounts) && !NasServer::isMounted(QStringLiteral("/backups"), mounts)
              && !NasServer::isMounted(QStringLiteral("/data/x"), mounts), QStringLiteral("a folder of the container that is not one of the NAS is recognized"));
    check(NasServer::cleanName(QString()) == QLatin1String("Quillbinder Server") && NasServer::cleanName(QStringLiteral(" My\nNAS ")) == QLatin1String("My NAS")
              && NasServer::cleanName(QString(100, QLatin1Char('x'))).size() == 60, QStringLiteral("the server's name is one that a device takes"));
}

// a lock that a crash left behind names the process id and host of the server itself, as in a container
static void testOldLocks(const QString &tmp)
{
    std::printf("== a lock file of a crashed container\n");
    Dev d(tmp, QStringLiteral("LockDevice"));
    NasServer::Config c;
    c.data = tmp + QStringLiteral("/data");
    c.backups = tmp + QStringLiteral("/backups");
    c.address = QHostAddress::LocalHost;
    c.port = 0;
    c.discovery = false;
    QDir().mkpath(c.backups);
    const Made m = makeProject(tmp + QStringLiteral("/p"), QStringLiteral("Locked"));
    QString uuid, err;
    {
        NasServer s(c);
        check(s.start(&err), QStringLiteral("the server runs in this process"), err);
        QObject::connect(s.service(), &Service::pairingCodeReady, &s, [&] { s.answerCode(s.pairCode(), true); });
        s.letDeviceIn();
        d.svc->pairWith(QStringLiteral("127.0.0.1"), s.service()->port());
        waitFor([&] { return !d.code.isEmpty(); });
        d.svc->confirmPairing(true);
        waitFor([&] { return d.answered; });
        PutOnServer put(d.svc.get());
        bool ok = false, over = false;
        QObject::connect(&put, &PutOnServer::finished, &put, [&](bool o, const QString &) {
            ok = o;
            over = true;
        });
        put.start(m.folder, d.serverId(), &err);
        uuid = put.uuid();
        waitFor([&] { return over; }, 40000);
        check(ok && s.service()->isHosting(uuid), QStringLiteral("... and hosts a project that was put on it"), err);
        NasServer second(c);
        QString why;
        check(!second.start(&why) && why.contains(QLatin1String("Another Quillbinder Server")), QStringLiteral("a second server for the same folder does not start"), why);
    }
    // what a container that was killed leaves: the lock file of a process with the very id, name and host the next one has
    const QString lockFile = c.data + QStringLiteral("/livesync/host-") + uuid + QStringLiteral(".lock");
    {
        QLockFile l(lockFile);
        l.setStaleLockTime(0);
        l.tryLock(0);
        const QByteArray content = readAll(lockFile);
        l.unlock();
        QFile f(lockFile);
        check(!content.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(content) == content.size(), QStringLiteral("(the lock file of a killed server lies in its folder)"));
    }
    {
        Registry reg(c.data + QStringLiteral("/livesync"));
        check(!reg.lockHost(uuid), QStringLiteral("(alone, the service takes that lock for held)"));
    }
    {
        NasServer s(c);
        check(s.start(&err) && waitFor([&] { return s.service()->isHosting(uuid); }, 5000), QStringLiteral("the next start hosts the project all the same"), err);
    }
    // a key that is gone
    QFile::rename(c.data + QStringLiteral("/keys/device.key"), c.data + QStringLiteral("/keys/away"));
    {
        NasServer s(c);
        const bool started = s.start(&err);
        check(!started && err.contains(QLatin1String("device.key")) && !QFile::exists(c.data + QStringLiteral("/keys/device.key")), QStringLiteral("without its key the server does not start, and makes no new one by itself"), err);
    }
    QFile::rename(c.data + QStringLiteral("/keys/away"), c.data + QStringLiteral("/keys/device.key"));
}

// ================================================================ the program

static void testServer(const QString &tmp)
{
    std::printf("== the start with two empty folders\n");
    const QString password = QStringLiteral("seagull & 7 lamps");
    Server s(tmp + QStringLiteral("/nas"));
    check(s.start(), QStringLiteral("the server starts with empty folders, without a screen and without a question"), s.log);
    if (!s.proc || s.proc->state() != QProcess::Running)
        return;
    const QString made = s.madePassword();
    check(!made.isEmpty(), QStringLiteral("its log shows the password it made for the setup page"), s.log);
    const auto mine = [](const QString &p) { return (QFile::permissions(p) & (QFile::ReadGroup | QFile::ReadOther)) == 0; };
    check(QFile::exists(s.data + QStringLiteral("/keys/device.key")) && mine(s.data + QStringLiteral("/keys/device.key")) && mine(s.data + QStringLiteral("/keys")) && mine(s.data + QStringLiteral("/livesync")) && mine(s.data + QStringLiteral("/projects")),
          QStringLiteral("its key is in a file that only its user may read, and so are the projects"));
    check(s.health() == 0, QStringLiteral("the container's health check says that it works"));
    check(s.stop() >= 0 && s.proc->exitCode() == 0 && s.proc->exitStatus() == QProcess::NormalExit, QStringLiteral("it ends when it is asked to"), s.log);
    check(s.health() == 1, QStringLiteral("... and the health check says when it does not run"));
    if (imageName().isEmpty()) {
        Server c(tmp + QStringLiteral("/container"));
        c.env = {{QStringLiteral("QUILLBINDER_CONTAINER"), QStringLiteral("1")}};
        check(!c.start() && c.proc->exitCode() == 1 && c.log.contains(QLatin1String("volumes:")) && c.log.contains(QStringLiteral("Der Ordner")),
              QStringLiteral("in a container without the folders of the NAS it does not start, and says why in both languages"), c.log);
    }

    std::printf("== the setup page\n");
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), password}};
    check(s.start() && s.madePassword().isEmpty() && !s.log.contains(password), QStringLiteral("with a password in the settings the log shows none"), s.log);
    Browser b;
    b.port = s.page;
    const WebAnswer front = b.get("/");
    check(front.status == 200 && front.text().contains(QLatin1String("type=\"password\"")) && !front.text().contains(QLatin1String("NAS &lt;1&gt;")) && !front.text().contains(QLatin1String("id=\"live\"")),
          QStringLiteral("before the login the page shows nothing but the login"), front.text());
    check(front.header("Content-Security-Policy").contains("default-src 'none'") && front.header("X-Frame-Options") == "DENY" && front.header("Cache-Control") == "no-store"
              && front.header("X-Content-Type-Options") == "nosniff" && front.header("Referrer-Policy") == "same-origin", QStringLiteral("its headers forbid foreign content, frames and copies"), QString::fromLatin1(front.head));
    b.language = "de-DE,de;q=0.9";
    check(b.get("/").text().contains(QLatin1String("Anmelden")) && b.get("/").text().contains(QLatin1String("<html lang=\"de\">")), QStringLiteral("a German browser gets it in German"));
    b.language = "en";
    check(b.get("/live").status == 403 && b.get("/keys/device.key").status == 404 && b.get("/page.css").status == 200 && b.get("/page.js").status == 200 && b.get("/icon.svg").status == 200,
          QStringLiteral("nothing else is given out without a login"));
    check(raw(s.page, "GET / HTTP/1.1\r\nHost: evil.example.com\r\n\r\n").status == 403, QStringLiteral("a foreign name in the address is refused"));
    {
        Browser w;
        w.port = s.page;
        w.from = "127.0.0.9"; // (another computer)
        int wrong = 0;
        for (int i = 0; i < 5; ++i)
            wrong += w.post("/login", {{QStringLiteral("password"), QStringLiteral("guess %1").arg(i)}}).status == 403;
        const WebAnswer sixth = w.post("/login", {{QStringLiteral("password"), password}});
        check(wrong == 5 && sixth.status == 429 && sixth.header("Retry-After").toInt() > 200 && sixth.header("Set-Cookie").isEmpty(),
              QStringLiteral("five wrong passwords, then even the right one has to wait"), QString::fromUtf8(sixth.head));
    }
    check(b.post("/login", {{QStringLiteral("password"), password}}, "Origin: http://evil.example.com\r\n").status == 403, QStringLiteral("a login form of another site is refused"));
    check(b.login(password), QStringLiteral("the right password opens the page (from another address than the one that waits)"));
    {
        const WebAnswer again = b.post("/login", {{QStringLiteral("password"), password}});
        check(again.header("Set-Cookie").contains("HttpOnly") && again.header("Set-Cookie").contains("SameSite=Strict") && again.header("Location") == "/", QStringLiteral("the login is a cookie that no script and no other site gets; nothing of it is in the address"));
    }
    QString page = b.get("/").text();
    check(page.contains(QLatin1String("NAS &lt;1&gt;")) && page.contains(QLatin1String("No device was let in yet")) && page.contains(QLatin1String("There is no project here yet")) && page.contains(QLatin1String("free of")),
          QStringLiteral("it shows the server's name (written safely), its devices, projects and free space"), page);
    const QString token = b.token();
    check(b.post("/pair", {}).status == 403 && b.post("/pair", {{QStringLiteral("token"), QString(64, QLatin1Char('0'))}}).status == 403
              && b.post("/pair", {{QStringLiteral("token"), token}}, "Origin: http://evil.example.com\r\n").status == 403
              && b.post("/pair", {{QStringLiteral("token"), token}}, "Origin: http://" + b.host() + "\r\nSec-Fetch-Site: cross-site\r\n").status == 403
              && b.post("/pair", {{QStringLiteral("token"), token}}, "").status == 403 && !b.live().contains(QLatin1String("/pair/stop")),
          QStringLiteral("a button's form without its token, or sent by another site, does nothing"));
    {
        Browser stranger;
        stranger.port = s.page;
        check(stranger.post("/pair", {{QStringLiteral("token"), token}}).status == 303 && !b.live().contains(QLatin1String("/pair/stop")), QStringLiteral("... nor one without the login"));
    }

    std::printf("== letting devices in\n");
    Dev laptop(tmp, QStringLiteral("Laptop")), desk(tmp, QStringLiteral("Desk")), other(tmp, QStringLiteral("Other"));
    laptop.svc->pairWith(QStringLiteral("127.0.0.1"), s.port);
    check(waitFor([&] { return laptop.answered; }) && !laptop.paired && laptop.code.isEmpty(), QStringLiteral("a device cannot pair while the page's button was not pressed"));
    QString problem;
    check(letIn(b, s, laptop, &problem), QStringLiteral("the page's button lets a device in: both show the same six digits"), problem + s.log);
    check(waitFor([&] { return b.live().contains(QLatin1String("\"Laptop\" was let in")) || b.live().contains(QLatin1String("&quot;Laptop&quot; was let in")); }, 3000)
              && b.live().contains(QLatin1String("<h3>Laptop</h3>")), QStringLiteral("the page says so and lists it"), b.live());
    check(!laptop.serverId().isEmpty() && laptop.svc->statusModel()->devices().value(0).server, QStringLiteral("the device knows from the pairing that it is a server"));
    // the digits differ
    other.code.clear();
    other.answered = false;
    b.press("/pair");
    other.svc->pairWith(QStringLiteral("127.0.0.1"), s.port);
    waitFor([&] { return !other.code.isEmpty() && b.live().contains(QLatin1String("id=\"code\"")); });
    b.press("/pair/yes", {{QStringLiteral("code"), QStringLiteral("000 000")}});
    check(b.live().contains(QLatin1String("/pair/yes")), QStringLiteral("an answer for other digits than the ones that count is not taken"));
    b.press("/pair/no", {{QStringLiteral("code"), other.code}});
    waitFor([&] { return other.answered; });
    check(!other.paired && waitFor([&] { return b.live().contains(QLatin1String("the digits differed")); }, 3000) && other.svc->peers()->peers().isEmpty() && !b.live().contains(QLatin1String("<h3>Other</h3>")),
          QStringLiteral("\"They Do Not Match\" lets nobody in"));

    std::printf("== Put on the Server\n");
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Harbor & Sea"));
    PutOnServer put(laptop.svc.get());
    QList<int> steps;
    bool over = false, done = false;
    QObject::connect(&put, &PutOnServer::progress, &put, [&](PutOnServer::Step x) { steps << int(x); });
    QObject::connect(&put, &PutOnServer::finished, &put, [&](bool ok, const QString &code) {
        over = true;
        done = ok;
        problem = code;
    });
    check(PutOnServer::refusal(*laptop.svc, m.folder, laptop.serverId()) == PutOnServer::Refusal::None && put.start(m.folder, laptop.serverId(), &problem),
          QStringLiteral("a project that was not shared yet can be put on the server"), problem);
    const QString uuid = put.uuid();
    check(waitFor([&] { return over; }, 40000) && done, QStringLiteral("the server takes it without a click on its page, copies it and hosts it"), problem + QLatin1Char('\n') + s.log);
    check(steps.value(0, -1) == 0 && steps.contains(2), QStringLiteral("... step by step"));
    const QString copy = s.copyOf(uuid);
    check(!copy.isEmpty() && waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 10000) && folderHas(copy, QStringLiteral("lighthouse keeper")), QStringLiteral("its copy has the same files as the writer's folder"), copy);
    check(laptop.svc->authority(uuid)->host() == laptop.serverId() && laptop.svc->authority(uuid)->membership().priorityIndex(laptop.serverId()) == 0,
          QStringLiteral("it stands first in the order of the devices that host"));
    check(PutOnServer::refusal(*laptop.svc, m.folder, laptop.serverId()) == PutOnServer::Refusal::OnServer, QStringLiteral("a second time there is nothing to do"));
    page = b.live();
    check(waitFor([&] { return b.live().contains(QLatin1String("This server hosts it")); }, 3000) && page.contains(QLatin1String("Harbor &amp; Sea")) && !page.contains(QLatin1String("lighthouse")) && !page.contains(QLatin1String("Chapter One")),
          QStringLiteral("the page lists the project with its state, and nothing of its text"), page);

    std::printf("== the device took the server off its list, and the server still knows it\n");
    {
        const QString id = laptop.serverId();
        auto together = [&] {
            const ClientSession *c = laptop.svc->clientSession(uuid);
            return c && c->state() == ClientSession::State::Ready && c->replicaReady() && laptop.svc->authority(uuid)->host() == id;
        };
        check(waitFor(together, 20000), QStringLiteral("(the device works on the server's project)"));
        laptop.svc->removeDevice(id);
        check(laptop.svc->peers()->peers().isEmpty() && b.live().count(QLatin1String("<h3>Laptop</h3>")) == 1, QStringLiteral("(removed on the device only)"));
        check(letIn(b, s, laptop, &problem) && laptop.serverId() == id && b.live().count(QLatin1String("<h3>Laptop</h3>")) == 1,
              QStringLiteral("the page's button lets it in again, and it is listed once"), problem);
        check(waitFor(together, 30000), QStringLiteral("... and its project is connected to the server again"));
    }

    std::printf("== edits, a second device\n");
    Win w;
    check(w.open(*laptop.svc, m.folder), QStringLiteral("the writer's window goes on with the project"), w.error);
    check(w.project && w.write(m.ch1, QStringLiteral("The tide came in at six.")) && waitFor([&] { return folderHas(copy, QStringLiteral("The tide came in at six.")); }), QStringLiteral("an edit arrives on the server"));
    check(letIn(b, s, desk, &problem), QStringLiteral("a second device is let in"), problem);
    desk.svc->fetchRemoteProjects();
    check(waitFor([&] {
        for (const Service::RemoteProject &r : desk.svc->remoteProjects())
            if (r.uuid == uuid)
                return true;
        return false;
    }), QStringLiteral("it may join the project at once, without another step"));
    QString deskFolder;
    for (const Service::RemoteProject &r : desk.svc->remoteProjects())
        if (r.uuid == uuid)
            deskFolder = desk.svc->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &problem);
    check(!deskFolder.isEmpty() && waitFor([&] { return folderHas(deskFolder, QStringLiteral("The tide came in at six.")); }, 20000), QStringLiteral("... and gets the writer's last words"), problem);

    std::printf("== a crash and a stop\n");
    s.killIt();
    check(folderHas(copy, QStringLiteral("The tide came in at six.")), QStringLiteral("after kill -9 the edit is on the server's disk"));
    check(s.start(), QStringLiteral("the server starts again by itself"), s.log);
    b.cookie.clear();
    check(b.login(password), QStringLiteral("(a login ends with the server)"));
    // while the server was away one of the two devices may have been given the lead; it comes back or stays with the server
    check(waitFor([&] { return b.live().contains(QLatin1String("This server hosts it")) || b.live().contains(QLatin1String("The copy here is up to date")); }, 40000), QStringLiteral("... has the project again"), b.live());
    check(waitFor([&] { return !w.client->readOnly(); }, 40000) && w.write(m.ch2, QStringLiteral("After the crash.")) && waitFor([&] { return folderHas(copy, QStringLiteral("After the crash.")); }, 20000) && folderHas(copy, QStringLiteral("The tide came in at six.")),
          QStringLiteral("... and edits go on arriving, none is lost"));
    check(waitFor([&] { return b.live().contains(QLatin1String("This server hosts it. Connected devices: 2")); }, 90000), QStringLiteral("it hosts the project again, with both devices"), b.live());
    // a backup by the page's button
    b.press("/project/backup", {{QStringLiteral("project"), uuid}});
    const auto zips = [&] {
        int n = 0;
        QDirIterator it(s.backups, {QStringLiteral("*.zip")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            ++n;
        }
        return n;
    };
    check(waitFor([&] { return zips() == 1; }, 30000) && waitFor([&] { return b.live().contains(QLatin1String("Last backup: 2")); }, 5000), QStringLiteral("\"Back Up Now\" puts a backup into the backup folder, and the page says when"), b.live());
    // docker stop
    const qint64 took = s.stop();
    std::printf("      the stop took %lld ms\n", static_cast<long long>(took));
    check(took >= 0 && took < 10000 && s.proc->exitCode() == 0, QStringLiteral("SIGTERM: it ends in less than ten seconds"), QString::number(took) + s.log);
    check(waitFor([&] { return laptop.svc->isHosting(uuid) || desk.svc->isHosting(uuid); }, 5000), QStringLiteral("... and a device that was there hosts the project from then on"));
    check(waitFor([&] { return !w.client->readOnly(); }, 20000) && w.write(m.ch2, QStringLiteral("Written while the server was off.")), QStringLiteral("the writer goes on"));
    waitFor([&] { return folderHas(m.folder, QStringLiteral("Written while the server was off.")) && folderHas(deskFolder, QStringLiteral("Written while the server was off.")); }, 10000);
    check(s.start() && waitFor([&] { return folderHas(copy, QStringLiteral("Written while the server was off.")); }, 40000), QStringLiteral("when the server is back it gets what was written meanwhile"), s.log);
    b.cookie.clear();
    b.login(password);
    check(waitFor([&] { return b.live().contains(QLatin1String("This server hosts it. Connected devices: 2")); }, 100000), QStringLiteral("... and hosts again a while later"), b.live());

    std::printf("== the last buttons of the page\n");
    const QString before = b.token();
    check(waitFor([&] { return b.live().contains(QStringLiteral("<option value=\"%1\">Laptop</option>").arg(laptop.id->deviceId())); }), QStringLiteral("the page offers the devices with a complete copy as hosts"), b.live());
    b.press("/project/host", {{QStringLiteral("project"), uuid}, {QStringLiteral("device"), laptop.id->deviceId()}});
    check(waitFor([&] { return laptop.svc->isHosting(uuid); }, 20000) && laptop.svc->authority(uuid)->membership().priorityIndex(laptop.id->deviceId()) == 0,
          QStringLiteral("\"Transfer Hosting\" gives the project to a device, which then stands first"));
    // (time for a few turns: the test's device answers at 127.0.0.1 alone, and the server knocks at every address the device names)
    check(waitFor([&] { return b.live().contains(QLatin1String("The copy here is up to date")); }, 60000), QStringLiteral("... and the server keeps a copy that follows"), b.live());
    // off the server, as the manual says it: hosting to a device, there the server's access to "None"
    laptop.svc->setAccess(uuid, laptop.serverId(), Role::None);
    check(waitFor([&] { return b.live().contains(QLatin1String("There is no project here yet")); }, 25000) && b.live().contains(QLatin1String("was taken off the server")), QStringLiteral("without access the project leaves the server's page"), b.live());
    laptop.svc->fetchRemoteProjects(); // (the server looks at once what it is offered)
    pause(3000);
    check(b.live().contains(QLatin1String("There is no project here yet")) && folderHas(copy, QStringLiteral("Written while the server was off.")), QStringLiteral("... the server does not take it back, and its last copy stays in the data folder"), b.live() + s.log);
    check(waitFor([&] { return !w.client->readOnly(); }, 20000) && w.write(m.ch1, QStringLiteral("At home again.")) && waitFor([&] { return folderHas(deskFolder, QStringLiteral("At home again.")); }, 30000), QStringLiteral("the devices go on with it between themselves"));
    pause(61000); // (a device takes only so many new connections a minute from one address, and here all three devices have the same one)
    over = done = false;
    problem.clear();
    s.readLog();
    QStringList way; // (what the command said, and when)
    QElapsedTimer since;
    since.start();
    QObject::connect(&put, &PutOnServer::progress, &put, [&](PutOnServer::Step x) { way << QStringLiteral("step %1 after %2 ms").arg(int(x)).arg(since.elapsed()); });
    QObject::connect(laptop.svc.get(), &Service::notice, &put, [&](const QString &n) { way << QStringLiteral("%1 ms: %2").arg(since.elapsed()).arg(n); });
    check(PutOnServer::refusal(*laptop.svc, m.folder, laptop.serverId()) == PutOnServer::Refusal::None && put.start(m.folder, laptop.serverId(), &problem) && waitFor([&] { return over; }, 60000) && done,
          QStringLiteral("it can be put on the server again"), way.join(QStringLiteral("; ")) + QStringLiteral("; ") + problem + QLatin1Char('\n') + s.log);
    check(since.elapsed() < 30000, QStringLiteral("... as fast as the first time"), way.join(QStringLiteral("; ")));
    std::printf("      %s; over after %lld ms\n", qPrintable(way.join(QStringLiteral("; "))), static_cast<long long>(since.elapsed()));
    check(waitFor([&] { return folderHas(s.data + QStringLiteral("/projects/") + uuid, QStringLiteral("At home again.")); }, 20000), QStringLiteral("... with what was written meanwhile"));
    b.press("/device/remove", {{QStringLiteral("device"), desk.id->deviceId()}});
    check(!b.live().contains(QLatin1String("<h3>Desk</h3>")) && b.live().contains(QLatin1String("<h3>Laptop</h3>")), QStringLiteral("a removed device is gone from the list"));
    b.press("/logout");
    check(b.get("/live").status == 403 && b.post("/pair", {{QStringLiteral("token"), before}}).status == 303 && b.get("/").text().contains(QLatin1String("type=\"password\"")), QStringLiteral("after \"Log Out\" the old cookie opens nothing"));
    check(s.stop() >= 0, QStringLiteral("(the server ends)"));
}

// a full disk: tests/faultshim.cpp lets every write below the data folder fail, as a full NAS does
static void testFullDisk(const QString &tmp)
{
    std::printf("== a full NAS\n");
    Server s(tmp + QStringLiteral("/nas"));
    const QString arm = tmp + QStringLiteral("/full");
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("a full house")}, {QStringLiteral("LD_PRELOAD"), QStringLiteral(QB_FAULT_SHIM)}, {QStringLiteral("QB_SHIM_DIR"), s.data},
             {QStringLiteral("QB_SHIM_MODE"), QStringLiteral("write")}, {QStringLiteral("QB_SHIM_ARM"), arm}};
    Browser b;
    b.port = s.page;
    b.language = "de"; // (the messages are in the language of whoever looks at the page)
    Dev d(tmp, QStringLiteral("Writer"));
    QString problem;
    check(s.start() && b.login(QStringLiteral("a full house")) && letIn(b, s, d, &problem), QStringLiteral("a server and a device"), problem + s.log);
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Full"));
    PutOnServer put(d.svc.get());
    bool over = false, done = false;
    QObject::connect(&put, &PutOnServer::finished, &put, [&](bool ok, const QString &) {
        over = true;
        done = ok;
    });
    put.start(m.folder, d.serverId(), &problem);
    check(waitFor([&] { return over; }, 40000) && done, QStringLiteral("a project is on the server"), problem + s.log);
    const QString uuid = put.uuid(), copy = s.copyOf(uuid);
    Win w;
    check(w.open(*d.svc, m.folder) && w.write(m.ch1, QStringLiteral("Before the disk was full.")) && waitFor([&] { return folderHas(copy, QStringLiteral("Before the disk was full.")); }), QStringLiteral("edits arrive"));
    check(QFile(arm).open(QIODevice::WriteOnly), QStringLiteral("(the disk is full now)"));
    const QString kept = QStringLiteral("Written while the NAS was full.");
    check(w.write(m.ch1, kept), QStringLiteral("the writer goes on writing while the NAS is full"));
    pause(30000); // (long enough for every try that is counted: the change may not end as a recovery draft)
    check(!folderHas(copy, kept) && folderHas(copy, QStringLiteral("Before the disk was full.")), QStringLiteral("the server does not take the change, and its copy stays whole"));
    check(waitFor([&] { return b.live().contains(QLatin1String("auf dem NAS kein Platz mehr ist")); }, 5000), QStringLiteral("... and says so on its page"), b.live());
    check(w.project->docs()->text(m.ch1)->toPlainText() == kept, QStringLiteral("the text is still in the writer's window"));
    const ProjectStatus waits = d.svc->statusModel()->project(uuid);
    // (after three refusals the device goes on by itself: the change is in its own copy then, and still counts as not sent)
    check((waits.pendingChanges > 0 || folderHas(m.folder, kept)) && !waits.everythingSent && waits.state != ShareState::UpToDate && waits.draftCount == 0,
          QStringLiteral("... and the device keeps the change, to send it again"),
          QStringLiteral("pending %1, drafts %2, state %3").arg(waits.pendingChanges).arg(waits.draftCount).arg(int(waits.state)));
    check(s.proc->state() == QProcess::Running, QStringLiteral("the server goes on running"));
    if (const int hold = qEnvironmentVariableIntValue("QB_V0111N_HOLD"); hold > 0) { // (seconds: a look at the page in a real browser)
        std::printf("the page: http://127.0.0.1:%d password: a full house\n", int(s.page));
        std::fflush(stdout);
        pause(hold * 1000);
    }
    QFile::remove(arm);
    check(waitFor([&] { return folderHas(copy, kept); }, 60000), QStringLiteral("when there is space again the change arrives by itself"), b.live() + s.log);
    check(waitFor([&] { return stateOf(copy) == stateOf(m.folder); }, 15000), QStringLiteral("... and both sides have the same files"));
    check(waitFor([&] { return b.live().contains(QStringLiteral("Der Server nimmt Änderungen an „Full“ wieder an.")); }, 5000), QStringLiteral("... and the page says that it takes changes again"), b.live());
    s.stop();
}

// More projects than a device takes new connections a minute (10): every project has a connection of its own, and after a restart of the
// server they all come at once.
static void testMany(const QString &tmp)
{
    std::printf("== many projects\n");
    const int count = 14;
    Server s(tmp + QStringLiteral("/nas"));
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("nobody knows")}};
    Browser b;
    b.port = s.page;
    Dev d(tmp, QStringLiteral("Writer")), e(tmp, QStringLiteral("Reader"));
    QString err;
    check(s.start() && b.login(QStringLiteral("nobody knows")) && letIn(b, s, d, &err) && letIn(b, s, e, &err), QStringLiteral("a server and two devices"), err + s.log);
    QStringList uuids;
    for (int i = 0; i < count; ++i) {
        const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Book %1").arg(i + 1));
        uuids << d.svc->shareProject(m.folder, &err);
        d.svc->setAccess(uuids.last(), d.serverId(), Role::Editor);
        d.svc->setPriority(uuids.last(), {d.serverId()});
    }
    d.svc->fetchRemoteProjects();
    const auto hosted = [&](int devices) {
        const QString all = b.live();
        return int(all.count(QStringLiteral("This server hosts it. Connected devices: %1").arg(devices)));
    };
    QElapsedTimer t;
    t.start();
    const bool all = waitFor([&] { return hosted(1) == count; }, 150000);
    check(all, QStringLiteral("the server takes %1 projects at once and hosts them").arg(count), QStringLiteral("%1 of them").arg(hosted(1)));
    std::printf("      after %lld s\n", static_cast<long long>(t.elapsed() / 1000));
    // the second device joins them all
    e.svc->fetchRemoteProjects();
    waitFor([&] { return e.svc->remoteProjects().size() == count; }, 60000);
    const QList<Service::RemoteProject> offered = e.svc->remoteProjects();
    for (const Service::RemoteProject &r : offered)
        e.svc->joinProject(r.hostDeviceId, r.uuid, r.title, r.address, r.port, &err);
    t.restart();
    check(offered.size() == count && waitFor([&] { return hosted(2) == count; }, 150000), QStringLiteral("a second device joins all of them"), QStringLiteral("%1 of them, %2 offered").arg(hosted(2)).arg(offered.size()));
    std::printf("      after %lld s\n", static_cast<long long>(t.elapsed() / 1000));
    s.killIt();
    check(s.start(), QStringLiteral("the server is killed and starts again"), s.log);
    b.cookie.clear();
    b.login(QStringLiteral("nobody knows"));
    t.restart();
    check(waitFor([&] { return hosted(2) == count; }, 200000), QStringLiteral("every project is hosted again, with both devices"), QStringLiteral("%1 of them").arg(hosted(2)) + b.live());
    std::printf("      after %lld s\n", static_cast<long long>(t.elapsed() / 1000));
    pause(7000); // (every three seconds the devices tell whether their copies are complete; only such a one is handed a project)
    const qint64 took = s.stop();
    std::printf("      the stop took %lld ms\n", static_cast<long long>(took));
    int led = 0;
    waitFor([&] {
        led = 0;
        for (const QString &u : std::as_const(uuids))
            led += d.svc->isHosting(u) || e.svc->isHosting(u);
        return led == count;
    }, 5000);
    check(took >= 0 && took < 10000 && led == count, QStringLiteral("the stop hands all of them over in time"), QStringLiteral("%1 ms, %2 of them").arg(took).arg(led));
}

static void testEncrypted(const QString &tmp)
{
    std::printf("== an encrypted project\n");
    if (!crypto::available()) {
        check(true, QStringLiteral("(this build has no encryption)"));
        return;
    }
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const QByteArray wp = "correct horse battery staple again", rp = "the recovery words are kept on paper";
    const QString writer = ring.createKey(QStringLiteral("Test Writer"), wp), recovery = ring.createKey(QStringLiteral("Test Recovery"), rp);
    ring.removeKey(recovery, true);
    ring.unlock(writer, wp);
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{writer, recovery});
    const Made m = makeProject(tmp + QStringLiteral("/mine"), QStringLiteral("Secret"));
    QString err;
    check(crypto::encryptFolder(m.folder, crypto::Recipients{writer, recovery}, {}, &err), QStringLiteral("a project is encrypted"), err);
    Server s(tmp + QStringLiteral("/nas"));
    s.env = {{QStringLiteral("QUILLBINDER_PASSWORD"), QStringLiteral("nobody knows")}};
    Browser b;
    b.port = s.page;
    Dev d(tmp, QStringLiteral("Keeper"));
    check(s.start() && b.login(QStringLiteral("nobody knows")) && letIn(b, s, d, &err), QStringLiteral("a server and a device"), err + s.log);
    const PutOnServer::Refusal r = PutOnServer::refusal(*d.svc, m.folder, d.serverId());
    PutOnServer put(d.svc.get());
    QString why;
    check(r == PutOnServer::Refusal::Encrypted && !put.start(m.folder, d.serverId(), &why) && why.contains(QLatin1String("encrypted")) && d.svc->projectUuids().isEmpty(),
          QStringLiteral("it is not put on the server; the reason is said plainly and nothing was changed"), why);
    // given to the server all the same, over the list of the project's devices
    const QString uuid = d.svc->shareProject(m.folder, &err);
    d.svc->setAccess(uuid, d.serverId(), Role::Editor);
    d.svc->fetchRemoteProjects();
    check(waitFor([&] { return b.live().contains(QLatin1String("is encrypted. It stays there")); }, 30000), QStringLiteral("a server that is offered one says so on its page"), b.live());
    check(s.copyOf(uuid).isEmpty() && d.svc->isHosting(uuid), QStringLiteral("... and takes nothing of it"));
    s.stop();
}

// ================================================================ the command in the program

static void testCommand(const QString &tmp)
{
    using namespace qb::livesync;
    std::printf("== the command and its window\n");
    FakeLiveSyncControl fake;
    setLiveSyncControl(&fake);
    QString err;
    auto project = Project::create(tmp, QStringLiteral("My Novel"), &err);
    QMainWindow win;
    LiveSyncUi ui(&win);
    win.show();
    ui.setProject(project.get());
    QAction *act = nullptr;
    for (QAction *a : ui.menu()->actions())
        if (a->objectName() == QLatin1String("lsPutOnServer"))
            act = a;
    check(act && act->text().contains(QLatin1String("Put on the Server")), QStringLiteral("the Live Sync menu has the command"));
    if (!act)
        return;
    const auto now = [&] {
        emit fake.enabledChanged();
        return act->isEnabled();
    };
    fake.on = false;
    fake.serverList = {{QStringLiteral("s1"), QStringLiteral("NAS")}};
    check(!now(), QStringLiteral("it is off while Live Sync is off"));
    fake.on = true;
    check(now(), QStringLiteral("it is on with a paired server"));
    fake.serverList.clear();
    check(!now(), QStringLiteral("... off without one"));
    fake.serverList = {{QStringLiteral("s1"), QStringLiteral("NAS")}, {QStringLiteral("s2"), QStringLiteral("Office")}};
    ProjectStatus st;
    st.valid = true;
    st.uuid = QStringLiteral("u1");
    st.folder = project->folderPath();
    st.role = ShareRole::Editor;
    fake.status.setProject(st);
    check(!now(), QStringLiteral("... off for a project that another device hosts"));
    st.role = ShareRole::Host;
    fake.status.setProject(st);
    check(now(), QStringLiteral("... on for one that this device hosts"));
    ui.setProject(nullptr);
    check(!now(), QStringLiteral("... off without a project"));
    ui.setProject(project.get());
    now();
    act->trigger();
    auto *d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
    check(d && d->isVisible() && !d->isModal(), QStringLiteral("it opens a window that does not block the program"));
    if (!d)
        return;
    auto *box = d->findChild<QComboBox *>(QStringLiteral("putServer"));
    auto *button = d->findChild<QPushButton *>(QStringLiteral("putButton"));
    auto *state = d->findChild<QLabel *>(QStringLiteral("putState"));
    auto *bar = d->findChild<QProgressBar *>(QStringLiteral("putProgress"));
    const auto shot = [&](const QString &name) {
        d->adjustSize();
        pause(80);
        d->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
    };
    check(box->count() == 2 && box->isEnabled() && button->isEnabled() && !bar->isVisible(), QStringLiteral("with two servers the writer picks one"));
    shot(QStringLiteral("v0111n-put-1"));
    box->setCurrentIndex(1);
    button->click();
    check(fake.calls.last() == QStringLiteral("putonserver:%1:s2").arg(project->folderPath()), QStringLiteral("the button puts the project on that server"), fake.calls.join(QLatin1Char('\n')));
    fake.putting = QStringLiteral("u1");
    fake.putStep = 1;
    emit fake.putOnServerStep(1);
    check(!button->isEnabled() && !box->isEnabled() && bar->isVisible() && state->text().contains(QLatin1String("copying")), QStringLiteral("the window shows how far it is"), state->text());
    shot(QStringLiteral("v0111n-put-2"));
    fake.putting.clear();
    emit fake.putOnServerFinished(true, QStringLiteral("Done."));
    check(!bar->isVisible() && state->text() == QLatin1String("Done.") && !button->isEnabled(), QStringLiteral("... and that it is done"));
    d->close();
    pause(50);
    // an encrypted project: the real sentence
    fake.serverRefusal = PutOnServer::refusalText(PutOnServer::Refusal::Encrypted);
    act->trigger();
    d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
    button = d->findChild<QPushButton *>(QStringLiteral("putButton"));
    state = d->findChild<QLabel *>(QStringLiteral("putState"));
    check(state->isVisible() && state->text().contains(QLatin1String("encrypted")) && !button->isEnabled(), QStringLiteral("for an encrypted project it says why not, and the button is off"));
    shot(QStringLiteral("v0111n-put-3"));
    d->close();
    pause(50);
    QTranslator german;
    if (german.load(QStringLiteral(":/translations/quillbinder_de.qm"))) {
        qApp->installTranslator(&german);
        QStringList english;
        for (int i = 1; i <= int(PutOnServer::Refusal::OnServer); ++i)
            if (const QString t = PutOnServer::refusalText(PutOnServer::Refusal(i)); !t.contains(QStringLiteral("erver")) || t.contains(QLatin1String("The ")) || t.contains(QLatin1String("This ")))
                if (i != int(PutOnServer::Refusal::NotRunning) && i != int(PutOnServer::Refusal::NotHost))
                    english << t;
        check(english.isEmpty(), QStringLiteral("the sentences are there in German"), english.join(QLatin1Char('\n')));
        fake.serverRefusal = PutOnServer::refusalText(PutOnServer::Refusal::Encrypted);
        showPutOnServerDialog(&win, project->folderPath(), project->title());
        d = win.findChild<PutOnServerDialog *>(QStringLiteral("putOnServerDialog"));
        check(d->windowTitle() == QStringLiteral("Auf den Server legen"), QStringLiteral("the window is in German"), d->windowTitle());
        shot(QStringLiteral("v0111n-put-de"));
        d->close();
        qApp->removeTranslator(&german);
    }
    pause(50);
    setLiveSyncControl(nullptr);
}

// every text of the page, of the server's messages, of the command and its window has its German
static void testGerman()
{
    std::printf("== the German texts\n");
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR);
    QTranslator program, server;
    check(program.load(QStringLiteral(":/translations/quillbinder_de.qm")) && server.load(src + QStringLiteral("/nas-server/translations/server_de.qm")), QStringLiteral("the two files are there"));
    static const QRegularExpression call(QStringLiteral("\\b(?:tr|QT_TR_NOOP)\\(((?:\\s*\"(?:[^\"\\\\]|\\\\.)*\")+)")), piece(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    for (const auto &[file, context, t] : {std::tuple{"nas-server/src/SetupPage.cpp", "qbns::SetupPage", &server}, {"nas-server/src/NasServer.cpp", "qbns::NasServer", &server},
                                           {"src/core/collab/PutOnServer.cpp", "qb::collab::PutOnServer", &program}, {"src/ui/PutOnServerDialog.cpp", "qb::livesync::PutOnServerDialog", &program}}) {
        const QString code = QString::fromUtf8(readAll(src + QLatin1Char('/') + QLatin1String(file)));
        int n = 0;
        QStringList missing;
        for (auto it = call.globalMatch(code); it.hasNext();) {
            QString text;
            for (auto p = piece.globalMatch(it.next().captured(1)); p.hasNext();)
                text += p.next().captured(1);
            text.replace(QLatin1String("\\\""), QLatin1String("\""));
            ++n;
            if (t->translate(context, text.toUtf8().constData()).isEmpty())
                missing << text;
        }
        check(n > 1 && missing.isEmpty(), QStringLiteral("%1: %2 texts").arg(QLatin1String(file)).arg(n), missing.join(QLatin1Char('\n')));
    }
}

// the two texts for the Docker app say the same, and what they set is what the server reads
static void testCompose()
{
    std::printf("== the text for the Docker app\n");
    const QString nas = QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/nas-server/");
    const auto lines = [&](const char *file) {
        QStringList l;
        for (const QString &x : QString::fromUtf8(readAll(nas + QLatin1String(file))).split(QLatin1Char('\n')))
            if (!x.trimmed().isEmpty() && !x.trimmed().startsWith(QLatin1Char('#')))
                l << x;
        return l;
    };
    const QStringList en = lines("compose.yaml"), de = lines("compose-de.yaml");
    check(en.size() > 12 && en == de, QStringLiteral("the English and the German one differ in their notes alone"), en.join(QLatin1Char('\n')) + QStringLiteral("\n---\n") + de.join(QLatin1Char('\n')));
    const QString all = en.join(QLatin1Char('\n'));
    check(all.contains(QLatin1String("network_mode: host")) && all.contains(QLatin1String("restart: unless-stopped")) && all.contains(QLatin1String(":/data")) && all.contains(QLatin1String(":/backups"))
              && all.contains(QLatin1String("stop_grace_period: 30s")),
          QStringLiteral("the network, the start after a power cut, the time for a stop and the two folders are set"), all);
    static const QRegularExpression name(QStringLiteral("(QUILLBINDER_[A-Z_]+|PUID|PGID):"));
    const QString readers = QString::fromUtf8(readAll(nas + QStringLiteral("src/main.cpp")) + readAll(nas + QStringLiteral("packaging/entrypoint.sh")));
    QStringList unknown;
    int n = 0;
    for (auto it = name.globalMatch(QString::fromUtf8(readAll(nas + QStringLiteral("compose.yaml")))); it.hasNext(); ++n)
        if (const QString v = it.next().captured(1); !readers.contains(v))
            unknown << v;
    check(n >= 6 && unknown.isEmpty(), QStringLiteral("every setting in it is one that the server knows"), unknown.join(QLatin1Char(' ')));
    // The server keeps as many backups as the program does when nobody chose a number, and the compose text and the manual say the same.
    const int keep = NasServer::Config().keepBackups;
    const QString manual = QString::fromUtf8(readAll(QStringLiteral(QB_TEST_SOURCE_DIR) + QStringLiteral("/docs/manual.md")));
    check(keep == AppSettings::instance().backupKeep && all.contains(QStringLiteral("QUILLBINDER_KEEP_BACKUPS: \"%1\"").arg(keep))
              && manual.contains(QStringLiteral("The server keeps the last %1 of each project").arg(keep)),
          QStringLiteral("the server keeps as many backups as the program, and the compose text and the manual name that number"),
          QStringLiteral("server %1, program %2").arg(keep).arg(AppSettings::instance().backupKeep));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("HOME", home.path().toUtf8());
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0111nTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0111nTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();

    // QB_V0111N_PART=<pieces|locks|server|full|encrypted|command>[,...] runs those parts
    const QStringList parts = qEnvironmentVariable("QB_V0111N_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const auto want = [&](const char *p) { return parts.isEmpty() || parts.contains(QLatin1String(p)); };
    QTemporaryDir work;
    const auto dir = [&](const char *p) {
        const QString d = work.path() + QLatin1Char('/') + QLatin1String(p);
        QDir().mkpath(d);
        return d;
    };
    const bool net = net::DeviceIdentity::available() && net::TlsLink::available();
    if (want("pieces"))
        testPieces(dir("pieces"));
    if (!net)
        check(true, QStringLiteral("(this build has no Botan TLS: the checks with connections are skipped)"));
    if (net && want("locks"))
        testOldLocks(dir("locks"));
    if (net && want("server"))
        testServer(dir("server"));
    if (net && want("full"))
        testFullDisk(dir("full"));
    if (net && want("many"))
        testMany(dir("many"));
    if (net && want("encrypted"))
        testEncrypted(dir("encrypted"));
    if (want("command"))
        testCommand(dir("command"));
    if (want("command"))
        testGerman();
    testCompose();
    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
