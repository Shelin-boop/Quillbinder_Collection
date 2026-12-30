// The system's key store (0.99.0): see KeyStore.h.
#include "core/crypto/KeyStore.h"

#include "AppInfo.h"
#include "core/TestSwitches.h"
#include "core/crypto/Wallet.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QElapsedTimer>
#include <QCursor>
#include <QGuiApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <memory>

#ifdef QB_HAVE_QTKEYCHAIN
#include <qtkeychain/keychain.h>
#endif

namespace qb {
namespace crypto {

namespace {

QString say(const char *text) { return QCoreApplication::translate("qb::crypto", text); }

QMutex &waitHandlerMutex()
{
    static QMutex m;
    return m;
}
KeyStore::WaitHandler &waitHandlerRef()
{
    static KeyStore::WaitHandler h;
    return h;
}
// done goes through the event loop of the context's thread, never inside the call that started it
void postDone(QObject *context, const std::shared_ptr<KeyStore::Pending> &pending, KeyStore::Done done, KeyStore::Status st,
              QByteArray secret, QString error)
{
    QMetaObject::invokeMethod(
        context,
        [pending, done, st, secret, error] {
            if (pending->finished.exchange(true))
                return;   // stopped by the writer before: the late answer is dropped
            done(st, secret, error);
        },
        Qt::QueuedConnection);
}

class MemoryStore : public KeyStore {
public:
    QString name() const override { return QStringLiteral("memory"); }
    Status write(const QString &entry, const QByteArray &secret, QString *) override
    {
        entries.insert(entry, secret);
        return Status::Ok;
    }
    Status read(const QString &entry, QByteArray *secret, QString *) override
    {
        const auto it = entries.constFind(entry);
        if (it == entries.constEnd())
            return Status::NotFound;
        if (secret)
            *secret = it.value();
        return Status::Ok;
    }
    Status remove(const QString &entry, QString *) override
    {
        return entries.remove(entry) ? Status::Ok : Status::NotFound;
    }

private:
    QHash<QString, QByteArray> entries;
};

// test builds: the entries in one JSON file (base64), re-read at each call, so that several processes share them
class FileStore : public KeyStore {
public:
    explicit FileStore(const QString &path) : path(path) {}
    QString name() const override { return QStringLiteral("file"); }
    Status write(const QString &entry, const QByteArray &secret, QString *error) override
    {
        takeTime();
        QJsonObject o = load();
        o.insert(entry, QString::fromLatin1(secret.toBase64()));
        return save(o, error);
    }
    Status read(const QString &entry, QByteArray *secret, QString *) override
    {
        takeTime();
        const QJsonObject o = load();
        if (!o.contains(entry))
            return Status::NotFound;
        if (secret)
            *secret = QByteArray::fromBase64(o.value(entry).toString().toLatin1());
        return Status::Ok;
    }
    Status remove(const QString &entry, QString *error) override
    {
        QJsonObject o = load();
        if (!o.contains(entry))
            return Status::NotFound;
        o.remove(entry);
        return save(o, error);
    }

private:
    // a test build's key store that takes its time, with an event loop as the system's (0.113.0)
    static void takeTime()
    {
        if (const int ms = QB_TEST_ENV("QB_TEST_KEYSTORE_TAKES_MS").toInt(); ms > 0) {
            QEventLoop loop;
            QTimer::singleShot(ms, &loop, &QEventLoop::quit);
            loop.exec();
        }
    }
    QJsonObject load() const
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    }
    Status save(const QJsonObject &o, QString *error) const
    {
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(o).toJson()) < 0 || !f.commit()) {
            if (error)
                *error = f.errorString();
            return Status::Failed;
        }
        return Status::Ok;
    }
    QString path;
};

