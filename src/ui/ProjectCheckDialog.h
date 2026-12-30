#pragma once
// Project > Check and Clean Up... (0.114.0): the window of core/ProjectCheck.h. It looks through the project, its old copies, and its backups, and shows what it
// found: what takes up space, whether every file can be read, and which texts stand only in an old copy. There is no button in it that changes anything.
#include "core/ProjectCheck.h"

#include <QSet>
#include <QDialog>

#include <functional>
#include <memory>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;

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

    void reject() override;

signals:
    void showDocument(const QString &id); // the writer wants to see this document (the window stays)

private:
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
    QString m_backupFolder;
    bool m_standardFolder = false;
    std::function<void()> m_before;
    QStringList m_places;
    QSet<QString> m_single; // those that are one backup and not a folder
    QList<std::shared_ptr<crypto::KeyRing>> m_rings;
    projectcheck::Result m_result;
    bool m_running = false, m_stop = false;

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
};

} // namespace qb
