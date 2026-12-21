// The changes of Linux 0.109.1 (xvfb-run -a ./qb_v0109a_tests /tmp/shots; exit code = number of failed checks):
//   - 363: the quick search: while the field holds a text its list shows all findings; a click on a finding (with the mouse, as
//     the writer does it) opens the document, marks the word, jumps to it and folds the list up; the field keeps its text, a
//     click into it drops the findings down again (made anew from the project); the X empties the field and the list
//   - 408: Read Aloud's volume: the button on its toolbar drops down a slider from 0 to 200 %, at 100 % at first, kept between
//     starts and followed by every window; the volume and its limiter on synthetic audio; where a refilled output goes on
//   (409, the Story Arc Analyzer's graph, is checked in qb_storyarc_tests: it needs the part's package)
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/ReadAloud.h"
#include "core/ReadAloudAudio.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/MainWindow.h"
#include "ui/ReadAloudController.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCompleter>
#include <QDir>
#include <QElapsedTimer>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSlider>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <cmath>
#include <cstdio>
#include <functional>

using namespace qb;

static int failures = 0;
static QString outDir;

static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(600)));
    }
}

static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(5);
    }
}

static bool waitFor(const std::function<bool()> &f, int ms = 5000)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (f())
            return true;
        settle(30);
    }
    return f();
}

static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }

// the editor that shows a text with `needle`
static TextEditor *editorShowing(MainWindow &w, const QString &needle)
{
    for (EditorPane *ep : w.findChildren<EditorPane *>())
        if (ep->isVisible())
            for (TextEditor *e : ep->findChildren<TextEditor *>())
                if (e->isVisible() && e->toPlainText().contains(needle))
                    return e;
    return nullptr;
}

// the findings the list shows (the rows that can be chosen), by their titles
static QStringList findings(QCompleter *c)
{
    QStringList out;
    for (int i = 0; c && i < c->model()->rowCount(); ++i) {
        const QModelIndex idx = c->model()->index(i, 0);
        if (idx.flags() & Qt::ItemIsSelectable)
            out << idx.data().toString();
    }
    return out;
}

// ---------------------------------------------------------------- 363

