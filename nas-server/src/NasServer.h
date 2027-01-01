#pragma once
// Quillbinder Server (0.111.0): a Quillbinder device without a screen that runs all the time, on a NAS for example. It is Live Sync's
// Service (src/core/collab/Service.h) with a few habits of its own, so that nobody has to sit in front of it:
//   - it says that it is a server (Service::Config::server), and takes every project it was given access to by itself;
//   - it leads the projects that were put on it ("Put on the Server", core/collab/PutOnServer.h, makes it the first of the devices that
//     may lead), and makes their backups in the backup folder;
//   - a device that was let in on its setup page may open and change every project it leads (one writer, several devices);
//   - when it is stopped it hands the lead to a device that is there, and gets it back a while after it is there again.
//
// Two folders hold everything:
//   <data>/server.lock        held while the server runs (one server for one folder)
//   <data>/keys/              the device key and the password's hash, for this user alone
//   <data>/livesync/          the paired devices, the list of projects (Live Sync's own folder)
//   <data>/projects/          the server's copies of the projects
//   <data>/state/             what a home folder holds for a program (the backups' work folder)
//   <backups>/                the backups
// An encrypted project is not taken: whoever leads a project reads and writes its files, and this server has no key. Encrypted projects
// go to a second server in the same process (0.112.0, Locks.h): a NasServer again, with a device identity, a list of devices and a folder
// of its own (Config::vault), which runs only while the locks are open.
#include "KeyFile.h"

#include "core/collab/Service.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <functional>
#include <memory>

namespace qbns {

class NasServer : public QObject
{
    Q_OBJECT
public:
    struct Config {
        QString data, backups;
        QString name;                    // what the devices show
        bool vault = false;              // the server for encrypted projects: it takes these alone, and lets in the devices of the other one
        qb::crypto::KeyStore *keys = nullptr; // where its device key is, when not in <data>/keys (it must live longer than the server)
        int keepBackups = 25;            // complete backups of a project that are kept (as many as the program itself, AppSettings::backupKeep); 0 = all
        // the checks
        QHostAddress address = QHostAddress::AnyIPv4;
        quint16 port = qb::collab::net::TlsServer::kPreferredPort;
        bool discovery = true;
        qb::collab::mdns::UdpOptions udp;
        int lookMs = 20000;              // how often the devices are asked for projects that were given to the server
        int handOverMs = 6000;           // how long the hand-over may take when the server is stopped
        int leaveMs = 10000;             // how long a host has to refuse the server before the server counts itself out of the project
                                         // (well under the 30 s after which a host that does not answer counts as lost: the server
                                         // would then try to take over a project it has no part in any more)
        int leavingMs = 180000;          // how long a device that was removed may go on because it hosts a project (it gives the project back
                                         // to the server after a minute with a connection, Authority::kHandbackMs)
    };
    explicit NasServer(const Config &config, QObject *parent = nullptr);
    ~NasServer() override;

    // false with a sentence for the log (English)
    bool start(QString *error);
    // hands the lead to the devices that are there, saves, ends the connections; then ended(). It takes handOverMs and a moment at most.
    void shutDown();
    bool isEnding() const { return m_ending; }

    qb::collab::Service *service() const { return m_service.get(); }
    const Config &config() const { return m_cfg; }
    static QString cleanName(const QString &name); // one line, 60 letters at most, never empty

    // ---- letting a device in
    enum class PairState { Closed, Waiting, Compare, Answered }; // Answered: the server said yes, the device has not yet
    enum class PairResult { None, LetIn, Differ, Failed, TooOften, NoDevice };
    PairState pairState();
    PairResult pairResult() const { return m_pairResult; } // of the last time, until the next begins
    QString pairCode() const { return m_pairCode; }        // "123 456"
    QString pairDevice() const { return m_pairDevice; }    // the name of the device that asks (Compare, Answered) or got in (LetIn)
    void letDeviceIn();
    // only for the code that was shown (a page that is behind cannot answer for another device)
    bool answerCode(const QString &code, bool match);
    void stopPairing();
    // its pairing and its access to every project of the server are gone; the copies it has stay with it. At once, but for a device that
    // hosts a project just now (after a start of the server, for example): the server lets it go when it hosts the project again (isLeaving)
    void removeDevice(const QString &deviceId);
    bool isLeaving(const QString &deviceId) const { return m_leaving.contains(deviceId); }

