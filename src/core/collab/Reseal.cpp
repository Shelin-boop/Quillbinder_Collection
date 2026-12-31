#include "core/collab/Reseal.h"

#include "core/PathSafety.h"
#include "core/SyncSafety.h"
#include "core/collab/Gate.h"
#include "core/collab/PathClass.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Veil.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QThread>
#include <QWaitCondition>

#include <cstring>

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

// (Windows) A file that is put in place at that very moment, or that another program holds for itself (the virus scanner), cannot be opened:
// tried again for up to 1 s. This is the work's own thread, so nobody waits for it.
bool openPatiently(QFile &f)
{
    for (int tries = 0; !f.open(QIODevice::ReadOnly); ++tries) {
        if (tries >= 20 || !f.exists())
            return false;
        QThread::msleep(50);
    }
    return true;
}

// (Windows) A large file, read in pieces, and closed between them: a file that is being read can be neither replaced nor removed there, and
// the writer goes on meanwhile (as HostBackup does it for its early copies). One that has become another file in between cannot be read on.
class InPieces : public QIODevice
{
public:
    InPieces(const QString &path, const syncsafe::Stamp &stamp) : m_file(path), m_stamp(stamp) {}
    bool isSequential() const override { return true; }
    bool reset() override // 0.114.0: once more from the beginning (KeyRing::encryptFrom)
    {
        m_hash.reset();
        m_piece.clear();
        m_at = m_read = 0;
        return isOpen();
    }
    // the SHA-256 of the whole file (what nobody read of it is read now); empty when it could not be read
    QByteArray sha256()
    {
        char rest[4096];
        qint64 n = 0;
        while ((n = read(rest, sizeof(rest))) > 0) {
        }
        return n == 0 && m_read == m_stamp.size ? m_hash.result().toHex() : QByteArray();
    }

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        qint64 done = 0;
        while (done < maxSize) {
            if (m_at >= m_piece.size()) {
                const bool same = openPatiently(m_file) && m_stamp.sameAs(syncsafe::stampOf(m_file.fileName())) && m_file.seek(m_read);
                m_piece = same ? m_file.read(4 << 20) : QByteArray();
                const bool failed = !same || m_file.error() != QFileDevice::NoError;
                m_file.close();
                if (failed)
                    return -1;
                m_read += m_piece.size();
                m_hash.addData(m_piece);
                m_at = 0;
                if (m_piece.isEmpty())
                    break;
            }
            const qint64 n = qMin<qint64>(maxSize - done, m_piece.size() - m_at);
            std::memcpy(data + done, m_piece.constData() + m_at, size_t(n));
            m_at += n;
            done += n;
        }
        return done;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    QFile m_file;
    const syncsafe::Stamp m_stamp;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QByteArray m_piece;
    qint64 m_at = 0, m_read = 0;
};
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
    crypto::Error make(const File &f, const crypto::KeyRing &to, HostSession::Resealed *made);
    bool handOver(Reseal *owner, const std::shared_ptr<Run> &self, QList<HostSession::Resealed> *ready);
};

// f, encrypted to the other keys, in made->file; and all that the host needs to know to put it in place without reading either of them again
crypto::Error Reseal::Run::make(const File &f, const crypto::KeyRing &to, HostSession::Resealed *made)
{
    using crypto::Error;
    const QString from = folder + QLatin1Char('/') + f.path, out = made->file;
    const auto done = [&](const QByteArray &before) {
        made->known.before = before;
        made->known.sha = Manifest::fileSha256(out, &made->known.size).toLatin1();
        return before.isEmpty() || made->known.sha.isEmpty() ? Error::Io : Error::None;
    };
    QFile in(from);
    if (!openPatiently(in))
        return Error::Io;
    // Whether the file is encrypted is asked of the bytes that are read, never of a second look at it: one that could not be read for a moment
    // would be taken for a plain one, and be encrypted twice. One whose first bytes are damaged is no plain one either: it stays as it is, so
    // that the writer is told of it and not shown what is left of it as a text.
    if (made->read.size <= kInMemory) {
        QByteArray data = in.readAll();
        const bool whole = in.error() == QFileDevice::NoError && data.size() == made->read.size;
        in.close();
        if (!whole)
            return Error::Io;
        if (vault::hasDamagedStart(from, data.left(64)))
            return Error::Damaged;
        const QByteArray before = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
        Error e = Error::None;
        if (vault::isSealedData(data.left(64))) {
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            data = crypto::KeyRing::device().decrypt(data, &e);
        }
        if (e != Error::None)
            return e;
        QBuffer plain(&data);
        plain.open(QIODevice::ReadOnly);
        e = to.encryptFrom(plain, out, recipients);
        plain.close();
        crypto::wipe(data);
        return e == Error::None ? done(before) : e;
    }
    const QByteArray head = in.read(64);
    in.close();
    if (head.isEmpty())
        return Error::Io;
    if (vault::hasDamagedStart(from, head))
        return Error::Damaged;
    InPieces source(from, made->read);
    source.open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    if (!vault::isSealedData(head)) {
        const Error e = to.encryptFrom(source, out, recipients);
        return e == Error::None ? done(source.sha256()) : e;
    }
    const QString between = out + QStringLiteral(".part");
    veil::File plain(between);
    bool opened = plain.open(QIODevice::WriteOnly | QIODevice::Truncate);
    Error e = Error::Io;
    if (opened) {
        crypto::SharedRing ring; // (the window goes on saving and opening texts meanwhile)
        e = crypto::KeyRing::device().decryptTo(source, plain, [&ring] { ring.between(); });
    }
    plain.close();
    if (e == Error::None)
        e = plain.open(QIODevice::ReadOnly) ? to.encryptFrom(plain, out, recipients) : Error::Io;
    plain.close();
    veil::remove(between);
    return e == Error::None ? done(source.sha256()) : e;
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
    QString unreadable;
    for (const File &f : std::as_const(todo)) {
        {
            QMutexLocker l(&lock);
            if (stop)
                return;
        }
        const QString from = folder + QLatin1Char('/') + f.path;
        HostSession::Resealed made{f.path, temp + QLatin1Char('/') + QString::number(++n), f.was, syncsafe::stampOf(from), {}};
        if (const crypto::Error e = make(f, to, &made); e != crypto::Error::None) {
            QFile::remove(made.file);
            // (written or removed by somebody just now: it is looked at again in the next run)
            if (!made.read.exists || syncsafe::changedSince(made.read, from))
                continue;
            const QString why = QStringLiteral("%1: %2").arg(f.path, crypto::errorText(e));
            // a file that nobody can read any more does not keep the others from being encrypted; the first one is told at the end
            if (e == crypto::Error::Damaged || e == crypto::Error::Unprotected || e == crypto::Error::NoSecretKey) {
                if (unreadable.isEmpty())
                    unreadable = why;
                continue;
            }
            handOver(owner, self, &ready);
            QMutexLocker l(&lock);
            if (error.isEmpty())
                error = why;
            return;
        }
        ready << made;
        bytes += f.size;
        if (ready.size() >= kFilesAtOnce || bytes >= kBytesAtOnce) {
            bytes = 0;
            if (!handOver(owner, self, &ready))
                return;
        }
    }
    handOver(owner, self, &ready);
    QMutexLocker l(&lock);
    if (error.isEmpty())
        error = unreadable;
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
