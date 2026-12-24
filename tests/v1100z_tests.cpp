// The zoom of the inspector (0.110.0, the writer's report of 2026-12-24 from the tablet: "Not all fields zoom, also the buttons do not
// really scale and take a lot of space."), on the real main window with the Translation Helper's own panel in it, compiled in from the
// add-on's sources with a stand-in for its host (xvfb-run -a ./qb_v1100z_tests /tmp/shots; exit code = number of failed checks):
//   - every tab of the inspector, at half and at one and a half times the size: every text takes the zoom, no button and no drop-down
//     list keeps its height, and back at 100 % everything is as before
//   - the Translation Helper: one zoom for all of it, also the strip that names the writer's own server; at half the size its settings
//     fit the inspector's width; a system font given in pixels (Android) does not make its fields smaller than the text around
//   - its own window zooms as a whole, too
#include "FakeHost.h"
#include "Panel.h"
#include "TranslateTool.h"

#include "compile/PluginManager.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/Inspector.h"
#include "ui/MainWindow.h"
#include "ui/ObjectsUi.h"
#include "ui/Theme.h"
#include "ui/Zoom.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFrame>
#include <QGuiApplication>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QTextCursor>
#include <QWheelEvent>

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
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static void shot(QWidget *w, const QString &name)
{
    w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png"));
}

static double sizeOf(const QWidget *w)
{
    const QFont f = w->font();
    return f.pointSizeF() > 0 ? f.pointSizeF() : f.pixelSize();
}

static void wheel(QWidget *target, int steps, Qt::KeyboardModifiers mods = Qt::ControlModifier)
{
    const QPoint pos = target->rect().center();
    QWheelEvent ev(QPointF(pos), QPointF(target->mapToGlobal(pos)), QPoint(), QPoint(0, 120 * steps), Qt::NoButton, mods, Qt::NoScrollPhase, false);
    QApplication::sendEvent(target, &ev);
    QTest::qWait(80);
}

// the widgets of `root` that show text
static QList<QWidget *> texts(QWidget *root)
{
    QList<QWidget *> out;
    for (QWidget *x : root->findChildren<QWidget *>())
        if (x->isVisible()
            && (qobject_cast<QLabel *>(x) || qobject_cast<QAbstractButton *>(x) || qobject_cast<QComboBox *>(x) || qobject_cast<QLineEdit *>(x)
                || qobject_cast<QAbstractSpinBox *>(x) || qobject_cast<QAbstractScrollArea *>(x)))
            out << x;
    return out;
}

static QString nameOf(const QWidget *x)
{
    QString text;
    if (const auto *l = qobject_cast<const QLabel *>(x))
        text = l->text();
    else if (const auto *b = qobject_cast<const QAbstractButton *>(x))
        text = b->text();
    return QStringLiteral("%1 %2 \"%3\"").arg(QLatin1String(x->metaObject()->className()), x->objectName(), text.left(30));
}

static void zoomAll(double f)
{
    for (const QString &k : zoom::areas())
        if (k.startsWith(QLatin1String("inspector")))
            zoom::setFactor(k, f);
    QTest::qWait(150);
}

struct Was {
    QPointer<QWidget> w;
    double size;
    int height;     // the least height the layout gives it
};

static QList<Was> measure(QWidget *root)
{
    QList<Was> out;
    for (QWidget *x : texts(root))
        out << Was{x, sizeOf(x), x->minimumSizeHint().height()};
    return out;
}

