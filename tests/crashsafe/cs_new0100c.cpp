// The system test, 0.100.0: Translation Helper 2.0 (item 148) through its panel, as a writer uses it.
//   S-A08  a sentence while the model loads and a setting changed during the load (the fault of item 144 stood still there), a single
//          word, a sentence translated, Stop, Translate Back and Undo, Into Editor as one undo step, the separate window and back
// The add-on's own plug-in is built from its source with its test switches, its engine is the add-on's stand-in with the real engine's
// locking (tests/crashsafe/tp-standin, built by tools/run-crashsafe.sh into <build>/tp-st); the models are stand-in files of a catalog of
// the case (TP_TEST_CATALOG). The runner's main sets QB_PLUGIN_PATH, QB_TP_DIR and TP_TEST_CATALOG for this id.
#include "cs.h"

#include "core/Addons.h"
#include "core/Platform.h"

#include "compile/PluginManager.h"
#include "tools/ToolApi.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/TextEditor.h"
#include "ui/ToolHost.h"

#include <QComboBox>
#include <QLabel>
#include <QLibrary>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTest>
#include <QTextBrowser>
#include <QTimer>

namespace cs {

namespace {

typedef void (*StandinSet)(int, int);
typedef int (*StandinState)(int *, int *, int *, char *, int, char *, int);

struct Standin {
    StandinSet set = nullptr;
    StandinState state = nullptr;
    int loads() const
    {
        int l = 0;
        if (state)
            state(&l, nullptr, nullptr, nullptr, 0, nullptr, 0);
        return l;
    }
    int runs() const
    {
        int r = 0;
        if (state)
            state(nullptr, &r, nullptr, nullptr, 0, nullptr, 0);
        return r;
    }
    bool loading() const
    {
        int w = 0;
        if (state)
            state(nullptr, nullptr, &w, nullptr, 0, nullptr, 0);
        return w > 0;
    }
    QString lastSystem() const
    {
        char s[4000] = {};
        if (state)
            state(nullptr, nullptr, nullptr, s, sizeof s, nullptr, 0);
        return QString::fromUtf8(s);
    }
};

QWidget *panelNamed(const QString &name)
{
    for (QWidget *t : QApplication::topLevelWidgets())
        for (QWidget *w : t->findChildren<QWidget *>(name))
            if (w->isVisible())
                return w;
    return nullptr;
}

template <class T>
T *in(QWidget *panel, const char *name)
{
    return panel ? panel->findChild<T *>(QLatin1String(name)) : nullptr;
}

QString outputOf(QWidget *panel)
{
    auto *o = in<QTextBrowser>(panel, "tpOutput");
    return o ? o->toPlainText() : QString();
}

QString statusOf(QWidget *panel)
{
    auto *s = in<QLabel>(panel, "tpStatus");
    return s ? s->text() : QString();
}

// the writer's choice in a drop-down of the panel (its entry by its data, then the signal a click gives)
bool choose(QWidget *panel, const char *box, const QString &data)
{
    auto *c = in<QComboBox>(panel, box);
    const int i = c ? c->findData(data) : -1;
    if (i < 0)
        return false;
    c->setCurrentIndex(i);
    emit c->activated(i);
    settle(100);
    return true;
}

// types into the panel's input, all of it replaced
void typeInput(QWidget *panel, const QString &text)
{
    auto *input = in<QPlainTextEdit>(panel, "tpInput");
    if (!input)
        return;
    input->setFocus();
    QTest::keyClick(input, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(input, Qt::Key_Delete);
    QTest::keyClicks(input, text);
}

bool clickNamed(QWidget *panel, const char *name)
{
    auto *b = in<QPushButton>(panel, name);
    if (!b || !b->isEnabled())
        return false;
    QTest::mouseClick(b, Qt::LeftButton);
    settle(150);
    return true;
}

} // namespace

void caseSA08()
{
    // (Windows 0.106.0, item 304: qb-tp-engine.dll there, built by packaging/windows/win-run-crashsafe.sh as tools/run-crashsafe.sh does)
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 343) the copy in the app's own folder that the program loads (crashsafe_tests.cpp: QB_TP_DIR), not the
    // shared storage's, where no library can be loaded
    const QString engineLib = qEnvironmentVariable("QB_TP_DIR") + QStringLiteral("/libqb-tp-engine.so");
#else
    const QString engineLib = ctx().buildDir + QLatin1String(plat::isWindows ? "/tp-st/engine/qb-tp-engine.dll" : "/tp-st/engine/libqb-tp-engine.so");
#endif
    QObject *tool = nullptr;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("translation-proofreading"))
            tool = toolObjectOf(t);
    if (!tool || !QFileInfo::exists(engineLib)) {
        note(QStringLiteral("SKIP  S-A08: the Translation Helper's plug-in or its stand-in engine is not built (tools/run-crashsafe.sh builds <build>/tp-st)"));
        return;
    }
    // the stand-in models (a catalog of the case), the typing pause shorter than the writer's default
    const QString data = toolhost::host().dataDir(QStringLiteral("translation-proofreading"));
    for (const QString &id : {QStringLiteral("qwen3-1.7b"), QStringLiteral("qwen3-4b")}) {
        writeText(data + QStringLiteral("/models/") + id + QStringLiteral("/model.bin"), "MODL");
        writeText(data + QStringLiteral("/models/") + id + QStringLiteral("/checked.txt"), "checked\n");
    }
    toolhost::host().setSetting(QStringLiteral("translation-proofreading"), QStringLiteral("typingPause"), 300);
    Standin st;
    QLibrary lib(engineLib);
    st.set = reinterpret_cast<StandinSet>(lib.resolve("qb_tp_standin_set"));
    st.state = reinterpret_cast<StandinState>(lib.resolve("qb_tp_standin_state"));
    check(st.set && st.state, QStringLiteral("(the stand-in engine's functions)"));
    if (!st.set || !st.state)
        return;
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    TextEditor *ed = showDoc(w, textItems(w->project()).value(3));
    step(QStringLiteral("Edit > Writing Tools > Translation Helper"));
    if (!chooseByMenu(w, QStringLiteral("tool:translation-proofreading.window")))
        toolhost::host().runCommand(QStringLiteral("translation-proofreading.window"));
    settle(600);
    QWidget *panel = panelNamed(QStringLiteral("tpInspectorPanel"));
    check(panel != nullptr, QStringLiteral("the command opens the Translation Helper's tab in the inspector"));
    if (!panel) {
        finishProject(w);
        return;
    }
    shot(w, QStringLiteral("a08-panel"));

