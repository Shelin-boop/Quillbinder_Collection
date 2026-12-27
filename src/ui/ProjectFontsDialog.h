#pragma once
// Live Sync > Fonts of This Project (0.111.0): which fonts the project uses, whether this device has them, which ones travel with the
// project; whether this device may add its own (with the note on their licenses), and taking a font out of the project again.
#include "ui/ProjectFonts.h"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;

namespace qb {

class ProjectFontsDialog : public QDialog
{
    Q_OBJECT
public:
    ProjectFontsDialog(ProjectFonts *fonts, QWidget *parent);
    void refresh();
    // the texts of a row's second and third column
    static QString hereText(const ProjectFonts::Row &r);
    static QString projectText(const ProjectFonts::Row &r, ProjectFonts::Answer answer, bool shared);

private:
    const ProjectFonts::Row *current() const;
    void updateButtons();
    QPointer<ProjectFonts> m_fonts;
    QList<ProjectFonts::Row> m_rows;
    QTreeWidget *m_tree;
    QLabel *m_empty;
    QLabel *m_about; // what the selected row means, in a sentence
    QCheckBox *m_send;
    QPushButton *m_remove, *m_again;
};

namespace livesync {
// opens the window, or brings the one that is open to the front; null when the project has no fonts to show
ProjectFontsDialog *showProjectFontsDialog(QWidget *parent, ProjectFonts *fonts);
} // namespace livesync

} // namespace qb
