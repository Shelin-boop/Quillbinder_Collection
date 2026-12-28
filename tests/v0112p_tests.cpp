// The papers of a project, 0.112.0 (xvfb-run -a ./qb_v0112p_tests /tmp/shots; exit code = number of failed checks). The writer's
// report of 2026-12-28: three places for a paper, and nothing says why. The three stay apart (Page View, compiled files, the
// printer), each can be set in its own place, and File > Paper Size and Margins shows them together.
//   - core (core/ProjectPapers.h): none follows another one; the project file, settings files; projects of 0.111 and of the test
//     versions of 0.112, which knew one paper with ticks
//   - the window for new projects sets all three (a Word file and a PDF are measured)
//   - File > Paper Size and Margins: three rows, "Same paper for all three", Cancel, the papers of new projects
//   - the three places of their own: File > Options > Appearance > Main Editor, the compile window, File > Print Settings
//   - the windows in German: nothing is cut off
#include "compile/CompileFormat.h"
#include "compile/Compiler.h"
#include "compile/PluginManager.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/PageSetup.h"
#include "core/PrintSettings.h"
#include "core/Project.h"
#include "core/ProjectPapers.h"
#include "core/ProjectTemplates.h"
#include "core/SettingsFile.h"
#include "core/Zip.h"
#include "ui/AppSettings.h"
#include "ui/CompileDialog.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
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
// a paper chosen by hand in one of the lists of papers ("A5"; "format" = the compile format's)
static bool choosePaperIn(QWidget *in, const char *list, const char *paper)
{
    auto *box = in->findChild<QComboBox *>(QLatin1String(list));
    const int i = !box ? -1 : box->findData(qstrcmp(paper, "format") == 0 ? QStringLiteral("format") : QStringLiteral("preset:") + QLatin1String(paper));
    if (i < 0)
        return false;
    choose(box, i);
    settle(50);
    return true;
}
static QString shown(QWidget *in, const char *list)
{
    auto *box = in->findChild<QComboBox *>(QLatin1String(list));
    return box ? box->currentText() : QStringLiteral("(no list)");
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

// the sizes of the three: "A5 | A4 | A4" = Page View, compiled files, printer
static QString three(Project *p)
{
    const ProjectPapers a = ProjectPapers::ofProject(p);
    return a.pages.paper + QLatin1String(" | ") + a.compiled.paper + (a.formatSize ? QLatin1String(" (format)") : QLatin1String("")) + QLatin1String(" | ")
           + a.printed.paper;
}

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
    std::printf("== three papers, none follows another one\n");
    QString err;
    auto p = project(tmp, QStringLiteral("Core"));
    if (!p)
        return;
    const QString file = Project::resolveProjectFile(p->folderPath());
    auto fileText = [&file] {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
    };

    // a project as 0.111 made them
    p->docs()->setPageSetup(named("A5"));
    check(three(p.get()) == QLatin1String("A5 | A4 (format) | A5") && is(compiled(p.get()), 210, 297),
          QStringLiteral("a project of 0.111: compiled files have the size of the format (A4), a printer's paper nobody set is that of Page View"), three(p.get()));
    p->save(&err);
    check(!fileText().contains(QLatin1String(" paper=\"")), QStringLiteral("... and nothing new is written into its Compile settings"));

    // Page View changed: the printer keeps what it printed on
    ProjectPapers now = ProjectPapers::ofProject(p.get());
    now.pages = named("A6");
    now.store(p.get());
    const QVariantMap stored = p->uiState.value(QStringLiteral("printSettings")).toMap();
    check(three(p.get()) == QLatin1String("A6 | A4 (format) | A5") && stored.size() == 1 && stored.contains(QStringLiteral("page")),
          QStringLiteral("the paper of Page View changed: printing and compiled files stay as they were, and the other print settings are not touched"), three(p.get()));

    // the writer's example: the book in A5, a printer that can only do A4
    now.pages = named("A5", 15);
    now.compiled = named("A5");
    now.formatSize = false;
    now.printed = named("A4", 20);
    now.store(p.get());
    const compile::PageSettings a5 = compiled(p.get());
    const PrintSettings printed = PrintSettings::ofProject(p.get());
    check(three(p.get()) == QLatin1String("A5 | A5 | A4") && size(p->docs()->pageSetup()) == size(named("A5")) && size(printed.page) == size(named("A4")) && is(a5, 148, 210),
          QStringLiteral("a book in A5 and a printer with A4: the pages on the screen and the compiled file are A5, printing is A4"), three(p.get()));
    check(qAbs(p->docs()->pageSetup().left - 15) < 0.01 && qAbs(printed.page.left - 20) < 0.01 && qAbs(a5.marginLeftMm - 25.4) < 0.01,
          QStringLiteral("... each with margins of its own: 15 mm, 20 mm, and the 25.4 mm of the compile format"),
          QStringLiteral("%1 %2 %3").arg(p->docs()->pageSetup().left).arg(printed.page.left).arg(a5.marginLeftMm));
    auto change = [&](const std::function<void(ProjectPapers &)> &fn) {
        ProjectPapers q = ProjectPapers::ofProject(p.get());
        fn(q);
        q.store(p.get());
        return three(p.get());
    };
    const QString one = change([](ProjectPapers &q) { q.pages = named("US Letter"); }), two = change([](ProjectPapers &q) { q.compiled = named("A6"); }),
                  last = change([](ProjectPapers &q) { q.printed = named("US Legal"); });
    check(one == QLatin1String("US Letter | A5 | A4") && two == QLatin1String("US Letter | A6 | A4") && last == QLatin1String("US Letter | A6 | US Legal"),
          QStringLiteral("each one changed alone changes nothing else"), one + QLatin1String("; ") + two + QLatin1String("; ") + last);
    const QString all = change([](ProjectPapers &q) { q.setAll(named("A5", 3)); });
    check(all == QLatin1String("A5 | A5 | A5") && ProjectPapers::ofProject(p.get()).same() && qAbs(PrintSettings::ofProject(p.get()).page.left - 25) < 0.01,
          QStringLiteral("the same paper for all three sets their size and leaves their margins"), all);
    change([](ProjectPapers &q) { q.printed = named("A4", 20); });

    // the project file and a settings file
    p->save(&err);
    const QString folder = p->folderPath();
    const QJsonObject captured = settingsfile::capture(p.get());
    p.reset();
    p = Project::open(folder, &err);
    check(p && three(p.get()) == QLatin1String("A5 | A5 | A4") && is(compiled(p.get()), 148, 210), QStringLiteral("saved and opened again: the same"),
          p ? three(p.get()) : err);
    if (!p)
        return;
    {
        PageSetup odd = named("A5");
        odd.paper = QStringLiteral("Custom");
        odd.width = 123.4;
        odd.height = 198.7;
        odd.landscape = true;
        change([&](ProjectPapers &q) { q.compiled = odd; });
        p->save(&err);
        p.reset();
        p = Project::open(folder, &err);
        check(p && is(compiled(p.get()), 198.7, 123.4), QStringLiteral("... a size of the writer's own in landscape as well"), p ? size(compiled(p.get())) : err);
        if (!p)
            return;
        change([&](ProjectPapers &q) { q.compiled = named("A5"); });
    }
    auto other = project(tmp, QStringLiteral("Other"));
    if (other) {
        PrintSettings s = PrintSettings::ofProject(other.get());
        s.comments = true;
        PrintSettings::storeInProject(other.get(), s);
        settingsfile::applyData(other.get(), settingsfile::PageSetup, captured.value(settingsfile::key(settingsfile::PageSetup)), nullptr);
        check(three(other.get()) == QLatin1String("A5 | A4 (format) | A4") && PrintSettings::ofProject(other.get()).comments,
              QStringLiteral("the page view from a settings file changes the paper of Page View alone"), three(other.get()));
        QStringList notes;
        settingsfile::applyData(other.get(), settingsfile::Compile, captured.value(settingsfile::key(settingsfile::Compile)), &notes);
        check(three(other.get()) == QLatin1String("A5 | A5 | A4") && is(compiled(other.get()), 148, 210), QStringLiteral("... and the compile settings from it bring their size"),
              three(other.get()));
    }

    std::printf("== projects of the test versions of 0.112 (one paper, with ticks)\n");
    {
        auto old = project(tmp, QStringLiteral("Tested"));
        if (old) {
            const QString where = old->folderPath(), oldFile = Project::resolveProjectFile(where);
            old->docs()->setPageSetup(named("A5"));
            old->compile.paper = CompilePaper::Own;
            old->compile.sheet = named("US Letter");
            QVariantMap m = PrintSettings().toVariant();
            m[QStringLiteral("ownPaper")] = false; // "the paper of the project"; the page beside it is an older one
            m[QStringLiteral("page")] = named("A4").toVariant();
            m[QStringLiteral("comments")] = true;
            old->uiState[QStringLiteral("printSettings")] = m;
            old->markIndexDirty();
            old->save(&err);
            old.reset();
            QFile f(oldFile);
            QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
            f.close();
            const bool was = text.contains(QLatin1String("paper=\"own\"")) && text.contains(QLatin1String("sheetWidth"));
            text.replace(QLatin1String("paper=\"own\""), QLatin1String("paper=\"project\""));
            text.remove(QRegularExpression(QStringLiteral(" sheet(Width|Height)?=\"[^\"]*\"")));
            if (f.open(QIODevice::WriteOnly))
                f.write(text.toUtf8());
            f.close();
            old = Project::open(where, &err);
            check(was && !text.contains(QLatin1String("sheet")) && old && three(old.get()) == QLatin1String("A5 | A5 | A5") && is(compiled(old.get()), 148, 210)
                      && PrintSettings::ofProject(old.get()).comments,
                  QStringLiteral("all ticks on: the one paper (A5) is the paper of all three"), old ? three(old.get()) : err);
            if (old) {
                ProjectPapers q = ProjectPapers::ofProject(old.get());
                q.pages = named("A6");
                q.store(old.get());
                old->save(&err);
                old.reset();
                old = Project::open(where, &err);
                check(old && three(old.get()) == QLatin1String("A6 | A5 | A5") && !old->uiState.value(QStringLiteral("printSettings")).toMap().contains(QStringLiteral("ownPaper"))
                          && PrintSettings::ofProject(old.get()).comments,
                      QStringLiteral("... and from now on each one is changed alone, also after saving and opening"), old ? three(old.get()) : err);
            }
            if (old) {
                m[QStringLiteral("ownPaper")] = true;
                old->uiState[QStringLiteral("printSettings")] = m;
                check(three(old.get()) == QLatin1String("A6 | A5 | A4"), QStringLiteral("the tick for printing off: printing keeps the paper it had of its own"), three(old.get()));
            }
        }
    }

    std::printf("== the size of the compile format or another one\n");
    const compile::Format times = compile::formatByName(QStringLiteral("Manuscript (Times)")), book = compile::formatByName(QStringLiteral("Paperback (6 x 9 in)"));
    using compile::pageFor;
    using compile::choosePaper;
    check(!compile::hasSizeOfItsOwn(times) && compile::hasSizeOfItsOwn(book) && is(pageFor(times, CompilePaper::Own, named("A5")), 148, 210)
              && is(pageFor(book, CompilePaper::Own, named("A5")), 152.4, 228.6) && is(pageFor(book, CompilePaper::OwnAlways, named("A5")), 148, 210)
              && is(pageFor(times, CompilePaper::Format, named("A5")), 210, 297),
          QStringLiteral("a manuscript format takes the chosen size; a paperback keeps its own unless the writer says otherwise"));
    check(choosePaper(times, CompilePaper::Format, true) == CompilePaper::Own && choosePaper(book, CompilePaper::Own, true) == CompilePaper::OwnAlways
              && choosePaper(book, CompilePaper::OwnAlways, false) == CompilePaper::Own && choosePaper(times, CompilePaper::Own, false) == CompilePaper::Format
              && choosePaper(book, CompilePaper::Own, false) == CompilePaper::Own && choosePaper(times, CompilePaper::OwnAlways, true) == CompilePaper::OwnAlways,
          QStringLiteral("choosing one or the other changes no more than needed"));
    PageSetup tiny = named("A6");
    tiny.paper = QStringLiteral("Custom");
    tiny.width = 60;
    tiny.height = 90;
    const compile::PageSettings t = pageFor(times, CompilePaper::Own, tiny);
    check(is(t, 60, 90) && t.widthMm - t.marginLeftMm - t.marginRightMm > 29.9 && t.heightMm - t.marginTopMm - t.marginBottomMm > 29.9,
          QStringLiteral("a very small sheet leaves room for text: its margins shrink"), QStringLiteral("%1 %2").arg(t.marginLeftMm).arg(t.marginTopMm));
    PageSetup wide = named("A5");
    wide.landscape = true;
    check(is(pageFor(times, CompilePaper::Own, wide), 210, 148), QStringLiteral("landscape is taken over"));
}

