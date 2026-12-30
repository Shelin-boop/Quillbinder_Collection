#include "ui/AiDownloads.h"

#include "AppInfo.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/VoiceEngine.h"
#include "core/ReadAloud.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

namespace qb {

namespace {
constexpr qint64 kEngineLimit = 1024LL * 1024 * 1024;   // an engine package is far smaller; more is not ours

QString okMarker(const QString &dir, const QString &name) { return dir + QStringLiteral("/.") + name + QStringLiteral(".ok"); }

QString engineName(const QString &engineId)
{
    if (engineId == ai::voiceEngineId())
        return QCoreApplication::translate("qb::AiDownloads", "Small Voices Engine");
    return engineId == ai::handwritingEngineId() ? QCoreApplication::translate("qb::AiDownloads", "Handwriting Engine")
                                                 : QCoreApplication::translate("qb::AiDownloads", "AI Engine");
}

// audit MODELS-8: hashing several GB never runs in the window's thread: these helpers run in a thread of their own (checkInThread). They
// stop (false) when `cancel` is set, and report the bytes done through `progress` now and then.
struct HashJob {
    const std::atomic<bool> *cancel = nullptr;
    std::function<void(qint64)> progress;   // (bytes done since the start of the job; called from the thread)
    qint64 done = 0, since = 0;
    void add(qint64 n)
    {
        done += n;
        since += n;
        if (since >= (4 << 20)) {
            since = 0;
            if (progress)
                progress(done);
        }
    }
    bool cancelled() const { return cancel && cancel->load(); }
};

bool sha256Of(const QString &path, QString *hex, HashJob *job = nullptr)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (;;) {
        if (job && job->cancelled())
            return false;
        const QByteArray chunk = f.read(1 << 20);
        if (chunk.isEmpty())
            break;
        h.addData(chunk);
        if (job)
            job->add(chunk.size());
    }
    if (f.error() != QFileDevice::NoError)
        return false;
    *hex = QString::fromLatin1(h.result().toHex());
    return true;
}
// the SHA-256 of a part of a file (0.100.0: a part of a file in parts that was fetched before the stop)
bool sha256OfRegion(const QString &path, qint64 offset, qint64 length, QString *hex, HashJob *job = nullptr)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(offset))
        return false;
    QCryptographicHash h(QCryptographicHash::Sha256);
    qint64 left = length;
    while (left > 0) {
        if (job && job->cancelled())
            return false;
        const QByteArray chunk = f.read(qMin<qint64>(left, 1 << 20));
        if (chunk.isEmpty())
            return false;
        h.addData(chunk);
        left -= chunk.size();
        if (job)
            job->add(chunk.size());
    }
    *hex = QString::fromLatin1(h.result().toHex());
    return true;
}

// 0.100.0 (item 140): a speech model that fails to download says where else a model can come from
QString withAddonHint(const QString &modelId, const QString &message)
{
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(modelId);
    if (!m || !m->is(QStringLiteral("asr")))
        return message;
    return message + QLatin1Char(' ') + QCoreApplication::translate("qb::AiDownloads", "Another model can be installed via add-on.");
}
} // namespace

AiDownloads &AiDownloads::instance()
{
    static AiDownloads *d = new AiDownloads;   // lives as long as the program
    return *d;
}

AiDownloads::AiDownloads(QObject *parent) : QObject(parent) {}

AiDownloads::~AiDownloads()
{
    m_cancelled = true;   // a check in its thread ends at the next block
    if (m_checkThread)
        m_checkThread->wait();
}

// MODELS-8: `work` runs in a thread of its own (it gets nothing of this object but m_cancelled); `done` gets its answer in this
// object's thread. busy() stays true meanwhile (m_job is set), so no second job starts.
void AiDownloads::checkInThread(std::function<QVariant()> work, std::function<void(const QVariant &)> done)
{
    auto result = std::make_shared<QVariant>();
    QThread *t = QThread::create([result, work] { *result = work(); });
    m_checkThread = t;
    m_checking = true;
    emit checkingChanged(m_job, true);
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(t, &QThread::finished, this, [this, result, done] {
        m_checking = false;
        emit checkingChanged(m_job, false);
        done(*result);
    });
    t->start();
}