static void quickSearch(MainWindow &w)
{
    std::printf("== 363: the quick search keeps its text, opens the finding at the found word, and drops down again\n");
    Project *p = w.project();
    auto *quick = w.findChild<QLineEdit *>(QStringLiteral("quickSearch"));
    QCompleter *comp = quick ? quick->completer() : nullptr;
    check(quick && comp && quick->isClearButtonEnabled(), QStringLiteral("(the quick search field with its list and its X)"));
    if (!quick || !comp || !p)
        return;
    quick->setFocus();
    QTest::keyClicks(quick, QStringLiteral("gull"));
    QAbstractItemView *pop = comp->popup();
    check(waitFor([&] { return pop->isVisible() && findings(comp).size() == 29; }, 3000),
          QStringLiteral("all findings are listed, not ten of each kind (15 documents have the word)"), findings(comp).join(QLatin1String(", ")));
    shot(&w, QStringLiteral("363-list"));

    // a click with the mouse on a finding far down the list: Qt's completer writes the row's title into the field when the row is
    // pressed; rc10 then searched the document for that title, marked nothing and emptied the field
    QModelIndex target;
    for (int i = 0; i < pop->model()->rowCount(); ++i)
        if (pop->model()->index(i, 0).data().toString().startsWith(QStringLiteral("Shore 13 · 1  ")))
            target = pop->model()->index(i, 0);
    check(target.isValid(), QStringLiteral("(\"Shore 13\" is in the list)"));
    if (!target.isValid())
        return;
    pop->scrollTo(target);
    settle(100);
    const QPoint at = pop->visualRect(target).center();
    QTest::mousePress(pop->viewport(), Qt::LeftButton, {}, at);
    settle(60);
    QTest::mouseRelease(pop->viewport(), Qt::LeftButton, {}, at);
    settle(500);
    w.activateWindow();
    settle(200);
    BinderPanel *binder = w.findChild<BinderPanel *>();
    const QList<BinderItem *> sel = binder ? binder->selectedItems() : QList<BinderItem *>();
    TextEditor *e = editorShowing(w, QStringLiteral("Number 13 of the shore"));
    const QString selected = e ? e->textCursor().selectedText() : QString();
    check(sel.size() == 1 && sel.first()->title == QLatin1String("Shore 13") && e,
          QStringLiteral("a click on a finding opens its document"), sel.isEmpty() ? QString() : sel.first()->title);
    check(e && e->searchMatchCount() >= 1 && selected.compare(QLatin1String("gull"), Qt::CaseInsensitive) == 0,
          QStringLiteral("... the word is marked in the text and the first place is selected (the jump)"),
          QStringLiteral("matches %1, selected '%2'").arg(e ? e->searchMatchCount() : -1).arg(selected));
    if (e) {
        const QRect caret = e->cursorRect();
        check(e->viewport()->rect().contains(caret.center()), QStringLiteral("... and the found place is in view"));
    }
    check(quick->text() == QLatin1String("gull") && !pop->isVisible(),
          QStringLiteral("the field keeps the searched text (not the title) and the list has folded up"), quick->text());
    shot(&w, QStringLiteral("363-chosen"));

    // a click into the field drops the findings down again, made anew from the project
    BinderItem *other = nullptr;
    for (BinderItem *it : p->allItems())
        if (it->title == QLatin1String("Harbor"))
            other = it;
    if (other)
        p->docs()->text(other->id)->setPlainText(QStringLiteral("A gull sat on the harbor wall."));
    QTest::mouseClick(quick, Qt::LeftButton, {}, QPoint(20, quick->height() / 2));
    check(waitFor([&] { return pop->isVisible(); }, 2000) && findings(comp).join(QLatin1Char('\n')).contains(QStringLiteral("Harbor · 1  ")) && findings(comp).size() == 30,
          QStringLiteral("a click into the field drops the findings down again, current with the project (a new finding is in it)"),
          findings(comp).join(QLatin1String(", ")));
    shot(&w, QStringLiteral("363-again"));
    // the text in the field changes: the list follows it
    QTest::keyClick(pop, Qt::Key_Escape);
    settle(100);
    quick->setFocus();
    quick->end(false);
    QTest::keyClicks(quick, QStringLiteral("x"));
    check(waitFor([&] { return findings(comp).isEmpty(); }, 2000), QStringLiteral("a changed text in the field changes the findings (\"gullx\": none)"),
          findings(comp).join(QLatin1String(", ")));
    QTest::keyClick(quick, Qt::Key_Backspace);
    check(waitFor([&] { return findings(comp).size() == 30; }, 2000), QStringLiteral("... and back"));
    if (pop->isVisible())
        QTest::keyClick(pop, Qt::Key_Escape);
    settle(100);

    // the X: the field and the findings are emptied; a click into the empty field shows nothing (the X is clicked as a button:
    // Qt connects the button's click, not its action, to the clearing)
    QAction *clear = quick->findChild<QAction *>(QStringLiteral("_q_qlineeditclearaction"));
    QToolButton *xButton = nullptr;
    for (QToolButton *b : quick->findChildren<QToolButton *>())
        if (clear && b->defaultAction() == clear)
            xButton = b;
    check(clear && xButton && xButton->isVisible(), QStringLiteral("(the field's X is shown while the field holds a text)"));
    int edits = 0;
    const QMetaObject::Connection counted = QObject::connect(quick, &QLineEdit::textEdited, quick, [&edits](const QString &) { ++edits; });
    if (xButton)
        QTest::mouseClick(xButton, Qt::LeftButton, {}, xButton->rect().center());
    const bool emptied = waitFor([&] { return quick->text().isEmpty() && comp->model()->rowCount() == 0 && !pop->isVisible(); }, 2000);
    check(emptied, QStringLiteral("the X empties the field and the findings, and no empty list stays open"),
          QStringLiteral("text '%1', rows %2, list shown %3, edits %4").arg(quick->text()).arg(comp->model()->rowCount()).arg(int(pop->isVisible())).arg(edits));
    QObject::disconnect(counted);
    QTest::mouseClick(quick, Qt::LeftButton, {}, QPoint(20, quick->height() / 2));
    settle(400);
    check(!pop->isVisible() && comp->model()->rowCount() == 0, QStringLiteral("... and a click into the empty field drops nothing down"));
}

// ---------------------------------------------------------------- 408

static double rmsOf(const QVector<float> &v)
{
    double s = 0;
    for (float x : v)
        s += double(x) * x;
    return v.isEmpty() ? 0 : std::sqrt(s / v.size());
}

static double peakOf(const QVector<float> &v)
{
    double p = 0;
    for (float x : v)
        p = std::max(p, double(std::fabs(x)));
    return p;
}

