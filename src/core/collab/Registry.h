#pragma once
// Live Sync's registry of this device (0.99.0, section 4.8 and 6.1 of the design): which projects this device shares or has
// joined, in one file of the program's Live Sync folder (registry.json). The uuid of a project lives here and in the host's
// livesync/state.json, never in the project file. A project that is found in a folder the registry places elsewhere is a
// copy (a backup, a Save As, a folder copied by hand): its Live Sync part is not used.
//
// Several programs of one device read and write the file; every change is read again first and written whole (safesave), and
// one host session per uuid and device is held by a lock file (hostLock).
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QLockFile>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

namespace qb {
namespace collab {

struct RegistryEntry {
    QString uuid;
    bool host = true;        // this device hosts it (else it is a replica of another device's)
    QString folder;          // the project folder (host) or the replica folder (client)
    QString title;
    QString hostDeviceId;    // the host's device id as this device knows it (its own for a host)
    QString hostName;
    QString lastAddress;     // where the host was reached last (a client)
    int lastPort = 0;
    // 1.0 (card N3): Live Sync over the internet. The host's endpoint id (a client; learned from its signed presence
    // messages, so that the host is found over the internet after a restart), and this project's own sync server where
    // the writer set one (host name or address and its key fingerprint; its secret is in the key store); "" = the program's
    QString hostWan;
    QString wanHost;
    QString wanPin;
    // (0.111.0) where the project's other devices were reached last: device id -> ["address", port, "address", port, ...]. Without it a
    // device that was started anew found the others by announcements in the network alone: in a network that passes none on, two devices
    // that both host a part of a split project never met again, and a new host was not found by devices paired with the old one only.
    QJsonObject addresses;
    QJsonObject seen;        // (0.111.0) when the project's other devices were connected last: device id -> seconds since 1970
    qint64 epoch = 0;
    bool stopped = false;    // sharing was stopped here; kept so that the folder is not taken for a copy later
    QJsonObject access;      // host: device id -> "editor" or "reader" (a device that is not listed has no access)
    QJsonObject authority;   // the authority record (package 6 writes and reads it; this class keeps it as it is)
    QJsonObject toJson() const;
    static RegistryEntry fromJson(const QJsonObject &o);
};

class Registry : public QObject {
    Q_OBJECT
public:
    // <dir>/registry.json (a damaged file is kept aside as registry.json.bad and the list starts empty)
    explicit Registry(const QString &dir, QObject *parent = nullptr);
    ~Registry() override;

    QString filePath() const { return m_file; }
    QList<RegistryEntry> entries() const { return m_list; }
    bool find(const QString &uuid, RegistryEntry *out = nullptr) const;
    bool findByFolder(const QString &folder, RegistryEntry *out = nullptr) const;
    static bool sameFolder(const QString &a, const QString &b); // the same path, as Windows compares it
    // adds or replaces the entry of its uuid; false with a reason when the file cannot be written (the list stays as it was)
    bool upsert(const RegistryEntry &e, QString *error = nullptr);
    bool remove(const QString &uuid, QString *error = nullptr);
    // reads the file again (another program may have changed it)
    bool reload(QString *error = nullptr); // false: the file is there but cannot be read now (the list stays as it was)

    // The folder holds Live Sync data of `uuid` but the registry places that project at another folder: it is a copy.
    bool isCopy(const QString &folder, const QString &uuid) const;

    // one host session per uuid and device: the lock is held until releaseHost or the end of this object
    bool lockHost(const QString &uuid, QString *error = nullptr);
    // (0.111.0) the clock that says how long a lock file has named nobody; without it the running time of the system
    void setClock(const std::function<qint64()> &now) { m_now = now; }
    void releaseHost(const QString &uuid);

    // (0.111.0) how far this device has counted as the host of `uuid` (epoch and commit), kept beside the list, not in the project
    // folder: a project folder that was put back is known by it
    QString sideFile(const QString &name, const QString &uuid) const { return m_dir + QLatin1Char('/') + name + uuid + QStringLiteral(".json"); }
    // (0.111.0) ... and how far it has counted its versions (`site`: VersionSite::toJson), as a host or not
    void noteCount(const QString &uuid, qint64 epoch, qint64 seq, const QJsonObject &site = {}) const;
    void noteSite(const QString &uuid, const QJsonObject &site) const;
    QJsonObject lastSite(const QString &uuid) const;
    bool lastCount(const QString &uuid, qint64 *epoch, qint64 *seq) const;
    // the notes kept beside the registry for this project go (it was left, or is joined anew)
    void forgetState(const QString &uuid) const;
    QString knownFiles(const QString &uuid) const { return m_dir + QStringLiteral("/files-") + uuid; } // 0.114.0: for KnownFiles, without an ending

    static QString newUuid();
    // the form newUuid makes (36 characters: lower-case hex digits and four dashes). A project id is used in folder and file names,
    // so one that comes from another device or from the file is taken only in this form.
    static bool isUuid(const QString &id);

signals:
    void changed();

private:
    QJsonObject counts(const QString &uuid) const;
    void writeCounts(const QString &uuid, const QJsonObject &o) const;
    bool save(const QList<RegistryEntry> &next, QString *error);
    QString m_dir, m_file;
    QList<RegistryEntry> m_list;
    QHash<QString, std::shared_ptr<QLockFile>> m_locks;
    QHash<QString, qint64> m_emptyLocks; // (0.111.0) lock files that name no program: since when they are seen
    std::function<qint64()> m_now;
};

} // namespace collab
} // namespace qb
