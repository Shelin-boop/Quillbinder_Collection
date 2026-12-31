// Quillbinder Server (0.111.0): Quillbinder's Live Sync without a window, for a computer that runs all the time, a NAS for example
// (nas-server/Dockerfile and compose.yaml put it into a container; the manual's section "A Server on Your NAS"). See NasServer.h.
//
//   quillbinder-server [--data /data] [--backups /backups]     runs until it is told to stop (SIGTERM, SIGINT)
//   quillbinder-server --health                                0 when the server of this computer answers
//
// Settings, from the environment (the compose file):
//   QUILLBINDER_PASSWORD      the setup page's password, 8 characters at least ("" = the server makes one and shows it in its log)
//   QUILLBINDER_NAME          the name that the devices show ("" = Quillbinder Server)
//   QUILLBINDER_KEEP_BACKUPS  how many backups of each project are kept (25; 0 = all)
//   QUILLBINDER_PAGE_PORT     the setup page's port (50575)
//   QUILLBINDER_PAGE_ADDRESS  the address the page listens at ("" = every IPv4 address of this computer)
//   QUILLBINDER_CONTAINER=1   set by the image: the two folders have to be folders of the NAS
//   TZ                        the time zone
#include "HttpServer.h"
#include "Locks.h"
#include "NasServer.h"
#include "PagePassword.h"
#include "SetupPage.h"

#include "AppInfo.h"
#include "core/TestSwitches.h"

#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QLocale>
#include <QNetworkInterface>
#include <QSocketNotifier>
#include <QTcpSocket>

#include <clocale>
#include <csignal>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

using namespace qbns;

namespace {

int g_pipe[2] = {-1, -1};
extern "C" void onSignal(int)
{
    const char c = 1;
    [[maybe_unused]] const auto n = ::write(g_pipe[1], &c, 1);
}

void say(const QString &text)
{
    const QString at = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    std::printf("%s  %s\n", qPrintable(at), text.toUtf8().constData());
    std::fflush(stdout);
}

QString setting(const char *name) { return qEnvironmentVariable(name).trimmed(); }

bool pagePlace(QHostAddress *address, quint16 *port, QString *why)
{
    const QString a = setting("QUILLBINDER_PAGE_ADDRESS"), p = setting("QUILLBINDER_PAGE_PORT");
    *address = a.isEmpty() ? QHostAddress(QHostAddress::AnyIPv4) : QHostAddress(a);
    if (address->isNull()) {
        *why = QStringLiteral("QUILLBINDER_PAGE_ADDRESS is no address: %1").arg(a);
        return false;
    }
    bool ok = true;
    const uint n = p.isEmpty() ? 50575u : p.toUInt(&ok);
    if (!ok || n < 1 || n > 65535) {
        *why = QStringLiteral("QUILLBINDER_PAGE_PORT is no port number: %1").arg(p);
        return false;
    }
    *port = quint16(n);
    return true;
}

int health()
{
    QHostAddress address;
    quint16 port = 0;
    QString why;
    if (!pagePlace(&address, &port, &why))
        return 1;
    if (address == QHostAddress(QHostAddress::AnyIPv4) || address == QHostAddress(QHostAddress::Any))
        address = QHostAddress(QHostAddress::LocalHost);
    QTcpSocket s;
    s.connectToHost(address, port);
    if (!s.waitForConnected(4000))
        return 1;
    s.write("GET /health HTTP/1.1\r\nHost: localhost\r\n\r\n");
    QByteArray got;
    while (s.waitForReadyRead(4000))
        got += s.readAll();
    return got.startsWith("HTTP/1.1 200 ") ? 0 : 1;
}

// where the page can be opened: the addresses of the home network, not those of the NAS's own containers
QStringList pageAddresses(const QHostAddress &listens, quint16 port)
{
    QStringList l;
    if (listens != QHostAddress(QHostAddress::AnyIPv4))
        return {QStringLiteral("http://%1:%2").arg(listens.toString()).arg(port)};
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const QString n = i.name();
        if (!(i.flags() & QNetworkInterface::IsUp) || (i.flags() & QNetworkInterface::IsLoopBack) || n.startsWith(QLatin1String("docker"))
            || n.startsWith(QLatin1String("br-")) || n.startsWith(QLatin1String("veth")) || n.startsWith(QLatin1String("virbr")))
            continue;
        for (const QNetworkAddressEntry &a : i.addressEntries())
            if (a.ip().protocol() == QAbstractSocket::IPv4Protocol && SetupPage::allowedFrom(a.ip()) && !a.ip().isLinkLocal())
                l << QStringLiteral("http://%1:%2").arg(a.ip().toString()).arg(port);
    }
    return l;
}

} // namespace