// ------------------------------------------------------------------ the window for new projects
static void newProjects(MainWindow &w, const QString &tmp)
{
    std::printf("== a new project asks for the paper\n");
    bool opened = false;
    auto make = [&](const QString &name, const char *paper, bool scriv, const QString &templateName, QString *suggested) {
        withModal<StartDialog>(&opened, [&, name, paper, scriv, templateName, suggested](StartDialog *d) {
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
            if (suggested)
                *suggested = box->currentText();
            if (paper)
                choose(box, box->findData(QLatin1String(paper)));
            shot(d, QStringLiteral("new-project-") + QString(name).toLower());
            part<QPushButton>(d, "startCreate")->click();
        });
        w.showStartDialog(false);
        settle(600);
        return opened ? w.project() : nullptr;
    };
    QString suggested;
    Project *p = make(QStringLiteral("Harbour"), "A5", false, QString(), &suggested);
    check(p && suggested.startsWith(QLatin1String("A4, 21")) && suggested.contains(QLatin1String("29")), QStringLiteral("the window suggests A4 where that is the usual paper"), suggested);
    auto allA5 = [](Project *q) { return q && three(q) == QLatin1String("A5 | A5 | A5") && is(compiled(q), 148, 210); };
    check(allA5(p), QStringLiteral("A5 chosen: the pages on the screen, compiled files and the printer have A5"), p ? three(p) : QString());
    p = make(QStringLiteral("Lantern"), "A5", true, QString(), nullptr);
    check(allA5(p) && !p->scrivenerPath.isEmpty(), QStringLiteral("... also in a new project in Scrivener format"), p ? three(p) : QString());
    p = make(QStringLiteral("Beacon"), nullptr, false, QString(), nullptr);
    check(p && three(p) == QLatin1String("A4 | A4 | A4") && p->uiState.contains(QStringLiteral("pageSetup")) && p->compile.paper == CompilePaper::Own,
          QStringLiteral("nothing chosen: A4 for all three, written down in the project"), p ? three(p) : QString());

    // a template of the writer's own brings its papers
    if (p) {
        ProjectPapers mine = ProjectPapers::ofProject(p);
        mine.pages = named("US Letter", 20);
        mine.formatSize = true;
        mine.store(p);
        QString err;
        check(templates::saveAsTemplate(p, QStringLiteral("My Letter"), QStringLiteral("My Templates"), QString(), &err), QStringLiteral("(a template is made)"), err);
    }
    p = make(QStringLiteral("Tern"), nullptr, false, QStringLiteral("My Letter"), &suggested);
    check(p && suggested == QLatin1String("As in the template") && three(p).startsWith(QLatin1String("US Letter | A4 (format)")) && qAbs(p->docs()->pageSetup().left - 20) < 0.01,
          QStringLiteral("a template of the writer's own: its papers stay as they are"), suggested + QLatin1Char(' ') + (p ? three(p) : QString()));
    p = make(QStringLiteral("Gull"), "A5", false, QStringLiteral("My Letter"), nullptr);
    check(allA5(p), QStringLiteral("... unless another paper is chosen"), p ? three(p) : QString());

    // three different papers suggested (File > Paper Size and Margins: "Suggest these papers for new projects")
    const ProjectPapers before = ProjectPapers::standard();
    ProjectPapers example;
    example.pages = example.compiled = named("A5", 15);
    example.printed = named("A4", 20);
    storePapersForNewProjects(example);
    p = make(QStringLiteral("Skua"), nullptr, false, QString(), &suggested);
    check(p && suggested == QLatin1String("Page View A5, Compile A5, Printer A4") && three(p) == QLatin1String("A5 | A5 | A4")
              && qAbs(PrintSettings::ofProject(p).page.left - 20) < 0.01 && qAbs(p->docs()->pageSetup().left - 15) < 0.01,
          QStringLiteral("different papers suggested for new projects: the window names them, and the project gets them"), suggested + QLatin1Char(' ') + (p ? three(p) : QString()));
    p = make(QStringLiteral("Petrel"), "US Letter", false, QString(), nullptr);
    check(p && three(p) == QLatin1String("US Letter | US Letter | US Letter"), QStringLiteral("... one paper chosen instead is the paper of all three"), p ? three(p) : QString());
    {
        // a project of 0.111 without print settings of its own does not take over the printer's paper of new projects
        auto old = project(tmp, QStringLiteral("Dunlin"));
        if (old)
            old->docs()->setPageSetup(named("US Letter"));
        check(old && three(old.get()).endsWith(QLatin1String("| US Letter")), QStringLiteral("... and older projects go on printing on their paper"), old ? three(old.get()) : QString());
    }
    storePapersForNewProjects(before);
}

