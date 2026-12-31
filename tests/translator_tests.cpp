// The Translation Helper's additional model Hy-MT3 7B (add-on 2.1): the add-on's own sources, compiled into this suite, in a
// stand-in for the program (FakeHost.h), with a stand-in for its Qwen3 engine (LockingEngine.h) and the stand-in for the AI
// engine that the other suites use (<build>/tests/fake-ai-engine). No model is needed (xvfb-run -a ./qb_translator_tests
// /tmp/shots; exit code = number of failed checks).
//   - the catalog: Qwen3 1.7B stays first and the default; Hy-MT3 comes from its maker's address at a fixed version, the small one
//     from the project's own release models-8 in parts, each file with its size and SHA-256; none of the older Hunyuan models, whose license leaves out the European Union
//   - what Hy-MT3 is asked, and the text before a sentence as background
//   - the engine over the program's AI engine: a text goes to it whole, no dash, stop, other words, unloading, a missing engine
//   - both engines as one: one model in the memory at a time
//   - the panel: Hy-MT3 translates, a text to proofread goes to the Qwen3 model, and without one the helper says so
//   - File > Options > Translation Helper: the three models, the line of the AI engine only while Hy-MT3 needs it
//   - the download: a large file is checked while the window goes on working, a stop during the check, a file in parts, a wrong one
//   - the German texts
// With QB_TRANSLATOR_REAL_LIB=<libqbai.so.1> and QB_TRANSLATOR_REAL_MODEL=<Hy-MT3-7B-Q4_K_M.gguf> also the real model: sentences whose
// meaning Qwen3 1.7B turned around (the writer's report of 2026-12-23).
#include "FakeHost.h"
#include "LanguageEngine.h"
#include "Languages.h"
#include "LockingEngine.h"
#include "OptionsPage.h"
#include "Panel.h"
#include "QbAi.h"
#include "TranslateTool.h"
#include "Work.h"

#include "engine_names.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLibrary>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTranslator>

#include <cstdio>
#include <future>

using namespace tp;

static int failures = 0;
static QString outDir;
static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR), kBuild = QStringLiteral(QB_TEST_BUILD_DIR);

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
static void section(const char *name) { std::printf("== %s\n", name); }
static void shot(QWidget *w, const QString &name)
{
    if (outDir.isEmpty())
        return;
    QDir().mkpath(outDir);
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
template <typename F>
static bool waitFor(F f, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!f()) {
        if (t.elapsed() > ms)
            return false;
        QTest::qWait(10);
    }
    return true;
}
static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

// the stand-in of the AI engine and what it was asked last
struct Asked {
    QString text, begin, banned;
    int maxTokens = 0, choices = 0, calls = 0;
};
static QLibrary *g_fake = nullptr;
static Asked lastAsked()
{
    using Fn = int (*)(char *, int, char *, int, char *, int, int *, int *);
    static const Fn fn = reinterpret_cast<Fn>(g_fake->resolve("qbai_fake_last_answer"));
    static char text[20000], begin[4000], banned[400];
    Asked a;
    if (fn)
        a.calls = fn(text, sizeof text, begin, sizeof begin, banned, sizeof banned, &a.maxTokens, &a.choices);
    a.text = QString::fromUtf8(text);
    a.begin = QString::fromUtf8(begin);
    a.banned = QString::fromUtf8(banned);
    return a;
}
static int fakeLoaded()
{
    using Fn = void (*)(int *, int *, int *, int *);
    static const Fn fn = reinterpret_cast<Fn>(g_fake->resolve("qbai_fake_stats"));
    int n = -1;
    if (fn)
        fn(&n, nullptr, nullptr, nullptr);
    return n;
}

static void install(TranslateTool *tool, const QString &id)
{
    const CatalogModel *m = tool->store()->model(id);
    if (!m)
        return;
    for (const CatalogFile &f : m->files)
        put(tool->store()->filePath(id, f.name), QByteArray(int(f.size), 'x'));
    put(tool->store()->filePath(id, QStringLiteral("checked.txt")), "checked\n");
}

