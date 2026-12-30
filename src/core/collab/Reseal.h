#pragma once
// Live Sync: an encrypted project that goes to a server, or leaves one, is encrypted once more (0.112.0). The files of an encrypted project
// are encrypted to the writer's and the recovery key; a server that hosts the project has a key of its own (crypto::ServerKey), which
// the marker of the project names as long as the project is there. This class brings the files in line with the marker: every file that is
// encrypted to other keys than the marker's is decrypted and encrypted again, away from the window's thread, while everybody goes on
// writing. The host puts the new files in place, a few at a time, by commits that say that nothing but the encryption has changed
// (HostSession::replaceSealed). It can be stopped at any time and goes on where it was: which files are left is read from the files.
//
// Only a device that has the writer's key can do it, or (0.112.1) the server itself while its locks are open: when the writer allows a device with
// a key of its own there, or takes that back, the files are there already and the PC may be off. No text is written to the drive unencrypted: a small
// file is held in memory, a large one goes through a veiled file (crypto/Veil.h).
#include "core/collab/HostSession.h"

#include <QObject>
#include <QStringList>
#include <memory>

class QThread;
namespace qb {
namespace collab {

class Reseal : public QObject {
    Q_OBJECT
public:
    explicit Reseal(HostSession *host, QObject *parent = nullptr);
    ~Reseal() override; // (waits for the file that is being worked on)

    // looks through all files of the project; called while it runs, it begins again afterwards (the marker was changed once more)
    void start();
    bool isRunning() const { return m_run != nullptr; }
    // the last run found every file encrypted to exactly these keys (primary fingerprints), or made it so
    bool isComplete() const { return m_complete; }
    QStringList keys() const { return m_keys; }
    int done() const { return m_done; }
    int total() const { return m_total; } // (0: still counting, or nothing to do)
    // the encrypted files of the folder (paths relative to it) that are encrypted to other keys than these; for the checks
    static QStringList encryptedOtherwise(const QString &folder, const QStringList &paths, const QStringList &recipients);

signals:
    void progressed(int done, int total);
    // complete: every file is in line with the marker. Not complete: why (the key is locked, no space ...); start() goes on from there.
    void finished(bool complete, const QString &why);

private:
    struct Run;
    void place(const std::shared_ptr<Run> &run);
    void end(const std::shared_ptr<Run> &run);
    HostSession *m_host;
    std::shared_ptr<Run> m_run;
    std::unique_ptr<QThread> m_thread;
    bool m_complete = false, m_again = false;
    int m_done = 0, m_total = 0, m_idle = 0;
    QStringList m_keys;
};

} // namespace collab
} // namespace qb
