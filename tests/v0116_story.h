#pragma once
// What the three suites of the story window share (0.116.0): v0116w (who appears where), v0116g (the plot grid), v0116t (the story timeline). An
// invented book in six chapters, its characters and places, the program's window, and the mouse, the pen and a finger.
#include "core/Backup.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/NameFinder.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/StoryBoard.h"
#include "core/StoryCalendar.h"
#include "ui/AppSettings.h"
#include "ui/EditorPane.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/ObjectsUi.h"
#include "ui/StoryDialogs.h"
#include "ui/StoryPages.h"
#include "ui/StoryWindow.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"
#include "ui/WindowCare.h"
#include "qbtest_child.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>

#include <cstdio>
#include <functional>
#include <memory>

using namespace qb;
using namespace qb::story;
#define QS QStringLiteral

static int failures = 0;
static QString outDir;
[[maybe_unused]] static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}
[[maybe_unused]] static void part(const char *name)
{
    std::printf("== %s\n", name);
    std::fflush(stdout);
}
[[maybe_unused]] static bool until(const std::function<bool()> &f, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!f() && t.elapsed() < ms)
        QTest::qWait(15);
    return f();
}
// The tables follow after 30 ms, or when the window has painted itself the first time; on a tablet that takes longer than the moment one waits on a PC
[[maybe_unused]] static bool soon(int ms, const std::function<bool()> &f)
{
    QTest::qWait(ms);
    return until(f, 5000);
}
[[maybe_unused]] static void shot(QWidget *w, const QString &name)
{
    QTest::qWait(60);
    w->grab().save(outDir + QLatin1Char('/') + QLatin1String(kSuite) + QLatin1Char('-') + name + QS(".png"));
}
// does `f` with the next modal window of this name, once it is there
[[maybe_unused]] static void next(const QString &name, const std::function<void(QWidget *)> &f, int ms = 5000)
{
    auto *t = new QTimer(qApp);
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    QObject::connect(t, &QTimer::timeout, qApp, [=] {
        QWidget *w = QApplication::activeModalWidget();
        if (w && w->isVisible() && (name.isEmpty() || w->objectName() == name)) {
            t->stop();
            t->deleteLater();
            f(w);
        } else if (clock->elapsed() > ms) {
            t->stop();
            t->deleteLater();
            check(false, QS("(the window \"%1\" opens)").arg(name), w ? w->objectName() : QS("nothing is open"));
            if (w)
                w->close();
        }
    });
    t->start(20);
}
// presses an entry of the next menu (its text without "&")
[[maybe_unused]] static void nextMenu(const QString &entry, bool *enabled = nullptr, QStringList *all = nullptr)
{
    auto *t = new QTimer(qApp);
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    QObject::connect(t, &QTimer::timeout, qApp, [=] {
        auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!m && clock->elapsed() < 4000)
            return;
        t->stop();
        t->deleteLater();
        if (!m) {
            check(false, QS("(a menu with \"%1\" opens)").arg(entry));
            return;
        }
        QAction *found = nullptr;
        for (QAction *a : m->actions()) {
            if (all && !a->isSeparator())
                *all << a->text();
            if (QString(a->text()).remove(QLatin1Char('&')) == entry)
                found = a;
        }
        if (enabled)
            *enabled = found && found->isEnabled();
        if (found && found->isEnabled())
            QTest::mouseClick(m, Qt::LeftButton, {}, m->actionGeometry(found).center());
        else
            m->close();
    });
    t->start(20);
}

// ---- the mouse, the pen, a finger