static void theCatalog()
{
    section("the model list");
    const QJsonObject root = QJsonDocument::fromJson(readAll(kSource + QStringLiteral("/addons/translation-proofreading/source/resources/catalog.json"))).object();
    const QJsonArray models = root.value(QStringLiteral("models")).toArray();
    QStringList ids;
    QJsonObject hy, small;
    for (const QJsonValue &v : models) {
        ids << v.toObject().value(QStringLiteral("id")).toString();
        if (ids.last() == QLatin1String("hy-mt3-7b"))
            hy = v.toObject();
        else if (ids.last() == QLatin1String("hy-mt3-7b-small"))
            small = v.toObject();
    }
    check(ids.value(0) == QLatin1String("qwen3-1.7b") && ids.value(1) == QLatin1String("qwen3-4b") && ids.value(2) == QLatin1String("hy-mt3-7b")
              && ids.value(3) == QLatin1String("hy-mt3-7b-small"),
          QStringLiteral("Qwen3 1.7B, Qwen3 4B, and Hy-MT3 7B in two sizes after them"), ids.join(QLatin1Char(' ')));
    static const QRegularExpression address(QStringLiteral("^https://huggingface\\.co/tencent/Hy-MT3-7B-GGUF/resolve/[0-9a-f]{40}/[A-Za-z0-9._-]+$"));
    static const QRegularExpression sum(QStringLiteral("^[0-9a-f]{64}$"));
    for (const QJsonObject &o : {hy, small}) {
        const QString title = o.value(QStringLiteral("title")).toString();
        check(o.value(QStringLiteral("type")).toString() == QLatin1String("gguf")
                  && o.value(QStringLiteral("kinds")).toArray() == QJsonArray{QStringLiteral("translator")}
                  && o.value(QStringLiteral("license")).toString() == QLatin1String("Apache-2.0")
                  && !o.value(QStringLiteral("nonCommercial")).toBool(true),
              title + QStringLiteral(" only translates; its license is Apache 2.0"));
        const bool ours = o == small;   // the project's own copy
        bool fixed = o.value(QStringLiteral("release")).toString() == (ours ? QLatin1String("models-8") : QLatin1String(""));
        bool weights = false, license = false;
        // a file of our release: no other address, and each part below the 2 GiB that GitHub takes
        const auto asset = [&](const QJsonObject &f) {
            return f.value(QStringLiteral("asset")).toString().startsWith(QLatin1String("hy-mt3-7b-small--"))
                   && sum.match(f.value(QStringLiteral("sha256")).toString()).hasMatch() && f.value(QStringLiteral("size")).toDouble() < 2147483648.0;
        };
        double bytes = 0;
        for (const QJsonValue &v : o.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = v.toObject();
            const QJsonArray parts = f.value(QStringLiteral("parts")).toArray();
            double inParts = 0;
            bool good = true;
            for (const QJsonValue &part : parts) {
                good = good && asset(part.toObject());
                inParts += part.toObject().value(QStringLiteral("size")).toDouble();
            }
            const bool from = !ours             ? address.match(f.value(QStringLiteral("url")).toString()).hasMatch()
                              : parts.isEmpty() ? asset(f) && !f.contains(QStringLiteral("url"))
                                                : good && inParts == f.value(QStringLiteral("size")).toDouble() && !f.contains(QStringLiteral("url"));
            fixed = fixed && from && sum.match(f.value(QStringLiteral("sha256")).toString()).hasMatch()
                    && f.value(QStringLiteral("size")).toDouble() > 0;
            weights = weights || f.value(QStringLiteral("name")) == o.value(QStringLiteral("weights"));
            license = license || f.value(QStringLiteral("name")).toString() == QLatin1String("MODEL-LICENSE.txt");
            bytes += f.value(QStringLiteral("size")).toDouble();
        }
        check(fixed && weights && license && qRound(bytes / 1e6) == o.value(QStringLiteral("sizeMB")).toInt(),
              title + (ours ? QStringLiteral(": its files come from the project's own release, each with its size and SHA-256, the license among them")
                            : QStringLiteral(": its files come from one fixed version, each with its size and SHA-256, the license among them")));
    }
    check(small.value(QStringLiteral("credit")).toString().contains(QLatin1String("changed by mradermacher")),
          QStringLiteral("the small one says who changed Tencent's weights, as its license asks"));
    const QString all = QString::fromUtf8(QJsonDocument(models).toJson()).toLower();
    check(!all.contains(QLatin1String("hunyuan-mt")) && !all.contains(QLatin1String("hy-mt1")),
          QStringLiteral("none of the older Hunyuan models: their license leaves out the European Union"));

    // the shipped catalog as the add-on reads it
    QTemporaryDir data;
    FakeHost host(QString(), data.path());
    host.version = 160;
    TranslateTool tool;
    tool.setHost(&host);
    ModelStore *store = tool.store();
    const CatalogModel *m = store->model(QStringLiteral("hy-mt3-7b")), *q = store->model(QStringLiteral("qwen3-1.7b"));
    check(m && q && store->fileUrl(*m, m->files.last()) == m->files.last().url && m->files.last().url.startsWith(QLatin1String("https://huggingface.co/tencent/"))
              && store->fileUrl(*q, q->files.first()).startsWith(QLatin1String("https://github.com/Shelin-boop/Quillbinder_Collection/releases/download/models-2/")),
          QStringLiteral("a file with an address of its own is downloaded from there, the others from the project's releases"),
          m ? store->fileUrl(*m, m->files.last()) : QString());
    qputenv("QB_TP_MODEL_SOURCE", "/somewhere");
    check(m && store->fileUrl(*m, m->files.last()) == QLatin1String("file:///somewhere/Hy-MT3-7B-Q4_K_M.gguf"),
          QStringLiteral("... and from a folder under the names the files have there"), m ? store->fileUrl(*m, m->files.last()) : QString());
    qunsetenv("QB_TP_MODEL_SOURCE");
    const ModelFiles f = store->files(QStringLiteral("hy-mt3-7b"));
    check(f.type == QLatin1String("gguf") && f.weights == QLatin1String("Hy-MT3-7B-Q4_K_M.gguf") && f.prompt == QLatin1String("hy-mt")
              && store->files(QStringLiteral("qwen3-4b")).prompt.isEmpty(),
          QStringLiteral("its engine, its file and its way of being asked are in the list; Qwen3 is asked as before"));
    QStringList standard;
    for (const char *memory : {"5700,4000", "7300,3600", "7700,6000", "11700,9000", "15800,14000"}) {   // sold as 6, 8 (a tablet, a computer), 12 and 16 GB
        qputenv("TP_TEST_MEMINFO_MB", memory);
        standard << tool.standardModel();
    }
    qunsetenv("TP_TEST_MEMINFO_MB");
    check(tool.helperModel().isEmpty() && standard == QStringList{QStringLiteral("qwen3-1.7b"), QStringLiteral("hy-mt3-7b-small"), QStringLiteral("hy-mt3-7b-small"),
                                                                       QStringLiteral("hy-mt3-7b"), QStringLiteral("hy-mt3-7b")},
          QStringLiteral("the standard model: Qwen3 1.7B with 6 GB of memory, Hy-MT3 7B small with 8 GB, Hy-MT3 7B with 12 and 16 GB"), standard.join(QLatin1Char(' ')));
    const CatalogModel *smaller = store->model(QStringLiteral("hy-mt3-7b-small"));
    const Machine tablet{7300, 3600};
    CatalogModel fixedInMemory = smaller ? *smaller : CatalogModel();
    fixedInMemory.mapped = false;
    check(smaller && smaller->mapped && memoryProblem(*smaller, tablet, true).isEmpty() && !memoryProblem(fixedInMemory, tablet, true).isEmpty()
              && !memoryProblem(*smaller, Machine{7300, 3000}, true).isEmpty(),
          QStringLiteral("the small one works in its file, so it needs no room beside its own; with less than that it is not loaded"),
          smaller ? memoryProblem(*smaller, tablet, true) : QString());
    tool.jobs()->shutdown(1000);
}

static void whatTheModelIsAsked()
{
    section("what Hy-MT3 is asked");
    Request r;
    r.task = Task::Translate;
    r.from = QStringLiteral("de");
    r.to = QStringLiteral("en");
    const QString s = QStringLiteral("Wie kann es dir so egal sein?");
    const QString plain = askTranslation(r, s);
    check(plain.contains(QLatin1String("into American English")) && plain.endsWith(QStringLiteral("\n\n") + s) && plain.count(s) == 1,
          QStringLiteral("the language and the writer's text, last and once"), plain);
    r.to = QStringLiteral("de");
    check(askTranslation(r, s).contains(QLatin1String("into German")), QStringLiteral("... into German"));
    QStringList manners;
    for (const QString &style : {QStringLiteral("correct"), QStringLiteral("meaning")})
        for (const QString &tone : {QStringLiteral("formal"), QStringLiteral("informal"), QStringLiteral("novel")}) {
            r.style = style;
            r.tone = tone;
            manners << askTranslation(r, s);
        }
    manners.removeDuplicates();
    check(manners.size() == 6 && !manners.at(2).contains(QLatin1String("style")) && manners.at(0).contains(QLatin1String("formal")),
          QStringLiteral("the style and the tone of the settings pane change what the model is asked; Correct and Novel name none"), QString::number(manners.size()));
    r.to = QStringLiteral("en");
    check(askWord(r, QStringLiteral("lief")).contains(QLatin1String("German word into English")) && askWord(r, QStringLiteral("lief")).endsWith(QLatin1String("\n\nlief")),
          QStringLiteral("a single word goes with its language (\"lief\" is not \"love\")"));

    // the lines beside a line
    const QStringList lines{QStringLiteral("One two three."), QStringLiteral("Four five six seven."), QStringLiteral("Eight nine."), QStringLiteral("Ten.")};
    check(firstBeside(lines, 0) == 0 && firstBeside(lines, 3) == 0 && firstBeside(lines, 3, 6) == 1 && firstBeside(lines, 3, 1) == 2 && firstBeside(lines, 2, 1) == 1,
          QStringLiteral("before a line: whole lines, the nearest ones, up to a number of words, at least one"));
    check(endBeside(lines, 1) == 4 && endBeside(lines, 1, 6) == 3 && endBeside(lines, 1, 1) == 2 && endBeside(lines, 4) == 4, QStringLiteral("... and after it"));
    check(lineFits(s, QStringLiteral("How can you be so indifferent?")) && lineFits(QStringLiteral("Nein."), QStringLiteral("No, not at all."))
              && !lineFits(s, QString()) && !lineFits(s, QStringLiteral("a ").repeated(40)) && !lineFits(QStringLiteral("a ").repeated(40), QStringLiteral("One word.")),
          QStringLiteral("an answer far longer or shorter than the line is not its translation"));

    const QString doc = QStringLiteral("Der Morgen war kalt. Martha stellte die Lampe auf die Bank. Sie war alt.\nJonas lachte. Sie war alt. Dann ging er.\n\nEs schneite.");
    Around a = textAround(doc, QStringLiteral(" Sie war alt.\n"), 0);
    check(a.found && a.before == QLatin1String("Der Morgen war kalt. Martha stellte die Lampe auf die Bank.")
              && a.after == QLatin1String("Jonas lachte. Sie war alt. Dann ging er.\nEs schneite."),
          QStringLiteral("the text around a passage of the editor"), a.before + QLatin1String(" | ") + a.after);
    a = textAround(doc, QStringLiteral("Sie war alt."), int(doc.indexOf(QLatin1String("Dann"))));
    check(a.found && a.before.endsWith(QLatin1String("Sie war alt.\nJonas lachte.")) && a.after.startsWith(QLatin1String("Dann ging er.")),
          QStringLiteral("the same words in two places: the one at the cursor counts"), a.before);
    a = textAround(doc, QStringLiteral("Sie war alt."), 0, 8);
    check(a.before == QLatin1String("Martha stellte die Lampe auf die Bank.") && a.after == QLatin1String("Jonas lachte.") && textAround(doc, QStringLiteral("Sie war alt."), 0, 3).before.isEmpty(),
          QStringLiteral("... whole sentences, the nearest ones, fewer after it than before it"), a.before + QLatin1String(" | ") + a.after);
    a = textAround(doc, QStringLiteral("Bank. Sie"), 0);
    check(a.found && a.before.endsWith(QLatin1String("Martha stellte die Lampe auf die")) && a.after.startsWith(QLatin1String("war alt.")),
          QStringLiteral("a passage that begins and ends inside a sentence"), a.before + QLatin1String(" | ") + a.after);
    check(!textAround(doc, QStringLiteral("ie war"), 0).found && !textAround(doc, QStringLiteral("Der Abend"), 0).found && !textAround(QString(), QStringLiteral("Ja"), 0).found
              && !textAround(doc, QStringLiteral("  "), 0).found,
          QStringLiteral("a piece of a word, another text or nothing is not found"));
    const QString all = QStringLiteral("Wort ").repeated(50000);
    a = textAround(all + QStringLiteral("\nHier. Sie kam. Dort.\n") + all, QStringLiteral("Sie kam."), 0);
    check(a.found && a.before == QLatin1String("Hier.") && a.after == QLatin1String("Dort."), QStringLiteral("a long document without sentence ends: only what is near is looked at"),
          QString::number(a.before.size()));
    check(sameWriting(QStringLiteral("Sie war alt."), QStringLiteral("Sie war sehr alt.")) && !sameWriting(QStringLiteral("Sie war alt."), QStringLiteral("Der Hund bellte laut."))
              && !sameWriting(QString(), QStringLiteral("x")),
          QStringLiteral("an edited passage is still the passage, another text is not"));
}