QNetworkReply *AiDownloads::get(const QString &url, qint64 resumeFrom)
{
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    QNetworkRequest req{QUrl(url)};
    // as the check for updates: the program's name as the sender's name, nothing about this computer, no cookies
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral(QB_APP_NAME));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setTransferTimeout(60000);   // no data for a minute: the connection is gone
    if (resumeFrom > 0)   // 0.100.0 (AU-08): a stopped download goes on where it stopped
        req.setRawHeader("Range", QByteArrayLiteral("bytes=") + QByteArray::number(resumeFrom) + '-');
    ++m_requests;
    return m_net->get(req);
}

bool AiDownloads::installEngineFile(const QString &engineId, const QString &file, bool allowUnsigned, QString *error,
                                    bool *unsignedPackage)
{
    auto failed = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (unsignedPackage)
        *unsignedPackage = false;
    const addons::PackageInfo info = addons::inspect(file);
    if (!info.isValid())
        return failed(info.error);
    if (info.manifest.kind != QLatin1String("addon") || info.manifest.id != engineId)
        return failed(QCoreApplication::translate("qb::AiDownloads", "%1 is not a package of the %2.")
                          .arg(QFileInfo(file).fileName(), engineName(engineId)));
    if (unsignedPackage)
        *unsignedPackage = !info.trusted() && info.signature != signing::State::Invalid;
    const addons::Unsigned policy = allowUnsigned ? addons::Unsigned::AllowAddons : addons::Unsigned::Refuse;
    const QString problem = addons::trustProblem(info, policy);
    if (!problem.isEmpty())
        return failed(problem);
    QStringList log;
    QString why;
    bool restart = false;
    if (!addons::install(file, &log, &why, &restart, policy))
        return failed(why);
    ai::Engine::instance().packageChanged();
    return true;
}

void AiDownloads::installEngine(const QString &engineId)
{
    if (busy()) {
        emit finished(engineId, false, tr("Another download is running."));
        return;
    }
    const QString url = ai::engineAddress(engineId);
    m_job = engineId;
    m_engineJob = true;
    m_cancelled = false;
    m_pieces.clear();
    // audit MODELS-6: a folder of our own with a random name and mode 0700 (QTemporaryDir): another account cannot have prepared it
    // (a link in it would have led the download into a file of the writer), and it cannot swap the package after it was checked
    m_engineDir = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/quillbinder-engine-XXXXXX"));
    if (!m_engineDir->isValid()) {
        m_engineDir.reset();
        m_job.clear();
        m_engineJob = false;
        emit finished(engineId, false, tr("A folder for the download could not be made."));
        return;
    }
    const QString dir = m_engineDir->path();
    // (Android 0.109.0, items 354 and 355) the APK is the full version: it carries the engine packages in assets/full-addons (installed
    // at the first start of a version), which the APK's own signature covers; "Install the Engine" and "Install Again" take that
    // package, with nothing to download (the release has no engine files of its own). Test builds: QB_AI_ENGINE_BUNDLED names a
    // folder in place of the APK's; QB_AI_ENGINE_SOURCE (a release to download from) comes first.
    const QString bundledDir = QB_TEST_ENV_SET("QB_AI_ENGINE_BUNDLED") ? QB_TEST_ENV("QB_AI_ENGINE_BUNDLED") : QStringLiteral("assets:/full-addons");
    const QString bundled = bundledDir + QLatin1Char('/') + ai::engineAsset(engineId);
    if (QFile::exists(bundled) && !QB_TEST_ENV_SET("QB_AI_ENGINE_SOURCE")) {
        const QString copy = dir + QLatin1Char('/') + ai::engineAsset(engineId);
        QString why;
        bool ok = QFile::copy(bundled, copy);
        if (!ok)
            why = tr("The engine could not be taken from the app.");
        else
            ok = installEngineFile(engineId, copy, true, &why);
        QFile::remove(copy);
        // (as a download ends: after this call has returned)
        QTimer::singleShot(0, this, [this, ok, why] { finish(ok, ok ? tr("%1 is installed.").arg(engineName(m_job)) : why); });
        return;
    }
    Piece p;
    p.url = url;
    p.target = dir + QLatin1Char('/') + ai::engineAsset(engineId);
    p.finalName = ai::engineAsset(engineId);
    m_pieces << p;
    m_doneBefore = 0;
    m_total = 0;   // not known before the answer
    nextPiece();
}

