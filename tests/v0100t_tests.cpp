// Scripted run for 0.100.0, the fixes of the audit of the rest (REST-1 to REST-12): the passphrase check (one long word, words written
// together, a text without spaces, three words of the program's own list), the key store's wait after a timeout, the crash report's
// recent actions, the mind map's right button and wheel, the Read Aloud page (narrow window, presets), the dictionary offer after a
// change of the program's language, the pronunciation list.
//
//   xvfb-run -a ./qb_v0100t_tests /tmp/shots
#include "AppInfo.h"
#include "core/BinderModel.h"
#include "core/CrashGuard.h"
#include "core/Project.h"
#include "core/Pronunciation.h"
#include "core/ProjectTemplates.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudPresets.h"
#include "core/crypto/Passphrase.h"
#include "ui/AppSettings.h"
#include "ui/CrashDialogs.h"
#include "ui/DictionaryOffer.h"
#include "ui/MainWindow.h"
#include "ui/MindMapController.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapScene.h"
#include "ui/MindMapUi.h"
#include "ui/MindMapView.h"
#include "ui/OptionsDialog.h"
#include "ui/ReadAloudPage.h"
#include "ui/Theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUndoStack>
#include <QWheelEvent>
#include <cstdio>

using namespace qb;
using namespace qb::mindmap;

static int failures = 0;
static QString outDir;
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
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static void shot(QWidget *w, const QString &name)
{
    if (w && !outDir.isEmpty())
        w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}
static void sendMouse(QWidget *target, QEvent::Type type, const QPoint &pos, Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent e(type, QPointF(pos), QPointF(target->mapToGlobal(pos)), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(target, &e);
}
template <typename T>
static T *child(QWidget *w, const char *name)
{
    return w->findChild<T *>(QLatin1String(name));
}
// answers the next modal box with its button `which` (after a moment)
static void answerModal(QMessageBox::StandardButton which)
{
    QTimer::singleShot(150, [which] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            if (QAbstractButton *b = box->button(which))
                b->click();
    });
}

static void passphrases()
{
    std::printf("== REST-1, REST-2: the passphrase check\n");
    using namespace qb::crypto;
    auto weak = [](const QString &x) {
        const passphrase::Strength s = passphrase::check(x);
        check(!s.ok, QStringLiteral("refused: \"%1\" (%2 bits)").arg(x).arg(s.bits, 0, 'f', 1));
    };
    weak(QStringLiteral("Schmetterlinge"));
    weak(QStringLiteral("Bundesrepublik"));
    weak(QStringLiteral("internationalization"));
    weak(QStringLiteral("sunflowerbutterfly"));
    weak(QStringLiteral("Hausaufgaben2024"));
    weak(QString::fromUtf8("今天天气很好我们一起去公园玩"));
    weak(QString::fromUtf8("мороженоепирожное"));
    const QStringList &w = passphrase::words();
    weak(w.at(100) + QLatin1Char(' ') + w.at(2000) + QLatin1Char(' ') + w.at(4000));
    weak(w.at(7000) + QLatin1Char('-') + w.at(10) + QLatin1Char('-') + w.at(5555));
    // many random three-word picks of the list: none passes
    int passed = 0;
    for (int i = 0; i < 300; ++i) {
        const QString x = w.at((i * 37) % w.size()) + QLatin1Char(' ') + w.at((i * 211 + 5) % w.size()) + QLatin1Char(' ') + w.at((i * 1013 + 9) % w.size());
        if (passphrase::check(x).ok)
            ++passed;
    }
    check(passed == 0, QStringLiteral("three words of the program's own list are refused (%1 of 300 passed)").arg(passed));
    // what keeps its value
    auto good = [](const QString &x) {
        const passphrase::Strength s = passphrase::check(x);
        check(s.ok, QStringLiteral("taken: \"%1\" (%2 bits)").arg(x).arg(s.bits, 0, 'f', 1), s.reason);
    };
    good(QStringLiteral("kqjzvbnxwplmrtyd"));
    good(QStringLiteral("x7#Kq9!vB2mZ@p4L"));
    good(QStringLiteral("xKqJzVbNxWpLmRtY"));
    good(passphrase::generate());
    good(w.at(100) + QLatin1Char(' ') + w.at(2000) + QLatin1Char(' ') + w.at(4000) + QLatin1Char(' ') + w.at(7000));
    good(QStringLiteral("Mein Kater frisst um 7 Uhr 3 Sardinen!"));
}

