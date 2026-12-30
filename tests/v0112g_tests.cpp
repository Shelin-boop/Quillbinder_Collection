// SPDX-License-Identifier: GPL-3.0-or-later
// Help > NAS Server and Encryption Guide (0.112.0; xvfb-run -a ./qb_v0112g_tests /tmp/shots; exit code = number of failed checks):
//   - the guide in English and German: the same chapters, the same links, no text of a template left
//   - every button and menu it names is there under this name, in the program and on the server's page, in both languages
//   - the files it hands out are those of the server; the ports it names are the server's
//   - in the program, in each language: it opens from the menu, lists its chapters, can be searched; its buttons copy and save the files
#include "qbtest_child.h"
#include "AppInfo.h"
#include "ui/AppSettings.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/ManualWindow.h"
#include "ui/NasGuide.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QXmlStreamReader>
#include <cstdio>

using namespace qb;

static int failures = 0;
static QString outDir;
static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR);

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

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QTest::qWait(10);
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QString guide(const QString &code)
{
    return QString::fromUtf8(readAll(kSource + (code == QLatin1String("de") ? QStringLiteral("/docs/i18n/de/nas-guide.md") : QStringLiteral("/docs/nas-guide.md"))));
}

static QString menuText(QString t)
{
    t = t.section(QLatin1Char('\t'), 0, 0);
    t.remove(QLatin1Char('&'));
    t.remove(QChar(0x2026));
    t.remove(QLatin1String("..."));
    return t.trimmed();
}

// ------------------------------------------------------------------ the texts as files

// English text -> its German ones, of a .ts file
static QHash<QString, QStringList> translations(const QString &file)
{
    QHash<QString, QStringList> out;
    QXmlStreamReader x(readAll(file));
    QString source;
    while (!x.atEnd())
        if (x.readNext() == QXmlStreamReader::StartElement) {
            if (x.name() == QLatin1String("source"))
                source = x.readElementText();
            else if (x.name() == QLatin1String("translation"))
                out[menuText(source)] << menuText(x.readElementText(QXmlStreamReader::IncludeChildElements));
        }
    return out;
}

static QStringList links(const QString &md)
{
    QStringList out;
    static const QRegularExpression re(QStringLiteral("\\]\\(([^)]+)\\)"));
    for (auto it = re.globalMatch(md); it.hasNext();)
        out << it.next().captured(1);
    return out;
}