void AiDownloads::download(const QString &modelId)
{
    if (busy()) {
        emit finished(modelId, false, tr("Another download is running."));
        return;
    }
    const ai::CatalogModel *m = ai::Catalog::builtIn().model(modelId);
    if (!m) {
        emit finished(modelId, false, tr("The model %1 is not in the catalog.").arg(modelId));
        return;
    }
    const QString problem = ai::downloadProblem(*m);
    if (!problem.isEmpty()) {
        emit finished(modelId, false, withAddonHint(modelId, problem));
        return;
    }
    const QString dir = ai::modelDir(m->id);
    if (!QDir().mkpath(dir)) {
        emit finished(modelId, false, withAddonHint(modelId, tr("%1 could not be made.").arg(QDir::toNativeSeparators(dir))));
        return;
    }
    m_job = modelId;
    m_engineJob = false;
    m_cancelled = false;
    m_pieces.clear();
    m_doneBefore = 0;
    m_total = 0;
    emit started(modelId);
    // pass 1 (quick): what an earlier download left is bound to its file; the parts that would be checked again are listed
    struct Check {
        QString part;
        qint64 start = 0, size = 0;
        QString sha256;
    };
    QList<QList<Check>> perFile;
    for (const ai::CatalogFile &f : m->files) {
        const QString target = dir + QLatin1Char('/') + f.name;
        if (QFileInfo::exists(okMarker(dir, f.name)) && QFileInfo(target).size() == f.size)
            continue;
        QFile::remove(okMarker(dir, f.name));
        {
            const QString binding = target + QStringLiteral(".part.for");
            const QByteArray want = f.sha256.toLatin1() + '\n';
            QFile b(binding);
            const bool same = b.open(QIODevice::ReadOnly) && b.readAll() == want;
            b.close();
            if (!same) {
                QFile::remove(target + QStringLiteral(".part"));
                if (b.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    b.write(want);
            }
        }
        const QList<ai::CatalogFile> parts = f.parts.isEmpty() ? QList<ai::CatalogFile>{f} : f.parts;
        const qint64 have = QFileInfo(target + QStringLiteral(".part")).size();
        QList<Check> list;
        qint64 filePos = 0;
        for (int i = 0; i < parts.size() && parts.size() > 1 && i < parts.size() - 1; ++i) {
            const qint64 start = filePos;
            filePos += parts[i].size;
            if (have < filePos)
                break;
            list << Check{target + QStringLiteral(".part"), start, parts[i].size, parts[i].sha256};
        }
        if (!list.isEmpty())
            perFile << list;
    }
    if (perFile.isEmpty()) {
        planPieces(m, {});
        return;
    }
    // MODELS-8: the finished parts' SHA-256 is worked out in a thread of its own (the first part that does not fit ends a file's list)
    const std::atomic<bool> *cancel = &m_cancelled;
    checkInThread(
        [perFile, cancel]() -> QVariant {
            QVariantMap verified;
            HashJob hj;
            hj.cancel = cancel;
            for (const QList<Check> &list : perFile)
                for (const Check &c : list) {
                    QString hex;
                    const bool ok = sha256OfRegion(c.part, c.start, c.size, &hex, &hj) && hex == c.sha256;
                    verified.insert(c.part + QLatin1Char('@') + QString::number(c.start), ok);
                    if (!ok)
                        break;
                }
            return verified;
        },
        [this, m](const QVariant &answer) {
            if (m_cancelled) {
                finish(false, tr("The download was cancelled."));
                return;
            }
            QHash<QString, bool> verified;
            const QVariantMap map = answer.toMap();
            for (auto it = map.cbegin(); it != map.cend(); ++it)
                verified.insert(it.key(), it.value().toBool());
            planPieces(m, verified);
        });
}

// pass 2 of download(): the pieces that are still to be fetched; `verified`: the finished parts whose SHA-256 was checked
void AiDownloads::planPieces(const ai::CatalogModel *m, const QHash<QString, bool> &verified)
{
    const QString dir = ai::modelDir(m->id);
    for (const ai::CatalogFile &f : m->files) {
        const QString target = dir + QLatin1Char('/') + f.name;
        if (QFileInfo::exists(okMarker(dir, f.name)) && QFileInfo(target).size() == f.size)
            continue;   // checked in an earlier download that stopped later
        const QList<ai::CatalogFile> parts = f.parts.isEmpty() ? QList<ai::CatalogFile>{f} : f.parts;
        qint64 have = QFileInfo(target + QStringLiteral(".part")).size();
        qint64 filePos = 0;
        bool skipping = parts.size() > 1;
        for (int i = 0; i < parts.size(); ++i) {
            const qint64 start = filePos;
            filePos += parts[i].size;
            m_total += parts[i].size;
            if (skipping && i < parts.size() - 1 && have >= filePos) {   // (the last part always goes through the piece, which places the file)
                if (verified.value(target + QStringLiteral(".part@") + QString::number(start), false)) {
                    m_doneBefore += parts[i].size;
                    continue;
                }
                QFile(target + QStringLiteral(".part")).resize(start);   // this part and what follows are fetched again
                have = start;
            }
            skipping = false;
            Piece p;
            p.url = ai::fileAddress(*m, parts[i]);
            p.target = target + QStringLiteral(".part");
            p.size = parts[i].size;
            p.sha256 = parts[i].sha256;
            p.fileOffset = start;
            p.first = i == 0;
            p.last = i == parts.size() - 1;
            p.wholeSize = f.size;
            p.wholeSha256 = f.sha256;
            p.finalName = f.name;
            m_pieces << p;
        }
    }
    nextPiece();
}

bool AiDownloads::ensureVoicePack(const QString &language)
{
    if (busy())
        return false;
    const ai::CatalogModel *p = readaloud::voicePackWanted(language);
    if (!p)
        return false;
    download(p->id);
    return true;
}

bool AiDownloads::ensureStylePack(const QString &language)
{
    if (busy())
        return false;
    const ai::CatalogModel *p = readaloud::stylePackWanted(language);
    if (!p)
        return false;
    download(p->id);
    return true;
}

bool AiDownloads::startPacks(const QString &language)
{
    return !m_packProblems.contains(language) && (ensureVoicePack(language) || ensureStylePack(language));
}

bool AiDownloads::ensureReadAloudPacks(const QString &language, bool again)
{
    const bool wanted = readaloud::voicePackWanted(language) || readaloud::stylePackWanted(language);
    if (again || !wanted)
        m_packProblems.remove(language);
    if (!wanted || m_packProblems.contains(language))
        return false;
    if (busy()) {
        // (after this download; a pack of the same language that is being fetched now is followed by the other one anyway)
        m_packsNext = m_job == readaloud::voicePackId(language) || m_job == readaloud::stylePackId(language) ? QString() : language;
        return false;
    }
    return startPacks(language);
}

AiDownloads::Voices AiDownloads::voicesState(const QString &language, QString *why) const
{
    if (!readaloud::voicePackWanted(language) && !readaloud::stylePackWanted(language))
        return Voices::Complete;
    if (busy() && (m_job == readaloud::voicePackId(language) || m_job == readaloud::stylePackId(language)))
        return Voices::Coming;
    if (busy() && m_packsNext == language)
        return Voices::Queued;
    const auto problem = m_packProblems.constFind(language);
    if (problem == m_packProblems.constEnd())
        return Voices::Missing;
    if (why)
        *why = *problem;
    return problem->isEmpty() ? Voices::Stopped : Voices::Failed;
}

QString AiDownloads::voicesText(const QString &language) const
{
    const QString name = language == QLatin1String("de") ? tr("German") : tr("English");
    QString why;
    switch (voicesState(language, &why)) {
    case Voices::Coming: return tr("The voices for %1 are being downloaded. Read Aloud can read as soon as they are there.").arg(name);
    case Voices::Queued: return tr("The voices for %1 are missing. Their download begins after the one that is running now.").arg(name);
    case Voices::Stopped: return tr("The voices for %1 are missing: their download was stopped.").arg(name);
    case Voices::Failed: return tr("The voices for %1 are missing. %2").arg(name, why);
    case Voices::Complete:
    case Voices::Missing: break;
    }
    return tr("The voices for %1 are missing.").arg(name);
}

void AiDownloads::cancel()
{
    if (!busy())
        return;
    m_cancelled = true;
    if (m_reply)
        m_reply->abort();
}

void AiDownloads::nextPiece()
{
    if (m_cancelled) {
        finish(false, tr("The download was cancelled."));
        return;
    }
    if (m_pieces.isEmpty()) {
        if (m_engineJob)
            return;   // the engine job ends in its piece's handler
        // every file is checked: the model counts as installed
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(m_job);
        const QString dir = ai::modelDir(m_job);
        QFile marker(dir + QStringLiteral("/.checked"));
        if (!m || !marker.open(QIODevice::WriteOnly)) {
            finish(false, tr("%1 could not be written.").arg(QDir::toNativeSeparators(dir)));
            return;
        }
        marker.write(QByteArrayLiteral("checked\n"));
        marker.close();
        if (m->is(QStringLiteral("voicepack"))) {
            QString why;
            if (!readaloud::installVoicePackModel(*m, &why)) {
                QFile::remove(marker.fileName());
                finish(false, why);
                return;
            }
        }
        if (m->is(QStringLiteral("stylepack"))) {   // 0.100.0 (audit MODELS-4): the style clips are unpacked like the voices
            QString why;
            if (!readaloud::installStylePackModel(*m, &why)) {
                QFile::remove(marker.fileName());
                finish(false, why);
                return;
            }
        }
        for (const ai::CatalogFile &f : m->files)
            QFile::remove(okMarker(dir, f.name));
        finish(true, tr("%1 is installed.").arg(m->title));
        return;
    }
    const Piece p = m_pieces.first();
    if (p.url.startsWith(QLatin1String("https://")) && !QSslSocket::supportsSsl()) {
        finish(false, tr("This copy of %1 cannot make a secure connection, so it cannot download. Download the current "
                         "AppImage once from the project's page.").arg(QStringLiteral(QB_APP_NAME)));
        return;
    }
    // 0.100.0 (AU-08): an earlier, stopped download of this piece is continued (HTTP Range); its bytes go into the hash first
    qint64 resume = 0;
    if (!m_engineJob) {
        resume = QFileInfo(p.target).exists() ? QFileInfo(p.target).size() - p.fileOffset : 0;
        if (resume < 0 || (p.size > 0 && resume >= p.size))
            resume = 0;
    }
    m_file.close();
    m_file.setFileName(p.target);
    // the engine's file is new in its private folder: opened only when it does not exist (a link is never followed)
    if (!m_file.open(m_engineJob ? QIODevice::ReadWrite | QIODevice::NewOnly : QIODevice::ReadWrite)
        || !m_file.resize(p.fileOffset + resume)) {
        finish(false, tr("%1 could not be written.").arg(QDir::toNativeSeparators(p.target)));
        return;
    }
    m_hash.reset();
    if (resume > 0) {
        // MODELS-8: what was kept goes into the hash in a thread of its own (its own file handle), the window stays free, Cancel works
        const QString path = p.target;
        const qint64 offset = p.fileOffset;
        QCryptographicHash *hash = &m_hash;
        const std::atomic<bool> *cancel = &m_cancelled;
        const QString job = m_job;
        const qint64 before = m_doneBefore, total = m_total;
        QPointer<AiDownloads> self(this);
        checkInThread(
            [path, offset, resume, hash, cancel, job, before, total, self]() -> QVariant {
                QFile in(path);
                if (!in.open(QIODevice::ReadOnly) || !in.seek(offset))
                    return false;
                HashJob hj;
                hj.cancel = cancel;
                hj.progress = [self, job, before, total](qint64 done) {
                    if (self)
                        QMetaObject::invokeMethod(self.data(), [self, job, before, done, total] {
                            if (self)
                                emit self->progress(job, before + done, total);
                        }, Qt::QueuedConnection);
                };
                qint64 left = resume;
                while (left > 0) {
                    if (hj.cancelled())
                        return false;
                    const QByteArray chunk = in.read(qMin<qint64>(left, 1 << 20));
                    if (chunk.isEmpty())
                        return false;
                    hash->addData(chunk);
                    left -= chunk.size();
                    hj.add(chunk.size());
                }
                return true;
            },
            [this, p, resume](const QVariant &ok) {
                if (m_cancelled) {
                    m_file.close();
                    finish(false, tr("The download was cancelled."));
                    return;
                }
                qint64 r = resume;
                if (!ok.toBool()) {   // the kept part cannot be read: from the start
                    m_hash.reset();
                    m_file.resize(p.fileOffset);
                    r = 0;
                }
                startPiece(p, r);
            });
        return;
    }
    startPiece(p, 0);
}

void AiDownloads::startPiece(const Piece &p, qint64 resume)
{
    if (!busy())
        return;
    m_file.seek(p.fileOffset + resume);
    m_pieceDone = resume;
    m_resume = resume;
    m_rangeChecked = false;
    m_badRange = false;
    m_badStatus = false;
    m_tooLarge = false;
    if (resume > 0)
        emit progress(m_job, m_doneBefore + m_pieceDone, m_total);
    QNetworkReply *reply = get(p.url, resume);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, p] {
        if (m_badStatus) {   // an error answer: its page is never written anywhere
            reply->readAll();
            return;
        }
        if (!m_rangeChecked) {
            m_rangeChecked = true;
            const int st = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool local = reply->url().isLocalFile();
            // audit MODELS-5: only 200 (the whole file) and 206 (the rest) bring file bytes; any other answer (429, 502, 503 with a
            // small page, 404 ...) is dropped before one byte of it reaches the kept part
            const qint64 announced = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (!local && p.size <= 0 && p.limit > 0 && announced > p.limit) {   // audit BUILTIN-6: refused before one byte is written
                m_tooLarge = true;
                reply->abort();
                return;
            }
            if (!local && st != 200 && st != 206) {
                m_badStatus = true;
                reply->readAll();
                return;
            }
            if (m_resume > 0 && st == 206) {
                // the server must go on at the byte asked for, in the file whose size the catalog names
                const QByteArray cr = reply->rawHeader("Content-Range");   // "bytes 100-999/1000"
                const QByteArray from = cr.mid(cr.indexOf(' ') + 1).split('-').value(0).trimmed();
                const QByteArray total = cr.mid(cr.indexOf('/') + 1).trimmed();
                const bool wrongTotal = p.size > 0 && cr.contains('/') && total != "*" && total.toLongLong() != p.size;
                if (!cr.isEmpty() && (from.toLongLong() != m_resume || wrongTotal)) {
                    m_badRange = true;
                    reply->abort();
                    return;
                }
            } else if (m_resume > 0) {
                // the server (or the file) does not do ranges: the whole file comes again, from the start
                m_file.resize(p.fileOffset);
                m_file.seek(p.fileOffset);
                m_hash.reset();
                m_pieceDone = 0;
                m_resume = 0;
            }
        }
        const QByteArray chunk = reply->readAll();
        m_pieceDone += chunk.size();
        const qint64 limit = p.size > 0 ? p.size : p.limit > 0 ? p.limit : kEngineLimit;
        if (m_pieceDone > limit || m_file.write(chunk) != chunk.size()) {
            m_tooLarge = true;   // more than the catalog says, or the disk does not take it
            reply->abort();
            return;
        }
        m_hash.addData(chunk);
        qint64 total = m_total;
        if (total <= 0)
            total = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        emit progress(m_job, m_doneBefore + m_pieceDone, total);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, p] {
        reply->deleteLater();
        if (reply != m_reply)
            return;
        const bool written = m_file.flush();
        m_file.close();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool local = reply->url().isLocalFile();
        if (m_resume > 0 && status == 416 && !m_cancelled) {
            // the kept part does not fit what the server has: this piece again, from its start
            QFile(p.target).resize(p.fileOffset);
            nextPiece();
            return;
        }
        QString problem;
        bool keepPart = false;   // what was fetched stays for the next try (a stop, a lost connection)
        if (m_cancelled) {
            problem = tr("The download was cancelled.");
            keepPart = true;
        } else if (m_badRange) {
            problem = tr("The server answered a continued download with another part of the file, so it was not kept.");
        } else if (m_tooLarge || !written) {
            problem = tr("The download failed: the file could not be written, or is larger than announced.");
        } else if (reply->error() != QNetworkReply::NoError || (!local && status != 200 && status != 206)) {
            problem = status > 0 && status != 200 && status != 206
                          ? tr("The download failed: the server answered %1 (%2). What was fetched is kept; try again later.")
                                .arg(status).arg(reply->errorString())
                          : tr("The download failed (%1).").arg(reply->errorString());
            keepPart = true;
        } else if (p.size > 0 && m_pieceDone != p.size) {
            problem = tr("The download is incomplete (%1 of %2 bytes).").arg(m_pieceDone).arg(p.size);
            keepPart = true;
        } else if (!p.sha256.isEmpty() && QString::fromLatin1(m_hash.result().toHex()) != p.sha256) {
            problem = tr("The downloaded file is not the one the catalog names (its SHA-256 differs), so it was not kept. The file at its "
                         "source may have been replaced: try again later, or look for a newer version of Quillbinder.");
        }
        if (!problem.isEmpty()) {
            if (!m_engineJob && !keepPart) {
                // audit MODELS-5: only the bytes of this piece go; the verified parts before it stay for the next try
                if (p.fileOffset > 0)
                    QFile(p.target).resize(p.fileOffset);
                else {
                    QFile::remove(p.target);
                    QFile::remove(p.target + QStringLiteral(".for"));   // its binding goes with it: nothing of a rejected file stays
                }
            } else if (m_engineJob) {
                QFile::remove(p.target);
            }
            finish(false, problem);
            return;
        }
        if (m_engineJob) {
            QString why;
            const bool ok = installEngineFile(m_job, p.target, false, &why);
            QFile::remove(p.target);
            m_engineDir.reset();
            m_pieces.clear();
            finish(ok, ok ? tr("%1 is installed.").arg(engineName(m_job)) : why);
            return;
        }
        if (p.last && p.wholeSha256 != p.sha256 && QFileInfo(p.target).size() == p.wholeSize) {
            // MODELS-8: the joined file's SHA-256 is worked out in a thread of its own; the model goes on when it is there
            const QString path = p.target;
            const std::atomic<bool> *cancel = &m_cancelled;
            checkInThread(
                [path, cancel]() -> QVariant {
                    HashJob hj;
                    hj.cancel = cancel;
                    QString hex;
                    return sha256Of(path, &hex, &hj) ? hex : QString();
                },
                [this, p](const QVariant &hex) {
                    if (m_cancelled) {
                        finish(false, tr("The download was cancelled."));
                        return;
                    }
                    QString why;
                    if (!placeFile(p, &why, hex.toString().isEmpty() ? QStringLiteral("-") : hex.toString())) {
                        QFile::remove(p.target);
                        finish(false, why);
                        return;
                    }
                    afterPiece(p);
                });
            return;
        }
        if (p.last) {
            QString why;
            if (!placeFile(p, &why)) {
                QFile::remove(p.target);
                finish(false, why);
                return;
            }
        }
        afterPiece(p);
    });
}