// ------------------------------------------------------------------ File > Paper Size and Margins
static void papersWindow(MainWindow &w, const QString &tmp)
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

    auto window = [&](const std::function<void(PapersDialog *)> &fn) {
        bool opened = false;
        withModal<PapersDialog>(&opened, fn);
        act->trigger();
        settle(400);
        return opened;
    };
    QString rows, texts;
    bool ok = window([&](PapersDialog *d) {
        rows = shown(d, "paperAll") + QLatin1String(" | ") + shown(d, "paperPages") + QLatin1String(" | ") + shown(d, "paperCompiled") + QLatin1String(" | ") + shown(d, "paperPrinted");
        for (QLabel *l : d->findChildren<QLabel *>())
            texts += l->text() + QLatin1Char('\n');
        shot(d, QStringLiteral("papers-older-project"));
        choosePaperIn(d, "paperAll", "A5");
        part<QCheckBox>(d, "paperPageView")->setChecked(true);
        press(d, QDialogButtonBox::Cancel);
    });
    const QString a4 = paperText(named("A4"));
    check(ok && rows == a4 + QLatin1String(" | ") + a4 + QLatin1String(" | The compile format's: ") + a4 + QLatin1String(" | ") + a4,
          QStringLiteral("a project of 0.111: three rows with A4; the compiled file has the size of its format"), rows);
    check(texts.contains(QLatin1String("Manuscript (Times)")) && texts.contains(QLatin1String("while you write")) && texts.contains(QLatin1String("in your printer"))
              && texts.contains(QLatin1String("Options > Appearance > Main Editor")) && texts.contains(QLatin1String("File > Compile")) && texts.contains(QLatin1String("File > Print Settings")),
          QStringLiteral("... each row says what its paper is for and where else it can be set"), texts);
    check(three(p) == QLatin1String("A4 | A4 (format) | A4") && !p->docs()->pageView() && p->compile.paper == CompilePaper::Format, QStringLiteral("Cancel changes nothing"), three(p));

    // the same paper for all three
    ok = window([&](PapersDialog *d) {
        choosePaperIn(d, "paperAll", "A5");
        rows = shown(d, "paperPages") + shown(d, "paperCompiled") + shown(d, "paperPrinted");
        part<QCheckBox>(d, "paperPageView")->setChecked(true);
        shot(d, QStringLiteral("papers-same-for-all"));
        press(d, QDialogButtonBox::Ok);
    });
    const QString five = paperText(named("A5"));
    check(ok && rows == five + five + five && three(p) == QLatin1String("A5 | A5 | A5") && is(compiled(p), 148, 210),
          QStringLiteral("\"Same paper for all three\": one step, and all rows have A5"), rows + QLatin1Char(' ') + three(p));
    check(p->docs()->pageView() && byKey(&w, QStringLiteral("pageView"))->isChecked(), QStringLiteral("... the text is shown on pages, and View > Text Editing > Page View has its tick"));
    shot(&w, QStringLiteral("window-on-pages"));

    // the printer can only do A4
    ok = window([&](PapersDialog *d) {
        rows = shown(d, "paperAll");
        choosePaperIn(d, "paperPrinted", "A4");
        rows += QLatin1String(" | ") + shown(d, "paperAll") + QLatin1String(" | ") + shown(d, "paperPages") + QLatin1String(" | ") + shown(d, "paperCompiled");
        shot(d, QStringLiteral("papers-printer-a4"));
        press(d, QDialogButtonBox::Ok);
    });
    check(ok && rows == five + QLatin1String(" | Different papers | ") + five + QLatin1String(" | ") + five && three(p) == QLatin1String("A5 | A5 | A4"),
          QStringLiteral("the printer's row set to A4: the other two stay A5, the line above says that the papers differ"), rows + QLatin1Char(' ') + three(p));

    // the other rows, margins, a size of the writer's own
    bool margins = false, other = false;
    ok = window([&](PapersDialog *d) {
        bool details = false;
        withModal<PageSetupDialog>(&details, [&](PageSetupDialog *pd) {
            margins = pd->windowTitle().startsWith(QLatin1String("Page View")) && part<QDoubleSpinBox>(pd, "pageLeft")->isVisible();
            part<QDoubleSpinBox>(pd, "pageLeft")->setValue(units::metric() ? 1.8 : 0.71);
            shot(pd, QStringLiteral("papers-margins"));
            press(pd, QDialogButtonBox::Ok);
        });
        part<QPushButton>(d, "paperPagesMargins")->click();
        margins = margins && details;
        withModal<PageSetupDialog>(&details, [&](PageSetupDialog *pd) {
            other = !part<QDoubleSpinBox>(pd, "pageLeft")->isVisible();
            part<QDoubleSpinBox>(pd, "pageWidth")->setValue(units::metric() ? 12 : 4.72);
            part<QDoubleSpinBox>(pd, "pageHeight")->setValue(units::metric() ? 19 : 7.48);
            shot(pd, QStringLiteral("papers-other-size"));
            press(pd, QDialogButtonBox::Ok);
        });
        auto *box = part<QComboBox>(d, "paperCompiled");
        choose(box, box->findData(QStringLiteral("other")));
        other = other && details;
        rows = shown(d, "paperCompiled");
        press(d, QDialogButtonBox::Ok);
    });
    check(ok && margins && qAbs(p->docs()->pageSetup().left - 18) < 0.1 && qAbs(PrintSettings::ofProject(p).page.left - 25) < 0.01,
          QStringLiteral("Margins... in the row of Page View: its margins alone change"), QString::number(p->docs()->pageSetup().left));
    check(other && rows == QStringLiteral("12 × 19 cm") && is(compiled(p), 120, 190), QStringLiteral("Other Size... for compiled files: 12 × 19 cm, without margins, which are the format's"),
          rows + QLatin1Char(' ') + size(compiled(p)));
    ok = window([&](PapersDialog *d) {
        auto *box = part<QComboBox>(d, "paperCompiled");
        bool details = false;
        withModal<PageSetupDialog>(&details, [&](PageSetupDialog *pd) { press(pd, QDialogButtonBox::Cancel); });
        choose(box, box->findData(QStringLiteral("other")));
        rows = shown(d, "paperCompiled");
        choosePaperIn(d, "paperCompiled", "format");
        rows += QLatin1String(" | ") + shown(d, "paperCompiled");
        press(d, QDialogButtonBox::Ok);
    });
    check(ok && rows == QStringLiteral("12 × 19 cm | The compile format's: ") + a4 && three(p) == QLatin1String("A5 | A4 (format) | A4"),
          QStringLiteral("Other Size... canceled changes nothing; the compile format's size can be chosen again"), rows + QLatin1Char(' ') + three(p));

    // the papers of new projects
    const ProjectPapers before = ProjectPapers::standard();
    window([&](PapersDialog *d) {
        choosePaperIn(d, "paperCompiled", "A5");
        part<QCheckBox>(d, "paperNewProjects")->setChecked(true);
        press(d, QDialogButtonBox::Ok);
    });
    {
        AppSettings::instance().load(); // (as the program reads them at its next start)
        StartDialog sd(&w);
        const std::optional<ProjectPapers> papers = sd.papers();
        check(papers && papers->pages.paper == QLatin1String("A5") && papers->compiled.paper == QLatin1String("A5") && papers->printed.paper == QLatin1String("A4")
                  && qAbs(papers->pages.left - 18) < 0.1 && !AppSettings::instance().newPapers.isEmpty(),
              QStringLiteral("\"Suggest these papers for new projects\": the window for new projects has all three, with their margins"),
              papers ? papers->pages.paper + papers->compiled.paper + papers->printed.paper : QString());
    }
    storePapersForNewProjects(before);
}

