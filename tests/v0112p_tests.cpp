// One paper for the whole project, 0.112.0 (xvfb-run -a ./qb_v0112p_tests /tmp/shots; exit code = number of failed checks). The writer's
// report of 2026-12-28: page view, printing and compiling each had a paper of their own, and nothing said how they belong together.
//   - core: the project's paper (core/ProjectPaper.h), who uses it, projects of earlier versions, the project file, settings files
//   - the window for new projects asks for the paper; pages, printing and compiled files have it (a Word file and a PDF are measured)
//   - File > Paper Size and Margins: the three ticks, what each has instead, Cancel
//   - File > Print Settings and the compile window: the same paper, a paper of their own, the Change button
//   - the four windows in German: nothing is cut off
#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/PluginManager.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/PageSetup.h"
#include "core/PrintSettings.h"
#include "core/Project.h"
#include "core/ProjectPaper.h"
#include "core/ProjectTemplates.h"
#include "core/SettingsFile.h"
#include "core/Zip.h"
#include "ui/AppSettings.h"
#include "ui/CompileDialog.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/PageDialogs.h"
#include "ui/PrintDialogs.h"
#include "ui/StartDialog.h"
#include "ui/Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QGroupBox>
#include <QIcon>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QStyleOptionComboBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>
#include <QtCore/private/qlocale_p.h>

using namespace qb;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static QAction *byKey(QWidget *w, const QString &key) { return w->findChild<QAction *>(key); }

// Waits for the window of this kind that is the topmost modal one, then works in it. "opened" is false when none came.
template<typename T>
static void withModal(bool *opened, std::function<void(T *)> fn)
{
    *opened = false;
    auto *timer = new QTimer(qApp);
    timer->setInterval(50);
    auto tries = std::make_shared<int>(0);
    QObject::connect(timer, &QTimer::timeout, qApp, [=] {
        if (auto *m = qobject_cast<T *>(QApplication::activeModalWidget()); m && m->isVisible()) {
            timer->stop();
            timer->deleteLater();
            *opened = true;
            settle(150);
            fn(m);
        } else if (++*tries > 100) {
            timer->stop();
            timer->deleteLater();
            if (QWidget *other = QApplication::activeModalWidget())
                other->close();
        }
    });
    timer->start();
}
static void press(QDialog *d, QDialogButtonBox::StandardButton which)
{
    if (auto *bb = d->findChild<QDialogButtonBox *>())
        if (QPushButton *b = bb->button(which)) {
            b->click();
            return;
        }
    d->reject();
}
static void choose(QComboBox *box, int index)
{
    box->setCurrentIndex(index);
    emit box->activated(index);
}
template<typename T>
static T *part(QWidget *in, const char *name) { return in->findChild<T *>(QLatin1String(name)); }

static PageSetup named(const char *paper, double margin = 25)
{
    PageSetup s;
    s.left = s.right = s.top = s.bottom = margin;
    return s.onPaper(QLatin1String(paper));
}
static QString size(const PageSetup &s) { return QStringLiteral("%1 %2x%3").arg(s.paper).arg(s.sizeMm().width()).arg(s.sizeMm().height()); }
static bool is(const compile::PageSettings &p, double w, double h) { return qAbs(p.widthMm - w) < 0.3 && qAbs(p.heightMm - h) < 0.3; }
static QString size(const compile::PageSettings &p) { return QStringLiteral("%1x%2").arg(p.widthMm).arg(p.heightMm); }

// the page of the manuscript as it would be compiled with the project's own settings
static compile::PageSettings compiled(Project *p)
{
    compile::Compiler c(p, compile::formatByName(p->compile.formatName), p->compile, {QStringLiteral("Ada"), QStringLiteral("Keeper")});
    return c.build().page;
}
// the sheet of a Word file, in twentieths of a point ("8392 11906")
static QString docxSheet(const QString &file)
{
    const QString xml = QString::fromUtf8(ZipReader(file).fileData(QStringLiteral("word/document.xml")));
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("<w:pgSz w:w=\"(\\d+)\" w:h=\"(\\d+)\"")).match(xml);
    return m.captured(1) + QLatin1Char(' ') + m.captured(2);
}
static bool twips(const QString &sheet, double wMm, double hMm)
{
    const QStringList l = sheet.split(QLatin1Char(' '));
    return l.size() == 2 && qAbs(l[0].toInt() - wMm / 25.4 * 1440) < 3 && qAbs(l[1].toInt() - hMm / 25.4 * 1440) < 3;
}

static std::unique_ptr<Project> project(const QString &dir, const QString &name)
{
    QString err;
    auto p = Project::create(dir, name, &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return p;
    }
    BinderItem *it = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("The Lamp"));
    p->docs()->text(it->id)->setPlainText(QStringLiteral("The keeper climbed the stairs with the oil. Below him the sea kept its own count."));
    p->save(&err);
    return p;
}

