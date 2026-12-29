#pragma once
// The windows for the papers of a project (0.112.0, core/ProjectPapers.h):
//  - PapersDialog, File > Paper Size and Margins: all three in one place (Page View, compiled files, the printer), each of
//    them the same setting as in its own place
//  - PageSetupDialog: one of them with every detail (a size of the writer's own, landscape, margins)
//  - PaperCombo: the list of papers in all windows that have a paper

#include "core/PageSetup.h"
#include "core/ProjectPapers.h"

#include <QComboBox>
#include <QDialog>
#include <optional>

class QCheckBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QRadioButton;

namespace qb {

class Project;

// "A4, 21 × 29.7 cm", in the writer's unit
QString paperText(const PageSetup &s);
// into the program's settings and in use at once
void storePapersForNewProjects(const ProjectPapers &papers);

// The papers to choose from, "Other Size..." for one that is not among them, and (compiled files) the compile format's
class PaperCombo : public QComboBox
{
    Q_OBJECT
public:
    explicit PaperCombo(QWidget *parent = nullptr);
    void setBrief(bool on);                               // only the names ("A4"), for a narrow place
    void setPaper(const PageSetup &s);                    // its margins stay when another paper is chosen
    void setFormatPaper(const PageSetup &paper, bool chosen); // adds the compile format's as the first one
    void setNone(const QString &text);                    // shows this line instead of a paper
    PageSetup paper() const { return m_paper; }
    bool formatChosen() const { return m_formatChosen; }

signals:
    void chosen(); // by hand

private:
    void fill();
    QString text(const PageSetup &s) const;

    PageSetup m_paper;
    std::optional<PageSetup> m_format;
    QString m_none;
    bool m_formatChosen = false, m_brief = false;
};

class PageSetupDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PageSetupDialog(const PageSetup &current, QWidget *parent = nullptr);
    PageSetup setup() const;
    void setSetup(const PageSetup &s);
    void setSizeOnly(); // without margins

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
    QGroupBox *m_marginBox;
    QLabel *m_preview, *m_info;
};

// How things stand in the window that opens the one for all papers, where that is not stored yet
struct UnsavedPapers {
    std::optional<PageSetup> printed;
    const CompileProjectSettings *compile = nullptr;
};

class PapersDialog : public QDialog
{
    Q_OBJECT
public:
    // formatPaper: the size and margins of the compile format, formatName: its name as shown
    PapersDialog(const ProjectPapers &papers, const PageSetup &formatPaper, const QString &formatName, QWidget *parent = nullptr);
    ProjectPapers papers() const { return m_papers; }
    void setPageView(bool on);
    bool pageView() const;
    bool useForNewProjects() const;

    // The window for a project; OK changes the project at once.
    static bool edit(Project *p, QWidget *parent, const UnsavedPapers &unsaved = {});

private:
    void showPapers();
    void editDetails(PageSetup *of, const QString &title);

    ProjectPapers m_papers;
    PageSetup m_formatPaper;
    PaperCombo *m_all, *m_pages, *m_compiled, *m_printed;
    QLabel *m_pagesSheet, *m_compiledSheet, *m_printedSheet; // the three at the same scale
    QCheckBox *m_pageView, *m_newProjects;
};

} // namespace qb
