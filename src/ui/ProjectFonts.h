#pragma once
// The fonts of a shared project (0.111.0): some devices do not have every font a project uses, and a text in another font has other
// lines and pages. The font files travel with the project: fonts/<checksum>.<ending> (core/FontFile.h), an ordinary file of the project
// for Live Sync, the backups and the encryption.
//
// One object per open project (a shared one, or any that has a folder fonts/):
//  - the fonts in the folder are made known to this program (text/ProjectFontFiles.h; the system's own font wins, nothing is installed),
//    when the project opens and when one arrives; what is shown in such a font is laid out anew;
//  - which families the project uses is read from its files in the background (core/FontUse.h), a moment after the opening and after
//    changes; the files behind a family come from Qt's list of fonts (text/FontFaces.h);
//  - a font of this device that is not in the project yet is added to it, after the writer agreed once for this project on this device:
//    the bar above the editor (ui/LiveSyncTab.h) says which fonts, that they go to every device and person of the project, and that the
//    writer is responsible for being allowed to use them there. The answer can be changed in the window "Fonts of This Project".
//  - A font whose own license mark forbids passing it on (OS/2 fsType, bit 1), one whose file is not known and one that is no font of
//    outlines are not sent; the window says so.
// The texts always keep the name of their font: nothing here changes them.
#include "core/FontFile.h"
#include "core/FontUse.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include <atomic>
#include <memory>

class QThread;

namespace qb {

class Project;
namespace collab {
class ServiceClient;
}

class ProjectFonts : public QObject
{
    Q_OBJECT
public:
    enum class Answer { NotAsked, Send, DoNotSend };
    enum class State {
        InProject,   // its files are in the project
        NotSent,     // this device has it; it goes into the project when the writer agrees (or in a moment)
        Restricted,  // its license mark forbids passing it on
        NoFile,      // this device has it, but not as a font file that can be passed on
        Removed,     // taken out of the project by hand
        NotHere,     // missing here, and not in the project either
        Damaged      // a file in fonts/ that is not a sound font
    };
    struct Row {
        QString family;
        int uses = 0;             // how many of the project's files name it (0: in the project, but no longer used)
        bool missing = false;     // texts in it are shown in another font on this device
        bool fromProject = false; // this device has it only because the project brought it
        State state = State::NotSent;
        QStringList files;        // of the project, in fonts/
        qint64 bytes = 0;         // of these files, or of the ones that would be sent
    };

    // client: null for a project that is not shared (its fonts are used and listed, nothing is sent)
    ProjectFonts(Project *project, collab::ServiceClient *client, QObject *parent);
    ~ProjectFonts() override;
    // after the project was adopted. `left`: the font files that were not made known yet (projectfonts::addAll)
    void start(const QStringList &left);
    // the project goes: nothing is read or sent any more
    void stop();

    QList<Row> rows() const { return m_rows; }
    QStringList missing() const;  // the families in use that are not on this device
    bool read() const { return m_evaluated; } // the project's files were read once
    // files of this device that are not in the project yet, and may go there
    QStringList waiting() const;
    int waitingFiles() const { return int(m_toSend.size()); }
    qint64 waitingBytes() const;

    Answer answer() const;
    void setAnswer(Answer a);
    // the writer is to be asked now (the bar)
    bool question() const;
    QString questionText() const;
    static QString licenseText(); // the sentence about the licenses
    // whether fonts can go into the project now (shared, connected, not read-only, a host that takes fonts)
    bool canChange() const;

    bool remove(const QString &family);      // out of the project, and not added again by any device
    bool addAgain(const QString &family);    // takes that back

    // a commit of Live Sync is in the folder
    void applied(const QStringList &paths, bool own);
    // reads the project's files now (else it happens by itself); evaluated() tells the end
    void readNow();

    // The times of waiting, ms (the tests make them short)
    struct Delays {
        int open = 2500;     // after the project was opened
        int own = 3000;      // after a change of this device
        int others = 20000;  // after a change of another device
        int idle = 1500;     // no key was pressed for so long before a font is handed over
        int step = 400;      // between two looks whether the next font can go
    };
    static Delays &delays();

signals:
    void changed();              // rows, question or answer
    void evaluated();            // the project's files were read
    void note(const QString &text, int ms); // for the status line, at most one for each opening and arrival

private:
    struct Local { // a font file of this device
        qint64 size = -1, time = 0;
        QString name; // in a project; "" when it cannot go into one
        fontfile::Info info;
    };
    void addStep();
    void arrived(const QStringList &families);
    void startReading();
    void readSlice();
    void readingDone();
    void hashingDone();
    void evaluate();
    void sendNext();
    void handOver();
    bool keysPaused() const;
    QStringList localFiles(const QString &family) const;
    QStringList namesOf(const QString &family) const;
    QStringList removedList() const;
    bool writeRemovedList(const QStringList &families);
    QString folder() const { return m_folder; }
    void join();

    QPointer<Project> m_project;
    QPointer<collab::ServiceClient> m_client;
    QString m_folder;
    bool m_shared = false, m_stopped = false, m_evaluated = false, m_noted = false;
    std::shared_ptr<fontuse::Scan> m_scan;
    std::shared_ptr<std::atomic<bool>> m_halt;
    std::shared_ptr<QHash<QString, Local>> m_hashed; // what the thread worked out
    QThread *m_thread = nullptr;
    bool m_reading = false, m_again = false;
    QTimer m_readTimer, m_sliceTimer, m_addTimer, m_sendTimer;
    QStringList m_left;            // font files still to be made known
    QStringList m_arrived;         // families that came with them
    QList<Row> m_rows;
    QStringList m_toSend;          // paths on this device
    QSet<QString> m_tried;         // the names of files that were handed over in this session
    bool m_sendNoted = false;
};

// Lays out anew what is shown in one of the families (a font of a project arrived): the texts and notes in memory, the documents of all
// views, mind maps, and the parts of the windows drawn in it. No text is changed and nothing becomes unsaved.
void layOutAnew(const QStringList &families, Project *project);

} // namespace qb