// ------------------------------------------------------------------ core
static void core(const QString &tmp)
{
    std::printf("== the project's paper and who uses it\n");
    QString err;
    auto p = project(tmp, QStringLiteral("Core"));
    if (!p)
        return;
    const QString file = Project::resolveProjectFile(p->folderPath());
    auto fileText = [&file] {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };

    // a project as earlier versions made them
    p->docs()->setPageSetup(named("A5"));
    ProjectPaper now = ProjectPaper::ofProject(p.get());
    check(now.printing && !now.compiling && size(PrintSettings::ofProject(p.get()).page) == size(named("A5")) && is(compiled(p.get()), 210, 297),
          QStringLiteral("a project of an earlier version: printing follows the paper, compiled files keep the size of the format (A4)"),
          QStringLiteral("%1 %2 %3").arg(now.printing).arg(now.compiling).arg(size(compiled(p.get()))));
    p->save(&err);
    check(!fileText().contains(QLatin1String(" paper=\"")), QStringLiteral("... and nothing new is written into its Compile settings"));

    // one paper for all three
    now.page = named("A5", 15);
    now.compiling = true;
    now.store(p.get());
    const compile::PageSettings a5 = compiled(p.get());
    const PrintSettings printed = PrintSettings::ofProject(p.get());
    check(size(p->docs()->pageSetup()) == size(named("A5")) && printed.page == p->docs()->pageSetup() && !printed.ownPaper && is(a5, 148, 210),
          QStringLiteral("one paper for all three: the pages on the screen, printing and compiled files are A5"), size(printed.page) + QLatin1Char(' ') + size(a5));
    check(qAbs(printed.page.left - 15) < 0.01 && qAbs(a5.marginLeftMm - 25.4) < 0.01 && qAbs(a5.marginTopMm - 25.4) < 0.01,
          QStringLiteral("... printing has its margins (15 mm), compiled files those of the compile format (25.4 mm)"),
          QStringLiteral("%1 %2").arg(printed.page.left).arg(a5.marginLeftMm));

    // the project file and a settings file
    p->save(&err);
    const QString folder = p->folderPath();
    const QJsonObject captured = settingsfile::capture(p.get());
    p.reset();
    p = Project::open(folder, &err);
    check(p && p->compile.paper == CompilePaper::Project && is(compiled(p.get()), 148, 210) && !PrintSettings::ofProject(p.get()).ownPaper,
          QStringLiteral("saved and opened again: the same"), err);
    if (!p)
        return;
    auto other = project(tmp, QStringLiteral("Other"));
    if (other) {
        PrintSettings s = PrintSettings::ofProject(other.get());
        s.comments = true;
        PrintSettings::storeInProject(other.get(), s); // (print settings of its own, on the project's paper: A4)
        settingsfile::applyData(other.get(), settingsfile::PageSetup, captured.value(settingsfile::key(settingsfile::PageSetup)), nullptr);
        const PrintSettings after = PrintSettings::ofProject(other.get());
        check(size(other->docs()->pageSetup()) == size(named("A5")) && !after.ownPaper && after.comments && size(after.page) == size(named("A5"))
                  && is(compiled(other.get()), 210, 297),
              QStringLiteral("the paper from a settings file: printing goes on using the project's paper, compiling stays as it was"), size(after.page));
        QStringList notes;
        settingsfile::applyData(other.get(), settingsfile::Compile, captured.value(settingsfile::key(settingsfile::Compile)), &notes);
        check(is(compiled(other.get()), 148, 210), QStringLiteral("... and the compile settings from it bring the tick for compiled files"),
              size(compiled(other.get())));
    }

    // printing with a paper of its own
    now = ProjectPaper::ofProject(p.get());
    now.printing = false;
    now.store(p.get());
    now.page = named("US Letter");
    now.store(p.get());
    check(PrintSettings::ofProject(p.get()).ownPaper && size(PrintSettings::ofProject(p.get()).page) == size(named("A5"))
              && size(p->docs()->pageSetup()) == size(named("US Letter")) && is(compiled(p.get()), 215.9, 279.4),
          QStringLiteral("without the tick for printing, printing keeps its paper (A5) when the project's becomes US Letter"),
          size(PrintSettings::ofProject(p.get()).page));
    now.printing = true;
    now.store(p.get());
    check(!PrintSettings::ofProject(p.get()).ownPaper && size(PrintSettings::ofProject(p.get()).page) == size(named("US Letter")),
          QStringLiteral("... with the tick again, it is US Letter as well"));
    // equal papers, but kept apart by the writer
    now.printing = false;
    now.store(p.get());
    check(PrintSettings::ofProject(p.get()).ownPaper, QStringLiteral("a paper of its own that is the same size stays one of its own"));
    now.printing = true;
    now.store(p.get());
    // the paper changed without the print settings (an earlier version on another device does so): printing follows it
    p->docs()->setPageSetup(named("A6"));
    check(!PrintSettings::ofProject(p.get()).ownPaper && size(PrintSettings::ofProject(p.get()).page) == size(named("A6")),
          QStringLiteral("the project's paper changed by an earlier version: printing follows it"), size(PrintSettings::ofProject(p.get()).page));

    // a project of an earlier version whose two papers differ, or differ only by what the fields rounded in inches
    {
        auto old = project(tmp, QStringLiteral("Old"));
        if (old) {
            QVariantMap m = PrintSettings().toVariant();
            m.remove(QStringLiteral("ownPaper"));
            m[QStringLiteral("page")] = named("A5").toVariant();
            old->docs()->setPageSetup(named("A4"));
            old->uiState[QStringLiteral("printSettings")] = m;
            const PrintSettings s = PrintSettings::ofProject(old.get());
            check(s.ownPaper && size(s.page) == size(named("A5")), QStringLiteral("an older project whose two papers differ prints on the paper it printed on"),
                  size(s.page));
            m[QStringLiteral("page")] = named("A4", 24.892).toVariant(); // 0.98 in, the field's 25 mm
            old->uiState[QStringLiteral("printSettings")] = m;
            const bool rounded = PrintSettings::ofProject(old.get()).ownPaper;
            m[QStringLiteral("page")] = named("A4", 25.2).toVariant();
            old->uiState[QStringLiteral("printSettings")] = m;
            check(!rounded && PrintSettings::ofProject(old.get()).ownPaper,
                  QStringLiteral("... what the fields round away is no other paper, 0.2 mm more margin is one"));
        }
    }

    std::printf("== the compile format's paper or the project's\n");
    const compile::Format times = compile::formatByName(QStringLiteral("Manuscript (Times)")), book = compile::formatByName(QStringLiteral("Paperback (6 x 9 in)"));
    using compile::pageFor;
    using compile::choosePaper;
    check(!compile::hasSizeOfItsOwn(times) && compile::hasSizeOfItsOwn(book) && is(pageFor(times, CompilePaper::Project, named("A5")), 148, 210)
              && is(pageFor(book, CompilePaper::Project, named("A5")), 152.4, 228.6) && is(pageFor(book, CompilePaper::ProjectAlways, named("A5")), 148, 210)
              && is(pageFor(times, CompilePaper::Format, named("A5")), 210, 297),
          QStringLiteral("a manuscript format takes the project's paper; a paperback keeps its size unless the writer says otherwise"));
    check(choosePaper(times, CompilePaper::Format, true) == CompilePaper::Project && choosePaper(book, CompilePaper::Project, true) == CompilePaper::ProjectAlways
              && choosePaper(book, CompilePaper::ProjectAlways, false) == CompilePaper::Project && choosePaper(times, CompilePaper::Project, false) == CompilePaper::Format
              && choosePaper(book, CompilePaper::Project, false) == CompilePaper::Project && choosePaper(times, CompilePaper::ProjectAlways, true) == CompilePaper::ProjectAlways,
          QStringLiteral("choosing one or the other changes no more than needed"));
    PageSetup tiny = named("A6");
    tiny.paper = QStringLiteral("Custom");
    tiny.width = 60;
    tiny.height = 90;
    const compile::PageSettings t = pageFor(times, CompilePaper::Project, tiny);
    check(is(t, 60, 90) && t.widthMm - t.marginLeftMm - t.marginRightMm > 29.9 && t.heightMm - t.marginTopMm - t.marginBottomMm > 29.9,
          QStringLiteral("a very small sheet leaves room for text: its margins shrink"), QStringLiteral("%1 %2").arg(t.marginLeftMm).arg(t.marginTopMm));
    PageSetup wide = named("A5");
    wide.landscape = true;
    check(is(pageFor(times, CompilePaper::Project, wide), 210, 148), QStringLiteral("landscape is taken over"));
}