static ModelFiles fakeModel(const QString &dir, const QString &id = QStringLiteral("hy-mt3-7b"))
{
    ModelFiles f;
    f.id = id;
    f.dir = dir;
    f.type = QStringLiteral("gguf");
    f.weights = QStringLiteral("model.gguf");
    f.prompt = QStringLiteral("hy-mt");
    return f;
}

static void theEngine(const qbai_api *api)
{
    section("the engine over the program's AI engine");
    QTemporaryDir dir;
    put(dir.filePath(QStringLiteral("model.gguf")), "a model");
    const QString slot = QStringLiteral("main");
    QString error;
    {
        LanguageEngine none([](QString *why) -> const qbai_api * { *why = QStringLiteral("install it"); return nullptr; });
        check(!none.load(slot, fakeModel(dir.path()), 2, &error) && error == QLatin1String("install it") && none.loaded(slot).isEmpty(),
              QStringLiteral("no engine: the load fails with the reason"), error);
        qbai_api old = *api;
        old.version = 3;
        LanguageEngine older([&old](QString *) { return &old; });
        error.clear();
        check(!older.load(slot, fakeModel(dir.path()), 2, &error) && !error.isEmpty(), QStringLiteral("an engine of an older version is not used"), error);
    }
    LanguageEngine e([api](QString *) { return api; });
    ModelFiles missing = fakeModel(dir.path());
    missing.weights = QStringLiteral("other.gguf");
    error.clear();
    check(!e.load(slot, missing, 2, &error) && error.contains(QLatin1String("missing")), QStringLiteral("a file that is not there: the engine's reason"), error);
    check(e.load(slot, fakeModel(dir.path()), 2, &error) && e.loaded(slot) == QLatin1String("hy-mt3-7b") && fakeLoaded() == 1, QStringLiteral("the model loads"), error);
    RunOptions o;
    o.banDashes = true;
    o.maxPieces = 77;
    QList<QPair<int, int>> steps;
    const QStringList got = e.run(slot, {QStringLiteral("Translate into English\n\nEins."), QStringLiteral("Translate into English\n\nZwei.")}, o,
                                  [&steps](int a, int b) { steps << qMakePair(a, b); return true; }, &error);
    Asked a = lastAsked();
    check(got == QStringList({QStringLiteral("[en] Eins."), QStringLiteral("[en] Zwei.")}) && steps.size() == 2 && steps.last() == qMakePair(2, 2),
          QStringLiteral("two texts, two answers, the progress after each"), got.join(QLatin1Char('|')));
    check(a.text == QLatin1String("Translate into English\n\nZwei.") && a.maxTokens == 77 && a.choices < 2
              && a.banned == QStringLiteral("\u2014| \u2013|"),
          QStringLiteral("a text goes to the model whole; no dash between words in the answer; the longest answer is limited"), a.banned);
    o.begin = QStringLiteral("One.\n");
    o.lines = 1;
    const QStringList second = e.run(slot, {QStringLiteral("Translate into English\n\nEins.\nZwei.\nDrei.")}, o, nullptr, &error);
    check(second == QStringList{QStringLiteral("[en] Zwei.")} && lastAsked().begin == QLatin1String("One.\n"),
          QStringLiteral("a line in its place: the answer goes on after the lines before it and ends with the line"), second.join(QLatin1Char('|')));
    o.begin.clear();
    o.lines = 0;
    o.banDashes = false;
    e.run(slot, {QStringLiteral("x")}, o, nullptr, &error);
    check(lastAsked().banned.isEmpty(), QStringLiteral("... without the rule nothing is barred"));
    o.banStars = true;
    e.run(slot, {QStringLiteral("x")}, o, nullptr, &error);
    check(lastAsked().banned == QLatin1String("*|"), QStringLiteral("... an asterisk for stress is barred on its own"), lastAsked().banned);
    o.banStars = false;

    // stop in the middle of an answer
    qputenv("QBAI_FAKE_ANSWER_MS", "5000");
    std::atomic_bool cancel{false};
    o.cancel = &cancel;
    QElapsedTimer t;
    t.start();
    error.clear();
    auto run = std::async(std::launch::async, [&] { return e.run(slot, {QStringLiteral("a"), QStringLiteral("b")}, o, nullptr, &error); });
    QTest::qWait(100);
    check(e.loaded(slot) == QLatin1String("hy-mt3-7b") && t.elapsed() < 1500, QStringLiteral("loaded() answers while the model works"));
    cancel = true;
    const QStringList stopped = run.get();
    check(t.elapsed() < 2000 && stopped == QStringList({QString(), QString()}) && error.isEmpty(),
          QStringLiteral("stop ends an answer at once; it is no error, and the texts count as not done"), QString::number(t.elapsed()) + error);
    qunsetenv("QBAI_FAKE_ANSWER_MS");
    o.cancel = nullptr;

    const QList<Alternative> alts = e.alternatives(slot, QStringLiteral("Translate\n\nHaus"), QStringLiteral("The old house is empty."), 2, o, 3, &error);
    a = lastAsked();
    check(a.begin == QLatin1String("The old") && a.choices == 4 && a.text == QLatin1String("Translate\n\nHaus"),
          QStringLiteral("other words for a word: the answer goes on after the words before it"), a.begin);
    check(alts.size() == 3 && alts.first().word == QLatin1String("1th") && alts.first().sentence == QLatin1String("The old 1th goes on")
              && alts.at(1).word == QLatin1String("3th"),
          QStringLiteral("... each with the rest of the sentence; a piece that belongs to the word before is no word of its own"),
          alts.isEmpty() ? error : alts.first().sentence);

    e.unload(slot);
    check(e.loaded(slot).isEmpty() && fakeLoaded() == 0, QStringLiteral("unload gives the model back"));
    error.clear();
    check(e.run(slot, {QStringLiteral("x")}, o, nullptr, &error).isEmpty() && !error.isEmpty(), QStringLiteral("no model loaded: an error, no answer"));

    section("both engines as one");
    LockingEngine qwen;
    LanguageEngine server([](QString *) { return nullptr; });   // (the writer's own server: none here; suite v1100t)
    EngineChoice both(&qwen, &e, &server);
    ModelFiles chat;
    chat.id = QStringLiteral("qwen3-1.7b");
    chat.type = QStringLiteral("chat");
    check(both.load(slot, chat, 2, &error) && both.loaded(slot) == QLatin1String("qwen3-1.7b") && fakeLoaded() == 0, QStringLiteral("Qwen3 goes to its engine"));
    check(both.load(slot, fakeModel(dir.path()), 2, &error) && both.loaded(slot) == QLatin1String("hy-mt3-7b") && qwen.loaded(slot).isEmpty() && fakeLoaded() == 1,
          QStringLiteral("Hy-MT3 goes to the AI engine, and Qwen3 leaves the memory first"));
    check(both.run(slot, {QStringLiteral("into German\n\nx")}, o, nullptr, &error) == QStringList{QStringLiteral("[de] x")} && qwen.runs.load() == 0,
          QStringLiteral("the work goes to the engine that holds the model"));
    check(both.load(slot, chat, 2, &error) && both.loaded(slot) == QLatin1String("qwen3-1.7b") && fakeLoaded() == 0, QStringLiteral("... and back"));
    both.unload(slot);
    check(both.loaded(slot).isEmpty(), QStringLiteral("unloading leaves nothing in either"));
}