static void texts()
{
    std::printf("== the guide as a text\n");
    const QString en = guide(QStringLiteral("en")), de = guide(QStringLiteral("de"));
    const auto shape = [](const QString &md) {
        QStringList out;
        for (const QString &l : md.split(QLatin1Char('\n')))
            if (l.startsWith(QLatin1Char('#')))
                out << l.section(QLatin1Char(' '), 0, 0) + QLatin1Char(' ') + QRegularExpression(QStringLiteral("^#+ ([0-9.]*)")).match(l).captured(1);
        return out;
    };
    check(shape(en).size() > 35 && shape(en) == shape(de), QStringLiteral("English and German have the same %1 headings, with the same numbers").arg(shape(en).size()),
          shape(de).join(QLatin1Char('|')));
    check(links(en) == links(de) && links(en).contains(QStringLiteral("qb-copy:compose")) && links(en).contains(QStringLiteral("qb-save:compose"))
              && links(en).contains(QStringLiteral("qb-copy:sketch")) && links(en).contains(QStringLiteral("qb-save:sketch")),
          QStringLiteral("... and the same links, with those that copy and save the two files"), links(de).join(QLatin1Char(' ')));
    const auto count = [](const QString &md, const char *re) {
        int n = 0;
        for (auto it = QRegularExpression(QLatin1String(re), QRegularExpression::MultilineOption).globalMatch(md); it.hasNext(); it.next())
            ++n;
        return n;
    };
    check(count(en, "^\\|") == count(de, "^\\|") && count(en, "^[0-9]+\\. ") == count(de, "^[0-9]+\\. ") && count(en, "^- ") == count(de, "^- "),
          QStringLiteral("... the same steps, points, and rows of tables"));
    for (const QString &t : {en, de})
        check(!t.contains(QChar(0x2026)) && !t.contains(QChar(0x2014)) && !t.contains(QLatin1String("Scrivenings")), QStringLiteral("... no dash and no sign that this project's texts do not use"));

    // the buttons and fields: the English words with their German ones as the program and the server's page have them
    const QHash<QString, QStringList> app = translations(kSource + QStringLiteral("/translations/quillbinder_de.ts")), server = translations(kSource + QStringLiteral("/nas-server/translations/server_de.ts"));
    const auto named = [](const QString &md, const QString &word) {
        return md.contains(QLatin1String("**") + word + QLatin1String("**")) || md.contains(QLatin1String("**") + word + QLatin1String("...**"));
    };
    const auto pairs = [&](const QStringList &words, const QHash<QString, QStringList> &ts, const QString &where) {
        QStringList wrong;
        for (const QString &w : words) {
            bool german = false;
            for (const QString &g : ts.value(w))
                german = german || named(de, g);
            if (!named(en, w) || !german)
                wrong << w + QStringLiteral(" (") + ts.value(w).join(QStringLiteral(", ")) + QLatin1Char(')');
        }
        check(wrong.isEmpty(), QStringLiteral("the %1 names of buttons and fields %2 are the real ones, in both languages").arg(words.size()).arg(where), wrong.join(QStringLiteral("; ")));
    };
    pairs({"Turn on Live Sync", "Pair a Device", "Pair With Selected Device", "Connect by Address", "Codes Match", "Put on the Server", "Join a Project", "Join", "Hosted Projects",
           "Stop Sharing", "Leave", "Access", "None", "Everything sent", "Up to date", "Start Now", "Remove", "Allow", "Encrypted project", "Encrypted backups", "I Have the Words on Paper", "Test the Words",
           "Type the Six Words", "Access to Projects", "Change Over", "Delete the Old Version", "It may let in others"},
          app, QStringLiteral("in the program"));
    if (!server.isEmpty()) // (the server and its texts are in the Linux line)
        pairs({"Let a Device In", "They Match", "They Do Not Match", "Transfer Hosting", "Encrypted Projects", "Set Up Locks", "Set Up the Locks", "Change the Locks", "Your own devices",
           "A key file on another device", "A token (ESP32)", "Download a New Key File", "Address of the file", "Your devices", "Look for a Token", "Look for a Spare Token", "Take Off the List",
           "Emergency Opening", "Ask My Devices", "Remove"},
          server, QStringLiteral("on the server's page"));

    // the token's own page, its Wi-Fi, and its light: the words of the sketch
    const QString sketch = QString::fromUtf8(readAll(kSource + QStringLiteral("/nas-server/token/quillbinder-token/quillbinder-token.ino")));
    QStringList other;
    for (const auto &[e, d] : {std::pair<QString, QString>{QStringLiteral("Connect"), QStringLiteral("Verbinden")}, {QStringLiteral("Look Again"), QStringLiteral("Noch einmal suchen")}})
        if (!sketch.contains(QStringLiteral("t(\"%1\", \"%2\")").arg(e, d)) || !named(en, e) || !named(de, d))
            other << e;
    for (const QString &w : {QStringLiteral("Quillbinder Token 3F-A2"), QStringLiteral("quillbinder"), QStringLiteral("http://192.168.4.1")})
        if (!sketch.contains(w) || !en.contains(w) || !de.contains(w))
            other << w;
    if (!sketch.contains(QStringLiteral("SETUP_PASSWORD = \"quillbinder\"")) || !sketch.contains(QStringLiteral("SETUP_MS = 10 * 60 * 1000")) || !sketch.contains(QStringLiteral("PAIRING_MS = 2 * 60 * 1000")))
        other << QStringLiteral("password, ten minutes, two minutes");
    check(other.isEmpty(), QStringLiteral("the token's own Wi-Fi and page are called what the sketch calls them"), other.join(QStringLiteral("; ")));

    // what it says about the compose text and the ports
    const QString compose = QString::fromUtf8(readAll(kSource + QStringLiteral("/nas-server/compose.yaml"))), composeDe = QString::fromUtf8(readAll(kSource + QStringLiteral("/nas-server/compose-de.yaml")));
    for (const QString &line : {QStringLiteral("- /volume1/docker/quillbinder/data:/data"), QStringLiteral("- /volume1/docker/quillbinder/backups:/backups"), QStringLiteral("QUILLBINDER_PASSWORD: \""),
                                QStringLiteral("ulimits:"), QStringLiteral("memlock: -1"), QStringLiteral("stop_grace_period"), QStringLiteral("image:")})
        check(compose.contains(line) && composeDe.contains(line) && en.contains(line) && de.contains(line), QStringLiteral("the guide and both compose texts have \"%1\"").arg(line));
    const QString docker = QString::fromUtf8(readAll(kSource + QStringLiteral("/nas-server/Dockerfile")));
    const QString expose = QRegularExpression(QStringLiteral("(?m)^EXPOSE (.+)$")).match(docker).captured(1);
    QStringList missing;
    for (const QString &p : expose.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const QString row = QStringLiteral("| %1, %2 |").arg(p.section(QLatin1Char('/'), 0, 0), p.contains(QLatin1Char('/')) ? p.section(QLatin1Char('/'), 1).toUpper() : QStringLiteral("TCP"));
        if (!en.contains(row) || !de.contains(row))
            missing << p;
    }
    if (QFile::exists(kSource + QStringLiteral("/nas-server/Dockerfile")))
        check(!expose.isEmpty() && missing.isEmpty(), QStringLiteral("the table of ports has all that the image names (%1)").arg(expose), missing.join(QLatin1Char(' ')));
}

