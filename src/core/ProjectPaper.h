#pragma once
// One paper for the whole project (0.112.0; before, page view, printing and compiling had three papers that knew nothing of
// each other): File > Paper Size and Margins, chosen first in the window for new projects.
//  - The pages on the screen (View > Text Editing > Page View) always show it. It is stored as the page of the page view
//    (uiState "pageSetup", DocumentStore::pageSetup), so versions before 0.112 read it as that.
//  - Printing uses it, unless the print settings have a paper of their own (PrintSettings::ownPaper).
//  - Compiled files take its size, not its margins, where CompileProjectSettings::paper says so (compile::pageFor).
// A project made before 0.112 keeps the paper each of the three had until the writer changes it.

#include "core/PageSetup.h"
#include "core/ProjectTypes.h"

#include <QString>

namespace qb {

class Project;

struct ProjectPaper {
    PageSetup page;
    bool printing = true;  // printing uses it
    bool compiling = true; // the chosen compile format uses it

    // The paper of a project (also of one without open documents); without a project that of new projects
    static PageSetup of(const Project *p);
    // compile: the settings as they stand in the compile window, instead of the stored ones
    static ProjectPaper ofProject(const Project *p, const CompileProjectSettings *compile = nullptr);
    void store(Project *p, const CompileProjectSettings *compile = nullptr) const;

    // CompileProjectSettings::paper as it is written into the project file ("" = the format's)
    static QString compileKey(CompilePaper paper);
    static CompilePaper compilePaper(const QString &key);
};

} // namespace qb