static void thePanel(const qbai_api *api)
{
    section("the panel");
    QTemporaryDir data, files;
    auto model = [](const QString &id, const QString &title, const QJsonArray &kinds, const QString &type) {
        QJsonObject o{{"id", id}, {"title", title}, {"summary", QStringLiteral("A stand-in.")}, {"kinds", kinds}, {"type", type}, {"license", "Apache-2.0"}, {"licenseUrl", "https://example.invalid"},
                      {"credit", QStringLiteral("Credit ") + title}, {"release", type == QLatin1String("gguf") ? "" : "models-2"}, {"memoryMB", 10}, {"sizeMB", 1}};
        o[QStringLiteral("files")] = QJsonArray{QJsonObject{{"name", "model.bin"}, {"asset", id + "--model.bin"}, {"size", 4}, {"sha256", "0"}}};
        if (type == QLatin1String("gguf")) {
            o[QStringLiteral("weights")] = QStringLiteral("model.bin");
            o[QStringLiteral("chat")] = QJsonObject{{"prompt", "hy-mt"}};
        }
        return o;
    };
    const QJsonArray two{QStringLiteral("corrector"), QStringLiteral("translator")}, one{QStringLiteral("translator")};
    put(files.filePath(QStringLiteral("catalog.json")),
        QJsonDocument(QJsonObject{{"format", 2}, {"release", "models-2"},
                                  {"models", QJsonArray{model(QStringLiteral("qwen3-1.7b"), QStringLiteral("Qwen3 1.7B"), two, QStringLiteral("chat")),
                                                        model(QStringLiteral("qwen3-4b"), QStringLiteral("Qwen3 4B"), two, QStringLiteral("chat")),
                                                        model(QStringLiteral("hy-mt3-7b"), QStringLiteral("Hy-MT3 7B"), one, QStringLiteral("gguf")),
                                                        model(QStringLiteral("hy-mt3-7b-small"), QStringLiteral("Hy-MT3 7B small"), one, QStringLiteral("gguf"))}}})
            .toJson());
    qputenv("TP_TEST_CATALOG", QFile::encodeName(files.filePath(QStringLiteral("catalog.json"))));
    put(files.filePath(QStringLiteral("answers.txt")), "Die Lampe war alt.\tThe lamp was old.\nSie flackerte leise.\tShe flickered softly.\n"
                                                        "beside: Sie flackerte leise.\tIt flickered softly.\ntogether: Er kam nicht.\t\n"
                                                        "Er kam nicht.\tHe did not come.\n");
    FakeHost host(QString(), data.path());
    host.version = 160;
    host.aiTable = api;
    LockingEngine qwen;
    qwen.answerFor = [](const QString &, const QString &, const QString &text) { return QString(text).replace(QLatin1String("Their was"), QLatin1String("There was")); };
    LanguageEngine language([&host](QString *) { return host.aiEngine(4); });
    LanguageEngine server([](QString *) { return nullptr; });
    EngineChoice both(&qwen, &language, &server);
    TranslateTool tool;
    tool.setHost(&host);
    tool.setEngineForTest(&both);
    host.settings.insert(QStringLiteral("translation-proofreading/typingPause"), 100);

    // which model is the standard one, and what works while it is not there
    const QString hyId = QStringLiteral("hy-mt3-7b"), smallId = QStringLiteral("qwen3-1.7b"), largeId = QStringLiteral("qwen3-4b");
    const QString engineDir = files.filePath(QStringLiteral("engine-of-now"));
    put(engineDir + QStringLiteral("/lib/libllama.so.1"), "x");
    host.engineDirs = {engineDir};
    qputenv("TP_TEST_MEMINFO_MB", "3500,3000");
    check(tool.standardModel() == smallId && tool.chosenModel() == smallId, QStringLiteral("a computer without the memory for Hy-MT3: Qwen3 1.7B is the standard model"),
          tool.standardModel());
    qputenv("TP_TEST_MEMINFO_MB", "16000,14000");
    check(tool.standardModel() == hyId && tool.chosenModel() == hyId, QStringLiteral("else Hy-MT3 7B is the standard model"), tool.standardModel());
    host.version = 120;
    check(tool.standardModel() == smallId, QStringLiteral("... but not in a program that has no AI engine"));
    host.version = 160;
    check(tool.helperModel().isEmpty() && tool.missingForChosen().contains(QLatin1String("download Hy-MT3 7B")),
          QStringLiteral("nothing is downloaded: the helper names the standard model"), tool.missingForChosen());
    install(&tool, smallId);
    check(tool.helperModel() == smallId && tool.missingForChosen().contains(QLatin1String("standard model now"))
              && tool.missingForChosen().contains(QLatin1String("Until then Qwen3 1.7B")) && !tool.store()->busy(),
          QStringLiteral("a writer who has Qwen3 1.7B goes on with it, is told of the new one, and nothing is downloaded by itself"), tool.missingForChosen());
    install(&tool, QStringLiteral("hy-mt3-7b-small"));
    check(tool.standardModel() == hyId && tool.helperModel() == QLatin1String("hy-mt3-7b-small") && tool.missingForChosen().isEmpty(),
          QStringLiteral("who has the small Hy-MT3 is not told to download the large one"), tool.helperModel() + tool.missingForChosen());
    install(&tool, hyId);
    check(tool.helperModel() == hyId && tool.proofreadingModel() == smallId && tool.missingForChosen().isEmpty(),
          QStringLiteral("Hy-MT3 is downloaded too: it translates, Qwen3 1.7B proofreads"), tool.missingForChosen());
    host.engineDirs.clear();
    check(tool.helperModel() == smallId && tool.missingForChosen().contains(QLatin1String("AI engine")),
          QStringLiteral("the AI engine is missing: Qwen3 does the work, and the helper says what to install"), tool.missingForChosen());
    host.engineDirs = {engineDir};
    tool.setSetting(QStringLiteral("model"), smallId);
    check(tool.helperModel() == smallId && tool.missingForChosen().isEmpty(), QStringLiteral("a writer who chooses Qwen3 1.7B gets it"));
    // the update: the default that 2.0 wrote is no choice, a chosen Qwen3 4B is one
    for (const QString &old : {smallId, largeId}) {
        FakeHost before(QString(), data.path());
        before.version = 160;
        before.settings.insert(QStringLiteral("translation-proofreading/settingsVersion"), 2);
        before.settings.insert(QStringLiteral("translation-proofreading/model"), old);
        TranslateTool updated;
        updated.setHost(&before);
        check(updated.chosenModel() == (old == smallId ? hyId : largeId) && updated.setting(QStringLiteral("settingsVersion")).toInt() == 3,
              QStringLiteral("the update from 2.0 with %1").arg(old), updated.chosenModel());
        updated.setSetting(QStringLiteral("model"), smallId);
        TranslateTool later;
        later.setHost(&before);
        check(later.chosenModel() == smallId, QStringLiteral("... and what the writer chooses after it stays"), later.chosenModel());
    }
    QDir(tool.store()->modelsDir() + QLatin1Char('/') + smallId).removeRecursively();
    tool.setSetting(QStringLiteral("model"), QString());
    check(tool.helperModel() == hyId && tool.proofreadingModel().isEmpty(), QStringLiteral("only Hy-MT3 is downloaded: it works, and there is none for proofreading"),
          tool.helperModel());
    install(&tool, smallId);

    qputenv("QBAI_FAKE_ANSWERS", QFile::encodeName(files.filePath(QStringLiteral("answers.txt"))));
    std::unique_ptr<Panel> p(qobject_cast<Panel *>(tool.createInspectorTab(TranslateTool::kTab, nullptr)));
    p->resize(460, 1000);
    p->show();
    auto run = [&p](const QString &text) {
        p->setInput(text);
        p->runNow();
        return waitFor([&p] { return !p->isBusy() && p->hasResult(); });
    };
    const int none = lastAsked().calls;
    bool done = run(QStringLiteral("Die Lampe war alt.\nSie flackerte in der Nacht."));
    Asked a = lastAsked();
    check(done && p->resultText() == QLatin1String("The lamp was old.\n[en] Sie flackerte in der Nacht.") && qwen.runs.load() == 0,
          QStringLiteral("a German text is translated by Hy-MT3"), p->resultText() + p->status());
    check(a.calls == none + 1 && a.text.endsWith(QLatin1String("\n\nDie Lampe war alt.\nSie flackerte in der Nacht.")) && a.begin.isEmpty(),
          QStringLiteral("short paragraphs go to the model together, each a line"), a.text);
    check(host.registry.contains(QStringLiteral("translation-proofreading:hy-mt3-7b")) && fakeLoaded() == 1,
          QStringLiteral("the program's list of loaded models names it"));
    shot(p.get(), QStringLiteral("translator-hy-mt3"));
    const int calls = a.calls;
    done = run(QStringLiteral("Die Lampe war alt.\nSie flackerte in der Nacht.\nDann war es dunkel."));
    a = lastAsked();
    check(done && a.calls == calls + 1 && a.begin == QLatin1String("The lamp was old.\n[en] Sie flackerte in der Nacht.\n")
              && a.text.endsWith(QLatin1String("Nacht.\nDann war es dunkel.")) && p->resultText().endsWith(QLatin1String("\n[en] Dann war es dunkel.")),
          QStringLiteral("a text that grew: only the new paragraph is translated, after what stands before it"), a.begin + a.text);
    done = run(QStringLiteral("Die Lampe war alt.\nEr kam nicht.\nDann war es dunkel."));
    check(done && p->resultText() == QLatin1String("The lamp was old.\nHe did not come.\n[en] Dann war es dunkel."),
          QStringLiteral("the model joins two lines: each is asked for on its own"), p->resultText());

    // the context option
    check(p->contextBox() && p->contextBox()->isChecked() && p->contextBox()->isEnabled(), QStringLiteral("Context is on at the start"));
    QTextEdit editor;
    editor.setPlainText(QStringLiteral("Martha nahm die Lampe. Sie flackerte leise. Der Wind kam auf."));
    host.view.text = &editor;
    done = run(QStringLiteral("Sie flackerte leise."));
    a = lastAsked();
    check(done && p->resultText() == QLatin1String("It flickered softly.") && p->status().contains(QLatin1String("text around it"))
              && a.text.endsWith(QLatin1String("\n\nMartha nahm die Lampe.\nSie flackerte leise.\nDer Wind kam auf.")),
          QStringLiteral("a passage of the editor goes with the text around it there"), a.text + p->resultText() + p->status());
    done = run(QStringLiteral("Sie flackerte sehr leise."));
    check(done && lastAsked().text.contains(QLatin1String("Martha nahm die Lampe.\nSie flackerte sehr leise.\nDer Wind")),
          QStringLiteral("... also after it was changed in the helper"), lastAsked().text);
    done = run(QStringLiteral("Er kam nicht."));
    check(done && !p->around().found && !p->status().contains(QLatin1String("text around it")) && p->resultText() == QLatin1String("He did not come."),
          QStringLiteral("another text goes without it"), p->resultText());
    p->chooseContext(false);
    waitFor([&p] { return !p->isBusy(); });
    done = run(QStringLiteral("Sie flackerte leise."));
    check(done && p->resultText() == QLatin1String("She flickered softly.") && !tool.setting(QStringLiteral("context")).toBool()
              && lastAsked().text.endsWith(QLatin1String("\n\nSie flackerte leise.")),
          QStringLiteral("Context off: the text goes alone"), p->resultText());
    const QString starred = lastAsked().banned;
    done = run(QStringLiteral("Sie flackerte *leise*."));
    check(done && starred.contains(QLatin1String("*|")) && !lastAsked().banned.contains(QLatin1Char('*')),
          QStringLiteral("no asterisk comes into a translation unless the text has one"), starred + lastAsked().banned);
    p->chooseContext(true);
    waitFor([&p] { return !p->isBusy(); });
    tool.setSetting(QStringLiteral("model"), smallId);
    p->reloadSettings();
    waitFor([&p] { return !p->isBusy(); });
    check(!p->contextBox()->isEnabled(), QStringLiteral("... and it is gray with a Qwen3 model, which is not told the text around"));
    tool.setSetting(QStringLiteral("model"), QString());
    p->reloadSettings();
    waitFor([&p] { return !p->isBusy(); });
    host.view.text = nullptr;

    const int before = lastAsked().calls;
    done = run(QStringLiteral("Their was no answer in the old house."));
    check(done && p->resultText() == QLatin1String("There was no answer in the old house.") && lastAsked().calls == before,
          QStringLiteral("an English text is proofread by Qwen3"), p->resultText() + p->status());
    check(both.loaded(QStringLiteral("main")) == QLatin1String("qwen3-1.7b") && fakeLoaded() == 0
              && !host.registry.contains(QStringLiteral("translation-proofreading:hy-mt3-7b")),
          QStringLiteral("... and only one of the two models is in the memory"));

    QDir(tool.store()->modelsDir() + QStringLiteral("/qwen3-1.7b")).removeRecursively();
    p->setInput(QStringLiteral("Their was no answer in the old barn."));
    p->runNow();
    waitFor([&p] { return !p->isBusy(); });
    check(p->status().contains(QLatin1String("only translates")) || p->explanation()->toPlainText().contains(QLatin1String("only translates")),
          QStringLiteral("no Qwen3 model: the helper says that Hy-MT3 only translates and where to download one"), p->status());

    // the engine is not installed
    language.unload(QStringLiteral("main"));
    host.aiTable = nullptr;
    host.engineDirs.clear();
    p->setInput(QStringLiteral("Der Hund schlief schon."));
    p->runNow();
    waitFor([&p] { return !p->isBusy(); });
    check(!p->status().isEmpty() && fakeLoaded() == 0, QStringLiteral("no AI engine: the run ends with a message"), p->status());
    qunsetenv("QBAI_FAKE_ANSWERS");
    p.reset();

    section("File > Options > Translation Helper");
    install(&tool, smallId);
    QWidget parent;
    OptionsPage page(&tool, &parent);
    QWidget *w = page.widget();
    parent.resize(760, 900);
    w->setParent(&parent);
    w->resize(740, 880);
    parent.show();
    auto *small = w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-1.7b")), *large = w->findChild<QRadioButton *>(QStringLiteral("tpChoose:qwen3-4b")),
         *hy = w->findChild<QRadioButton *>(QStringLiteral("tpChoose:hy-mt3-7b"));
    auto *engine = w->findChild<QWidget *>(QStringLiteral("tpEngine"));
    check(small && large && hy && hy->isChecked(), QStringLiteral("the models to choose from; the standard one is chosen"));
    check(w->findChild<QLabel *>(QStringLiteral("tpState:hy-mt3-7b"))->text().endsWith(QLatin1String("It translates."))
              && w->findChild<QLabel *>(QStringLiteral("tpState:qwen3-1.7b"))->text().endsWith(QLatin1String("It proofreads.")),
          QStringLiteral("the page says what each downloaded model does"), w->findChild<QLabel *>(QStringLiteral("tpState:qwen3-1.7b"))->text());
    page.apply();
    check(tool.setting(QStringLiteral("model")).toString().isEmpty(), QStringLiteral("OK without a choice stays with the standard model"));
    if (small)
        small->setChecked(true);
    check(w->findChild<QLabel *>(QStringLiteral("tpState:qwen3-1.7b"))->text() == QLatin1String("Downloaded and checked."),
          QStringLiteral("... one model for both: nothing to add"));
    bool plain = true;
    for (const QLabel *l : w->findChildren<QLabel *>())
        plain = plain && (l->isHidden() || !l->text().contains(QLatin1String("&gt;")) || l->text().contains(QLatin1Char('<')));
    check(plain, QStringLiteral("no label shows a piece of its code (\"old =&gt; new\")"));
    check(engine && engine->isHidden() && host.aiPanels.size() == 1 && host.aiPanels.first().isEmpty(),
          QStringLiteral("the AI engine's line is not shown while a Qwen3 model is chosen"));
    // 0.114.0: one line under the models with one button: the chosen model when it is missing; when it is there and only translates, a
    // model that proofreads, and Hy-MT3 stays chosen (a stopped download is enough here)
    auto *line = w->findChild<QWidget *>(QStringLiteral("tpDownloadLine"));
    auto *get = w->findChild<QPushButton *>(QStringLiteral("tpDownload"));
    auto *what = w->findChild<QLabel *>(QStringLiteral("tpDownloadText"));
    check(line && get && what, QStringLiteral("the page has one line for the download of a model"));
    check(!w->findChild<QPushButton *>(QStringLiteral("tpDownload:qwen3-4b")), QStringLiteral("... and no row of buttons at each model any more"));
    if (hy && large && line && get && what) {
        hy->setChecked(true);
        check(line->isHidden(), QStringLiteral("Hy-MT3 and Qwen3 1.7B are there: nothing to download, no line"), what->text());
        QTemporaryDir none;
        qputenv("QB_TP_MODEL_SOURCE", QFile::encodeName(none.path()));
        QString error;
        check(tool.store()->remove(smallId, &error), QStringLiteral("(Qwen3 1.7B is removed)"), error);
        check(!line->isHidden() && what->text().contains(QLatin1String("only translates")) && what->text().contains(QLatin1String("Qwen3")),
              QStringLiteral("without a Qwen3 model the line offers one for the proofreading"), what->text());
        get->click();
        check(tool.store()->busyWith().startsWith(QLatin1String("qwen3")) && get->text() == QLatin1String("Stop") && hy->isChecked(),
              QStringLiteral("... a click on Download fetches it and leaves Hy-MT3 chosen"), tool.store()->busyWith());
        get->click();
        check(waitFor([&tool] { return !tool.store()->busy(); }) && get->text() == QLatin1String("Download"), QStringLiteral("... Stop ends it"), what->text());
        install(&tool, smallId);
        large->setChecked(true);
        check(!line->isHidden() && what->text().contains(QLatin1String("Qwen3 4B")), QStringLiteral("Qwen3 4B chosen and not there: the line offers it"), what->text());
        shot(&parent, QStringLiteral("translator-options-download"));
        qunsetenv("QB_TP_MODEL_SOURCE");
    }
    if (hy && engine) {
        hy->setChecked(true);
        check(!engine->isHidden() && engine->findChild<QLabel *>(QStringLiteral("tpEngineText"))->text().contains(QLatin1String("AI engine")),
              QStringLiteral("Hy-MT3 chosen and no AI engine: its line is shown"));
        shot(&parent, QStringLiteral("translator-options"));
        const QString dir = files.filePath(QStringLiteral("engine"));
        put(dir + QStringLiteral("/lib/libwhisper.so.1"), "x");
        host.engineDirs = {dir};
        small->setChecked(true);
        hy->setChecked(true);
        check(!engine->isHidden(), QStringLiteral("... also with an engine from before 1.4, which has no llama.cpp"));
        put(dir + QStringLiteral("/lib/libllama.so.1"), "x");
        small->setChecked(true);
        hy->setChecked(true);
        check(engine->isHidden() && host.aiAsked.isEmpty() == false, QStringLiteral("... and gone when the engine is installed"));
        small->setChecked(true);
        page.apply();
        const QString first = tool.setting(QStringLiteral("model")).toString();
        hy->setChecked(true);
        page.apply();
        check(first == smallId && tool.setting(QStringLiteral("model")).toString() == hyId, QStringLiteral("OK keeps the choice"));
    }
    check(tool.licenseText().contains(QLatin1String("Credit Hy-MT3 7B")) && tool.licenseText().contains(QLatin1String("llama.cpp")),
          QStringLiteral("Help > About, AI models: Hy-MT3's maker and license, and llama.cpp"));
    tool.jobs()->shutdown(2000);
    qunsetenv("TP_TEST_CATALOG");
}