// the Quillbinder wallet (Wallet.h) as a store: it asks for its passphrase (or PIN) once in a session, when it is first needed
class WalletStore : public KeyStore {
public:
    explicit WalletStore(Wallet *wallet) : wallet(wallet) {}
    QString name() const override { return say(QT_TRANSLATE_NOOP("qb::crypto", "The Quillbinder wallet")); }
    Status write(const QString &entry, const QByteArray &secret, QString *error) override
    {
        const Status w = unlocked(error);
        return w != Status::Ok ? w : map(wallet->write(entry, secret, error));
    }
    Status read(const QString &entry, QByteArray *secret, QString *error) override
    {
        // a wallet that does not exist has nothing to read: no question to the writer for that
        if (!wallet->exists())
            return Status::NotFound;
        const Status w = unlocked(error);
        return w != Status::Ok ? w : map(wallet->read(entry, secret, error));
    }
    Status remove(const QString &entry, QString *error) override
    {
        if (!wallet->exists())
            return Status::NotFound;
        const Status w = unlocked(error);
        return w != Status::Ok ? w : map(wallet->remove(entry, error));
    }
    std::atomic<bool> used{false};

private:
    Status unlocked(QString *error)
    {
        if (!Wallet::available()) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "This build of Quillbinder has no access to the system's key store."));
            return Status::NoBackend;
        }
        const Wallet::Result r = wallet->ensureUnlocked(error);
        if (r == Wallet::Result::Ok) {
            used = true;
            return Status::Ok;
        }
        if (r == Wallet::Result::Locked && !Wallet::hasUnlockHandler())
            return Status::NoBackend; // nobody to ask: as before the wallet existed
        return r == Wallet::Result::Failed ? Status::Failed : Status::Denied;
    }
    static Status map(Wallet::Result r)
    {
        switch (r) {
        case Wallet::Result::Ok: return Status::Ok;
        case Wallet::Result::NotFound: return Status::NotFound;
        case Wallet::Result::Locked: return Status::Denied;
        case Wallet::Result::WrongPassphrase: return Status::Denied;
        default: return Status::Failed;
        }
    }
    Wallet *wallet;
};

// the system's store first; where the system has none, the Quillbinder wallet. 0.103.0 (item 212): where the writer chose a PIN, the
// wallet alone: the system's store is not asked for anything then.
class FallbackStore : public KeyStore {
public:
    explicit FallbackStore(std::unique_ptr<KeyStore> primary, Wallet *wallet) : primary(std::move(primary)), second(wallet) {}
    QString name() const override
    {
        if (place() == Place::Pin)
            return say(QT_TRANSLATE_NOOP("qb::crypto", "Quillbinder PIN"));
        return second.used ? second.name() : primary->name();
    }
    Status write(const QString &entry, const QByteArray &secret, QString *error) override
    {
        if (place() == Place::Pin)
            return second.write(entry, secret, error);
        const Status s = primary->write(entry, secret, error);
        return s != Status::NoBackend ? s : second.write(entry, secret, error);
    }
    Status read(const QString &entry, QByteArray *secret, QString *error) override
    {
        if (place() == Place::Pin)
            return second.read(entry, secret, error);
        const Status s = primary->read(entry, secret, error);
        return s != Status::NoBackend ? s : second.read(entry, secret, error);
    }
    Status remove(const QString &entry, QString *error) override
    {
        if (place() == Place::Pin)
            return second.remove(entry, error);
        const Status s = primary->remove(entry, error);
        return s != Status::NoBackend ? s : second.remove(entry, error);
    }
    // REST-5: the system's store answers without blocking the caller; the wallet (a file and a prompt of the program's own) is
    // asked in the context's thread, as it must be
    std::shared_ptr<Pending> readAsync(const QString &entry, QObject *context, Done done) override
    {
        if (place() == Place::Pin)
            return second.readAsync(entry, context, std::move(done));
        return primary->readAsync(entry, context, [this, entry, done](Status s, const QByteArray &secret, const QString &err) {
            if (s != Status::NoBackend) {
                done(s, secret, err);
                return;
            }
            QByteArray v;
            QString e;
            const Status w = second.read(entry, &v, &e);
            done(w, v, e);
        });
    }
    std::shared_ptr<Pending> writeAsync(const QString &entry, const QByteArray &secret, QObject *context, Done done) override
    {
        if (place() == Place::Pin)
            return second.writeAsync(entry, secret, context, std::move(done));
        return primary->writeAsync(entry, secret, context, [this, entry, secret, done](Status s, const QByteArray &, const QString &err) {
            if (s != Status::NoBackend) {
                done(s, QByteArray(), err);
                return;
            }
            QString e;
            const Status w = second.write(entry, secret, &e);
            done(w, QByteArray(), e);
        });
    }
    std::shared_ptr<Pending> removeAsync(const QString &entry, QObject *context, Done done) override
    {
        if (place() == Place::Pin)
            return second.removeAsync(entry, context, std::move(done));
        return primary->removeAsync(entry, context, [this, entry, done](Status s, const QByteArray &, const QString &err) {
            if (s != Status::NoBackend) {
                done(s, QByteArray(), err);
                return;
            }
            QString e;
            const Status w = second.remove(entry, &e);
            done(w, QByteArray(), e);
        });
    }
    KeyStore &part(Place which) { return which == Place::Pin ? static_cast<KeyStore &>(second) : *primary; }

private:
    std::unique_ptr<KeyStore> primary;
    WalletStore second;
};