// ------------------------------------------------------------------ in the program, one language in a program of its own

// The menu places "**A > B > C**" of a text: each must be in the menus (as tests/v0950g_tests.cpp does)
static QStringList missingMenuPlaces(MainWindow *w, const QString &text, int *count)
{
    static const QRegularExpression pathRe(QStringLiteral("\\*\\*([^*\\n]*? > [^*\\n]+)\\*\\*"));
    QStringList missing;
    QSet<QString> seen;
    for (auto it = pathRe.globalMatch(text); it.hasNext();) {
        const QString raw = it.next().captured(1);
        if (seen.contains(raw))
            continue;
        seen.insert(raw);
        QList<QAction *> level = w->menuBar()->actions();
        for (const QString &part : raw.split(QStringLiteral(" > "))) {
            QAction *found = nullptr;
            for (QAction *a : level)
                if (menuText(a->text()) == menuText(part))
                    found = a;
            if (!found) {
                missing << raw;
                break;
            }
            if (!found->menu())
                break; // a command; what follows is a page of its window
            emit found->menu()->aboutToShow();
            level = found->menu()->actions();
        }
    }
    *count = int(seen.size());
    return missing;
}

// a click with the mouse on the link that goes to `href`
static bool clickLink(QTextBrowser *tb, const QString &href)
{
    for (QTextBlock b = tb->document()->begin(); b.isValid(); b = b.next())
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (f.charFormat().anchorHref() != href || f.length() < 4)
                continue;
            QTextCursor c(tb->document());
            c.setPosition(f.position() + f.length() / 2);
            tb->setTextCursor(c);
            tb->ensureCursorVisible();
            settle(50);
            QTest::mouseClick(tb->viewport(), Qt::LeftButton, Qt::NoModifier, tb->cursorRect(c).center());
            settle(50);
            return true;
        }
    return false;
}