static void theDownload()
{
    section("the download");
    QTemporaryDir data, files, release;
    auto sum = [](const QByteArray &d) { return QString::fromLatin1(QCryptographicHash::hash(d, QCryptographicHash::Sha256).toHex()); };
    auto file = [&sum](const QString &name, const QByteArray &d) {
        return QJsonObject{{"name", name}, {"asset", name}, {"size", double(d.size())}, {"sha256", sum(d)}};
    };
    const QByteArray small = "a license", large(128 * 1024 * 1024, 'q'), one(300000, '1'), two(200000, '2');
    auto model = [](const QString &id, const QJsonArray &f) {
        return QJsonObject{{"id", id}, {"title", id}, {"summary", "x"}, {"kinds", QJsonArray{QStringLiteral("translator")}}, {"type", "gguf"}, {"weights", "large.gguf"},
                           {"license", "x"}, {"licenseUrl", "x"}, {"credit", "x"}, {"release", ""}, {"source", "https://example.invalid/tree"}, {"memoryMB", 10}, {"sizeMB", 1}, {"files", f}};
    };
    QJsonObject parts = file(QStringLiteral("joined.bin"), one + two), p1 = file(QStringLiteral("joined.bin.part1"), one), p2 = file(QStringLiteral("joined.bin.part2"), two);
    parts[QStringLiteral("asset")] = QString();
    parts[QStringLiteral("parts")] = QJsonArray{p1, p2};
    QJsonObject wrong = file(QStringLiteral("wrong.bin"), small);
    wrong[QStringLiteral("sha256")] = QString(64, QLatin1Char('0'));
    put(files.filePath(QStringLiteral("catalog.json")),
        QJsonDocument(QJsonObject{{"format", 2}, {"release", "models-2"},
                                  {"models", QJsonArray{model(QStringLiteral("whole"), {file(QStringLiteral("license.txt"), small), file(QStringLiteral("large.gguf"), large)}),
                                                        model(QStringLiteral("parts"), {parts}), model(QStringLiteral("wrong"), {wrong})}}})
            .toJson());
    for (const auto &f : {qMakePair(QStringLiteral("license.txt"), small), qMakePair(QStringLiteral("large.gguf"), large), qMakePair(QStringLiteral("joined.bin.part1"), one),
                          qMakePair(QStringLiteral("joined.bin.part2"), two), qMakePair(QStringLiteral("wrong.bin"), small)})
        put(release.filePath(f.first), f.second);
    qputenv("TP_TEST_CATALOG", QFile::encodeName(files.filePath(QStringLiteral("catalog.json"))));
    qputenv("QB_TP_MODEL_SOURCE", QFile::encodeName(release.path()));
    ModelStore store;
    store.setDataDir(data.path());
    bool done = false, ok = false, stopAtCheck = false;
    int ticks = 0, ticksAtCheck = -1;
    QString message;
    QObject::connect(&store, &ModelStore::finished, &store, [&](const QString &, bool o, const QString &m) { done = true; ok = o; message = m; });
    QObject::connect(&store, &ModelStore::progress, &store, [&](const QString &, qint64 d, qint64 total) {
        if (d < total)
            return;
        ticksAtCheck = ticks;
        if (stopAtCheck)
            store.cancel();
    });
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &store, [&ticks] { ++ticks; });
    timer.start(5);
    auto get = [&](const QString &id) {
        done = ok = false;
        store.download(id);
        return waitFor([&done] { return done; }, 60000);
    };
    // stopped while the large file is checked: it stays, and the next download only checks it
    stopAtCheck = true;
    bool ended = get(QStringLiteral("whole"));
    const QString large1 = store.filePath(QStringLiteral("whole"), QStringLiteral("large.gguf"));
    check(ended && !ok && message.contains(QLatin1String("goes on")) && !store.busy() && !store.isInstalled(QStringLiteral("whole"))
              && QFileInfo(large1 + QStringLiteral(".part")).size() + QFileInfo(large1).size() == large.size(),
          QStringLiteral("a stop while a large file is checked: the file stays for the next download"), message);
    stopAtCheck = false;
    QFile::rename(release.filePath(QStringLiteral("large.gguf")), release.filePath(QStringLiteral("away")));
    ended = get(QStringLiteral("whole"));
    check(ended && ok && store.isInstalled(QStringLiteral("whole")) && QFileInfo(large1).size() == large.size(), QStringLiteral("... which checks it and is ready"), message);
    QFile::rename(release.filePath(QStringLiteral("away")), release.filePath(QStringLiteral("large.gguf")));
    check(readAll(store.filePath(QStringLiteral("whole"), QStringLiteral("checked.txt"))).contains("https://example.invalid/tree"),
          QStringLiteral("the note in the model's folder names where it came from"));
    QString error;
    store.remove(QStringLiteral("whole"), &error);
    ended = get(QStringLiteral("whole"));
    check(ended && ok && ticksAtCheck >= 0 && ticks - ticksAtCheck >= 5, QStringLiteral("the window goes on working while a large file is checked"),
          QStringLiteral("%1 %2 %3").arg(message).arg(ticksAtCheck).arg(ticks));
    ended = get(QStringLiteral("parts"));
    check(ended && ok && readAll(store.filePath(QStringLiteral("parts"), QStringLiteral("joined.bin"))) == one + two, QStringLiteral("a file in parts is joined"), message);
    ended = get(QStringLiteral("wrong"));
    check(ended && !ok && !store.isInstalled(QStringLiteral("wrong")) && !QFileInfo::exists(store.filePath(QStringLiteral("wrong"), QStringLiteral("wrong.bin")))
              && !QFileInfo::exists(store.filePath(QStringLiteral("wrong"), QStringLiteral("wrong.bin.part"))),
          QStringLiteral("a file with another checksum is deleted and does not count as downloaded"), message);
    store.remove(QStringLiteral("whole"), &error);
    check(store.importFolder(QStringLiteral("whole"), release.path(), &error) && store.isInstalled(QStringLiteral("whole")),
          QStringLiteral("a model from a folder"), error);
    {
        ModelStore closing;
        closing.setDataDir(data.path() + QStringLiteral("/closing"));
        bool checking = false;
        QObject::connect(&closing, &ModelStore::progress, &closing, [&checking](const QString &, qint64 d, qint64 total) { checking = d >= total; });
        closing.download(QStringLiteral("whole"));
        waitFor([&checking] { return checking; }, 60000);
    }
    check(true, QStringLiteral("the program ends while a file is checked"));
    qunsetenv("TP_TEST_CATALOG");
    qunsetenv("QB_TP_MODEL_SOURCE");
}