// ------------------------------------------------------------------ File > Options > Appearance > Main Editor
static void editorOptions(MainWindow &w, const QString &tmp)
{
    std::printf("== the paper of Page View in the editor settings\n");
    w.adoptProject(project(tmp, QStringLiteral("Options")), true);
    settle(500);
    Project *p = w.project();
    if (!p)
        return;
    ProjectPapers q = ProjectPapers::ofProject(p);
    q.setAll(named("A5"));
    q.store(p);
    const PageSetup standard = PageSetup::standard();
    {
        OptionsDialog dlg(&w);
        dlg.show();
        dlg.showSection(OptionsDialog::SAppearance, QStringLiteral("Main Editor"));
        settle(300);
        auto *box = part<QComboBox>(&dlg, "optPagePaper");
        check(box && box->isVisible() && dlg.lookScope() == OptionsDialog::ScopeProject && box->currentText() == paperText(named("A5")),
              QStringLiteral("Options > Appearance > Main Editor shows the paper of Page View of this project"), shown(&dlg, "optPagePaper"));
        if (!box)
            return;
        choosePaperIn(&dlg, "optPagePaper", "US Letter");
        shot(&dlg, QStringLiteral("options-main-editor"));
        dlg.setLookScope(OptionsDialog::ScopeNew);
        settle(100);
        const QString fresh = box->currentText();
        dlg.setLookScope(OptionsDialog::ScopeProject);
        settle(100);
        check(fresh == paperText(standard) && box->currentText().startsWith(QLatin1String("US Letter")),
              QStringLiteral("... \"New projects\" at the top shows the paper suggested for new projects"), fresh + QLatin1String(" / ") + box->currentText());
        dlg.apply();
        settle(200);
        check(three(p) == QLatin1String("US Letter | A5 | A5") && PageSetup::standard() == standard, QStringLiteral("Apply: Page View has US Letter; compiled files and the printer stay A5"),
              three(p));
    }
    // the same setting in the common window, and back
    bool opened = false;
    QString row;
    withModal<PapersDialog>(&opened, [&](PapersDialog *d) {
        row = shown(d, "paperPages");
        choosePaperIn(d, "paperPages", "A6");
        press(d, QDialogButtonBox::Ok);
    });
    byKey(&w, QStringLiteral("pageSetup"))->trigger();
    settle(300);
    {
        OptionsDialog dlg(&w);
        check(opened && row.startsWith(QLatin1String("US Letter")) && shown(&dlg, "optPagePaper").startsWith(QLatin1String("A6")),
              QStringLiteral("a change here shows in File > Paper Size and Margins, and a change there shows here"), row + QLatin1String(" / ") + shown(&dlg, "optPagePaper"));
        dlg.apply();
        check(three(p) == QLatin1String("A6 | A5 | A5"), QStringLiteral("the options stored without a change leave the papers alone"), three(p));
        // for new projects: only Page View's
        dlg.setLookScope(OptionsDialog::ScopeNew);
        choosePaperIn(&dlg, "optPagePaper", "A5");
        dlg.apply();
        const ProjectPapers now = ProjectPapers::standard();
        check(now.pages.paper == QLatin1String("A5") && now.compiled.paper == standard.paper && now.printed.paper == standard.paper && three(p) == QLatin1String("A6 | A5 | A5"),
              QStringLiteral("... for new projects it is suggested for Page View alone, and this project keeps its papers"), now.pages.paper + now.compiled.paper + now.printed.paper);
    }
    ProjectPapers back;
    back.setAll(standard);
    storePapersForNewProjects(back);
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
    bool opened = false, nested = false, first = false;
    QString inWindow, after;
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        d->showTab(PrintSettingsDialog::PageTab);
        settle(100);
        first = part<QComboBox>(d, "print_paper")->isEnabled() && part<QDoubleSpinBox>(d, "print_left")->isEnabled() && part<QPushButton>(d, "print_allPapers")->isEnabled();
        shot(d, QStringLiteral("print-settings"));
        choose(part<QComboBox>(d, "print_paper"), part<QComboBox>(d, "print_paper")->findData(QStringLiteral("US Letter")));
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(opened && first && three(p) == QLatin1String("A4 | A4 (format) | US Letter"), QStringLiteral("the printer's paper is set right here, and it changes nothing else"), three(p));
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        choose(part<QComboBox>(d, "print_paper"), part<QComboBox>(d, "print_paper")->findData(QStringLiteral("A6"))); // (not stored yet)
        withModal<PapersDialog>(&nested, [&](PapersDialog *pd) {
            inWindow = shown(pd, "paperPrinted");
            choosePaperIn(pd, "paperPages", "A5");
            choosePaperIn(pd, "paperPrinted", "US Legal");
            press(pd, QDialogButtonBox::Ok);
        });
        part<QPushButton>(d, "print_allPapers")->click();
        settle(200);
        after = part<QComboBox>(d, "print_paper")->currentText();
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    check(nested && inWindow.startsWith(QLatin1String("A6")) && after == QLatin1String("US Legal") && three(p) == QLatin1String("A5 | A4 (format) | US Legal"),
          QStringLiteral("All Papers... opens the window for all three with the paper as it stands here, and brings back what was chosen there"),
          inWindow + QLatin1String(" / ") + after + QLatin1String(" / ") + three(p));
    {
        PageSetup wide = named("A4");
        wide.landscape = true;
        wide.left = 120; // (more than the fields for printing took before)
        PrintSettings s;
        s.page = wide;
        PrintSettingsDialog d(s, &w);
        check(d.settings().page == wide, QStringLiteral("a margin of 12 cm is taken over whole"), QString::number(d.settings().page.left));
    }

    // new projects
    const QString before = AppSettings::instance().newPrintSettings, others = AppSettings::instance().newPapers;
    withModal<PrintSettingsDialog>(&opened, [&](PrintSettingsDialog *d) {
        part<QCheckBox>(d, "print_notes")->setChecked(true);
        part<QCheckBox>(d, "print_newProjects")->setChecked(true);
        press(d, QDialogButtonBox::Ok);
    });
    act->trigger();
    settle(300);
    const ProjectPapers now = ProjectPapers::standard();
    check(PrintSettings::fromVariant(PrintSettings::standardMap(), PrintSettings()).notes && now.printed.paper == QLatin1String("US Legal") && now.pages.paper == QLatin1String("A4"),
          QStringLiteral("\"Use these settings for new projects as well\" takes the printer's paper along, and only that one"), now.pages.paper + now.compiled.paper + now.printed.paper);
    AppSettings::instance().newPrintSettings = before;
    AppSettings::instance().newPapers = others;
    AppSettings::instance().save();
    AppSettings::instance().load();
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
    check(box && box->currentText() == QLatin1String("The format's: A4") && box->findText(QStringLiteral("A5")) > 0,
          QStringLiteral("the size of the format, as in 0.111, or any other paper, chosen right here"), shown(&dlg, "compilePaper"));
    if (!box)
        return;
    shot(&dlg, QStringLiteral("compile-window"));
    check(twips(sheet(QStringLiteral("format")), 210, 297), QStringLiteral("... the Word file is A4 as before"));
    choosePaperIn(&dlg, "compilePaper", "A5");
    const QString chosen = sheet(QStringLiteral("project"));
    check(twips(chosen, 148, 210) && box->currentText() == QLatin1String("A5") && three(p) == QLatin1String("A4 | A5 | A4"),
          QStringLiteral("A5 chosen: the Word file is A5; Page View and the printer stay A4"), chosen + QLatin1Char(' ') + three(p));
    shot(&dlg, QStringLiteral("compile-window-a5"));
    pick(QStringLiteral("Paperback (6 x 9 in)"));
    check(box->currentText() == QLatin1String("The format's: US Trade 6 x 9 in") && twips(sheet(QStringLiteral("paperback")), 152.4, 228.6),
          QStringLiteral("the paperback format keeps its size, and the window shows it"), box->currentText());
    pick(QStringLiteral("Modern"));
    check(box->currentText() == QLatin1String("A5"), QStringLiteral("... another format has A5 again"), box->currentText());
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
    // All Papers...: from here, with the format chosen here
    pick(QStringLiteral("Paperback (6 x 9 in)"));
    bool opened = false;
    QString row;
    withModal<PapersDialog>(&opened, [&](PapersDialog *d) {
        row = shown(d, "paperCompiled");
        choosePaperIn(d, "paperCompiled", "US Letter");
        press(d, QDialogButtonBox::Ok);
    });
    part<QPushButton>(&dlg, "compileAllPapers")->click();
    settle(200);
    const QString letter = sheet(QStringLiteral("letter"));
    check(opened && row.contains(QLatin1String("6 x 9")) && box->currentText() == QLatin1String("US Letter") && twips(letter, 215.9, 279.4),
          QStringLiteral("All Papers... opens the window for all three with the format chosen here; a paper chosen there goes even for the paperback"),
          row + QLatin1String(" / ") + box->currentText() + QLatin1String(" / ") + letter);
    part<QPushButton>(&dlg, "compileSave")->click();
    settle(100);
    check(p->compile.paper == CompilePaper::OwnAlways && p->compile.formatName == QLatin1String("Paperback (6 x 9 in)") && is(compiled(p), 215.9, 279.4),
          QStringLiteral("Save Settings keeps it with the project"));
}