[[maybe_unused]] static QPointingDevice *finger()
{
    static QPointingDevice *d = QTest::createTouchDevice();
    return d;
}
[[maybe_unused]] static void tap(QWidget *w, const QPoint &p)
{
    // (the window gets the touch, as from the system: on a tablet, where every window fills the screen, Qt's test would look for the one in front)
    QWindow *win = w->window()->windowHandle();
    const QPoint at = w->mapTo(w->window(), p);
    QTest::touchEvent(win, finger()).press(1, at, win);
    QTest::qWait(40);
    QTest::touchEvent(win, finger()).release(1, at, win);
    QTest::qWait(40);
}
[[maybe_unused]] static QPointingDevice *pen()
{
    static QPointingDevice d(QS("pen"), 77, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                             QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
    return &d;
}
// the pen as the system sends it: a tablet event, and the mouse event that Qt makes of one that nobody takes
[[maybe_unused]] static void penEvent(QWidget *w, QEvent::Type type, const QPoint &p)
{
    const QPointF g = w->mapToGlobal(QPointF(p));
    const bool down = type != QEvent::TabletRelease;
    QTabletEvent e(type, pen(), p, g, down ? 0.6 : 0, 0, 0, 0, 0, 0, Qt::NoModifier, type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton);
    e.ignore();
    QApplication::sendEvent(w, &e);
    if (!e.isAccepted()) {
        const QEvent::Type m = type == QEvent::TabletPress ? QEvent::MouseButtonPress : type == QEvent::TabletRelease ? QEvent::MouseButtonRelease : QEvent::MouseMove;
        QMouseEvent me(m, p, g, type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton, down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier, pen());
        QApplication::sendEvent(w, &me);
    }
}
[[maybe_unused]] static void penTap(QWidget *w, const QPoint &p)
{
    penEvent(w, QEvent::TabletPress, p);
    QTest::qWait(30);
    penEvent(w, QEvent::TabletRelease, p);
    QTest::qWait(30);
}
[[maybe_unused]] static QPoint cellAt(const QTableView *t, int row, int column) { return t->visualRect(t->model()->index(row, column)).center(); }
[[maybe_unused]] static void click(QTableView *t, int row, int column)
{
    t->scrollTo(t->model()->index(row, column));
    QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, cellAt(t, row, column));
}
[[maybe_unused]] static void clickTop(QTableView *t, int column)
{
    QHeaderView *h = t->horizontalHeader();
    t->scrollTo(t->model()->index(0, column));
    QTest::mouseClick(h->viewport(), Qt::LeftButton, {}, QPoint(h->sectionViewportPosition(column) + h->sectionSize(column) / 2, h->height() - 6));
}

// ---- the book

struct Book {
    QString folder, index;
    QHash<QString, QString> object;   // a name -> its id
    QStringList scenes;               // the ids, in the order of the book
    QStringList chapters;
};

[[maybe_unused]] static void setText(Project *p, const QString &id, const QString &text)
{
    QTextDocument *d = p->docs()->text(id);
    QTextCursor c(d);
    c.select(QTextCursor::Document);
    c.insertText(text);
}

struct SceneText {
    const char *title, *text;
};
static const SceneText kScenes[] = {
    {"The Ferry", "Mara Holt stood at the rail. The harbor lay in fog, and Mara counted the lamps. Captain Ruiz said nothing. Mara's hands were cold."},
    {"A Room Above the Inn", "Edda's Inn smelled of soap. \"One night,\" said Mara, and Edda put the key on the table."},
    {"Lamps", "At the lighthouse Jonas wound the clock. Nobody had come up the stairs since Sunday."},
    {"Low Tide", "Mara walked along the harbor with Jonas. Miss Holt, he called her, and she laughed."},
    {"The Ledger", "The captain had lied. Captain Ruiz kept two books, and Edda had seen both."},
    {"Salt", "Jonas was ill. Mara brought him soup to the lighthouse. She thought of Lena."},
    {"Letters", "Mara read until morning. There was no word of the map."},
    {"The Old Mill", "The mill was empty. Jonas heard the wheel turn. Mara had gone ahead."},
    {"Flour", "They counted sacks. Jonas wrote the number down for Mara."},
    {"A Lie", "Ruiz smiled. Mara did not."},
    {"Ten Years Before", "Lena hid the map in the lighthouse. Her sister Mara was asleep."},
    {"The Storm", "The rose in the glass had died. Mara and Jonas closed the shutters."},
    {"Morning", "Mara slept. Jonas went down to the harbor alone."},
    {"The Box", "Under the stairs of the old mill they found a box. Mara opened it."},
    {"Dust", "Nothing but dust, said Jonas. Mara said nothing."},
    {"The Second Ledger", "Edda brought it herself. Mara read the first page."},
    {"Lena", "Lena came on the evening ferry. Mara saw her first at the harbor."},
    {"Home", "Mara, Lena and Jonas sat in the lighthouse. Captain Ruiz was on his way."},
};