static void theGermanTexts()
{
    section("the German texts");
    // every text of the sources that version 2.1 brought has its German form in the file the add-on loads
    QTranslator de;
    check(de.load(kSource + QStringLiteral("/addons/translation-proofreading/source/translations/tp_de.qm")), QStringLiteral("tp_de.qm"));
    const QList<QPair<const char *, const char *>> texts = {
        {"tp::OptionsPage", "Hy-MT3 needs the AI engine 1.4 or later."},
        {"tp::OptionsPage", "The chosen model only translates. For proofreading: %1, %2."},
        {"tp::TranslateTool", "This model needs the AI engine 1.4 or later, a part of Quillbinder: Help > Add-ons and Updates > Add-on Manager > Repair Parts puts it back."},
        {"tp::TranslateTool", "- Hy-MT3 runs in the AI engine of the program: llama.cpp and ggml (MIT)."},
        {"tp::TranslateTool", "Dictionary"},
        {"tp", "Proofreading needs Qwen3 1.7B or Qwen3 4B: the chosen model only translates. Download one of them in File > Options > Translation Helper."},
        {"tp", "American spelling: %1 \u2192 %2"},
        {"tp::LanguageEngine", "The AI engine is missing or too old for this model."},
    };
    for (const auto &t : texts)
        check(!de.translate(t.first, t.second).isEmpty(), QString::fromUtf8(t.second), de.translate(t.first, t.second));
    const QJsonArray models = QJsonDocument::fromJson(readAll(kSource + QStringLiteral("/addons/translation-proofreading/source/resources/catalog.json"))).object().value(QStringLiteral("models")).toArray();
    for (const QJsonValue &v : models)
        check(!de.translate("tp::Catalog", v.toObject().value(QStringLiteral("summary")).toString().toUtf8().constData()).isEmpty(),
              QStringLiteral("the line of the list: ") + v.toObject().value(QStringLiteral("id")).toString());

    // the page as a German reader sees it, with the real list, on a computer that has a Qwen3 model from before
    QTemporaryDir data;
    FakeHost host(QString(), data.path());
    host.version = 160;
    LockingEngine nothing;
    TranslateTool tool;
    tool.setHost(&host);
    tool.setEngineForTest(&nothing);
    install(&tool, QStringLiteral("qwen3-1.7b"));
    qputenv("TP_TEST_MEMINFO_MB", "16000,14000");
    QCoreApplication::installTranslator(&de);
    QWidget parent;
    OptionsPage page(&tool, &parent);
    QWidget *w = page.widget();
    parent.resize(760, 1000);
    w->setParent(&parent);
    w->resize(740, 980);
    parent.show();
    QTest::qWait(50);
    QStringList english;
    for (const QJsonValue &v : models)
        for (const QLabel *l : w->findChildren<QLabel *>())
            if (l->text().contains(v.toObject().value(QStringLiteral("summary")).toString().left(40)))
                english << l->text();
    auto *hy = w->findChild<QRadioButton *>(QStringLiteral("tpChoose:hy-mt3-7b"));
    check(hy && hy->isChecked() && english.isEmpty(), QStringLiteral("the German page: Hy-MT3 7B is chosen, no model is described in English"), english.join(QLatin1Char('|')));
    shot(&parent, QStringLiteral("translator-options-de"));
    QCoreApplication::removeTranslator(&de);
    qunsetenv("TP_TEST_MEMINFO_MB");
}

