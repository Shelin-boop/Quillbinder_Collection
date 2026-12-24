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

#include <windows.h>

using namespace qbts;

namespace {

// in the folder "engine" beside the program; in the build folder: qbai/
QString engineLibrary()
{
    if (QB_TEST_ENV_SET("QB_AI_ENGINE_LIB"))
        return QB_TEST_ENV("QB_AI_ENGINE_LIB");
    const QDir here(QCoreApplication::applicationDirPath());
    for (const QString &dir : {QStringLiteral("engine"), QStringLiteral("../qbai")})
        if (here.exists(dir + QStringLiteral("/" QBAI_LIBRARY_WINDOWS)))
            return QDir::cleanPath(here.filePath(dir + QStringLiteral("/" QBAI_LIBRARY_WINDOWS)));
    return here.filePath(QStringLiteral("engine/" QBAI_LIBRARY_WINDOWS));   // (its absence is told in step 1)
}

// what a second start says to the server that runs; true: it was heard
bool tell(const QString &socket, const QByteArray &word)
{
    QLocalSocket s;
    s.connectToServer(socket);
    if (!s.waitForConnected(2000))
        return false;
    s.write(word + '\n');
    s.waitForBytesWritten(1000);
    s.waitForDisconnected(1000);   // (the server ends the connection when it has read the word)
    return true;
}

// Ends the server that holds the lock, and waits until its process is gone (its files can be replaced only then).
bool endRunning(const QString &socket, QLockFile &lock)
{
    qint64 pid = 0;
    QString host, program;
    lock.getLockInfo(&pid, &host, &program);
    const HANDLE process = pid > 0 ? OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid)) : nullptr;
    bool ended = tell(socket, "quit") && lock.tryLock(20000);
    if (process) {
        ended = WaitForSingleObject(process, ended ? 20000 : 0) == WAIT_OBJECT_0 && (ended || lock.tryLock(100));
        CloseHandle(process);
    }
    return ended;
}

// Only what the server made itself, by name: "--data" may name a folder that holds other things too.
bool removeFiles(const QString &dir)
{
    tp::ModelStore store;
    store.setDataDir(dir);
    for (const tp::CatalogModel &m : store.models(QStringLiteral("translator")))
        store.remove(m.id);
    bool gone = true;
    for (const char *name : {"settings.ini", "server.key", "device.json", "peers.json", "server.lock"}) {
        const QString file = dir + QLatin1Char('/') + QLatin1String(name);
        gone = (!QFile::exists(file) || QFile::remove(file)) && gone;
    }
    QDir().rmdir(store.modelsDir());   // (both only when nothing else is in them)
    QDir().rmdir(dir);
    return gone;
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
    // for the setup program and the uninstaller (packaging/windows/quillbinder-translation-server-setup.iss)
    args.addOption({QStringLiteral("quit"), QStringLiteral("Ends the server that runs, and waits for its end.")});
    args.addOption({QStringLiteral("open-firewall"), QStringLiteral("Lets the devices in through Windows Firewall, after Windows' own question.")});
    args.addOption({QStringLiteral("close-firewall"), QStringLiteral("Takes the rules of Windows Firewall for this program out again.")});
    args.addOption({QStringLiteral("remove-settings"), QStringLiteral("Takes out the entry for the start with Windows, the server's key, the paired devices and the models.")});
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
    const bool quit = args.isSet(QStringLiteral("quit")), away = args.isSet(QStringLiteral("remove-settings"));
    if (!lock.tryLock(100)) {
        if (!quit && !away && !args.isSet(QStringLiteral("open-firewall")) && !args.isSet(QStringLiteral("close-firewall")))
            return tell(socket, "show") ? 0 : 1;
        if ((quit || away) && !endRunning(socket, lock))
            return 1;
    }

    ServerKeys keys(dir, qb::crypto::KeyStore::system());
    const QString settingsFile = dir + QStringLiteral("/settings.ini");
    const auto savedPort = [](const QSettings &s) { return quint16(s.value(QStringLiteral("port"), qb::translation::kServerPort).toUInt()); };
    if (QB_TEST_ENV_SET("QB_TEST_TS_STARTLIST"))
        autostart::setPlaceForTest(QB_TEST_ENV("QB_TEST_TS_STARTLIST"));
    if (args.isSet(QStringLiteral("open-firewall")))
        return Firewall().openAndWait(savedPort(QSettings(settingsFile, QSettings::IniFormat))) ? 0 : 1;
    if (args.isSet(QStringLiteral("close-firewall")))
        return Firewall().closeAndWait() ? 0 : 1;
    if (away) {
        autostart::set(false);
        keys.remove(ServerCore::keyEntry());
        lock.unlock();   // (its file is in the folder)
        return removeFiles(dir) ? 0 : 1;
    }
    if (quit)
        return 0;

    QSettings settings(settingsFile, QSettings::IniFormat);
    const QString language = settings.value(QStringLiteral("language"), QLocale::system().name().section(QLatin1Char('_'), 0, 0)).toString();
    QTranslator texts, helper, qt;
    if (language == QLatin1String("de")) {
        QLocale::setDefault(QLocale(QLocale::German));
        for (auto [t, file] : {std::pair{&qt, "qt_de"}, std::pair{&helper, "tp_de"}, std::pair{&texts, "server_de"}})
            if (t->load(QStringLiteral(":/server/translations/%1.qm").arg(QLatin1String(file))))
                app.installTranslator(t);
    } else {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    }

    ServerCore::Config c;
    c.dir = dir;
    c.keys = &keys;
    c.port = savedPort(settings);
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
        while (QLocalSocket *s = second.nextPendingConnection()) {
            QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            QObject::connect(s, &QLocalSocket::readyRead, &window, [s, &window] {
                if (!s->canReadLine())
                    return;
                const QByteArray word = s->readLine().trimmed();
                s->disconnectFromServer();
                if (word == "quit")
                    window.quit();
                else
                    window.present();
            });
        }
    });

    autostart::refresh();
    if (settings.value(QStringLiteral("on"), true).toBool())
        window.turn(true);
    if (QSystemTrayIcon::isSystemTrayAvailable())
        window.tray()->show();
    if (!args.isSet(QStringLiteral("background")))
        window.present();
    else if (!window.tray()->isVisible())
        window.showMinimized();   // (no symbol yet: the window's own entry shows the state)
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