    step(QStringLiteral("a sentence while the model loads; the tone changed during the load"));
    choose(panel, "tpTask", QStringLiteral("translate"));
    choose(panel, "tpInLanguage", QStringLiteral("en"));
    choose(panel, "tpOutLanguage", QStringLiteral("de"));
    // the model was loaded when the tab came (or not yet): the program's rule unloads an unused model (ToolModels::unloadModel), so
    // the next work loads it again; a load takes 2.5 s now (the add-on loads this same library as its engine)
    waitFor([&] { return st.loads() > 0; }, 3000);
    st.set(2500, 0);
    const int loadsBefore = st.loads();
    if (auto *models = qobject_cast<tools::ToolModels *>(tool))
        models->unloadModel(QStringLiteral("translation-proofreading:qwen3-1.7b"));
    // the longest pause of the window's event loop while the model loads (a load in the main thread would stop the window)
    QElapsedTimer gapClock;
    gapClock.start();
    qint64 lastTick = 0, longestGap = 0;
    QTimer ticker;
    QStringList statuses;   // every status the panel shows meanwhile, with its time
    QObject::connect(&ticker, &QTimer::timeout, [&] {
        longestGap = qMax(longestGap, gapClock.elapsed() - lastTick);
        lastTick = gapClock.elapsed();
        const QString now = statusOf(panel);
        if (statuses.isEmpty() || !statuses.last().endsWith(QLatin1String(": ") + now))
            statuses << QStringLiteral("%1 ms: %2").arg(gapClock.elapsed()).arg(now);
    });
    ticker.start(20);
    typeInput(panel, QStringLiteral("The lantern burns in the window."));
    const bool sawLoading = waitFor([&] { return st.loading() || statusOf(panel).contains(QLatin1String("Loading")); }, 8000);
    const QString loadingStatus = statusOf(panel);
    choose(panel, "tpTone", QStringLiteral("formal"));
    const bool ended = waitFor([&] { return !outputOf(panel).trimmed().isEmpty() && !statusOf(panel).contains(QLatin1String("Loading"))
                                            && !statusOf(panel).contains(QLatin1String("Stopping")); }, 20000);
    ticker.stop();
    fact(QStringLiteral("S-A08 the status during the load"), loadingStatus);
    fact(QStringLiteral("S-A08 the load"), QStringLiteral("loads %1 -> %2, the longest pause of the window %3 ms").arg(loadsBefore).arg(st.loads()).arg(longestGap));
    fact(QStringLiteral("S-A08 the statuses"), statuses.join(QLatin1String(" | ")));
    check(longestGap < 1500, QStringLiteral("the window keeps answering while the model loads (a load takes 2.5 s)"), QStringLiteral("%1 ms").arg(longestGap));
    check(sawLoading, QStringLiteral("(the model loads for the first sentence)"), loadingStatus);
    check(ended && outputOf(panel).contains(QLatin1String("Die Laterne brennt")), QStringLiteral("a setting changed during the load: the work ends with the result, never stays at \"Loading...\" or \"Stopping...\""),
          QStringLiteral("status '%1', output '%2'").arg(statusOf(panel), outputOf(panel).left(80)));
    check(st.loads() == loadsBefore + 1 && st.lastSystem().contains(QLatin1String("formal"), Qt::CaseInsensitive), QStringLiteral("... the model was loaded once, and the work ran with the new tone"),
          QStringLiteral("%1 load(s) after %2; %3").arg(st.loads()).arg(loadsBefore).arg(st.lastSystem().left(200)));
    st.set(0, 0);