int main(int argc, char *argv[])
{
    // no screen, no session, no color of a terminal in the log
    qputenv("QT_QPA_PLATFORM", "offscreen");
    if (!QByteArray(std::setlocale(LC_ALL, "")).toLower().replace("-", "").contains("utf8")) // (titles and names in every language)
        qputenv("LC_ALL", "C.UTF-8");
    ::umask(022);
    std::signal(SIGPIPE, SIG_IGN);

    QCoreApplication::setOrganizationName(QStringLiteral(QB_APP_NAME));
    QCoreApplication::setApplicationName(QStringLiteral(QB_APP_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(QB_APP_VERSION));

    QCommandLineParser args;
    args.setApplicationDescription(QStringLiteral("Hosts Quillbinder's shared projects and makes their backups, without a window."));
    const QCommandLineOption help = args.addHelpOption(), version = args.addVersionOption();
    const QCommandLineOption data(QStringLiteral("data"), QStringLiteral("The folder with everything the server keeps."), QStringLiteral("folder"), QStringLiteral("/data"));
    const QCommandLineOption backups(QStringLiteral("backups"), QStringLiteral("The folder for the backups."), QStringLiteral("folder"), QStringLiteral("/backups"));
    const QCommandLineOption healthy(QStringLiteral("health"), QStringLiteral("Asks the running server whether it works (for the container)."));
    args.addOptions({data, backups, healthy});
    QStringList words;
    for (int i = 0; i < argc; ++i)
        words << QString::fromLocal8Bit(argv[i]);
    if (!args.parse(words) || !args.positionalArguments().isEmpty()) {
        std::fprintf(stderr, "%s\n%s", qPrintable(args.errorText()), qPrintable(args.helpText()));
        return 2;
    }
    if (args.isSet(version)) {
        std::printf("Quillbinder Server %s\n", QB_APP_VERSION);
        return 0;
    }
    if (args.isSet(healthy)) {
        QCoreApplication app(argc, argv);
        return health();
    }

    const QString dataDir = QDir::cleanPath(QFileInfo(args.value(data)).absoluteFilePath());
    const QString backupDir = QDir::cleanPath(QFileInfo(args.value(backups)).absoluteFilePath());
    if (args.isSet(help)) {
        std::printf("%s", qPrintable(args.helpText()));
        return 0;
    }

    // The signals first: a stop during the start is a stop too.
    if (::pipe(g_pipe) != 0)
        return 2;
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);

    say(QStringLiteral("Quillbinder Server %1 starts.").arg(QStringLiteral(QB_APP_VERSION)));
    if (setting("QUILLBINDER_CONTAINER") == QLatin1String("1")) {
        // Without the two folders of the NAS everything would be written into the container, and be gone with its next update.
        QFile mounts(QStringLiteral("/proc/self/mountinfo"));
        const QByteArray table = mounts.open(QIODevice::ReadOnly) ? mounts.readAll() : QByteArray();
        for (const QString &d : {dataDir, backupDir})
            if (!table.isEmpty() && !NasServer::isMounted(d, table)) {
                say(QStringLiteral("The folder %1 is not connected with a folder of the NAS. The projects or the backups would be lost with the next update of the "
                                   "container, so the server does not start. Look at the lines below \"volumes:\" in the compose file.").arg(d));
                say(QStringLiteral("(Deutsch) Der Ordner %1 ist mit keinem Ordner des NAS verbunden. Die Projekte oder Sicherungen gingen mit der nächsten Aktualisierung des "
                                   "Containers verloren, deshalb startet der Server nicht. Sehen Sie die Zeilen unter „volumes:“ in der Compose-Datei nach.").arg(d));
                return 1;
            }
    }

    // What a program keeps in the home folder goes into the data folder as well (the backups' work folder, settings).
    const QByteArray state = QFile::encodeName(dataDir + QStringLiteral("/state"));
    qputenv("HOME", state);
    qputenv("XDG_DATA_HOME", state + "/share");
    qputenv("XDG_CONFIG_HOME", state + "/config");
    qputenv("XDG_CACHE_HOME", state + "/cache");
    qputenv("XDG_RUNTIME_DIR", state + "/run");
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));

    QHostAddress pageAddress;
    quint16 pagePort = 0;
    QString why;
    if (!pagePlace(&pageAddress, &pagePort, &why)) {
        say(why);
        return 1;
    }

    NasServer::Config c;
    c.data = dataDir;
    c.backups = backupDir;
    c.name = setting("QUILLBINDER_NAME");
    if (const QString keep = setting("QUILLBINDER_KEEP_BACKUPS"); !keep.isEmpty()) {
        bool ok = false;
        const int n = keep.toInt(&ok);
        if (ok && n >= 0)
            c.keepBackups = n;
        else
            say(QStringLiteral("QUILLBINDER_KEEP_BACKUPS is no number: \"%1\". %2 backups of each project are kept.").arg(keep).arg(c.keepBackups));
    }
#ifdef QB_TEST_SWITCHES
    if (QB_TEST_ENV_SET("QB_TEST_NAS_PORT"))
        c.port = quint16(QB_TEST_ENV("QB_TEST_NAS_PORT").toUInt());
    if (QB_TEST_ENV_SET("QB_TEST_NAS_MDNS_PORT")) {
        c.udp.onlyLoopback = c.udp.includeLoopback = true;
        c.udp.port = quint16(QB_TEST_ENV("QB_TEST_NAS_MDNS_PORT").toUInt());
    } else if (QB_TEST_ENV_SET("QB_TEST_NAS_PORT")) {
        c.discovery = false;
    }
