#include "core/collab/ProjectHostBackend.h"

#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/collab/Gate.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/Vault.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <cstdio>
#include "core/TestSwitches.h"
#include <QFileInfo>
#include <QSet>

namespace qb {
namespace collab {

struct ProjectHostBackend::SealJob {
    Project::StagedIndex state;
    vault::SealPlan plan;
    QByteArray sealed, sha;
    QString sealedSha; // of the sealed bytes: the file as the replicas get it
    QString error;
    bool ok = false;
    std::atomic<bool> done{false};
};

ProjectHostBackend::ProjectHostBackend(const QString &folder) : m_folder(folder)
{
    bool ok = false;
    const int idle = QB_TEST_ENV("QB_LS_COUNTS_IDLE_MS").toInt(&ok);
    if (ok && idle > 0)
        m_idleMs = idle;
    const int mx = QB_TEST_ENV("QB_LS_COUNTS_MAX_MS").toInt(&ok);
    if (ok && mx > 0)
        m_maxMs = mx;
    m_countsTimer.setSingleShot(true);
    QObject::connect(&m_countsTimer, &QTimer::timeout, &m_countsTimer, [this] { startSeal(); });
    m_saveAgain.setSingleShot(true);
    QObject::connect(&m_saveAgain, &QTimer::timeout, &m_saveAgain, [this] { saveByItself(); });
}

ProjectHostBackend::~ProjectHostBackend()
{
    QString why;
    flushPending(false, &why); // nothing of the counts is lost when the project closes
}

void ProjectHostBackend::setCountsDelays(int idleMs, int maxMs)
{
    m_idleMs = qMax(1, idleMs);
    m_maxMs = qMax(m_idleMs, maxMs);
}

bool ProjectHostBackend::hasPendingCounts() const { return m_project && (m_project->hasStagedIndex() || m_job); }

void ProjectHostBackend::armCountsTimer(bool backOff)
{
    if (backOff) { // a write that failed: not again at once (a full disk would be tried every 2 seconds)
        m_countsTimer.start(m_maxMs);
        return;
    }
    if (!m_pendingSince.isValid())
        m_pendingSince.start();
    const int left = qMax(0, m_maxMs - int(m_pendingSince.elapsed()));
    m_countsTimer.start(qMin(m_idleMs, left));
}

void ProjectHostBackend::startSeal()
{
    if (m_job || !m_project || !m_project->hasStagedIndex() || m_held)
        return; // (a seal in flight re-arms the timer when it is done; hold() does when the host goes on)
    ServiceScope scope; // this runs from a timer: the gate must see the service, not the window of this device
    auto job = std::make_shared<SealJob>();
    job->state = m_project->stagedIndex();
    QString why;
    job->plan = vault::planSeal(m_project->indexFilePath(), &why);
    m_pendingSince.invalidate();
    m_job = job;
    m_thread.reset(QThread::create([job] {
        job->sha = QCryptographicHash::hash(job->state.bytes, QCryptographicHash::Sha256);
        job->sealed = job->state.bytes;
        job->ok = vault::sealWith(job->plan, job->sealed, &job->error);
        job->sealedSha = QString::fromLatin1(QCryptographicHash::hash(job->sealed, QCryptographicHash::Sha256).toHex());
        job->done = true;
    }));
    QObject::connect(m_thread.get(), &QThread::finished, &m_countsTimer, [this] { finishSeal(true); });
    m_thread->start();
}

void ProjectHostBackend::finishSeal(bool publish)
{
    if (!m_job || !m_job->done)
        return;
    std::shared_ptr<SealJob> job = std::move(m_job);
    m_job.reset();
    if (m_thread) {
        m_thread->wait();
        m_thread.reset();
    }
    if (!m_project)
        return;
    ServiceScope scope; // the write is the service's, not a window's
    QElapsedTimer spent;
    spent.start();
    QString err;
    // (a full save since the state was staged made the file newer: placeIndex then refuses and nothing is written or told)
    const bool placed = job->ok && !m_held && m_project->placeIndex(job->state, job->sealed, job->sha, &err);
    if (placed && publish && m_publisher) {
        QString pubErr;
        if (!m_publisher(job->sealedSha, job->sealed.size(), &pubErr))
            std::fprintf(stderr, "Live Sync: the project file's counts could not be published: %s\n", qPrintable(pubErr));
    }
    if (placed)
        m_derivedUs << spent.nsecsElapsed() / 1000;
    const bool failed = !placed && !m_held && (!job->ok || !err.isEmpty());
    if (failed)
        std::fprintf(stderr, "Live Sync: the project file's counts were not written: %s\n", qPrintable(job->ok ? err : job->error));
    crypto::wipe(job->state.bytes);
    if (m_project->hasStagedIndex() && !m_held)
        armCountsTimer(failed); // (newer commits came while the seal ran, or the write is tried again later)
}

bool ProjectHostBackend::flushPending(bool publish, QString *error)
{
    m_countsTimer.stop();
    if (m_thread)
        m_thread->wait();
    if (m_job)
        finishSeal(publish);
    m_countsTimer.stop();
    if (!m_project || !m_project->hasStagedIndex() || m_held) // (held: only counts, and the next host has them from the texts)
        return true;
    ServiceScope scope;
    const Project::StagedIndex state = m_project->stagedIndex();
    QString why;
    vault::SealPlan plan = vault::planSeal(m_project->indexFilePath(), &why);
    QByteArray sealed = state.bytes;
    const QByteArray sha = QCryptographicHash::hash(state.bytes, QCryptographicHash::Sha256);
    bool ok = vault::sealWith(plan, sealed, &why) && m_project->placeIndex(state, sealed, sha, &why);
    crypto::wipe(const_cast<QByteArray &>(state.bytes));
    m_pendingSince.invalidate();
    if (!ok) {
        if (error)
            *error = why;
        return false;
    }
    if (publish && m_publisher)
        return m_publisher(QString::fromLatin1(QCryptographicHash::hash(sealed, QCryptographicHash::Sha256).toHex()), sealed.size(), error);
    return true;
}

bool ProjectHostBackend::settle(QString *error)
{
    if (!flushPending(true, error))
        return false;
    if (m_project && m_project->hasUnsavedChanges() && !saveByItself()) {
        if (error)
            *error = QStringLiteral("the project file could not be written or told");
        return false;
    }
    return true;
}

void ProjectHostBackend::hold(bool on)
{
    const bool was = m_held;
    HostBackend::hold(on);
    if (!was || on || !m_project)
        return; // (what comes due while it is held waits)
    if (m_project->hasStagedIndex())
        armCountsTimer();
    if (m_project->hasUnsavedChanges())
        m_saveAgain.start(m_idleMs);
}

bool ProjectHostBackend::open(QString *error)
{
    ServiceScope scope;
    m_project = Project::open(m_folder, error);
    if (!m_project)
        return false;
    m_project->primeIndexCache(); // the first commit pays for no decryption
    m_project->setTimedSave([this] { saveByItself(); });
    return true;
}

// (0.111.0) A change that the Project made by itself came due for saving. Before, its own timer wrote the project file and nobody was
// told: the host went on offering the file with the hash it had before, so a device that needed it (one that joined on a day after
// the first) was sent bytes that did not fit and could not finish its copy, until somebody wrote something.
bool ProjectHostBackend::saveByItself()
{
    if (!m_project || m_held)
        return !m_held;
    ServiceScope scope;
    QString err;
    bool ok = m_project->autosave(&err);
    if (ok && m_publisher)
        ok = m_publisher(QString(), -1, &err); // (nothing is told when the file is what the replicas have)
    if (!ok) {
        std::fprintf(stderr, "Live Sync: the project file of the host could not be written or told: %s\n", qPrintable(err));
        m_saveAgain.start(m_maxMs);
    }
    return ok;
}

void ProjectHostBackend::sameContentWritten(const QStringList &paths)
{
    if (!m_project)
        return;
    for (const QString &p : paths)
        if (classify(p).kind == PathKind::Index) {
            ServiceScope scope;
            m_project->acknowledgeIndexOnDisk(); // (nothing is held back in memory just now: HostSession::replaceSealed)
        }
}

QStringList ProjectHostBackend::derivedPaths() const { return {QStringLiteral("contents-by-title.txt")}; }

bool ProjectHostBackend::afterCommit(const OpList &ops, const QStringList &putPaths, const QStringList &removedPaths, QString *error)
{
    if (!m_project) {
        if (error)
            *error = QStringLiteral("the host's project is not open");
        return false;
    }
    ServiceScope scope; // the writes below are the service's, not a window's
    QString err;
    bool structural = false;
    for (const Op &op : ops)
        structural = structural || op.kind != Op::ItemFields;
    bool reopen = false;
    bool indexTouched = !ops.isEmpty(); // the project file on disk changed only when operations were applied or it was put
    for (const QString &p : putPaths + removedPaths)
        indexTouched = indexTouched || classify(p).kind == PathKind::Index;
    if (!ops.isEmpty() && !applyToProject(m_project.get(), ops, &err))
        reopen = true; // the model could not follow: it is made again from the file the host wrote
    QSet<QString> docIds, noteIds;
    bool objects = false;
    for (const QString &p : putPaths + removedPaths) {
        const PathInfo info = classify(p);
        if (info.kind == PathKind::Text || info.kind == PathKind::MediaFile)
            docIds.insert(info.id);
        else if (info.kind == PathKind::Notes)
            noteIds.insert(info.id);
        else if (info.kind == PathKind::Object || info.kind == PathKind::ObjectSchema || info.kind == PathKind::ObjectImage)
            objects = true;
    }
    for (const Op &op : ops)
        if (op.kind == Op::ItemCreate)
            docIds.insert(op.id);
    if (reopen) {
        // HostSession wrote the new project file already: it is taken as the file's state first, so that no older state is placed over it
        m_project->acknowledgeIndexOnDisk();
        flushPending(false, nullptr);
        m_project.reset();
        m_project = Project::open(m_folder, &err);
        if (!m_project) {
            if (error)
                *error = err;
            return false;
        }
        m_project->primeIndexCache();
        m_project->setTimedSave([this] { saveByItself(); });
        structural = true;
    } else {
        // a commit of texts alone leaves the project file as the last save wrote it: reading and hashing a large file again
        // would cost time per commit (0.100.0, item 132)
        if (indexTouched)
            m_project->acknowledgeIndexOnDisk();
        DocumentStore *store = m_project->docs();
        if (store) {
            for (const QString &id : docIds | noteIds)
                if (m_project->item(id))
                    store->reload(id);
            for (const QString &id : docIds)
                if (m_project->item(id))
                    store->recount(id);
        }
        if (objects && m_project->objects())
            m_project->objects()->load();
    }
    QString saveErr;
    // a commit of texts alone changes only the counts and modified times of the documents (and today's line of the history) in
    // the project file: those places are patched into the bytes the Project wrote last, not the whole file built, read, hashed
    // and written again (about 0.2 s at 1,000 documents; 0.100.0, item 132). Binder operations and index paths save in full.
    bool ok = false;
    if (!structural && ops.isEmpty() && !reopen && !indexTouched) {
        QStringList ids;
        for (const QString &id : docIds)
            ids << id;
        if (m_project->indexIsSealed()) {
            // the file is sealed whole: the counts wait in memory and are written, sealed on a thread of their own, a little later
            ok = m_project->stageIndexCounts(ids) && m_project->autosave(&saveErr);
            if (ok)
                armCountsTimer();
        } else {
            ok = m_project->patchIndexCounts(ids, nullptr) && m_project->autosave(&saveErr); // (autosave: what else a save writes)
        }
    }
    if (!ok) {
        ok = m_project->save(&saveErr);
        if (ok && !m_project->hasStagedIndex() && !m_job) {
            m_countsTimer.stop(); // the whole file was written: nothing is held back
            m_pendingSince.invalidate();
        }
    }
    if (!ok && error)
        *error = saveErr;
    // the list of documents follows the binder: it is written whenever the structure changed, or a title (0.111.0)
    if (structural || !ops.isEmpty() || !QFileInfo::exists(m_project->titleListFile())) {
        const QByteArray list = m_project->titleListText().toUtf8();
        QByteArray cur;
        if (!(vault::readFile(m_project->titleListFile(), &cur) && cur == list)) {
            QString why;
            if (!safesave::writeFile(m_project->titleListFile(), list, &why) && error && ok)
                *error = why, ok = false;
        }
    }
    return ok;
}

} // namespace collab
} // namespace qb
