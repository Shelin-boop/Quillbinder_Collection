#include "core/ProjectPaper.h"

#include "compile/CompileFormat.h"
#include "core/DocumentStore.h"
#include "core/PrintSettings.h"
#include "core/Project.h"

namespace qb {

namespace {
const QString kPage = QStringLiteral("pageSetup");
} // namespace

PageSetup ProjectPaper::of(const Project *p)
{
    if (!p)
        return PageSetup::standard();
    if (p->docs())
        return p->docs()->pageSetup();
    return PageSetup::fromVariant(p->uiState.value(kPage).toMap(), PageSetup::standard());
}

ProjectPaper ProjectPaper::ofProject(const Project *p, const CompileProjectSettings *compile)
{
    ProjectPaper out;
    out.page = of(p);
    if (!p)
        return out;
    const CompileProjectSettings &c = compile ? *compile : p->compile;
    out.printing = !PrintSettings::ofProject(p).ownPaper;
    out.compiling = compile::takesProjectPaper(compile::formatByName(c.formatName), c.paper);
    return out;
}

void ProjectPaper::store(Project *p, const CompileProjectSettings *compile) const
{
    if (!p)
        return;
    // read before the page changes: a project without print settings of its own prints on the project's paper
    PrintSettings print = PrintSettings::ofProject(p);
    const PageSetup next = page.normalized();
    if (p->docs())
        p->docs()->setPageSetup(next);
    // written down also where it is the paper of new projects, so that the project keeps it when that one changes
    if (PageSetup::fromVariant(p->uiState.value(kPage).toMap(), PageSetup()) != next || !p->uiState.contains(kPage)) {
        p->uiState[kPage] = next.toVariant();
        p->markIndexDirty();
    }
    if (printing)
        print.page = next;
    print.ownPaper = !printing;
    const PrintSettings after = PrintSettings::ofProject(p);
    if (after.ownPaper != print.ownPaper || after.page != print.page)
        PrintSettings::storeInProject(p, print);

    const CompileProjectSettings &c = compile ? *compile : p->compile;
    const CompilePaper chosen = compile::choosePaper(compile::formatByName(c.formatName), c.paper, compiling);
    if (chosen != p->compile.paper) {
        p->compile.paper = chosen;
        p->markIndexDirty();
    }
}

QString ProjectPaper::compileKey(CompilePaper paper)
{
    switch (paper) {
    case CompilePaper::Project: return QStringLiteral("project");
    case CompilePaper::ProjectAlways: return QStringLiteral("always");
    case CompilePaper::Format: break;
    }
    return {};
}

CompilePaper ProjectPaper::compilePaper(const QString &key)
{
    if (key == QLatin1String("project"))
        return CompilePaper::Project;
    if (key == QLatin1String("always"))
        return CompilePaper::ProjectAlways;
    return CompilePaper::Format;
}

} // namespace qb