    step(QStringLiteral("a single word"));
    choose(panel, "tpTask", QStringLiteral("auto"));
    typeInput(panel, QStringLiteral("house"));
    const bool word = waitFor([&] { return outputOf(panel).contains(QLatin1String("noun"), Qt::CaseInsensitive) || outputOf(panel).contains(QLatin1String("Haus")); }, 15000);
    shot(w, QStringLiteral("a08-word"));
    check(word, QStringLiteral("a single word typed: its meanings and other words are shown"), outputOf(panel).left(200));

    step(QStringLiteral("a sentence translated"));
    choose(panel, "tpTask", QStringLiteral("translate"));
    choose(panel, "tpTone", QStringLiteral("novel"));
    typeInput(panel, QStringLiteral("The house is old."));
    const bool sentence = waitFor([&] { return outputOf(panel).contains(QLatin1String("Das Haus ist alt.")); }, 15000);
    check(sentence, QStringLiteral("a sentence typed: its translation into German"), outputOf(panel).left(120));
    shot(w, QStringLiteral("a08-sentence"));

    step(QStringLiteral("Stop"));
    st.set(0, 4000);
    typeInput(panel, QStringLiteral("A long sentence that the model works on for a while."));
    const bool busy = waitFor([&] { auto *s = in<QPushButton>(panel, "tpStop"); return s && s->isEnabled() && st.runs() > 0; }, 8000);
    QElapsedTimer t;
    t.start();
    const bool stopped = clickNamed(panel, "tpStop");
    const bool quiet = waitFor([&] { auto *s = in<QPushButton>(panel, "tpStop"); return s && !s->isEnabled(); }, 10000);
    check(busy && stopped && quiet && t.elapsed() < 3500, QStringLiteral("Stop ends the work that runs, at once (the batch takes 4 s)"),
          QStringLiteral("busy %1, stopped %2, ended %3 after %4 ms, status '%5'").arg(busy).arg(stopped).arg(quiet).arg(t.elapsed()).arg(statusOf(panel)));
    check(!outputOf(panel).contains(QLatin1String("DE<A long sentence")), QStringLiteral("... and no result of the stopped work comes later"));
    st.set(0, 0);

