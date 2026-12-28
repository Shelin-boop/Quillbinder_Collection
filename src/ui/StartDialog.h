#pragma once
#include "core/PageSetup.h"
#include "core/ProjectTemplates.h"

#include <QDialog>
#include <optional>

class QComboBox;
class QLineEdit;
class QListWidget;
class QLabel;
class QPushButton;

namespace qb {

// "New Project" window: project templates, recent projects, open and import.
class StartDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Action { None, Create, Open, ImportScrivener };
    explicit StartDialog(QWidget *parent = nullptr, bool showRecentFirst = false);

    Action action() const { return m_action; }
    templates::Info selectedTemplate() const;
    QString projectName() const;
    QString location() const;
    QString openPath() const { return m_openPath; }
    // "Format: Scrivener 3 project (.scriv)"
    bool scrivenerFormat() const;
    // 0.112.0: the paper of the new project, for the pages on the screen, printing and compiled files; empty: what the
    // template brings along (only a template of the writer's own does)
    std::optional<PageSetup> paper() const;

private:
    void fillTemplates(const QString &category);
    void updateDescription();
    void updateCreate();
    void updatePaper();
    void locateRecent();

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
    QWidget *m_missingRow = nullptr;  // Locate... and Remove from List, for a recent project that is not there (item 190)
    QList<templates::Info> m_all;
    Action m_action = Action::None;
    QString m_openPath;
};

} // namespace qb