static void theRealModel()
{
    const QString lib = qEnvironmentVariable("QB_TRANSLATOR_REAL_LIB"), file = qEnvironmentVariable("QB_TRANSLATOR_REAL_MODEL");
    if (lib.isEmpty() || file.isEmpty()) {
        std::printf("INFO  the real model is not tried (QB_TRANSLATOR_REAL_LIB, QB_TRANSLATOR_REAL_MODEL)\n");
        return;
    }
    section("the real model");
    QLibrary real(lib);
    auto get = real.load() ? reinterpret_cast<qbai_get_api_fn>(real.resolve("qbai_get_api")) : nullptr;
    const qbai_api *api = get ? get(4) : nullptr;
    check(api, QStringLiteral("the real engine has version 4"), real.errorString());
    if (!api)
        return;
    LanguageEngine e([api](QString *) { return api; });
    ModelFiles f = fakeModel(QFileInfo(file).absolutePath());
    f.weights = QFileInfo(file).fileName();
    QString error;
    check(e.load(QStringLiteral("main"), f, qMax(1, QThread::idealThreadCount() - 1), &error), QStringLiteral("Hy-MT3 loads"), error);
    Request r;
    r.taskChoice = QStringLiteral("translate");
    r.engine = &e;
    r.model = f;
    r.model.prompt = QStringLiteral("hy-mt");
    struct Case {
        const char *to, *before, *text, *right, *wrong;   // patterns: the answer has `right` and not `wrong`
    };
    const Case cases[] = {
        {"en", "", "Wie kann es dir so egal sein?", "not care|care so little|indifferent|n't care", "matter to you so much|mean so much"},
        {"en", "", "Das ist mir wurst.", "don't care|do not care|couldn't care|all the same|don't mind|doesn't matter|don't give", "sausage"},
        {"en", "", "Er hat sie im Stich gelassen.", "let her down|abandoned|left her|deserted|let them down|in the lurch", "stitch|stab"},
        {"en", "Die Lampe auf dem Tisch war alt.", "Sie flackerte die ganze Nacht.", "\\bit\\b", "\\bshe\\b"},
        {"en", "Anna stand am Fenster.", "Sie weinte.", "\\bshe\\b", "\\bit\\b"},
        {"en", "Die Tür zum Dachboden klemmte, wie immer.", "Er trat dagegen, bis sie nachgab.", "kicked.*\\bit\\b", "argued|\\bshe\\b"},
        {"en", "", "lief", "ran|walked|went", "love"},
        {"de", "Emma put the letter on the table.", "It had been written in a hurry.", "\\bEr\\b", "\\bEs\\b"},
    };
    for (const Case &c : cases) {
        r.to = QString::fromUtf8(c.to);
        r.from = r.to == QLatin1String("en") ? QStringLiteral("de") : QStringLiteral("en");
        r.text = QString::fromUtf8(c.text);
        r.around.before = QString::fromUtf8(c.before);
        const Outcome out = runRequest(r, CancelFlag(), nullptr);
        const QString got = out.single ? out.main : out.units.isEmpty() ? QString() : out.units.first().raw;
        const QRegularExpression right(QString::fromUtf8(c.right), QRegularExpression::CaseInsensitiveOption),
            wrong(QString::fromUtf8(c.wrong), r.to == QLatin1String("en") ? QRegularExpression::CaseInsensitiveOption : QRegularExpression::NoPatternOption);
        check(right.match(QString(got).replace(QChar(0x2019), QLatin1Char('\''))).hasMatch() && !wrong.match(got).hasMatch(),
              r.text + QStringLiteral(" -> ") + got + QStringLiteral(" (%1 s)").arg(out.seconds, 0, 'f', 1), out.error);
    }
}