void AiDownloads::afterPiece(const Piece &)
{
    m_doneBefore += m_pieceDone;
    m_pieces.removeFirst();
    nextPiece();
}

bool AiDownloads::placeFile(const Piece &p, QString *error, const QString &wholeHex)
{
    // a file in parts: each part was checked; now the whole file (a single piece was checked as the whole)
    if (QFileInfo(p.target).size() != p.wholeSize) {
        *error = tr("The download is incomplete.");
        return false;
    }
    if (p.wholeSha256 != p.sha256) {
        // (the hash comes from the caller, which worked it out in a thread; without it, here, for a caller that has none)
        QString hex = wholeHex;
        if (hex.isEmpty() && !sha256Of(p.target, &hex))
            hex.clear();
        if (hex != p.wholeSha256) {
            *error = tr("The joined file is not the one the catalog names (its SHA-256 differs), so it was not kept.");
            return false;
        }
    }
    const QString dir = QFileInfo(p.target).absolutePath();
    const QString final = dir + QLatin1Char('/') + p.finalName;
    QFile::remove(final);
    if (!QFile::rename(p.target, final)) {
        *error = tr("%1 could not be written.").arg(QDir::toNativeSeparators(final));
        return false;
    }
    QFile::remove(p.target + QStringLiteral(".for"));   // (the kept part's binding: the part is the file now)
    QFile ok(okMarker(dir, p.finalName));
    if (ok.open(QIODevice::WriteOnly))
        ok.write(QByteArrayLiteral("ok\n"));
    return true;
}