// ------------------------------------------------------------------ the window for new projects
static void newProjects(MainWindow &w, const QString &tmp)
{
    std::printf("== a new project asks for the paper\n");
    bool opened = false;
    auto make = [&](const QString &name, const char *paper, bool scriv, const QString &templateName, QString *shown) {
        withModal<StartDialog>(&opened, [&, name, paper, scriv, templateName, shown](StartDialog *d) {
            if (!templateName.isEmpty()) {
                auto lists = d->findChildren<QListWidget *>();
                for (QListWidget *categories : lists)
                    for (int c = 0; c < categories->count(); ++c)
                        if (categories->item(c)->text() == QLatin1String("My Templates"))
                            categories->setCurrentRow(c);
                for (QListWidget *l : lists)
                    for (int i = 0; i < l->count(); ++i)
                        if (l->item(i)->text() == templateName)
                            l->setCurrentRow(i);
                settle(100);
            }
            part<QLineEdit>(d, "projectName")->setText(name);
            part<QLineEdit>(d, "projectLocation")->setText(tmp);
            part<QComboBox>(d, "projectFormat")->setCurrentIndex(scriv ? 1 : 0);
            auto *box = part<QComboBox>(d, "projectPaper");
            if (shown)
                *shown = box->currentText();
            if (paper)
                choose(box, box->findData(QLatin1String(paper)));
            shot(d, QStringLiteral("new-project-") + QString(name).toLower());
            part<QPushButton>(d, "startCreate")->click();
        });
        w.showStartDialog(false);
        settle(600);
        return opened ? w.project() : nullptr;
    };
    QString shown;
    Project *p = make(QStringLiteral("Harbour"), "A5", false, QString(), &shown);
    check(p && shown.startsWith(QLatin1String("A4, 21")) && shown.contains(QLatin1String("29")), QStringLiteral("the window suggests A4 where that is the usual paper"), shown);
    auto allA5 = [](Project *q) {
        return q && size(q->docs()->pageSetup()) == size(named("A5")) && size(PrintSettings::ofProject(q).page) == size(named("A5"))
               && !PrintSettings::ofProject(q).ownPaper && is(compiled(q), 148, 210);
    };
    check(allA5(p), QStringLiteral("A5 chosen: the pages on the screen, printing and compiled files are A5"), p ? size(compiled(p)) : QString());
    p = make(QStringLiteral("Lantern"), "A5", true, QString(), nullptr);
    check(allA5(p) && !p->scrivenerPath.isEmpty(), QStringLiteral("... also of a new project in Scrivener format"), p ? size(compiled(p)) : QString());
    p = make(QStringLiteral("Beacon"), nullptr, false, QString(), nullptr);
    check(p && size(p->docs()->pageSetup()) == size(named("A4")) && p->uiState.contains(QStringLiteral("pageSetup")) && p->compile.paper == CompilePaper::Project,
          QStringLiteral("nothing chosen: A4 for all three, written down in the project"));

    // a template of the writer's own brings its paper
    if (p) {
        ProjectPaper mine = ProjectPaper::ofProject(p);
        mine.page = named("US Letter", 20);
        mine.compiling = false;
        mine.store(p);
        QString err;
        check(templates::saveAsTemplate(p, QStringLiteral("My Letter"), QStringLiteral("My Templates"), QString(), &err), QStringLiteral("(a template is made)"), err);
    }
    p = make(QStringLiteral("Tern"), nullptr, false, QStringLiteral("My Letter"), &shown);
    check(p && shown == QLatin1String("As in the template") && size(p->docs()->pageSetup()) == size(named("US Letter")) && qAbs(p->docs()->pageSetup().left - 20) < 0.01
              && p->compile.paper == CompilePaper::Format,
          QStringLiteral("a template of the writer's own: its paper stays as it is"), shown + QLatin1Char(' ') + (p ? size(p->docs()->pageSetup()) : QString()));
    p = make(QStringLiteral("Gull"), "A5", false, QStringLiteral("My Letter"), nullptr);
    check(allA5(p), QStringLiteral("... unless another paper is chosen"), p ? size(compiled(p)) : QString());
}

