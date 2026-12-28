#include "core/ProjectPapers.h"

#include "compile/CompileFormat.h"
#include "core/DocumentStore.h"
#include "core/PrintSettings.h"
#include "core/Project.h"

namespace qb {

namespace {
const QString kPages = QStringLiteral("pageSetup");
const QString kCompiled = QStringLiteral("compiled"), kPrinted = QStringLiteral("printed"), kFormat = QStringLiteral("format");
QVariantMap *g_others = nullptr;
} // namespace

PageSetup ProjectPapers::ofPages(const Project *p)
{
    if (!p)
        return PageSetup::standard();
    if (p->docs())
        return p->docs()->pageSetup();
    return PageSetup::fromVariant(p->uiState.value(kPages).toMap(), PageSetup::standard());
}

ProjectPapers ProjectPapers::ofProject(const Project *p, const CompileProjectSettings *compile)
{
    ProjectPapers out;
    out.pages = out.compiled = out.printed = ofPages(p);
    if (!p)
        return out;
    const CompileProjectSettings &c = compile ? *compile : p->compile;
    const compile::Format format = compile::formatByName(c.formatName);
    out.formatSize = !compile::takesOwnPaper(format, c.paper);
    out.compiled = out.formatSize ? compile::paperOf(format) : c.sheet;
    out.printed = PrintSettings::ofProject(p).page;
    return out;
}

void ProjectPapers::store(Project *p, const CompileProjectSettings *compile) const
{
    if (!p)
        return;
    const PageSetup next = pages.normalized();
    if (p->docs())
        p->docs()->setPageSetup(next);
    // written down also where it is the paper of new projects, so that the project keeps it when that one changes
    if (!p->uiState.contains(kPages) || PageSetup::fromVariant(p->uiState.value(kPages).toMap(), PageSetup()) != next) {
        p->uiState[kPages] = next.toVariant();
        p->markIndexDirty();
    }
    // (a printer's paper that was not set yet would go along with that of Page View)
    if (PrintSettings::ofProject(p).page != printed.normalized())
        PrintSettings::storePage(p, printed.normalized());

    const CompileProjectSettings &c = compile ? *compile : p->compile;
    const CompilePaper chosen = compile::choosePaper(compile::formatByName(c.formatName), c.paper, !formatSize);
    const PageSetup sheet = formatSize ? c.sheet : compiled.normalized();
    if (chosen != p->compile.paper || (chosen != CompilePaper::Format && sheet != p->compile.sheet)) {
        p->compile.paper = chosen;
        p->compile.sheet = sheet;
        p->markIndexDirty();
    }
}

bool ProjectPapers::same() const { return pages.sameSize(compiled) && pages.sameSize(printed); }

void ProjectPapers::setAll(const PageSetup &s)
{
    pages = pages.withSizeOf(s);
    compiled = compiled.withSizeOf(s);
    printed = printed.withSizeOf(s);
    formatSize = false;
}

ProjectPapers ProjectPapers::standard()
{
    ProjectPapers out;
    out.pages = PageSetup::standard();
    const QVariantMap other = standardOthers();
    const QVariantMap compiled = other.value(kCompiled).toMap();
    out.formatSize = compiled.value(kFormat).toBool();
    out.compiled = out.formatSize ? out.pages : PageSetup::fromVariant(compiled, out.pages);
    // (0.111 and before: only File > Print Settings kept a printer's paper for new projects)
    out.printed = PageSetup::fromVariant(other.contains(kPrinted) ? other.value(kPrinted).toMap()
                                                                  : PrintSettings::standardMap().value(QStringLiteral("page")).toMap(),
                                         out.pages);
    return out;
}

QVariantMap ProjectPapers::others() const
{
    return {{kCompiled, formatSize ? QVariantMap{{kFormat, true}} : compiled.normalized().toVariant()},
            {kPrinted, printed.normalized().toVariant()}};
}

QVariantMap ProjectPapers::standardOthers() { return g_others ? *g_others : QVariantMap(); }

void ProjectPapers::setStandardOthers(const QVariantMap &m)
{
    if (!g_others)
        g_others = new QVariantMap;
    *g_others = m;
}

QString ProjectPapers::compileKey(CompilePaper paper)
{
    switch (paper) {
    case CompilePaper::Own: return QStringLiteral("own");
    case CompilePaper::OwnAlways: return QStringLiteral("always");
    case CompilePaper::Format: break;
    }
    return {};
}

CompilePaper ProjectPapers::compilePaper(const QString &key)
{
    if (key == QLatin1String("own") || key == QLatin1String("project")) // (project: test versions of 0.112.0)
        return CompilePaper::Own;
    if (key == QLatin1String("always"))
        return CompilePaper::OwnAlways;
    return CompilePaper::Format;
}

void ProjectPapers::completeCompileSheet(Project *p)
{
    if (p->compile.paper != CompilePaper::Format && p->compile.sheet.width <= 0)
        p->compile.sheet = ofPages(p);
}

} // namespace qb