    step(QStringLiteral("Translate Back, then Undo"));
    typeInput(panel, QStringLiteral("The house is old."));
    waitFor([&] { return outputOf(panel).contains(QLatin1String("Das Haus ist alt.")); }, 15000);
    auto *input = in<QPlainTextEdit>(panel, "tpInput");
    const bool back = clickNamed(panel, "tpBack");
    const bool backDone = waitFor([&] { return input && input->toPlainText() == QLatin1String("Das Haus ist alt.") && outputOf(panel).contains(QLatin1String("The house is old.")); }, 15000);
    check(back && backDone, QStringLiteral("Translate Back: the translation becomes the input, translated back"),
          QStringLiteral("input '%1', output '%2'").arg(input ? input->toPlainText() : QString(), outputOf(panel).left(80)));
    if (input) {
        input->setFocus();
        QTest::keyClick(input, Qt::Key_Z, Qt::ControlModifier);
        settle(200);
    }
    check(input && input->toPlainText() == QLatin1String("The house is old."), QStringLiteral("... Undo in the input brings the text that was there back"),
          input ? input->toPlainText() : QString());
    waitFor([&] { return outputOf(panel).contains(QLatin1String("Das Haus ist alt.")); }, 15000);

    step(QStringLiteral("Into Editor"));
    if (ed) {
        ed->setFocus();
        QTextCursor c = ed->textCursor();
        c.movePosition(QTextCursor::End);
        ed->setTextCursor(c);
        const QString before = ed->toPlainText();
        const bool into = clickNamed(panel, "tpIntoEditor");
        settle(200);
        check(into && ed->toPlainText().contains(QLatin1String("Das Haus ist alt.")) && ed->toPlainText() != before,
              QStringLiteral("Into Editor puts the result at the cursor of the text being edited"));
        ed->setFocus();
        chooseByMenu(w, QStringLiteral("undo"));
        settle(200);
        check(ed->toPlainText() == before, QStringLiteral("... one Edit > Undo takes it out again"));
        shot(w, QStringLiteral("a08-into-editor"));
    }

    step(QStringLiteral("the separate window and back"));
    const bool toWindow = clickNamed(panel, "tpWindow");
    settle(500);
    QWidget *wp = panelNamed(QStringLiteral("tpWindowPanel"));
    check(toWindow && wp, QStringLiteral("Window opens the Translation Helper in a window of its own"));
    if (wp) {
        check(in<QPlainTextEdit>(wp, "tpInput") && in<QPlainTextEdit>(wp, "tpInput")->toPlainText() == QLatin1String("The house is old.")
                  && outputOf(wp).contains(QLatin1String("Das Haus ist alt.")),
              QStringLiteral("... with the text and the result"));
        shot(wp->window(), QStringLiteral("a08-window"));
        const bool home = clickNamed(wp, "tpWindow");
        settle(500);
        QWidget *again = panelNamed(QStringLiteral("tpInspectorPanel"));
        check(home && !panelNamed(QStringLiteral("tpWindowPanel")) && again && in<QPlainTextEdit>(again, "tpInput")
                  && in<QPlainTextEdit>(again, "tpInput")->toPlainText() == QLatin1String("The house is old."),
              QStringLiteral("its Inspector button brings it back into the inspector, the window closes, the text stays"));
    }
    finishProject(w);
}

