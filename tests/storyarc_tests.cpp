// 0.108.0 (items 360 and 361): the Story Arc Analyzer, a built-in part (xvfb-run -a ./qb_storyarc_tests /tmp/shots; exit code =
// number of failed checks). The core checks of its source preview and its GUI checklist, as checks:
//   - the analysis: a negation, a tense text against a calm one, an explaining text, method B with the writer's examples, the
//     reference curves (none named "Save the Cat!", a trademark)
//   - item 361: one word list per document, by its language ("war" in a German text is no conflict); the stems that matched
//     unrelated words (Raum, Gründe, lieber, hast, Friedrich, Wohnung, happened, over, painting, software) are out; the cache
//     of words; a correction keeps its twelve values (schema 2) and stays after an edit, one of the preview (schema 1) only
//     while the text is the same
//   - the window on a real project: the Draft only (a document not marked for compile included, the Research folder never),
//     the folders as bands, each document's language, a change in the editor measures only that document and only when its
//     text changed, a correction saved and kept after an edit, method B moves a similar document and A does not, the CSV export
//     writes a title that looks like a formula as text, the PNG export stays within its size
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "story-arc/Analysis.h"
#include "story-arc/ArcData.h"
#include "story-arc/ArcPlot.h"
#include <QSlider>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include "tools/ToolApi.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImageReader>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextDocument>

#include <cmath>
#include <cstdio>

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
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}

template <typename R, typename... A>
static R call(QObject *o, const char *method, A... args)
{
    R r{};
    QMetaObject::invokeMethod(o, method, Qt::DirectConnection, qReturnArg(r), args...);
    return r;
}

static std::vector<std::string> words(const char *s)
{
    std::vector<std::string> out;
    for (const QString &w : QString::fromUtf8(s).split(QLatin1Char(' '), Qt::SkipEmptyParts))
        out.push_back(w.toStdString());
    return out;
}