// ------------------------------------------------------------------ File > Paper Size and Margins
static void paperWindow(MainWindow &w, const QString &tmp)
{
    std::printf("== File > Paper Size and Margins\n");
    w.adoptProject(project(tmp, QStringLiteral("Window")), true);
    settle(500);
    Project *p = w.project();
    if (!p)
        return;
    QAction *act = byKey(&w, QStringLiteral("pageSetup"));
    auto inMenu = [&](const QString &menu, const QString &sub) {
        for (QAction *top : w.menuBar()->actions()) {
            if (QString(top->text()).remove(QLatin1Char('&')) != menu || !top->menu())
                continue;
            if (sub.isEmpty())
                return top->menu()->actions().contains(act);
            for (QAction *a : top->menu()->actions())
                if (a->menu() && QString(a->text()).remove(QLatin1Char('&')) == sub)
                    return a->menu()->actions().contains(act);
        }
        return false;
    };
    check(act && act->isEnabled() && inMenu(QStringLiteral("File"), QString()) && !inMenu(QStringLiteral("View"), QStringLiteral("Text Editing")),
          QStringLiteral("the command stands in the File menu beside the print settings, no longer under View > Text Editing"));

    bool opened = false;
    QString compilingNow;
    bool first = false;
    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        const PageSetupDialog::Uses u = d->uses();
        compilingNow = part<QLabel>(d, "pageCompilingNow")->text();
        first = part<QGroupBox>(d, "pageUses")->isVisible() && !u.pages && u.printing && !u.compiling && part<QLabel>(d, "pageCompilingNow")->isVisible()
                && !part<QLabel>(d, "pagePrintingNow")->isVisible();
        shot(d, QStringLiteral("paper-window"));
        choose(part<QComboBox>(d, "pagePaper"), part<QComboBox>(d, "pagePaper")->findData(QStringLiteral("A5")));
        part<QCheckBox>(d, "pageUseCompiling")->setChecked(true);
        part<QCheckBox>(d, "pageUsePages")->setChecked(true);
        press(d, QDialogButtonBox::Cancel);
    });
    act->trigger();
    settle(200);
    check(opened && first && compilingNow.contains(QLatin1String("A4")) && compilingNow.contains(QLatin1String("Manuscript (Times)")),
          QStringLiteral("a project of an earlier version: ticks for printing only; a line names the paper of the compiled files"), compilingNow);
    check(size(p->docs()->pageSetup()) == size(named("A4")) && !p->docs()->pageView() && p->compile.paper == CompilePaper::Format, QStringLiteral("Cancel changes nothing"));

    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        choose(part<QComboBox>(d, "pagePaper"), part<QComboBox>(d, "pagePaper")->findData(QStringLiteral("A5")));
        part<QDoubleSpinBox>(d, "pageLeft")->setValue(units::metric() ? 1.8 : 0.71);
        part<QCheckBox>(d, "pageUseCompiling")->setChecked(true);
        part<QCheckBox>(d, "pageUsePages")->setChecked(true);
        shot(d, QStringLiteral("paper-window-all-three"));
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(500);
    check(opened && size(p->docs()->pageSetup()) == size(named("A5")) && size(PrintSettings::ofProject(p).page) == size(named("A5")) && is(compiled(p), 148, 210),
          QStringLiteral("OK with all three ticks: one paper for the pages, printing and compiled files"), size(compiled(p)));
    check(p->docs()->pageView() && byKey(&w, QStringLiteral("pageView"))->isChecked(), QStringLiteral("... the text is shown on pages, and View > Text Editing > Page View has its tick"));
    shot(&w, QStringLiteral("window-on-pages"));

    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        const PageSetupDialog::Uses u = d->uses();
        first = u.pages && u.printing && u.compiling;
        choose(part<QComboBox>(d, "pagePaper"), part<QComboBox>(d, "pagePaper")->findData(QStringLiteral("US Letter")));
        part<QCheckBox>(d, "pageUsePrinting")->setChecked(false);
        part<QCheckBox>(d, "pageUsePages")->setChecked(false);
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(opened && first && !p->docs()->pageView() && size(PrintSettings::ofProject(p).page) == size(named("A5")) && PrintSettings::ofProject(p).ownPaper
              && is(compiled(p), 215.9, 279.4),
          QStringLiteral("without the tick for printing: printing stays on A5, compiled files become US Letter, the text is a column again"),
          size(PrintSettings::ofProject(p).page));
    QString printingNow;
    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        printingNow = part<QLabel>(d, "pagePrintingNow")->isVisible() ? part<QLabel>(d, "pagePrintingNow")->text() : QString();
        shot(d, QStringLiteral("paper-window-own-print-paper"));
        press(d, QDialogButtonBox::Cancel);
    });
    act->trigger();
    settle(200);
    check(printingNow.contains(QLatin1String("A5")) && printingNow.contains(QLatin1String("Print Settings")), QStringLiteral("... and the window says so"), printingNow);

    // the paper of new projects
    const QString before = AppSettings::instance().newPageSetup;
    const PageSetup standard = PageSetup::standard();
    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        part<QCheckBox>(d, "pageNewProjects")->setChecked(true);
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(200);
    {
        StartDialog sd(&w);
        const std::optional<PageSetup> paper = sd.paper();
        check(size(PageSetup::standard()) == size(named("US Letter")) && paper && *paper == PageSetup::standard(),
              QStringLiteral("\"Suggest this paper for new projects\": the window for new projects has it chosen, with its margins"), paper ? size(*paper) : QString());
    }
    AppSettings::instance().newPageSetup = before;
    AppSettings::instance().save();
    PageSetup::setStandard(standard);
}