// what did not follow the zoom `f`
static QStringList left(const QList<Was> &before, double f)
{
    QStringList out;
    for (const Was &m : before) {
        if (!m.w)
            continue;
        const double r = sizeOf(m.w) / m.size;
        const int h = m.w->minimumSizeHint().height();
        const auto *button = qobject_cast<QAbstractButton *>(m.w);
        const bool line = qobject_cast<QComboBox *>(m.w) || (button && !button->text().isEmpty() && button->icon().isNull());
        if (qAbs(r - f) > 0.06)
            out << QStringLiteral("%1: text x%2").arg(nameOf(m.w)).arg(r, 0, 'f', 2);
        else if (line && ((f < 1 && h >= m.height) || (f > 1 && h <= m.height) || (qFuzzyCompare(f, 1.0) && h != m.height)))
            out << QStringLiteral("%1: height %2, at first %3").arg(nameOf(m.w)).arg(h).arg(m.height);
    }
    return out;
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV1100zTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV1100zTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    // 10 points at 96 dots per inch, and the same number of pixels where an inch has 72 (Android): Qt gives a drop-down
    // list never less than 14 pixels for its line, and with a text of 10 pixels it is at that size before any zoom
    QFont font(QStringLiteral("Noto Sans"));
    font.setPointSizeF(10 * 96.0 / QGuiApplication::primaryScreen()->logicalDotsPerInchY());
    QApplication::setFont(font);
    const double normal = font.pointSizeF();
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    compile::PluginManager::instance().load();
    zoom::install(); // Ctrl + mouse wheel zooms the part under the mouse, as in the program

    // a project with something in the tabs
    QTemporaryDir work, data;
    QString err;
    templates::Info novel;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("novel"))
            novel = t;
    auto proj = templates::createProject(novel, work.path(), QStringLiteral("Zoom"), &err);
    check(proj != nullptr, QStringLiteral("(project made)"), err);
    if (!proj)
        return failures;
    BinderItem *one = proj->model()->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("One"));
    BinderItem *two = proj->model()->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Two"));
    QTextCursor(proj->docs()->text(one->id)).insertText(QStringLiteral("The wind rose in the night and the sea came up over the rocks."));
    one->bookmarks.append({two->title, QStringLiteral("qb://") + two->id});
    proj->projectBookmarks.append({two->title, QStringLiteral("qb://") + two->id});

    auto *w = new MainWindow;
    w->resize(1500, 1000);
    w->show();
    w->activateWindow();
    (void)QTest::qWaitForWindowActive(w, 2000);
    auto *insp = w->findChild<Inspector *>();
    check(insp != nullptr, QStringLiteral("(the inspector)"));
    if (!insp)
        return failures;

    // the Translation Helper, with the writer's own server switched on
    FakeHost host(QString(), data.path());
    host.version = 170;
    host.server = QJsonObject{{QStringLiteral("name"), QStringLiteral("Tower")}, {QStringLiteral("id"), QStringLiteral("x")}};
    host.settings.insert(QStringLiteral("translation-proofreading/server"), true);
    auto *tool = new tp::TranslateTool;
    tool->setHost(&host);
    const QString key = tp::TranslateTool::kTab;
    auto *panel = qobject_cast<tp::Panel *>(tool->createInspectorTab(key, insp));
    check(panel != nullptr, QStringLiteral("(the Translation Helper's panel)"));
    if (!panel)
        return failures;
    insp->addExtraTab(key, panel, QIcon(), QStringLiteral("Translation Helper"));
    w->adoptProject(std::move(proj));
    QTest::qWait(400);
    if (auto *binder = w->findChild<BinderPanel *>())
        binder->select({one}, true);
    QTest::qWait(300);

    // ---- every tab
    QStringList extra;
    for (QAbstractButton *b : insp->findChildren<QAbstractButton *>())
        if (b->objectName().startsWith(QLatin1String("inspectorTab:")))
            extra << b->objectName().mid(13);
    check(extra.contains(key), QStringLiteral("the Translation Helper has its tab"), extra.join(QLatin1Char(' ')));
    const int own = int(Inspector::Objects) + 1;
    for (int t = 0; t < own + extra.size(); ++t) {
        const QString name = t < own ? QStringLiteral("tab %1").arg(t) : extra.at(t - own);
        zoomAll(1.0);
        if (t < own)
            insp->showTab(Inspector::Tab(t));
        else
            insp->showExtraTab(extra.at(t - own));
        QTest::qWait(250);
        const QList<Was> before = measure(insp);
        shot(insp, QStringLiteral("%1-100").arg(t));
        for (double f : {0.5, 1.5, 1.0}) {
            zoomAll(f);
            if (f != 1.0)
                shot(insp, QStringLiteral("%1-%2").arg(t).arg(int(f * 100)));
            const QStringList stayed = left(before, f);
            check(before.size() > 3 && stayed.isEmpty(), QStringLiteral("%1 of the inspector at %2 %: every text, button and list takes the zoom").arg(name).arg(int(f * 100)),
                  QStringLiteral("%1 parts; not: ").arg(before.size()) + stayed.join(QStringLiteral("; ")));
        }
    }

    // ---- the buttons of Objects made while the part is zoomed (they are made anew with every change of the categories)
    insp->showTab(Inspector::Objects);
    zoomAll(0.5);
    if (auto *op = insp->findChild<ObjectsPanel *>()) {
        op->newObject(QStringLiteral("Anna")); // (the buttons show how many there are: made anew)
        op->documentChips()->setChips({{QStringLiteral("anna"), QStringLiteral("Anna"), QColor(QStringLiteral("#8e24aa")), QString()}});
        QTest::qWait(150);
        for (const char *name : {"category:characters", "chip:anna"}) {
            auto part = [op, name] { return op->findChild<QAbstractButton *>(QLatin1String(name)); };
            const double small = part() ? sizeOf(part()) : 0;
            zoomAll(1.0);
            check(part() && qAbs(small - normal / 2) < 0.3 && qAbs(sizeOf(part()) - normal) < 0.3,
                  QStringLiteral("a button of Objects made at 50 % is small and grows back (%1)").arg(QLatin1String(name)),
                  QStringLiteral("%1, then %2").arg(small).arg(part() ? sizeOf(part()) : 0));
            zoomAll(0.5);
        }
    }

    // ---- the Translation Helper in the narrow inspector
    insp->showExtraTab(key);
    auto *strip = panel->findChild<QFrame *>(QStringLiteral("tpServer"));
    auto *off = panel->findChild<QAbstractButton *>(QStringLiteral("tpServerOff"));
    auto *area = panel->findChild<QScrollArea *>(QStringLiteral("tpSettingsPane"));
    check(strip && strip->isVisible() && off && area, QStringLiteral("the strip of the writer's own server is shown"));
    if (!strip || !off || !area)
        return failures;
    zoomAll(1.0);
    const int offWidth = off->width(), stripHeight = strip->height();
    wheel(panel->input()->viewport(), -5);
    check(qFuzzyCompare(zoom::factor(QLatin1String(zoom::kInspector)), 0.5) && qAbs(sizeOf(panel->output()) - normal / 2) < 0.1 && qAbs(sizeOf(off) - normal / 2) < 0.1
              && qAbs(sizeOf(panel->fixedLine()) - normal / 2) < 0.1,
          QStringLiteral("Ctrl + wheel over one field zooms the whole helper"),
          QStringLiteral("%1 %2 %3").arg(sizeOf(panel->output())).arg(sizeOf(off)).arg(sizeOf(panel->fixedLine())));
    check(off->width() <= offWidth * 2 / 3 && strip->height() <= stripHeight * 4 / 5, QStringLiteral("the strip and its button need less room then"),
          QStringLiteral("button %1 of %2, strip %3 of %4").arg(off->width()).arg(offWidth).arg(strip->height()).arg(stripHeight));
    check(area->horizontalScrollBar()->maximum() == 0, QStringLiteral("at 50 % the languages, the style and the tone fit the width of the inspector"),
          QStringLiteral("%1 px of %2 px too wide").arg(area->horizontalScrollBar()->maximum()).arg(area->width()));
    // the strip's own colors, in the light and in a dark theme
    for (const char *name : {"light", "dark"}) {
        as.theme = QLatin1String(name);
        theme::apply();
        zoomAll(1.0);
        QTest::qWait(200);
        const QImage pic = strip->grab().toImage();
        const QColor paper = pic.pixelColor(pic.width() / 2, int(4 * pic.devicePixelRatio()));
        const QColor ink = panel->findChild<QLabel *>(QStringLiteral("tpServerText"))->palette().color(QPalette::WindowText);
        check(paper == QColor(0xd6, 0xe8, 0xfb) && ink == QColor(0x0d, 0x2a, 0x45), QStringLiteral("the strip keeps its own colors (%1)").arg(QLatin1String(name)),
              paper.name() + QLatin1Char(' ') + ink.name());
        shot(insp, QStringLiteral("helper-%1").arg(QLatin1String(name)));
    }
    as.theme = QStringLiteral("light");
    theme::apply();
    QTest::qWait(150);

    // the plain wheel over a drop-down does not change it, and nothing is zoomed
    const int task = panel->taskBox()->currentIndex();
    wheel(panel->taskBox(), -1, Qt::NoModifier);
    check(panel->taskBox()->currentIndex() == task && qFuzzyCompare(zoom::factor(QLatin1String(zoom::kInspector)), 1.0),
          QStringLiteral("the plain wheel over a drop-down changes neither it nor the zoom"));

    // ---- the helper's own window
    tool->openWindow(panel);
    QTest::qWait(300);
    tp::Panel *wide = nullptr;
    for (QWidget *x : QApplication::topLevelWidgets())
        if (x->objectName() == QLatin1String("tpWindow"))
            wide = x->findChild<tp::Panel *>();
    check(wide && wide->isVisible(), QStringLiteral("the helper's own window opens"));
    if (wide) {
        const QList<Was> before = measure(wide);
        wheel(wide->input()->viewport(), 5);
        shot(wide->window(), QStringLiteral("window-150"));
        const QStringList stayed = left(before, 1.5);
        check(before.size() > 10 && stayed.isEmpty(), QStringLiteral("Ctrl + wheel zooms the whole window"), stayed.join(QStringLiteral("; ")));
        wheel(wide->input()->viewport(), -5);
        wide->window()->close();
    }

    // ---- a system font in pixels, as Android gives it
    {
        QFont px(QStringLiteral("Noto Sans"));
        px.setPixelSize(22);
        QWidget holder;
        holder.setFont(px);
        tp::Panel other(tool, tp::Panel::Place::Inspector, &holder);
        QStringList stayed;
        for (QWidget *x : std::initializer_list<QWidget *>{other.input(), other.output(), other.explanation(), other.fixedLine(), other.taskBox(), other.backButton()})
            if (x->font().pixelSize() != 22)
                stayed << nameOf(x) + QStringLiteral(" %1 px").arg(x->fontInfo().pixelSize());
        check(stayed.isEmpty(), QStringLiteral("where the system's font is given in pixels, the helper's fields have its size"), stayed.join(QStringLiteral("; ")));
    }

    w->closeProject();
    delete w;
    std::printf("%d failure(s)\n", failures);
    return failures;
}
