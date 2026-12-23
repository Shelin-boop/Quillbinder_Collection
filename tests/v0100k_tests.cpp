// 0.100.0 (item 148): the Translation Helper 2.0 as the program's tree holds it. The add-on has suites of its own (its ctest: the job
// queue, the registry path of item 144, the four panes, the buttons, the single word, Translate back, Into Editor, the window, the
// update from 1.6); this suite checks what the tree around it must say: both manifests, the catalog without the removed models,
// the add-on's check programs, the engine's locking, the documents, the run lines, and that no text of a person is in its sources.
// (no window: ./qb_v0100k_tests)
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static QString src;
static QString read(const QString &rel)
{
    QFile f(src + QLatin1Char('/') + rel);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    src = QStringLiteral(QB_TEST_SOURCE_DIR);
    const QString add = QStringLiteral("addons/translation-proofreading");
    const QString tp = add + QStringLiteral("/source");

    // the manifests
    const QJsonObject m1 = QJsonDocument::fromJson(read(add + QStringLiteral("/manifest.json")).toUtf8()).object();
    const QJsonObject m2 = QJsonDocument::fromJson(read(tp + QStringLiteral("/packaging/manifest.json")).toUtf8()).object();
    check(m1.value(QStringLiteral("id")).toString() == QLatin1String("translation-proofreading") && m1 == m2,
          QStringLiteral("the add-on's two manifests are the same and keep the id"));
    check(m1.value(QStringLiteral("version")).toString() == QLatin1String("2.1"), QStringLiteral("the add-on is version 2.1"));
    check(read(tp + QStringLiteral("/CMakeLists.txt")).contains(QStringLiteral("set(TP_VERSION \"2.1\"")),
          QStringLiteral("the add-on's CMake names version 2.1"));
    const QString desc = m1.value(QStringLiteral("description")).toString();
    check(desc.startsWith(QStringLiteral("This tool gives suggestions only.")) && desc.contains(QStringLiteral("four panes"))
              && !desc.contains(QStringLiteral("OPUS")) && !desc.contains(QStringLiteral("CoEdIT")) && !desc.contains(QStringLiteral("Swap")),
          QStringLiteral("the description says suggestions only, names the panes and none of the removed parts"));
    check(m1.value(QStringLiteral("whatsNew")).toArray().size() >= 4, QStringLiteral("the manifest has what is new"));

    // the catalog
    const QJsonArray models = QJsonDocument::fromJson(read(tp + QStringLiteral("/resources/catalog.json")).toUtf8())
                                  .object().value(QStringLiteral("models")).toArray();
    QStringList ids;
    for (const QJsonValue &v : models)
        ids << v.toObject().value(QStringLiteral("id")).toString();
    check(ids.contains(QStringLiteral("qwen3-1.7b")) && ids.contains(QStringLiteral("qwen3-4b")) && ids.contains(QStringLiteral("hy-mt3-7b"))
              && ids.contains(QStringLiteral("hy-mt3-7b-small")),
          QStringLiteral("the catalog has Qwen3 1.7B and 4B, and Hy-MT3 7B in two sizes (2.1)"));
    bool noOld = true;
    int dictionaries = 0;
    for (const QString &id : ids) {
        if (id.startsWith(QLatin1String("opus-mt")) || id.startsWith(QLatin1String("coedit")))
            noOld = false;
        if (id.startsWith(QLatin1String("wiktionary-")))
            ++dictionaries;
    }
    check(noOld && ids.size() == 4 + dictionaries && dictionaries == 1 && ids.contains(QStringLiteral("wiktionary-de")),
          QStringLiteral("OPUS-MT and CoEdIT are out of the catalog; the German dictionary stays (0.108.0: English and German)"));
    bool qwenOk = true;
    for (const QJsonValue &v : models) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("id")).toString().startsWith(QLatin1String("qwen3")))
            qwenOk = qwenOk && o.value(QStringLiteral("kinds")).toArray().contains(QStringLiteral("corrector"))
                     && o.value(QStringLiteral("kinds")).toArray().contains(QStringLiteral("translator"))
                     && !o.value(QStringLiteral("licenseUrl")).toString().isEmpty();
    }
    check(qwenOk, QStringLiteral("each Qwen3 model translates and proofreads and has its license address"));

    // the add-on's check programs
    for (const char *f : {"helper_tests.cpp", "real_tests.cpp", "LockingEngine.h", "FakeHost.h", "logic_tests.cpp", "plugin_tests.cpp"})
        check(QFile::exists(src + QLatin1Char('/') + tp + QStringLiteral("/tests/") + QLatin1String(f)),
              QStringLiteral("the add-on has tests/%1").arg(QLatin1String(f)));
    for (const char *f : {"ui_tests.cpp", "word_tests.cpp", "lang_tests.cpp"})
        check(!QFile::exists(src + QLatin1Char('/') + tp + QStringLiteral("/tests/") + QLatin1String(f)),
              QStringLiteral("the old check program %1 is gone").arg(QLatin1String(f)));
    const QString helper = read(tp + QStringLiteral("/tests/helper_tests.cpp"));
    for (const char *slot : {"deadlockRegistryPath", "cancelWhileTheModelLoads", "aSettingChangedWhileTheModelLoadsReplacesTheJob",
                             "sentencesAfterWordsThroughTheRegistry", "fourPanesInTheInspector", "ctrlWheelZoomsThePaneUnderThePointer",
                             "settingsPaneHasTheRequiredControlsAndNoOthers", "translateBackReplacesTheInputAndUndoBringsItBack",
                             "intoEditorReplacesASelectionInOneStep", "aSingleEnglishWordHasItsClassesSimilarAndRelatedWords",
                             "aDoubleClickShowsTheDictionaryDescription", "theSeparateWindowRoundTrip",
                             "theUpdateFrom16MovesTheSettingsAndOffersTheOldModelsForRemoval"})
        check(helper.contains(QStringLiteral("void %1()").arg(QLatin1String(slot))), QStringLiteral("the add-on's checks have %1").arg(QLatin1String(slot)));

    // the engine's locking (item 144)
    const QString engine = read(tp + QStringLiteral("/src/engine/Engine.cpp"));
    check(engine.contains(QStringLiteral("QMutex work")) && engine.contains(QStringLiteral("QMutexLocker lock(&model->work)")) ,
          QStringLiteral("the engine's runs lock the model's own mutex, not the table's"));
    const QString tool = read(tp + QStringLiteral("/src/TranslateTool.cpp"));
    const int useAt = tool.indexOf(QStringLiteral("    void use(const QString &slot)"));
    check(useAt > 0 && !tool.mid(useAt, 700).contains(QStringLiteral("m_raw->loaded(")),
          QStringLiteral("the registry wrapper's use() (called inside a run) never asks the raw engine what is loaded"));
    check(read(tp + QStringLiteral("/src/TranslateTool.h")).contains(QStringLiteral("licenseText()")),
          QStringLiteral("the licenses are one text for Help > About"));

    // the documents and the run lines
    check(read(QStringLiteral("docs/manual.md")).contains(QStringLiteral("(version 2.1;")), QStringLiteral("the manual describes version 2.1"));
    check(read(QStringLiteral("docs/CHANGES.md")).contains(QStringLiteral("**Translation Helper 2.0 (item 148;")),
          QStringLiteral("the changes name Translation Helper 2.0"));
    check(read(QStringLiteral("WINDOWS_RC10_INTEGRATION.md")).contains(QStringLiteral("## v0100k")), QStringLiteral("the test note names v0100k"));
    check(read(QStringLiteral("packaging/windows/win-tests.sh")).contains(QStringLiteral(" qb_v0100k_tests ")), QStringLiteral("Windows runs v0100k"));
    check(read(QStringLiteral("tests/check-counts.txt")).contains(QRegularExpression(QStringLiteral("^v0100k \\d+\r?$"), QRegularExpression::MultilineOption)),
          QStringLiteral("check-counts.txt has v0100k"));

    // nothing of a person in the sources of the add-on
    int bad = 0;
    QString where;
    const QRegularExpression forbidden(QStringLiteral("claude\\.ai|Claude-Session|/home/|@[a-z0-9-]+\\.(com|org|net)\\b"));
    QDirIterator it(src + QLatin1Char('/') + tp, {QStringLiteral("*.cpp"), QStringLiteral("*.h"), QStringLiteral("*.json"), QStringLiteral("*.py"),
                                                QStringLiteral("*.txt")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (path.contains(QStringLiteral("/third_party/")) || path.contains(QStringLiteral("LICENSE")) || path.endsWith(QStringLiteral("en-related.tsv")))
            continue;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QString text = QString::fromUtf8(f.readAll());
        const QRegularExpressionMatch mt = forbidden.match(text);
        if (mt.hasMatch()) {
            ++bad;
            where += path + QLatin1Char(' ') + mt.captured(0) + QLatin1Char(';');
        }
    }
    check(bad == 0, QStringLiteral("no address, path or session text in the add-on's sources"), where);

    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