#ifdef QB_HAVE_QTKEYCHAIN

class SystemStore : public KeyStore {
public:
    QString name() const override
    {
        return say(QT_TRANSLATE_NOOP("qb::crypto", "KWallet or the Secret Service"));
    }
    Status write(const QString &entry, const QByteArray &secret, QString *error) override
    {
        Request r;
        r.kind = Request::Write;
        r.entry = entry;
        r.text = QString::fromUtf8(secret); // as text: the writer can find the passphrase again in the key store's own program (KWallet Manager, Seahorse)
        return run(r, error, nullptr);
    }
    Status read(const QString &entry, QByteArray *secret, QString *error) override
    {
        Request r;
        r.kind = Request::Read;
        r.entry = entry;
        QString text;
        const Status s = run(r, error, &text);
        if (s == Status::Ok && secret)
            *secret = text.toUtf8();
        return s;
    }
    Status remove(const QString &entry, QString *error) override
    {
        Request r;
        r.kind = Request::Remove;
        r.entry = entry;
        return run(r, error, nullptr);
    }
    // REST-5: the same calls without waiting in the caller's thread (the key store's own prompt may take as long as the writer needs)
    std::shared_ptr<Pending> readAsync(const QString &entry, QObject *context, Done done) override
    {
        Request r;
        r.kind = Request::Read;
        r.entry = entry;
        return runAsync(r, context, std::move(done));
    }
    std::shared_ptr<Pending> writeAsync(const QString &entry, const QByteArray &secret, QObject *context, Done done) override
    {
        Request r;
        r.kind = Request::Write;
        r.entry = entry;
        r.text = QString::fromUtf8(secret);
        return runAsync(r, context, std::move(done));
    }
    std::shared_ptr<Pending> removeAsync(const QString &entry, QObject *context, Done done) override
    {
        Request r;
        r.kind = Request::Remove;
        r.entry = entry;
        return runAsync(r, context, std::move(done));
    }

private:
    // How long the program waits for the key store (0.100.0, S-Z01). A key store that never answers (a desktop where the
    // call that starts the KWallet or Secret Service hangs) must not freeze the program: after this time the passphrase is
    // not remembered, and the call says so (Status::Failed with a sentence). On Linux the key store's own calls, which
    // block (QtKeychain asks the bus with a call that waits up to 25 seconds, and more than once), run in a thread of
    // their own, so that the program's windows stay alive while it waits.
    static int waitMs()
    {
        bool ok = false;
        const int t = QB_TEST_ENV("QB_TEST_KEYSTORE_TIMEOUT_MS").toInt(&ok);
        return ok && t > 0 ? t : 20000;
    }
    // 0.102.0: how long a call of the window thread may take once "Stop waiting" is on the screen: the writer may be typing the
    // wallet's password, or setting up a new wallet, and ends the wait by the button (until then it was cut off after waitMs())
    static int patientMs()
    {
        bool ok = false;
        const int t = QB_TEST_ENV("QB_TEST_KEYSTORE_PATIENT_MS").toInt(&ok);
        if (ok && t > 0)
            return t;
        QB_TEST_ENV("QB_TEST_KEYSTORE_TIMEOUT_MS").toInt(&ok);
        return ok ? waitMs() : 10 * 60 * 1000;
    }
    // REST-5: how long the window thread waits before it shows "Stop waiting" (tests: QB_TEST_KEYSTORE_ASK_MS)
    static int askAfterMs()
    {
        bool ok = false;
        const int t = QB_TEST_ENV("QB_TEST_KEYSTORE_ASK_MS").toInt(&ok);
        return ok && t > 0 ? t : 1000; // (0.103.0: one second; the note is no window of its own any more)
    }
    // REST-3 (0.100.0): after a timeout the key store is not asked again by the program on its own (a read when a project
    // opens) for a while, so that a hang does not stop every opening for 20 seconds. It does not last the session: a late
    // answer of the abandoned call ends it at once (the writer had the wallet's own prompt open), it ends by itself, and
    // what the writer asks for by hand (Remember, Forget) always tries.
    static std::atomic<qint64> &gaveUpAt()
    {
        static std::atomic<qint64> v{0}; // steady clock in ms; 0 = not given up
        return v;
    }
    static qint64 nowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static bool gaveUp()
    {
        const qint64 t = gaveUpAt().load();
        return t != 0 && nowMs() - t < 5 * 60 * 1000;
    }
    // REST-4: the newest write per entry; a write that timed out and is taken by the store later is removed again, unless
    // a newer write of the same entry was asked for since
    static QMutex &writeMutex()
    {
        static QMutex m;
        return m;
    }
    static QHash<QString, quint64> &writeSeq()
    {
        static QHash<QString, quint64> h;
        return h;
    }

