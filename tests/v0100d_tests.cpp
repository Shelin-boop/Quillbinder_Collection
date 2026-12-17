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
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>
#include <memory>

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
    std::unique_ptr<QCoreApplication> appHolder;
    if (argc >= 2 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--silent-wallet")) {
        appHolder.reset(new QCoreApplication(argc, argv));
        return runSilentWallet();
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");   // REST-5: the window thread's wait needs a GUI application
    appHolder.reset(new QGuiApplication(argc, argv));
    QCoreApplication &app = *appHolder;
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
    if (up) {
        namespace qc = qb::crypto;
        qc::KeyStore &store = qc::KeyStore::system();
        // ---- REST-5: the calls without waiting, and "Stop waiting"
        {
            qb::crypto::KeyStore::Status got = qb::crypto::KeyStore::Status::Ok;
            QString gotText;
            int calls = 0;
            QElapsedTimer t;
            t.start();
            auto pending = store.writeAsync(qc::KeyStore::passphraseEntry(QStringLiteral("EF01")), QByteArray("a passphrase"), &app,
                                            [&](qc::KeyStore::Status s, const QByteArray &, const QString &e) {
                                                got = s;
                                                gotText = e;
                                                ++calls;
                                            });
            check(t.elapsed() < 300 && calls == 0, QStringLiteral("REST-5: writeAsync returns at once and does not answer inside the call (%1 ms)").arg(t.elapsed()));
            int ticks = 0;
            QTimer pulse;
            QObject::connect(&pulse, &QTimer::timeout, [&] { ++ticks; });
            pulse.start(20);
            QElapsedTimer w;
            w.start();
            while (calls == 0 && w.elapsed() < 10000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            check(calls == 1 && got == qc::KeyStore::Status::Failed && !gotText.isEmpty() && ticks >= 20,
                  QStringLiteral("... the answer comes through the event loop after the wait (Failed, %1 pulses meanwhile)").arg(ticks), gotText);
            // stopping: done at once, once
            calls = 0;
            QByteArray none;
            auto p2 = store.removeAsync(qc::KeyStore::passphraseEntry(QStringLiteral("EF01")), &app,
                                        [&](qc::KeyStore::Status s, const QByteArray &, const QString &e) {
                                            got = s;
                                            gotText = e;
                                            ++calls;
                                        });
            w.restart();
            while (w.elapsed() < 200)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            p2->stop();
            check(calls == 1 && got == qc::KeyStore::Status::Failed && gotText.contains(QLatin1String("stopped")),
                  QStringLiteral("REST-5: Stop waiting answers at once with a sentence that says so"), gotText);
            w.restart();
            while (w.elapsed() < 2500)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            check(calls == 1, QStringLiteral("... and the late answer of the store is dropped (done ran once)"), QString::number(calls));
        }
        // ---- the window thread's own wait shows "Stop waiting" after a while and the writer can end it
        {
            qputenv("QB_TEST_KEYSTORE_ASK_MS", "300");
            int asked = 0;
            qc::KeyStore::setWaitHandler([&](const std::function<bool()> &finished) {
                ++asked;
                QElapsedTimer h;
                h.start();
                while (!finished() && h.elapsed() < 400)
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                return !finished();   // the writer chose "Stop waiting"
            });
            QElapsedTimer t;
            t.start();
            QString err;
            const auto st = store.remove(qc::KeyStore::passphraseEntry(QStringLiteral("EF02")), &err);
            check(asked == 1 && st == qc::KeyStore::Status::Failed && t.elapsed() < 1400 && err.contains(QLatin1String("stopped")),
                  QStringLiteral("REST-5: the window thread's wait asks the writer after a few seconds; Stop waiting ends it (%1 ms)").arg(t.elapsed()), err);
            // 0.102.0: while "Stop waiting" is on the screen the writer may take longer than the usual wait (typing the wallet's password)
            qputenv("QB_TEST_KEYSTORE_PATIENT_MS", "20000");
            bool endedByItself = false;
            qc::KeyStore::setWaitHandler([&](const std::function<bool()> &finished) {
                QElapsedTimer h;
                h.start();
                while (!finished() && h.elapsed() < 3500)
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                endedByItself = finished();
                return !finished();
            });
            const auto slow = store.remove(qc::KeyStore::passphraseEntry(QStringLiteral("EF03")), &err);
            check(slow == qc::KeyStore::Status::Failed && !endedByItself && err.contains(QLatin1String("stopped")),
                  QStringLiteral("the wait is not cut off while the writer answers the wallet: only Stop waiting ends it"), err);
            qc::KeyStore::setWaitHandler(nullptr);
            qunsetenv("QB_TEST_KEYSTORE_PATIENT_MS");
            t.restart();
            store.remove(qc::KeyStore::passphraseEntry(QStringLiteral("EF04")), &err);
            check(t.elapsed() < 4000 && !err.contains(QLatin1String("stopped")), QStringLiteral("... and after it the key store is free for the next call (%1 ms)").arg(t.elapsed()), err);
            qunsetenv("QB_TEST_KEYSTORE_ASK_MS");
        }
    }
    wallet.kill();
    wallet.waitForFinished(3000);
    daemon.kill();
    daemon.waitForFinished(3000);
    std::printf("\n%d checks\n%d failure(s)\n", passes + failures, failures);
    return failures;
}

#include "v0100d_tests.moc"