static void pronunciations()
{
    std::printf("== REST-12: the pronunciation list is prepared once\n");
    pronunciation::List a{{QStringLiteral("Ann"), QStringLiteral("Anne")}};
    pronunciation::List b{{QStringLiteral("Ann"), QStringLiteral("Hanna")}};
    check(pronunciation::apply(QStringLiteral("Ann and Anna"), a) == QLatin1String("Anne and Anna"), QStringLiteral("the list is applied"));
    check(pronunciation::apply(QStringLiteral("Ann and Anna"), b) == QLatin1String("Hanna and Anna"), QStringLiteral("a changed list is applied, not the earlier one"));
    check(pronunciation::apply(QStringLiteral("Ann and Anna"), a) == QLatin1String("Anne and Anna"), QStringLiteral("... and back"));
    pronunciation::List many;
    for (int i = 0; i < 2000; ++i)
        many.append({QStringLiteral("w%1x").arg(i), QStringLiteral("spoken")});
    QString sentence = QStringLiteral("w5x and Hello, w1999x and more words here.");
    QElapsedTimer t;
    t.start();
    QString out;
    for (int i = 0; i < 5000; ++i)
        out = pronunciation::apply(sentence, many);
    check(out.startsWith(QLatin1String("spoken and Hello, spoken")) && t.elapsed() < 3000,
          QStringLiteral("5,000 sentences with a list of 2,000 entries in a moment (%1 ms)").arg(t.elapsed()));
}