    struct Request {
        enum Kind { Write, Read, Remove } kind = Read;
        QString entry, text;
        quint64 seq = 0; // of a write
    };
    struct Answer {
        QKeychain::Error code = QKeychain::OtherError;
        QString errorString, text;
        bool timedOut = false;
        bool stopped = false; // the writer chose "Stop waiting"
    };

    // runs one job to its end in the calling thread (an event loop of its own); gives up after `ms`, or soon after `cancelled` says so
    static Answer execute(const Request &r, int ms, const std::function<bool()> &cancelled = {})
    {
        QKeychain::Job *job = nullptr;
        switch (r.kind) {
        case Request::Write: {
            auto *w = new QKeychain::WritePasswordJob(service());
            w->setKey(r.entry);
            w->setTextData(r.text);
            job = w;
            break;
        }
        case Request::Read: {
            auto *rd = new QKeychain::ReadPasswordJob(service());
            rd->setKey(r.entry);
            job = rd;
            break;
        }
        case Request::Remove: {
            auto *d = new QKeychain::DeletePasswordJob(service());
            d->setKey(r.entry);
            job = d;
            break;
        }
        }
        job->setAutoDelete(false);
        job->setInsecureFallback(false); // never a plain file instead of the key store
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        bool done = false, late = false;
        QObject::connect(job, &QKeychain::Job::finished, &loop, [&] {
            done = true;
            loop.quit();
        });
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            late = true;
            loop.quit();
        });
        QTimer asked; // (the writer stopped waiting: the thread is free for the next call)
        QObject::connect(&asked, &QTimer::timeout, &loop, [&] {
            if (cancelled && cancelled()) {
                late = true;
                loop.quit();
            }
        });
        if (cancelled)
            asked.start(100);
        timer.start(ms);
        job->start();
        if (!done)
            loop.exec(QEventLoop::ExcludeUserInputEvents);
        Answer a;
        if (!done && late) {
            // the answer may still come: the job deletes itself then, and nothing here is touched any more
            QObject::disconnect(job, nullptr, &loop, nullptr);
            job->setAutoDelete(true);
            const Request req = r;
            QObject::connect(job, &QKeychain::Job::finished, job, [req, job] {
                gaveUpAt().store(0); // the store answers after all
                if (req.kind != Request::Write || job->error() != QKeychain::NoError)
                    return;
                {
                    QMutexLocker lock(&writeMutex());
                    if (writeSeq().value(req.entry) != req.seq)
                        return; // a newer write of this entry: it stays
                }
                // the writer was told that the passphrase was not kept: it does not stay
                auto *d = new QKeychain::DeletePasswordJob(service());
                d->setKey(req.entry);
                d->setAutoDelete(true);
                d->setInsecureFallback(false);
                d->start();
            });
            a.timedOut = true;
            return a;
        }
        a.code = job->error();
        a.errorString = job->error() == QKeychain::NoError ? QString() : job->errorString();
        if (auto *rd = qobject_cast<QKeychain::ReadPasswordJob *>(job))
            a.text = rd->textData();
        delete job;
        return a;
    }

    struct Shared {
        std::atomic<bool> done{false};
        std::atomic<bool> abandoned{false}; // the writer stopped waiting: what the store does after all is undone
        Answer answer;
    };
    // the thread of the key store's calls (one for the whole session, never ended while it may be inside a call)
    static QObject *worker()
    {
        static QObject *ctx = [] {
            auto *t = new QThread;
            t->setObjectName(QStringLiteral("keystore"));
            auto *o = new QObject;
            o->moveToThread(t);
            t->start();
            if (QCoreApplication::instance())
                QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, t, [t] { t->quit(); });
            return o;
        }();
        return ctx;
    }
    // the window thread shows the wait (a wait cursor); the other threads show nothing
    struct WaitCursor {
        bool on = false;
        WaitCursor()
        {
            if (QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread()
                && qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
                QGuiApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
                on = true;
            }
        }
        ~WaitCursor()
        {
            if (on)
                QGuiApplication::restoreOverrideCursor();
        }
    };
    static Answer executeAway(const Request &r, int ms)
    {
        WaitCursor cursor;
        auto shared = std::make_shared<Shared>();
        const int limit = cursor.on && currentWaitHandler() ? qMax(ms, patientMs()) : ms;
        QMetaObject::invokeMethod(worker(), [shared, r, limit] {
            shared->answer = execute(r, limit, [shared] { return shared->abandoned.load(); });
            // REST-5: a passphrase that the store took after the writer stopped waiting (told: not kept) is removed again
            if (shared->abandoned.load() && r.kind == Request::Write && !shared->answer.timedOut && shared->answer.code == QKeychain::NoError) {
                bool newest = false;
                {
                    QMutexLocker lock(&writeMutex());
                    newest = writeSeq().value(r.entry) == r.seq;
                }
                if (newest) {
                    Request d;
                    d.kind = Request::Remove;
                    d.entry = r.entry;
                    execute(d, 20000);
                }
            }
            shared->done.store(true, std::memory_order_release);
        }, Qt::QueuedConnection);
        QElapsedTimer waited;
        waited.start();
        const bool windowThread = cursor.on;
        bool asked = false;
        const auto isDone = [shared] { return shared->done.load(std::memory_order_acquire); };
        while (!isDone() && waited.elapsed() < ms + 1500) {
            // REST-5: after a few seconds the writer is told and may stop waiting (a nested wait that has a visible end)
            if (windowThread && !asked && waited.elapsed() > askAfterMs()) {
                asked = true;
                if (const WaitHandler handler = currentWaitHandler()) {
                    if (handler(isDone) && !isDone()) {
                        shared->abandoned.store(true);
                        Answer a;
                        a.stopped = true;
                        return a;
                    }
                    break;
                }
            }
            QEventLoop pause;
            QTimer::singleShot(15, &pause, &QEventLoop::quit);
            pause.exec(QEventLoop::ExcludeUserInputEvents);
        }
        if (!isDone()) {
            Answer a; // the thread is still inside a call that does not return: it is left to end by itself
            a.timedOut = true;
            return a;
        }
        return shared->answer;
    }

    // REST-5: run() in a thread of its own; the answer reaches `context` through its event loop. Stopping answers at once.
    static std::shared_ptr<Pending> runAsync(const Request &r, QObject *context, Done done)
    {
        auto pending = std::make_shared<Pending>();
        auto abandoned = std::make_shared<std::atomic<bool>>(false);
        const bool isWrite = r.kind == Request::Write;
        const QString entry = r.entry;
        pending->onStop = [pending, abandoned, done, isWrite] {
            if (pending->finished.exchange(true))
                return;
            abandoned->store(true);
            done(Status::Failed, QByteArray(),
                 isWrite ? KeyStore::stoppedWaitingText(true)
                         : KeyStore::stoppedWaitingText(false));
        };
        Request req = r;
        QThread *t = QThread::create([req, pending, abandoned, context, done, entry, isWrite]() mutable {
            QString error, text;
            const Status st = run(req, &error, &text);
            if (abandoned->load() && isWrite && st == Status::Ok) {
                Request d;
                d.kind = Request::Remove;
                d.entry = entry;
                QString e2;
                run(d, &e2, nullptr);
            }
            postDone(context, pending, done, st, text.toUtf8(), error);
        });
        QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
        t->start();
        return pending;
    }

    static Status run(const Request &r, QString *error, QString *text)
    {
        const QString timedOut = r.kind == Request::Write
            ? say(QT_TRANSLATE_NOOP("qb::crypto", "The system's key store did not answer in time, so it is not certain that the passphrase was kept. If the "
                  "store takes it after all, it is removed again."))
            : say(QT_TRANSLATE_NOOP("qb::crypto", "The system's key store did not answer in time."));
        // REST-5: while one call waits, a handler that runs in its event loop (autosave, the idle lock) does not start a
        // second one behind it
        thread_local int waiting = 0;
        if (waiting > 0) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::crypto", "The system's key store is busy."));
            return Status::Failed;
        }
        if (gaveUp() && r.kind == Request::Read) {
            if (error)
                *error = timedOut;
            return Status::Failed;
        }
        Request req = r;
        if (req.kind == Request::Write) {
            QMutexLocker lock(&writeMutex());
            req.seq = ++writeSeq()[req.entry];
        }
        struct Guard {
            int &n;
            explicit Guard(int &x) : n(x) { ++n; }
            ~Guard() { --n; }
        } guard(waiting);
        const Answer a = executeAway(req, waitMs());
        if (a.stopped) {
            if (error)
                *error = r.kind == Request::Write
                    ? KeyStore::stoppedWaitingText(true)
                    : KeyStore::stoppedWaitingText(false);
            return Status::Failed;
        }
        if (a.timedOut) {
            gaveUpAt().store(nowMs());
            if (error)
                *error = timedOut;
            return Status::Failed;
        }
        gaveUpAt().store(0);
        if (error)
            *error = a.errorString;
        if (text)
            *text = a.text;
        switch (a.code) {
        case QKeychain::NoError:
            return Status::Ok;
        case QKeychain::EntryNotFound:
            return Status::NotFound;
        case QKeychain::NoBackendAvailable:
        case QKeychain::NotImplemented:
            return Status::NoBackend;
        case QKeychain::AccessDenied:
        case QKeychain::AccessDeniedByUser:
            return Status::Denied;
        default:
            break;
        }
        return Status::Failed;
    }
};