// ================================================================ A-R03 Translation Helper with a real model on the tablet's processor
// (Android 0.106.0, item 162) the add-on of this build for the tablet (the script puts it into source/addons, needs "T"), its default
// model Qwen3 1.7B (the add-on's catalog; the script puts its files into <build>/models/qwen3-1.7b), a sentence translated and a word
// looked up on the emulated tablet's processor. The words are checked, the times noted.
void caseAR03()
{
#ifdef Q_OS_ANDROID
    if (variant() != QLatin1String("loaded")) {
        QString pkg;
        for (const QFileInfo &fi : QDir(ctx().sourceDir + QStringLiteral("/addons")).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files))
            if (fi.fileName().contains(platform::packagePlatform()))
                pkg = fi.absoluteFilePath();
        check(!pkg.isEmpty(), QStringLiteral("(the translation add-on of this build is on the tablet)"), ctx().sourceDir + QStringLiteral("/addons"));
        if (pkg.isEmpty())
            return;
        QStringList log;
        QString err;
        bool restart = false;
        check(addons::install(pkg, &log, &err, &restart), QStringLiteral("the add-on installs"), err);
        // the model as a finished download leaves it in the add-on's own folder (S-A08 writes its stand-ins there the same way)
        const QString from = ctx().buildDir + QStringLiteral("/models/qwen3-1.7b");
        const QString to = toolhost::host().dataDir(QStringLiteral("translation-proofreading")) + QStringLiteral("/models/qwen3-1.7b");
        QDir().mkpath(to);
        int files = 0;
        for (const QFileInfo &fi : QDir(from).entryInfoList(QDir::Files)) {
            QFile::remove(to + QLatin1Char('/') + fi.fileName());
            files += QFile::copy(fi.absoluteFilePath(), to + QLatin1Char('/') + fi.fileName()) ? 1 : 0;
        }
        writeText(to + QStringLiteral("/checked.txt"), "checked\n");
        check(files >= 3 && QFileInfo::exists(to + QStringLiteral("/model.bin")), QStringLiteral("(Qwen3 1.7B is in the add-on's folder)"),
              QStringLiteral("%1 file(s) from %2").arg(files).arg(from));
        subCase(QStringLiteral("loaded"), {{QStringLiteral("QB_ST_KEEP_DATA"), QStringLiteral("1")}});
        return;
    }
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")), 1500, 950);
    if (!w || !w->project())
        return;
    showDoc(w, textItems(w->project()).value(3));
    if (!chooseByMenu(w, QStringLiteral("tool:translation-proofreading.window")))
        toolhost::host().runCommand(QStringLiteral("translation-proofreading.window"));
    settle(800);
    QWidget *panel = panelNamed(QStringLiteral("tpInspectorPanel"));
    check(panel != nullptr, QStringLiteral("the add-on's tab opens in the inspector"));
    if (panel) {
        step(QStringLiteral("a sentence from English into German"));
        choose(panel, "tpTask", QStringLiteral("translate"));
        choose(panel, "tpInLanguage", QStringLiteral("en"));
        choose(panel, "tpOutLanguage", QStringLiteral("de"));
        QElapsedTimer t;
        t.start();
        typeInput(panel, QStringLiteral("The lantern burns in the window."));
        const bool done = waitFor([&] { return !outputOf(panel).trimmed().isEmpty() && !statusOf(panel).contains(QLatin1String("Loading"))
                                               && !statusOf(panel).contains(QLatin1String("Translating")); }, 900000);
        const double secs = t.elapsed() / 1000.0;
        fact(QStringLiteral("A-R03 sentence"), QStringLiteral("%1 s (with the model's load): %2").arg(secs, 0, 'f', 1).arg(outputOf(panel).left(200)));
        check(done && outputOf(panel).contains(QLatin1String("Fenster")),
              QStringLiteral("Qwen3 1.7B translates the sentence on the tablet's processor (%1 s)").arg(secs, 0, 'f', 1),
              QStringLiteral("status '%1', output '%2'").arg(statusOf(panel), outputOf(panel).left(120)));
        shot(w, QStringLiteral("ar03-sentence"));
        step(QStringLiteral("a word"));
        choose(panel, "tpTask", QStringLiteral("auto"));
        t.restart();
        typeInput(panel, QStringLiteral("house"));
        const bool word = waitFor([&] { return outputOf(panel).contains(QLatin1String("Haus")); }, 600000);
        fact(QStringLiteral("A-R03 word"), QStringLiteral("%1 s: %2").arg(t.elapsed() / 1000.0, 0, 'f', 1).arg(outputOf(panel).left(200)));
        check(word, QStringLiteral("... and looks up a word (\"house\": Haus)"), outputOf(panel).left(120));
    }
    finishProject(w);
    dropWindow(w);
#endif
}

} // namespace cs