// ------------------------------------------------------------------ File > Print Settings
static void printWindow(MainWindow &w, const QString &tmp)
{
    std::printf("== the paper in File > Print Settings\n");
    w.adoptProject(project(tmp, QStringLiteral("Print")), true);
    settle(500);
    Project *p = w.project();
    if (!p)
        return;
    QAction *act = byKey(&w, QStringLiteral("printSettings"));
    bool opened = false, changed = false, first = false, after = false;
    QString text;
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        d->showTab(PrintSettingsDialog::PageTab);
        settle(100);
        auto *use = part<QCheckBox>(d, "print_projectPaper");
        first = use->isChecked() && !part<QComboBox>(d, "print_paper")->isEnabled() && !part<QDoubleSpinBox>(d, "print_left")->isEnabled()
                && part<QPushButton>(d, "print_changePaper")->isEnabled() && use->text().contains(QLatin1String("A4"));
        shot(d, QStringLiteral("print-settings"));
        // Change...: the project's paper, from here
        withModal<PageSetupDialog>(&changed, [&](PageSetupDialog *pd) {
            choose(part<QComboBox>(pd, "pagePaper"), part<QComboBox>(pd, "pagePaper")->findData(QStringLiteral("A5")));
            press(pd, QDialogButtonBox::Ok);
        });
        part<QPushButton>(d, "print_changePaper")->click();
        settle(200);
        text = use->text();
        after = use->isChecked() && part<QComboBox>(d, "print_paper")->currentData().toString() == QLatin1String("A5") && d->settings().page == p->docs()->pageSetup();
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(opened && first, QStringLiteral("printing uses the project's paper: the tick names it, the fields only show it"));
    check(changed && after && text.contains(QLatin1String("A5")) && size(p->docs()->pageSetup()) == size(named("A5")) && size(PrintSettings::ofProject(p).page) == size(named("A5")),
          QStringLiteral("Change... opens File > Paper Size and Margins: the paper of the project is changed right there"), text);
    {
        PageSetup wide = named("A4");
        wide.landscape = true;
        wide.left = 120; // (more than the fields for printing took before)
        PrintSettings s;
        PrintSettingsDialog d(s, wide, &w);
        const bool same = d.settings().page == wide && !d.settings().ownPaper;
        part<QCheckBox>(&d, "print_projectPaper")->setChecked(false);
        check(same && d.settings().ownPaper && d.settings().page.looksLike(wide) && !part<QPushButton>(&d, "print_changePaper")->isEnabled(),
              QStringLiteral("a margin of 12 cm is taken over whole, also into a paper of its own"), QString::number(d.settings().page.left));
    }

    // a paper of its own
    bool enabled = false;
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        d->showTab(PrintSettingsDialog::PageTab);
        part<QCheckBox>(d, "print_projectPaper")->setChecked(false);
        enabled = part<QComboBox>(d, "print_paper")->isEnabled() && part<QDoubleSpinBox>(d, "print_left")->isEnabled()
                  && part<QComboBox>(d, "print_paper")->currentData().toString() == QLatin1String("A5");
        choose(part<QComboBox>(d, "print_paper"), part<QComboBox>(d, "print_paper")->findData(QStringLiteral("US Letter")));
        settle(100);
        shot(d, QStringLiteral("print-settings-own-paper"));
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(enabled && PrintSettings::ofProject(p).ownPaper && size(PrintSettings::ofProject(p).page) == size(named("US Letter")) && size(p->docs()->pageSetup()) == size(named("A5")),
          QStringLiteral("without the tick, printing has a paper of its own; the project's stays A5"), size(PrintSettings::ofProject(p).page));

    // the tick in the nested window counts for this one
    bool ticked = false;
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        withModal<PageSetupDialog>(&changed, [&](PageSetupDialog *pd) {
            ticked = !pd->uses().printing;
            part<QCheckBox>(pd, "pageUsePrinting")->setChecked(true);
            press(pd, QDialogButtonBox::Ok);
        });
        part<QPushButton>(d, "print_changePaper")->click();
        settle(200);
        ticked = ticked && part<QCheckBox>(d, "print_projectPaper")->isChecked() && size(d->settings().page) == size(named("A5"));
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(ticked && !PrintSettings::ofProject(p).ownPaper && size(PrintSettings::ofProject(p).page) == size(named("A5")),
          QStringLiteral("the tick for printing in the paper window counts in the print settings, too"), size(PrintSettings::ofProject(p).page));

    // new projects print on their own paper, whatever this one has
    const QString before = AppSettings::instance().newPrintSettings;
    const QVariantMap standard = PrintSettings::standardMap();
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        part<QCheckBox>(d, "print_newProjects")->setChecked(true);
        part<QCheckBox>(d, "print_notes")->setChecked(true);
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    auto fresh = project(tmp, QStringLiteral("Fresh"));
    check(fresh && PrintSettings::ofProject(fresh.get()).notes && size(PrintSettings::ofProject(fresh.get()).page) == size(named("A4")) && !PrintSettings::ofProject(fresh.get()).ownPaper,
          QStringLiteral("\"Use these settings for new projects as well\" takes the settings along, not the paper of this project"));
    AppSettings::instance().newPrintSettings = before;
    AppSettings::instance().save();
    PrintSettings::setStandardMap(standard);
}