    // ---- the projects
    // the device leads the project from now on, also when the server is there: it becomes the first in the order. False with *why.
    bool giveLead(const QString &uuid, const QString &deviceId, QString *why = nullptr);
    // (vault) the devices are those of this server that may come in: new ones are let in, the others are let go, and they are where it knows them.
    // True when there is a new one
    bool takeDevicesOf(const NasServer &server, const std::function<bool(const QString &device)> &may);
    // (vault, 0.113.0) which of them the locks allow. The projects without keys of their own are for these alone. Unknown: it stays as it is.
    enum class Tick { No, Yes, Unknown };
    void setTicks(std::function<Tick(const QString &device)> tickOf) { m_tickOf = std::move(tickOf); }
    // (vault, 0.112.1) the keys that may read the projects without keys of their own which are hosted here, beside each project's own two: every such
    // project is encrypted to them as well, and no more to those that are not among them any longer
    void setReaders(const QList<qb::collab::Service::Reader> &readers);
    // ... but another device hosts it just now, so the keys are still those of before
    bool waitsForReaders(const QString &uuid) const;
    // (vault, 0.113.0) the project is encrypted with keys of its own: its files say which devices have access
    bool hasOwnKeys(const QString &uuid) const;
    // (vault, 0.113.0) A project of before 0.113 is changed over on a device to keys of its own: the server puts a copy of its folder aside first, in
    // <data>/before/<project>/, and keeps it until it is deleted on the page. `done` with an empty reason when the copy is there.
    void keepOldVersion(const QString &uuid, const std::function<void(const QString &why)> &done);
    struct OldVersion {
        QString uuid, title, folder;
        QDateTime at;
    };
    QList<OldVersion> oldVersions() const;
    bool deleteOldVersion(const QString &uuid, QString *why = nullptr);
    // the devices that could lead the project now: connected, with a complete copy, in the project's order
    QStringList readyToLead(const QString &uuid) const;
    // the projects that were offered and not taken because they are encrypted: title and device
    QList<QPair<QString, QString>> encryptedOffers() const { return m_encrypted; }

    struct Notice {
        QDateTime at;
        QString text;
    };
    QList<Notice> notices() const { return m_notices; } // the newest last, twenty at most
    void addNotice(const QString &text) { note(text); }

    struct Space {
        qint64 free = -1, total = -1;
        bool writable = false;
    };
    static Space spaceOf(const QString &folder);

    // `path` is a folder of the NAS in the container and not one inside the container itself, which is gone with the next update
    // (`mountInfo`: the content of /proc/self/mountinfo)
    static bool isMounted(const QString &path, const QByteArray &mountInfo);

signals:
    void ended();
    void logged(const QString &text);
    void noticed(const QString &text); // (vault) a message for the page: the other server keeps it, it is there all the time

private:
    bool lockFolder(QString *error);
    void removeOldLocks();
    void takeOffered();
    void letIntoProjects();
    void letIntoProjectWithKeys(const QString &uuid, const qb::collab::RegistryEntry &e, const QStringList &devices);
    Tick tickOf(const QString &device) const { return !m_cfg.vault ? Tick::Yes : m_tickOf ? m_tickOf(device) : Tick::Unknown; }
    void onPairingFinished(bool ok, const QString &reason);
    void finishShutDown();
    bool handOn(const QString &uuid); // at the end: to the next device that can lead the project; false when there is none
    void watchHosts();
    void onRefused(const QString &device, const QString &code);
    void onJoined(const QString &device);
    void onHas(const QString &device);
    QString unreadFile() const;
    void keepUnread();
    void onCommitted();
    QString projectOf(const QObject *hostSession) const;
    void note(const QString &text);
    QString placesFile() const;
    void keepPlaces();
    void leaveWhereNotWanted();
    bool hostsHere(const QString &deviceId) const;
    void letLeavingGo();
    QString leavingFile() const;
    void keepLeaving();

    Config m_cfg;
    QFile m_lock;
    std::unique_ptr<KeyFile> m_keys;
    std::unique_ptr<qb::collab::net::DeviceIdentity> m_id;
    std::unique_ptr<qb::collab::Service> m_service;
    QTimer m_look, m_end, m_leave;
    QElapsedTimer m_endClock;
    QHash<QString, QStringList> m_asked; // at the end: the devices that were asked to lead a project ...
    QHash<QString, qint64> m_askedAt;    // ... and when the last one was
    bool m_ending = false, m_isEnded = false;
    bool m_answered = false;
    PairResult m_pairResult = PairResult::None;
    QString m_pairCode, m_pairDevice;
    QList<qb::collab::Service::Reader> m_readers;
    std::function<Tick(const QString &)> m_tickOf;
    bool m_readersTold = false; // (before that the server for the encrypted projects changes nothing: an empty list would take everybody out)
    // (vault, 0.112.1) the copies that a device got before its key was allowed: project -> device -> how often it came since and could not go on
    QHash<QString, QHash<QString, int>> m_unread;
    QHash<QString, QElapsedTimer> m_leaving; // devices that were removed while they hosted a project, since when
    QSet<QString> m_known; // the paired devices, to see which one is new
    QList<QPair<QString, QString>> m_encrypted;
    QSet<QString> m_refused; // projects whose copy could not be begun: told once
    QList<Notice> m_notices;
    QSet<QString> m_full; // projects whose changes the server could not write lately
    QHash<QString, QThread *> m_keeping; // copies of old versions that are being made
    QHash<QString, QElapsedTimer> m_out; // projects whose host says that the server has no access, since when
};

} // namespace qbns
