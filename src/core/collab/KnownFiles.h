#pragma once
// Live Sync, what is known of the files of a shared project on this device (0.114.0). In a shared project's folder only Live Sync writes the
// project's files: what the host sends, or what the windows hand in. A sync program (OneDrive, Dropbox ...) that has the same folder writes there as
// well, whenever it likes: an older text of this device, or the text of another computer. Before 0.114.0 Live Sync took such a file for its own: the
// window showed it without a word, and the next thing that was written on it replaced the newer text on every device.
//
// So the checksum of every file that Live Sync put there is kept in a list, and with each file those it had before. The list lies beside the registry,
// in the program's own folder and not in the project's: a sync program must not set it back together with the files. A file that differs is
//   older   what it had once: the newer content is with the other devices (or in the backups of this one), nothing of this file is lost
//   other   a content that Live Sync never had: it may hold words that are nowhere else, so it is kept
// What follows from that: HostSession::lookForStrangers, ClientSession::lookForStrangers. Both only change the versions of what they find (Versions.h,
// setApart); the meeting of two copies does the rest as always: the newer content comes back from the other devices, an unknown one becomes a question.
//
// On the drive: <name>.json, the whole list, and <name>.log, a line for each change since then (JSON; appended, so that a commit costs one short write).
#include "core/collab/Manifest.h"
#include "core/collab/Versions.h"

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

namespace qb {
namespace collab {

class KnownFiles
{
public:
    // `file`: without an ending
    explicit KnownFiles(const QString &file);
    // nothing is known yet: the project was shared or joined just now, or by a version before 0.114.0 (or the list was lost)
    bool isNew() const { return m_new; }

    // the content that the file has now ("" = it is not there); empty for a file that is not known
    QString now(const QString &path) const { return m_files.value(path).sha; }
    bool knows(const QString &path) const { return m_files.contains(path); }
    // the content is that of now, one that is on its way there, or one that the file had before
    bool isOwn(const QString &path, const QString &sha) const;

    QStringList below(const QString &prefix) const; // the files known whose paths begin so

    // before Live Sync writes a file, and when it is there ("": it is gone). Should the program end between the two, both contents are right.
    void comes(const QString &path, const QString &sha);
    void is(const QString &path, const QString &sha);
    // the folder has these files now, all of them
    void follow(const Manifest &all);
    // which state of Live Sync the folder has (its numbers): a folder with a lower one was put back as a whole
    void stateIs(qint64 epoch, qint64 seq);
    qint64 epoch() const { return m_epoch; }
    qint64 seq() const { return m_seq; }

    struct Strangers {
        QStringList older;  // a content of before
        QStringList other;  // an unknown content, or a file that Live Sync never put there
        QStringList gone;   // not there any more
        QStringList aside;  // files that belong to nothing in the project: moved into settings/conflicts (their new paths)
        QStringList held;   // ... that another program has open, so that they could not be moved yet: no part of the project, and the next look tries again
        bool isEmpty() const { return older.isEmpty() && other.isEmpty() && gone.isEmpty(); }
        QStringList all() const { return older + other + gone; }
    };
    // Looks what is in the folder now (`here`), or in the folders of these documents alone. Two kinds of files are moved aside first, since they are no files
    // of the project: a copy that the sync program put beside a file ("text-LAPTOP.rtf"; Live Sync took it for a picture of the document), and the files of a
    // document that the project does not have. False when a file cannot be read now: nothing is said then.
    // `mine`: whether this device's own program wrote the file and the list only does not say so (it is asked for unknown ones). Such a file stays where it is.
    using Mine = std::function<bool(const QString &path, const QString &sha)>;
    bool look(const QString &folder, const QString &hashes, const QStringList &docs, Manifest *here, Strangers *found, const Mine &mine = {}) const;
    // `only`: these files alone (they may not be there)
    Strangers compare(const Manifest &here, const QStringList &only = {}) const;
    // What was found is told and dealt with: these files count as known from here on.
    void take(const Strangers &found, const Manifest &here);
    // The document's text or notes lie there as another program wrote them, and nobody has written on them since (known until the program ends).
    bool isStrange(const QString &doc, const Manifest &here) const;
    // a copy in settings/conflicts, where other versions of a file have always been kept ("" = none could be made)
    static QString keep(const QString &folder, const QString &path);
    // The keys of these files' versions (for VersionStore::setApart). The project file has many: all that it names now, and all that the versions name.
    static QStringList keysOf(const QStringList &paths, const QString &folder, const VersionMap &versions);
    // whether this list says anything about the file: not about the marker and the keys, the fonts (named by their content), and what is made anew
    static bool counts(const QString &path);

    void write(); // what was noted goes to the drive (also done by itself, at the end and when much has gathered)
    static void remove(const QString &file);
    ~KnownFiles();

private:
    struct Entry {
        QString sha;         // "" = not there
        QStringList before;  // the first 16 digits of what it had, the newest last
        QString coming;
    };
    void note(const QString &path, const QString &sha);
    void line(const QString &kind, const QString &path, const QString &sha);
    void writeAll();
    static QString brief(const QString &sha) { return sha.left(16); }
    QString m_file;
    QHash<QString, Entry> m_files;
    QHash<QString, QString> m_strange; // path -> checksum
    QByteArray m_waiting;
    qint64 m_logSize = 0, m_allSize = 0;
    qint64 m_epoch = -1, m_seq = -1;
    int m_run = 0; // of the whole list; the log names it, so that lines of before are not read twice
    bool m_new = true, m_failed = false;
};

} // namespace collab
} // namespace qb