// ------------------------------------------------------------------ the same windows in German (their texts are longer)
static void german(const QString &tmp)
{
    std::printf("== the windows in German\n");
    qputenv("QB_LANGUAGE", "de");
    language::install();
    auto p = project(tmp, QStringLiteral("German"));
    if (!p)
        return;
    // no text is cut off, and the window fits a small screen
    auto fits = [](QWidget *d, QString *what, int highest = 700) {
        if (d->width() > 1200 || d->height() > highest)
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
    // ... nor what a list of papers can show
    auto listFits = [](QComboBox *box, QString *what) {
        QStyleOptionComboBox o;
        o.initFrom(box);
        const int room = box->style()->subControlRect(QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxEditField, box).width();
        for (int i = 0; i < box->count(); ++i)
            if (box->fontMetrics().horizontalAdvance(box->itemText(i)) > room)
                *what += box->itemText(i) + QLatin1String("; ");
        return what->isEmpty();
    };
    QString cut;
    {
        CompileProjectSettings book = p->compile; // (the longest name of a size)
        book.formatName = QStringLiteral("Paperback (6 x 9 in)");
        UnsavedPapers unsaved;
        unsaved.compile = &book;
        unsaved.printed = named("US Letter");
        bool opened = false, translated = false;
        withModal<PapersDialog>(&opened, [&](PapersDialog *d) {
            translated = d->windowTitle() == QStringLiteral("Papierformat und Ränder") && shown(d, "paperAll") == QStringLiteral("Verschiedene Papierformate");
            fits(d, &cut);
            for (const char *name : {"paperAll", "paperPages", "paperCompiled", "paperPrinted"})
                listFits(part<QComboBox>(d, name), &cut);
            shot(d, QStringLiteral("de-papers"));
            press(d, QDialogButtonBox::Cancel);
        });
        PapersDialog::edit(p.get(), nullptr, unsaved);
        check(opened && translated && cut.isEmpty(), QStringLiteral("File > Paper Size and Margins: translated, nothing is cut off"), cut);
    }
    cut.clear();
    {
        PrintSettingsDialog d(PrintSettings::ofProject(p.get()));
        d.showTab(PrintSettingsDialog::PageTab);
        d.show();
        settle(300);
        const bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-print-settings"));
        check(whole && part<QPushButton>(&d, "print_allPapers")->text().contains(QLatin1String("Papierformate")), QStringLiteral("File > Print Settings: the same"), cut);
    }
    cut.clear();
    {
        ProjectPapers different;
        different.pages = named("A5");
        different.formatSize = true;
        different.printed = named("US Letter");
        const ProjectPapers before = ProjectPapers::standard();
        storePapersForNewProjects(different);
        StartDialog d;
        d.show();
        settle(300);
        const bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-new-project"));
        const QString suggested = shown(&d, "projectPaper");
        check(whole && suggested == QStringLiteral("Seitenansicht A5, Kompilieren wie im Format, Drucker US Letter"), QStringLiteral("the window for new projects: the same"), cut + suggested);
        storePapersForNewProjects(before);
    }
    cut.clear();
    {
        CompileDialog d(p.get());
        d.show();
        settle(400);
        bool whole = fits(&d, &cut);
        shot(&d, QStringLiteral("de-compile-window"));
        auto *box = part<QComboBox>(&d, "compilePaper");
        auto *formats = part<QListWidget>(&d, "compileFormats");
        for (int f = 0; f < formats->count(); ++f) {
            formats->setCurrentRow(f);
            whole = listFits(box, &cut) && whole;
        }
        check(whole && box->currentText().startsWith(QLatin1String("Format")), QStringLiteral("the compile window: the same"), cut + box->currentText());
    }
    cut.clear();
    {
        OptionsDialog d;
        d.show();
        d.showSection(OptionsDialog::SAppearance, d.pageNames(OptionsDialog::SAppearance).value(6)); // (its name: read once, before the language changed here)
        settle(300);
        auto *box = part<QComboBox>(&d, "optPagePaper");
        const bool there = box && box->isVisible();
        if (there)
            listFits(box, &cut);
        shot(&d, QStringLiteral("de-options"));
        check(there && cut.isEmpty(), QStringLiteral("File > Options > Appearance > Main Editor: the same"), cut + d.pageNames(OptionsDialog::SAppearance).join(QLatin1Char('|')));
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
              QStringLiteral("the format editor says beside its paper that a project can choose another size"), hint ? hint->text() : QString());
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
        papersWindow(w, tmp.path());
        editorOptions(w, tmp.path());
        printWindow(w, tmp.path());
        compileWindow(w, tmp.path());
        w.closeProject();
    }
    german(tmp.path());
    std::printf("%d failure(s)\n", failures);
    return failures;
}