static QVector<float> tone(int samples, double amp, double freq = 220.0, int rate = 24000)
{
    QVector<float> v(samples);
    for (int i = 0; i < samples; ++i)
        v[i] = float(amp * std::sin(2.0 * M_PI * freq * i / rate));
    return v;
}

static void volumeAudio()
{
    std::printf("== 408: the volume and its limiter (synthetic audio)\n");
    using namespace readaloud::audio;
    const int rate = 24000;
    {
        QVector<float> a = tone(rate, 0.3), b = a;
        applyVolume(b, rate, 100);
        check(a == b, QStringLiteral("100 % leaves a piece as it is"));
        applyVolume(b, rate, 50);
        check(std::fabs(rmsOf(b) / rmsOf(a) - 0.5) < 0.001, QStringLiteral("50 % is half as loud (in amplitude)"), QString::number(rmsOf(b) / rmsOf(a)));
        QVector<float> z = a;
        applyVolume(z, rate, 0);
        check(peakOf(z) == 0, QStringLiteral("0 % is silent"));
    }
    {
        QVector<float> quiet = tone(rate, 0.2), q2 = quiet;
        const double reduced = applyVolume(q2, rate, 200);
        check(std::fabs(rmsOf(q2) / rmsOf(quiet) - 2.0) < 0.001 && reduced == 0,
              QStringLiteral("200 % of a quiet piece: twice as loud, the limiter does nothing"), QString::number(rmsOf(q2) / rmsOf(quiet)));
        QVector<float> loud = tone(rate, 0.7), l2 = loud;
        const double cut = applyVolume(l2, rate, 200);
        bool smooth = true;   // the gain never jumps: the change from one sample to the next stays small
        for (int i = 1; i < l2.size(); ++i)
            smooth = smooth && std::fabs(double(l2[i]) - double(l2[i - 1])) < 0.12;
        check(peakOf(l2) <= 0.8915 && cut > 3.0 && rmsOf(l2) > rmsOf(loud) && smooth,
              QStringLiteral("200 % of a loud piece: no sample above -1 dBFS (nothing clips), still louder than before, no jumps"),
              QStringLiteral("peak %1, reduction %2 dB, loudness %3 -> %4").arg(peakOf(l2), 0, 'f', 3).arg(cut, 0, 'f', 1).arg(rmsOf(loud), 0, 'f', 3).arg(rmsOf(l2), 0, 'f', 3));
        // a short loud burst in quiet speech: only around the burst is the gain lowered
        QVector<float> burst = tone(rate, 0.15);
        for (int i = 12000; i < 12240; ++i)
            burst[i] = float(0.9 * std::sin(2.0 * M_PI * 220.0 * i / rate));
        QVector<float> b2 = burst;
        applyVolume(b2, rate, 200);
        const double before = rmsOf(b2.mid(0, 9000)) / rmsOf(burst.mid(0, 9000)), after = rmsOf(b2.mid(16000, 6000)) / rmsOf(burst.mid(16000, 6000));
        check(peakOf(b2) <= 0.8915 && std::fabs(before - 2.0) < 0.01 && std::fabs(after - 2.0) < 0.01,
              QStringLiteral("a loud burst: held at the ceiling, the speech well before and after it stays at 200 %"),
              QStringLiteral("peak %1, before %2, after %3").arg(peakOf(b2), 0, 'f', 3).arg(before, 0, 'f', 3).arg(after, 0, 'f', 3));
    }
    {
        QVector<float> a = tone(rate / 2, 0.3), b = a;
        applyVolume(b, rate, 200, 100);
        const int ramp = rate / 100;
        check(std::fabs(b[1] / a[1] - 1.0) < 0.01 && std::fabs(b[ramp + 50] / a[ramp + 50] - 2.0) < 0.001,
              QStringLiteral("a change in the middle of a sentence goes over in 10 ms (from 100 % to 200 %), with no step"),
              QStringLiteral("%1 then %2").arg(b[1] / a[1]).arg(b[ramp + 50] / a[ramp + 50]));
    }
    {
        const QList<qint64> ends{1000, 2500, 4000};
        const ResumePoint mid = resumeAt(ends, 1500, rate), first = resumeAt(ends, 0, rate), done = resumeAt(ends, 4000, rate);
        check(mid.sentence == 1 && mid.sample == 12000 && first.sentence == 0 && first.sample == 0 && done.sentence == -1,
              QStringLiteral("where a refilled output goes on: the sentence that plays and the sample in it; none when all has played"),
              QStringLiteral("%1/%2 %3/%4 %5").arg(mid.sentence).arg(mid.sample).arg(first.sentence).arg(first.sample).arg(done.sentence));
    }
    {
        readaloud::Settings a, b = a;
        b.volume = 40;
        check(a.readsLike(b) && a.volume == 100, QStringLiteral("the volume is 100 % at first and does not end a reading when it changes (it is taken at once)"));
        b.volume = 900;
        b.clamp();
        check(b.volume == 200, QStringLiteral("the volume is held to 0 .. 200 %"), QString::number(b.volume));
    }
}

