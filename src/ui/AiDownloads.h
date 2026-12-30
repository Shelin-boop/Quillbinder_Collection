#pragma once
// 0.99.0: downloading the catalog's models (core/AiCatalog.h), the part with the network; since 0.114.0 also putting an engine of the
// program back in place, which needs none.
//
// Network only by an explicit action of the writer (a Download button: ui/AiDownloadRow.h, ui/AiModelList.h), as Translation Helper's
// model download (the precedent): no network object is made before the first download, nothing is asked from a server, the addresses
// are built from the release tags (ai::fileAddress). One job at a time.
//
//  - An engine (0.114.0, cleanup of old options): the engines are parts of the program. One that is missing or damaged is installed
//    from the program's own folder (addons::putBundledBack()), in a thread of its own, without the network and beside a download.
//    Until 0.113 a button asked the project's release for a package that is no longer there since 0.107.0 (the answer: 404).
//  - A model from a folder (0.114.0, "From Folder..."): the files of a model that lie somewhere already (another computer's
//    download, for a computer without a connection) are copied in, each checked as after a download (its size, its SHA-256).
//  - A voice pack (Read Aloud): downloaded as a model (the zip, checked), then unpacked into read-aloud-voices/<lang>/ by
//    readaloud::installVoicePack; a Qwen model's download is followed by the pack of the Read Aloud language. 0.114.0: the packs belong
//    to the Qwen model that the writer downloaded: the ones of the language that the Read Aloud page shows, or that Play reads in, are
//    fetched whenever they are missing (ensureReadAloudPacks), the only download without a button of its own.
//  - Resuming (0.100.0, AU-08): a download that was stopped (Cancel, a lost connection) keeps "<file>.part"; the next one asks
//    for the rest with an HTTP Range header, takes what is there into the SHA-256 and checks the whole at the end. A server
//    that does not do ranges (answers 200 or 416) sends the file again from its start. A file in parts keeps its finished
//    parts (their SHA-256 is checked again before they count).
//  - A model: its files one after the other into <data>/ai-models/<id>, each checked against its size and SHA-256 (a file in
//    parts: each part, then the whole); the model counts as installed when all are checked.
#include <QCryptographicHash>
#include <QFile>
#include <QList>
#include <QHash>
#include <QObject>
#include <QThread>
#include <QVariant>
#include <QPointer>
#include <QString>
#include <atomic>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace qb {
namespace ai {
struct CatalogFile;
struct CatalogModel;
}

class AiDownloads : public QObject
{
    Q_OBJECT
public:
    static AiDownloads &instance();
    explicit AiDownloads(QObject *parent = nullptr);   // the program uses instance(); the tests may make their own
    ~AiDownloads() override;

    // ---- the engines ("ai-engine", "handwriting-engine", "voice-engine"): puts one back from the program's own folder. The answer
    // comes with finished(engineId, ...); a second call while it runs is not a second job.
    void installEngine(const QString &engineId);
    bool puttingBack(const QString &engineId) const { return m_engines.contains(engineId); }

    // ---- models of the catalog
    void download(const QString &modelId);
    // The files of the model, by their names in the model's folder or on the release, from `folder` (a file in parts: as one file or
    // as its parts); progress, checking and Cancel as with a download, the answer comes with finished().
    void importFolder(const QString &modelId, const QString &folder);
    // 0.99.0: the voice pack of a language (catalog kind "voicepack", core/ReadAloud.h) when a Qwen model is installed and the
    // pack is published but not installed: starts its download. False when nothing was started (no Qwen model, installed
    // already, not published yet, or another job is running).
    bool ensureVoicePack(const QString &language);
    // 0.100.0 (audit MODELS-4): the style pack of a language (catalog kind "stylepack", 25 styles per voice), unpacked into
    // read-aloud-styles/<lang>/ by readaloud::installStylePackModel; same rules as ensureVoicePack
    bool ensureStylePack(const QString &language);
    // the voice pack, or when that is there already, the style pack; the style pack follows its voice pack by itself.
    // 0.114.0: while another download runs, the packs of the language asked for last come after it. A pack whose download did not work
    // or was stopped is not asked for again by itself: only with `again` (the page was opened, a choice was made, Play), so that nothing
    // is asked of the server over and over. True when a download was started.
    bool ensureReadAloudPacks(const QString &language, bool again = true);
    // 0.114.0: how it stands with the voices of a language (the Read Aloud page and Play tell the writer)
    enum class Voices {
        Complete,   // nothing to fetch (all there, no Qwen model, or not published)
        Missing,    // nobody has asked for them yet
        Coming,     // their download runs
        Queued,     // it begins after the download that runs now
        Stopped,    // the writer stopped it
        Failed      // it did not work: `why`
    };
    Voices voicesState(const QString &language, QString *why = nullptr) const;
    // ... in words ("The voices for English are being downloaded. ..."); for a language whose voices are missing
    QString voicesText(const QString &language) const;
    void cancel();
    // audit MODELS-9: a model was removed (the download window, the install panel): every form and window that shows states hears it
    void notifyChanged() { emit changed(); }
    bool busy() const { return !m_job.isEmpty(); }
    QString busyWith() const { return m_job; }
    // MODELS-8: true while a kept part or a finished file is being checked (SHA-256) in a thread of its own; the window stays free and
    // Cancel works
    bool checking() const { return m_checking; }