#else

class SystemStore : public KeyStore {
public:
    QString name() const override { return say(QT_TRANSLATE_NOOP("qb::crypto", "no key store")); }
    Status write(const QString &, const QByteArray &, QString *error) override { return none(error); }
    Status read(const QString &, QByteArray *, QString *error) override { return none(error); }
    Status remove(const QString &, QString *error) override { return none(error); }

private:
    static Status none(QString *error)
    {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::crypto", "This build of Quillbinder has no access to the system's key store."));
        return Status::NoBackend;
    }
};

#endif

} // namespace

void KeyStore::setWaitHandler(WaitHandler handler)
{
    QMutexLocker l(&waitHandlerMutex());
    waitHandlerRef() = std::move(handler);
}

KeyStore::WaitHandler KeyStore::currentWaitHandler()
{
    QMutexLocker l(&waitHandlerMutex());
    return waitHandlerRef();
}

std::shared_ptr<KeyStore::Pending> KeyStore::readAsync(const QString &entry, QObject *context, Done done)
{
    auto pending = std::make_shared<Pending>();
    QByteArray secret;
    QString error;
    const Status st = read(entry, &secret, &error);
    postDone(context, pending, std::move(done), st, secret, error);
    return pending;
}

std::shared_ptr<KeyStore::Pending> KeyStore::writeAsync(const QString &entry, const QByteArray &secret, QObject *context, Done done)
{
    auto pending = std::make_shared<Pending>();
    QString error;
    const Status st = write(entry, secret, &error);
    postDone(context, pending, std::move(done), st, QByteArray(), error);
    return pending;
}