static void volumeButton(MainWindow &w)
{
    std::printf("== 408: the volume button on the Read Aloud toolbar\n");
    using namespace readaloud;
    Controller *ctl = w.readAloud();
    QToolButton *btn = ctl ? ctl->volumeButton() : nullptr;
    QSlider *slider = ctl ? ctl->volumeSlider() : nullptr;
    check(btn && slider && w.readAloudBar() && w.readAloudBar()->isAncestorOf(btn) && btn->isVisible(),
          QStringLiteral("the Read Aloud toolbar has a volume button"));
    if (!btn || !slider)
        return;
    check(btn->popupMode() == QToolButton::InstantPopup && btn->menu() && slider->minimum() == 0 && slider->maximum() == 200 && slider->value() == 100
              && btn->text() == QLatin1String("100 %") && btn->toolTip().contains(QLatin1String("100 %")),
          QStringLiteral("it drops down a slider from 0 to 200 %, at 100 % at first, and shows the volume"), btn->text());
    bool shown = false, sliderShown = false;
    QTimer::singleShot(400, &w, [&] {
        shown = btn->menu()->isVisible();
        sliderShown = slider->isVisible();
        shot(btn->menu(), QStringLiteral("408-slider"));
        slider->setValue(150);
        btn->menu()->hide();
    });
    btn->showMenu();
    settle(300);
    check(shown && sliderShown, QStringLiteral("a click on the button drops the slider down"));
    check(Config::instance().get().volume == 150 && btn->text() == QLatin1String("150 %") && Settings::load().volume == 150,
          QStringLiteral("the volume set there is kept when the slider folds up, also for the next start"),
          QString::number(Settings::load().volume));
    shot(w.readAloudBar(), QStringLiteral("408-toolbar"));
    // set somewhere else (another window, the settings read again): the slider follows
    Settings s = Config::instance().get();
    s.volume = 0;
    Config::instance().set(s);
    settle(100);
    check(slider->value() == 0 && btn->text() == QLatin1String("0 %"), QStringLiteral("the slider follows the volume set elsewhere"), btn->text());
    s.volume = 100;
    Config::instance().set(s);
    settle(100);
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home + QLatin1String("/.cache")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_WELCOME", "1");
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0109aTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0109aTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    readaloud::Config::forceAndroid(0);
    readaloud::Config::instance().reload();

    volumeAudio();

    QString err;
    auto proj = Project::create(tmp.path() + QStringLiteral("/main"), QStringLiteral("Search Suite"), &err);
    check(proj != nullptr, QStringLiteral("(the project is made)"), err);
    if (!proj)
        return failures;
    BinderModel *m = proj->model();
    BinderItem *title = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Gull Point"));
    proj->docs()->text(title->id)->setPlainText(QStringLiteral("The point where the birds rest."));
    for (int i = 1; i <= 14; ++i) {
        BinderItem *it = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Shore %1").arg(i));
        QString text;
        for (int k = 0; k < 40; ++k)
            text += QStringLiteral("Line %1 of a long text about the sea and the wind. ").arg(k);
        text += QStringLiteral("Number %1 of the shore: a gull cried, and another Gull answered.").arg(i);
        proj->docs()->text(it->id)->setPlainText(text);
    }
    BinderItem *harbor = m->createItem(proj->draft(), -1, ItemType::Text, QStringLiteral("Harbor"));
    proj->docs()->text(harbor->id)->setPlainText(QStringLiteral("Boats and nets."));
    proj->save(&err);
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.resize(1280, 860);
    w.show();
    w.activateWindow();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(the project is open)"));
    settle(400);

    quickSearch(w);
    volumeButton(w);

    std::printf("%d failure(s)\n", failures);
    return failures;
}
