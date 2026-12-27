#include "core/collab/Reseal.h"

#include "core/PathSafety.h"
#include "core/collab/Gate.h"
#include "core/collab/PathClass.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QThread>
#include <QWaitCondition>

namespace qb {
namespace collab {

namespace {
constexpr int kFilesAtOnce = 16;
constexpr qint64 kBytesAtOnce = 8 * 1024 * 1024;
constexpr qint64 kInMemory = 4 * 1024 * 1024; // a larger file is not held in memory as a whole

// the key ids that a message to these keys names
QSet<QString> idsOf(const QStringList &recipients, QString *error)
{
    QSet<QString> ids;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    for (const QString &f : recipients) {
        const QString id = crypto::KeyRing::device().key(f).encryptionFingerprint.right(16).toUpper();
        if (id.isEmpty()) {
            if (error)
                *error = crypto::errorText(crypto::Error::UnknownKey);
            return {};
        }
        ids.insert(id);
    }
    return ids;
}

bool fits(const QString &path, const QSet<QString> &ids)
{
    const QStringList has = crypto::messageKeyIds(path);
    return QSet<QString>(has.begin(), has.end()) == ids;
}

QByteArray headOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(64) : QByteArray();
}
} // namespace

struct Reseal::Run {
    struct File {
        QString path, was;
        qint64 size = 0;
    };
    QString folder, temp;
    QList<File> files; // all of them; the thread finds those that need it
    QStringList recipients;
    QList<QByteArray> publicKeys;
    QSet<QString> ids;

    QMutex lock;
    QWaitCondition placed;
    bool stop = false;
    QList<HostSession::Resealed> batch; // made, waiting for the host
    bool waiting = false;
    int left = 0, changed = 0; // files that need it; made in this run
    QString error;

