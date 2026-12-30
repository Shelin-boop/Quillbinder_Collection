// 0.114.0, point 7: the icons behind Live Sync's state in the footer keep their place while its word changes ("Everything sent", "Sending changes...",
// ...), at every width of the binder and at the left end of the editor's footer; a word without room is cut with "...", and the tool tip has it whole.
// English and German. Against a FakeLiveSyncControl (no network).
//
//   xvfb-run -a ./qb_v0114s_tests /tmp/shots
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncUi.h"
#include "ui/NetStatusIcons.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QIcon>
#include <QMainWindow>
#include <QSet>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTranslator>
#include <cstdio>

using namespace qb;
using namespace qb::livesync;
namespace col = qb::collab;

static int failures = 0, passes = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    ok ? ++passes : ++failures;
    if (!ok && !detail.isEmpty())
        std::printf("      %s\n", qPrintable(detail.left(1500)));
    std::fflush(stdout);
}

static void settle(int ms = 60)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

// the states a shared project goes through, the quick ones first
struct Step {
    col::ShareState state;
    bool sent;
};
static const QList<Step> kSteps{{col::ShareState::UpToDate, true}, {col::ShareState::Sending, false}, {col::ShareState::UpToDate, false}, {col::ShareState::NotConnected, false},
                                {col::ShareState::Problem, false}, {col::ShareState::UpToDate, true}};

static QString folder; // of the open project

static col::ProjectStatus status(col::ShareState state, bool sent)
{
    col::ProjectStatus p;
    p.valid = true;
    p.uuid = QStringLiteral("u1");
    p.title = QStringLiteral("The Lighthouse");
    p.folder = folder;
    p.role = col::ShareRole::Host;
    p.state = state;
    p.everythingSent = sent;
    return p;
}

static void walk(LiveSyncUi &ui, FakeLiveSyncControl &fake, QWidget *top, const QString &where, bool wide)
{
    QSet<QString> places;
    QStringList seen, words;
    bool whole = true, inside = true, tips = true, sentWhole = true;
    int n = 0;
    for (const Step &s : kSteps) {
        const col::ProjectStatus p = status(s.state, s.sent);
        fake.status.setProject(p);
        settle();
        const QRect icons(ui.netIcons()->mapTo(top, QPoint(0, 0)), ui.netIcons()->size());
        const QRect button(ui.button()->mapTo(top, QPoint(0, 0)), ui.button()->size());
        const QString at = QStringLiteral("icons %1,%2 button %3..%4").arg(icons.x()).arg(icons.y()).arg(button.left()).arg(button.right());
        places << at;
        const QString text = ui.button()->text(), shown = ui.place()->shownWord();
        seen << at + QStringLiteral(" \"%1\"").arg(shown);
        words << text;
        whole = whole && shown == text;
        sentWhole = sentWhole && (!s.sent || shown == text || shown.isEmpty());
        inside = inside && button.right() < icons.left() && ui.place()->rect().contains(ui.netIcons()->geometry()) && (shown.isEmpty() || shown == text || (shown.endsWith(QLatin1String("...")) && shown.size() < text.size() + 3));
        tips = tips && ui.button()->toolTip().contains(text) && ui.button()->accessibleName().contains(text) && text == col::projectStateText(p);
        if (++n == 2 || n == 1)
            top->grab().save(outDir + QStringLiteral("/%1-%2.png").arg(where, n == 1 ? QStringLiteral("sent") : QStringLiteral("sending")));
    }
    check(ui.netIcons()->markCount() > 0 && ui.place()->isVisible(), where + QStringLiteral(": the state and its icons show"));
    check(places.size() == 1, where + QStringLiteral(": the icons and the button keep their place in every state"), seen.join(QLatin1String("\n      ")));
    check(inside, where + QStringLiteral(": the word ends before the icons, whole or cut with \"...\""), seen.join(QLatin1String("\n      ")));
    check(sentWhole, where + QStringLiteral(": \"%1\" stands there whole, or only its icon").arg(words.first()), seen.join(QLatin1String("\n      ")));
    check(tips, where + QStringLiteral(": the tool tip and the name for screen readers have the whole word"));
    if (wide)
        check(whole, where + QStringLiteral(": every word is whole"), seen.join(QLatin1String("\n      ")));
}

