#pragma once
// The three papers of a project (0.112.0), each set in a place of its own and all of them in File > Paper Size and Margins:
//  - Page View: the pages on the screen, with their margins (uiState "pageSetup", DocumentStore::pageSetup)
//  - compiled files: the size only, the margins are the compile format's (CompileProjectSettings::paper and sheet;
//    compile::pageFor). The size can be left to the compile format.
//  - the printer: File > Print Current Document (PrintSettings::page). Until it is set, it is that of Page View, as in every
//    version before.
// None of them follows another one: whoever changes one by store() leaves the others as they are.

#include "core/PageSetup.h"
#include "core/ProjectTypes.h"

#include <QString>
#include <QVariantMap>

namespace qb {

class Project;

struct ProjectPapers {
    PageSetup pages;
    PageSetup compiled;      // (its margins say nothing)
    bool formatSize = false; // compiled files have the size of the compile format, which "compiled" then shows
    PageSetup printed;

    // the paper of Page View (also of a project without open documents); without a project that of new projects
    static PageSetup ofPages(const Project *p);
    // compile: the settings as they stand in the compile window, instead of the stored ones
    static ProjectPapers ofProject(const Project *p, const CompileProjectSettings *compile = nullptr);
    // writes down what is different; compile as above (the size becomes the project's at once)
    void store(Project *p, const CompileProjectSettings *compile = nullptr) const;

    // all three have the same size (the margins may differ)
    bool same() const;
    // the size of s for all three; each keeps its margins
    void setAll(const PageSetup &s);

    // The papers suggested for new projects. Page View's is PageSetup::standard(); the other two, others(), are kept beside it
    // (AppSettings::newPapers). They are not among PrintSettings::standardMap(), which projects without print settings of
    // their own follow: a paper for new projects must not change how those print.
    static ProjectPapers standard();
    QVariantMap others() const;
    static QVariantMap standardOthers();
    static void setStandardOthers(const QVariantMap &m);

    // CompileProjectSettings::paper as it is written into the project file ("" = the format's)
    static QString compileKey(CompilePaper paper);
    static CompilePaper compilePaper(const QString &key);
    // Test versions of 0.112.0 wrote "the paper of Page View" for compiled files: that size becomes their own
    static void completeCompileSheet(Project *p);
};

} // namespace qb