#endif
    NasServer server(c);
    QObject::connect(&server, &NasServer::logged, &app, say);
    if (!server.start(&why)) {
        say(QStringLiteral("The server cannot start. %1").arg(why));
        return 1;
    }
    if (!NasServer::spaceOf(backupDir).writable)
        say(QStringLiteral("The folder for the backups, %1, is not there or cannot be written: no backups are made until that is mended.").arg(backupDir));

    Locks::Config lc;
#ifdef QB_TEST_SWITCHES
    if (QB_TEST_ENV_SET("QB_TEST_NAS_PORT"))
        lc.port = quint16(QB_TEST_ENV("QB_TEST_NAS_VAULT_PORT").toUInt());
    if (QB_TEST_ENV_SET("QB_TEST_NAS_LOOK_MS"))
        lc.lookMs = QB_TEST_ENV("QB_TEST_NAS_LOOK_MS").toInt();
    if (QB_TEST_ENV_SET("QB_TEST_NAS_GONE_MS"))
        lc.goneMs = QB_TEST_ENV("QB_TEST_NAS_GONE_MS").toInt();
    if (QB_TEST_ENV_SET("QB_TEST_NAS_ASK_MS"))
        lc.askMs = QB_TEST_ENV("QB_TEST_NAS_ASK_MS").toInt();
    if (QB_TEST_ENV_SET("QB_TEST_NAS_TOKEN_PORT")) { // (a token on this computer: tests/token_board)
        lc.token.onlyLoopback = true;
        lc.token.tokenPort = quint16(QB_TEST_ENV("QB_TEST_NAS_TOKEN_PORT").toUInt());
        lc.token.ownPort = 0;
        lc.token.againMs = 150;
        lc.token.askMs = 1200;
        lc.token.othersMs = 500;
        lc.token.pairMs = 6000;
    }
#endif
    Locks locks(&server, lc); // (the server for the encrypted projects)
    QObject::connect(&locks, &Locks::logged, &app, say);
    locks.start();

    PagePassword password(dataDir + QStringLiteral("/keys/page-password.json"));
    bool tooShort = false;
    why.clear();
    const QString made = password.prepare(setting("QUILLBINDER_PASSWORD"), &tooShort, &why);
    if (tooShort)
        say(QStringLiteral("QUILLBINDER_PASSWORD has fewer than %1 characters and is not used. / QUILLBINDER_PASSWORD hat weniger als %1 Zeichen und gilt nicht.")
                .arg(PagePassword::kMinLength));
    if (!why.isEmpty())
        say(QStringLiteral("The password's file cannot be written (%1).").arg(why));

    SetupPage page(&server, &locks, &password);
    QObject::connect(&page, &SetupPage::logged, &app, say);
    HttpServer http([&page](const HttpRequest &r) { return page.handle(r); });
    http.setAllowed(&SetupPage::allowedFrom);
    if (!http.listen(pageAddress, pagePort, &why)) {
        say(QStringLiteral("The setup page cannot be opened at port %1 (%2). Choose another number for QUILLBINDER_PAGE_PORT in the compose file.").arg(pagePort).arg(why));
        server.shutDown();
        return 1;
    }
    say(QStringLiteral("The server listens for devices on port %1. Projects: %2. Backups: %3.").arg(server.service()->port()).arg(dataDir, backupDir));
    QStringList at = pageAddresses(pageAddress, pagePort);
    if (at.isEmpty())
        at << QStringLiteral("http://<address of the NAS / Adresse des NAS>:%1").arg(pagePort);
    say(QStringLiteral("Setup page / Einrichtungsseite: %1").arg(at.join(QStringLiteral("  "))));
    if (!made.isEmpty()) {
        say(QStringLiteral("Password of the setup page / Passwort der Einrichtungsseite: %1").arg(made));
        say(QStringLiteral("(It is valid from now on once you have logged in with it. Until then every start makes a new one. / Es bleibt gültig, sobald Sie sich "
                           "damit angemeldet haben. Bis dahin macht jeder Start ein neues.)"));
    }

    QSocketNotifier stop(g_pipe[0], QSocketNotifier::Read);
    int asked = 0;
    QObject::connect(&stop, &QSocketNotifier::activated, &app, [&] {
        char c = 0;
        [[maybe_unused]] const auto n = ::read(g_pipe[0], &c, 1);
        if (++asked > 1) { // (asked twice: at once; what is written is whole all the same)
            app.quit();
            return;
        }
        say(QStringLiteral("The server is being stopped."));
        http.close();
        locks.shutDown();
        server.shutDown();
    });
    int ended = 0;
    const auto oneEnded = [&] {
        if (++ended == 2)
            app.quit();
    };
    QObject::connect(&server, &NasServer::ended, &app, oneEnded);
    QObject::connect(&locks, &Locks::ended, &app, oneEnded);
    const int code = app.exec();
    say(QStringLiteral("The server has stopped."));
    return code;
}
