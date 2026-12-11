#pragma once
// 0.100.0 (item 136): File > Options > Read Aloud > Pronunciation: the pronunciation list of the open project (core/Pronunciation.h).
// A table of word and respelling with Add, Change and Remove; each entry is edited in a dialog (ui/PronunciationDialog.h). The list
// belongs to the project: without an open project the page says so and has nothing to edit. The changes are written to the project by
// apply() (OK and Apply of the Options window); the open reading gets the new list at its next start.
// 0.104.0 (item 229): the page keeps a guarded pointer and the project's folder. Live Sync switched on in the same Options window
// closes the project and opens it again; apply() then writes into the project now open when it is the same folder, and into
// nothing when another project (or none) is open, instead of into the closed one (the crash of rc3).
// Object names: pronunciationPage, pronTable, pronAdd, pronChange, pronRemove, pronNoProject.
#include "core/Pronunciation.h"

#include <QPointer>
#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

namespace qb {

class Project;

class PronunciationPage : public QWidget
{
    Q_OBJECT
public:
    explicit PronunciationPage(Project *project, QWidget *parent = nullptr);
    void apply();                                   // the list -> the project
    pronunciation::List entries() const { return m_list; }
    void setEntries(const pronunciation::List &list);
    // the dialog's work without the dialog (the checks): add or replace an entry
    void addEntry(const pronunciation::Entry &e);
    void removeEntry(int row);
    // opens the dialog for a new entry (row < 0) or for the row's entry; true when it was accepted
    bool editEntry(int row);

private:
    void fill();
    void updateButtons();

    QPointer<Project> m_project;
    QString m_folder;                               // the project's folder, to find it again after Live Sync reopened it
    pronunciation::List m_list;
    QTableWidget *m_table = nullptr;
    QPushButton *m_add = nullptr, *m_change = nullptr, *m_remove = nullptr;
    QLabel *m_note = nullptr;
};

} // namespace qb
