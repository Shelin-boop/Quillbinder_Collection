#pragma once
// File > Paper Size and Margins (0.112.0; before, View > Text Editing > Page Size and Margins): the paper of the project and
// what uses it: the pages on the screen, printing, compiled files (core/ProjectPaper.h).

#include "core/PageSetup.h"
#include "core/ProjectTypes.h"

#include <QDialog>
#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QRadioButton;

namespace qb {

class Project;

// "A4, 21 × 29.7 cm", in the writer's unit
QString paperText(const PageSetup &s);

class PageSetupDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PageSetupDialog(const PageSetup &current, QWidget *parent = nullptr);
    PageSetup setup() const;
    void setSetup(const PageSetup &s);
    bool useForNewProjects() const;

    // The ticks "Use this paper for"; the window shows them once they are set.
    struct Uses {
        bool pages = false;     // the text on pages on the screen (Page View)
        bool printing = true;
        bool compiling = true;
        QString printingNow, compilingNow; // the paper of its own that each has while its tick is off
    };
    void setUses(const Uses &u);
    Uses uses() const;

    // The window for a project, also from the print settings and the compile window; OK changes the project at once.
    // printing, compile: how things stand in the window that asks, where that is not stored yet.
    static bool edit(Project *p, QWidget *parent, std::optional<bool> printing = std::nullopt,
                     const CompileProjectSettings *compile = nullptr);

private:
    PageSetup fromFields() const;
    void paperChosen();
    void updatePreview();
    double toUnit(double mm) const;
    double fromUnit(double v) const;

    bool m_metric;
    PageSetup m_given, m_givenFields; // what the window was given, and how its fields show it (they round)
    QComboBox *m_paper;
    QDoubleSpinBox *m_width, *m_height, *m_left, *m_right, *m_top, *m_bottom;
    QRadioButton *m_portrait, *m_landscape;
    QCheckBox *m_newProjects;
    QLabel *m_preview, *m_info;
    QGroupBox *m_usesBox;
    QCheckBox *m_pages, *m_printing, *m_compiling;
    QLabel *m_printingNow, *m_compilingNow;
};

} // namespace qb
