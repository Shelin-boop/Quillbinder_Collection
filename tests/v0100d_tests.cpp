// Checks of 0.100.0, the key store's wait (S-Z01): when the system's key store never answers (KWallet is on the bus but does
// not reply, as a desktop whose wallet waits for a window nobody can see), writing, reading and removing a passphrase end with
// Status::Failed and a sentence after the wait, the program's event loop keeps running while it waits, and the key store is not
// asked again in the session. The checks start their own private session bus (dbus-daemon) and a second copy of this program
// that plays the silent wallet; without dbus-daemon they are skipped.
//
//   ./qb_v0100d_tests
#include "core/crypto/KeyStore.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

namespace {
int failures = 0, passes = 0;

void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (ok)
        ++passes;
    else {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

// the silent wallet: the calls arrive and are never answered
class SilentWallet : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWallet")
public slots:
    QString networkWallet()
    {
        setDelayedReply(true);
        return QString();
    }
    int open(const QString &, qlonglong, const QString &)
    {
        setDelayedReply(true);
        return 0;
    }
};

int runSilentWallet()
{
    QCoreApplication::setApplicationName(QStringLiteral("silent"));
    auto *w5 = new SilentWallet, *w6 = new SilentWallet;
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool ok = bus.registerObject(QStringLiteral("/modules/kwalletd5"), w5, QDBusConnection::ExportAllSlots)
                    && bus.registerObject(QStringLiteral("/modules/kwalletd6"), w6, QDBusConnection::ExportAllSlots)
                    && bus.registerService(QStringLiteral("org.kde.kwalletd5")) && bus.registerService(QStringLiteral("org.kde.kwalletd6"));
    if (!ok)
        return 2;
    std::printf("ready\n");
    std::fflush(stdout);
    return QCoreApplication::exec();
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc >= 2 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--silent-wallet"))
        return runSilentWallet();
    qputenv("QB_NO_UPDATE_CHECK", "1");
    const QString dbusDaemon = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
    if (dbusDaemon.isEmpty()) {
        std::printf("SKIPPED  the key store's wait: no dbus-daemon on this computer\n\n%d checks\n0 failure(s)\n", 0);
        return 0;
    }
    QProcess daemon;
    daemon.start(dbusDaemon, {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
    if (!daemon.waitForStarted(5000) || !daemon.waitForReadyRead(5000)) {
        std::printf("FAIL  the private session bus started\n");
        return 1;
    }
    const QByteArray address = daemon.readLine().trimmed();
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    qputenv("QB_TEST_KEYSTORE_TIMEOUT_MS", "1500");
    qunsetenv("QB_TEST_KEYSTORE");
    qputenv("QTKEYCHAIN_BACKEND", "kwallet6"); // the backend a KDE desktop takes
    QProcess wallet;
    wallet.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    wallet.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--silent-wallet")});
    const bool up = wallet.waitForStarted(5000) && wallet.waitForReadyRead(5000) && wallet.readLine().startsWith("ready");
    check(up, QStringLiteral("a silent wallet is on the private bus"));
    if (up) {
        namespace qc = qb::crypto;
        qc::KeyStore &store = qc::KeyStore::system();
        int ticks = 0;
        QTimer pulse;
        QObject::connect(&pulse, &QTimer::timeout, [&] { ++ticks; });
        pulse.start(50);
        QElapsedTimer t;
        t.start();
        QString err;
        const auto st = store.write(qc::KeyStore::passphraseEntry(QStringLiteral("ABCD")), QByteArray("a passphrase"), &err);
        const qint64 ms = t.elapsed();
        check(st == qc::KeyStore::Status::Failed, QStringLiteral("a wallet that never answers: the write ends with Failed"), QString::number(int(st)));
        check(ms >= 1000 && ms < 8000, QStringLiteral("... after the wait, not at once and not without end (%1 ms)").arg(ms));
        check(!err.isEmpty(), QStringLiteral("... with a sentence to show"), err);
        std::printf("INFO  error text: %s\n", qPrintable(err));
        check(ticks >= 10, QStringLiteral("... and the program's event loop kept running during the wait (%1 pulses)").arg(ticks));
        t.restart();
        QByteArray secret;
        const auto st2 = store.read(qc::KeyStore::passphraseEntry(QStringLiteral("ABCD")), &secret, &err);
        check(st2 == qc::KeyStore::Status::Failed && t.elapsed() < 500,
              QStringLiteral("the key store is not asked again on its own for a while (a read fails at once, %1 ms)").arg(t.elapsed()));
        // REST-3 (0.100.0): what the writer asks for by hand (Forget) tries again, and is not refused for the rest of the session
        t.restart();
        const auto st3 = store.remove(qc::KeyStore::passphraseEntry(QStringLiteral("ABCD")), &err);
        check(st3 == qc::KeyStore::Status::Failed && t.elapsed() >= 1000,
              QStringLiteral("... but a call the writer asked for (Forget) tries again (%1 ms)").arg(t.elapsed()));
    }
    wallet.kill();
    wallet.waitForFinished(3000);
    daemon.kill();
    daemon.waitForFinished(3000);
    std::printf("\n%d checks\n%d failure(s)\n", passes + failures, failures);
    return failures;
}

#include "v0100d_tests.moc"