// ------------------------------------------------------------------ File > Compile
static void compileWindow(MainWindow &w, const QString &tmp)
{
    std::printf("== the paper in the compile window\n");
    w.adoptProject(project(tmp, QStringLiteral("Compile")), true);
    settle(500);
    Project *p = w.project();
    if (!p)
        return;
    p->docs()->setPageSetup(named("A5"));
    CompileDialog dlg(p, &w);
    dlg.show();
    settle(400);
    auto *box = part<QComboBox>(&dlg, "compilePaper");
    auto *formats = part<QListWidget>(&dlg, "compileFormats");
    auto pick = [&](const QString &name) {
        for (int i = 0; i < formats->count(); ++i)
            if (formats->item(i)->text() == name)
                formats->setCurrentRow(i);
        settle(100);
    };
    auto sheet = [&](const QString &name) { // compiled as a Word file, measured in it
        QString err;
        auto *exporter = part<QComboBox>(&dlg, "compileExporter");
        exporter->setCurrentIndex(exporter->findData(QStringLiteral("docx")));
        part<QPushButton>(&dlg, "compileSave")->click(); // (compileTo works with the project's settings, as after Compile...)
        const QString file = tmp + QLatin1Char('/') + name + QStringLiteral(".docx");
        dlg.compileTo(file, &err);
        return err.isEmpty() ? docxSheet(file) : err;
    };
    check(box && box->count() == 2 && box->currentIndex() == 1 && box->itemText(0).contains(QLatin1String("A5")) && box->itemText(1).contains(QLatin1String("A4")),
          QStringLiteral("the window names both papers; a project of an earlier version has the format's"), box ? box->currentText() : QString());
    if (!box)
        return;
    shot(&dlg, QStringLiteral("compile-window"));
    check(twips(sheet(QStringLiteral("format")), 210, 297), QStringLiteral("... and its Word file is A4 as before"));
    choose(box, 0);
    const QString chosen = sheet(QStringLiteral("project"));
    check(twips(chosen, 148, 210), QStringLiteral("the project's paper chosen: the Word file is A5"), chosen);
    pick(QStringLiteral("Paperback (6 x 9 in)"));
    check(box->currentIndex() == 1 && box->currentText().contains(QLatin1String("6 x 9")) && twips(sheet(QStringLiteral("paperback")), 152.4, 228.6),
          QStringLiteral("the paperback format keeps its size, and the window shows it"), box->currentText());
    pick(QStringLiteral("Modern"));
    check(box->currentIndex() == 0, QStringLiteral("... another format has the project's paper again"), box->currentText());
    // a PDF has it as well
    {
        QString err;
        auto *exporter = part<QComboBox>(&dlg, "compileExporter");
        exporter->setCurrentIndex(exporter->findData(QStringLiteral("pdf")));
        part<QPushButton>(&dlg, "compileSave")->click();
        const QString file = tmp + QStringLiteral("/project.pdf");
        const auto r = dlg.compileTo(file, &err);
        QFile pdf(file); // (read from the file itself: a tablet has no pdfinfo)
        const QString in = pdf.open(QIODevice::ReadOnly) ? QString::fromLatin1(pdf.readAll()) : QString();
        const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("/MediaBox\\s*\\[\\s*0 0 ([\\d.]+) ([\\d.]+)")).match(in);
        check(r == CompileDialog::Compiled && qAbs(m.captured(1).toDouble() - 148 / 25.4 * 72) < 1.5 && qAbs(m.captured(2).toDouble() - 210 / 25.4 * 72) < 1.5,
              QStringLiteral("the PDF is A5, too"), m.captured(0) + err);
    }
    // Change...: from here, with the format chosen here
    pick(QStringLiteral("Paperback (6 x 9 in)"));
    bool opened = false, unticked = false;
    withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
        unticked = !d->uses().compiling && part<QLabel>(d, "pageCompilingNow")->text().contains(QLatin1String("Paperback"));
        choose(part<QComboBox>(d, "pagePaper"), part<QComboBox>(d, "pagePaper")->findData(QStringLiteral("US Letter")));
        part<QCheckBox>(d, "pageUseCompiling")->setChecked(true);
        press(d, QDialogButtonBox::Ok);
    });
    part<QPushButton>(&dlg, "compileChangePaper")->click();
    settle(200);
    check(opened && unticked && box->currentIndex() == 0 && box->currentText().contains(QLatin1String("US Letter")) && twips(sheet(QStringLiteral("letter")), 215.9, 279.4),
          QStringLiteral("Change... opens the paper window for the format chosen here; the tick puts even the paperback on the project's paper"), box->currentText());
    part<QPushButton>(&dlg, "compileSave")->click();
    settle(100);
    check(p->compile.paper == CompilePaper::ProjectAlways && p->compile.formatName == QLatin1String("Paperback (6 x 9 in)") && is(compiled(p), 215.9, 279.4),
          QStringLiteral("Save Settings keeps it with the project"));
}

