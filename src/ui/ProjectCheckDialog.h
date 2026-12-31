#pragma once
// Project > Check and Clean Up... (0.114.0): the window of core/ProjectCheck.h. It looks through the project, its old copies, and its backups, and shows what it
// found: what takes up space, whether every file can be read, and which texts stand only in an old copy. That part changes nothing.
// Clean Up... leads to the pages that do (core/ProjectCleanup.h, ui/ProjectCheckDialogClean.cpp): what goes, with safe answers already set; the work; and the
// cleanups that were made, each with its way back.
#include "core/ProjectCheck.h"
#include "core/ProjectCleanup.h"

#include <QSet>
#include <QDialog>

#include <functional>
#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;

namespace qb {

class Project;

class ProjectCheckDialog : public QDialog
{
    Q_OBJECT
public:
    // backupFolder: the one that is chosen (empty: the standard one)
    // before: called before the files are read (the window saves the project)
    explicit ProjectCheckDialog(Project *project, const QString &backupFolder, QWidget *parent = nullptr, std::function<void()> before = {});
    ~ProjectCheckDialog() override;

    void addPlace(const QString &path);   // a folder, or a single backup, that is looked into as well: read only, and forgotten with the window
    QStringList places() const { return m_places; }
    bool run();                           // the button Look: true when it went through
    // the six words of a recovery sheet, or a key file and its passphrase, for the first backup that this device cannot open
    bool openMore(const QString &words, QString *why);
    bool openMore(const QString &keyFile, const QString &passphrase, QString *why);
    const projectcheck::Result &result() const { return m_result; }
    QString numbers() const;              // the numbers alone: no text, no title, no name of a file or a folder
    bool saveNumbers(const QString &file, QString *why) const;

    void showCleanups();                  // the page with the cleanups that were made
    // Without a question: what the buttons do after theirs
    cleanup::Outcome cleanUp(const cleanup::Wanted &w);
    cleanup::Report undo(const QString &first);
    cleanup::Outcome deleteForGood(const QString &first);

    void reject() override;

signals:
    void showDocument(const QString &id); // the writer wants to see this document (the window stays)
    void newDocument(const QString &title, const QString &text); // ... and this passage in a document of its own
    void changed();                       // snapshots or files of the project went, or came back

private:
    enum Page { Start, Found, Choose, Working, Cleanups };
    void makePages();                    // the last three
    void go(Page page);
    projectcheck::Options options();
    // Runs it in a thread of its own; the window goes on meanwhile, and `tick` tells how far it is
    void aside(const std::function<void()> &work, const std::function<void()> &tick);
    void dropKept();
    const projectcheck::Finding *passage() const; // the chosen one
    void showChoices();
    void showSum();
    void suggest(int newest);            // the ticks of the chosen folder: 0: as suggested; else only so many stay
    cleanup::Wanted wanted() const;
    void askAndCleanUp();
    void askAndUndo();
    void askAndDelete();
    void fillCleanups(const QString &chosen = QString());
    const cleanup::Aside *chosenCleanup() const;
    void showUnused();
    cleanup::Steps steps();
    void work(const QString &head, const std::function<void()> &what); // the page with the progress, while it runs
    void showPlaces();
    void askForMore();
    void setRunning(bool on);
    void showResult();
    void showOverview();
    void showPassages();
    void showCopies();
    void showProblems();
    void showPassage();
    const projectcheck::Copy *closedCopy() const; // the first backup without a key

    Project *m_project;
    QString m_backupFolder, m_projectId;
    bool m_standardFolder = false;
    std::function<void()> m_before;
    QStringList m_places;
    QSet<QString> m_single; // those that are one backup and not a folder
    QList<std::shared_ptr<crypto::KeyRing>> m_rings;
    projectcheck::Result m_result;
    bool m_running = false, m_stop = false;
    struct Work;
    std::shared_ptr<Work> m_work;
    QHash<QString, int> m_only;       // backups that are the only place of a file, and of how many
    QList<cleanup::Aside> m_cleanups;

    QStackedWidget *m_pages = nullptr;
    QListWidget *m_where = nullptr;
    QLabel *m_said = nullptr, *m_doing = nullptr, *m_head = nullptr, *m_what = nullptr, *m_passageHead = nullptr, *m_copiesHead = nullptr, *m_problemsHead = nullptr, *m_copyWhat = nullptr;
    QProgressBar *m_bar = nullptr;
    QTabWidget *m_tabs = nullptr;
    QTreeWidget *m_areas = nullptr, *m_findings = nullptr, *m_copies = nullptr, *m_problems = nullptr;
    QTextBrowser *m_text = nullptr;
    QLineEdit *m_search = nullptr;
    QCheckBox *m_onlyNew = nullptr, *m_snapshotsToo = nullptr;
    QPushButton *m_add = nullptr, *m_take = nullptr, *m_look = nullptr, *m_again = nullptr, *m_copyNumbers = nullptr, *m_saveNumbers = nullptr, *m_more = nullptr, *m_goTo = nullptr, *m_close = nullptr;

    QCheckBox *m_keptToo = nullptr;
    QPushButton *m_toNew = nullptr, *m_drop = nullptr, *m_clean = nullptr, *m_earlier = nullptr, *m_back = nullptr, *m_start = nullptr;
    QVBoxLayout *m_areaBoxes = nullptr;
    QWidget *m_areaPart = nullptr;
    QList<QCheckBox *> m_boxes;
    QComboBox *m_snapshotChoice = nullptr;
    QTreeWidget *m_backupChoice = nullptr, *m_cleanupList = nullptr;
    QLabel *m_choiceHead = nullptr, *m_choiceNot = nullptr, *m_sum = nullptr, *m_workHead = nullptr, *m_workDoing = nullptr, *m_report = nullptr, *m_cleanupWhat = nullptr;
    QProgressBar *m_workBar = nullptr;
    QPushButton *m_asSuggested = nullptr, *m_newestThree = nullptr, *m_undo = nullptr, *m_delete = nullptr, *m_showFolder = nullptr;
};

} // namespace qb
