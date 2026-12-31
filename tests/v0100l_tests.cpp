// Scripted run for 0.100.0, item 143: less text on the settings pages, the details in Help > About. Every page of File > Options
// (and the sections of the writing tools) has no paragraph longer than one short line besides the AI note; the AI pages (General >
// AI Models, Read Aloud, Handwriting, Speech Transcription) keep the AI note and/or a "Details..." link that opens Help > About at the
// tab "AI models" at the part of its function; that tab lists every model of the catalog with its license and Translation
// Helper's licenses; the moved texts keep their German translation.
// Needs <build>/tool-plugins (Speech Transcription) and <build>/tests/fake-ai-engine.
//
//   xvfb-run -a ./qb_v0100l_tests /tmp/shots
#include "engine_names.h"
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/AiCatalog.h"
#include "core/BinderModel.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/Addons.h"
#include "tools/ToolApi.h"
#include "ui/AboutDialog.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QTranslator>
#include <cstdio>

using namespace qb;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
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
static QString readAll(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
static QString outDir;
static void shot(QWidget *w, const QString &name)
{
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}

constexpr int kShortLine = 100;

static QString plain(const QString &text, bool rich)
{
    return rich ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
}

// the lines of the page's texts that are longer than one short line (the AI note is one short line itself)
static QStringList longLines(QWidget *root)
{
    QStringList out;
    auto look = [&](const QString &text, const QString &where) {
        for (const QString &line : text.split(QLatin1Char('\n')))
            if (line.simplified().size() > kShortLine)
                out << where + QStringLiteral(": ") + line.simplified().left(70) + QStringLiteral("... (") + QString::number(line.simplified().size()) + QLatin1Char(')');
    };
    for (QLabel *l : root->findChildren<QLabel *>()) {
        if (l->isHidden() || l->objectName() == QLatin1String("aiNote"))
            continue;
        if (l->pixmap().isNull() == false && l->text().isEmpty())
            continue;
        look(plain(l->text(), l->textFormat() == Qt::RichText || (l->textFormat() == Qt::AutoText && Qt::mightBeRichText(l->text()))),
             l->objectName().isEmpty() ? QStringLiteral("label") : l->objectName());
    }
    for (QAbstractButton *b : root->findChildren<QAbstractButton *>())
        if (!b->isHidden() && (qobject_cast<QCheckBox *>(b) || qobject_cast<QRadioButton *>(b)))
            look(b->text(), b->objectName().isEmpty() ? QStringLiteral("choice") : b->objectName());
    return out;
}

static QString pageName(OptionsDialog &dlg, int section, const QString &page)
{
    return QString::number(section) + QLatin1Char('/') + (page.isEmpty() ? QStringLiteral("-") : page) + QLatin1Char(' ') + QLatin1String(dlg.metaObject()->className());
}

// the part's heading in the tab "AI models" (English: the test runs in the C locale)
static QString headingOf(const QString &part)
{
    if (part == aboutdialog::partGeneral())
        return QStringLiteral("All AI functions");
    if (part == aboutdialog::partReadAloud())
        return QStringLiteral("Read Aloud");
    if (part == aboutdialog::partSpeech())
        return QStringLiteral("Speech Transcription");
    if (part == aboutdialog::partHandwriting())
        return QStringLiteral("Handwriting");
    return QStringLiteral("Translation Helper");
}

// clicks a "Details..." link and looks at the window it opens: the About window, the tab "AI models", scrolled to the part
static QString clickDetails(QPushButton *link, const QString &part)
{
    QString why = QStringLiteral("About not opened");
    QTimer::singleShot(500, link, [&] {
        QWidget *box = QApplication::activeModalWidget();
        if (!box)
            return;
        why.clear();
        auto *tabs = box->findChild<QTabWidget *>(QLatin1String(aboutdialog::tabsName()));
        auto *ai = box->findChild<QTextBrowser *>(QLatin1String(aboutdialog::aiTextName()));
        if (box->objectName() != QLatin1String(aboutdialog::boxName()) || !tabs || !ai) {
            why = QStringLiteral("not the About window");
            box->close();
            return;
        }
        if (tabs->currentWidget() != ai)
            why += QStringLiteral("the tab AI models is not shown; ");
        // the heading of the part
        QTextBlock block = ai->document()->begin();
        double top = -1;
        for (; block.isValid(); block = block.next())
            if (block.text() == headingOf(part)) {
                top = ai->document()->documentLayout()->blockBoundingRect(block).top();
                break;
            }
        const int at = ai->verticalScrollBar()->value();
        if (top < 0)
            why += QStringLiteral("no heading ") + headingOf(part) + QStringLiteral("; ");
        else if (!(qAbs(at - top) < 12 || at >= ai->verticalScrollBar()->maximum() - 2))
            why += QStringLiteral("scrolled to %1, the part starts at %2; ").arg(at).arg(top);
        shot(box, QStringLiteral("about-ai-") + part);
        box->close();
    });
    link->click();
    settle(100);
    return why;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    const QString buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    qputenv("QB_AI_ENGINE_LIB", (buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "")).toUtf8());
    qputenv("QB_PLUGIN_PATH", (buildDir + QStringLiteral("/tool-plugins")).toUtf8());
    // a program in a long folder (the release machine's build is in one): the commands the pages show must stay short
    qputenv("APPIMAGE", QByteArray("/tmp/") + QByteArray(90, 'x') + QByteArray("/Quillbinder-0.100.0-beta-x86_64.AppImage"));
    qputenv("QB_SPEECH_DIR", (buildDir + QStringLiteral("/tool-plugins/speech")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100lTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100lTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.save();
    theme::apply();
    // (Android 0.106.0, item 340) on the tablet Speech Transcription is a part that comes as a package (the app installs it from its
    // assets at a version's first start, with its engine in the part's folder): the suites' app installs this build's package of it
    // (packaging/android/android-addons.sh), as the app would; the engine is then the part's own
    {
        qunsetenv("QB_SPEECH_DIR");
        QStringList log;
        QString err;
        bool restart = false;
        check(addons::install(buildDir + QStringLiteral("/addons-dist/speech-transcription.qbpkg"), &log, &err, &restart),
              QStringLiteral("Android: the part Speech Transcription installs from its package"), err);
    }
    compile::PluginManager::instance().load();
    bool haveSpeech = false, haveTranslation = false;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools()) {
        haveSpeech |= t->id() == QLatin1String("speech-transcription");
        haveTranslation |= t->id() == QLatin1String("translation-proofreading");
    }
    check(haveSpeech, QStringLiteral("(the writing tool Speech Transcription is loaded)"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));

    QTemporaryDir work;
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;
    QString err;
    auto proj = templates::createProject(blank, work.path(), QStringLiteral("Pages"), &err);
    check(bool(proj), QStringLiteral("(project made)"));
    if (!proj)
        return 1;
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.move(0, 0);
    w.resize(1400, 860);
    w.show();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    toolhost::host().attachTools();
    settle(400);

    // ================================================================ no long text on any page of File > Options
    QMap<QString, QPushButton *> detailsOnPages;   // part -> the link, from the page that has it
    QMap<QString, QString> detailsPage;
    {
        OptionsDialog dlg(&w);
        dlg.resize(1000, 760);
        dlg.show();
        settle(300);
        QStringList offenders, seen;
        int pages = 0;
        auto visit = [&](const QString &name) {
            settle(120);
            ++pages;
            const QStringList bad = longLines(&dlg);
            for (const QString &b : bad)
                if (!seen.contains(b)) {
                    seen << b;
                    offenders << name + QStringLiteral(" > ") + b;
                }
            for (QPushButton *b : dlg.findChildren<QPushButton *>(QStringLiteral("detailsLink")))
                if (b->isVisibleTo(&dlg) && !detailsOnPages.contains(b->property("aboutPart").toString())) {
                    detailsOnPages.insert(b->property("aboutPart").toString(), b);
                    detailsPage.insert(b->property("aboutPart").toString(), name);
                }
        };
        for (int s = 0; s < OptionsDialog::SectionCount; ++s) {
            dlg.showSection(s);
            visit(QString::number(s));
            for (const QString &p : dlg.pageNames(s)) {
                dlg.showSection(s, p);
                visit(QString::number(s) + QLatin1Char('/') + p);
                if (s == OptionsDialog::SReadAloud && p == QLatin1String("Voice"))
                    shot(&dlg, QStringLiteral("options-read-aloud"));
                if (s == OptionsDialog::SGeneral && p == QLatin1String("AI Models"))
                    shot(&dlg, QStringLiteral("options-ai-models"));
                if (s == OptionsDialog::SGeneral && p == QLatin1String("Handwriting"))
                    shot(&dlg, QStringLiteral("options-handwriting"));
            }
        }
        for (const QString &id : dlg.toolSections()) {
            dlg.showToolSection(id);
            visit(QStringLiteral("tool ") + id);
            shot(&dlg, QStringLiteral("options-tool-") + id);
        }
        check(pages >= 20, QStringLiteral("the run visited the pages of every section (%1)").arg(pages));
        check(offenders.isEmpty(), QStringLiteral("no page of File > Options has a paragraph longer than %1 characters besides the AI note").arg(kShortLine),
              offenders.join(QLatin1String("\n      ")));
        // the AI pages: the note, and the link where text was left out
        QLabel *raNote = nullptr;
        dlg.showSection(OptionsDialog::SReadAloud, QStringLiteral("Voice"));
        settle(100);
        for (QLabel *l : dlg.findChildren<QLabel *>(QStringLiteral("aiNote")))
            if (l->isVisibleTo(&dlg))
                raNote = l;
        check(raNote && raNote->text() == QLatin1String("Made by an AI model on this computer."),
              QStringLiteral("Read Aloud: the page keeps the AI note, one line"), raNote ? raNote->text() : QString());
        QStringList noteWhere;
        for (QLabel *l : dlg.findChildren<QLabel *>(QStringLiteral("aiNote")))
            noteWhere << l->text();
        check(!haveSpeech || noteWhere.size() >= 2, QStringLiteral("Speech Transcription has the AI note too (%1 notes in the window)").arg(noteWhere.size()));
        for (const QString &part : {aboutdialog::partGeneral(), aboutdialog::partReadAloud(), aboutdialog::partHandwriting()})
            check(detailsOnPages.contains(part), QStringLiteral("a \"Details...\" link for the part \"%1\" is on its page (%2)").arg(part, detailsPage.value(part)));
        if (haveSpeech)
            check(detailsOnPages.contains(aboutdialog::partSpeech()), QStringLiteral("a \"Details...\" link for the part \"speech\" is on the page of Speech Transcription"));
        // every link opens About at the tab AI models at its part
        for (auto it = detailsOnPages.cbegin(); it != detailsOnPages.cend(); ++it) {
            // (the page that has the link is shown first: a link on a page that is not shown cannot be clicked by a writer)
            const QString where = detailsPage.value(it.key());
            const QStringList path = where.split(QLatin1Char('/'));
            if (where.startsWith(QLatin1String("tool ")))
                dlg.showToolSection(where.mid(5));
            else if (path.size() == 2)
                dlg.showSection(path[0].toInt(), path[1]);
            else
                dlg.showSection(path[0].toInt());
            settle(100);
            const QString why = clickDetails(it.value(), it.key());
            check(why.isEmpty(), QStringLiteral("the link of the part \"%1\" opens Help > About at the tab AI models at that part").arg(it.key()), why);
        }
    }

    // ================================================================ Help > About: the tab AI models
    {
        const QString html = aboutdialog::aiModelsHtml();
        QStringList missing;
        int models = 0;
        for (const ai::CatalogModel &m : ai::Catalog::builtIn().models) {
            ++models;
            if (!html.contains(m.title.toHtmlEscaped()) || !html.contains(m.license.toHtmlEscaped())
                || (!m.licenseUrl.isEmpty() && !html.contains(m.licenseUrl.toHtmlEscaped())) || !html.contains(m.credit.toHtmlEscaped()))
                missing << m.id;
        }
        // (0.108.0, the Android line since 0.109.0: the catalog has the models of English and German, 13)
        check(models >= 12 && missing.isEmpty(), QStringLiteral("the tab AI models lists every model of the catalog (%1) with title, maker and license").arg(models),
              missing.join(QLatin1String(", ")));
        for (const QString &part : {aboutdialog::partGeneral(), aboutdialog::partReadAloud(), aboutdialog::partSpeech(),
                                    aboutdialog::partHandwriting(), aboutdialog::partTranslation()})
            check(html.contains(QStringLiteral("<a name=\"%1\">").arg(part)), QStringLiteral("... the part \"%1\" has its anchor").arg(part));
        if (haveTranslation)
            check(html.contains(QLatin1String("CTranslate2")) && html.contains(QLatin1String("Wiktionary")),
                  QStringLiteral("... Translation Helper's licenses are in the part \"translation\""));
        else
            check(html.contains(QLatin1String("Translation Helper is switched off or missing")),
                  QStringLiteral("... without the add-on the part \"translation\" says that it is not there"));
        // the code of the licenses of Translation Helper is the add-on's one text, found through its own interface
        const QString tp = QStringLiteral(QB_TEST_SOURCE_DIR "/addons/translation-proofreading/source/src/");
        check(readAll(tp + QStringLiteral("TranslateTool.h")).contains(QLatin1String("qb::tools::ToolLicenses"))
                  && readAll(tp + QStringLiteral("TranslateTool.h")).contains(QLatin1String("QString licenseText() const override")),
              QStringLiteral("Translation Helper gives its licenses through the interface ToolLicenses (one text)"));
        // the tab and the window as the menu opens them
        QAction *about = w.findChild<QAction *>(QStringLiteral("about"));
        QString why = QStringLiteral("not opened");
        QTimer::singleShot(400, &w, [&] {
            QWidget *box = QApplication::activeModalWidget();
            if (!box)
                return;
            why.clear();
            auto *tabs = box->findChild<QTabWidget *>(QLatin1String(aboutdialog::tabsName()));
            if (!tabs || tabs->count() != 2 || tabs->tabText(0) != QLatin1String("About") || tabs->tabText(1) != QLatin1String("AI models"))
                why += QStringLiteral("tabs wrong; ");
            if (tabs && tabs->currentIndex() != 0)
                why += QStringLiteral("About does not open on its first tab; ");
            if (!box->findChild<QPushButton *>(QStringLiteral("aboutLicenses")))
                why += QStringLiteral("no Third-Party Licenses button; ");
            if (!box->findChild<QTextBrowser *>(QStringLiteral("aboutText")))
                why += QStringLiteral("no About text; ");
            shot(box, QStringLiteral("about"));
            box->close();
        });
        about->trigger();
        settle(100);
        check(why.isEmpty(), QStringLiteral("Help > About has the tabs About and AI models, and still the Third-Party Licenses button"), why);
    }

    // ================================================================ the moved texts keep their German translation
    {
        QTranslator de;
        const bool loaded = de.load(QStringLiteral(QB_TEST_SOURCE_DIR "/translations/quillbinder_de.qm"));
        QCoreApplication::installTranslator(&de);
        const QString html = aboutdialog::aiModelsHtml();
        const QStringList moved = {
            QCoreApplication::translate("qb::OptionsDialog", "One setting for every AI function. The default is three quarters of the cores (rounded "
                                                             "down); a computer with 6 cores or fewer keeps one core free. The AI's work runs at a "
                                                             "low priority."),
            QCoreApplication::translate("qb::handwriting::HandwritingPage",
                                        "Only lines you corrected are kept: the picture of the ink and the corrected text. They stay on this "
                                        "device and are never sent anywhere. While an encrypted project is open, nothing is kept (the files "
                                        "would be plain)."),
            QCoreApplication::translate("SpeechOptions", "The model is downloaded once, when you choose it (from whisper.cpp's model files on Hugging "
                                                         "Face); after that nothing leaves this computer. A model file of your own can be used "
                                                         "instead: File > Options > General > AI Models > Transcription Model."),
            QCoreApplication::translate("qb::readaloud::ReadAloudPage",
                                        "Read Aloud reads the marked text (or from the cursor to the end) with a speech model on this computer. "
                                        "Its models and voices are downloaded only when you choose them. The sound is only played, never saved.")};
        bool english = false;
        for (const QString &m : moved)
            english |= m.startsWith(QLatin1String("One setting")) || m.startsWith(QLatin1String("Only lines")) || m.startsWith(QLatin1String("The model is")) || m.startsWith(QLatin1String("Read Aloud reads"));
        check(loaded && !english, QStringLiteral("the moved explanations keep their German translation (the context of each stays)"));
        bool allIn = true;
        for (const QString &m : moved)
            allIn &= html.contains(m.toHtmlEscaped());
        check(allIn && html.contains(QStringLiteral("Lizenz:")) && html.contains(QStringLiteral("Alle KI-Funktionen")),
              QStringLiteral("the tab AI models is in German with the translated texts and its own new lines"));
        check(QCoreApplication::translate("qb::aboutdialog", "Made by an AI model on this computer.") != QLatin1String("Made by an AI model on this computer.")
                  && QCoreApplication::translate("SpeechOptions", "Made by an AI model on this computer.") != QLatin1String("Made by an AI model on this computer."),
              QStringLiteral("the AI note has a German translation (program and Speech Transcription)"));
        QCoreApplication::removeTranslator(&de);
    }

    w.close();
    delete wp;
    settle(100);
    std::printf("\n%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
