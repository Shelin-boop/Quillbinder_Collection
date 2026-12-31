#pragma once
#include "core/ProjectPapers.h"
#include "core/ProjectTemplates.h"

#include <QDialog>
#include <optional>

class QComboBox;
class QLineEdit;
class QListWidget;
class QLabel;
class QPushButton;

namespace qb {

// "New Project" window: project templates, recent projects, open and import. Mode::Check (0.114.0, File > Check and Clean Up a Project...): only the
// recent projects and Open Other..., and the chosen one is opened and looked through.
class StartDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Action { None, Create, Open, ImportScrivener, Check };
    enum class Mode { Projects, Check };
    explicit StartDialog(QWidget *parent = nullptr, bool showRecentFirst = false, Mode mode = Mode::Projects);

    Action action() const { return m_action; }
    templates::Info selectedTemplate() const;
    QString projectName() const;
    QString location() const;
    static QString newProjectFolder(); // what "Save in:" suggests: the folder of the last project, or the documents folder
    QString openPath() const { return m_openPath; }
    // "Format: Scrivener 3 project (.scriv)"
    bool scrivenerFormat() const;
    // 0.112.0: the papers of the new project (the one chosen for all three, or those suggested where they differ); empty:
    // what the template brings along (only a template of the writer's own does)
    std::optional<ProjectPapers> papers() const;

private:
    void fillTemplates(const QString &category);
    void updateDescription();
    void updateCreate();
    void updatePaper();
    void selectSuggestedPaper();
    void locateRecent();
    Action opens() const; // what an existing project is chosen for

    QListWidget *m_categories;
    QListWidget *m_templates;
    QLabel *m_description;
    QLineEdit *m_name;
    QLineEdit *m_location;
    QComboBox *m_format = nullptr;
    QComboBox *m_paper = nullptr;
    bool m_paperChosen = false;       // chosen by hand: another template does not change it
    QPushButton *m_create = nullptr;
    QLabel *m_hint = nullptr;         // why Create is off (item 192)
    QPushButton *m_check = nullptr;   // Check and Clean Up (of a recent project)
    Mode m_mode;
    QWidget *m_missingRow = nullptr;  // Locate... and Remove from List, for a recent project that is not there (item 190)
    QList<templates::Info> m_all;
    Action m_action = Action::None;
    QString m_openPath;
};

} // namespace qb