    // the requests that left the program (the tests: none without a download)
    int requests() const { return m_requests; }
    bool hasNetwork() const { return m_net != nullptr; }

signals:
    // `what`: the model's id (finished() also: the engine's id)
    void started(const QString &what);   // 0.114.0: a model's download has begun (a server may take its time until the first progress())
    void progress(const QString &what, qint64 done, qint64 total);
    void finished(const QString &what, bool ok, const QString &message);
    void changed();   // an engine or a model was installed or removed
    // MODELS-8: what was downloaded before is being checked (on = true), or the check ended; progress() carries the checked bytes
    void checkingChanged(const QString &what, bool on);

private:
    struct Piece {
        QString url;
        QString target;          // the file it goes into (appended for the second and later part)
        qint64 size = 0;
        QString sha256;
        qint64 fileOffset = 0;   // where this piece begins in the target (the parts of a file follow each other)
        bool first = true;       // the first piece of its file (the file is begun anew)
        bool last = true;        // the last piece of its file: then the whole file is checked and put in place
        qint64 wholeSize = 0;
        QString wholeSha256;
        QString finalName;       // the file's name in the model's folder
    };
    QNetworkReply *get(const QString &url, qint64 resumeFrom = 0);
    void nextPiece();
    void modelComplete();        // every file is there and checked: the marker, a pack is unpacked, finish()
    void finish(bool ok, const QString &message);
    bool placeFile(const Piece &p, QString *error, const QString &wholeHex = QString());
    // MODELS-8: the hashing runs in a thread; `done` runs in this object's thread (unless the object is gone). `work` may only use what
    // it is given and m_cancelled.
    void checkInThread(std::function<QVariant()> work, std::function<void(const QVariant &)> done);
    void planPieces(const ai::CatalogModel *m, const QHash<QString, bool> &verified);
    void startPiece(const Piece &p, qint64 resume);
    void afterPiece(const Piece &p);

    QNetworkAccessManager *m_net = nullptr;
    QPointer<QNetworkReply> m_reply;
    QString m_job;               // the model being fetched
    bool m_fetching = false;     // from the network, not from a folder
    QHash<QString, QPointer<QThread>> m_engines;   // the engines that are put back at the moment
    QList<Piece> m_pieces;
    QFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_pieceDone = 0;
    qint64 m_doneBefore = 0, m_total = 0;
    qint64 m_resume = 0;         // the bytes of the piece that were there already (the request asks for the rest)
    bool m_rangeChecked = false, m_badRange = false, m_badStatus = false;
    std::atomic<bool> m_cancelled{false};
    bool m_tooLarge = false;
    bool m_checking = false;
    QPointer<QThread> m_checkThread;
    int m_requests = 0;
    // 0.114.0: the voices and styles of Read Aloud
    bool startPacks(const QString &language);       // what is missing next; false when nothing was started
    QString m_packsNext;                            // the language whose packs come after the download that runs
    QHash<QString, QString> m_packProblems;         // language -> why its last download did not work ("": the writer stopped it)
};

} // namespace qb
