// Quillbinder Translation Server: translates for the writer's own devices with a model on this computer's graphics card. A program of
// its own beside Quillbinder; it shares the encrypted connection (src/core/collab/net), the AI engine and the models' catalog with it.
#include "Autostart.h"
#include "EngineWorker.h"
#include "Firewall.h"
#include "ModelStore.h"
#include "ServerCore.h"
#include "ServerKeys.h"
#include "ServerWindow.h"

#include "AppInfo.h"
#include "core/TestSwitches.h"
#include "core/translation/Wire.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLocale>
#include <QLockFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>

using namespace qbts;

namespace {

// beside the program in the AppImage (usr/bin and usr/lib/engine); in the build folder: qbai/
QString engineLibrary()
{
    if (QB_TEST_ENV_SET("QB_AI_ENGINE_LIB"))
        return QB_TEST_ENV("QB_AI_ENGINE_LIB");
    const QDir here(QCoreApplication::applicationDirPath());
    for (const QString &dir : {QStringLiteral("../lib/engine"), QStringLiteral("../qbai"), QStringLiteral("engine")})
        if (here.exists(dir + QStringLiteral("/" QBAI_LIBRARY_LINUX)))
            return QDir::cleanPath(here.filePath(dir + QStringLiteral("/" QBAI_LIBRARY_LINUX)));
    return QString();
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("quillbinder-translation-server"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QB_APP_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("quillbinder-translation-server"));
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser args;
    args.setApplicationDescription(QStringLiteral("Translates for your own devices with a model on this computer."));
    args.addHelpOption();
    args.addVersionOption();
    args.addOption({QStringLiteral("background"), QStringLiteral("Starts without the window, only with the symbol in the taskbar.")});
    args.addOption({QStringLiteral("data"), QStringLiteral("Keeps everything in this folder."), QStringLiteral("folder")});
    args.process(app);

    const QString dir = QDir::cleanPath(args.isSet(QStringLiteral("data"))
                                            ? QFileInfo(args.value(QStringLiteral("data"))).absoluteFilePath()
                                            : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/quillbinder-translation-server"));
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    // one server for one folder: a second start shows the window of the first
    const QString socket = QStringLiteral("qb-translation-server-")
                           + QString::fromLatin1(QCryptographicHash::hash(dir.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
    QLockFile lock(dir + QStringLiteral("/server.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(100)) {
        QLocalSocket s;
        s.connectToServer(socket);
        if (s.waitForConnected(2000)) {
            s.write("show\n");
            s.waitForBytesWritten(1000);
        }
        return 0;
    }

    QSettings settings(dir + QStringLiteral("/settings.ini"), QSettings::IniFormat);
    const QString language = settings.value(QStringLiteral("language"), QLocale::system().name().section(QLatin1Char('_'), 0, 0)).toString();
    QTranslator texts, helper, qt;
    if (language == QLatin1String("de")) {
        QLocale::setDefault(QLocale(QLocale::German));
        for (auto [t, file] : {std::pair{&qt, "qt_de"}, {&helper, "tp_de"}, {&texts, "server_de"}})
            if (t->load(QStringLiteral(":/server/translations/%1.qm").arg(QLatin1String(file))))
                app.installTranslator(t);
    } else {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }

    ServerKeys keys(dir, qb::crypto::KeyStore::system());
    ServerCore::Config c;
    c.dir = dir;
    c.keys = &keys;
    c.port = quint16(settings.value(QStringLiteral("port"), qb::translation::kServerPort).toUInt());
    c.name = settings.value(QStringLiteral("name"), ServerWindow::defaultName()).toString();
#ifdef QB_TEST_SWITCHES
    c.udp.onlyLoopback = c.udp.includeLoopback = QB_TEST_ENV_SET("QB_TEST_TS_LOOPBACK");
    if (QB_TEST_ENV_SET("QB_TEST_TS_MDNS_PORT"))
        c.udp.port = quint16(QB_TEST_ENV_INT("QB_TEST_TS_MDNS_PORT", nullptr));
#endif
    EngineWorker worker(engineLibrary());
    ServerCore core(c, &worker);
    tp::ModelStore store;
    store.setDataDir(dir);
    Firewall firewall;
    ServerWindow window(&core, &worker, &store, &firewall, &settings);

    QLocalServer second;
    QLocalServer::removeServer(socket);   // (left over from a crash: the lock says that no other server runs)
    second.setSocketOptions(QLocalServer::UserAccessOption);
    second.listen(socket);
    QObject::connect(&second, &QLocalServer::newConnection, &window, [&] {
        while (QLocalSocket *s = second.nextPendingConnection())
            s->deleteLater();
        window.present();
    });

    autostart::refresh();
    if (settings.value(QStringLiteral("on"), true).toBool())
        window.turn(true);
    if (QSystemTrayIcon::isSystemTrayAvailable())
        window.tray()->show();
    if (!args.isSet(QStringLiteral("background")))
        window.present();
    else if (!window.tray()->isVisible())
        window.showMinimized();   // (GNOME: no symbols in its bar, so the window's own entry shows the state)
    // the taskbar may come up after the server when both start with the session
    QTimer late;
    int tries = 0;
    QObject::connect(&late, &QTimer::timeout, &window, [&] {
        if (window.tray()->isVisible() || ++tries > 12)
            return late.stop();
        if (QSystemTrayIcon::isSystemTrayAvailable()) {
            window.tray()->show();
            if (window.isMinimized())
                window.hide();
            late.stop();
        }
    });
    late.start(5000);
    const int result = app.exec();
    window.hide();
    core.turnOff();
    return result;
}