int main(int argc, char **argv)
{
    qputenv("LC_ALL", "C.UTF-8");
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    qputenv("QB_LANGUAGE", "en");
    QLibrary fake(kBuild + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI ""));
    g_fake = &fake;
    auto get = fake.load() ? reinterpret_cast<qbai_get_api_fn>(fake.resolve("qbai_get_api")) : nullptr;
    const qbai_api *api = get ? get(4) : nullptr;
    check(api && api->answer, QStringLiteral("the stand-in for the AI engine"), fake.errorString());
    // (git gives the two folders different line ends on Windows)
    const auto header = [](const QString &path) { return readAll(kSource + path).replace("\r\n", "\n"); };
    const QString copies = QStringLiteral("/addons/translation-proofreading/source/third_party/quillbinder/");
    const QByteArray ai = header(QStringLiteral("/src/tools/QbAi.h")), tools = header(QStringLiteral("/src/tools/ToolApi.h"));
    check(!ai.isEmpty() && !tools.isEmpty() && ai == header(copies + QStringLiteral("QbAi.h")) && tools == header(copies + QStringLiteral("ToolApi.h")),
          QStringLiteral("the add-on's copies of the program's two interface headers are the program's own"));
    if (api) {
        theCatalog();
        whatTheModelIsAsked();
        theEngine(api);
        thePanel(api);
        theDownload();
        theGermanTexts();
        theRealModel();
    }
    std::printf("%d failure(s)\n", failures);
    return failures;
}