// ------------------------------------------------------------------ the same windows in German (their texts are longer)
static void german(const QString &tmp)
{
    std::printf("== the four windows in German\n");
    qputenv("QB_LANGUAGE", "de");
    language::install();
    auto p = project(tmp, QStringLiteral("German"));
    if (!p)
        return;
    ProjectPaper paper = ProjectPaper::ofProject(p.get());
    paper.printing = false;
    paper.store(p.get());
    paper.page = named("US Letter");
    paper.store(p.get());
    // no text is cut off, and the window fits a small screen
    auto fits = [](QWidget *d, QString *what) {
        if (d->width() > 1200 || d->height() > 700)
            *what += QStringLiteral("window %1x%2; ").arg(d->width()).arg(d->height());
        for (QWidget *w : d->findChildren<QWidget *>()) {
            auto *label = qobject_cast<QLabel *>(w);
            const bool textual = (label && !label->text().isEmpty()) || qobject_cast<QCheckBox *>(w) || qobject_cast<QRadioButton *>(w) || qobject_cast<QPushButton *>(w);
            if (!textual || !w->isVisible())
                continue;
            const bool narrow = (label && label->wordWrap()) ? w->height() < label->heightForWidth(w->width()) : w->width() < w->sizeHint().width();
            if (narrow)
                *what += (label ? label->text() : qobject_cast<QAbstractButton *>(w)->text()).left(60) + QLatin1String("; ");
        }
        return what->isEmpty();
    };
    QString cut;
    {
        CompileProjectSettings book = p->compile; // (all three ticks off: the window at its fullest)
        book.formatName = QStringLiteral("Paperback (6 x 9 in)");
        bool opened = false, named = false, whole = false;
        withModal<PageSetupDialog>(&opened, [&](PageSetupDialog *d) {
            const PageSetupDialog::Uses u = d->uses();
            named = d->windowTitle() == QStringLiteral("Papierformat und Ränder") && !u.pages && !u.printing && !u.compiling;
            whole = fits(d, &cut);
            shot(d, QStringLiteral("de-paper-window"));
            press(d, QDialogButtonBox::Cancel);
        });
        PageSetupDialog::edit(p.get(), nullptr, std::nullopt, &book);
        check(opened && named && whole, QStringLiteral("File > Paper Size and Margins: translated, nothing is cut off"), cut);
    }
    cut.clear();
    {
        PrintSettingsDialog d(PrintSettings::ofProject(p.get()), ProjectPaper::of(p.get()));
        d.showTab(PrintSettingsDialog::PageTab);
        d.show();
        settle(300);
        const bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-print-settings"));
        check(whole && part<QCheckBox>(&d, "print_projectPaper")->text().contains(QLatin1String("Papier")), QStringLiteral("File > Print Settings: the same"), cut);
    }
    cut.clear();
    {
        StartDialog d;
        d.show();
        settle(300);
        const bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-new-project"));
        check(whole, QStringLiteral("the window for new projects: the same"), cut);
    }
    cut.clear();
    {
        CompileDialog d(p.get());
        d.show();
        settle(400);
        bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-compile-window"));
        // the drop-down list as well, for the project's paper (US Letter) and that of a paperback
        auto *box = part<QComboBox>(&d, "compilePaper");
        auto *formats = part<QListWidget>(&d, "compileFormats");
        QStyleOptionComboBox o;
        o.initFrom(box);
        const int room = box->style()->subControlRect(QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxEditField, box).width();
        for (int f = 0; f < formats->count(); ++f) {
            formats->setCurrentRow(f);
            for (int i = 0; i < 2; ++i)
                if (box->fontMetrics().horizontalAdvance(box->itemText(i)) > room) {
                    whole = false;
                    cut += box->itemText(i) + QLatin1String("; ");
                }
        }
        check(whole && box->itemText(0).contains(QLatin1String("Projekt")), QStringLiteral("the compile window: the same"), cut);
    }
    {
        FormatEditorDialog d(compile::formatByName(QStringLiteral("Manuscript (Times)")), p.get());
        d.show();
        auto *hint = part<QLabel>(&d, "fmt_paperHint");
        for (QListWidget *l : d.findChildren<QListWidget *>())
            for (int i = 0; i < l->count(); ++i)
                if (l->item(i)->text() == QLatin1String("Seite"))
                    l->setCurrentRow(i);
        settle(300);
        shot(&d, QStringLiteral("de-format-editor"));
        check(hint && hint->isVisible() && hint->height() >= hint->heightForWidth(hint->width()) && hint->text().contains(QLatin1String("Projekt")),
              QStringLiteral("the format editor says beside its paper that a project can use its own"), hint ? hint->text() : QString());
    }
}

