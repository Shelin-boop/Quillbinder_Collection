#pragma once
// Change Over... (0.113.0): a project that was encrypted before 0.113, with the one key that its writer had for everything, gets a key and a recovery
// sheet of its own. In this order: the old version is put aside as a complete copy of the folder (core/OldVersion.h); a backup is made of it, opened, and
// compared; the recovery sheet is made, and two of its words are typed back; every file is encrypted anew and compared; the writer sees the number of
// documents and words of before and after. The old version stays until the writer deletes it (File > Options > Encryption, and a Quillbinder server's page).
//
// A project that is shared with Live Sync is changed over for all of its devices at once: each of them is there, has 0.113 or later, and has sent
// everything; the device that hosts it puts the new keys in, and encrypts the files in the background (collab/KeyAccess.h).
#include "core/crypto/ProjectKeys.h"

#include <QDialog>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

namespace qb {
class MainWindow;
class Project;
namespace collab {
class KeyAccess;
}
namespace changeover {

// the project was encrypted before 0.113 and was not changed over since
bool isWanted(const Project *project);
// Shows the window for the project of `window`. True when the project has its new keys.
bool run(MainWindow *window);

struct Counts {
    int documents = 0;
    qint64 words = 0;
    bool operator==(const Counts &o) const { return documents == o.documents && words == o.words; }
};
// The documents with text in a project's folder, and their words: read from the files, not from what the program knows of them
Counts countsOf(const QString &folder);
// The files of two copies of one project, decrypted, are the same: "" or a sentence that names the first difference. Left out: what each copy has for itself.
// except: files that are not looked at
QString compare(const QString &folder, const QString &other, const std::function<bool(int done, int total)> &progress = {}, const QStringList &except = {});

// what the suites put in place of the writer
struct Hooks {
    std::function<bool()> start;                        // the first page: true presses Change Over once everybody is ready
    std::function<void(const QString &text)> finished;  // the last page, with its text
    std::function<void(const QString &step)> step;      // "copy", "backup", "server", "sheet", "keys", "compare": it begins now
};
Hooks &hooks();

class Window : public QDialog {
    Q_OBJECT
public:
    explicit Window(MainWindow *window);
    bool changed() const { return m_changed; }
    void startByItself();
    void reject() override;

private:
    QString notNow() const; // why this project cannot be changed over here and now ("": it can)
    void refresh();
    QList<QPair<crypto::ServerKey, crypto::projectkeys::Right>> others(QStringList *servers = nullptr) const;
    void go();
    void step(const char *name, const QString &text);
    bool progress(int done, int total);
    void finish(const QString &text);
    bool waitFor(const std::function<bool()> &there, int ms);
    QString backUp(const QString &from, QString *zip);

    QPointer<MainWindow> m_window;
    QPointer<collab::KeyAccess> m_keys;
    QString m_title, m_folder, m_writer, m_uuid;
    bool m_files = false;  // the project's files are encrypted (else only its backups are)
    bool m_shared = false, m_running = false, m_stop = false, m_changed = false, m_filling = false;
    QSet<QString> m_out;   // devices that were taken off the list
    QStringList m_done;
    QString m_now;
    QTimer m_look;
    QStackedWidget *m_pages = nullptr;
    QTreeWidget *m_devices = nullptr;
    QLabel *m_note = nullptr, *m_steps = nullptr, *m_result = nullptr;
    QProgressBar *m_bar = nullptr;
    QPushButton *m_go = nullptr, *m_cancel = nullptr, *m_close = nullptr;
};

} // namespace changeover
} // namespace qb