std::shared_ptr<KeyStore::Pending> KeyStore::removeAsync(const QString &entry, QObject *context, Done done)
{
    auto pending = std::make_shared<Pending>();
    QString error;
    const Status st = remove(entry, &error);
    postDone(context, pending, std::move(done), st, QByteArray(), error);
    return pending;
}

// 0.106.2: what "Stop waiting" leaves for the writer: that nothing was kept, and where a device whose key store does not answer keeps
// its secrets instead (the walk of rc8: a desktop with a key store that never answered left only "you stopped waiting")
QString KeyStore::stoppedWaitingText(bool write)
{
    return write ? say(QT_TRANSLATE_NOOP("qb::crypto", "You stopped waiting for the system's key store, so the passphrase was not kept. If the store takes "
                                                       "it after all, it is removed again. Where the system's key store does not answer, choose a "
                                                       "Quillbinder PIN in File > Options > Encryption."))
                 : say(QT_TRANSLATE_NOOP("qb::crypto", "You stopped waiting for the system's key store. Where it does not answer, choose a Quillbinder "
                                                       "PIN in File > Options > Encryption."));
}

QString KeyStore::service() { return QStringLiteral(QB_APP_NAME); }

QString KeyStore::passphraseEntry(const QString &fingerprint)
{
    return QStringLiteral("OpenPGP passphrase %1").arg(fingerprint.toUpper());
}