    void work(Reseal *owner, const std::shared_ptr<Run> &self);
    bool make(const File &f, const crypto::KeyRing &to, const QString &out, QString *why);
    bool handOver(Reseal *owner, const std::shared_ptr<Run> &self, QList<HostSession::Resealed> *ready);
};

bool Reseal::Run::make(const File &f, const crypto::KeyRing &to, const QString &out, QString *why)
{
    const QString from = folder + QLatin1Char('/') + f.path;
    const auto fail = [&](crypto::Error e) {
        *why = QStringLiteral("%1: %2").arg(f.path, crypto::errorText(e));
        return false;
    };
    const bool sealed = vault::isSealedData(headOf(from)); // (a file that another program wrote may be plain)
    if (f.size <= kInMemory) {
        QFile in(from);
        if (!in.open(QIODevice::ReadOnly))
            return fail(crypto::Error::Io);
        QByteArray data = in.readAll();
        crypto::Error e = crypto::Error::None;
        if (sealed) {
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            data = crypto::KeyRing::device().decrypt(data, &e);
        }
        if (e != crypto::Error::None)
            return fail(e);
        QBuffer plain(&data);
        plain.open(QIODevice::ReadOnly);
        e = to.encryptFrom(plain, out, recipients);
        plain.close();
        crypto::wipe(data);
        return e == crypto::Error::None || fail(e);
    }
    if (!sealed) {
        const crypto::Error e = to.encryptFile(from, out, recipients);
        return e == crypto::Error::None || fail(e);
    }
    const QString between = out + QStringLiteral(".part");
    veil::File plain(between);
    bool opened = plain.open(QIODevice::WriteOnly | QIODevice::Truncate);
    crypto::Error e = crypto::Error::Io;
    if (opened) {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        e = crypto::KeyRing::device().decryptTo(from, plain);
    }
    plain.close();
    if (e == crypto::Error::None)
        e = plain.open(QIODevice::ReadOnly) ? to.encryptFrom(plain, out, recipients) : crypto::Error::Io;
    plain.close();
    veil::remove(between);
    return e == crypto::Error::None || fail(e);
}

// the files that are ready go to the window's thread, and the work waits until the host has them; false: it is to stop
bool Reseal::Run::handOver(Reseal *owner, const std::shared_ptr<Run> &self, QList<HostSession::Resealed> *ready)
{
    if (ready->isEmpty())
        return true;
    QMutexLocker l(&lock);
    if (stop)
        return false;
    batch.swap(*ready);
    ready->clear();
    waiting = true;
    QMetaObject::invokeMethod(owner, [owner, self] { owner->place(self); }, Qt::QueuedConnection);
    while (waiting && !stop)
        placed.wait(&lock);
    return !stop && error.isEmpty();
}

void Reseal::Run::work(Reseal *owner, const std::shared_ptr<Run> &self)
{
    QList<File> todo;
    for (const File &f : std::as_const(files)) {
        {
            QMutexLocker l(&lock);
            if (stop)
                return;
        }
        if (!fits(folder + QLatin1Char('/') + f.path, ids))
            todo << f;
    }
    {
        QMutexLocker l(&lock);
        left = int(todo.size());
    }
    if (todo.isEmpty())
        return;
    crypto::KeyRing to; // its own: only the public keys that the files are encrypted to
    for (const QByteArray &k : std::as_const(publicKeys))
        to.importKeys(k);
    QDir().mkpath(temp);
    QList<HostSession::Resealed> ready;
    qint64 bytes = 0;
    int n = 0;
    for (const File &f : std::as_const(todo)) {
        {
            QMutexLocker l(&lock);
            if (stop)
                return;
        }
        const QString out = temp + QLatin1Char('/') + QString::number(++n);
        QString why;
        if (!make(f, to, out, &why)) {
            // (written or removed by somebody just now: it is looked at again in the next run)
            if (!QFileInfo::exists(folder + QLatin1Char('/') + f.path))
                continue;
            handOver(owner, self, &ready);
            QMutexLocker l(&lock);
            if (error.isEmpty())
                error = why;
            return;
        }
        ready << HostSession::Resealed{f.path, out, f.was};
        bytes += f.size;
        if (ready.size() >= kFilesAtOnce || bytes >= kBytesAtOnce) {
            bytes = 0;
            if (!handOver(owner, self, &ready))
                return;
        }
    }
    handOver(owner, self, &ready);
}

Reseal::Reseal(HostSession *host, QObject *parent) : QObject(parent), m_host(host) {}

Reseal::~Reseal()
{
    if (m_run) {
        QMutexLocker l(&m_run->lock);
        m_run->stop = true;
        m_run->placed.wakeAll();
    }
    if (m_thread)
        m_thread->wait();
    if (m_run)
        pathsafety::removeTree(m_run->temp);
}

QStringList Reseal::encryptedOtherwise(const QString &folder, const QStringList &paths, const QStringList &recipients)
{
    const QSet<QString> ids = idsOf(recipients, nullptr);
    QStringList out;
    for (const QString &p : paths)
        if (classify(p).kind != PathKind::Marker && !fits(folder + QLatin1Char('/') + p, ids))
            out << p;
    return out;
}

void Reseal::start()
{
    if (m_run) {
        m_again = true;
        return;
    }
    m_again = false;
    m_complete = false;
    m_done = m_total = 0;
    auto run = std::make_shared<Run>();
    run->folder = m_host->folder();
    run->temp = run->folder + QStringLiteral("/livesync/reseal");
    QString why;
    if (m_host->backend() && !m_host->backend()->flushPending(true, &why)) {
        emit finished(false, why);
        return;
    }
    const vault::SealPlan plan = vault::planSeal(run->folder + QStringLiteral("/livesync/state.json"), &why);
    run->recipients = plan.recipients;
    run->publicKeys = plan.publicKeys;
    run->ids = idsOf(plan.recipients, &why);
    if (!plan.seals || plan.failed || run->ids.isEmpty()) {
        emit finished(false, why);
        return;
    }
    m_keys = plan.recipients;
    const Manifest files = m_host->manifest();
    for (const ManifestEntry &e : files.entries)
        if (classify(e.path).kind != PathKind::Marker)
            run->files << Run::File{e.path, e.sha256, e.size};
    pathsafety::removeTree(run->temp); // (of a run that was cut off)
    m_run = run;
    m_thread.reset(QThread::create([this, run] { run->work(this, run); }));
    connect(m_thread.get(), &QThread::finished, this, [this, run] { end(run); });
    m_thread->start(QThread::LowPriority);
}

void Reseal::place(const std::shared_ptr<Run> &run)
{
    if (run != m_run)
        return;
    ServiceScope scope; // the writes are the service's, not a window's
    QList<HostSession::Resealed> batch;
    {
        QMutexLocker l(&run->lock);
        batch = run->batch;
        run->batch.clear();
        m_total = run->left;
    }
    int replaced = 0;
    QString why;
    const bool ok = m_host->replaceSealed(batch, &replaced, &why);
    for (const HostSession::Resealed &r : std::as_const(batch))
        QFile::remove(r.file);
    m_done += int(batch.size());
    {
        QMutexLocker l(&run->lock);
        run->changed += replaced;
        if (!ok)
            run->error = why.isEmpty() ? QStringLiteral("the files could not be put in place") : why;
        run->waiting = false;
        run->placed.wakeAll();
    }
    emit progressed(m_done, m_total);
}

void Reseal::end(const std::shared_ptr<Run> &run)
{
    if (run != m_run)
        return;
    m_thread->wait();
    m_thread.release()->deleteLater(); // (this is called by it)
    m_run.reset();
    pathsafety::removeTree(run->temp);
    if (m_again) { // (the keys are others now)
        start();
        return;
    }
    if (!run->error.isEmpty()) {
        emit finished(false, run->error);
        return;
    }
    if (run->left > 0) { // files that were written meanwhile, or came: looked at once more, until nothing is left
        m_idle = run->changed > 0 ? 0 : m_idle + 1;
        if (m_idle >= 3) { // (another program writes in the folder, and the host's list of files is not the folder's)
            m_idle = 0;
            emit finished(false, QStringLiteral("the files were changed by another program"));
            return;
        }
        start();
        return;
    }
    m_idle = 0;
    m_complete = true;
    emit finished(true, QString());
}

} // namespace collab
} // namespace qb