static int child(const QString &code)
{
    const bool german = code == QLatin1String("de");
    std::printf("== the window, %s\n", german ? "German" : "English");
    language::install();
    AppSettings &as = AppSettings::instance();
    as.load();
    as.spellCheck = false;
    as.theme = QStringLiteral("light");
    as.save();
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    settle(300);

    QMenu *help = nullptr;
    for (QAction *a : w.menuBar()->actions())
        if (menuText(a->text()) == (german ? QStringLiteral("Hilfe") : QStringLiteral("Help")))
            help = a->menu();
    const QString title = german ? QStringLiteral("Anleitung für NAS-Server und Verschlüsselung") : QStringLiteral("NAS Server and Encryption Guide");
    QAction *open = nullptr;
    for (QAction *a : help ? help->actions() : QList<QAction *>())
        if (menuText(a->text()) == title)
            open = a;
    check(open && open->isEnabled(), QStringLiteral("Help has \"%1\", also without a project").arg(title));
    if (!open)
        return failures;
    open->trigger();
    settle(400);
    auto *tb = w.findChild<QTextBrowser *>(QStringLiteral("nasGuide"));
    auto *win = tb ? qobject_cast<ManualWindow *>(tb->window()) : nullptr;
    check(win && win->isVisible() && win->windowTitle() == title, QStringLiteral("it opens in a window of its own"));
    if (!win)
        return failures;
    const QString text = tb->toPlainText(), md = guide(code);
    check(!text.contains(QLatin1String("{{")) && !text.contains(QLatin1String("**")) && text.contains(QLatin1String(QB_APP_VERSION)) && text.contains(title)
              && text.contains(german ? QStringLiteral("<Adresse des NAS>:50575") : QStringLiteral("<address of the NAS>:50575")),
          QStringLiteral("its text is whole: the version is filled in, nothing of the template is left"));
    const QStringList want = ManualWindow::headingsOf(md);
    check(win->headings() == want && want.size() > 35, QStringLiteral("the contents list has its %1 headings").arg(want.size()), win->headings().join(QStringLiteral(" | ")));
    win->showSection(german ? QStringLiteral("7.5 Was das Licht sagt") : QStringLiteral("7.5 What the light says"));
    settle(300);
    check(win->topHeading().startsWith(QLatin1String("7.5")), QStringLiteral("a click on a chapter goes there"), win->topHeading());
    win->grab().save(outDir + QStringLiteral("/v0112g-light-%1.png").arg(code));
    check(win->search(QStringLiteral("BOOT")) >= 6, QStringLiteral("the search finds what it says"));
    win->search(QString());
    auto *find = win->findChild<QLineEdit *>(QStringLiteral("manualSearch"));
    check(find && find->placeholderText().contains(german ? QStringLiteral("Anleitung") : QStringLiteral("guide")), QStringLiteral("... and its field speaks of the guide, not of the manual"),
          find ? find->placeholderText() : QString());

    // the menu places it names (the chapter on the Arduino IDE names menus of that program)
    QString own = md;
    const qsizetype from = own.indexOf(QLatin1String("### 7.2")), to = own.indexOf(QLatin1String("### 7.3"));
    own.remove(from, to - from);
    int n = 0;
    const QStringList missing = missingMenuPlaces(&w, own, &n);
    check(from > 0 && to > from && n >= 3 && missing.isEmpty(), QStringLiteral("every menu place it names is in the menus (%1)").arg(n), missing.join(QStringLiteral("; ")));

    // the buttons
    const QString composeFile = german ? QStringLiteral("compose-de.yaml") : QStringLiteral("compose.yaml");
    const QByteArray compose = readAll(kSource + QStringLiteral("/nas-server/") + composeFile), sketch = readAll(kSource + QStringLiteral("/nas-server/token/quillbinder-token/quillbinder-token.ino"));
    auto *note = win->findChild<QLabel *>(QStringLiteral("manualNote"));
    check(note && !note->isVisible(), QStringLiteral("no note stands below the text at first"));
    QGuiApplication::clipboard()->setText(QStringLiteral("before"));
    check(clickLink(tb, QStringLiteral("qb-copy:compose")) && !compose.isEmpty() && QGuiApplication::clipboard()->text().toUtf8() == compose,
          QStringLiteral("a click on its button copies %1 of the server, whole").arg(composeFile), QGuiApplication::clipboard()->text().left(100));
    check(note && note->isVisible() && note->text().contains(german ? QStringLiteral("Zwischenablage") : QStringLiteral("clipboard")), QStringLiteral("... and a line below the text says so"),
          note ? note->text() : QString());
    win->grab().save(outDir + QStringLiteral("/v0112g-compose-%1.png").arg(code));
    check(clickLink(tb, QStringLiteral("qb-copy:sketch")) && !sketch.isEmpty() && QGuiApplication::clipboard()->text().toUtf8() == sketch, QStringLiteral("... the other one the token's program"),
          QGuiApplication::clipboard()->text().left(100));
    check(note && note->text().contains(QLatin1String("Arduino")), QStringLiteral("... and the line says where it goes"), note ? note->text() : QString());
    win->grab().save(outDir + QStringLiteral("/v0112g-sketch-%1.png").arg(code));

    QTemporaryDir dir;
    const auto save = [&](const QString &what, const QString &to2, QString *offered) {
        // (looked for again and again: on a busy machine the window comes later than a single look, and then nobody answered it)
        QTimer look;
        QObject::connect(&look, &QTimer::timeout, win, [&] {
            if (auto *d = qobject_cast<QFileDialog *>(QApplication::activeModalWidget()); d && d->isVisible()) {
                look.stop();
                *offered = QFileInfo(d->selectedFiles().value(0)).fileName();
                if (to2.isEmpty()) {
                    d->reject();
                    return;
                }
                d->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(to2);
                QMetaObject::invokeMethod(d, "accept");
            }
        });
        look.start(400);
        return clickLink(tb, QStringLiteral("qb-save:") + what);
    };
    QString offered;
    check(save(QStringLiteral("compose"), dir.filePath(QStringLiteral("a.yaml")), &offered) && offered == composeFile && readAll(dir.filePath(QStringLiteral("a.yaml"))) == compose
              && note->text().contains(QLatin1String("a.yaml")),
          QStringLiteral("\"Save\" asks for a place, offers the name %1, and writes the same text").arg(composeFile), offered + QLatin1Char(' ') + note->text());
    check(save(QStringLiteral("sketch"), dir.filePath(QStringLiteral("b.ino")), &offered) && offered == QLatin1String("quillbinder-token.ino") && readAll(dir.filePath(QStringLiteral("b.ino"))) == sketch,
          QStringLiteral("... the token's program as quillbinder-token.ino"), offered);
    const QString before = note->text();
    check(save(QStringLiteral("sketch"), QString(), &offered) && note->text() == before && QDir(dir.path()).entryList(QDir::Files).size() == 2, QStringLiteral("... and Cancel writes nothing"));
    check(save(QStringLiteral("sketch"), QStringLiteral("/proc/nothing.ino"), &offered) && note->text() != before && !note->text().contains(QLatin1String("b.ino")),
          QStringLiteral("a place that cannot be written is told, not passed over"), note->text());

    // the same window comes back, and the manual stays another one
    open->trigger();
    settle(200);
    check(w.findChildren<QTextBrowser *>(QStringLiteral("nasGuide")).size() == 1, QStringLiteral("a second call shows the same window"));
    win->showSection(QString());
    win->resize(1100, 800);
    settle(200);
    win->grab().save(outDir + QStringLiteral("/v0112g-start-%1.png").arg(code));
    win->close();
    settle(200);
    return failures;
}

int main(int argc, char **argv)
{
    const bool isChild = argc > 3 && QByteArray(argv[1]) == "--child";
    QTemporaryDir home;
    if (!isChild) {
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toUtf8());
    }
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0112gTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0112gTest"));
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    outDir = QString::fromLocal8Bit(isChild ? argv[3] : argc > 1 ? argv[1] : "/tmp/shots");
    QDir().mkpath(outDir);
    if (isChild)
        return child(QString::fromLocal8Bit(argv[2]));

    texts();
    for (const QString &code : {QStringLiteral("en"), QStringLiteral("de")}) {
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QB_LANGUAGE"), code);
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(qbtest::selfProgram(), qbtest::selfArgs({QStringLiteral("--child"), code, outDir}));
        const bool ended = p.waitForFinished(180000);
        std::printf("%s", p.readAll().constData());
        check(ended && p.exitStatus() == QProcess::NormalExit, QStringLiteral("(the program with the language %1 came to its end)").arg(code), p.errorString());
        failures += ended && p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 0;
    }
    std::printf("%d failure(s)\n", failures);
    return failures > 250 ? 250 : failures;
}