static void core()
{
    using namespace storyarc;
    std::printf("== the analysis\n");
    WordCache cache;
    Input negated;
    negated.tokens = words("nicht angst schreien");
    const Analysis neg = extract(negated, Language::German, cache);
    check(!neg.keywords.count("angst") && neg.keywords.count("schreien") && neg.keywords.at("schreien") == 1,
          QStringLiteral("a negation cancels the next word (\"nicht angst\"), not the one after it"));
    Input english;
    english.tokens = words("fear danger secret suddenly fight threat");
    check(extract(english, Language::English, cache).f[Suspense] > 0 && extract(english, Language::German, cache).f[Suspense] == 0,
          QStringLiteral("the English words count with the English list and not with the German one"));
    Input calm, tense, explaining;
    for (int i = 0; i < 25; i++) {
        for (const auto &w : words("licht warm ruhig der abend und das haus"))
            calm.tokens.push_back(w);
        for (const auto &w : words("angst gefahr kämpfen drohen schreien plötzlich wut rennen"))
            tense.tokens.push_back(w);
        for (const auto &w : words("deshalb nämlich ursprünglich weil somit bedeutet daher folglich"))
            explaining.tokens.push_back(w);
    }
    calm.sentences = 10;
    tense.sentences = 40;
    explaining.sentences = 10;
    const Analysis a = extract(calm, Language::German, cache), b = extract(tense, Language::German, cache),
                   c = extract(explaining, Language::German, cache);
    const Result ar = classify(a, .5, 20, 20), br = classify(b, .5, 20, 20), cr = classify(c, .5, 20, 20);
    check(br.strength > ar.strength + 30, QStringLiteral("a tense text is far above a calm one"),
          QStringLiteral("%1 / %2").arg(br.strength).arg(ar.strength));
    check(cr.role == Exposition, QStringLiteral("an explaining text is exposition"));
    check(!classify(extract(Input{}, Language::English, cache), .5, 0, 0).valid, QStringLiteral("an empty text has no value"));
    const std::vector<Sample> samples(15, Sample{b.f, .5, ReflectionScene, 12});
    const Result learned = classify(b, .5, 20, 20, samples, true);
    check(learned.strength < br.strength && learned.role == ReflectionScene, QStringLiteral("method B follows the writer's examples"));
    check(classify(b, .5, 20, 20, samples, false).strength == br.strength && classify(b, .5, 20, 20, {}, true).strength == br.strength,
          QStringLiteral("method A ignores them, and B without examples is A"));
    bool curves = true, trademark = false;
    for (const Reference &r : references()) {
        curves = curves && r.points.front().first == 0 && r.points.back().first == 1 && std::abs(interpolate(r, 0) - r.points.front().second) < 1e-8;
        for (size_t i = 1; i < r.points.size(); ++i)
            curves = curves && r.points[i].first > r.points[i - 1].first;
        trademark = trademark || QString::fromUtf8(r.name).contains(QLatin1String("Cat"));
    }
    check(curves && references().size() == 8, QStringLiteral("eight reference curves from 0 to 1, rising positions"));
    check(!trademark, QStringLiteral("no curve is named after a trademark (\"Save the Cat!\" is now \"Beat sheet\")"));

    std::printf("== item 361: languages, words that are no signal, the cache, corrections\n");
    const std::vector<std::string> deFriends = words("raum gründe lieber hast friedrich wohnung wein herzog heilig schreiben kriegen geborgen friedhof");
    QStringList found;
    for (const auto &w : deFriends)
        if (inAnyList(w, Language::German))
            found << QString::fromStdString(w);
    check(found.isEmpty(), QStringLiteral("German: Raum, Gründe, lieber, hast, Friedrich, Wohnung, Wein, Herzog, heilig, schreiben ... are in no list"),
          found.join(QLatin1Char(' ')));
    found.clear();
    for (const auto &w : words("happened happen perhaps over painting software"))
        if (inAnyList(w, Language::English))
            found << QString::fromStdString(w);
    check(found.isEmpty(), QStringLiteral("English: happened, over, painting, software are in no list"), found.join(QLatin1Char(' ')));
    check(inAnyList("lieben", Language::German) && inAnyList("raue", Language::German) && inAnyList("grünen", Language::German)
              && inAnyList("happy", Language::English) && inAnyList("painful", Language::English) && inAnyList("softly", Language::English),
          QStringLiteral("... while the words meant stay: lieben, raue, grünen, happy, painful, softly"));
    const Input deText = tokenize(QStringLiteral("Es war ein kalter Abend, und der Wind war stark. Sie war nicht zu Hause, er war allein."));
    const Input enText = tokenize(QStringLiteral("It was the war that changed him, and the war was long."));
    check(detectLanguage(deText.tokens) == Language::German && detectLanguage(enText.tokens) == Language::English,
          QStringLiteral("each text's language is found by its words"));
    WordCache c2;
    const Analysis de = extract(deText, Language::German, c2);
    check(de.f[Conflict] == 0 && !de.keywords.count("war"), QStringLiteral("\"war\" in a German text is no conflict"));
    check(extract(enText, Language::English, c2).keywords.count("war"), QStringLiteral("... and in an English one it is"));
    const size_t before = c2.size();
    extract(deText, Language::German, c2);
    check(before > 0 && c2.size() == before, QStringLiteral("a word is looked up once: the second text of the same words adds nothing to the cache"));
    const Input dialogue = tokenize(QStringLiteral("\u201eKommst du?\u201c, fragte sie. \u00bbNein\u00ab, sagte er."));
    check(dialogue.dialogueWords == 3 && dialogue.questions == 1, QStringLiteral("dialogue in German quotation marks and guillemets is counted"),
          QString::number(dialogue.dialogueWords));

    Features f{};
    f[Conflict] = 80;
    const Correction kept = parseCorrection(correctionJson(Climax, 90, true, f, 0.7, QStringLiteral("old")), QStringLiteral("new"));
    check(kept.exists && kept.measured && kept.role == Climax && kept.strength == 90 && kept.train && kept.f[Conflict] == 80
              && std::abs(kept.position - 0.7) < 1e-9,
          QStringLiteral("a correction keeps its twelve values and its place, and stays after the text changed"));
    const QByteArray old = QByteArrayLiteral("{\"schema\":1,\"digest\":\"abc\",\"role\":6,\"strength\":70,\"train\":false}");
    check(parseCorrection(old, QStringLiteral("abc")).exists && !parseCorrection(old, QStringLiteral("xyz")).exists,
          QStringLiteral("one of the preview counts only while the text is the same"));
    check(!parseCorrection(QByteArrayLiteral("{\"schema\":2,\"role\":99,\"strength\":5,\"features\":[]}"), QString()).exists,
          QStringLiteral("a damaged correction is not taken"));
    check(dataName(QStringLiteral("123")).size() == 40 && !dataName(QStringLiteral("123")).contains(QLatin1String("123")),
          QStringLiteral("the data file's name does not show the document's id"));
}