[[maybe_unused]] static Book makeBook(const QString &dir, const QString &name = QS("The Salt Road"), bool close = true, std::unique_ptr<Project> *keep = nullptr)
{
    Book b;
    QString err;
    std::unique_ptr<Project> p = Project::create(dir, name, &err);
    if (!p) {
        check(false, QS("(the book is made)"), err);
        return b;
    }
    b.folder = p->folderPath();
    b.index = p->indexPath();
    objects::Store *st = p->objects();
    const auto object = [&](const char *category, const QString &n, const QVariantMap &values = {}) {
        const QString id = st->create(QLatin1String(category), QString(), n);
        objects::Object o = *st->object(id);
        for (auto it = values.begin(); it != values.end(); ++it)
            o.values.insert(it.key(), it.value());
        st->update(o);
        b.object.insert(n, id);
        return id;
    };
    object("characters", QS("Mara Holt"));
    object("characters", QS("Jonas Beck"));
    object("characters", QS("Edda"));
    object("characters", QS("Captain Ruiz"));
    object("characters", QS("Lena Holt"), {{QS("aliases"), QS("the sister")}});
    object("characters", QS("Rose"));
    object("locations", QS("Harbor"));
    object("locations", QS("Lighthouse"));
    object("locations", QS("Old Mill"));
    object("locations", QS("Edda's Inn"));
    for (BinderItem *old : QList<BinderItem *>(p->draft()->children))
        p->model()->deletePermanently(old);
    BinderItem *chapter = nullptr;
    for (int i = 0; i < int(std::size(kScenes)); ++i) {
        if (i % 3 == 0) {
            chapter = p->model()->createItem(p->draft(), -1, ItemType::Folder, QS("Chapter %1").arg(i / 3 + 1));
            b.chapters << chapter->id;
        }
        BinderItem *s = p->model()->createItem(chapter, -1, ItemType::Text, QString::fromUtf8(kScenes[i].title));
        setText(p.get(), s->id, QString::fromUtf8(kScenes[i].text));
        b.scenes << s->id;
    }
    check(p->save(&err), QS("(the book is saved)"), err);
    if (keep)
        *keep = std::move(p);
    Q_UNUSED(close)
    return b;
}

// the editor that is in view, and its pane
[[maybe_unused]] static EditorPane *paneOf(MainWindow *w)
{
    for (EditorPane *p : w->findChildren<EditorPane *>())
        if (p->isVisible())
            return p;
    return nullptr;
}
[[maybe_unused]] static TextEditor *editorOf(MainWindow *w)
{
    EditorPane *p = paneOf(w);
    return p ? p->currentEditor() : nullptr;
}
// a click on the circle and on the words of a button with a circle (beside them it does nothing)
[[maybe_unused]] static void clickRadio(QAbstractButton *b) { QTest::mouseClick(b, Qt::LeftButton, {}, QPoint(30, b->height() / 2)); }

