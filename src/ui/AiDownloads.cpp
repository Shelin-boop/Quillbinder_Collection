#include "ui/AiDownloads.h"

#include "AppInfo.h"
#include "core/Addons.h"
#include "core/AiCatalog.h"
#include "core/Dictionaries.h"
#include "core/AiEngine.h"
#include "core/KokoroEngine.h"
#include "core/ReadAloud.h"

#include <QCoreApplication>
#include <QDir>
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
    if (const dictionaries::Entry *d = dictionaries::forId(engineId)) // 0.100.0 (item 145): a spelling dictionary
        return QCoreApplication::translate("qb::AiDownloads", "The %1 dictionary").arg(dictionaries::languageName(*d));
    if (engineId == ai::kokoroEngineId())
        return QCoreApplication::translate("qb::AiDownloads", "Kokoro Engine");
    return engineId == ai::handwritingEngineId() ? QCoreApplication::translate("qb::AiDownloads", "Handwriting Engine")
                                                 : QCoreApplication::translate("qb::AiDownloads", "AI Engine");
}

// audit MODELS-8: hashing several GB on the window's thread must not freeze the window (the desktop would offer to kill it): every few
// MB the events are handled, without the writer's input (a download is under way, so no second one can start: busy() is true)
void breathe(qint64 &sinceLast, qint64 added)
{
    sinceLast += added;
    if (sinceLast >= (4 << 20)) {
        sinceLast = 0;
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }
}

bool sha256Of(const QString &path, QString *hex)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QCryptographicHash h(QCryptographicHash::Sha256);
    qint64 since = 0;
    for (;;) {
        const QByteArray chunk = f.read(1 << 20);
        if (chunk.isEmpty())
            break;
        h.addData(chunk);
        breathe(since, chunk.size());
    }
    if (f.error() != QFileDevice::NoError)
        return false;
    *hex = QString::fromLatin1(h.result().toHex());
    return true;
}
// the SHA-256 of a part of a file (0.100.0: a part of a file in parts that was fetched before the stop)
bool sha256OfRegion(const QString &path, qint64 offset, qint64 length, QString *hex)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || !f.seek(offset))
        return false;
    QCryptographicHash h(QCryptographicHash::Sha256);
    qint64 left = length, since = 0;
    while (left > 0) {
        const QByteArray chunk = f.read(qMin<qint64>(left, 1 << 20));
        if (chunk.isEmpty())
            return false;
        h.addData(chunk);
        left -= chunk.size();
        breathe(since, chunk.size());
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
    Piece p;
    p.url = url;
    p.target = dir + QLatin1Char('/') + ai::engineAsset(engineId);
    p.finalName = ai::engineAsset(engineId);
    if (const dictionaries::Entry *d = dictionaries::forId(engineId))
        p.limit = d->bytes * 2 + 1024 * 1024;   // audit BUILTIN-6: the size is known; a larger answer is not the dictionary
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
    for (const ai::CatalogFile &f : m->files) {
        const QString target = dir + QLatin1Char('/') + f.name;
        if (QFileInfo::exists(okMarker(dir, f.name)) && QFileInfo(target).size() == f.size)
            continue;   // checked in an earlier download that stopped later
        QFile::remove(okMarker(dir, f.name));
        const QList<ai::CatalogFile> parts = f.parts.isEmpty() ? QList<ai::CatalogFile>{f} : f.parts;
        // 0.100.0 (AU-08): what an earlier, stopped download left in "<file>.part" is kept: parts that are complete and
        // whose SHA-256 fits are not fetched again, the one that was stopped goes on where it stopped
        // audit MODELS-5: a kept part belongs to one file (its SHA-256 is written beside it); a part of another file (an older
        // catalog, another version of the file) is not continued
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
        qint64 have = QFileInfo(target + QStringLiteral(".part")).size();
        qint64 filePos = 0;
        bool skipping = parts.size() > 1;
        for (int i = 0; i < parts.size(); ++i) {
            const qint64 start = filePos;
            filePos += parts[i].size;
            m_total += parts[i].size;
            if (skipping && i < parts.size() - 1 && have >= filePos) {   // (the last part always goes through the piece, which places the file)
                QString hex;
                if (sha256OfRegion(target + QStringLiteral(".part"), start, parts[i].size, &hex) && hex == parts[i].sha256) {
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

bool AiDownloads::ensureReadAloudPacks(const QString &language)
{
    return ensureVoicePack(language) || ensureStylePack(language);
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
        bool ok = m_file.seek(p.fileOffset);
        qint64 left = resume, since = 0;
        while (ok && left > 0) {
            const QByteArray chunk = m_file.read(qMin<qint64>(left, 1 << 20));
            ok = !chunk.isEmpty();
            m_hash.addData(chunk);
            left -= chunk.size();
            breathe(since, chunk.size());
        }
        if (!ok) {   // the kept part cannot be read: from the start
            m_hash.reset();
            m_file.resize(p.fileOffset);
            resume = 0;
        }
    }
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
        if (p.last) {
            QString why;
            if (!placeFile(p, &why)) {
                QFile::remove(p.target);
                finish(false, why);
                return;
            }
        }
        m_doneBefore += m_pieceDone;
        m_pieces.removeFirst();
        nextPiece();
    });
}

bool AiDownloads::placeFile(const Piece &p, QString *error)
{
    // a file in parts: each part was checked; now the whole file (a single piece was checked as the whole)
    if (QFileInfo(p.target).size() != p.wholeSize) {
        *error = tr("The download is incomplete.");
        return false;
    }
    if (p.wholeSha256 != p.sha256) {
        QString hex;
        if (!sha256Of(p.target, &hex) || hex != p.wholeSha256) {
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
    const bool voices = ok && done && done->is(QStringLiteral("voicepack"));   // the style pack of the language follows its voices
    // 0.100.0: a Kokoro model needs the package "kokoro-engine" (libqbkokoro, espeak-ng, ONNX Runtime): it follows the model
    const bool kokoro = ok && done && done->engine == QLatin1String("kokoro") && ai::kokoroLibrary().isEmpty();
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
    // a Qwen model reads with the voices of the Read Aloud language: its pack follows, then the style pack (a moment later:
    // the slots of finished() have run)
    if (qwen || voices)
        QTimer::singleShot(0, this, [this] { ensureReadAloudPacks(readaloud::effectiveLanguage(readaloud::Config::instance().get())); });
    if (kokoro)
        QTimer::singleShot(0, this, [this] { installEngine(ai::kokoroEngineId()); });
}

} // namespace qb