// (Android) the system's locale as an English one in Germany: the program takes units and paper from the system at every load and save of
// the settings (language::applyNumbers), and the emulated tablet's is en_US (US Letter, inches). As in m6.
class MetricSystemLocale : public QSystemLocale
{
public:
    QVariant query(QueryType, QVariant &&) const override { return QVariant(); }
    QLocale fallbackLocale() const override { return QLocale(QLocale::English, QLocale::Germany); }
};

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderPaperTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderPaperTest"));
    QLocale::setDefault(QLocale(QLocale::English, QLocale::Germany)); // A4 and centimeters
    QApplication app(argc, argv);
    static MetricSystemLocale metric;
    QLocale::setDefault(QLocale(QLocale::English, QLocale::Germany)); // (Android: Qt sets the system's when the application starts)
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("DejaVu Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.forename = QStringLiteral("Ada");
    as.surname = QStringLiteral("Keeper");
    as.save();
    theme::apply();
    compile::PluginManager::instance().load();

    QTemporaryDir tmp;
    core(tmp.path());
    {
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        settle(400);
        newProjects(w, tmp.path());
        paperWindow(w, tmp.path());
        printWindow(w, tmp.path());
        compileWindow(w, tmp.path());
        w.closeProject();
    }
    german(tmp.path());
    std::printf("%d failure(s)\n", failures);
    return failures;
}