// every file of the project that a text, a note, a synopsis, or the binder is in, with what is in it
[[maybe_unused]] static QByteArray textsOf(const QString &folder)
{
    QStringList names;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString n = it.next(), rel = n.mid(folder.size() + 1);
        if (rel.startsWith(QLatin1String("content/")) || rel.startsWith(QLatin1String("objects/")))
            names << n;
    }
    names.sort();
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (const QString &n : std::as_const(names)) {
        QFile f(n);
        if (f.open(QIODevice::ReadOnly)) {
            h.addData(n.toUtf8());
            h.addData(f.readAll());
        }
    }
    return QByteArray::number(names.size()) + ' ' + h.result().toHex();
}
[[maybe_unused]] static QJsonObject jsonIn(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
[[maybe_unused]] static QStringList filesIn(const QString &dir) { return QDir(dir).entryList(QDir::Files, QDir::Name); }

// the program's window with the book, and its story window
struct Desk {
    std::unique_ptr<MainWindow> w;
    explicit Desk(const QString &index, const QSize &size = QSize(1280, 800))
    {
        w = std::make_unique<MainWindow>();
        w->resize(size);
        w->show();
        check(w->openProject(index), QS("(the book is open in the program)"));
        QTest::qWait(50);
    }
    Project *p() const { return w->project(); }
    Board *board() const { return Board::of(w->project()); }
    void press(const QString &key) const
    {
        if (QAction *a = w->findChild<QAction *>(key))
            a->trigger();
        else
            check(false, QS("(the command %1)").arg(key));
    }
    StoryWindow *open(const QString &key) const
    {
        press(key);
        StoryWindow *s = StoryWindow::existing(w->project());
        if (s) {
            until([&] { return s->who()->pending() == 0; });
            s->reloadNow();
        }
        return s;
    }
};

[[maybe_unused]] static int storyMain(int argc, char **argv, const QList<QPair<QByteArray, void (*)(const QString &)>> &parts)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QS("/data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", (home.path() + QS("/run")).toUtf8());
    QDir().mkpath(home.path() + QS("/run"));
    QFile::setPermissions(home.path() + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home.path() + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LANGUAGE", qgetenv("QB_STORY_PART").endsWith("-de") ? "de" : "en");
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setOrganizationName(QS("QuillbinderStoryTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderStoryTest"));
    const QByteArray only = qgetenv("QB_STORY_PART");
    const bool german = only.endsWith("-de");
    QLocale::setDefault(QLocale(german ? QLocale::German : QLocale::English, german ? QLocale::Germany : QLocale::UnitedStates));
    QApplication app(argc, argv);
    language::install();
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QS(":/icons"));
    QIcon::setThemeName(QS("qbicons"));
    QIcon::setFallbackThemeName(QS("qbicons"));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = as.spellCheck = false;
    as.theme = only.contains("dark") ? QS("dark") : QS("light");
    as.save();
    theme::apply();
    for (const auto &p : parts) {
        const bool special = p.first.endsWith("-de") || p.first.contains("dark"); // (a language or a look of its own: a process of its own)
        if (only.isEmpty() ? special : !only.split(',').contains(p.first))
            continue;
        part(p.first.constData());
        QTemporaryDir w;
        p.second(w.path());
    }
    if (only.isEmpty())
        for (const auto &p : parts)
            if (p.first.endsWith("-de") || p.first.contains("dark")) {
                QProcess child;
                QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
                e.insert(QS("QB_STORY_PART"), QString::fromLatin1(p.first));
                child.setProcessEnvironment(e);
                // (Android: a second process of the app, tests/qbtest_child.h; its output is printed when it has ended)
                child.setProcessChannelMode(QProcess::MergedChannels);
                child.start(qbtest::selfProgram(), qbtest::selfArgs({outDir}));
                const bool ended = child.waitForFinished(240000) && child.exitStatus() == QProcess::NormalExit;
                std::printf("%s", child.readAll().constData());
                std::fflush(stdout);
                check(ended && child.exitCode() == 0, QS("the part \"%1\", in a process of its own").arg(QString::fromLatin1(p.first)));
            }
    std::printf("%d failure(s)\n", failures);
    return failures > 250 ? 250 : failures;
}