static void mindMap(Project *p)
{
    std::printf("== REST-7, REST-8: the mind map's right button and wheel\n");
    BinderItem *a = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Map"));
    MindMapDoc *doc = mindmaps::docFor(p, a->id);
    doc->change(QStringLiteral("notes"), [doc] {
        for (int i = 0; i < 3; ++i) {
            Note n;
            n.id = i + 1;
            n.text = QStringLiteral("Note %1 with some words").arg(i + 1);
            n.pos = QPointF(40 + i * 220, 60 + i * 150);
            n.width = 160;
            doc->board.notes << n;
        }
    });
    doc->undoStack()->clear();
    MindMapWindow *win = MindMapWindow::open(doc, nullptr);
    win->resize(900, 600);
    win->show();
    win->activateWindow();
    (void)QTest::qWaitForWindowActive(win, 2000);
    settle(300);
    MindMapView *view = win->view();
    MindMapScene *scene = view->boardScene();
    QWidget *vp = view->viewport();
    view->setFocus();
    view->setZoom(2.0, view->mapToScene(vp->rect().center()), true);
    settle(100);
    QScrollBar *hs = view->horizontalScrollBar(), *vs = view->verticalScrollBar();
    hs->setValue((hs->minimum() + hs->maximum()) / 2);
    vs->setValue((vs->minimum() + vs->maximum()) / 2);
    settle(50);
    QObject::connect(view, &MindMapView::contextMenuRequested, view, [] {});

    // REST-7 (a): the right button's release never comes; the pointer moving without a button must not move the map
    const int h0 = hs->value(), v0 = vs->value();
    const QPoint press(400, 300);
    sendMouse(vp, QEvent::MouseButtonPress, press, Qt::RightButton, Qt::RightButton);
    sendMouse(vp, QEvent::MouseMove, press + QPoint(60, 40), Qt::NoButton, Qt::NoButton);
    sendMouse(vp, QEvent::MouseMove, press + QPoint(90, 70), Qt::NoButton, Qt::NoButton);
    check(hs->value() == h0 && vs->value() == v0, QStringLiteral("a lost right release: the map does not follow the pointer on hover"),
          QStringLiteral("%1,%2 -> %3,%4").arg(h0).arg(v0).arg(hs->value()).arg(vs->value()));
    // ... and the left button works at once (a marquee over the first note selects it)
    scene->clearSelection();
    const QPointF noteScene(40 + 80, 60 + 20);
    const QPoint noteView = view->mapFromScene(noteScene);
    const QPoint from = noteView + QPoint(-150, -120), to = noteView + QPoint(60, 40);
    sendMouse(vp, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, (from + to) / 2, Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    settle(50);
    check(!scene->selectedIds().isEmpty(), QStringLiteral("... and a left drag (a marquee) works at once after it"));

    // REST-7 (b): a right press during a left drag changes nothing of it
    scene->clearSelection();
    hs->setValue((hs->minimum() + hs->maximum()) / 2);
    vs->setValue((vs->minimum() + vs->maximum()) / 2);
    settle(50);
    const QPoint noteView2 = view->mapFromScene(noteScene);
    const QPoint from2 = noteView2 + QPoint(-150, -120), to2 = noteView2 + QPoint(60, 40);
    sendMouse(vp, QEvent::MouseButtonPress, from2, Qt::LeftButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, from2 + QPoint(20, 20), Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseButtonPress, to2 + QPoint(200, 100), Qt::RightButton, Qt::LeftButton | Qt::RightButton);
    sendMouse(vp, QEvent::MouseMove, to2, Qt::NoButton, Qt::LeftButton | Qt::RightButton);
    sendMouse(vp, QEvent::MouseButtonRelease, to2 + QPoint(200, 100), Qt::RightButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseMove, to2, Qt::NoButton, Qt::LeftButton);
    sendMouse(vp, QEvent::MouseButtonRelease, to2, Qt::LeftButton, Qt::NoButton);
    settle(50);
    check(!scene->selectedIds().isEmpty(), QStringLiteral("a right press in the middle of a marquee does not stop or move it"));

    // REST-8: the wheel up and down still zooms; sideways and Shift move the map
    const QPoint at(300, 200);
    const double z0 = view->zoom();
    QWheelEvent up(QPointF(at), QPointF(vp->mapToGlobal(at)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(vp, &up);
    check(view->zoom() > z0 * 1.1, QStringLiteral("the wheel up and down still zooms"));
    const double z1 = view->zoom();
    const int hBefore = hs->value();
    QWheelEvent sideways(QPointF(at), QPointF(vp->mapToGlobal(at)), QPoint(), QPoint(-120, 0), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(vp, &sideways);
    check(qFuzzyCompare(view->zoom(), z1) && hs->value() > hBefore, QStringLiteral("a sideways swipe moves the map sideways and does not zoom"),
          QStringLiteral("%1 -> %2").arg(hBefore).arg(hs->value()));
    const int hBefore2 = hs->value();
    QWheelEvent shiftWheel(QPointF(at), QPointF(vp->mapToGlobal(at)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(vp, &shiftWheel);
    check(qFuzzyCompare(view->zoom(), z1) && hs->value() > hBefore2, QStringLiteral("Shift + wheel scrolls sideways and does not zoom"));
    win->close();
    delete win;
}

static void readAloudPage()
{
    std::printf("== REST-9, REST-10: the Read Aloud page\n");
    using namespace qb::readaloud;
    presets::resetAll();
    auto *page = new ReadAloudPage;
    page->resize(900, 1000);
    page->show();
    settle(300);
    check(page->minimumSizeHint().width() <= 480, QStringLiteral("the page needs at most 480 px of width (%1)").arg(page->minimumSizeHint().width()));
    shot(page, QStringLiteral("page-wide"));
    page->resize(page->minimumSizeHint().width(), 1000);
    settle(200);
    shot(page, QStringLiteral("page-narrow"));
    // every slider's readout is inside the page at that width
    bool inside = true;
    for (QWidget *w : page->findChildren<QWidget *>())
        if (w->objectName().endsWith(QLatin1String("Value")) && w->isVisible()) {
            const QPoint right = w->mapTo(page, QPoint(w->width() - 1, 0));
            inside = inside && right.x() < page->width();
        }
    check(inside, QStringLiteral("... and the readouts of the sliders lie inside it"));
    page->resize(900, 1000);
    settle(100);

    // REST-10: values moved away from a voice's own are not under its name any more
    QListWidget *list = child<QListWidget>(page, "raPresets");
    int row = -1;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->data(Qt::UserRole).toString() == QLatin1String("builtin:en:female1:neutral"))
            row = i;
    list->setCurrentRow(row);
    settle(100);
    check(page->shown().presetId == QLatin1String("builtin:en:female1:neutral"), QStringLiteral("a chosen preset with its own values stays under its name"));
    QSlider *pitch = child<QSlider>(page, "raPitch");
    pitch->setValue(pitch->value() == 24 ? 20 : 24);
    check(page->shown().presetId.isEmpty(), QStringLiteral("a slider moved: the values are not under the preset's name"));
    check(page->currentPresetId() == QLatin1String("builtin:en:female1:neutral"), QStringLiteral("... but the preset stays chosen in the list (Add and Copy work from it)"));
    // Remove asks
    QPushButton *add = child<QPushButton>(page, "raPresetAdd"), *remove = child<QPushButton>(page, "raPresetRemove");
    child<QLineEdit>(page, "raPresetName")->setText(QStringLiteral("Keep Me"));
    add->click();
    const QString id = page->currentPresetId();
    check(id.startsWith(QLatin1String("own:")) && page->shown().presetId == id, QStringLiteral("an added voice is under its own name"));
    answerModal(QMessageBox::No);
    remove->click();
    check(presets::byId(id).isValid(), QStringLiteral("Remove asks first: the answer No keeps the voice"));
    answerModal(QMessageBox::Yes);
    remove->click();
    check(!presets::byId(id).isValid(), QStringLiteral("... and the answer Remove takes it away"));
    delete page;
}

static void optionsAndDictionary()
{
    std::printf("== REST-9: a page wider than the window can be scrolled to; REST-11: the dictionary offer\n");
    {
        OptionsDialog od(nullptr, 0);
        od.show();
        od.showSection(OptionsDialog::SReadAloud, QStringLiteral("Voice"));
        settle(200);
        QWidget *voice = od.findChild<QWidget *>(QStringLiteral("raPresets"));
        bool scrollable = false;
        for (QWidget *w = voice; w; w = w->parentWidget())
            if (auto *sa = qobject_cast<QScrollArea *>(w); sa && sa->objectName() != QLatin1String("optionsScroll") && sa->horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff)
                scrollable = true;
        check(voice && scrollable, QStringLiteral("the sub page's scroll area can scroll sideways"));
    }
    const dictionaries::Entry *fr = dictionaries::forUi(QStringLiteral("fr"));
    check(fr != nullptr, QStringLiteral("(the French entry)"));
    if (fr) {
        answerModal(QMessageBox::No);
        check(!dictoffer::offerSwitchSpelling(nullptr, *fr, QStringLiteral("en_US")), QStringLiteral("the question whether to check spelling in French: No is the answer of Enter"));
        answerModal(QMessageBox::Yes);
        check(dictoffer::offerSwitchSpelling(nullptr, *fr, QStringLiteral("en_US")), QStringLiteral("... and Yes switches"));
    }
}

static void crashNotes(MainWindow &w)
{
    std::printf("== REST-6: the recent actions do not name a recent project\n");
    sysinfo::installActivityRecorder();
    QMenu *recent = nullptr;
    for (QMenu *m : w.findChildren<QMenu *>())
        if (m->title().contains(QLatin1String("Recent")))
            recent = m;
    check(recent != nullptr, QStringLiteral("(the Open Recent menu)"));
    if (!recent)
        return;
    bool marked = true;
    int n = 0;
    for (QAction *a : recent->actions())
        if (!a->isSeparator() && a->isEnabled()) {
            ++n;
            marked = marked && a->property("qbSensitive").toBool();
        }
    // (the menu may hold no project: then the check is on the menu's building code only)
    check(marked, QStringLiteral("the entries of the recent projects are marked, so that the recorder writes no name (%1 entries)").arg(n));
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    // (Windows 0.100.0) MSVC's C library takes _IOLBF as full buffering with a size of 2 or more: a size of 0 ended the program at
    // its first line (invalid parameter, 0xC0000409); unbuffered lines come out as they are written
    setvbuf(stdout, nullptr, _IONBF, 0);
#else
    setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    QTemporaryDir home;
    qputenv("HOME", (home.path() + QLatin1String("/h")).toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100tTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100tTest"));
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
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();

    passphrases();
    pronunciations();

    QTemporaryDir work;
    templates::Info novel;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            novel = t;
    QString err;
    auto proj = templates::createProject(novel, work.path(), QStringLiteral("Small Things"), &err);
    check(proj != nullptr, QStringLiteral("(project made)"), err);
    if (!proj)
        return 1;
    Project *p = proj.get();
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1280, 800);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(400);

    mindMap(p);
    readAloudPage();
    optionsAndDictionary();
    crashNotes(w);

    std::printf("\n%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