void AiDownloads::finish(bool ok, const QString &message)
{
    const QString what = m_job;
    const ai::CatalogModel *done = m_engineJob ? nullptr : ai::Catalog::builtIn().model(what);
    const bool qwen = ok && done && done->engine == QLatin1String("qwen3-tts");
    // the voices and styles of Read Aloud that follow this download: the ones asked for meanwhile, the style pack of the voices that have
    // come, the voices of a Qwen model. 0.114.0: a pack that did not work, or was stopped, is not asked for again by itself.
    const bool pack = done && (done->is(QStringLiteral("voicepack")) || done->is(QStringLiteral("stylepack")));
    const QString packLanguage = pack ? done->languages.value(0) : QString();
    QStringList follow;
    if (!pack || !m_cancelled)
        follow << m_packsNext;
    m_packsNext.clear();
    if (pack && ok) {
        m_packProblems.remove(packLanguage);
        if (readaloud::voicePackWanted(packLanguage) == done || readaloud::stylePackWanted(packLanguage) == done)
            m_packProblems.insert(packLanguage, message);   // (fetched, and still not there: not over and over)
        follow << packLanguage;
    } else if (pack) {
        m_packProblems.insert(packLanguage, m_cancelled ? QString() : message);
    }
    if (qwen) {
        m_packProblems.clear();
        follow << readaloud::effectiveLanguage(readaloud::Config::instance().get());
    }
    follow.removeAll(QString());
    // 0.102.0: a small voice needs the package "voice-engine" (libqbvoice): it follows the model
    const bool small = ok && done && readaloud::isSmallVoice(done) && ai::voiceLibrary().isEmpty();
    m_job.clear();
    m_pieces.clear();
    m_reply = nullptr;
    m_file.close();
    m_engineDir.reset();   // the engine's private download folder, with whatever is left in it
    // a failed download of a speech model (not one the writer stopped) tells that another model can come with an add-on
    const QString shown = (!ok && !m_engineJob && !m_cancelled) ? withAddonHint(what, message) : message;
    emit finished(what, ok, shown);
    if (ok)
        emit changed();
    // (a moment later: the slots of finished() have run. The Read Aloud page, when it is open, has asked for the voices of the language
    // it shows by then, which go first: startPacks() does nothing while a download runs)
    if (!follow.isEmpty())
        QTimer::singleShot(0, this, [this, follow] {
            for (const QString &language : follow)
                if (startPacks(language))
                    break;
        });
    if (small)
        QTimer::singleShot(0, this, [this] { installEngine(ai::voiceEngineId()); });
}

} // namespace qb