static void run(FakeLiveSyncControl &fake, const QString &lang)
{
    QTemporaryDir work;
    auto project = Project::create(work.path() + QStringLiteral("/lighthouse"), QStringLiteral("The Lighthouse"), nullptr);
    folder = project->folderPath();
    fake.net.on = fake.net.host = fake.net.connected = true; // (four icons)
    fake.net.peers = 1;
    fake.status.setProject(status(col::ShareState::UpToDate, true));
    QMainWindow w;
    auto *c = new QWidget;
    auto *l = new QHBoxLayout(c);
    l->setContentsMargins(0, 0, 0, 0);
    BinderPanel binder;
    EditorPane pane;
    l->addWidget(&binder);
    l->addWidget(&pane, 1);
    w.setCentralWidget(c);
    w.resize(1100, 500);
    LiveSyncUi ui(&w);
    ui.attachFooter(&binder, &pane);
    ui.setProject(project.get());
    w.show();
    settle(150);
    const int full = ui.place()->sizeHint().width(), least = ui.place()->minimumSizeHint().width();
    bool cut = false, only = false;
    for (int width : {full + 80, (full + least) / 2 + 60, least + 60}) {
        binder.setFixedWidth(width);
        settle();
        walk(ui, fake, &w, QStringLiteral("%1-binder-%2").arg(lang).arg(width), width == full + 80);
        fake.status.setProject(status(col::ShareState::Sending, false));
        settle();
        cut = cut || (ui.place()->shownWord().endsWith(QLatin1String("...")) && ui.place()->shownWord() != ui.button()->text());
        only = only || ui.place()->shownWord().isEmpty();
    }
    check(only, lang + QStringLiteral(": a narrow binder has only the icon of the state"));
    if (lang == QLatin1String("de")) // (the German word is the long one)
        check(cut, lang + QStringLiteral(": in between the longest word is cut with \"...\""));
    // every pixel of width, for the two states that take turns while writing
    int jumps = 0;
    QString first;
    for (int width = least + 40; width <= full + 60; width += 3) {
        binder.setFixedWidth(width);
        int x[2];
        for (int i = 0; i < 2; ++i) {
            fake.status.setProject(status(i ? col::ShareState::Sending : col::ShareState::UpToDate, !i));
            settle(15);
            x[i] = ui.netIcons()->mapTo(&w, QPoint(0, 0)).x();
        }
        if (x[0] != x[1] && ++jumps == 1)
            first = QStringLiteral("binder %1: %2 and %3").arg(width).arg(x[0]).arg(x[1]);
    }
    check(jumps == 0, lang + QStringLiteral(": at no width of the binder do they move while the program sends"), first);
    binder.hide();
    settle(150);
    check(pane.isAncestorOf(ui.place()), lang + QStringLiteral(": the binder hidden, the state is in the editor's footer"));
    walk(ui, fake, &w, lang + QStringLiteral("-editor"), true);
    // another font: measured again
    const int before = ui.place()->sizeHint().width();
    QFont f = ui.place()->font();
    f.setPointSizeF(f.pointSizeF() * 1.5);
    ui.place()->setFont(f);
    settle();
    check(ui.place()->sizeHint().width() > before, lang + QStringLiteral(": a larger font gets more room by itself"));
    walk(ui, fake, &w, lang + QStringLiteral("-editor-large"), true);
    fake.status.removeProject(QStringLiteral("u1"));
    ui.setProject(nullptr);
    binder.setParent(nullptr);
    pane.setParent(nullptr);
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    qputenv("HOME", home.path().toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0114sTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0114sTest"));
    QApplication app(argc, argv);
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("dark");
    as.save();
    theme::apply();

    FakeLiveSyncControl fake;
    fake.on = true;
    setLiveSyncControl(&fake);
    run(fake, QStringLiteral("en"));
    QTranslator german;
    if (german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && QCoreApplication::installTranslator(&german))
        run(fake, QStringLiteral("de"));
    else
        check(false, QStringLiteral("the German texts are there"));
    setLiveSyncControl(nullptr);

    std::printf("%d pass\n%d failure(s)\n", passes, failures);
    return failures ? 1 : 0;
}