static QObject *arcTool()
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("story-arc"))
            return dynamic_cast<QObject *>(t);
    return nullptr;
}

static void window(const QString &tmp)
{
    std::printf("== the window\n");
#ifdef Q_OS_WIN
    const QString pkg = QDir(qEnvironmentVariable("QB_TEST_ADDONS_DIR")).filePath(QStringLiteral("tool-story-arc-windows.qbpkg"));
#else
    const QString pkg = QStringLiteral(QB_TEST_BUILD_DIR) + QStringLiteral("/addons-dist/tool-story-arc.qbpkg");
#endif
    QStringList log;
    QString err;
    bool restart = false;
    check(addons::install(pkg, &log, &err, &restart), QStringLiteral("the part's package installs"), err);
    compile::PluginManager::instance().load();
    QObject *tool = arcTool();
    check(tool != nullptr, QStringLiteral("the plugin manager loads the Story Arc Analyzer"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    if (!tool)
        return;

    auto p = Project::create(tmp + QStringLiteral("/arc"), QStringLiteral("Arc Suite"), &err);
    if (!p) {
        check(false, QStringLiteral("(the project is made)"), err);
        return;
    }
    BinderModel *m = p->model();
    BinderItem *part = m->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Part One"));
    BinderItem *calm = m->createItem(part, -1, ItemType::Text, QStringLiteral("Calm"));
    BinderItem *tense = m->createItem(part, -1, ItemType::Text, QStringLiteral("Tense"));
    BinderItem *tense2 = m->createItem(part, -1, ItemType::Text, QStringLiteral("=Tense Again"));
    BinderItem *english = m->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("English"));
    BinderItem *notCompiled = m->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Not Compiled"));
    notCompiled->includeInCompile = false;
    BinderItem *research = m->createItem(p->research(), -1, ItemType::Text, QStringLiteral("Notes"));
    auto repeat = [](const QString &s, int n) {
        QString out;
        for (int i = 0; i < n; ++i)
            out += s + QLatin1Char(' ');
        return out;
    };
    p->docs()->text(calm->id)->setPlainText(repeat(QStringLiteral("Das Licht war warm und der Abend still. Sie saß im Garten und las."), 12));
    const QString tenseText = repeat(QStringLiteral("Angst! Gefahr! Er rannte, sie schrie, der Feind drohte mit Kampf und Wut."), 12);
    p->docs()->text(tense->id)->setPlainText(tenseText);
    p->docs()->text(tense2->id)->setPlainText(tenseText + QStringLiteral(" Plötzlich war alles still."));
    p->docs()->text(english->id)->setPlainText(repeat(QStringLiteral("He ran through the dark, afraid of the danger and the enemy that followed him."), 10));
    p->docs()->text(notCompiled->id)->setPlainText(repeat(QStringLiteral("Der Wind war kalt, und sie dachte an den Winter."), 10));
    p->docs()->text(research->id)->setPlainText(repeat(QStringLiteral("Research text that never counts."), 10));
    p->save(&err);
    const QString path = p->displayFile();
    const QString calmId = calm->id;   // (the items belong to this project object, which goes now)
    p.reset();

    MainWindow w;
    w.resize(1280, 800);
    w.show();
    settle(400);
    if (!w.openProject(path)) {
        check(false, QStringLiteral("(the project opens)"));
        return;
    }
    settle(300);
    QAction *act = w.findChild<QAction *>(QStringLiteral("tool:story-arc.show"));
    check(act && act->isEnabled(), QStringLiteral("Project > Story Arc Analyzer... is there and enabled with a project"));
    if (!act)
        return;
    act->trigger();
    settle(200);
    QObject *win = call<QObject *>(tool, "window");
    check(win != nullptr, QStringLiteral("the command opens the window"));
    if (!win)
        return;
    check(call<bool>(win, "waitIdle", 20000), QStringLiteral("(the worker answers)"));
    const int n = call<int>(win, "documentCount");
    QStringList titles;
    for (int i = 0; i < n; ++i)
        titles << call<QString>(win, "documentTitle", i);
    check(n == 5 && titles.contains(QStringLiteral("Not Compiled")) && !titles.contains(QStringLiteral("Notes")),
          QStringLiteral("the Draft only: every text document in it, one not marked for compile included, the Research never"),
          titles.join(QLatin1String(", ")));
    check(call<int>(win, "bandCount") >= 1, QStringLiteral("the folder is a band above the graph"));
    const int iCalm = int(titles.indexOf(QStringLiteral("Calm"))), iTense = int(titles.indexOf(QStringLiteral("Tense"))),
              iTense2 = int(titles.indexOf(QStringLiteral("=Tense Again"))), iEnglish = int(titles.indexOf(QStringLiteral("English")));
    check(call<QString>(win, "languageOf", iCalm) == QLatin1String("de") && call<QString>(win, "languageOf", iEnglish) == QLatin1String("en"),
          QStringLiteral("each document is read with the word list of its own language"));
    check(call<int>(win, "tensionAt", iTense) > call<int>(win, "tensionAt", iCalm) + 20, QStringLiteral("the tense scene is higher than the calm one"),
          QStringLiteral("%1 / %2").arg(call<int>(win, "tensionAt", iTense)).arg(call<int>(win, "tensionAt", iCalm)));
    QWidget *ww = qobject_cast<QWidget *>(win);
    if (ww)
        ww->grab().save(outDir + QStringLiteral("/storyarc-window.png"));

    {
        QList<double> edges;
        for (int i = 0; i <= 2000; ++i)
            edges << double(i) * i / 4000000.0;
        const auto labels = storyarc::numberLabels(edges, QRectF(46, 0, 710, 240), QFontMetricsF(w.font()));
        bool readable = labels.size() > 2 && labels.size() < 2000 && labels.last().first == 2000;
        for (int i = 1; i < labels.size(); ++i)
            readable = readable && labels[i].second.left() >= labels[i - 1].second.right() + 8;
        check(readable, QStringLiteral("2,000 uneven document widths leave space between numbers and keep the last"));
        auto *graph = win->findChild<QWidget *>(QStringLiteral("storyArcPlot"));
        auto *zoom = win->findChild<QSlider *>(QStringLiteral("storyArcZoom"));
        auto *scroll = win->findChild<QScrollArea *>();
        check(graph && zoom && scroll, QStringLiteral("the graph, its zoom and viewport"));
        if (graph && zoom && scroll) {
            auto *bar = scroll->horizontalScrollBar();
            check(zoom->value() == zoom->minimum() && bar->maximum() == 0 && graph->width() == scroll->viewport()->width(),
                  QStringLiteral("the Draft opens at fit width"));
            auto wheel = [&](int delta) {
                const QPoint at = graph->visibleRegion().boundingRect().center();
                QWheelEvent ev(at, graph->mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton,
                               Qt::NoModifier, Qt::NoScrollPhase, false);
                QApplication::sendEvent(graph, &ev);
                settle();
            };
            wheel(120);
            check(zoom->value() > zoom->minimum() && bar->maximum() > 0, QStringLiteral("wheel zooms in and moves slider"));
            wheel(-120);
            check(zoom->value() == zoom->minimum() && bar->maximum() == 0, QStringLiteral("wheel zooms out to the whole Draft"));
            zoom->setValue(zoom->maximum() / 2);
            settle();
            bar->setValue(bar->maximum() / 2);
            const int before = bar->value();
            const QPoint at = graph->visibleRegion().boundingRect().center();
            QTest::mousePress(graph, Qt::LeftButton, Qt::NoModifier, at);
            QMouseEvent move(QEvent::MouseMove, at - QPoint(70, 0), graph->mapToGlobal(at) - QPoint(70, 0),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(graph, &move);
            QTest::mouseRelease(graph, Qt::LeftButton, Qt::NoModifier, at);
            check(before > 0 && bar->value() == before + 70, QStringLiteral("dragging left pans right"));
            zoom->setValue(zoom->minimum());
            settle();
            check(bar->maximum() == 0 && bar->value() == 0, QStringLiteral("slider restores the entire Draft after panning"));
        }
    }

    // an editor change: only the document shown, and only when its text changed
    QMetaObject::invokeMethod(win, "setAutomatic", Q_ARG(bool, true));
    toolhost::host().showDocument(calmId);
    settle(300);
    const int measured = call<int>(win, "measuredTexts");
    QMetaObject::invokeMethod(win, "editorChanged");
    call<bool>(win, "waitIdle", 20000);
    check(call<int>(win, "measuredTexts") == measured, QStringLiteral("a scroll or a click (the text the same) measures nothing"),
          QStringLiteral("%1 -> %2").arg(measured).arg(call<int>(win, "measuredTexts")));
    // a correction, then an edit of that text
    check(call<bool>(win, "saveCorrection", iCalm, int(storyarc::Climax), 90, false), QStringLiteral("a correction is saved in the project"));
    w.project()->docs()->text(calmId)->setPlainText(repeat(QStringLiteral("Das Licht war warm und der Abend still. Sie las lange."), 12));
    settle(200);
    QMetaObject::invokeMethod(win, "editorChanged");
    call<bool>(win, "waitIdle", 20000);
    check(call<int>(win, "measuredTexts") == measured + 1, QStringLiteral("an edit measures that document again, and only that one"),
          QStringLiteral("%1 -> %2").arg(measured).arg(call<int>(win, "measuredTexts")));
    check(call<QString>(win, "roleText", iCalm) == QLatin1String("Climax") && call<int>(win, "tensionAt", iCalm) == 90,
          QStringLiteral("the correction stays after the edit"), call<QString>(win, "roleText", iCalm));
    check(call<bool>(win, "resetCorrection", iCalm) && call<int>(win, "tensionAt", iCalm) != 90, QStringLiteral("Reset takes it away"));

    // method B: an example on one tense scene moves the other one; A does not
    QMetaObject::invokeMethod(win, "setMethod", Q_ARG(int, 0));
    const int aValue = call<int>(win, "tensionAt", iTense2);
    call<bool>(win, "saveCorrection", iTense, int(storyarc::ReflectionScene), 10, true);
    const int aAfter = call<int>(win, "tensionAt", iTense2);
    QMetaObject::invokeMethod(win, "setMethod", Q_ARG(int, 1));
    const int bValue = call<int>(win, "tensionAt", iTense2);
    check(aAfter == aValue && bValue < aValue, QStringLiteral("method B learns from the example, method A stays as it was"),
          QStringLiteral("A %1 -> %2, B %3").arg(aValue).arg(aAfter).arg(bValue));
    check(call<QString>(win, "statusText").contains(QLatin1String("1 example")), QStringLiteral("the status line counts the examples"),
          call<QString>(win, "statusText"));
    call<bool>(win, "resetCorrection", iTense);
    QMetaObject::invokeMethod(win, "setMethod", Q_ARG(int, 0));

    // the exports
    const QString csv = tmp + QStringLiteral("/arc.csv");
    check(call<bool>(win, "exportCsv", csv), QStringLiteral("CSV export"));
    QFile f(csv);
    f.open(QIODevice::ReadOnly);
    const QString text = QString::fromUtf8(f.readAll());
    check(text.contains(QLatin1String("\"'=Tense Again\"")) && !text.contains(QLatin1String("Research text")),
          QStringLiteral("a title that looks like a formula is written as text; nothing of the Research"), text.left(300));
    QWidget *plot = ww ? ww->findChild<QWidget *>(QStringLiteral("storyArcPlot")) : nullptr;
    if (plot)
        plot->setMinimumWidth(30000);   // a long Draft at the highest zoom
    const QString png = tmp + QStringLiteral("/arc.png");
    const bool saved = call<bool>(win, "exportPng", png);
    const QSize size = QImageReader(png).size();
    check(saved && size.width() > 0 && size.width() <= 6000 && size.height() <= 2400, QStringLiteral("the PNG export stays within 6000 x 2400 pixels"),
          QStringLiteral("%1 x %2").arg(size.width()).arg(size.height()));
    const QStringList refs = call<QStringList>(win, "referenceNames");
    check(refs.contains(QStringLiteral("Beat sheet")) && !refs.join(QLatin1Char(' ')).contains(QLatin1String("Cat")),
          QStringLiteral("the reference curves' list"), refs.join(QLatin1String(", ")));
    w.closeProject();
    settle(200);
    check(call<int>(win, "documentCount") == 0, QStringLiteral("closing the project empties the window"));
}

int main(int argc, char **argv)
{
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderTest"));
    QCoreApplication::setApplicationName(QStringLiteral("storyarc"));
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QStringLiteral("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.spellCheck = false;
    as.backupOnClose = false;
    theme::apply();
    QTemporaryDir tmp;
    core();
    window(tmp.path());
    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