namespace {
FallbackStore &programStore()
{
    static const std::unique_ptr<FallbackStore> store = [] {
        const QString test = QB_TEST_ENV("QB_TEST_KEYSTORE");
        std::unique_ptr<KeyStore> primary;
        if (test == QLatin1String("memory"))
            primary = std::make_unique<MemoryStore>();
        else if (test.startsWith(QLatin1String("file:")))
            primary = std::make_unique<FileStore>(test.mid(5));
        else
            primary = std::make_unique<SystemStore>();
        return std::make_unique<FallbackStore>(std::move(primary), &Wallet::standard());
    }();
    return *store;
}

const char kPlaceKey[] = "secrets/place";
// -1: not read yet; 0: not chosen (System); 1: System; 2: Pin
std::atomic<int> &placeNow()
{
    static std::atomic<int> v{-1};
    return v;
}
int readPlace()
{
    int v = placeNow().load();
    if (v < 0) {
        const QString t = QSettings().value(QLatin1String(kPlaceKey)).toString();
        v = t == QLatin1String("pin") ? 2 : t == QLatin1String("system") ? 1 : 0;
        placeNow().store(v);
    }
    return v;
}
} // namespace

KeyStore &KeyStore::system() { return programStore(); }

KeyStore &KeyStore::at(Place place) { return programStore().part(place); }

KeyStore::Place KeyStore::place() { return readPlace() == 2 ? Place::Pin : Place::System; }

bool KeyStore::placeChosen() { return readPlace() != 0; }

void KeyStore::setPlace(Place place)
{
    QSettings s;
    s.setValue(QLatin1String(kPlaceKey), place == Place::Pin ? QStringLiteral("pin") : QStringLiteral("system"));
    s.sync();
    placeNow().store(place == Place::Pin ? 2 : 1);
}

bool KeyStore::moveSecrets(KeyStore &from, KeyStore &to, const QStringList &entries, QStringList *moved, QString *error)
{
    const auto wipe = [](QByteArray &b) {
        if (b.isEmpty())
            return;
        volatile char *p = b.data();
        for (qsizetype i = 0; i < b.size(); ++i)
            p[i] = 0;
        b.clear();
    };
    QList<std::pair<QString, QByteArray>> all;
    QStringList done;
    auto fail = [&](const QString &why) {
        for (auto &e : all)
            wipe(e.second);
        for (const QString &n : std::as_const(done)) // (all or none)
            to.remove(n);
        if (error)
            *error = why;
        return false;
    };
    for (const QString &name : entries) {
        QByteArray secret;
        QString why;
        const Status st = from.read(name, &secret, &why);
        if (st == Status::Ok)
            all.append({name, secret});
        else if (st != Status::NotFound && st != Status::NoBackend) // (a store that is not there has nothing)
            return fail(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::crypto", "The saved secrets could not be read, so nothing was changed.")) : why);
        wipe(secret);
    }
    for (auto &e : all) {
        QString why;
        QByteArray back;
        const Status st = to.write(e.first, e.second, &why);
        if (st == Status::Ok)
            done << e.first;
        const bool whole = st == Status::Ok && to.read(e.first, &back, &why) == Status::Ok && back == e.second;
        wipe(back);
        if (!whole)
            return fail(why.isEmpty() ? say(QT_TRANSLATE_NOOP("qb::crypto", "The saved secrets could not be moved, so nothing was changed.")) : why);
    }
    for (auto &e : all)
        wipe(e.second);
    if (moved)
        *moved = done;
    return true;
}

std::unique_ptr<KeyStore> KeyStore::withWallet(std::unique_ptr<KeyStore> primary, Wallet *wallet)
{
    return std::make_unique<FallbackStore>(std::move(primary), wallet);
}

std::unique_ptr<KeyStore> KeyStore::memory() { return std::make_unique<MemoryStore>(); }

} // namespace crypto
} // namespace qb
