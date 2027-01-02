// Every menu, and every button of the windows the menus open, with a finger, a pen and a mouse (Android 0.109.2, A-T01 to A-X24).
//
// Reported on 2026-12-22 from a tablet without a keyboard: with a finger most submenus closed and did nothing, with the pen they
// worked. No test had seen it: the cases chose the commands by triggering them, or with a mouse. Here a hand does it, and not twice
// in the same way: it aims beside the middle, trembles while it rests, rolls as it lifts, taps for 45 to 330 ms, rests now and then,
// slides from a menu's title through the menus and lifts on an entry, scrolls a long menu, taps a second time out of impatience,
// changes its mind and slides away. A pen comes near before it touches; a mouse has a way to go.
//
// The ways are drawn from a seed (QB_CS_SEED, else the time), which stands in the case's log and facts. Each target has its own
// numbers, made of the seed, the tool and the target's name: with the same seed a target gets the same hand again, whatever came
// before it. What did not work is listed with the hand's way.
//
// What an emulated tablet cannot show about a real hand: how far away a pen is felt, a palm on the glass, a digitizer's own faults
// at the edges, a finger that is dry or wet.
#include "cs.h"
#include "cs_plat.h"

#include "android/Mobile.h"
#include "compile/PageBook.h"
#include "core/Backup.h"
#include "core/DocumentStore.h"
#include "core/FontFile.h"
#include "core/Objects.h"
#include "core/PrintSettings.h"
#include "core/ProjectPapers.h"
#include "core/RevisionMarks.h"
#include "core/Series.h"
#include "core/StoryBoard.h"
#include "core/collab/Reconcile.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/ProjectSwitches.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/ChangeOver.h"
#include "ui/ColorPickButton.h"
#include "ui/CompileDialog.h"
#include "ui/Corkboard.h"
#include "ui/Inspector.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncTab.h"
#include "ui/LiveSyncUi.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/ObjectsUi.h"
#include "ui/Outliner.h"
#include "ui/PageDialogs.h"
#include "ui/PenInput.h"
#include "ui/PrintDialogs.h"
#include "ui/ProjectCheckDialog.h"
#include "ui/ProjectFontsDialog.h"
#include "ui/ProjectQuestions.h"
#include "ui/PutOnServerDialog.h"
#include "ui/QuestionsDialog.h"
#include "ui/RecoverySheet.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"
#include "ui/RevisionWindow.h"
#include "ui/SeriesUi.h"
#include "ui/StartDialog.h"
#include "ui/StoryPages.h"
#include "ui/StoryWindow.h"
#include "ui/StyleDialogs.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/Windows.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDrag>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFontDialog>
#include <QFrame>
#include <QGraphicsItem>
#include <QGroupBox>
#include <QHeaderView>
#include <QInputMethod>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QListView>
#include <QListWidget>
#include <QLoggingCategory>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QSet>
#include <QSlider>
#include <QStyleOptionComboBox>
#include <QStyleOptionSlider>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QUrl>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTranslator>
#include <QTreeWidget>
#include <QToolTip>
#include <QTreeView>
#include <QVBoxLayout>

#include <private/qguiapplication_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <cmath>
#include <functional>
#include <random>

namespace cs {
using namespace qb;
namespace {

enum class Tool { Finger, Pen, Mouse };

QString nameOf(Tool t) { return t == Tool::Finger ? QStringLiteral("finger") : t == Tool::Pen ? QStringLiteral("pen") : QStringLiteral("mouse"); }
QString plain(const QString &menuText) { return QString(menuText).remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0).trimmed(); }

// ---------------------------------------------------------------- the hand
class Hand
{
public:
    Hand(Tool tool, quint32 seed) : m_tool(tool), m_seed(seed) {}

    Tool tool() const { return m_tool; }
    // the numbers for a target: always the same ones for the same seed, tool and target
    void begin(const QString &target)
    {
        quint32 h = 2166136261u ^ m_seed;
        const QByteArray name = (nameOf(m_tool) + QLatin1Char('|') + target).toUtf8();
        for (char c : name)
            h = (h ^ quint8(c)) * 16777619u;
        m_rng.seed(h);
        m_way.clear();
    }
    double any(double from, double to) { return std::uniform_real_distribution<double>(from, to)(m_rng); }
    bool chance(double p) { return any(0, 1) < p; }
    // what the hand did, to be read beside a failure
    QString way() const { return m_way; }
    // short taps only (Menus::at: on a machine that makes every tap longer)
    void setBrief(bool on) { m_brief = on; }

    // a tap or a click on a target (in the widget's coordinates)
    void tap(QWidget *w, const QRect &target, bool mayRest = true)
    {
        if (gone(w))
            return;
        const bool rests = mayRest && !m_brief && m_tool != Tool::Mouse && chance(0.08);
        const int hold = m_tool == Tool::Mouse ? int(any(40, 160)) : rests ? int(any(380, 480)) : int(any(45, m_brief ? 90 : 330));
        const QPointF from = aim(target);
        // (what is meant as two taps on two things is no double tap: a hand takes its time when it stays in the same place)
        const QPointF place = w->mapToGlobal(from);
        if (m_lastTap.isValid() && m_lastTap.elapsed() < m_pause && QLineF(place, m_at).length() < 130)
            settle(int(m_pause - m_lastTap.elapsed()));
        const double roll = m_tool == Tool::Finger ? 1.5 : m_tool == Tool::Pen ? 0.5 : 0;
        const QPointF to = from + QPointF(gauss(roll), gauss(roll));
        const QPointF middle = (from + to) / 2 + QPointF(gauss(roll / 3), gauss(roll / 3));
        m_way += QStringLiteral("%1 %2 ms at %3,%4 of %5x%6, lifts %7,%8 beside; ").arg(rests ? QStringLiteral("rests") : QStringLiteral("taps")).arg(hold)
                     .arg(from.x() - target.x(), 0, 'f', 1).arg(from.y() - target.y(), 0, 'f', 1).arg(target.width()).arg(target.height())
                     .arg(to.x() - from.x(), 0, 'f', 1).arg(to.y() - from.y(), 0, 'f', 1);
        QStringList steps = approach(w, from);
        steps << stroke(w, QStringLiteral("du"), hold, {from, middle, to});
        if (m_tool == Tool::Pen)
            steps << stroke(w, QStringLiteral("h"), int(any(20, 90)), {to, to + QPointF(gauss(4), gauss(4))});
        m_at = w->mapToGlobal(to); // (before the tap: the widget may be gone after it)
        // (counted from here on as well: a window that the tap opens is used before give() is back)
        m_pause = hold + 800;
        m_lastTap.start();
        give(steps);
        m_pause = 480;
        m_lastTap.start();
    }

    // a tap from one exact place to another close by: nobody holds quite still
    void tapFromTo(QWidget *w, const QPointF &from, const QPointF &to, int hold)
    {
        if (gone(w))
            return;
        m_way += QStringLiteral("lies %1 ms at %2,%3, lifts at %4,%5; ").arg(hold).arg(from.x(), 0, 'f', 1).arg(from.y(), 0, 'f', 1).arg(to.x(), 0, 'f', 1).arg(to.y(), 0, 'f', 1);
        QStringList steps = approach(w, from);
        steps << stroke(w, QStringLiteral("du"), hold, {from, to, to, to});
        m_at = w->mapToGlobal(to);
        give(steps);
        m_lastTap.start();
    }
    void slowTap(QWidget *w, const QPointF &at, int hold)
    {
        const double slip = m_tool == Tool::Pen ? 0.5 : 1;
        tapFromTo(w, at, at - QPointF(slip, slip), hold);
    }

    // a pen goes above the glass along these places
    void hover(QWidget *w, const QList<QPointF> &places, int ms)
    {
        if (gone(w))
            return;
        m_way += QStringLiteral("passes over in %1 ms; ").arg(ms);
        m_at = w->mapToGlobal(places.last());
        give({stroke(w, QStringLiteral("h"), ms, places)});
    }

    // goes down on something and slides away before it lifts (somebody who changes their mind)
    void tapAndLeave(QWidget *w, const QRect &target, const QPoint &awayTo, const std::function<void()> &whileDown = {})
    {
        if (gone(w))
            return;
        const QPointF from = aim(target);
        m_way += QStringLiteral("goes down at %1,%2 of %3x%4 and slides away; ").arg(from.x() - target.x(), 0, 'f', 1).arg(from.y() - target.y(), 0, 'f', 1)
                     .arg(target.width()).arg(target.height());
        QStringList steps = approach(w, from);
        steps << stroke(w, QStringLiteral("d"), int(any(60, 160)), {from, from});
        const QString away = stroke(w, QStringLiteral("u"), int(any(120, 260)), {from, (from + QPointF(awayTo)) / 2, QPointF(awayTo)});
        m_at = w->mapToGlobal(QPointF(awayTo));
        give(steps);
        if (whileDown)
            whileDown();
        give({away});
    }

    // goes down on a title or an entry and holds until its menu is open; then on to the next one, and lifts there
    void hold(QWidget *w, const QRect &target)
    {
        if (gone(w))
            return;
        const QPointF from = aim(target);
        m_way += QStringLiteral("holds at %1,%2 of %3x%4; ").arg(from.x() - target.x(), 0, 'f', 1).arg(from.y() - target.y(), 0, 'f', 1)
                     .arg(target.width()).arg(target.height());
        QStringList steps = approach(w, from);
        steps << stroke(w, QStringLiteral("d"), int(any(150, 300)), {from, from + QPointF(gauss(0.7), gauss(0.7))});
        m_at = w->mapToGlobal(from); // (before it, as in tap())
        give(steps);
    }
    void slideTo(QWidget *w, const QRect &target, bool lift)
    {
        if (gone(w))
            return;
        const QPointF from = w->mapFromGlobal(m_at), to = aim(target);
        // (into a submenu a hand goes level first, then up or down: straight across it would pass over the entries between; from
        // the menu bar it goes down first, or it would pass over the other titles)
        const QPointF corner = from.y() < 0 ? QPointF(from.x(), qMin(to.y(), 12.0)) : QPointF(to.x(), from.y());
        m_way += QStringLiteral("slides to %1,%2 of %3x%4%5; ").arg(to.x() - target.x(), 0, 'f', 1).arg(to.y() - target.y(), 0, 'f', 1)
                     .arg(target.width()).arg(target.height()).arg(lift ? QStringLiteral(" and lifts") : QString());
        m_at = w->mapToGlobal(to);
        give({stroke(w, lift ? QStringLiteral("mu") : QStringLiteral("m"), int(any(260, 620)), {from, corner, (corner + to) / 2, to, to})});
    }

    // takes the content along by so many pixels (a finger or a pen drags, a mouse turns its wheel)
    void scroll(QWidget *w, const QRect &inside, int by)
    {
        if (gone(w))
            return;
        const QPointF c = QRectF(inside).center() + QPointF(gauss(6), 0);
        if (m_tool == Tool::Mouse) {
            const QPoint p = plat::droid::onScreen(w, w->mapToGlobal(c.toPoint()));
            QStringList steps = {QStringLiteral("move %1 %2").arg(p.x()).arg(p.y())};
            for (int i = 0; i < qBound(1, qAbs(by) / 40, 12); ++i)
                steps << QStringLiteral("scroll %1").arg(by < 0 ? -1 : 1) << QStringLiteral("sleep 40");
            m_way += QStringLiteral("turns the wheel; ");
            m_at = w->mapToGlobal(c);
            give(steps);
            return;
        }
        const double half = qMin(qAbs(by) / 2.0, inside.height() / 2.0 - 12);
        const QPointF a = c - QPointF(0, by < 0 ? -half : half), b = c + QPointF(gauss(4), by < 0 ? -half : half);
        m_way += QStringLiteral("drags by %1; ").arg(qRound(b.y() - a.y()));
        QStringList steps = approach(w, a);
        steps << stroke(w, QStringLiteral("du"), int(any(220, 420)), {a, (a + b) / 2 + QPointF(gauss(2), 0), b, b});
        m_at = w->mapToGlobal(b);
        give(steps);
    }

    // asks for the menu of what is there: a finger that rests (on selected text: a tap), a pen with its side button, a mouse's right
    // button
    void askMenu(QWidget *w, const QRect &target, bool selectedText = false)
    {
        if (gone(w))
            return;
        if (selectedText && m_tool == Tool::Finger)
            return tap(w, target, false); // (a finger that rests there is Android's own long press)
        const QPointF from = aim(target);
        QStringList steps = approach(w, from);
        const int hold = m_tool == Tool::Finger ? int(any(700, 1100)) : int(any(60, 160));
        m_way += QStringLiteral("asks for the menu (%1 ms); ").arg(hold);
        steps << stroke(w, QStringLiteral("du"), hold, {from, from + QPointF(gauss(0.6), gauss(0.6)), from}, m_tool != Tool::Finger);
        m_at = w->mapToGlobal(from); // (before it: some of these menus hold the program, and what is chosen there may close the text)
        give(steps);
    }

    // comes near without touching (a pen above the glass, a mouse without a button)
    void comeNear(QWidget *w, const QRect &target)
    {
        if (gone(w))
            return;
        if (m_tool == Tool::Finger)
            return;
        const QPointF to = aim(target);
        m_way += QStringLiteral("points at %1,%2 of %3x%4; ").arg(to.x() - target.x(), 0, 'f', 1).arg(to.y() - target.y(), 0, 'f', 1)
                     .arg(target.width()).arg(target.height());
        const QPointF from = m_tool == Tool::Pen ? to - QPointF(30, 40) : QPointF(w->mapFromGlobal(m_at));
        const QString there = stroke(w, QStringLiteral("h"), int(any(120, 260)), {from, (from + to) / 2, to, to});
        m_at = w->mapToGlobal(to);
        give({there});
    }

    void leave()
    {
        if (m_tool == Tool::Pen)
            plat::droid::mouse({QStringLiteral("stroke pen hx 30 2 2")});
    }

    // (0.116.0) goes down at the first point, along the others, and up at the last one: a page turned, a passage marked, a few letters by hand. No hand
    // draws a straight line: it strays by up to `stray`
    void draw(QWidget *w, const QList<QPointF> &points, int ms, double stray = 1)
    {
        if (gone(w) || points.size() < 2)
            return;
        QList<QPointF> way{points.first()};
        for (int i = 1; i < points.size(); ++i) {
            for (int k = 1; k < 4; ++k)
                way << points[i - 1] + (points[i] - points[i - 1]) * (k / 4.0) + QPointF(0, qBound(-stray, gauss(stray / 2), stray));
            way << points[i];
        }
        m_way += QStringLiteral("draws from %1,%2 to %3,%4 in %5 ms; ").arg(way.first().x(), 0, 'f', 0).arg(way.first().y(), 0, 'f', 0).arg(way.last().x(), 0, 'f', 0).arg(way.last().y(), 0, 'f', 0).arg(ms);
        QStringList steps = approach(w, way.first());
        steps << stroke(w, QStringLiteral("du"), ms, way);
        if (m_tool == Tool::Pen)
            steps << stroke(w, QStringLiteral("h"), int(any(20, 90)), {way.last(), way.last() + QPointF(gauss(4), gauss(4))});
        m_at = w->mapToGlobal(way.last());
        m_pause = 800;
        m_lastTap.start();
        give(steps);
        m_lastTap.start();
    }

    // (0.116.0) two fingers, whatever else the hand uses: from a and b to a2 and b2
    void twoFingers(QWidget *w, const QPointF &a, const QPointF &b, const QPointF &a2, const QPointF &b2, int ms)
    {
        if (gone(w))
            return;
        const qreal r = w->devicePixelRatioF();
        const QPoint origin = plat::droid::onScreen(w, QPoint(0, 0));
        QString s = QStringLiteral("pinch %1").arg(ms);
        for (const QPointF &p : {a, b, a2, b2}) {
            const QPointF g = w->mapToGlobal(p) * r + QPointF(origin);
            s += QStringLiteral(" %1 %2").arg(g.x(), 0, 'f', 1).arg(g.y(), 0, 'f', 1);
        }
        m_way += QStringLiteral("two fingers, from %1 to %2 apart; ").arg(QLineF(a, b).length(), 0, 'f', 0).arg(QLineF(a2, b2).length(), 0, 'f', 0);
        m_at = w->mapToGlobal(b2);
        m_lastTap.start();
        give({s});
    }

private:
    // (a window can close by itself between the look and the tap: the way says so, and the answer that is missing is the fault)
    bool gone(const QWidget *w)
    {
        if (w)
            return false;
        m_way += QStringLiteral("finds nothing there any more; ");
        return true;
    }
    double gauss(double s) { return s > 0 ? qBound(-2.2 * s, std::normal_distribution<double>(0, s)(m_rng), 2.2 * s) : 0; }

    QPointF aim(const QRect &r)
    {
        // a wide target is hit anywhere in its middle part, mostly where its text begins to be read
        const double w = r.width(), h = r.height();
        const double narrow = m_tool == Tool::Mouse ? 0.14 : m_tool == Tool::Pen ? 0.12 : 0.17;
        return QRectF(r).center() + QPointF(qBound(-0.38 * w, gauss(qMin(0.16 * w, 40.0)), 0.38 * w), qBound(-0.36 * h, gauss(narrow * h), 0.36 * h));
    }

    // a pen is near before it touches, a mouse comes from where it was; a finger just comes down. (Now and then the pen comes
    // straight down, too fast to be seen before.)
    QStringList approach(QWidget *w, const QPointF &to)
    {
        if (m_tool == Tool::Finger || (m_tool == Tool::Pen && chance(0.3))) {
            if (m_tool == Tool::Pen)
                m_way += QStringLiteral("comes straight down, ");
            return {};
        }
        QPointF from = w->mapFromGlobal(m_at);
        if (m_tool == Tool::Pen)
            from = to + QPointF(any(-60, 60), any(-24, 24)); // (it was lifted in between)
        QPointF bend = (from + to) / 2 + QPointF(gauss(10), gauss(6));
        if (m_tool == Tool::Pen && qobject_cast<QMenu *>(w)) { // (it comes back within the menu, not over the menu bar's other titles)
            from.setY(qMax(from.y(), 3.0));
            bend.setY(qMax(bend.y(), 3.0));
        }
        // (over the arrow above the list of a choice it would scroll the list, if the machine is slow: firstLineRound() tries that by itself)
        if (w->parentWidget() && w->window()->windowType() == Qt::Popup && qobject_cast<QAbstractItemView *>(w->parentWidget())) {
            from.setY(qBound(1.0, from.y(), w->height() - 2.0));
            bend.setY(qBound(1.0, bend.y(), w->height() - 2.0));
        }
        if (from.y() < 0 && qobject_cast<QMenu *>(w)) // (from the menu bar down first: on the straight way lie the other titles)
            bend = QPointF(from.x() + gauss(3), qMin(to.y(), 10.0));
        // (0.110.0, A-X06) a mouse goes level into a submenu and then down, as slideTo() does. Straight across it lies on the next entry of the
        // first menu, and an entry that has a submenu, too, closes the open one after 225 ms (Qt's own, the same on a computer): on a slow
        // machine the way took longer, and the click went to what was below
        else if (m_tool == Tool::Mouse && qobject_cast<QMenu *>(w) && (from.x() < 0 || from.x() > w->width()))
            bend = QPointF(from.x() < 0 ? 12 : w->width() - 12, qBound(3.0, from.y(), w->height() - 3.0));
        return {stroke(w, QStringLiteral("h"), int(any(90, 260)), {from, bend, to, to})};
    }

    QString stroke(QWidget *w, const QString &what, int ms, const QList<QPointF> &points, bool second = false)
    {
        const qreal r = w->devicePixelRatioF();
        const QPoint origin = plat::droid::onScreen(w, QPoint(0, 0));
        QString s = QStringLiteral("stroke %1%2 %3 %4").arg(nameOf(m_tool), second ? QStringLiteral("2") : QString(), what).arg(ms);
        for (const QPointF &p : points) {
            const QPointF g = w->mapToGlobal(p) * r + QPointF(origin);
            s += QStringLiteral(" %1 %2").arg(g.x(), 0, 'f', 1).arg(g.y(), 0, 'f', 1);
        }
        return s;
    }

    void give(const QStringList &steps) { plat::droid::mouse(steps); }

    Tool m_tool;
    quint32 m_seed;
    std::mt19937 m_rng;
    QPointF m_at;
    QElapsedTimer m_lastTap;
    qint64 m_pause = 0; // ms from there until the next tap in the same place is one of its own
    bool m_brief = false;
    QString m_way;
};

// ---------------------------------------------------------------- what the screen shows

// the menus one after another as they are on the screen, from the first one. (Not from Qt's front menu: that one may be the wrong one,
// which is the fault this case was made for.)
QList<QMenu *> menusFrom(QMenu *first)
{
    QList<QMenu *> l;
    for (QMenu *m = first; m && m->isVisible() && !l.contains(m);) {
        l << m;
        QMenu *next = nullptr;
        for (QAction *a : m->actions())
            if (a->menu() && a->menu()->isVisible())
                next = a->menu();
        m = next;
    }
    return l;
}

QString shown(const QList<QMenu *> &menus)
{
    QStringList l;
    for (QMenu *m : menus)
        l << (plain(m->title()).isEmpty() ? QStringLiteral("a menu") : plain(m->title()));
    return l.isEmpty() ? QStringLiteral("no menu is open") : l.join(QLatin1String(" > "));
}

QString titleOf(const QWidget *w)
{
    return QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(w->metaObject()->className()), w->windowTitle());
}

bool onlyMenus(const QWidget *w) { return qobject_cast<const QMenu *>(w) != nullptr; }

// a slider's handle, and a place on it well away from there
QRect handleOf(QAbstractSlider *s)
{
    auto *slider = qobject_cast<QSlider *>(s);
    if (!slider) // (a dial, a scroll bar)
        return s->rect();
    QStyleOptionSlider o;
    o.initFrom(slider);
    o.minimum = slider->minimum();
    o.maximum = slider->maximum();
    o.sliderPosition = o.sliderValue = slider->value();
    o.orientation = slider->orientation();
    o.upsideDown = slider->orientation() == Qt::Horizontal ? slider->invertedAppearance() != (o.direction == Qt::RightToLeft) : !slider->invertedAppearance();
    o.tickPosition = slider->tickPosition();
    if (slider->orientation() == Qt::Horizontal)
        o.state |= QStyle::State_Horizontal;
    return slider->style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, slider);
}

QRect otherEndOf(QAbstractSlider *s)
{
    const QPoint now = handleOf(s).center();
    if (s->orientation() == Qt::Horizontal)
        return QRect((now.x() > s->width() / 2 ? s->width() / 5 : s->width() * 4 / 5) - 5, 0, 10, s->height());
    return QRect(0, (now.y() > s->height() / 2 ? s->height() / 5 : s->height() * 4 / 5) - 5, s->width(), 10);
}

// What keeps a window of the program from being seen and tapped, as Android has it (WindowOnScreen.java); empty: nothing
QString onScreenState(QWidget *w)
{
    QWindow *window = w ? w->windowHandle() : nullptr;
    if (!window || !window->handle())
        return QStringLiteral("no window");
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    const QJniObject view(reinterpret_cast<jobject>(window->winId()));
    return QJniObject::callStaticObjectMethod("io/github/shelin_boop/quillbinder/TestWindow", "stateOf",
                                              "(Landroid/app/Activity;Landroid/view/View;Z)Ljava/lang/String;", activity.object(), view.object(),
                                              jboolean(QGuiApplication::topLevelAt(window->geometry().center()) == window))
        .toString();
}

struct Links : QObject {
    Q_OBJECT
public:
    int opened = 0;
public slots:
    void open(const QUrl &) { ++opened; }
};

// What the program was given lately: a fault says it beside the hand's way (a press that landed elsewhere, or none at all)
class Given : public QObject
{
public:
    Given() { qApp->installEventFilter(this); }
    void clear()
    {
        m_lines.clear();
        m_longest = 0;
        m_moves.clear();
        m_since.start();
    }
    qint64 longest() const { return m_longest; } // the longest press since then, in ms, as the program had it
    QString text() const { return m_lines.isEmpty() ? QStringLiteral("nothing") : m_lines.join(QLatin1String(", ")); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o->isWindowType() && (e->type() == QEvent::TabletPress || e->type() == QEvent::TabletRelease))
            add(QStringLiteral("window: pen %1 %2").arg(e->type() == QEvent::TabletPress ? QStringLiteral("down") : QStringLiteral("up"), o->objectName()));
        if (!o->isWidgetType())
            return false;
        const auto *w = static_cast<QWidget *>(o);
        QString what;
        // (where the pointer went over menus, and when: a submenu that closes by itself, A-X07 of 2026-12-28)
        // (and what else it was told: Qt closes a submenu from its timers, and stops them when the pointer enters or leaves a menu)
        if (const auto *m = qobject_cast<const QMenu *>(w)) {
            QString told;
            if (e->type() == QEvent::MouseMove) {
                const QPointF g = static_cast<QMouseEvent *>(e)->globalPosition();
                told = QStringLiteral("moves to %1,%2").arg(g.x(), 0, 'f', 0).arg(g.y(), 0, 'f', 0);
            } else if (e->type() == QEvent::Timer)
                told = QStringLiteral("timer %1").arg(static_cast<QTimerEvent *>(e)->timerId());
            else if (e->type() == QEvent::Enter)
                told = QStringLiteral("entered");
            else if (e->type() == QEvent::Leave)
                told = QStringLiteral("left");
            if (!told.isEmpty()) {
                m_moves << QStringLiteral("%1 %2 at %3 ms, its entry %4").arg(plain(m->title()).isEmpty() ? m->objectName() : plain(m->title()), told)
                               .arg(m_since.isValid() ? m_since.elapsed() : 0).arg(m->activeAction() ? plain(m->activeAction()->text()) : QStringLiteral("none"));
                if (m_moves.size() > 24)
                    m_moves.removeFirst();
            }
        }
        switch (e->type()) {
        case QEvent::MouseButtonPress: what = QStringLiteral("press"); break;
        case QEvent::MouseButtonDblClick: what = QStringLiteral("double press"); break;
        case QEvent::MouseButtonRelease: what = QStringLiteral("release"); break;
        case QEvent::TabletPress: what = QStringLiteral("pen down"); break;
        case QEvent::TabletRelease: what = QStringLiteral("pen up"); break;
        case QEvent::TouchCancel: what = QStringLiteral("touch taken away"); break;
        case QEvent::ContextMenu: what = QStringLiteral("menu asked"); break;
        case QEvent::Show: what = w->isWindow() ? QStringLiteral("shows") : QString(); break;
        case QEvent::Hide: what = w->isWindow() ? QStringLiteral("hides") : QString(); break;
        default: break;
        }
        if (what.isEmpty() || w->windowType() == Qt::ToolTip)
            return false;
        const auto *menu = qobject_cast<const QMenu *>(w);
        const QString name = menu && !menu->title().isEmpty() ? plain(menu->title()) : w->objectName();
        what += QLatin1Char(' ') + QStringLiteral("%1 %2").arg(QLatin1String(w->metaObject()->className()), name).trimmed();
        if (e->isPointerEvent() && !static_cast<QPointerEvent *>(e)->points().isEmpty()) {
            const auto *p = static_cast<QPointerEvent *>(e);
            const QPointF at = p->points().first().position();
            what += QStringLiteral(" at %1,%2").arg(at.x(), 0, 'f', 0).arg(at.y(), 0, 'f', 0);
            if (e->isSinglePointEvent() && static_cast<QSinglePointEvent *>(e)->button() != Qt::LeftButton)
                what += QStringLiteral(" (button %1)").arg(int(static_cast<QSinglePointEvent *>(e)->button()));
            if (menu) { // (a press beside every menu closes them: where it was, and where the menu is)
                const QPointF g = p->points().first().globalPosition();
                const QRect r = menu->geometry();
                what += QStringLiteral(" (%1,%2 of the screen; the menu %3,%4 %5x%6)").arg(g.x(), 0, 'f', 0).arg(g.y(), 0, 'f', 0).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
            }
        }
        // (what a widget leaves is offered to the one it stands in, at the same moment: the first one counts)
        if (what.startsWith(lastWord(m_lines)) && m_clock.isValid() && m_clock.elapsed() < 2)
            return false;
        m_clock.start();
        // (how long the button was down for the program: a slow machine makes a long press of a short tap)
        if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonDblClick)
            m_down.start();
        else if (e->type() == QEvent::MouseButtonRelease && m_down.isValid()) {
            m_longest = qMax(m_longest, m_down.elapsed());
            what += QStringLiteral(" after %1 ms").arg(m_down.elapsed());
        }
        if (menu && m_since.isValid()) {
            what += QStringLiteral(" [%1 ms]").arg(m_since.elapsed());
            if (e->type() == QEvent::Hide && !m_moves.isEmpty())
                what += QStringLiteral(" (before it: %1)").arg(m_moves.join(QLatin1String("; ")));
        }
        add(what);
        return false;
    }

private:
    void add(const QString &line)
    {
        m_lines << line;
        if (m_lines.size() > 18)
            m_lines.removeFirst();
    }
    static QString lastWord(const QStringList &l) { return l.isEmpty() ? QStringLiteral("-") : l.last().section(QLatin1Char(' '), 0, 0) + QLatin1Char(' '); }
    QStringList m_lines, m_moves;
    QElapsedTimer m_clock, m_down, m_since;
    qint64 m_longest = 0;
};

// ---------------------------------------------------------------- the walk
struct Report {
    int entries = 0, entriesOff = 0, right = 0;
    int windows = 0, controls = 0, controlsRight = 0;
    QStringList faults;      // what a hand did without the right answer, with the hand's way
    QStringList notReached;  // no way to it on this screen
    QMap<QString, QSizeF> sizes; // the least size of each kind of target
    QStringList small;       // targets under 5 mm one way
};

class Walk
{
public:
    Walk(MainWindow *w, Hand &hand, Report &report, const QString &project)
        : m_w(w), m_hand(hand), m_r(report), m_project(project)
    {
        m_links = new Links;
        for (const QString &s : {QStringLiteral("http"), QStringLiteral("https"), QStringLiteral("mailto"), QStringLiteral("file")})
            QDesktopServices::setUrlHandler(s, m_links, "open");
        m_end.start();
    }
    ~Walk() { delete m_links; }

    void limit(qint64 ms) { m_limit = ms; }
    bool late() const { return m_end.elapsed() > m_limit; }

    using Opener = std::function<QMenu *()>;

    // the entries below a menu (the menus are filled when they open: asked as Qt asks)
    static void entriesOf(QMenu *m, const QStringList &path, QList<QStringList> *out, int depth = 0)
    {
        emit m->aboutToShow();
        for (QAction *a : m->actions()) {
            if (a->isSeparator() || !a->isVisible() || plain(a->text()).isEmpty())
                continue;
            const QStringList p = path + QStringList(plain(a->text()));
            if (a->menu() && depth < 6)
                entriesOf(a->menu(), p, out, depth + 1);
            else
                *out << p;
        }
        emit m->aboutToHide();
    }

    void warmUp()
    {
        // (on a slow machine that first touch may be long enough for the text's menu, and the second one lands in it: what
        // opens is closed again. A-T03 waited for half an hour in the question of a command chosen that way)
        QTimer shut;
        QObject::connect(&shut, &QTimer::timeout, m_w, [] {
            if (QWidget *asks = QApplication::activeModalWidget())
                asks->close();
        });
        shut.start(700);
        for (int i = 0; i < 2; ++i) {
            for (int k = 0; k < 8 && QApplication::activePopupWidget(); ++k)
                QApplication::activePopupWidget()->close();
            m_hand.begin(QStringLiteral("the first touch %1").arg(i));
            if (m_text)
                m_hand.tap(m_text->viewport(), QRect(m_text->viewport()->rect().center() - QPoint(60, 30), QSize(120, 60)), false);
            settle(1200);
        }
    }

    // the project open, a text in the editor with a word selected, no window and no menu left over
    void prepare()
    {
        for (int i = 0; i < 8 && QApplication::activePopupWidget(); ++i)
            QApplication::activePopupWidget()->close();
        for (QWidget *t : QApplication::topLevelWidgets())
            if (t != m_w && t->isVisible() && t->isWindow() && !onlyMenus(t) && t->windowType() != Qt::ToolTip && t->windowType() != Qt::Tool)
                t->close();
        if (m_w->isFullScreen())
            m_w->showNormal();
        if (m_w->menuBar()->isHidden()) // (View > Small Interface > Small)
            if (QAction *full = action(m_w, QStringLiteral("smallChoiceFull")))
                full->trigger();
        if (!m_w->project() || projectPathOf(m_w->project()) != m_path) {
            m_w->openProject(m_project);
            settle(500);
            m_path = m_w->project() ? projectPathOf(m_w->project()) : QString();
        }
        if (!m_w->project())
            return;
        BinderItem *text = nullptr;
        for (BinderItem *x : textItems(m_w->project()))
            if (!text && !m_w->project()->isInTrash(x))
                text = x;
        if (!text)
            text = m_w->project()->model()->createItem(m_w->project()->draft(), -1, ItemType::Text, QStringLiteral("Page for the hand"));
        if (TextEditor *e = m_text = showDoc(m_w, text)) {
            if (e->document()->characterCount() < 40)
                e->setPlainText(QStringLiteral("The bell rang in the fog. The fog stayed over the harbor until noon."));
            QTextCursor c = e->textCursor();
            c.setPosition(4);
            c.setPosition(8, QTextCursor::KeepAnchor);
            e->setTextCursor(c);
            e->setFocus();
        }
        settle(60);
    }

    // one entry, from the first menu on. `slide`: the last part of the way in one go
    void entry(const QStringList &path, const Opener &open)
    {
        const QString name = path.join(QLatin1String(" > "));
        ++m_r.entries;
        m_hand.begin(name);
        m_given.clear();
        if (!m_ready)
            prepare();
        m_ready = false;
        const bool slides = m_hand.chance(0.15);
        const bool leaves = leftAlone(path);
        QPointer<QMenu> first; // (a right-click menu is gone when it closes)
        m_firstHeld = false;
        // (a slide from a title of the menu bar: only for an entry of the first menu, and only the menu bar knows it)
        m_holdTitle = slides && !leaves && path.size() == 2;
        first = open();
        if (!first) {
            fault(name, QStringLiteral("%1 does not open").arg(path.first()));
            return;
        }
        QPointer<QMenu> m = first;
        for (int i = 1; i < path.size(); ++i) {
            const bool last = i == path.size() - 1;
            if (!m) {
                fault(name, QStringLiteral("the menus are gone before %1").arg(path[i]));
                return;
            }
            QPointer<QAction> a = rowOf(m, path[i], !last);
            if (!a) {
                m_r.notReached << QStringLiteral("%1 (not in the menu now)").arg(name);
                release(m);
                return;
            }
            if (!a->isEnabled()) {
                ++m_r.entriesOff;
                release(m);
                return;
            }
            if (!m_firstHeld && !bringIntoSight(m, a)) {
                fault(name, QStringLiteral("%1 stays out of sight").arg(path[i]));
                return;
            }
            if (!m || !a) {
                fault(name, QStringLiteral("%1 is gone from the menu").arg(path[i]));
                return;
            }
            const QRect row = m->actionGeometry(a);
            measured(QStringLiteral("entry of a menu"), row.size(), m, QString());
            if (!last) {
                QPointer<QMenu> sub = a->menu();
                // the last two steps in one: down on "Layout", on into its menu, up on the entry
                const bool hold = slides && !leaves && i == path.size() - 2 && !longMenu(m);
                if (hold)
                    m_hand.hold(m, row);
                else
                    m_hand.tap(m, row);
                if (!waitFor([&] { return sub && sub->isVisible(); }, 2500)) {
                    fault(name, QStringLiteral("%1 opens no menu; %2").arg(path[i], shown(menusFrom(first))));
                    if (hold)
                        release(m);
                    return;
                }
                if (!hold && m_hand.tool() == Tool::Finger && m_hand.chance(0.1)) {
                    if (m && a)
                        m_hand.tap(m, m->actionGeometry(a)); // (impatient: once more)
                    if (!waitFor([&] { return sub && sub->isVisible(); }, 1500)) {
                        fault(name, QStringLiteral("%1, tapped twice, closes its menu; %2").arg(path[i], shown(menusFrom(first))));
                        return;
                    }
                }
                settle(120);
                m_firstHeld = hold;
                if (QAction *next = hold ? rowOf(sub, path[i + 1], false) : nullptr;
                    next && sub && !inSight(sub).contains(sub->actionGeometry(next).adjusted(2, 2, -2, -2))) {
                    m_hand.slideTo(m, row, true); // (further down a long menu: the hand lifts here, and scrolls to it)
                    m_firstHeld = false;
                    settle(80);
                }
                m = sub;
                continue;
            }
            if (leaves) {
                bool lit = false;
                m_hand.tapAndLeave(m, row, beside(m), [&] { lit = waitFor([&] { return m && m->activeAction() == a; }, 1500); });
                settle(200);
                if (lit)
                    ++m_r.right;
                else
                    fault(name, QStringLiteral("does not light up under the hand; %1").arg(shown(menusFrom(first))));
                return;
            }
            choose(name, first, m, a, row);
        }
    }

    // a folder with something in it (its cards, its lines in the outliner)
    BinderItem *folder() const
    {
        BinderItem *draft = m_w->project()->draft();
        for (BinderItem *x : draft ? draft->children : QList<BinderItem *>())
            if (!x->children.isEmpty())
                return x;
        return draft;
    }

    // the menus that are asked for on the spot (a right click), and the one of full screen
    static QStringList places()
    {
        return {QStringLiteral("(selected text)"), QStringLiteral("(empty page)"), QStringLiteral("(beside the page)"), QStringLiteral("(document in the binder)"), QStringLiteral("(card)"), QStringLiteral("(row of the outliner)"),
                QStringLiteral("(header bar)"), QStringLiteral("(toolbar)"), QStringLiteral("(comment card)"), QStringLiteral("(synopsis picture)"), QStringLiteral("(full screen)")};
    }

    // the entries of such a menu: it is opened by hand, read and closed
    QList<QStringList> entriesAt(const QString &place)
    {
        QList<QStringList> l;
        m_hand.begin(place);
        m_given.clear();
        prepare();
        const bool came = at(place, [&](QMenu *m) { entriesOf(m, {place}, &l); });
        if (!came)
            fault(place, QStringLiteral("its menu does not open"));
        // the colors of the areas are a dozen in dozens of menus: three of each menu a run, other ones with another seed
        QHash<QString, QList<int>> colors;
        for (int i = 0; i < l.size(); ++i)
            if (l[i].size() > 3 && l[i].value(1) == QLatin1String("Appearance"))
                colors[l[i].mid(0, l[i].size() - 1).join(QLatin1Char('|'))] << i;
        QSet<int> out;
        for (auto it = colors.begin(); it != colors.end(); ++it) {
            m_hand.begin(place + it.key());
            while (it->size() > 3)
                out << it->takeAt(qMin(int(m_hand.any(0, it->size())), int(it->size()) - 1));
        }
        for (int i = l.size() - 1; i >= 0; --i)
            if (out.contains(i))
                l.removeAt(i);
        if (place == QLatin1String("(full screen)") || place == QLatin1String("(empty page)")) { // (the same menus once more: one entry of each is enough)
            QSet<QString> seen;
            l.removeIf([&](const QStringList &p) { const bool again = seen.contains(p.value(1)); seen.insert(p.value(1)); return again; });
        }
        return l;
    }

    void entryAt(const QStringList &path)
    {
        const QString name = path.join(QLatin1String(" > "));
        m_hand.begin(name + QStringLiteral(" (the way there)"));
        prepare();
        const bool came = at(path.first(), [&](QMenu *m) {
            m_ready = true;
            m_holdTitle = false;
            entry(path, [m] { return m; });
        });
        if (!came) {
            ++m_r.entries;
            fault(name, QStringLiteral("the menu does not open"));
        }
    }

private:
    // Opens the menu of a place and does `then` with it. Some of these menus hold the program until they are closed (their own loop):
    // what follows is done from a timer.
    bool at(const QString &place, const std::function<void(QMenu *)> &then)
    {
        m_given.clear();
        if (openedAt(place, then))
            return true;
        // (a tap is over after a third of a second. On an emulated tablet that is busy it became half a second and more: Android's long
        // press, which has an answer of its own on a text, its handles and its small menu. Such a tap is made once more, when the machine
        // has come to rest. The program's clock and Android's differ a little: one of 388 ms here was Android's long press, A-T18. The machine
        // of run 51986926243 added 340 to 420 ms to each of five taps, so the taps made again are short ones)
        for (int again = 0; again < 6 && m_hand.tool() == Tool::Finger && m_given.longest() >= 350; ++again) {
            note(QStringLiteral("  %1: the tap took %2 ms on this machine, a long press for Android; once more").arg(place).arg(m_given.longest()));
            settle(1500);
            prepare();
            settle(1500); // (selecting the word brings Android's handles and its small menu, which keep the machine busy: A-T05)
            m_given.clear();
            m_hand.setBrief(true);
            const bool opened = openedAt(place, [&](QMenu *m) {
                m_hand.setBrief(false); // (what is chosen in the menu is tapped as always)
                then(m);
            });
            m_hand.setBrief(false);
            if (opened)
                return true;
        }
        return false;
    }

    BinderItem *pageOfItsOwn(const QString &title) const
    {
        for (BinderItem *x : textItems(m_w->project()))
            if (x->title == title)
                return x;
        return m_w->project()->model()->createItem(m_w->project()->draft(), -1, ItemType::Text, title);
    }

    bool openedAt(const QString &place, const std::function<void(QMenu *)> &then)
    {
        QPointer<QWidget> on;
        QRect where;
        const auto shownOne = [](const auto &list) { for (auto *x : list) if (x->isVisible()) return x; return decltype(list.first())(nullptr); };
        if (place == QLatin1String("(selected text)")) {
            if (TextEditor *e = m_text; e && e->isVisible()) { // (not the notes' editor beside it)
                QTextCursor c = e->textCursor();
                const int from = c.selectionStart(), to = c.selectionEnd();
                c.setPosition(from);
                const QRect a = e->cursorRect(c);
                c.setPosition(to);
                on = e->viewport();
                const QRect b = e->cursorRect(c);
                where = b.top() == a.top() ? a | b : QRect(a.topLeft(), QSize(24, a.height())); // (over more than one line: its beginning)
            }
        } else if (place == QLatin1String("(empty page)")) {
            // (a new document: nothing there that could be selected first)
            if (TextEditor *e = showDoc(m_w, pageOfItsOwn(QStringLiteral("Empty page for the hand")))) {
                settle(200);
                on = e->viewport();
                where = QRect(QPoint(on->width() / 4, 20), QSize(on->width() / 2, qMin(140, on->height() - 40)));
            }
        } else if (place == QLatin1String("(beside the page)")) {
            for (QWidget *up = m_text ? m_text->parentWidget() : nullptr; up && !on; up = up->parentWidget())
                if (auto *column = qobject_cast<TextColumnView *>(up)) {
                    on = column->viewport();
                    where = QRect(6, 40, m_text->mapTo(on, QPoint(0, 0)).x() - 16, qMin(240, on->height() - 80));
                    if (where.width() < 16) // (the page is as wide as the pane)
                        where = QRect();
                }
        } else if (place == QLatin1String("(document in the binder)")) {
            if (BinderPanel *b = binderOf(m_w)) {
                on = b->tree()->viewport();
                QModelIndex row = b->tree()->currentIndex();
                if ((b->tree()->visualRect(row) & on->rect()).isEmpty()) // (inside a folder that is closed: the row under the first one)
                    row = b->tree()->indexBelow(b->tree()->indexAt(QPoint(on->width() / 2, 4)));
                where = b->tree()->visualRect(row) & on->rect();
                // (on its icon and title, as everybody does: at the row's far end a finger takes the line between the panes)
                where.setWidth(qMin(where.width(), 28 + b->tree()->fontMetrics().horizontalAdvance(row.data().toString())));
            }
        } else if (place == QLatin1String("(card)")) {
            selectItems(m_w, {folder()});
            if (QAction *a = action(m_w, QStringLiteral("viewCork")); a && !a->isChecked()) // (chosen once more it goes back to the text)
                a->trigger();
            settle(300);
            if (Corkboard *k = shownOne(m_w->findChildren<Corkboard *>())) {
                on = k->viewport();
                for (QGraphicsItem *i : k->items())
                    if (i->flags() & QGraphicsItem::ItemIsSelectable)
                        if (const QRect r = k->mapFromScene(i->sceneBoundingRect()).boundingRect(); on->rect().contains(r.adjusted(4, 4, -4, -4)))
                            where = r;
            }
        } else if (place == QLatin1String("(row of the outliner)")) {
            selectItems(m_w, {folder()});
            if (QAction *a = action(m_w, QStringLiteral("viewOutline")); a && !a->isChecked()) // (chosen once more it goes back to the text)
                a->trigger();
            settle(300);
            if (Outliner *o = shownOne(m_w->findChildren<Outliner *>())) {
                on = o->viewport();
                where = o->visualRect(o->model()->index(0, 0, o->rootIndex())) & on->rect();
            }
        } else if (place == QLatin1String("(header bar)")) {
            if (QWidget *header = shownOne(m_w->findChildren<QWidget *>(QStringLiteral("editorHeader"))))
                for (QToolButton *b : header->findChildren<QToolButton *>())
                    if (b->toolTip().startsWith(QLatin1String("Document options"))) // (its icon opens the bar's menu)
                        on = b;
            if (on)
                where = on->rect();
        } else if (place == QLatin1String("(comment card)") || place == QLatin1String("(synopsis picture)")) { // (in the inspector)
            if (QAction *a = action(m_w, QStringLiteral("showInspector")); a && !a->isChecked())
                a->trigger();
            auto *in = m_w->findChild<Inspector *>();
            const bool picture = place == QLatin1String("(synopsis picture)");
            const auto label = [&]() -> QLabel * {
                for (QLabel *l : in ? in->findChildren<QLabel *>() : QList<QLabel *>())
                    if (l->isVisible() && (picture ? l->objectName() == QLatin1String("synopsisImage")
                                                   : l->parentWidget()->contextMenuPolicy() == Qt::CustomContextMenu && l->text().startsWith(QLatin1String("Comment"))))
                        return l;
                return nullptr;
            };
            if (!picture) // (the comments of a document with others below it are listed in another way, without this menu)
                if (TextEditor *e = m_text = showDoc(m_w, pageOfItsOwn(QStringLiteral("Page with a comment"))); e && e->document()->isEmpty()) {
                    e->setPlainText(QStringLiteral("The bell rang in the fog."));
                    QTextCursor c = e->textCursor();
                    c.setPosition(4);
                    c.setPosition(8, QTextCursor::KeepAnchor);
                    e->setTextCursor(c);
                }
            if (in)
                in->showTab(picture ? Inspector::Notes : Inspector::Comments);
            settle(300);
            if (in && !label()) {
                if (picture) {
                    const QString file = QDir::temp().filePath(QStringLiteral("synopsis-picture.png"));
                    QImage paper(320, 200, QImage::Format_RGB32);
                    paper.fill(QColor(120, 160, 200));
                    paper.save(file);
                    in->setSynopsisImage(file);
                } else if (m_text && m_text->isVisible()) {
                    m_text->addLinkedNote(NoteKind::Comment, QStringLiteral("Which bell?"));
                }
                waitFor([&] { return label() != nullptr; }, 3000);
                settle(300);
            }
            if (QLabel *l = label()) { // (the card on its title)
                on = l;
                where = picture ? l->rect() : QRect(QPoint(0, 0), QSize(qMin(l->width(), l->sizeHint().width() + 20), l->height()));
            }
        } else if (place == QLatin1String("(toolbar)")) {
            int widest = 0;
            for (QToolBar *b : m_w->findChildren<QToolBar *>()) // (beside its buttons)
                for (int x = 0, from = 0; b->isVisible() && b->orientation() == Qt::Horizontal && x <= b->width(); ++x)
                    if (x == b->width() || b->childAt(x, b->height() / 2)) {
                        if (x - from > widest) {
                            widest = x - from;
                            on = b;
                            where = QRect(from, 0, widest, b->height());
                        }
                        from = x + 1;
                    }
        } else {
            if (QAction *a = action(m_w, QStringLiteral("fullScreen")))
                a->trigger();
            settle(900);
            on = m_w->findChild<QToolButton *>(QStringLiteral("fullScreenMenuButton"));
            if (on)
                where = on->rect();
        }
        if (!on || !on->isVisible() || where.isEmpty()) {
            m_r.notReached << QStringLiteral("%1 (not on this screen)").arg(place);
            return true;
        }
        bool begun = false, done = false;
        QTimer look;
        look.setInterval(100);
        QObject::connect(&look, &QTimer::timeout, &look, [&, rounds = 0]() mutable {
            QPointer<QMenu> m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (begun || !m || ++rounds < 4) // (it has stood there for a moment, and the hand is up)
                return;
            begun = true;
            then(m);
            for (int i = 0; i < 8 && QApplication::activePopupWidget(); ++i)
                QApplication::activePopupWidget()->close();
            done = true;
        });
        look.start();
        if (place == QLatin1String("(full screen)") || place == QLatin1String("(header bar)"))
            m_hand.tap(on, where);
        else
            m_hand.askMenu(on, where, place == QLatin1String("(selected text)"));
        waitFor([&] { return done; }, 3000);
        return begun;
    }

    // commands that end the program, leave it for another app of the tablet, or reach the network: the hand goes down on them and
    // changes its mind (that they are hit is seen by the entry that lights up)
    static bool leftAlone(const QStringList &path)
    {
        static const QRegularExpression re(QStringLiteral(
            "^(Exit|Close Project|Welcome Project.*|Uninstall.*|Install .*|Check for Updates.*|Add to Application Menu.*|Report a Problem"
            "|Open Font Folder|Open Font Manager.*|Open Plugin Folder|Show Backup Folder|Show Project in File Manager|Clear List"
            "|Print Current Document.*|Import Theme.*|Take Photo.*|Record .*)$"));
        return re.match(path.last()).hasMatch() || path.contains(QStringLiteral("Open Recent"));
    }

    // (an icon used lately may have the name of a group of icons)
    static QAction *rowOf(QMenu *m, const QString &text, bool opens)
    {
        for (QAction *a : m ? m->actions() : QList<QAction *>())
            if (a->isVisible() && !a->isSeparator() && plain(a->text()) == text && opens == (a->menu() != nullptr))
                return a;
        return nullptr;
    }

    static bool above(QMenu *m) { return !m->actions().isEmpty() && m->actionGeometry(m->actions().first()).top() < 0; }
    static bool below(QMenu *m) { return !m->actions().isEmpty() && m->actionGeometry(m->actions().last()).bottom() > m->height(); }
    static bool longMenu(QMenu *m) { return above(m) || below(m); }
    static QRect inSight(QMenu *m) { return m->rect().adjusted(0, above(m) ? 22 : 0, 0, below(m) ? -22 : 0); }

    // a place on the screen that is in no menu, in the coordinates of `m`: below its last entry or beside it
    QPoint beside(QMenu *m) const
    {
        const QRect screen(m_w->mapToGlobal(QPoint(0, 0)), m_w->size());
        QRect all;
        for (QWidget *t : QApplication::topLevelWidgets())
            if (onlyMenus(t) && t->isVisible())
                all |= t->geometry();
        const QPoint to = screen.right() - all.right() > 60 ? QPoint(all.right() + 40, qBound(screen.top() + 60, all.center().y(), screen.bottom() - 40))
                                                            : QPoint(qMax(screen.left() + 8, all.left() - 40), all.center().y());
        return m->mapFromGlobal(to);
    }

    // lets go of a menu the hand still holds
    void release(QMenu *m)
    {
        if (m_firstHeld && m)
            m_hand.slideTo(m, QRect(beside(m), QSize(4, 4)), true);
        m_firstHeld = false;
    }

    bool bringIntoSight(const QPointer<QMenu> &m, QAction *a)
    {
        for (int i = 0; i < 14; ++i) {
            const QRect row = m->actionGeometry(a), sight = inSight(m);
            if (sight.contains(row.adjusted(2, 2, -2, -2)))
                return true;
            const int before = row.top();
            const int by = row.center().y() > sight.center().y() ? -qMin(row.bottom() - sight.bottom() + 30, sight.height() * 2 / 3)
                                                                 : qMin(sight.top() - row.top() + 30, sight.height() * 2 / 3);
            m_hand.scroll(m, sight, by);
            settle(150);
            if (!m || !m->isVisible())
                return false;
            if (m->actionGeometry(a).top() == before && i > 2)
                return false;
        }
        return false;
    }

    void choose(const QString &name, const QPointer<QMenu> &first, const QPointer<QMenu> &m, const QPointer<QAction> &a, const QRect &row)
    {
        bool ran = false;
        QStringList others;
        {
            const QObject guard;
            for (QMenu *open : menusFrom(first))
                for (QAction *x : open->actions())
                    QObject::connect(x, &QAction::triggered, &guard, [&, x] {
                        if (x == a)
                            ran = true;
                        else
                            others << plain(x->text());
                    });
            const QWidgetList tops = QApplication::topLevelWidgets();
            const QSet<QWidget *> before(tops.begin(), tops.end());
            const int windowsBefore = m_windowsSeen;
            const QPointer<QMenu> menu = m;
            Watcher watch(this, name, true);
            if (m_firstHeld)
                m_hand.slideTo(m, row, true);
            else
                m_hand.tap(m, row);
            m_firstHeld = false;
            const QString way = m_hand.way();
            waitFor([&] { return ran || !others.isEmpty(); }, 2000);
            settle(150);
            // (a command may go on to another one, as Line Spacing > Other goes on to Paragraph: its own word comes after that)
            if (!ran && !others.isEmpty())
                waitFor([&] { return ran; }, 1500);
            // (a command that opened its window and then made its menu anew, as Edit Style does: its entry is gone before it says it ran)
            ran = ran || (!a && others.isEmpty() && m_windowsSeen > windowsBefore);
            if (ran)
                ++m_r.right;
            else
                fault(name, QStringLiteral("%1; %2").arg(!others.isEmpty() ? QStringLiteral("runs another command: ") + others.join(QLatin1String(", "))
                                                         : !a ? QStringLiteral("the entry was taken away under the hand")
                                                         : menu && menu->isVisible() ? QStringLiteral("nothing happens")
                                                                                     : QStringLiteral("the menu closes and nothing happens"),
                                                         shown(menusFrom(first))), way);
            // windows that do not hold the program (they were not shown before)
            for (QWidget *t : QApplication::topLevelWidgets())
                if (m_windowsSeen == windowsBefore && !before.contains(t) && t->isVisible() && t->isWindow() && !onlyMenus(t)
                    && t->windowType() != Qt::ToolTip && t->windowType() != Qt::SplashScreen) {
                    const QPointer<QWidget> shownNow = t;
                    window(t, name, false);
                    if (shownNow && shownNow->isVisible())
                        shownNow->close();
                    break;
                }
        }
        for (int i = 0; i < 4 && m_onceMore && a && a->isEnabled(); ++i) {
            m_onceMore = false;
            Watcher watch(this, name, true);
            a->trigger();
            settle(150);
        }
        m_onceMore = false;
        // (a switch goes back as it was, so that the next entries find the same program)
        if (a && a->isCheckable() && !a->actionGroup() && ran) {
            Watcher watch(this, name);
            a->trigger();
            settle(80);
        }
    }

    // ---- the windows

    // a window that holds the program (a dialog's own loop) is looked at from a timer: the hand's tap has not returned yet
    class Watcher : public QObject
    {
    public:
        Watcher(Walk *walk, const QString &from, bool again = false) : m_walk(walk), m_from(from), m_again(again)
        {
            m_outer = QApplication::activeModalWidget();
            m_walk->m_watchers << this; // (only the newest looks: a window that a panel's button opened is the panel's walk's)
            m_timer.setInterval(120);
            QObject::connect(&m_timer, &QTimer::timeout, this, [this] { look(); });
            m_timer.start();
        }

        ~Watcher() override { m_walk->m_watchers.removeOne(this); }

    private:
        void look()
        {
            if (m_walk->m_watchers.isEmpty() || m_walk->m_watchers.last() != this)
                return;
            QPointer<QWidget> d = QApplication::activeModalWidget();
            if (!d || d == m_outer || !d->isVisible()) {
                m_seen = nullptr;
                m_rounds = 0;
                return;
            }
            if (d != m_seen) {
                m_seen = d;
                m_rounds = 0;
                m_since.start();
            }
            // (a window that shows how far something has come goes by itself. This timer runs inside the very work it shows: a wait in here
            // holds that work up, and A-T24 of 2026-12-23 waited two minutes for an export that waited for the test)
            if (auto *progress = qobject_cast<QProgressDialog *>(d.data())) {
                if (m_since.elapsed() > 300000) {
                    m_since.start();
                    check(false, QStringLiteral("(a progress window goes away by itself)"), titleOf(d) + QStringLiteral(" from ") + m_from);
                    progress->reject();
                }
                return;
            }
            if (++m_rounds < 3) // (it has stood there for a moment)
                return;
            m_rounds = 0;
            m_timer.stop();
            m_walk->window(d, m_from, m_again);
            if (d && d->isVisible()) {
                if (auto *dlg = qobject_cast<QDialog *>(d.data()))
                    dlg->reject();
                else
                    d->close();
            }
            m_walk->m_windowGone = true;
            m_timer.start();
        }
        Walk *m_walk;
        QString m_from;
        bool m_again;
        QPointer<QWidget> m_outer, m_seen;
        int m_rounds = 0;
        QElapsedTimer m_since;
        QTimer m_timer;
    };

    struct Control {
        QPointer<QWidget> widget;
        QString kind, name;
        int part = -1; // a tab, a row
        bool closing = false;
        bool page = false; // it changes what the window shows
    };

    static QString labelOf(const QWidget *w)
    {
        QString s;
        if (auto *b = qobject_cast<const QAbstractButton *>(w))
            s = plain(b->text());
        if (s.isEmpty())
            s = w->objectName();
        if (s.isEmpty())
            s = w->accessibleName();
        if (s.isEmpty())
            s = w->toolTip().left(40);
        return s;
    }

    static bool within(const QWidget *w, const QWidget *d) { return w->window() == d; }

    QList<Control> controlsOf(QWidget *d) const
    {
        QList<Control> l;
        QList<QWidget *> all = d->findChildren<QWidget *>();
        std::stable_sort(all.begin(), all.end(), [d](QWidget *a, QWidget *b) {
            const QPoint pa = a->mapTo(d, QPoint(0, 0)), pb = b->mapTo(d, QPoint(0, 0));
            return pa.y() / 12 != pb.y() / 12 ? pa.y() < pb.y() : pa.x() < pb.x();
        });
        for (QWidget *w : all) {
            if (!w->isVisible() || !w->isEnabled() || !within(w, d) || w->width() < 4 || w->height() < 4)
                continue;
            // (Qt's own parts of something bigger have such names; the buttons of an assistant, Next and Cancel, have them as well)
            const bool assistants = w->objectName().startsWith(QLatin1String("qt_wizard_"));
            if (qobject_cast<QScrollBar *>(w) || qobject_cast<QHeaderView *>(w) || (w->objectName().startsWith(QLatin1String("qt_")) && !assistants))
                continue;
            QWidget *up = w->parentWidget();
            // (a part of something bigger: a box's list, a number's field)
            if (qobject_cast<QComboBox *>(up) || qobject_cast<QAbstractSpinBox *>(up) || qobject_cast<QTabBar *>(up))
                continue;
            // (the button that empties a field belongs to the field: typeInto() uses it)
            if (auto *field = qobject_cast<QLineEdit *>(up); field && field->isClearButtonEnabled())
                continue;
            if (auto *b = qobject_cast<QAbstractButton *>(w)) {
                auto *box = qobject_cast<QDialogButtonBox *>(up);
                const bool closing = box && box->buttonRole(b) != QDialogButtonBox::ActionRole && box->buttonRole(b) != QDialogButtonBox::ResetRole
                                     && box->buttonRole(b) != QDialogButtonBox::ApplyRole && box->buttonRole(b) != QDialogButtonBox::HelpRole;
                static const QRegularExpression ends(QStringLiteral("^(OK|Cancel|Close|Done|Yes|No|Apply and Close)$"));
                l << Control{w, QStringLiteral("button"), labelOf(w), -1, closing || ends.match(plain(b->text())).hasMatch(), assistants};
            } else if (qobject_cast<QComboBox *>(w))
                l << Control{w, QStringLiteral("choice"), labelOf(w), -1, false, false};
            else if (auto *when = qobject_cast<QDateTimeEdit *>(w); when && when->calendarPopup())
                l << Control{w, QStringLiteral("date"), labelOf(w), -1, false, false};
            else if (qobject_cast<QAbstractSpinBox *>(w))
                l << Control{w, QStringLiteral("number"), labelOf(w), -1, false, false};
            else if (qobject_cast<QAbstractSlider *>(w))
                l << Control{w, QStringLiteral("slider"), labelOf(w), -1, false, false};
            else if (auto *bar = qobject_cast<QTabBar *>(w)) {
                for (int i = 0; i < bar->count(); ++i)
                    if (bar->isTabVisible(i) && bar->isTabEnabled(i))
                        l << Control{w, QStringLiteral("tab"), plain(bar->tabText(i)), i, false, true};
            } else if (auto *view = qobject_cast<QAbstractItemView *>(w); view && view->model()) {
                // the rows of a list: all of a short one (the pages of a window like Options), the first ones of a long one
                const int rows = view->model()->rowCount(view->rootIndex());
                for (int i = 0; i < qMin(rows, rows <= 20 ? 20 : 3); ++i) {
                    const QModelIndex at = view->model()->index(i, 0, view->rootIndex());
                    if (at.flags() & Qt::ItemIsSelectable && at.flags() & Qt::ItemIsEnabled)
                        l << Control{w, QStringLiteral("row"), at.data().toString().left(40), i, false, true};
                }
            } else if (qobject_cast<QLineEdit *>(w))
                l << Control{w, QStringLiteral("field"), labelOf(w), -1, false, false};
        }
        return l;
    }

    static QString keyOf(const Control &c)
    {
        return QStringLiteral("%1|%2|%3|%4").arg(c.kind, c.name).arg(c.part).arg(c.widget ? QString::fromLatin1(c.widget->metaObject()->className()) + c.widget->objectName() : QString());
    }

    void window(QWidget *window, const QString &from, bool again)
    {
        ++m_windowsSeen;
        QPointer<QWidget> d = window;
        // (a window that shows how far something has come goes by itself: A-X20 of 2026-12-23, a script format on a slow tablet; one that
        // holds the program is waited for in Watcher::look())
        if (qobject_cast<QProgressDialog *>(d.data())) {
            check(waitFor([&] { return !d || !d->isVisible(); }, 120000), QStringLiteral("(a progress window goes away by itself)"));
            return;
        }
        const QString kind = titleOf(d);
        if (m_walked.contains(kind) || m_depth >= 3)
            return; // (each window once)
        if (!m_done.contains(kind))
            ++m_r.windows;
        ++m_depth;
        note(QStringLiteral("window: %1 from %2, %3x%4").arg(kind, from).arg(d->width()).arg(d->height()));
        if (!m_w->screen()->availableGeometry().adjusted(-1, -1, 1, 1).contains(d->frameGeometry()))
            m_r.faults << QStringLiteral("%1: larger than the screen or partly beside it (%2,%3 %4x%5)").arg(kind).arg(d->x()).arg(d->y()).arg(d->width()).arg(d->height());
        // the screen shows it where the program has it (a window that is drawn elsewhere takes its taps beside its buttons)
        if (m_done[kind].isEmpty()) {
            settle(300);
            int percent = 0;
            for (int i = 0; i < 3 && percent < 60; ++i) { // (a busy tablet draws a new window a little later)
                if (i > 0)
                    settle(2000);
                const QImage screen = screenPicture(QStringLiteral("window"));
                percent = d && !screen.isNull() ? shownAsDrawn(d, screen) : 100;
            }
            if (percent < 60)
                fault(kind, QStringLiteral("the screen shows it elsewhere, or not at all (%1 percent as drawn; its place %2,%3 %4x%5; Android: %6)").arg(percent)
                                .arg(d->x()).arg(d->y()).arg(d->width()).arg(d->height()).arg(onScreenState(d)));
            if (!d) {
                --m_depth;
                return;
            }
        }
        QElapsedTimer t;
        t.start();
        QSet<QString> &done = m_done[kind]; // (what was tried when it was open before: a button had closed it)
        int n = 0, closingLeft = 0;
        const QWidgetList tops = QApplication::topLevelWidgets();
        const QSet<QWidget *> known(tops.begin(), tops.end());
        for (int round = 0; round < 400 && d && d->isVisible(); ++round) {
            // what is shown now and not done yet: the things of a page first, then what changes the page, at the end what closes it
            QList<Control> all = controlsOf(d);
            if (round == 0 && !qobject_cast<CompositionWindow *>(d.data())) { // (focus mode has its Exit in the bar at its bottom: A-F02)
                const auto closing = std::count_if(all.cbegin(), all.cend(), [](const Control &c) { return c.closing; });
                const auto close = std::count_if(all.cbegin(), all.cend(), [](const Control &c) { return c.closing && c.name == QLatin1String("Close"); });
                if (closing == 0 || close > 1)
                    fault(kind, closing == 0 ? QStringLiteral("no button closes it (a tablet has no title bars)") : QStringLiteral("two buttons Close"));
            }
            Control next;
            for (int order = 0; order < 3 && !next.widget; ++order)
                for (const Control &c : std::as_const(all))
                    if (!done.contains(keyOf(c)) && (c.closing ? 2 : c.page ? 1 : 0) == order) {
                        next = c;
                        break;
                    }
            if (!next.widget)
                break;
            done << keyOf(next);
            closingLeft = 0;
            for (const Control &c : std::as_const(all))
                closingLeft += c.closing && !done.contains(keyOf(c));
            if (++n > 140 || t.elapsed() > 240000 || late()) {
                note(QStringLiteral("  %1: %2 of its things tried, then on (time)").arg(kind).arg(n - 1));
                closingLeft = 0;
                break;
            }
            control(d, kind, next);
            // (2027-01-02, A-X01) What leads to the text brings the main window to the front, as it should: "Open" of a scene in the story's tables. The
            // writer calls the window back from the menu; here it comes back by itself, or the next tap would go to the main window. Nothing else may
            // put the main window before the one in use
            if (d && d != m_w && d->isVisible() && !QApplication::activeModalWidget() && m_w->windowHandle()
                && QGuiApplication::topLevelAt(d->geometry().center()) == m_w->windowHandle()) {
                const QString by = QStringLiteral("%1 \"%2\"").arg(next.kind, next.name);
                if (next.name == QLatin1String("Open") || next.kind == QLatin1String("row"))
                    note(QStringLiteral("  %1: %2 goes to the text, the window is called back").arg(kind, by));
                else
                    fault(kind, QStringLiteral("after %1 the main window lies over it").arg(by));
                d->raise();
                d->activateWindow();
                settle(300);
            }
            // a window beside this one that does not hold the program (it may come a moment later): looked at and closed, or it would
            // lie over what comes next
            for (QWidget *top : QApplication::topLevelWidgets())
                if (d && top != d && !known.contains(top) && top->isVisible() && !onlyMenus(top) && top->windowType() != Qt::ToolTip
                    && top->windowType() != Qt::SplashScreen) {
                    const QPointer<QWidget> other = top;
                    this->window(top, kind, false);
                    if (other && other->isVisible())
                        other->close();
                    settle(300);
                    break;
                }
        }
        --m_depth;
        // closed by one of its buttons, and another one closes it too: the entry opens it once more (choose())
        if (m_depth == 0 && again && closingLeft > 0 && !(d && d->isVisible()))
            m_onceMore = true;
        else
            m_walked << kind;
    }

    void control(QWidget *window, const QString &windowName, const Control &c)
    {
        const QString name = QStringLiteral("%1 / %2 \"%3\"").arg(windowName, c.kind, c.name);
        ++m_r.controls;
        m_hand.begin(name);
        m_given.clear();
        QPointer<QWidget> w = c.widget;
        // brought into sight (a page longer than the window)
        for (QWidget *up = w->parentWidget(); up; up = up->parentWidget())
            if (auto *area = qobject_cast<QScrollArea *>(up)) {
                area->ensureWidgetVisible(w, 10, 10);
                settle(40);
            }
        QRect target = w->rect();
        if (c.kind == QLatin1String("tab")) {
            auto *bar = static_cast<QTabBar *>(w.data());
            target = bar->tabRect(c.part);
        } else if (c.kind == QLatin1String("row")) {
            auto *view = static_cast<QAbstractItemView *>(w.data());
            const QModelIndex at = view->model() ? view->model()->index(c.part, 0, view->rootIndex()) : QModelIndex();
            view->scrollTo(at);
            settle(40);
            target = view->visualRect(at).intersected(view->viewport()->rect());
            w = view->viewport();
        } else if (c.kind == QLatin1String("number")) {
            auto *box = static_cast<QAbstractSpinBox *>(w.data());
            QStyleOptionSpinBox o;
            o.initFrom(w);
            o.subControls = QStyle::SC_All;
            o.frame = box->hasFrame();
            o.buttonSymbols = box->buttonSymbols();
            o.stepEnabled = QAbstractSpinBox::StepUpEnabled | QAbstractSpinBox::StepDownEnabled;
            target = w->style()->subControlRect(QStyle::CC_SpinBox, &o, QStyle::SC_SpinBoxUp, w);
        } else if (c.kind == QLatin1String("date")) { // (its arrow, which opens the calendar)
            auto *box = static_cast<QDateTimeEdit *>(w.data());
            QStyleOptionComboBox o;
            o.initFrom(w);
            o.editable = true;
            o.frame = box->hasFrame();
            o.subControls = QStyle::SC_All;
            target = w->style()->subControlRect(QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxArrow, w);
        } else if (auto *box = qobject_cast<QComboBox *>(w.data()); box && box->isEditable()) {
            // (a box that can be typed in: its arrow opens the list)
            QStyleOptionComboBox o;
            o.initFrom(w);
            o.editable = true;
            o.frame = box->hasFrame();
            o.subControls = QStyle::SC_All;
            target = w->style()->subControlRect(QStyle::CC_ComboBox, &o, QStyle::SC_ComboBoxArrow, w);
        } else if (auto *b = qobject_cast<QAbstractButton *>(w.data()); b && b->isCheckable() && !b->text().isEmpty() && !b->inherits("QPushButton") && !b->inherits("QToolButton"))
            target.setWidth(qMin(target.width(), b->sizeHint().width()));
        // only what the hand can see of it
        QRect seen = target;
        for (QWidget *up = w->parentWidget(); up; up = up->parentWidget()) {
            seen &= QRect(w->mapFrom(up, QPoint(0, 0)), up->size());
            if (up->isWindow())
                break;
        }
        if (seen.width() < 5 || seen.height() < 5) {
            m_r.notReached << QStringLiteral("%1: nothing of it in sight").arg(name);
            return;
        }
        const QWidget *there = QApplication::widgetAt(w->mapToGlobal(seen.center()));
        if (there && there->window() != w->window() && QApplication::activeModalWidget() == w->window()) {
            m_r.notReached << QStringLiteral("%1: %2 lies over it").arg(name, titleOf(there->window()));
            return;
        }
        measured(c.kind, seen.size(), w, name);

        QString answer; // empty: right
        const QObject guard;
        // (a finger's tap that lasted half a second on a busy machine asked for the menu of what is there. Some of these menus hold the
        // program until they are closed: "Remove" of a place in the window that opens files, A-T04 of 2026-12-23)
        QTimer unasked;
        int stood = 0;
        const int level = m_level;
        QObject::connect(&unasked, &QTimer::timeout, &guard, [&] {
            auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            stood = m && level == m_level ? stood + 1 : 0;
            if (stood < 6)
                return;
            note(QStringLiteral("  %1: its menu came, closed again").arg(name));
            m->close();
        });
        if (c.kind == QLatin1String("row") || c.kind == QLatin1String("tab") || c.kind == QLatin1String("number") || c.kind == QLatin1String("slider"))
            unasked.start(140);
        if (c.kind == QLatin1String("button"))
            answer = button(static_cast<QAbstractButton *>(w.data()), seen, name);
        else if (c.kind == QLatin1String("choice"))
            answer = choice(static_cast<QComboBox *>(w.data()), seen);
        else if (c.kind == QLatin1String("number")) {
            auto *box = static_cast<QAbstractSpinBox *>(w.data());
            const QString before = box->text();
            m_hand.tap(w, seen);
            settle(100);
            if (w && box->text() == before) {
                box->stepUp(); // (a number at its end stays)
                if (box->text() != before)
                    answer = QStringLiteral("the arrow changes nothing (%1)").arg(before);
            }
        } else if (c.kind == QLatin1String("date")) {
            answer = date(static_cast<QDateTimeEdit *>(w.data()), seen);
        } else if (c.kind == QLatin1String("slider")) {
            // (taken by its handle and drawn along, as one does; a tap beside it moves it by a step on some, by nothing on others)
            auto *slider = static_cast<QAbstractSlider *>(w.data());
            const int before = slider->value();
            m_hand.hold(w, handleOf(slider));
            if (w)
                m_hand.slideTo(w, otherEndOf(slider), true);
            settle(100);
            if (w && slider->value() == before)
                answer = QStringLiteral("the slider does not go along (%1)").arg(before);
            else if (w)
                slider->setValue(before);
        } else if (c.kind == QLatin1String("tab")) {
            QPointer<QTabBar> bar = static_cast<QTabBar *>(w.data());
            m_hand.tap(w, seen);
            if (!waitFor([&] { return !bar || bar->currentIndex() == c.part; }, 1500))
                answer = QStringLiteral("the tab in front is %1").arg(plain(bar->tabText(bar->currentIndex())));
        } else if (c.kind == QLatin1String("row")) {
            bool pressed = false;
            auto *view = static_cast<QAbstractItemView *>(c.widget.data());
            QObject::connect(view, &QAbstractItemView::clicked, &guard, [&](const QModelIndex &i) { pressed = pressed || i.row() == c.part; });
            QObject::connect(view, &QAbstractItemView::pressed, &guard, [&](const QModelIndex &i) { pressed = pressed || i.row() == c.part; });
            Watcher watch(this, name);
            m_hand.tap(w, seen);
            waitFor([&] { return pressed || !c.widget; }, 1500);
            if (!pressed)
                answer = QStringLiteral("the row is not chosen");
        } else if (c.kind == QLatin1String("field")) {
            m_hand.tap(w, seen);
            if (!waitFor([&] { return !w || w->hasFocus(); }, 1500))
                answer = QStringLiteral("the field does not take the cursor");
            else if (auto *field = qobject_cast<QLineEdit *>(w); field && !field->isReadOnly())
                answer = typeInto(field);
        }
        settle(60);
        if (answer.isEmpty())
            ++m_r.controlsRight;
        else
            fault(name, answer);
        Q_UNUSED(window)
    }

    // what the writer types after the tap goes into this field (and not into the text behind the window)
    QString typeInto(QLineEdit *line)
    {
        QPointer<QLineEdit> field = line;
        const QString before = field->text();
        const QString digit = before == QLatin1String("5") ? QStringLiteral("6") : QStringLiteral("5"); // (most fields take a digit)
        const QString text = m_text ? m_text->toPlainText() : QString();
        field->selectAll(); // (in a full field there is no room for one more)
        plat::pressKey(digit);
        const bool typed = waitFor([&] { return !field || field->text() != before; }, 1500);
        const bool elsewhere = m_text && m_text->toPlainText() != text;
        QString emptied;
        if (QToolButton *empty = field && typed && field->isClearButtonEnabled() ? field->findChild<QToolButton *>() : nullptr) {
            settle(300); // (it comes slowly)
            m_hand.tap(empty, empty->rect());
            if (!waitFor([&] { return !field || field->text().isEmpty(); }, 1500))
                emptied = QStringLiteral("the button that empties the field does not");
        }
        if (QWidget *popup = QApplication::activePopupWidget(); popup && field && popup != field->window())
            popup->close(); // (what the field offers for it)
        if (field && field->text() != before)
            field->setText(before);
        return elsewhere ? QStringLiteral("what is typed goes into the text of the main window") 
               : !typed  ? QStringLiteral("what is typed does not arrive in the field")
                         : emptied;
    }

    QString button(QAbstractButton *button, const QRect &seen, const QString &name)
    {
        QPointer<QAbstractButton> b = button;
        // what would delete, fetch, install or leave the program: down on it and away again
        static const QRegularExpression risky(QStringLiteral("(Install|Download|Uninstall|Delete|Erase|Remove|Restore|Quit|Exit|Send|Report|Folder|Browser|Website|Update|Get |Restart|Record|Start Sharing|Turn On|Pick Screen Color)"));
        const QObject guard;
        bool clicked = false, pressed = false, menu = false;
        QObject::connect(b, &QAbstractButton::clicked, &guard, [&] { clicked = true; });
        QObject::connect(b, &QAbstractButton::pressed, &guard, [&] { pressed = true; });
        // (... or go on in another program: "Open" of the message after an export)
        const bool leaves = qobject_cast<QMessageBox *>(b->window()) && plain(b->text()) == QLatin1String("Open");
        if (leaves || risky.match(plain(b->text())).hasMatch()) {
            m_hand.tapAndLeave(b, seen, QPoint(seen.center().x(), seen.bottom() + 400), [&] { waitFor([&] { return pressed; }, 1000); });
            settle(150);
            for (int i = 0; i < 8 && QApplication::activePopupWidget(); ++i) // (its menu opens as it goes down: "Send To")
                QApplication::activePopupWidget()->close();
            return !pressed ? QStringLiteral("does not go down under the hand") : clicked ? QStringLiteral("runs although the hand left it") : QString();
        }
        QMenu *own = nullptr;
        if (auto *p = qobject_cast<QPushButton *>(button))
            own = p->menu();
        else if (auto *t = qobject_cast<QToolButton *>(button))
            own = t->popupMode() == QToolButton::InstantPopup ? (t->menu() ? t->menu() : t->defaultAction() ? t->defaultAction()->menu() : nullptr) : nullptr;
        if (own)
            QObject::connect(own, &QMenu::aboutToShow, &guard, [&] { menu = true; });
        QTimer close; // (a button's menu, its own or one made for the moment, may hold the program: closed again after a while)
        int stood = 0;
        const int level = ++m_level;
        QObject::connect(&close, &QTimer::timeout, &guard, [&] {
            auto *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            stood = m && level == m_level ? stood + 1 : 0; // (a menu of the window this button opened is that window's)
            if (stood < 5)
                return;
            menu = true;
            m->close();
        });
        close.start(140);
        Watcher watch(this, name);
        m_hand.tap(b, seen);
        waitFor([&] { return clicked || menu || !b; }, 1800);
        if (m_windowGone) {
            waitFor([&] { return !b || b->window()->isActiveWindow(); }, 1500);
            settle(300);
        }
        m_windowGone = false;
        if (menu)
            waitFor([&] { return !QApplication::activePopupWidget(); }, 1500);
        --m_level;
        settle(120);
        return clicked || menu || !b ? QString() : pressed ? QStringLiteral("goes down and does nothing") : QStringLiteral("nothing happens");
    }

    // a date: its calendar opens, goes on to the next month, and takes a day
    QString date(QDateTimeEdit *box, const QRect &seen)
    {
        QPointer<QDateTimeEdit> d = box;
        const QDateTime before = d->dateTime();
        QPointer<QCalendarWidget> calendar;
        m_hand.tap(d, seen);
        if (!waitFor([&] { return (calendar = QApplication::activePopupWidget() ? QApplication::activePopupWidget()->findChild<QCalendarWidget *>() : nullptr) && calendar->isVisible(); }, 2000))
            return QStringLiteral("its calendar does not open");
        settle(250);
        const int month = calendar->monthShown();
        auto *next = calendar->findChild<QToolButton *>(QStringLiteral("qt_calendar_nextmonth"));
        if (next && next->isEnabled()) {
            m_hand.tap(next, next->rect());
            if (!waitFor([&] { return !calendar || calendar->monthShown() != month; }, 1500))
                return QStringLiteral("the calendar's arrow does not go to the next month");
            settle(200);
        }
        auto *days = calendar ? calendar->findChild<QAbstractItemView *>(QStringLiteral("qt_calendar_calendarview")) : nullptr;
        if (!days)
            return QStringLiteral("the calendar closes before a day is chosen");
        const QModelIndex day = days->model()->index(3, 3); // (a row below the first: always a day of this month)
        const QRect cell = days->visualRect(day).intersected(days->viewport()->rect());
        measured(QStringLiteral("day"), cell.size(), days->viewport(), QStringLiteral("a day of the calendar"));
        m_hand.tap(days->viewport(), cell);
        const bool taken = waitFor([&] { return !d || d->dateTime() != before; }, 1500);
        settle(150);
        if (QWidget *still = QApplication::activePopupWidget())
            still->close();
        if (d)
            d->setDateTime(before);
        return taken ? QString() : QStringLiteral("the day tapped in the calendar is not taken");
    }

    QString choice(QComboBox *box, const QRect &seen)
    {
        QPointer<QComboBox> c = box;
        const int before = c->currentIndex();
        Watcher watch(this, c->objectName());
        m_hand.tap(c, seen);
        if (!waitFor([&] { return !c || c->view()->isVisible(); }, 2000))
            return QStringLiteral("its list does not open");
        if (!c)
            return QString();
        settle(250);
        // another line of the list, one in sight
        QAbstractItemView *v = c->view();
        QList<int> lines;
        for (int i = 0; i < c->count(); ++i) {
            const QModelIndex at = c->model()->index(i, c->modelColumn(), c->rootModelIndex());
            if (i != before && (at.flags() & Qt::ItemIsEnabled) && (at.flags() & Qt::ItemIsSelectable)
                && v->viewport()->rect().adjusted(0, 0, 0, 1).contains(v->visualRect(at)))
                lines << i;
        }
        if (lines.isEmpty()) {
            c->hidePopup();
            settle(150);
            return QString();
        }
        const int want = lines.at(int(m_hand.any(0, lines.size() - 0.001)));
        const QRect row = v->visualRect(c->model()->index(want, c->modelColumn(), c->rootModelIndex()));
        measured(QStringLiteral("line of a choice"), row.size(), v, QString());
        int got = -1;
        const QObject guard;
        QObject::connect(c, &QComboBox::activated, &guard, [&](int i) { got = i; });
        m_hand.tap(v->viewport(), row);
        waitFor([&] { return !c || got >= 0; }, 1800);
        const bool open = c && v->isVisible();
        QString answer;
        if (c && got != want)
            answer = got >= 0 ? QStringLiteral("line %1 is taken, not %2").arg(got).arg(want)
                              : open ? QStringLiteral("line %1: nothing happens").arg(want) : QStringLiteral("line %1: the list closes and nothing is taken").arg(want);
        if (open)
            c->hidePopup();
        settle(100);
        if (c && got >= 0 && before >= 0) { // (as it was)
            c->setCurrentIndex(before);
            emit c->activated(before);
            settle(80);
        }
        return answer;
    }

    // ---- the lists of the report

    void fault(const QString &what, const QString &how, const QString &way = QString())
    {
        const QString line = QStringLiteral("%1: %2 [the hand: %3]").arg(what, how, way.isEmpty() ? m_hand.way() : way);
        m_r.faults << line;
        note(QStringLiteral("  FAULT ") + line);
        note(QStringLiteral("        the program was given: ") + m_given.text());
        // (the screen itself: a window may be drawn in one place and take its taps in another)
        if (m_pictures < 3)
            screenPicture(QStringLiteral("fault-%1").arg(++m_pictures, 2, 10, QLatin1Char('0')));
    }

    // the size of a target on a 12.7-inch tablet of 2,944 x 1,840 pixels (273 to the inch) with 2 pixels a unit
    void measured(const QString &kind, const QSize &size, QWidget *, const QString &name)
    {
        const double mm = 2 * 25.4 / 273;
        const QSizeF s(size.width() * mm, size.height() * mm);
        QSizeF &least = m_r.sizes[kind];
        if (least.isEmpty() || qMin(s.width(), s.height()) < qMin(least.width(), least.height()))
            least = s;
        if (qMin(s.width(), s.height()) < 4.0 && !name.isEmpty())
            m_r.small << QStringLiteral("%1 (%2 x %3 mm)").arg(name).arg(s.width(), 0, 'f', 1).arg(s.height(), 0, 'f', 1);
    }

public:
    bool m_holdTitle = false; // the opener keeps the hand on the title
    bool m_firstHeld = false; // the hand is still down in the menus
    bool m_ready = false;     // the program was made ready before the menu was asked for

private:
    MainWindow *m_w;
    Hand &m_hand;
    Report &m_r;
    QString m_project, m_path;
    Links *m_links = nullptr;
    QElapsedTimer m_end;
    qint64 m_limit = 1500000;
    QSet<QString> m_walked;
    QHash<QString, QSet<QString>> m_done; // by window: the things tried
    bool m_onceMore = false;
    QList<QObject *> m_watchers;
    bool m_windowGone = false; // a window closed: a hand takes a moment before it goes on in the one below
    int m_level = 0; // the buttons whose windows are open, one from the other
    QPointer<TextEditor> m_text; // the page the hand works on
    Given m_given;
    int m_windowsSeen = 0, m_depth = 0, m_pictures = 0;
};

quint32 seedOfRun()
{
    if (qEnvironmentVariableIsSet("QB_CS_SEED"))
        return ctx().seed;
    return quint32(QDateTime::currentSecsSinceEpoch() % 1000000);
}

void finish(const QString &id, const Report &r, Tool tool, quint32 seed, int left)
{
    QJsonObject sizes;
    for (auto it = r.sizes.cbegin(); it != r.sizes.cend(); ++it)
        sizes.insert(it.key(), QStringLiteral("%1 x %2 mm").arg(it.value().width(), 0, 'f', 1).arg(it.value().height(), 0, 'f', 1));
    fact(id, QJsonObject{{"tool", nameOf(tool)}, {"seed", double(seed)}, {"entries", r.entries}, {"entries off", r.entriesOff}, {"entries right", r.right},
                         {"windows", r.windows}, {"controls", r.controls}, {"controls right", r.controlsRight}, {"least sizes on a 12.7-inch tablet", sizes},
                         {"under 4 mm", QJsonArray::fromStringList(r.small.mid(0, 60))}, {"not reached", QJsonArray::fromStringList(r.notReached.mid(0, 60))},
                         {"faults", QJsonArray::fromStringList(r.faults.mid(0, 80))}});
    note(QStringLiteral("%1, seed %2: %3 entries, %4 off, %5 right; %6 windows with %7 things, %8 right; %9 not reached; %10 under 4 mm")
             .arg(nameOf(tool)).arg(seed).arg(r.entries).arg(r.entriesOff).arg(r.right).arg(r.windows).arg(r.controls).arg(r.controlsRight)
             .arg(r.notReached.size()).arg(r.small.size()));
    for (const QString &s : r.notReached)
        note(QStringLiteral("  not reached: ") + s);
    for (const QString &s : r.small)
        note(QStringLiteral("  small: ") + s);
    check(left == 0, QStringLiteral("every entry had its turn"), QStringLiteral("%1 left when the time was over").arg(left));
    check(r.faults.isEmpty(), QStringLiteral("with the %1 every entry and every button does what it is there for (seed %2)").arg(nameOf(tool)).arg(seed),
          QStringLiteral("%1 faults: %2").arg(r.faults.size()).arg(r.faults.mid(0, 6).join(QLatin1String(" || "))));
}

QToolButton *buttonOf(QWidget *in, const QString &text)
{
    for (QToolButton *b : in->findChildren<QToolButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

CompositionWindow *focusWindow()
{
    for (QWidget *t : QApplication::topLevelWidgets())
        if (auto *c = qobject_cast<CompositionWindow *>(t); c && c->isVisible())
            return c;
    return nullptr;
}

// from the menu bar into focus mode and out again, all by hand
void focusRound(MainWindow *w, Hand &hand, const QString &who, int round)
{
    QMenuBar *bar = w->menuBar();
    int told = 0; // (each line names only what the hand did since the last one)
    const auto did = [&] { const QString way = hand.way().mid(told); told = hand.way().size(); return way; };
    QAction *entry = action(w, QStringLiteral("composition"));
    QPointer<QMenu> menu;
    for (QAction *a : bar->actions())
        if (a->menu() && a->menu()->actions().contains(entry)) {
            menu = a->menu();
            hand.tap(bar, bar->actionGeometry(a));
        }
    waitFor([&] { return menu && menu->isVisible(); }, 2500);
    settle(150);
    if (menu)
        hand.tap(menu, menu->actionGeometry(entry));
    waitFor([] { return focusWindow(); }, 4000);
    settle(1500);
    QPointer<CompositionWindow> c = focusWindow();
    check(c, who + QStringLiteral("View > Focus Mode opens it"), did());
    if (!c)
        return;
    const qreal r = c->devicePixelRatioF();
    const QPoint corner = plat::droid::onScreen(c, c->mapToGlobal(QPoint(0, 0)));
    const QSize all = c->screen()->size() * r, has(qRound(c->width() * r), qRound(c->height() * r));
    check(corner.manhattanLength() <= 3 && qAbs(all.width() - has.width()) <= 3 && qAbs(all.height() - has.height()) <= 3,
          who + QStringLiteral("it fills the screen, no menu bar above it"),
          QStringLiteral("it begins at %1,%2 and has %3x%4 of %5x%6").arg(corner.x()).arg(corner.y()).arg(has.width()).arg(has.height()).arg(all.width()).arg(all.height()));
    if (round == 0)
        outsideSteps({QStringLiteral("screen focus-%1").arg(nameOf(hand.tool()))}, 60000);

    QToolButton *typewriter = buttonOf(c, QStringLiteral("Typewriter")), *inspector = buttonOf(c, QStringLiteral("Inspector")),
                *leave = buttonOf(c, QStringLiteral("Exit (Esc)"));
    auto *view = c->findChild<TextColumnView *>();
    check(typewriter && inspector && leave && view, who + QStringLiteral("its control bar is made"));
    if (!typewriter || !inspector || !leave || !view)
        return;
    QWidget *controls = leave->parentWidget();
    const auto seen = [&] { return c && controls->isVisible(); };
    const bool mouse = hand.tool() == Tool::Mouse;
    // the lowest part of the window, left of the middle (a hand taps where there is room)
    const auto edge = [&] { return QRect(c->width() / 4, c->height() - 40, c->width() / 2, 40); };
    const auto text = [&] { return QRect(c->width() / 2 - 100, c->height() / 4, 200, c->height() / 4); };
    const auto callBar = [&] {
        if (mouse)
            hand.comeNear(c, edge());
        else
            hand.tap(c, edge());
        return waitFor(seen, 1500);
    };

    check(!seen(), who + QStringLiteral("the bar is not in the way at first"));
    check(callBar(), who + (mouse ? QStringLiteral("the mouse at the lower edge shows the bar") : QStringLiteral("a tap at the lower edge shows the bar")), did());
    settle(4000);
    check(seen(), who + QStringLiteral("it is still there four seconds later"));
    check(!QGuiApplication::inputMethod()->isVisible(), who + QStringLiteral("the tap for the bar opens no on-screen keyboard"));
    if (!seen())
        controls->show(); // (what follows is looked at all the same)
    if (round == 0)
        outsideSteps({QStringLiteral("screen focus-%1-bar").arg(nameOf(hand.tool()))}, 60000);

    for (QToolButton *b : {typewriter, inspector}) {
        const bool was = b->isChecked();
        hand.tap(b, b->rect());
        check(b->isChecked() != was && seen(), who + QStringLiteral("%1 takes the tap, the bar stays").arg(b->text()), did());
        settle(300);
        hand.tap(b, b->rect());
        check(b->isChecked() == was && seen(), who + QStringLiteral("... and the next one"), did());
    }
    auto *zoom = controls->findChild<QComboBox *>();
    if (zoom) {
        const int want = zoom->currentIndex() == 2 ? 3 : 2;
        hand.tap(zoom, zoom->rect());
        const bool open = waitFor([&] { return zoom->view()->isVisible(); }, 1500);
        settle(500);
        if (open)
            hand.tap(zoom->view()->viewport(), zoom->view()->visualRect(zoom->model()->index(want, 0)) & zoom->view()->viewport()->rect());
        settle(300);
        check(open && zoom->currentIndex() == want && !zoom->view()->isVisible(), who + QStringLiteral("the zoom list opens and takes the choice"),
              QStringLiteral("open %1, still open %2, now %3; %4").arg(open).arg(zoom->view()->isVisible()).arg(zoom->currentText(), did()));
        if (mouse) // (the entry lay above the edge, and the bar goes with the pointer)
            check(callBar(), who + QStringLiteral("... and the bar comes again"));
        else
            check(seen(), who + QStringLiteral("... and the bar stays"));
        zoom->setCurrentIndex(0);
        emit zoom->activated(0);
        settle(200);
    }
    for (QSlider *s : controls->findChildren<QSlider *>()) {
        const int was = s->value();
        hand.hold(s, handleOf(s));
        hand.slideTo(s, otherEndOf(s), true);
        check(s->value() != was && seen(), who + QStringLiteral("a slider goes along, the bar stays"), QStringLiteral("from %1 to %2; %3").arg(was).arg(s->value()).arg(did()));
        s->setValue(was);
        // (a hand that drags wanders: the mouse 160 px above the lower edge, with the slider held. The Linux line found it, c271c6f9)
        if (mouse) {
            hand.hold(s, handleOf(s));
            hand.slideTo(c, QRect(s->mapTo(c, handleOf(s).center()).x() + 20, c->height() - 170, 20, 20), false);
            settle(700);
            check(s->isSliderDown() && seen(), who + QStringLiteral("a slider that is held keeps the bar, also with the mouse far above it"), did());
            hand.slideTo(s, handleOf(s), true);
            s->setValue(was);
        }
    }

    if (mouse)
        hand.comeNear(c, text());
    else
        hand.tap(view->viewport(), QRect(view->viewport()->width() / 2 - 100, view->viewport()->height() / 4, 200, 60));
    check(waitFor([&] { return !seen(); }, 1500), who + QStringLiteral("beside the bar: it goes"), did());
    settle(1200);
    if (!mouse) // (the tap in the text may have opened the on-screen keyboard: the bar comes above it)
        note(who + QStringLiteral("the on-screen keyboard is %1, the window %2 high").arg(QGuiApplication::inputMethod()->isVisible() ? QStringLiteral("open") : QStringLiteral("closed")).arg(c ? c->height() : 0));

    if (hand.tool() == Tool::Pen && round == 1) {
        hand.comeNear(c, edge()); // (as reported: the pen above the edge shows the bar, then it taps Exit)
        check(waitFor(seen, 1500), who + QStringLiteral("the pen above the lower edge shows the bar"), did());
    } else {
        check(callBar(), who + QStringLiteral("the bar comes again"), did());
    }
    if (!c)
        return;
    hand.tap(leave, leave->rect());
    const bool gone = waitFor([&] { return !c || !c->isVisible(); }, 2500);
    check(gone, who + QStringLiteral("a tap on Exit ends focus mode"), did());
    if (c)
        c->close();
    settle(1200);
    // the menus of the main window answer again
    menu = nullptr;
    for (QAction *a : bar->actions())
        if (a->menu() && a->menu()->actions().contains(entry)) {
            menu = a->menu();
            hand.tap(bar, bar->actionGeometry(a));
        }
    check(waitFor([&] { return menu && menu->isVisible(); }, 2500), who + QStringLiteral("the menu bar answers after it"), did());
    if (menu)
        menu->close();
    QGuiApplication::inputMethod()->hide();
    settle(500);
}
} // namespace

// A pen comes back to the glass from the side, over the first of three open menus: the third one stays open, and the pen's tap reaches its
// entry (A-P06 of 2026-12-22: "Folder (Cyan)" of Change Icon > More Icons made a duplicate, the first menu's entry below it).
void passOverRound(MainWindow *w, Hand &hand)
{
    hand.begin(QStringLiteral("over the first menu"));
    QMenuBar *bar = w->menuBar();
    const auto entry = [](const QList<QAction *> &actions, const char *name) -> QAction * {
        for (QAction *a : actions)
            if (a->menu() && a->isVisible() && plain(a->text()) == QLatin1String(name))
                return a;
        return nullptr;
    };
    QAction *view = entry(bar->actions(), "View"), *bars = view ? entry(view->menu()->actions(), "Toolbars") : nullptr,
            *size = bars ? entry(bars->menu()->actions(), "Toolbar Size") : nullptr;
    check(size, QStringLiteral("(View > Toolbars > Toolbar Size is there)"));
    if (!size)
        return;
    QPointer<QMenu> first = view->menu(), second = bars->menu(), third = size->menu();
    const auto open = [&](QWidget *in, const QRect &at, const QPointer<QMenu> &menu) {
        hand.tap(in, at);
        waitFor([&] { return menu && menu->isVisible(); }, 2500);
        settle(150);
    };
    open(bar, bar->actionGeometry(view), first);
    open(first, first->actionGeometry(bars), second);
    open(second, second->actionGeometry(size), third);
    const bool all = first->isVisible() && second->isVisible() && third->isVisible();
    check(all, QStringLiteral("(three menus are open)"), hand.way());
    QRect free; // (an entry of the first menu that the others do not cover)
    for (QAction *a : first->actions()) {
        const QRect r = first->actionGeometry(a), g(first->mapToGlobal(r.topLeft()), r.size());
        if (!a->isSeparator() && a != bars && first->rect().contains(r) && !g.intersects(second->geometry()) && !g.intersects(third->geometry()))
            free = r;
    }
    QAction *now = nullptr; // (the size there is now: nothing changes)
    for (QAction *a : third->actions())
        if (a->isChecked())
            now = a;
    check(free.isValid() && now, QStringLiteral("(a place on the first menu, and the size that is set)"));
    if (all && free.isValid() && now) {
        hand.comeNear(first, free);
        check(third->isVisible(), QStringLiteral("the pen passes over the first menu: the third one stays open"), hand.way());
        // (Qt gives a submenu that the pointer has left a second: where that ended while the pen was above the first menu, everything from the
        // second one on closed just before the tap, A-P06 of 2026-12-23)
        settle(1300);
        check(third->isVisible(), QStringLiteral("... also a second later"), hand.way());
        // (the same beside all menus: A-P24 of 2026-12-30, "Blue TV" of Change Icon > TV. A mouse there closes them, as on a PC)
        const QPoint corner(w->width() - 80, w->height() - 80);
        const QRect beside(corner, QSize(30, 30)), there(w->mapToGlobal(corner), beside.size());
        if (hand.tool() == Tool::Pen && !there.intersects(first->geometry()) && !there.intersects(second->geometry()) && !there.intersects(third->geometry())) {
            hand.comeNear(w, beside);
            settle(1300);
            check(second->isVisible() && third->isVisible(), QStringLiteral("... and while the pen is beside all menus for a second"), hand.way());
        }
        bool ran = false;
        const QObject guard;
        QObject::connect(now, &QAction::triggered, &guard, [&] { ran = true; });
        if (third->isVisible())
            hand.tap(third, third->actionGeometry(now));
        check(waitFor([&] { return ran; }, 2500), QStringLiteral("... and its tap there reaches the entry"), hand.way());
    }
    settle(300);
}

// Qt's own list of the open menus: what comes from a mouse goes to the last one in it. A-X15 of 2026-12-23: the Help menu stood last there
// although "Add-ons and Updates" was open before it, and the click on that menu's entry closed both; the menu that was closed out of its
// turn kept the keys, and the next right click opened nothing. How Qt comes to that depends on the moment, so both are made here.
void menuOrderRound(MainWindow *w, Hand &hand)
{
    hand.begin(QStringLiteral("the order of the menus"));
    QMenu below(QStringLiteral("Below")), front(QStringLiteral("Front"));
    QList<QAction *> rows;
    for (int i = 0; i < 6; ++i)
        rows << front.addAction(QStringLiteral("Entry number %1 of the front menu").arg(i + 1));
    QAction *way = below.addMenu(&front);
    for (int i = 0; i < 6; ++i)
        below.addAction(QStringLiteral("Below %1").arg(i + 1));
    QString ran;
    for (QMenu *m : {&below, &front})
        QObject::connect(m, &QMenu::triggered, m, [&](QAction *a) { ran = a->text(); });
    below.popup(w->mapToGlobal(QPoint(300, 200)));
    waitFor([&] { return below.isVisible(); }, 2500);
    settle(400);
    hand.tap(&below, below.actionGeometry(way));
    waitFor([&] { return front.isVisible(); }, 2500);
    settle(900);
    check(below.isVisible() && front.isVisible(), QStringLiteral("(two menus are open)"), hand.way());
    if (below.windowHandle() && front.isVisible()) {
        // (the front menu has the keys, or its press would put it in front)
        QWindowSystemInterface::handleFocusWindowChanged(front.windowHandle());
        settle(200);
        QGuiApplicationPrivate::activatePopup(below.windowHandle());
        hand.tap(&front, front.actionGeometry(rows[3]));
        check(waitFor([&] { return !ran.isEmpty(); }, 2500) && ran == rows[3]->text(), QStringLiteral("a tap in the front menu runs its entry, whichever menu Qt has last"),
              ran + QStringLiteral("; ") + hand.way());
    }
    front.close();
    below.close();
    settle(600);

    QDialog pad(w);
    pad.setObjectName(QStringLiteral("menuPad"));
    pad.resize(400, 300);
    auto *box = new QVBoxLayout(&pad);
    auto *page = new QLabel(QStringLiteral("a page with a menu"), &pad);
    page->setContextMenuPolicy(Qt::CustomContextMenu);
    box->addWidget(page);
    bool asked = false;
    QObject::connect(page, &QWidget::customContextMenuRequested, &pad, [&] { asked = true; });
    pad.show();
    waitFor([&] { return pad.isActiveWindow(); }, 4000);
    settle(400);
    front.grabKeyboard(); // (as Qt leaves it)
    hand.askMenu(page, page->rect().adjusted(60, 60, -60, -60));
    check(waitFor([&] { return asked; }, 2500), QStringLiteral("a menu that is closed takes nothing: the page behind it is asked for its menu"), hand.way());
    front.releaseKeyboard();
    pad.close();
    settle(400);
}

// A style chosen in the Styles window stays chosen when its help text comes and goes (A-P11 of 2026-12-22: the main window had the keys
// after that, the list went back to the style at the cursor, and Delete, Edit and Apply meant that one).
void stylesRound(MainWindow *w, Hand &hand)
{
    hand.begin(QStringLiteral("the Styles window"));
    if (QAction *a = action(w, QStringLiteral("stylesPanel")))
        a->trigger();
    QPointer<QWidget> panel;
    waitFor([&] {
        for (QWidget *t : QApplication::topLevelWidgets())
            if (t->objectName() == QLatin1String("stylesPanel") && t->isVisible())
                panel = t;
        return !panel.isNull();
    }, 2500);
    settle(400);
    auto *list = panel ? panel->findChild<QListWidget *>() : nullptr;
    check(list && list->count() > 6, QStringLiteral("(the Styles window is open)"));
    if (list && list->count() > 6) {
        const int row = 5;
        const QRect at = list->visualItemRect(list->item(row));
        hand.tap(list->viewport(), at);
        check(waitFor([&] { return panel && list->currentRow() == row; }, 1500), QStringLiteral("a tap chooses a style in the Styles window"), hand.way());
        hand.comeNear(list->viewport(), at);
        const bool came = panel && waitFor([] { return QToolTip::isVisible(); }, 2500);
        note(came ? QStringLiteral("(its help text comes)") : QStringLiteral("(no help text came)"));
        if (panel)
            hand.comeNear(panel, QRect(panel->width() / 2 - 10, panel->height() - 12, 20, 8));
        waitFor([] { return !QToolTip::isVisible(); }, 2500);
        QToolTip::hideText();
        settle(600);
        check(panel && list->currentRow() == row, QStringLiteral("... and it stays chosen when its help text comes and goes"),
              QStringLiteral("row %1, not %2; the active window: %3; %4").arg(panel ? list->currentRow() : -1).arg(row)
                  .arg(QApplication::activeWindow() ? QApplication::activeWindow()->objectName() : QStringLiteral("none"), hand.way()));
    }
    if (panel)
        panel->close();
    settle(300);
}

// how long the pointer was over the arrow of a choice's long list, as the program had it
class ArrowWatch : public QObject
{
public:
    ArrowWatch() { qApp->installEventFilter(this); }
    qint64 longest = 0;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o->inherits("QComboBoxPrivateScroller")) {
            if (e->type() == QEvent::Enter)
                m_since.start();
            else if (e->type() == QEvent::Leave && m_since.isValid())
                longest = qMax(longest, m_since.elapsed());
        }
        return false;
    }

private:
    QElapsedTimer m_since;
};

// A slow tap on the first line in sight of a long list takes that line (A-P01 of 2026-12-22: the pen's smallest move was a drag for Qt,
// the list scrolled below it, and the font above the one meant was chosen; after half a second it was one six lines up).
void firstLineRound(MainWindow *w, Hand &hand)
{
    hand.begin(QStringLiteral("the first line in sight"));
    QDialog window(w);
    window.setObjectName(QStringLiteral("firstLine"));
    window.setWindowTitle(QStringLiteral("Lines"));
    auto *rows = new QVBoxLayout(&window);
    auto *choice = new QComboBox(&window);
    auto *list = new QListWidget(&window);
    for (int i = 0; i < 300; ++i) {
        choice->addItem(QStringLiteral("Line %1").arg(i));
        list->addItem(QStringLiteral("Line %1").arg(i));
    }
    choice->setCurrentIndex(200);
    rows->addWidget(choice);
    rows->addWidget(list);
    window.resize(400, 300);
    window.show();
    settle(800);
    list->scrollToItem(list->item(200), QAbstractItemView::PositionAtTop);
    settle(300);
    const auto first = [](const QAbstractItemView *v, int count, QRect *at) {
        for (int i = 0; i < count; ++i) {
            const QRect r = v->visualRect(v->model()->index(i, 0));
            if (r.height() > 0 && r.top() >= 0 && r.bottom() < v->viewport()->height()) {
                *at = r;
                return i;
            }
        }
        return -1;
    };
    const int hold = hand.tool() == Tool::Finger ? 450 : 500; // (a finger that rests for half a second asks for a menu)
    QRect at;
    int want = first(list, list->count(), &at);
    check(want > 100, QStringLiteral("(a list of 300 lines, somewhere in the middle)"), QString::number(want));
    hand.slowTap(list->viewport(), QPointF(at.left() + 40, at.top() + 5), hold);
    settle(300);
    check(list->currentRow() == want && first(list, list->count(), &at) == want, QStringLiteral("a slow tap on the first line in sight of a list takes that line, and the list stays"),
          QStringLiteral("line %1 is taken, not %2; the first in sight is now %3; %4").arg(list->currentRow()).arg(want).arg(first(list, list->count(), &at)).arg(hand.way()));
    hand.tap(choice, choice->rect());
    waitFor([&] { return choice->view()->isVisible(); }, 2500);
    settle(400);
    want = first(choice->view(), choice->count(), &at);
    check(choice->view()->isVisible() && want > 100, QStringLiteral("(the list of a choice with 300 lines)"), QString::number(want));
    int got = -1;
    const QObject guard;
    QObject::connect(choice, &QComboBox::activated, &guard, [&](int i) { got = i; });
    if (choice->view()->isVisible())
        hand.slowTap(choice->view()->viewport(), QPointF(at.left() + 60, at.top() + 5), hold);
    waitFor([&] { return got >= 0; }, 1500);
    check(got == want, QStringLiteral("a slow tap on the first line in sight of a choice takes that line"), QStringLiteral("line %1 is taken, not %2; %3").arg(got).arg(want).arg(hand.way()));
    choice->hidePopup();
    // A pen comes down to that line from above, over the arrow that scrolls the list (A-P02 of 2026-12-23: the list moved on by a line just
    // before the tap). The arrow still scrolls when the pen rests on it, and only then. And the list opens at the line that is chosen, also when
    // the pen still moves as it opens (A-P15 of 2026-12-23: it opened at its top) and when it was closed without a choice before (Qt opens it
    // at the line that was lit last).
    if (hand.tool() == Tool::Pen) {
        int opened = 0, quick = 0, moved = 0, runs = 0;
        QString what;
        ArrowWatch watch;
        for (int i = 0; i < 6; ++i) {
            settle(300);
            if (i == 3)
                choice->setCurrentIndex(200); // (the times before and after it, the list was closed without a choice)
            hand.tap(choice, choice->rect());
            waitFor([&] { return choice->view()->isVisible(); }, 2500);
            settle(400);
            QWidget *lines = choice->view()->viewport();
            QWidget *arrow = nullptr;
            for (QWidget *a : choice->view()->window()->findChildren<QWidget *>())
                if (a->inherits("QComboBoxPrivateScroller") && a->isVisible() && a->mapToGlobal(QPoint()).y() < lines->mapToGlobal(QPoint()).y())
                    arrow = a;
            want = first(choice->view(), choice->count(), &at);
            const QScrollBar *bar = choice->view()->verticalScrollBar();
            note(QStringLiteral("(opened: %1, %2 x %3 at %4, the choice's line is %5, the first in sight %6 at %7, the arrow is %8 high; the list is at %9)")
                     .arg(choice->view()->isVisible() ? QStringLiteral("yes") : QStringLiteral("no")).arg(lines->width()).arg(lines->height())
                     .arg(lines->mapToGlobal(QPoint()).y()).arg(choice->currentIndex()).arg(want).arg(at.top()).arg(arrow ? arrow->height() : 0)
                     .arg(QStringLiteral("%1 of %2").arg(bar->value()).arg(bar->maximum())));
            const QRect chosen = choice->view()->visualRect(choice->model()->index(choice->currentIndex(), 0));
            if (!choice->view()->isVisible() || chosen.top() < 0 || chosen.bottom() >= lines->height() || !arrow) {
                choice->hidePopup();
                continue;
            }
            ++opened;
            const double x = at.left() + 60;
            const QPointF over = lines->mapFromGlobal(arrow->mapToGlobal(QPointF(x, arrow->height() / 2.0))); // (how thick it is differs from system to system)
            const QPointF beside = over + QPointF(1, 0);
            watch.longest = 0;
            hand.hover(lines, {over, beside, over, beside, QPointF(x, 2), QPointF(x, at.top() + 5)}, 220);
            settle(200);
            const int after = first(choice->view(), choice->count(), &at);
            settle(500);
            const int later = first(choice->view(), choice->count(), &at);
            const bool passed = watch.longest >= 110 && watch.longest < 320; // (a busy machine makes it a rest)
            quick += passed;
            moved += passed && after != want;
            runs += later != after;
            what += QStringLiteral("over the arrow for %1 ms: line %2, then %3, then %4; ").arg(watch.longest).arg(want).arg(after).arg(later);
            if (i == 5) {
                want = later;
                hand.hover(lines, {over, beside, over, beside}, 900);
                settle(400);
                check(first(choice->view(), choice->count(), &at) < want, QStringLiteral("a pen that rests on the arrow of a long list scrolls it"),
                      QStringLiteral("the first line is %1, it was %2").arg(first(choice->view(), choice->count(), &at)).arg(want));
            }
            choice->hidePopup();
        }
        note(QLatin1Char('(') + what + QLatin1Char(')'));
        check(opened == 6, QStringLiteral("the long list opens at the line that is chosen, six times"), QStringLiteral("%1 times; %2").arg(opened).arg(hand.way()));
        check(moved == 0, QStringLiteral("a pen that passes over the arrow does not scroll the list (%1 passes)").arg(quick), what);
        check(runs == 0, QStringLiteral("... and the list stands still when the pen has left the arrow"), what);
    }
    window.close();
    settle(300);
}

// A finger that comes down on the lower edge of a button and rolls over it as it lifts has tapped the button, also on a page that can be
// scrolled, where a press waits until it is clear that it is no swipe (A-T11 of 2026-12-23: Paste Server Code... in Options)
void buttonEdgeRound(MainWindow *w, Hand &hand)
{
    hand.begin(QStringLiteral("the edge of a button"));
    QDialog window(w);
    window.setObjectName(QStringLiteral("buttonEdge"));
    window.setWindowTitle(QStringLiteral("Buttons"));
    auto *rows = new QVBoxLayout(&window);
    auto *fixed = new QPushButton(QStringLiteral("On the window"), &window);
    auto *area = new QScrollArea(&window);
    auto *page = new QWidget;
    auto *lines = new QVBoxLayout(page);
    QPushButton *moving = nullptr;
    for (int i = 0; i < 30; ++i) {
        auto *b = new QPushButton(QStringLiteral("On the page %1").arg(i), page);
        lines->addWidget(b);
        lines->addSpacing(14);
        if (i == 2)
            moving = b;
    }
    area->setWidget(page);
    rows->addWidget(fixed);
    rows->addSpacing(14);
    rows->addWidget(area);
    window.resize(400, 400);
    window.show();
    settle(900);
    for (QPushButton *b : {fixed, moving}) {
        int clicks = 0;
        const QObject guard;
        QObject::connect(b, &QPushButton::clicked, &guard, [&] { ++clicks; });
        hand.tapFromTo(b, QPointF(b->width() / 2.0, b->height() - 2), QPointF(b->width() / 2.0 + 1, b->height() + 3), 130);
        waitFor([&] { return clicks > 0; }, 1500);
        check(clicks == 1 && !b->isDown(), QStringLiteral("a finger that rolls over the edge of a button taps it: %1").arg(b->text()), QStringLiteral("%1 clicks; %2").arg(clicks).arg(hand.way()));
        settle(600);
    }
    window.close();
    settle(300);
}

// Focus mode (reported on 2026-12-22): the menu bar of the window behind it stood at its top and did nothing; its control bar came
// neither with a finger nor with a pen's tap, and went when the pen tapped, so that Exit could not be used. Here: it fills the screen;
// a tap at the lower edge brings the bar up, and it is still there four seconds later; each of its buttons, lists and sliders takes a
// tap; a tap in the text sends it away; Exit ends focus mode and the menus work again. A pen also points at the bar first and then
// taps Exit, as reported. A mouse finds the bar at the edge and loses it when it goes away, as on a computer.
void focusCase()
{
    QLoggingCategory::setFilterRules(QStringLiteral("qb.fingers.debug=true")); // (hand-log.txt: every way down and up of the pen)
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    settle(1200);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    Report report;
    const QString only = qEnvironmentVariable("QB_CS_ONLY"); // (finger, pen or mouse: that one alone, to look at a fault once more)
    for (Tool tool : {Tool::Finger, Tool::Pen, Tool::Mouse}) {
        if (!only.isEmpty() && only != nameOf(tool))
            continue;
        Hand hand(tool, seed);
        Walk walk(w, hand, report, projectPathOf(w->project()));
        for (int round = 0; round < 3; ++round) {
            const QString who = QStringLiteral("%1, round %2: ").arg(nameOf(tool)).arg(round + 1);
            step(who + QStringLiteral("focus mode"));
            heartbeat();
            walk.prepare();
            hand.begin(QStringLiteral("focus mode %1").arg(round));
            focusRound(w, hand, who, round);
        }
        hand.leave();
    }
    outsideSteps({QStringLiteral("ime off")}, 30000);
    settle(800);
    finishProject(w);
    dropWindow(w);
}

// The entries of the menu bar's menus, dealt out to `parts` runs of about the same length (whole submenus together would leave one run
// with all of Documents' icons).
void handsCase(int toolNumber, int part, int parts)
{
    const Tool tool = Tool(toolNumber);
    QLoggingCategory::setFilterRules(QStringLiteral("qb.fingers.debug=true"));
    outsideSteps({QStringLiteral("ime off"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true); // (the walk answers each window itself, also one it stays in for longer)
    const QString project = fixtureCopy(QStringLiteral("fx1-qb"));
    MainWindow *w = openWindow(project);
    if (!w || !w->project())
        return;
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    waitFor([w] { return w->devicePixelRatioF() > 1.9 && w->width() > 1400; }, 15000);
    settle(1200);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    Hand hand(tool, seed);
    Report report;
    Walk walk(w, hand, report, projectPathOf(w->project()));
    walk.limit(1200000);
    walk.prepare();
    // (the hand's first touch of a run is a slow one, the parts of the program that send it are only being loaded: a tap became
    // Android's long press. It goes into the text and counts for nothing)
    walk.warmUp();
    walk.prepare();
    if (tool == Tool::Pen) {
        passOverRound(w, hand);
        walk.prepare();
        stylesRound(w, hand);
        walk.prepare();
    }
    firstLineRound(w, hand);
    walk.prepare();
    menuOrderRound(w, hand);
    walk.prepare();
    if (tool == Tool::Finger) {
        buttonEdgeRound(w, hand);
        walk.prepare();
    }
    QList<QStringList> all, mine;
    for (QAction *a : w->menuBar()->actions())
        if (a->menu() && a->isVisible())
            Walk::entriesOf(a->menu(), {plain(a->text())}, &all);
    for (const QString &place : Walk::places())
        all += walk.entriesAt(place);
    // (QB_CS_ONLY: only the entries whose way through the menus fits this pattern, to look at a fault once more)
    const QRegularExpression only(qEnvironmentVariable("QB_CS_ONLY"));
    for (int i = 0; i < all.size(); ++i)
        if (only.pattern().isEmpty() ? i % parts == part : only.match(all[i].join(QLatin1String(" > "))).hasMatch())
            mine << all[i];
    step(QStringLiteral("%1 of %2 entries of the menu bar's menus with the %3").arg(mine.size()).arg(all.size()).arg(nameOf(tool)));
    int left = 0;
    for (const QStringList &path : std::as_const(mine)) {
        if (walk.late()) {
            ++left;
            continue;
        }
        heartbeat();
        if (path.first().startsWith(QLatin1Char('('))) {
            walk.entryAt(path);
            continue;
        }
        walk.entry(path, [&]() -> QMenu * {
            QMenuBar *bar = w->menuBar();
            for (QAction *a : bar->actions()) {
                if (!a->menu() || plain(a->text()) != path.first())
                    continue;
                QPointer<QMenu> m = a->menu();
                if (walk.m_holdTitle)
                    hand.hold(bar, bar->actionGeometry(a));
                else
                    hand.tap(bar, bar->actionGeometry(a));
                walk.m_firstHeld = walk.m_holdTitle;
                if (!waitFor([&] { return m && m->isVisible(); }, 2500))
                    return nullptr;
                settle(120);
                return m;
            }
            return nullptr;
        });
    }
    hand.leave();
    walk.prepare();
    leaveWindowsOpen(false);
    finish(QStringLiteral("hands %1 %2").arg(nameOf(tool)).arg(part + 1), report, tool, seed, left);
    dropWindow(w);
}

// ================================================================ A-W08 a window that opens is on the screen
// (Android 0.109.2) A-T19 of the full run of 2026-12-23 on c27a9fd: the Fonts window of a style was open for the program and not on the screen, and
// no tap reached it. The same window opened 12,864 times more was there each time. The check that came for it then found submenus that stayed
// hidden (run 51364724093): what Qt tells a new view gets lost when Android takes the view in at that moment (WindowOnScreen.java). Here a
// finger opens the Fonts window for a while, windows are taken off the screen in the ways Android can have them there, and new ones are told
// nothing: the program finds that and puts them right, and a submenu that opens as it looks is left alone.
namespace {
// The Fonts window holds the program while it is open (the tap that opened it is not over yet): a timer looks at it and closes it.
class FontsWatch : public QObject
{
public:
    FontsWatch(Hand &hand, QStringList *bad) : m_hand(hand), m_bad(bad)
    {
        m_timer.setInterval(40);
        connect(&m_timer, &QTimer::timeout, this, [this] { look(); });
        m_timer.start();
    }
    int seen = 0;

private:
    void look()
    {
        QPointer<QDialog> d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d || d->objectName() != QLatin1String("fontDialog") || !d->isVisible()) {
            m_since.invalidate();
            return;
        }
        if (!m_since.isValid()) {
            m_since.start();
            m_wait = int(m_hand.any(330, 700));
        }
        if (m_since.elapsed() < m_wait)
            return;
        m_timer.stop();
        ++seen;
        if (const QString state = onScreenState(d); !state.isEmpty())
            *m_bad << QStringLiteral("%1 ms after it was opened: %2").arg(m_wait).arg(state);
        auto *box = d ? d->findChild<QDialogButtonBox *>() : nullptr;
        if (QPushButton *cancel = box ? box->button(QDialogButtonBox::Cancel) : nullptr)
            m_hand.tap(cancel, cancel->rect(), false);
        if (!waitFor([&] { return !d || !d->isVisible(); }, 1500))
            *m_bad << QStringLiteral("Cancel does not close it: ") + m_hand.way();
        if (d && d->isVisible())
            d->reject();
        m_since.invalidate();
        m_timer.start();
    }
    Hand &m_hand;
    QStringList *m_bad;
    QTimer m_timer;
    QElapsedTimer m_since;
    int m_wait = 0;
};

void spoil(QWidget *w, const char *how)
{
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    const QJniObject view(reinterpret_cast<jobject>(w->windowHandle()->winId()));
    QJniObject::callStaticMethod<void>("io/github/shelin_boop/quillbinder/TestWindow", "spoil", "(Landroid/app/Activity;Landroid/view/View;Ljava/lang/String;)V",
                                       activity.object(), view.object(), QJniObject::fromString(QString::fromLatin1(how)).object<jstring>());
}
// What Qt tells the view of a window that is just being opened gets lost; empty: it did.
QString openAndLose(QWidget *w, const std::function<void()> &open)
{
    constexpr auto kTest = "io/github/shelin_boop/quillbinder/TestWindow";
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    QJniObject::callStaticMethod<void>(kTest, "hold", "(Landroid/app/Activity;)V", activity.object());
    open();
    const QJniObject view(reinterpret_cast<jobject>(w->windowHandle()->winId()));
    const QString lost = QJniObject::callStaticObjectMethod(kTest, "lose", "(Landroid/view/View;)Ljava/lang/String;", view.object()).toString();
    QJniObject::callStaticMethod<void>(kTest, "letGo", "()V");
    return lost;
}

int foundOffScreen() { return QJniObject::callStaticMethod<jint>("io/github/shelin_boop/quillbinder/WindowOnScreen", "found", "()I"); }
} // namespace

void caseAW08()
{
    outsideSteps({QStringLiteral("ime off"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    settle(1200);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    Hand hand(Tool::Finger, seed);
    const Formatting f = w->project()->formatting;
    const Style style = styles::sheet(f).styles.value(0);

    step(QStringLiteral("the Fonts window, opened again and again"));
    QStringList bad;
    int inner = 0;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 60000) {
        heartbeat();
        StyleEditDialog dlg(style, f, w);
        dlg.open();
        settle(int(hand.any(330, 600)));
        if (const QString s = onScreenState(&dlg); !s.isEmpty())
            bad << QStringLiteral("the Edit Style window: ") + s;
        for (int i = 0; i < 4; ++i) {
            FontsWatch watch(hand, &bad);
            hand.begin(QStringLiteral("window %1").arg(inner + i));
            auto *button = dlg.findChild<QPushButton *>(QStringLiteral("styleFont"));
            hand.tap(button, button->rect(), false);
            waitFor([&] {
                const QWidget *in = QApplication::activeModalWidget();
                return watch.seen > 0 && (!in || !in->inherits("qb::FontDialog"));
            }, 1500);
            inner += watch.seen;
        }
        dlg.reject();
        settle(100);
    }
    fact(QStringLiteral("windows opened"), inner);
    check(inner > 10, QStringLiteral("(the Fonts window opened %1 times)").arg(inner));
    check(bad.isEmpty(), QStringLiteral("each window that opens is on the screen and takes a tap"), bad.join(QStringLiteral(" || ")).left(3000));

    // Android's Back closes the front one and nothing else: the app stays where it is
    const auto back = [&](QWidget *front, const QString &what) {
        outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
        check(waitFor([&] { return !front->isVisible(); }, 3000), what + QStringLiteral("Android's Back closes it"));
        settle(1200);
        const QImage screen = screenPicture(QStringLiteral("back"));
        const int percent = screen.isNull() ? 0 : shownAsDrawn(w, screen);
        check(percent >= 60 && QGuiApplication::applicationState() == Qt::ApplicationActive, what + QStringLiteral("the app stays on the screen"),
              QStringLiteral("%1 percent of the main window as drawn; the app's state %2").arg(percent).arg(int(QGuiApplication::applicationState())));
    };
    for (int i = 1; i <= 4; ++i) {
        const QString what = QStringLiteral("%1, %2: ").arg(i % 2 ? QStringLiteral("a window") : QStringLiteral("a menu")).arg((i + 1) / 2);
        step(what);
        heartbeat();
        if (i % 2) {
            StyleEditDialog dlg(style, f, w);
            dlg.open();
            settle(900);
            back(&dlg, what);
        } else {
            QMenu menu(w);
            for (const char *entry : {"One", "Two", "Three"})
                menu.addAction(QString::fromLatin1(entry));
            menu.popup(w->mapToGlobal(QPoint(300, 300)));
            settle(900);
            back(&menu, what);
        }
    }

    // (soon: the program's first look finds it; after 700 ms: its second one. After both nobody looks any more, and the window stays away: so
    // it was the program that brought the others back)
    for (const char *how : {"hidden", "behind", "size"}) {
        for (int after : {100, 700, 2200}) {
            const QString what = QStringLiteral("%1, %2 ms after it was opened: ").arg(QLatin1String(how)).arg(after);
            step(what);
            const bool looks = after < 1500;
            for (int go = 1; go <= 4; ++go) {
                heartbeat();
                StyleEditDialog dlg(style, f, w);
                QElapsedTimer since;
                since.start();
                dlg.open();
                settle(after);
                spoil(&dlg, how);
                const QString first = onScreenState(&dlg);
                note(QStringLiteral("  after %1 ms: %2").arg(since.elapsed()).arg(first.isEmpty() ? QStringLiteral("on the screen") : first));
                if (looks && since.elapsed() > 1300 && go < 4) { // (a slow machine: the second look may be over)
                    dlg.reject();
                    settle(200);
                    continue;
                }
                if (!looks) {
                    check(!first.isEmpty() && !waitFor([&] { return onScreenState(&dlg).isEmpty(); }, 3000),
                          what + QStringLiteral("(the window is off the screen, and stays away when nobody looks any more)"));
                    back(&dlg, what + QStringLiteral("(a window that cannot be seen) "));
                    dlg.reject();
                    settle(200);
                    break;
                }
                check(waitFor([&] { return since.elapsed() > 1700 && onScreenState(&dlg).isEmpty(); }, 4000), what + QStringLiteral("the program puts it right"),
                      onScreenState(&dlg));
                settle(1800); // (its last drawing comes 1.3 s after the look)
                const QImage screen = screenPicture(QStringLiteral("%1-%2").arg(QLatin1String(how)).arg(after));
                const int percent = screen.isNull() ? 0 : shownAsDrawn(&dlg, screen);
                check(percent >= 60, what + QStringLiteral("the screen shows it"), QStringLiteral("%1 percent as drawn").arg(percent));
                hand.begin(what);
                auto *box = dlg.findChild<QDialogButtonBox *>();
                hand.tap(box->button(QDialogButtonBox::Cancel), box->button(QDialogButtonBox::Cancel)->rect(), false);
                check(waitFor([&] { return !dlg.isVisible(); }, 1500), what + QStringLiteral("it takes a tap"), hand.way());
                settle(200);
                break;
            }
        }
    }
    check(foundOffScreen() >= 6, QStringLiteral("(the program counted the windows it found off the screen: %1)").arg(foundOffScreen()));

    // The way it really comes about (A-T06 and A-T07 of run 51364724093, and very likely A-T19's Fonts window): what Qt tells a new view is lost
    for (int i = 1; i <= 6; ++i) {
        const QString what = QStringLiteral("%1 whose view was told nothing, %2: ").arg(i % 2 ? QStringLiteral("a menu") : QStringLiteral("a window")).arg((i + 1) / 2);
        step(what);
        heartbeat();
        const int before = foundOffScreen();
        QMenu menu(w);
        int ran = 0;
        for (const char *entry : {"One", "Two", "Three", "Four"})
            QObject::connect(menu.addAction(QString::fromLatin1(entry)), &QAction::triggered, &menu, [&ran] { ++ran; });
        StyleEditDialog dlg(style, f, w);
        QWidget *front = i % 2 ? static_cast<QWidget *>(&menu) : &dlg;
        QElapsedTimer since;
        since.start();
        const QString lost = openAndLose(front, [&] {
            if (front == &menu)
                menu.popup(w->mapToGlobal(QPoint(300, 300)));
            else
                dlg.open();
        });
        const QString first = onScreenState(front);
        note(QStringLiteral("  after %1 ms: %2").arg(since.elapsed()).arg(first.isEmpty() ? QStringLiteral("on the screen") : first));
        check(lost.isEmpty(), what + QStringLiteral("(it was told nothing)"), lost);
        check(waitFor([&] { return onScreenState(front).isEmpty(); }, 4000), what + QStringLiteral("it comes to the screen"), onScreenState(front));
        note(QStringLiteral("  on the screen after %1 ms; found by the program: %2").arg(since.elapsed()).arg(foundOffScreen() - before));
        if (front == &menu) // (a window may be told again as it is fitted; a menu by nobody but the program)
            check(foundOffScreen() > before, what + QStringLiteral("(the program found it)"), first);
        settle(1500);
        const QImage screen = screenPicture(QStringLiteral("lost-%1").arg(i));
        const int percent = screen.isNull() ? 0 : shownAsDrawn(front, screen);
        check(percent >= 60, what + QStringLiteral("the screen shows it"), QStringLiteral("%1 percent as drawn").arg(percent));
        hand.begin(what);
        if (front == &menu) {
            hand.tap(&menu, menu.actionGeometry(menu.actions().at(2)), false);
        } else {
            QPushButton *cancel = dlg.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel);
            hand.tap(cancel, cancel->rect(), false);
        }
        check(waitFor([&] { return !front->isVisible() && (front != &menu || ran == 1); }, 1500), what + QStringLiteral("it takes a tap"), hand.way());
        settle(200);
    }

    // A submenu that opens at the very moment the program looks at its menu (250 and 1500 ms after that one opened) stays before it
    step(QStringLiteral("a submenu opens while the program looks"));
    QStringList covered;
    const int before = foundOffScreen();
    for (int i = 0; i < 24; ++i) {
        heartbeat();
        QMenu menu(w);
        menu.addAction(QStringLiteral("One"));
        QMenu *sub = menu.addMenu(QStringLiteral("More"));
        for (int row = 1; row <= 30; ++row)
            sub->addAction(w->windowIcon(), QStringLiteral("Row %1").arg(row));
        int ran = 0;
        QObject::connect(sub, &QMenu::triggered, &menu, [&ran] { ++ran; });
        menu.popup(w->mapToGlobal(QPoint(300, 200)));
        const int at = (i % 2 ? 1500 : 250) - 60 + 5 * i;
        settle(at);
        menu.setActiveAction(sub->menuAction());
        settle(int(hand.any(350, 700)));
        QString state = onScreenState(sub);
        hand.begin(QStringLiteral("submenu %1").arg(i));
        hand.tap(sub, sub->actionGeometry(sub->actions().at(3 + i % 9)), false);
        if (!waitFor([&] { return ran == 1; }, 1500))
            covered << QStringLiteral("opened %1 ms after its menu: the tap does nothing; %2 [%3]").arg(at).arg(state.isEmpty() ? QStringLiteral("on the screen") : state, hand.way());
        menu.close();
        settle(150);
    }
    fact(QStringLiteral("submenus: found off the screen"), foundOffScreen() - before);
    check(covered.isEmpty(), QStringLiteral("a submenu that opens as the program looks at its menu takes its tap (24 times)"), covered.join(QStringLiteral(" || ")).left(3000));
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W09 what was changed on two devices, answered by hand
// (Android 0.111.0) The bar over the text and the windows that came with 0.111.0, on the screen of a Lenovo Idea Tab Pro, wide and upright:
// everything of them is in sight, takes a tap of a finger and of a pen, and the answer does what it says. The questions are planted in the
// project's folder as Live Sync leaves them there, with names as devices have them.
namespace {

// the parts of `of` that are cut off by it or by the window, or stand over each other
QStringList cutOff(QWidget *of)
{
    QStringList bad;
    QWidget *window = of->window();
    const QRect all = window->isWindow() ? window->rect() : QRect();
    QList<QWidget *> parts;
    for (QWidget *c : of->findChildren<QWidget *>())
        if (c->isVisible() && c->window() == window // (a help text that the pen has called is a window of its own)
            && (qobject_cast<QAbstractButton *>(c) || qobject_cast<QLabel *>(c)) && c->parentWidget() && !qobject_cast<QAbstractItemView *>(c->parentWidget()))
            parts << c;
    for (QWidget *c : std::as_const(parts)) {
        const QRect r(c->mapTo(window, QPoint(0, 0)), c->size());
        auto *l = qobject_cast<QLabel *>(c);
        const QString name = l ? l->text().left(30) : static_cast<QAbstractButton *>(c)->text();
        if (l && l->text().isEmpty())
            continue;
        if (!all.contains(r))
            bad << QStringLiteral("%1 is outside of the window (%2,%3 %4x%5 of %6x%7)").arg(name).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(all.width()).arg(all.height());
        const bool inField = qobject_cast<QLineEdit *>(c->parentWidget()); // (the cross that empties a field: the field gives it its size, not its own wish)
        if (l ? l->wordWrap() && l->height() < l->heightForWidth(l->width()) : !inField && c->width() < c->sizeHint().width() - 1)
            bad << QStringLiteral("%1 is cut off (%2x%3)").arg(name).arg(c->width()).arg(c->height());
        for (QWidget *o : std::as_const(parts))
            if (o != c && o->parentWidget() == c->parentWidget() && o->geometry().intersects(c->geometry()))
                bad << QStringLiteral("%1 stands over another part").arg(name);
    }
    return bad;
}

// a window of the program: wholly on the screen, as Android has it, too
QStringList notWhole(QWidget *d)
{
    QStringList bad = cutOff(d);
    const QRect room = d->screen()->availableGeometry();
    if (!room.contains(d->frameGeometry()))
        bad << QStringLiteral("the window is beyond the screen (%1,%2 %3x%4 of %5x%6)").arg(d->frameGeometry().x()).arg(d->frameGeometry().y()).arg(d->frameGeometry().width())
                   .arg(d->frameGeometry().height()).arg(room.width()).arg(room.height());
    if (const QString state = onScreenState(d); !state.isEmpty())
        bad << state;
    return bad;
}

QStringList plantQuestions(const QString &folder, const QStringList &docs, const QStringList &titles)
{
    using collab::Conflict;
    QStringList bad;
    QDir().mkpath(folder + QStringLiteral("/conflicts"));
    const qint64 at = QDateTime::currentMSecsSinceEpoch() - 7200000;
    for (int i = 0; i < docs.size(); ++i) {
        Conflict c;
        c.id = QStringLiteral("hand-%1").arg(i);
        c.kind = Conflict::Text;
        c.path = QStringLiteral("content/%1/text.md").arg(docs[i]);
        if (!QFile::exists(folder + QLatin1Char('/') + c.path))
            c.path = QStringLiteral("content/%1/text.rtf").arg(docs[i]);
        QFile now(folder + QLatin1Char('/') + c.path);
        if (!now.open(QIODevice::ReadOnly)) {
            bad << c.path;
            continue;
        }
        QByteArray other = now.readAll();
        const QByteArray line = "The gulls circled over the masts of ship " + QByteArray::number(i) + ".";
        if (c.path.endsWith(QLatin1String(".rtf")))
            other.insert(other.lastIndexOf('}'), "\\par " + line);
        else
            other += "\n\n" + line + "\n";
        c.key = QStringLiteral("f:") + c.path;
        c.doc = docs[i];
        c.title = titles[i];
        c.found = at + i;
        c.standing = {QString(32, QLatin1Char('a')), QStringLiteral("Arbeitszimmer-PC"), at - 60000};
        c.other = {QString(32, QLatin1Char('b')), QStringLiteral("Lenovo Idea Tab Pro"), at - 900000};
        for (const auto &[path, bytes] : {std::pair(Conflict::recordPath(c.id), c.toFile()), std::pair(Conflict::contentPath(c.id), other)}) {
            QFile f(folder + QLatin1Char('/') + path);
            if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size())
                bad << path;
        }
    }
    return bad;
}
} // namespace

void caseAW09()
{
    outsideSteps({QStringLiteral("ime off"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    qputenv("QB_LS_PORT", "0");
    qputenv("QB_LS_NO_DISCOVERY", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    const QString project = fixtureCopy(QStringLiteral("fx1-qb"));
    MainWindow *w = openWindow(project);
    if (!w || !w->project())
        return;
    settle(800);
    QStringList docs, titles;
    const std::function<void(BinderItem *)> look = [&](BinderItem *i) {
        for (BinderItem *c : i->children) {
            if (docs.size() < 6 && c->type == ItemType::Text && w->project()->docs()->text(c->id)->characterCount() > 40) {
                docs << c->id;
                titles << c->title;
            }
            look(c);
        }
    };
    look(w->project()->draft());
    const QString folder = w->project()->folderPath();
    finishProject(w);
    dropWindow(w);
    check(docs.size() == 6, QStringLiteral("(six documents with a text)"), QString::number(docs.size()));
    const QStringList left = plantQuestions(folder, docs, titles);
    QDir().mkpath(folder + QLatin1Char('/') + fontfile::folderName()); // (a project that brings fonts along: its Fonts window has something to say)
    w = openWindow(project);
    auto *questions = w ? w->findChild<ProjectQuestions *>() : nullptr;
    check(left.isEmpty() && questions && questions->list().size() == docs.size(), QStringLiteral("(the project has its questions)"),
          left.join(QLatin1Char(' ')) + (questions ? QString::number(questions->list().size()) : QStringLiteral(" none")));
    if (!questions || docs.size() < 6)
        return;
    if (QAction *full = action(w, QStringLiteral("smallChoiceFull")))
        full->trigger();
    settle(1200);
    auto *ui = w->findChild<livesync::LiveSyncUi *>();
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    const auto inText = [&](const QString &doc, int i) {
        return w->project()->docs()->text(doc)->toPlainText().contains(QStringLiteral("the masts of ship %1").arg(i));
    };
    int next = 0;
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);

        step(who + QStringLiteral("the bar over the text"));
        const int first = next++, second = next++, third = next++;
        w->toolShowDocument(docs[first]);
        settle(900);
        QFrame *bar = ui->barsWidget()->findChild<QFrame *>(QStringLiteral("barQuestion"));
        check(bar && bar->isVisible(), who + QStringLiteral("the bar is there"));
        if (!bar)
            return;
        QStringList bad = cutOff(bar);
        const QSize screen = w->screen()->size();
        if (w->width() > screen.width() + 1 || w->minimumSizeHint().width() > screen.width())
            bad << QStringLiteral("the window is wider than the screen: %1, at least %2, of %3").arg(w->width()).arg(w->minimumSizeHint().width()).arg(screen.width());
        check(bad.isEmpty(), who + QStringLiteral("... with its text and its four buttons in full"), bad.mid(0, 6).join(QLatin1String("; ")));
        picture("bar");
        const auto barButton = [&](int i) -> QPushButton * { // (made anew with every change: asked for each time)
            QFrame *f = ui->barsWidget()->findChild<QFrame *>(QStringLiteral("barQuestion"));
            return f ? f->findChildren<QPushButton *>().value(i) : nullptr;
        };

        step(who + QStringLiteral("Compare"));
        hand.begin(tag + QStringLiteral(" compare"));
        if (QPushButton *b = barButton(0))
            hand.tap(b, b->rect());
        QPointer<QuestionsDialog> d;
        waitFor([&] { d = w->findChild<QuestionsDialog *>(); return d && d->isVisible(); }, 4000);
        check(d, who + QStringLiteral("a tap on Compare opens the window"), hand.way());
        if (!d)
            return;
        settle(900);
        bad = notWhole(d);
        check(bad.isEmpty(), who + QStringLiteral("... wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        picture("window");
        auto *tree = d->findChild<QTreeWidget *>(QStringLiteral("questionsTree"));
        const auto row = [&](const QString &doc) -> QTreeWidgetItem * {
            for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
                if (tree->topLevelItem(i)->text(0) == titles[docs.indexOf(doc)])
                    return tree->topLevelItem(i);
            return nullptr;
        };
        if (QTreeWidgetItem *it = row(docs[second])) {
            tree->scrollToItem(it);
            hand.begin(tag + QStringLiteral(" row"));
            hand.tap(tree->viewport(), tree->visualItemRect(it).adjusted(4, 2, -tree->visualItemRect(it).width() / 2, -2));
            check(waitFor([&] { return tree->currentItem() == it; }, 2000), who + QStringLiteral("a tap on a line of the list chooses its question"), hand.way());
        }
        auto *whole = d->findChild<QCheckBox *>(QStringLiteral("questionsWhole"));
        const bool was = whole->isChecked();
        hand.begin(tag + QStringLiteral(" whole"));
        hand.tap(whole, QRect(0, 0, qMin(whole->width(), whole->sizeHint().width()), whole->height()));
        check(waitFor([&] { return whole->isChecked() != was; }, 2000), who + QStringLiteral("Show the whole text takes a tap"), hand.way());
        settle(300);
        // the other device's version comes in; what was there is a snapshot
        const qsizetype before = questions->list().size();
        auto *kept = d->findChild<QPushButton *>(tool == Tool::Finger ? QStringLiteral("questionSecond") : QStringLiteral("questionBoth"));
        const qsizetype items = w->project()->allItems().size();
        hand.begin(tag + QStringLiteral(" answer"));
        hand.tap(kept, kept->rect());
        check(waitFor([&] { return questions->list().size() == before - 1; }, 8000), who + QStringLiteral("\"%1\" answers the question").arg(kept->text()), hand.way());
        if (tool == Tool::Finger)
            check(inText(docs[second], second), who + QStringLiteral("... and the other device's version is in the text"), w->project()->docs()->text(docs[second])->toPlainText().right(120));
        else
            check(!inText(docs[second], second) && w->project()->allItems().size() == items + 1, who + QStringLiteral("... and both are in the binder"),
                  QStringLiteral("%1 items, before %2").arg(w->project()->allItems().size()).arg(items));
        settle(400);
        if (d) {
            auto *close = d->findChild<QPushButton *>(QStringLiteral("questionsClose"));
            hand.begin(tag + QStringLiteral(" close"));
            hand.tap(close, close->rect());
        }
        check(waitFor([&] { return !d || !d->isVisible(); }, 3000), who + QStringLiteral("Close closes the window"), hand.way());
        settle(500);

        step(who + QStringLiteral("answered in the bar"));
        w->toolShowDocument(docs[third]);
        settle(900);
        if (QPushButton *b = barButton(2)) { // (the kept version: "Version of Lenovo Idea Tab Pro")
            const QString name = b->text();
            hand.begin(tag + QStringLiteral(" bar"));
            hand.tap(b, b->rect());
            check(waitFor([&] { return inText(docs[third], third); }, 8000), who + QStringLiteral("\"%1\" in the bar brings that version").arg(name), hand.way());
        } else {
            check(false, who + QStringLiteral("the bar of the third document has its buttons"));
        }
        settle(500);

        step(who + QStringLiteral("the Live Sync button's menu, the Fonts window, Put on the Server"));
        livesync::liveSyncControl().setEnabled(true);
        QToolButton *button = ui->button();
        check(waitFor([&] { return button->isVisible() && ui->active(); }, 20000), who + QStringLiteral("(Live Sync is on, its button shows)"));
        settle(800);
        hand.begin(tag + QStringLiteral(" button"));
        hand.tap(button, button->rect());
        const bool open = waitFor([&] { return ui->menu()->isVisible(); }, 3000);
        check(open, who + QStringLiteral("a tap on the Live Sync button opens its menu"), hand.way());
        settle(500);
        picture("menu");
        QPointer<ProjectFontsDialog> fonts;
        if (QAction *a = ui->menu()->findChild<QAction *>(QStringLiteral("lsProjectFonts")); a && open) {
            hand.begin(tag + QStringLiteral(" fonts"));
            hand.tap(ui->menu(), ui->menu()->actionGeometry(a));
            waitFor([&] { fonts = w->findChild<ProjectFontsDialog *>(); return fonts && fonts->isVisible(); }, 4000);
        }
        check(fonts, who + QStringLiteral("Fonts of This Project... opens its window"), hand.way());
        if (fonts) {
            settle(1500);
            bad = notWhole(fonts);
            check(bad.isEmpty(), who + QStringLiteral("... wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
            picture("fonts");
            auto *list = fonts->findChild<QTreeWidget *>(QStringLiteral("projectFontsTree"));
            QStringList rows;
            for (int i = 0; list && i < list->topLevelItemCount(); ++i)
                rows << QStringLiteral("%1 | %2 | %3").arg(list->topLevelItem(i)->text(0), list->topLevelItem(i)->text(1), list->topLevelItem(i)->text(2));
            fact(QStringLiteral("the project's fonts"), QJsonArray::fromStringList(rows));
            note(QStringLiteral("the project's fonts: %1").arg(rows.join(QLatin1String("; "))));
            auto *close = fonts->findChild<QPushButton *>(QStringLiteral("projectFontsClose"));
            hand.begin(tag + QStringLiteral(" fonts close"));
            hand.tap(close, close->rect());
            check(waitFor([&] { return !fonts || !fonts->isVisible(); }, 3000), who + QStringLiteral("... and Close closes it"), hand.way());
        }
        // (without a server in the network its entry is gray: the window is opened by itself)
        const QPointer<QDialog> put = livesync::showPutOnServerDialog(w, w->project()->folderPath(), w->project()->title());
        settle(1500);
        bad = put ? notWhole(put) : QStringList(QStringLiteral("no window"));
        check(bad.isEmpty(), who + QStringLiteral("Put on the Server is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        picture("server");
        if (auto *close = put ? put->findChild<QPushButton *>(QStringLiteral("putClose")) : nullptr) {
            hand.begin(tag + QStringLiteral(" server close"));
            hand.tap(close, close->rect());
            check(waitFor([&] { return !put || !put->isVisible(); }, 3000), who + QStringLiteral("... and Close closes it"), hand.way());
        }

        // (Android 0.112.0) the questions of a Quillbinder server about its locks: the longest one with Don't Allow, the shorter with Allow
        step(who + QStringLiteral("a server asks this tablet to open its locks"));
        // (Android 0.115.0) and the one about other locks, which names every device
        collab::serverlocks::LockChange other;
        other.locks = QStringList{QStringLiteral("token"), QStringLiteral("devices"), QStringLiteral("file")};
        other.devices = QStringList{QStringLiteral("PC im Arbeitszimmer"), QStringLiteral("Android Device")};
        other.added = QStringList{QStringLiteral("Laptop in the Kitchen"), QStringLiteral("The Old Tablet of the Lighthouse Keeper")};
        other.removed = QStringList{QStringLiteral("PC of before 0.114")};
        for (const auto &[kind, key, choice] : {std::tuple("change", "0123456789ABCDEF", "vaultAskRefuse"), std::tuple("change", "", "vaultAskAllow"), std::tuple("emergency", "0123456789ABCDEF", "vaultAskRefuse"),
                                                std::tuple("open", "", "vaultAskAllow")}) {
            emit livesync::liveSyncControl().vaultAsked({QStringLiteral("no-server"), QStringLiteral("Quillbinder Server im Arbeitszimmer"), QLatin1String(kind), QLatin1String(key),
                                                         QLatin1String(kind) == QLatin1String("change") ? other : collab::serverlocks::LockChange()});
            QPointer<livesync::VaultAskDialog> asked;
            for (livesync::VaultAskDialog *d : w->findChildren<livesync::VaultAskDialog *>())
                if (d->isVisible())
                    asked = d;
            const QString what = who + QStringLiteral("the question (%1) ").arg(QLatin1String(kind));
            check(asked, what + QStringLiteral("is there"));
            if (!asked)
                continue;
            settle(1500);
            bad = notWhole(asked);
            check(bad.isEmpty(), what + QStringLiteral("is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
            picture(kind);
            auto *b = asked->findChild<QPushButton *>(QLatin1String(choice));
            const QString name = b->text();
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(kind));
            hand.tap(b, b->rect());
            check(waitFor([&] { return !asked || !asked->isVisible(); }, 3000), what + QStringLiteral("is answered by a tap on \"%1\"").arg(name), hand.way());
            settle(500);
        }
        hand.leave();
    }
    livesync::liveSyncControl().setEnabled(false);
    outsideSteps({QStringLiteral("rotate 0")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W10 the papers of a project, set by hand
// (Android 0.112.0) The windows that show or choose the papers of a project, on the screen of a Lenovo Idea Tab Pro: with a finger, wide, in
// English, and with a pen, upright, in German (the longer texts). Everything of them is in sight, the ticks and the lists take a tap,
// and the project has what was chosen.
namespace {

// chooses a line of a list that folds out; empty: that line was taken
QString chooseByHand(Hand &hand, QComboBox *box, int want)
{
    int got = -1;
    const QObject guard;
    QObject::connect(box, &QComboBox::activated, &guard, [&](int i) { got = i; });
    hand.tap(box, box->rect());
    if (!waitFor([&] { return box->view()->isVisible(); }, 2500))
        return QStringLiteral("its list does not open");
    settle(400);
    QAbstractItemView *v = box->view();
    const QModelIndex at = box->model()->index(want, box->modelColumn(), box->rootModelIndex());
    v->scrollTo(at);
    settle(200);
    hand.tap(v->viewport(), v->visualRect(at) & v->viewport()->rect());
    waitFor([&] { return got >= 0; }, 2500);
    if (v->isVisible())
        box->hidePopup();
    return got == want ? QString() : QStringLiteral("line %1 was meant, %2 was taken").arg(want).arg(got);
}

// a tick changes with a tap on its box or its words
bool tickByHand(Hand &hand, QCheckBox *c)
{
    const bool was = c->isChecked();
    hand.tap(c, QRect(0, 0, qMin(c->width(), c->sizeHint().width()), c->height()));
    return waitFor([&] { return c->isChecked() != was; }, 2500);
}
} // namespace

void caseAW10()
{
    outsideSteps({QStringLiteral("ime off"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    MainWindow *w = openWindow(fixtureCopy(QStringLiteral("fx1-qb")));
    if (!w || !w->project())
        return;
    settle(800);
    Project *p = w->project();
    showDoc(w, textItems(p).value(6)); // (a text, so that the picture "pages" shows its pages)
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        QTranslator german, ofQt; // (for this round alone: they leave the program with it)
        if (way) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        const auto whole = [&](QWidget *d, const QString &what) {
            const QStringList bad = notWhole(d);
            check(bad.isEmpty(), who + what + QStringLiteral(" is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        };
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);

        step(who + QStringLiteral("the paper of a new project"));
        {
            const QPointer<StartDialog> d = new StartDialog(w);
            d->show();
            settle(1500);
            whole(d, QStringLiteral("the window for new projects"));
            picture("new");
            auto *box = d->findChild<QComboBox *>(QStringLiteral("projectPaper"));
            hand.begin(tag + QStringLiteral(" new"));
            const QString bad = chooseByHand(hand, box, box->findData(QStringLiteral("A5")));
            const std::optional<ProjectPapers> got = d->papers();
            check(bad.isEmpty() && got && got->same() && got->pages.paper == QLatin1String("A5"), who + QStringLiteral("... its list of papers takes A5"), bad + QStringLiteral("; ") + hand.way());
            delete d;
        }
        settle(500);

        // the common window with three different papers, one of them the compile format's
        const auto named = [](const char *paper) { return PageSetup::standard().onPaper(QString::fromLatin1(paper)); };
        const auto three = [p] {
            const ProjectPapers q = ProjectPapers::ofProject(p);
            return QStringLiteral("%1 | %2 | %3").arg(q.pages.paper, q.formatSize ? QStringLiteral("format") : q.compiled.paper, q.printed.paper);
        };
        const auto line = [](const char *paper) { return QStringLiteral("preset:") + QLatin1String(paper); };
        // a button that opens a window over its own (closed here by the program: the hand's tap waits below it)
        const auto over = [&](auto *kind, QPushButton *b, const QString &what) {
            using Window = std::remove_pointer_t<decltype(kind)>;
            bool there = false;
            QStringList bad;
            ScopedWaiter waiter(Window::staticMetaObject.className());
            withModal<Window>(900, [&](Window *d) {
                // (Android gives a new window its place a moment later: on a slow tablet that took longer than the 0.9 s, run 52199211727)
                waitFor([&] { bad = notWhole(d); return bad.isEmpty(); }, 8000);
                d->reject();
                there = true;
            }, 40, waiter.alive);
            hand.begin(tag + QLatin1Char(' ') + b->objectName());
            hand.tap(b, b->rect());
            waitFor([&] { return there; }, 15000);
            check(there && bad.isEmpty(), who + what + QStringLiteral(" opens its window, wholly on the screen"), bad.mid(0, 6).join(QLatin1String("; ")) + QStringLiteral("; ") + hand.way());
            settle(500);
        };
        const auto takes = [&](QWidget *d, const char *name, const char *paper) {
            auto *box = d->findChild<PaperCombo *>(QLatin1String(name));
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
            const QString bad = chooseByHand(hand, box, box->findData(line(paper)));
            check(bad.isEmpty() && box->currentData().toString() == line(paper), who + QStringLiteral("the list %1 takes %2").arg(QLatin1String(name), QLatin1String(paper)),
                  bad + QStringLiteral("; ") + hand.way());
            settle(300);
        };

        step(who + QStringLiteral("File > Paper Size and Margins"));
        p->compile.paper = CompilePaper::Format;
        ProjectPapers papers = ProjectPapers::ofProject(p);
        papers.pages = named("US Letter");
        papers.printed = named("US Legal");
        papers.store(p);
        p->docs()->setPageView(false);
        settle(500);
        check(three() == QLatin1String("US Letter | format | US Legal"), who + QStringLiteral("(the project has three papers)"), three());
        {
            bool opened = false;
            ScopedWaiter waiter(PapersDialog::staticMetaObject.className());
            withModal<PapersDialog>(300, [&](PapersDialog *d) {
                opened = true;
                settle(1200);
                whole(d, QStringLiteral("the window"));
                picture("paper");
                takes(d, "paperPages", "A4");
                takes(d, "paperCompiled", "A6");
                takes(d, "paperPrinted", "US Letter");
                const ProjectPapers q = d->papers();
                check(q.pages.paper == QLatin1String("A4") && q.compiled.paper == QLatin1String("A6") && !q.formatSize && q.printed.paper == QLatin1String("US Letter")
                          && d->findChild<PaperCombo *>(QStringLiteral("paperAll"))->currentData().toString() == QLatin1String("none"),
                      who + QStringLiteral("each row has changed its own paper alone"), q.pages.paper + QLatin1Char(' ') + q.compiled.paper + QLatin1Char(' ') + q.printed.paper);
                over(static_cast<PageSetupDialog *>(nullptr), d->findChild<QPushButton *>(QStringLiteral("paperPagesMargins")), QStringLiteral("Margins... of Page View"));
                over(static_cast<PageSetupDialog *>(nullptr), d->findChild<QPushButton *>(QStringLiteral("paperPrintedMargins")), QStringLiteral("Margins... of the printer"));
                takes(d, "paperAll", "A5");
                check(d->papers().same() && d->papers().printed.paper == QLatin1String("A5"), who + QStringLiteral("\"Same paper for all three\" sets all three"));
                hand.begin(tag + QStringLiteral(" pages"));
                check(tickByHand(hand, d->findChild<QCheckBox *>(QStringLiteral("paperPageView"))) && d->pageView(), who + QStringLiteral("the tick for the pages takes a tap"), hand.way());
                settle(400);
                whole(d, QStringLiteral("the window after it"));
                picture("paper-chosen");
                QPushButton *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
                hand.begin(tag + QStringLiteral(" ok"));
                hand.tap(ok, ok->rect());
                const bool closed = waitFor([&] { return !d->isVisible(); }, 3000);
                check(closed, who + QStringLiteral("a tap on OK closes it"), hand.way());
                if (!closed)
                    d->reject();
            }, 100, waiter.alive);
            action(w, QStringLiteral("pageSetup"))->trigger();
            check(opened, who + QStringLiteral("the command opens its window"));
        }
        settle(1500);
        check(three() == QLatin1String("A5 | A5 | A5") && p->docs()->pageView(), who + QStringLiteral("the project has this paper three times and shows its pages"),
              three() + (p->docs()->pageView() ? QString() : QStringLiteral(", no pages")));
        picture("pages");

        step(who + QStringLiteral("File > Options > Appearance > Main Editor"));
        {
            const QPointer<OptionsDialog> d = new OptionsDialog(w);
            d->show();
            d->showSection(OptionsDialog::SAppearance, QStringLiteral("Main Editor"));
            d->setLookScope(OptionsDialog::ScopeProject);
            settle(1500);
            auto *box = d->findChild<PaperCombo *>(QStringLiteral("optPagePaper"));
            auto *button = d->findChild<QPushButton *>(QStringLiteral("optPageMargins"));
            for (QWidget *up = box->parentWidget(); up; up = up->parentWidget())
                if (auto *area = qobject_cast<QScrollArea *>(up)) {
                    area->ensureWidgetVisible(button, 20, 60);
                    area->ensureWidgetVisible(box, 20, 60);
                }
            settle(400);
            picture("options");
            check(box->isVisible() && box->visibleRegion().boundingRect() == box->rect() && button->visibleRegion().boundingRect() == button->rect()
                      && button->width() + 1 >= button->sizeHint().width() && d->screen()->availableGeometry().contains(d->frameGeometry()),
                  who + QStringLiteral("the options show the paper of Page View in full"),
                  QStringLiteral("list %1x%2, button %3x%4, window %5x%6").arg(box->width()).arg(box->height()).arg(button->width()).arg(button->height()).arg(d->width()).arg(d->height()));
            takes(d, "optPagePaper", "A4");
            over(static_cast<PageSetupDialog *>(nullptr), button, QStringLiteral("Margins... in the options"));
            d->apply();
            settle(500);
            check(three() == QLatin1String("A4 | A5 | A5"), who + QStringLiteral("... and change that one alone"), three());
            delete d;
        }
        settle(500);

        step(who + QStringLiteral("File > Print Settings"));
        {
            bool opened = false;
            ScopedWaiter waiter(PrintSettingsDialog::staticMetaObject.className());
            withModal<PrintSettingsDialog>(300, [&](PrintSettingsDialog *d) {
                opened = true;
                d->showTab(PrintSettingsDialog::PageTab);
                settle(1200);
                whole(d, QStringLiteral("the print settings"));
                picture("print");
                over(static_cast<PapersDialog *>(nullptr), d->findChild<QPushButton *>(QStringLiteral("print_allPapers")), QStringLiteral("All Papers... in the print settings"));
                d->reject();
            }, 100, waiter.alive);
            action(w, QStringLiteral("printSettings"))->trigger();
            check(opened, who + QStringLiteral("the print settings open"));
        }
        settle(500);

        step(who + QStringLiteral("File > Compile"));
        {
            const QPointer<CompileDialog> d = new CompileDialog(p, w);
            d->show();
            settle(1500);
            picture("compile");
            auto *box = d->findChild<QComboBox *>(QStringLiteral("compilePaper"));
            auto *button = d->findChild<QPushButton *>(QStringLiteral("compileAllPapers"));
            QStringList bad;
            for (QWidget *c : {static_cast<QWidget *>(box), static_cast<QWidget *>(button)})
                if (const QRect r(c->mapTo(d.data(), QPoint(0, 0)), c->size()); !c->isVisible() || !d->rect().contains(r) || c->visibleRegion().boundingRect() != c->rect())
                    bad << QStringLiteral("%1 at %2,%3, %4x%5, of %6x%7").arg(c->objectName()).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(d->width()).arg(d->height());
            if (button->width() < button->sizeHint().width() - 1)
                bad << QStringLiteral("the button is cut off");
            check(bad.isEmpty(), who + QStringLiteral("the compile window shows its paper in full"), bad.join(QLatin1String("; ")));
            takes(d, "compilePaper", "US Letter");
            over(static_cast<PapersDialog *>(nullptr), button, QStringLiteral("All Papers... in the compile window"));
            delete d;
        }
        settle(500);

        // (0.112.0) the lists of the format's Page page: mirrored headers and footers, the pages before the text
        step(who + QStringLiteral("the compile format's page"));
        {
            const QPointer<FormatEditorDialog> d = new FormatEditorDialog(compile::formatByName(QStringLiteral("Manuscript (Times)")), p, w);
            auto *sides = d->findChild<QComboBox *>(QStringLiteral("fmt_headerSides")), *front = d->findChild<QComboBox *>(QStringLiteral("fmt_frontPages"));
            d->show();
            for (int i = 0; i < d->sectionCount() && !sides->isVisible(); ++i)
                d->showSection(i);
            settle(1500);
            QScrollArea *area = nullptr;
            for (QWidget *up = sides->parentWidget(); up && !area; up = up->parentWidget())
                area = qobject_cast<QScrollArea *>(up);
            QStringList bad;
            if (!d->screen()->availableGeometry().contains(d->frameGeometry()))
                bad << QStringLiteral("the window is beyond the screen");
            if (area && area->horizontalScrollBar()->maximum() > 0)
                bad << QStringLiteral("the page is %1 wider than its window").arg(area->horizontalScrollBar()->maximum());
            for (QComboBox *c : {sides, front})
                if (c->width() + 1 < c->sizeHint().width())
                    bad << QStringLiteral("%1 is cut off").arg(c->objectName());
            check(area && bad.isEmpty(), who + QStringLiteral("the page is on the screen in its full width"), bad.join(QLatin1String("; ")));
            for (QComboBox *c : {sides, front}) {
                if (area)
                    area->ensureWidgetVisible(c, 20, 60);
                settle(400);
                hand.begin(tag + QLatin1Char(' ') + c->objectName());
                const QString chosen = chooseByHand(hand, c, 1);
                check(chosen.isEmpty() && c->currentIndex() == 1, who + QStringLiteral("%1 takes a line").arg(c->objectName()), chosen + QStringLiteral("; ") + hand.way());
                settle(300);
                picture(c == sides ? "format-sides" : "format-front");
            }
            delete d;
        }
        hand.leave();
        QCoreApplication::removeTranslator(&german);
        QCoreApplication::removeTranslator(&ofQt);
    }
    outsideSteps({QStringLiteral("rotate 0")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W11 a key for every project, by hand
// (Android 0.113.0) What a writer does with a recovery sheet on a tablet, on the screen of a Lenovo Idea Tab Pro: with a finger, wide, in English, and
// with a pen, upright, in German (the longer texts). The sheet, two of its words typed with the on-screen keyboard, all six of them in Test the Words...,
// the list of the devices, a project of before 0.113 changed over. Each window is wholly on the screen, and above the keyboard while one writes in it: the
// keyboard of a tablet covers about half of the screen, and the buttons were behind it.
namespace {
namespace pk = qb::crypto::projectkeys;

// Does `fn` with the next window of this name ("": a message box) once it stands on the screen. Such a window holds whoever opened it, so this has to be
// there before it is asked for; and it must not be opened by a tap of the hand, which would wait below it (Hand::give).
class NextWindow : public QObject
{
public:
    NextWindow(const QString &name, std::function<void(QDialog *)> fn) : m_name(name), m_fn(std::move(fn))
    {
        m_timer.setInterval(100);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { look(); });
        m_timer.start();
    }
    bool came() const { return m_came; }
    bool done() const { return m_done; }

private:
    void look()
    {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *d = qobject_cast<QDialog *>(w);
            if (!d || !d->isVisible() || (m_name.isEmpty() ? !qobject_cast<QMessageBox *>(w) || !w->objectName().isEmpty() : w->objectName() != m_name && !w->inherits(m_name.toLatin1().constData())))
                continue;
            m_timer.stop();
            m_came = true;
            const QPointer<QDialog> there(d);
            settle(1300);
            if (there)
                m_fn(there);
            if (there && there->isVisible())
                there->reject(); // (a step that failed leaves no window behind that would hold the case)
            m_done = true;
            return;
        }
    }
    QString m_name;
    std::function<void(QDialog *)> m_fn;
    QTimer m_timer;
    bool m_came = false, m_done = false;
};

// a project with a few texts; `keys`: encrypted with them, as before 0.113
QString smallProject(const QString &under, const QString &title, const qb::crypto::Recipients *keys = nullptr)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p) {
        check(false, QStringLiteral("(a project for this round)"), err);
        return QString();
    }
    for (int i = 1; i <= 4; ++i) {
        BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter %1").arg(i));
        QTextCursor(p->docs()->text(t->id)).insertText(QStringLiteral("Chapter %1. The lighthouse keeper counted the ships again, and again there was one too many.").arg(i));
    }
    p->save(&err);
    const QString index = p->indexPath(), folder = p->folderPath();
    p.reset();
    if (keys)
        check(qb::crypto::encryptFolder(folder, *keys, {}, &err), QStringLiteral("(a project that was encrypted before 0.113)"), err);
    return index;
}

bool wholeText(MainWindow *w)
{
    Project *p = w->project();
    int n = 0;
    for (BinderItem *t : p ? p->draft()->children : decltype(p->draft()->children)())
        n += p->docs()->text(t->id)->toPlainText().contains(QLatin1String("The lighthouse keeper counted"));
    return n >= 4;
}
} // namespace

void caseAW11()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    qputenv("QB_LS_PORT", "0");
    qputenv("QB_LS_NO_DISCOVERY", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    pk::setOwnCard(QStringLiteral("dev-tablet"), QStringLiteral("Lenovo Idea Tab Pro"), {});
    AppSettings &as = AppSettings::instance();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    as.backupDir = ctx().work + QStringLiteral("/aw11-backups");
    // the one key for everything, as writers had it before
    crypto::KeyRing &ring = crypto::KeyRing::device();
    const QByteArray pass = "the writer's passphrase";
    const crypto::Recipients oldKeys{ring.createKey(QStringLiteral("Quillbinder key"), pass), ring.createKey(QStringLiteral("Quillbinder recovery key"), "the recovery words"), {}};
    ring.removeKey(oldKeys.recovery, true);
    ring.unlock(oldKeys.writer, pass);
    crypto::KeyStore::system().write(crypto::KeyStore::passphraseEntry(oldKeys.writer), pass);
    ring.save(crypto::KeyRing::deviceDir());
    crypto::keyfolder::setRoles(crypto::keyfolder::Roles{oldKeys.writer, oldKeys.recovery});

    MainWindow *w = openWindow(smallProject(ctx().work + QStringLiteral("/aw11-0"), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship")));
    if (!w || !w->project())
        return;
    settle(800);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        QTranslator german, ofQt; // (for this round alone: they leave the program with it)
        if (way) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const bool wide = way == 0;
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        // (Android 0.114.0) the six words are in no picture that Android takes of the screen: the window is one black area there. The run's picture of it,
        // to be looked at, is the program's own drawing
        const auto colorsOf = [&](QWidget *d, const char *name) {
            const QImage all = screenPicture(QStringLiteral("%1-%2").arg(QLatin1String(name), tag));
            const QRect part = QRect(plat::droid::onScreen(d, d->mapToGlobal(QPoint(0, 0))), plat::droid::onScreen(d, d->mapToGlobal(QPoint(d->width() - 1, d->height() - 1)))) & all.rect();
            QSet<QRgb> colors;
            for (int y = part.top(); y <= part.bottom(); ++y)
                for (int x = part.left(); x <= part.right(); ++x)
                    colors << (all.pixel(x, y) & 0xffffff);
            return colors;
        };
        const auto hidden = [&](QWidget *d, const char *name, const QString &what) {
            shot(d, QStringLiteral("%1-%2").arg(QLatin1String(name), tag));
            const QSet<QRgb> colors = colorsOf(d, QByteArray(name).append("-screen").constData());
            check(colors == QSet<QRgb>{0}, who + what + QStringLiteral(" is in no picture of the screen"), QStringLiteral("%1 colors").arg(colors.size()));
        };
        const auto whole = [&](QWidget *d, const QString &what) {
            QStringList bad;
            // (Android gives a new window its place a moment later)
            waitFor([&] { bad = notWhole(d); return bad.isEmpty(); }, 5000);
            check(bad.isEmpty(), who + what + QStringLiteral(" is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        };
        const auto tap = [&](QWidget *b, const char *name) {
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
            hand.tap(b, b->rect());
        };
        // a field is tapped, the keyboard comes, and the whole window stands above it
        const auto write = [&](QDialog *d, QWidget *field, const char *name, const QString &what) {
            const auto open = [] { return QGuiApplication::inputMethod()->isVisible() && QGuiApplication::inputMethod()->keyboardRectangle().height() > 100; };
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
            hand.setBrief(true); // (a finger that rests in an empty field asks for its menu, and the keyboard closes for that)
            hand.tap(field, field->rect());
            hand.setBrief(false);
            check(waitFor([&] { return open() && field->hasFocus(); }, 10000), who + what + QStringLiteral(" opens the on-screen keyboard with a tap into its field"), hand.way());
            waitFor([&] { return d->frameGeometry().bottom() < plat::droid::keyboardEdge(d); }, 4000);
            settle(800);
            const QRect f = d->frameGeometry();
            check(open() && f.bottom() < plat::droid::keyboardEdge(d) && f.top() >= 0, who + what + QStringLiteral(" stands above the keyboard with its buttons"),
                  QStringLiteral("window %1 to %2, keyboard at %3").arg(f.top()).arg(f.bottom()).arg(plat::droid::keyboardEdge(d)));
        };
        // Words with a space between them. `letters`: that many of them on the on-screen keyboard itself (known only for the tablet held wide), the others
        // as the keys of a keyboard
        const auto type = [&](const QStringList &words, int letters, const std::function<QString()> &text, const std::function<void()> &clear) {
            const QString wanted = words.join(QLatin1Char(' '));
            QStringList steps;
            const auto keys = [&](qsizetype from) {
                for (qsizetype i = from; i < words.size(); ++i) {
                    if (i > 0)
                        steps << QStringLiteral("input keyevent 62"); // (the space)
                    steps << QStringLiteral("input text %1").arg(words[i]);
                }
            };
            if (wide && letters > 0) {
                const QString first = words.mid(0, letters).join(QLatin1Char(' '));
                for (const QChar c : first) {
                    const QPoint p = keyFor(w, c);
                    steps << QStringLiteral("input touchscreen swipe %1 %2 %1 %2 70").arg(p.x()).arg(p.y());
                }
                outsideSteps(steps, 60000 + int(steps.size()) * 2000);
                bool came = waitFor([&] { return text().trimmed() == first; }, 4000);
                // (2026-12-29: on a busy tablet the finger rested so long that the keyboard gave the first letter's accent instead. Then the letters
                // are tapped once more, twice at the most; anything else that is wrong counts. 2026-12-30: a key of the first row gives its
                // digit then, "atta8n" for "attain", run 52662459041; the words have no digits)
                const auto plain = [](const QString &t) {
                    const QString row = QStringLiteral("qwertyuiop"), digits = QStringLiteral("1234567890");
                    QString l;
                    for (const QChar c : t.trimmed().normalized(QString::NormalizationForm_D))
                        if (!c.isMark())
                            l += digits.contains(c) ? row[digits.indexOf(c)] : c;
                    return l;
                };
                for (int again = 0; again < 2 && !came && plain(text()) == first; ++again) {
                    note(who + QStringLiteral("a letter came with an accent or as its key's digit (\"%1\"): the finger rested too long; tapped once more").arg(text()));
                    clear();
                    outsideSteps(steps, 60000 + int(steps.size()) * 2000);
                    came = waitFor([&] { return text().trimmed() == first; }, 4000);
                }
                steps.clear();
                check(came, who + QStringLiteral("letters tapped on the on-screen keyboard come in as they are"), QStringLiteral("%1 letters meant, \"%2\" came for \"%3\"").arg(first.size()).arg(text(), first));
                if (came) {
                    keys(letters);
                } else {
                    clear();
                    keys(0);
                }
            } else {
                keys(0);
            }
            if (!steps.isEmpty())
                outsideSteps(steps, 60000 + int(steps.size()) * 2000);
            return waitFor([&] { return text().simplified() == wanted; }, 6000);
        };
        // the recovery sheet as a writer uses it: the words are read, two of them typed. Its words
        const auto sheet = [&](QDialog *d, const char *name) {
            const QString what = QStringLiteral("the recovery sheet (%1)").arg(QLatin1String(name));
            whole(d, what);
            hidden(d, name, what);
            if (QLatin1String(name) == QLatin1String("sheet")) // (looked at by eye as well)
                outsideSteps({QStringLiteral("recents recents-sheet-%1").arg(tag)}, 60000);
            QStringList words;
            for (int i = 1; i <= 6; ++i)
                if (const auto *l = d->findChild<QLabel *>(QStringLiteral("sheetWord%1").arg(i)))
                    words << l->text();
            auto *a = d->findChild<QLineEdit *>(QStringLiteral("sheetAskA")), *b = d->findChild<QLineEdit *>(QStringLiteral("sheetAskB"));
            const auto asked = [&](const char *label) { return words.value(d->findChild<QLabel *>(QLatin1String(label))->text().remove(QRegularExpression(QStringLiteral("[^0-9]"))).toInt() - 1); };
            check(words.size() == 6 && a && b, who + what + QStringLiteral(" has six words"), words.join(QLatin1Char(' ')));
            if (words.size() != 6 || !a || !b)
                return QString();
            tap(d->findChild<QPushButton *>(QStringLiteral("sheetNext")), "sheetNext");
            check(waitFor([&] { return a->isVisible(); }, 3000), who + what + QStringLiteral(": a tap on \"I Have the Words on Paper\" goes on"), hand.way());
            settle(800);
            write(d, a, "sheetAskA", what);
            const bool first = type({asked("sheetAskALabel")}, 1, [&] { return a->text(); }, [&] { a->clear(); });
            tap(b, "sheetAskB");
            waitFor([&] { return b->hasFocus(); }, 3000);
            const bool second = type({asked("sheetAskBLabel")}, 0, [&] { return b->text(); }, [&] { b->clear(); });
            check(first && second, who + what + QStringLiteral(" takes the two words"), QStringLiteral("\"%1\", \"%2\"").arg(a->text(), b->text()));
            hidden(d, wide ? "typed" : "typed-de", what + QStringLiteral(" with two words typed"));
            // Enter on the keyboard is Finish; with a pen the button itself, the keyboard still open
            const QPointer<QDialog> there(d);
            if (wide)
                outsideSteps({QStringLiteral("input keyevent 66")}, 30000);
            else
                tap(d->findChild<QPushButton *>(QStringLiteral("sheetDone")), "sheetDone");
            check(waitFor([&] { return !there || !there->isVisible(); }, 5000), who + what + (wide ? QStringLiteral(" is finished with Enter") : QStringLiteral(" is finished with a tap on its button")), hand.way());
            return words.join(QLatin1Char(' '));
        };

        // the window for files and folders: a tap on the tablet's Download folder at its side, then on the file `name` ("": the folder itself is chosen), then on
        // its button
        const QString downloads = QStringLiteral("/storage/emulated/0/Download");
        const auto pick = [&](QDialog *d, const QString &name, const char *shows) {
            auto *fd = static_cast<QFileDialog *>(d);
            const auto rowOf = [](const QAbstractItemView *v, const QString &text) {
                for (int i = 0; v && v->model() && i < v->model()->rowCount(v->rootIndex()); ++i)
                    if (const QModelIndex at = v->model()->index(i, 0, v->rootIndex()); at.data().toString() == text)
                        return at;
                return QModelIndex();
            };
            const QString what = name.isEmpty() ? QStringLiteral("the folder") : QStringLiteral("the file");
            check(d->screen()->availableGeometry().contains(d->frameGeometry()), who + QStringLiteral("the window for choosing %1 is wholly on the screen").arg(what));
            auto *side = d->findChild<QListView *>(QStringLiteral("sidebar"));
            const QModelIndex place = rowOf(side, QStringLiteral("Download"));
            check(place.isValid(), who + QStringLiteral("... and has the tablet's Download folder at its side"));
            if (!place.isValid()) {
                picture(shows);
                return;
            }
            hand.begin(tag + QStringLiteral(" download"));
            hand.tap(side->viewport(), side->visualRect(place) & side->viewport()->rect());
            check(waitFor([&] { return QFileInfo(fd->directory().absolutePath()).canonicalFilePath() == QFileInfo(downloads).canonicalFilePath(); }, 4000),
                  who + QStringLiteral("... where a tap leads"), hand.way() + fd->directory().absolutePath());
            const QPointer<QDialog> there(d);
            QPushButton *open = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Open);
            if (!name.isEmpty()) {
                QAbstractItemView *view = nullptr;
                for (const char *kind : {"treeView", "listView"})
                    if (auto *v = d->findChild<QAbstractItemView *>(QLatin1String(kind)); v && v->isVisible())
                        view = v;
                check(waitFor([&] { return rowOf(view, name).isValid(); }, 6000), who + QStringLiteral("the backup is in its list"), name);
                if (rowOf(view, name).isValid())
                    view->scrollTo(rowOf(view, name));
                settle(500);
                picture(shows);
                const QModelIndex row = rowOf(view, name);
                if (!row.isValid())
                    return;
                hand.begin(tag + QStringLiteral(" backup"));
                hand.tap(view->viewport(), view->visualRect(row) & view->viewport()->rect());
                check(waitFor([&] { return !there || !there->isVisible() || (open && open->isEnabled()); }, 3000), who + QStringLiteral("a tap chooses it"), hand.way());
            } else {
                check(waitFor([&] { return open && open->isEnabled(); }, 3000), who + QStringLiteral("... and that folder can be chosen"));
                settle(500);
                picture(shows);
            }
            if (there && there->isVisible() && open)
                tap(open, "fileOpen");
            check(waitFor([&] { return !there || !there->isVisible(); }, 4000), who + QStringLiteral("... and its button takes %1").arg(what), hand.way());
        };

        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);
        if (way) {
            w->closeProject();
            check(w->openProject(smallProject(ctx().work + QStringLiteral("/aw11-1"), QStringLiteral("Der Leuchtturmwärter und das zwölfte Schiff"))), who + QStringLiteral("(a project of its own)"));
            settle(800);
        }
        const QString folder = w->project()->folderPath();

        step(who + QStringLiteral("File > Options > Encryption, and the sheet"));
        QString words;
        {
            const QPointer<OptionsDialog> od = new OptionsDialog(w);
            od->showSection(OptionsDialog::SEncryption);
            od->show();
            settle(1500);
            QStringList bad;
            if (!od->screen()->availableGeometry().contains(od->frameGeometry()))
                bad << QStringLiteral("the window is beyond the screen");
            for (const char *name : {"encProject", "encTest", "encNewWords", "encDevices", "encOffList"}) {
                auto *c = od->findChild<QAbstractButton *>(QLatin1String(name));
                if (!c || !c->isVisible() || c->visibleRegion().boundingRect() != c->rect() || c->width() + 1 < c->sizeHint().width())
                    bad << QStringLiteral("%1 is not in full sight").arg(QLatin1String(name));
            }
            check(bad.isEmpty(), who + QStringLiteral("the page shows its switch and its buttons in full"), bad.join(QLatin1String("; ")));
            picture("options");
            auto *box = od->findChild<QCheckBox *>(QStringLiteral("encProject"));
            hand.begin(tag + QStringLiteral(" encProject"));
            check(tickByHand(hand, box) && box->isChecked(), who + QStringLiteral("a tap ticks \"Encrypted project\""), hand.way());
            NextWindow next(QStringLiteral("recoverySheet"), [&](QDialog *d) { words = sheet(d, "sheet"); });
            od->accept();
            check(next.came(), who + QStringLiteral("OK shows the recovery sheet"));
            delete od;
        }
        check(waitFor([&] { return w->project() && w->project()->isEncrypted() && !QApplication::activeModalWidget(); }, 120000) && wholeText(w), who + QStringLiteral("the project is encrypted and open"));
        check(pk::wordsOpen(pk::projectFileOf(folder), words), who + QStringLiteral("... and the words on the sheet are the right ones"));
        settle(800);

        step(who + QStringLiteral("Test the Words..."));
        {
            const QPointer<OptionsDialog> od = new OptionsDialog(w);
            od->showSection(OptionsDialog::SEncryption);
            od->show();
            settle(1500);
            check(colorsOf(od, "options-after").size() > 20, who + QStringLiteral("the sheet is closed: the program can be photographed again"));
            outsideSteps({QStringLiteral("recents recents-options-%1").arg(tag)}, 60000);
            bool right = false;
            NextWindow next(QStringLiteral("recoveryWords"), [&](QDialog *d) {
                auto *edit = d->findChild<QPlainTextEdit *>(QStringLiteral("wordsEdit"));
                auto *go = d->findChild<QPushButton *>(QStringLiteral("wordsGo"));
                auto *said = d->findChild<QLabel *>(QStringLiteral("wordsSaid"));
                write(d, edit, "wordsEdit", QStringLiteral("the window for the six words"));
                // a word that none of the program's words is: the line below says so, in sight
                type({QStringLiteral("hosre")}, 0, [&] { return edit->toPlainText(); }, [&] { edit->clear(); });
                outsideSteps({QStringLiteral("input keyevent 62")}, 30000);
                check(waitFor([&] { return said->text().contains(QLatin1String("hosre")); }, 3000), who + QStringLiteral("a mistyped word is named while one writes"), said->text());
                shot(d, QStringLiteral("words-mistyped-%1").arg(tag));
                edit->clear();
                const bool all = type(words.split(QLatin1Char(' ')), 2, [&] { return edit->toPlainText(); }, [&] { edit->clear(); });
                check(all && go->isEnabled() && said->text().isEmpty(), who + QStringLiteral("the six words are taken as they are typed"), edit->toPlainText() + QStringLiteral(" / ") + said->text());
                hidden(d, "words", QStringLiteral("the window for the six words"));
                const QPointer<QDialog> there(d);
                tap(go, "wordsGo");
                check(waitFor([&] { return !there || !there->isVisible(); }, 8000), who + QStringLiteral("a tap on the button, with the keyboard open, tests them"), hand.way() + (said ? said->text() : QString()));
            });
            NextWindow box(QString(), [&](QDialog *d) {
                right = next.came();
                whole(d, QStringLiteral("the answer"));
                picture("words-right");
                auto *ok = static_cast<QMessageBox *>(d)->button(QMessageBox::Ok);
                const QPointer<QDialog> there(d);
                tap(ok, "wordsRight");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and OK closes it"), hand.way());
            });
            od->findChild<QPushButton *>(QStringLiteral("encTest"))->click();
            check(right, who + QStringLiteral("the program says that the words are right"));
            delete od;
        }
        QGuiApplication::inputMethod()->hide();
        settle(1200);

        step(who + QStringLiteral("Devices..."));
        {
            crypto::KeyRing others;
            crypto::Error e = crypto::Error::None;
            QString why, editor;
            for (const auto &[device, name, r] : {std::tuple("dev-pc", way ? QStringLiteral("Arbeitszimmer-PC") : QStringLiteral("Workstation"), pk::Right::Own),
                                                  std::tuple("dev-editor", way ? QStringLiteral("Laptop meiner Lektorin") : QStringLiteral("Laptop of my editor"), pk::Right::Reader)}) {
                const QString f = others.createProgramKey(QStringLiteral("Quillbinder device key"), "x", crypto::KeyRing::Passphrase::Random, &e);
                crypto::ServerKey card;
                card.device = QLatin1String(device);
                card.name = name;
                card.fingerprint = f;
                card.publicKey = others.exportPublicKey(f);
                card.proof = "proof";
                check(pk::writeFiles(folder, pk::letIn(folder, card, r, &why), &why), QStringLiteral("(a device has access)"), why);
                editor = f;
            }
            NextWindow next(QStringLiteral("projectAccess"), [&](QDialog *d) {
                whole(d, QStringLiteral("the list of the devices"));
                auto *list = d->findChild<QTreeWidget *>(QStringLiteral("accessList"));
                auto *lets = d->findChild<QCheckBox *>(QStringLiteral("accessLetsIn"));
                QTreeWidgetItem *it = nullptr;
                for (int i = 0; i < list->topLevelItemCount(); ++i)
                    if (list->topLevelItem(i)->text(0).startsWith(QLatin1String("Laptop")))
                        it = list->topLevelItem(i);
                check(it && list->topLevelItemCount() == 3, who + QStringLiteral("three devices are in it"));
                if (!it)
                    return;
                const QRect r = list->visualItemRect(it);
                hand.begin(tag + QStringLiteral(" device"));
                hand.tap(list->viewport(), r.adjusted(4, 2, -r.width() / 2, -2));
                check(waitFor([&] { return list->currentItem() == it && lets->isEnabled(); }, 2500), who + QStringLiteral("a tap chooses a device"), hand.way());
                hand.begin(tag + QStringLiteral(" accessLetsIn"));
                check(tickByHand(hand, lets) && pk::read(folder).find(editor) && pk::read(folder).find(editor)->right == pk::Right::LetsIn, who + QStringLiteral("... and \"May let in others\" takes a tap"), hand.way());
                settle(500);
                whole(d, QStringLiteral("the list after it"));
                picture("devices");
                NextWindow ask(QStringLiteral("accessRemoveAsk"), [&](QDialog *q) {
                    whole(q, QStringLiteral("the question before a device is removed"));
                    picture("remove");
                    auto *no = static_cast<QMessageBox *>(q)->button(QMessageBox::Cancel);
                    const QPointer<QDialog> there(q);
                    tap(no, "accessRemoveAsk");
                    check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and Cancel takes a tap"), hand.way());
                });
                d->findChild<QPushButton *>(QStringLiteral("accessRemove"))->click();
                check(ask.came() && pk::read(folder).devices.size() == 3, who + QStringLiteral("Remove... asks first"));
                auto *close = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close);
                const QPointer<QDialog> there(d);
                tap(close, "accessClose");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("Close closes the list"), hand.way());
            });
            crypto::projectSwitches().showAccess();
            check(waitFor([&] { return next.done(); }, 90000), who + QStringLiteral("the list opens"));
        }
        settle(800);

        step(who + QStringLiteral("a sheet that takes the place of another one"));
        {
            sheetui::Sheet s;
            s.title = w->project()->title();
            s.id = QStringLiteral("K7T2M");
            s.number = QStringLiteral("3F7A-21C0");
            s.words = QStringLiteral("abacus abdomen abdominal abide abiding ability");
            s.device = QStringLiteral("Lenovo Idea Tab Pro");
            s.date = QStringLiteral("2026-12-29");
            s.replaces = QStringLiteral("90BD-5E11");
            NextWindow next(QStringLiteral("recoverySheet"), [&](QDialog *d) {
                whole(d, QStringLiteral("the longest sheet"));
                shot(d, QStringLiteral("sheet-new-%1").arg(tag));
                const QPointer<QDialog> there(d);
                tap(d->findChild<QPushButton *>(QStringLiteral("sheetCancel")), "sheetCancel");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and Cancel takes a tap"), hand.way());
            });
            check(!sheetui::confirm(w, s) && next.came(), who + QStringLiteral("a new sheet can be turned away"));
        }
        settle(500);

        step(who + QStringLiteral("Change Over..."));
        QString wordsNow; // (of the project that is open from here on)
        {
            const QString old = smallProject(ctx().work + QStringLiteral("/aw11-old-%1").arg(way), way ? QStringLiteral("Das Haus am Ende der Mole") : QStringLiteral("The House at the End of the Pier"), &oldKeys);
            check(w->closeProject() && w->openProject(old) && w->project()->isEncrypted(), who + QStringLiteral("a project of before opens with its old key"));
            const QString place = w->project() ? w->project()->folderPath() : QString();
            settle(800);
            NextWindow next(QStringLiteral("changeOver"), [&](QDialog *d) {
                whole(d, QStringLiteral("the window Change Over"));
                picture("change-over");
                auto *go = d->findChild<QPushButton *>(QStringLiteral("changeOverGo"));
                check(go && go->isEnabled(), who + QStringLiteral("... is ready"));
                NextWindow s(QStringLiteral("recoverySheet"), [&](QDialog *q) { wordsNow = sheet(q, "sheet-old"); });
                if (go)
                    go->click(); // (it comes back when everything is done)
                auto *close = d->findChild<QPushButton *>(QStringLiteral("changeOverClose"));
                check(s.came() && close->isVisible(), who + QStringLiteral("it shows the sheet, and then what was done"));
                settle(800);
                whole(d, QStringLiteral("its last page"));
                picture("change-over-done");
                const QPointer<QDialog> there(d);
                tap(close, "changeOverClose");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and Close takes a tap"), hand.way());
            });
            check(changeover::run(w), who + QStringLiteral("the project is changed over"));
            const crypto::ProjectSettings now = crypto::settingsOf(place);
            check(!now.keySet.isEmpty() && now.converting.isEmpty() && w->project() && wholeText(w), who + QStringLiteral("... and has keys of its own and every text"));
        }
        QGuiApplication::inputMethod()->hide();
        settle(800);

        // (Android 0.115.0) the row of buttons is at its longest here: the old version of the project that was changed over can be deleted, too
        step(who + QStringLiteral("Remove From the List..."));
        {
            const QPointer<OptionsDialog> od = new OptionsDialog(w);
            od->showSection(OptionsDialog::SEncryption);
            od->show();
            settle(1500);
            auto *list = od->findChild<QTreeWidget *>(QStringLiteral("encProjectList"));
            auto *off = od->findChild<QPushButton *>(QStringLiteral("encOffList"));
            const QString nowOpen = w->project() ? crypto::settingsOf(w->project()->folderPath()).keySet : QString();
            QTreeWidgetItem *open = nullptr, *other = nullptr;
            for (int i = 0; i < list->topLevelItemCount(); ++i)
                (list->topLevelItem(i)->data(0, Qt::UserRole).toString() == nowOpen ? open : other) = list->topLevelItem(i);
            const int before = list->topLevelItemCount();
            check(open && other, who + QStringLiteral("the list has the open project and another one"), QString::number(before));
            if (open && other) {
                const auto choose = [&](QTreeWidgetItem *it, const char *name) {
                    list->scrollToItem(it);
                    settle(200);
                    const QRect r = list->visualItemRect(it) & list->viewport()->rect();
                    hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
                    hand.tap(list->viewport(), r.adjusted(4, 2, -r.width() / 2, -2));
                    return waitFor([&] { return it->isSelected(); }, 2500);
                };
                check(choose(open, "encOpen") && !off->isEnabled(), who + QStringLiteral("a tap chooses the open project, which cannot be taken off"), hand.way());
                settle(400);
                QStringList bad;
                if (!od->screen()->availableGeometry().contains(od->frameGeometry()))
                    bad << QStringLiteral("the window is beyond the screen");
                for (const char *name : {"encTest", "encNewWords", "encDevices", "encDeleteOld", "encOffList"}) {
                    auto *c = od->findChild<QAbstractButton *>(QLatin1String(name));
                    if (!c->isVisible() || c->visibleRegion().boundingRect() != c->rect() || c->width() + 1 < c->sizeHint().width())
                        bad << QStringLiteral("%1 is not in full sight (%2,%3 %4x%5 in %6x%7)").arg(QLatin1String(name)).arg(c->x()).arg(c->y()).arg(c->width()).arg(c->height()).arg(od->width()).arg(od->height());
                }
                check(bad.isEmpty(), who + QStringLiteral("the five buttons below the list are in full sight"), bad.join(QLatin1String("; ")));
                picture("options-five");
                const QString set = other->data(0, Qt::UserRole).toString();
                check(choose(other, "encOther") && off->isEnabled(), who + QStringLiteral("the other one can be taken off"), hand.way());
                NextWindow ask(QString(), [&](QDialog *q) {
                    whole(q, QStringLiteral("the question"));
                    picture("off-the-list");
                    auto *yes = static_cast<QMessageBox *>(q)->button(QMessageBox::Yes);
                    const QPointer<QDialog> there(q);
                    tap(yes, "offListYes");
                    check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and Yes takes a tap"), hand.way());
                });
                off->click();
                check(ask.came() && list->topLevelItemCount() == before - 1 && pk::hasAccess(set), who + QStringLiteral("the entry is gone, and the tablet keeps its access"));
            }
            delete od;
        }
        settle(500);

        step(who + QStringLiteral("Restore From Backup..., Another Backup File..."));
        {
            // as a backup of another device comes to a tablet, by a cable or out of a cloud: into the shared Download folder, not into the program's backups
            QString made, err;
            check(w->project() && backup::backupProject(w->project(), ctx().work + QStringLiteral("/aw11-from-%1").arg(way), 3, &made, &err), who + QStringLiteral("(a backup)"), err);
            const QString name = QFileInfo(made).fileName(), file = downloads + QLatin1Char('/') + name;
            QDir().mkpath(downloads);
            QFile::remove(file);
            check(QFile::copy(made, file), who + QStringLiteral("(... which lies in the Download folder)"), file);
            const QByteArray quiet = qgetenv("QB_NO_DIALOGS");
            qunsetenv("QB_NO_DIALOGS"); // (what was restored is said in a window: it belongs to this)
            NextWindow list(QStringLiteral("restoreBackupDialog"), [&](QDialog *d) {
                whole(d, QStringLiteral("the list of the backups"));
                picture("restore");
                const QPointer<QDialog> there(d);
                tap(d->findChild<QPushButton *>(QStringLiteral("restoreBackupOther")), "restoreBackupOther");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("\"Another Backup File...\" takes a tap"), hand.way());
            });
            NextWindow files(QStringLiteral("QFileDialog"), [&](QDialog *d) { pick(d, name, "restore-files"); });
            NextWindow result(QStringLiteral("restoreResult"), [&](QDialog *d) {
                whole(d, QStringLiteral("what was restored"));
                picture("restore-done");
                const QPointer<QDialog> there(d);
                tap(static_cast<QMessageBox *>(d)->defaultButton(), "restoreResult");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and it is opened with a tap"), hand.way());
            });
            w->findChild<QAction *>(QStringLiteral("restoreBackup"))->trigger();
            if (!quiet.isEmpty())
                qputenv("QB_NO_DIALOGS", quiet);
            check(list.came() && files.came() && result.came() && w->project() && w->project()->folderPath() == QFileInfo(w->lastRestoredProject()).absolutePath() && w->project()->isEncrypted() && wholeText(w),
                  who + QStringLiteral("a backup out of the Download folder is restored and open, with every text"), w->lastRestoreText());
            QFile::remove(file);
        }
        settle(800);

        step(who + QStringLiteral("Help > Encryption of Projects, Decrypt a Project..."));
        {
            // a backup that came from another device, on a tablet that has no access to the project
            QString made, err;
            check(w->project() && backup::backupProject(w->project(), ctx().work + QStringLiteral("/aw11-read-%1").arg(way), 3, &made, &err), who + QStringLiteral("(a backup)"), err);
            const QString name = QFileInfo(made).fileName(), file = downloads + QLatin1Char('/') + name;
            QFile::remove(file);
            check(QFile::copy(made, file), who + QStringLiteral("(... which lies in the Download folder)"), file);
            const crypto::Recipients keys = w->project() ? crypto::settingsOf(w->project()->folderPath()).recipients : crypto::Recipients{};
            w->closeProject();
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
            crypto::KeyRing::device().removeKey(keys.writer, true);
            crypto::KeyRing::device().removeKey(keys.recovery, true);
            w->findChild<QAction *>(QStringLiteral("encryptionGuide"))->trigger();
            settle(1500);
            auto *page = w->findChild<QTextBrowser *>(QStringLiteral("encryptionGuide"));
            const QPointer<QWidget> window = page ? page->window() : nullptr;
            check(window && window->isVisible() && window->screen()->availableGeometry().contains(window->frameGeometry()), who + QStringLiteral("the guide to encryption is open, wholly on the screen"));
            if (page && window) {
                bool there = false; // the button for it is on the first page that one sees
                for (QTextBlock b = page->document()->begin(); b.isValid(); b = b.next())
                    for (auto it = b.begin(); !it.atEnd(); ++it)
                        if (it.fragment().charFormat().anchorHref() == QLatin1String("qb-do:decrypt")) {
                            QTextCursor c(page->document());
                            c.setPosition(it.fragment().position() + 3);
                            there = there || page->viewport()->rect().contains(page->cursorRect(c));
                        }
                check(there, who + QStringLiteral("... with \"Decrypt a Project...\" in sight"));
                picture("guide");
                NextWindow next(QStringLiteral("decryptCopyDialog"), [&](QDialog *d) {
                    const QString what = QStringLiteral("the window Decrypt a Project");
                    whole(d, what);
                    picture("decrypt");
                    auto *edit = d->findChild<QLineEdit *>(QStringLiteral("decryptWords"));
                    auto *go = d->findChild<QPushButton *>(QStringLiteral("decryptGo"));
                    auto *where = d->findChild<QLineEdit *>(QStringLiteral("decryptPlace"));
                    check(!where->text().isEmpty() && QFileInfo(where->text()).isWritable() && where->text() == QDir::toNativeSeparators(AppSettings::instance().lastProjectDir),
                          who + QStringLiteral("... offers the folder of the projects for the copy"), where->text());
                    NextWindow files(QStringLiteral("QFileDialog"), [&](QDialog *f) { pick(f, name, "decrypt-files"); });
                    d->findChild<QPushButton *>(QStringLiteral("decryptChooseFile"))->click();
                    check(files.came() && edit->isVisible() && !go->isEnabled(), who + QStringLiteral("the backup is chosen, and it asks for the six words"), d->findChild<QLabel *>(QStringLiteral("decryptWhat"))->text());
                    NextWindow place(QStringLiteral("QFileDialog"), [&](QDialog *f) { pick(f, QString(), "decrypt-place"); });
                    d->findChild<QPushButton *>(QStringLiteral("decryptChoosePlace"))->click();
                    check(place.came() && QFileInfo(where->text()).canonicalFilePath() == QFileInfo(downloads).canonicalFilePath(), who + QStringLiteral("the copy goes into the folder that was chosen"), where->text());
                    settle(500);
                    whole(d, what + QStringLiteral(" with everything chosen"));
                    picture("decrypt-chosen");
                    if (!edit->isVisible())
                        return;
                    write(d, edit, "decryptWords", what);
                    const bool all = type(wordsNow.split(QLatin1Char(' ')), 1, [&] { return edit->text(); }, [&] { edit->clear(); });
                    const auto sees = [](const QWidget *x) { return x->visibleRegion().boundingRect().height() >= x->height() - 1; };
                    check(all && go->isEnabled() && sees(edit) && sees(go), who + QStringLiteral("the six words are typed in sight, with the button below them"), edit->text());
                    hidden(d, "decrypt-words", what + QStringLiteral(" with the words typed"));
                    tap(go, "decryptGo");
                    auto *done = d->findChild<QLabel *>(QStringLiteral("decryptDone"));
                    check(waitFor([&] { return done->isVisible(); }, 90000), who + QStringLiteral("a tap on the button, with the keyboard open, makes the copy"),
                          hand.way() + d->findChild<QLabel *>(QStringLiteral("decryptSaid"))->text());
                    settle(1800);
                    whole(d, QStringLiteral("what was done"));
                    picture("decrypt-done");
                    const QPointer<QDialog> still(d);
                    tap(d->findChild<QPushButton *>(QStringLiteral("decryptOpenProject")), "decryptOpenProject");
                    check(waitFor([&] { return !still || !still->isVisible(); }, 4000), who + QStringLiteral("... and \"Open the Copy\" takes a tap"), hand.way());
                });
                emit page->anchorClicked(QUrl(QStringLiteral("qb-do:decrypt")));
                const QString copy = w->project() ? w->project()->folderPath() : QString();
                check(next.came() && w->project() && !w->project()->isEncrypted() && wholeText(w) && QFileInfo(QFileInfo(copy).absolutePath()).canonicalFilePath() == QFileInfo(downloads).canonicalFilePath(),
                      who + QStringLiteral("the readable copy is open, with every text"), copy);
                check(!window || !window->isVisible(), who + QStringLiteral("... and the guide does not lie over it any more"));
                settle(500);
                picture("decrypt-opened");
                if (window)
                    window->close();
                w->closeProject();
                if (copy.contains(QLatin1String("/Download/")))
                    QDir(copy).removeRecursively();
            }
            QFile::remove(file);
        }
        QGuiApplication::inputMethod()->hide();
        settle(800);
        hand.leave();
        QCoreApplication::removeTranslator(&german);
        QCoreApplication::removeTranslator(&ofQt);
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    w->closeProject();
    dropWindow(w);
}

// ================================================================ A-W12 Check and Clean Up by hand
// (Android 0.114.0) Project > Check and Clean Up... on the screen of a 12-inch tablet: with a finger, wide, in English, and with a pen, upright, in
// German. The window before the look, another folder, the look, its four pages by a tap on each, a passage that stands only in a backup found with
// the on-screen keyboard open; then the cleanup itself: a tick set by a tap on the date, its question, the undo, once more, and deleting for good.
// (That the command itself takes a finger, a pen and a mouse is with every other one in A-T, A-P and A-X.)
void caseAW12()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    AppSettings &as = AppSettings::instance();
    const QString lost = QStringLiteral("Marta counted the boats, and none came back.");
    MainWindow *w = nullptr;
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        QTranslator german, ofQt;
        if (way) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        const auto whole = [&](QWidget *d, const QString &what) {
            QStringList bad;
            waitFor([&] { bad = notWhole(d); return bad.isEmpty(); }, 5000);
            check(bad.isEmpty(), who + what + QStringLiteral(" is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        };
        const auto tap = [&](QWidget *b, const QRect &r, const char *name) {
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
            hand.tap(b, r);
        };
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);

        // a project whose backup has a passage that the project has no more, and a folder with an older one
        const QString at = ctx().work + QStringLiteral("/aw12-%1").arg(way), older = at + QStringLiteral("/an old drive");
        const QString index = smallProject(at, way ? QStringLiteral("Der Leuchtturmwärter und das zwölfte Schiff") : QStringLiteral("The Lighthouse Keeper and the Twelfth Ship"));
        if (!w)
            w = openWindow(index);
        else
            check(w->closeProject() && w->openProject(index), who + QStringLiteral("(a project of its own)"));
        if (!w || !w->project())
            return;
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);
        Project *p = w->project();
        // (after the opening: a project that opens or closes reads the settings from their file again; the folder of every case's backups has other ones)
        as.backupDir = at + QStringLiteral("/backups");
        as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
        QString err;
        QTextDocument *text = p->docs()->text(p->draft()->children.first()->id);
        const QString before = text->toPlainText();
        QTextCursor(text).insertText(lost + QLatin1Char('\n'));
        check(p->save(&err) && backup::backupProject(p, as.backupDir, 0, nullptr, &err) && backup::backupProject(p, older, 0, nullptr, &err), who + QStringLiteral("(two backups)"), err);
        QTextCursor all(text);
        all.select(QTextCursor::Document);
        all.insertText(before);
        check(p->save(&err) && !text->toPlainText().contains(lost), who + QStringLiteral("(... and a passage that goes after them)"), err);

        showDoc(w, p->draft()->children.last());

        step(who + QStringLiteral("Project > Check and Clean Up..."));
        NextWindow next(QStringLiteral("projectCheckDialog"), [&](QDialog *x) {
            auto *d = static_cast<ProjectCheckDialog *>(x);
            whole(d, QStringLiteral("the window"));
            picture("check-start");
            NextWindow files(QStringLiteral("QFileDialog"), [&](QDialog *f) {
                check(f->screen()->availableGeometry().contains(f->frameGeometry()), who + QStringLiteral("the window for choosing a folder is wholly on the screen"));
                picture("check-folder");
            });
            d->findChild<QPushButton *>(QStringLiteral("checkAddFolder"))->click();
            check(files.came() && d->places().isEmpty(), who + QStringLiteral("another folder can be chosen, and nothing is added when that is canceled"));
            d->addPlace(older);
            settle(400);
            tap(d->findChild<QPushButton *>(QStringLiteral("checkLook")), d->findChild<QPushButton *>(QStringLiteral("checkLook"))->rect(), "checkLook");
            check(waitFor([&] { return d->result().ok; }, 90000), who + QStringLiteral("a tap on the button looks"), hand.way() + d->findChild<QLabel *>(QStringLiteral("checkSaid"))->text());
            if (!d->result().ok)
                return;
            check(d->result().copies.size() == 2, who + QStringLiteral("... at the backup and at the one in the other folder"), QString::number(d->result().copies.size()));
            settle(800);
            auto *tabs = d->findChild<QTabWidget *>(QStringLiteral("checkTabs"));
            const char *pages[] = {"overview", "passages", "copies", "files"};
            check(tabs->count() == 4, who + QStringLiteral("it has four pages"));
            for (const int i : {1, 2, 3, 0}) { // (the first one is there already)
                tap(tabs->tabBar(), tabs->tabBar()->tabRect(i), pages[i]);
                check(waitFor([&] { return tabs->currentIndex() == i; }, 3000), who + QStringLiteral("a tap opens the page \"%1\"").arg(tabs->tabText(i)), hand.way());
                settle(500);
                whole(d, QStringLiteral("the page \"%1\"").arg(tabs->tabText(i)));
                picture(QByteArray("check-").append(pages[i]).constData());
            }
            NextWindow numbers(QStringLiteral("QFileDialog"), [&](QDialog *f) {
                check(f->screen()->availableGeometry().contains(f->frameGeometry()), who + QStringLiteral("the window for saving the numbers is wholly on the screen"));
                check(static_cast<QFileDialog *>(f)->directory().absolutePath() == QDir(AppSettings::instance().lastProjectDir).absolutePath(), who + QStringLiteral("... and offers the folder of the projects, which other programs see"),
                      static_cast<QFileDialog *>(f)->directory().absolutePath());
                picture("check-numbers");
            });
            d->findChild<QPushButton *>(QStringLiteral("checkSaveNumbers"))->click();
            check(numbers.came(), who + QStringLiteral("the numbers can be saved"));
            tabs->setCurrentIndex(1);
            settle(500);
            auto *search = d->findChild<QLineEdit *>(QStringLiteral("checkSearch"));
            auto *findings = d->findChild<QTreeWidget *>(QStringLiteral("checkFindings"));
            auto *passage = d->findChild<QTextBrowser *>(QStringLiteral("checkText"));
            check(findings->topLevelItemCount() == 1 && passage->toPlainText().contains(lost), who + QStringLiteral("the passage that only the backups have is there"), passage->toPlainText());
            hand.setBrief(true); // (a finger that rests in an empty field asks for its menu)
            tap(search, search->rect(), "checkSearch");
            hand.setBrief(false);
            check(waitFor([&] { return QGuiApplication::inputMethod()->isVisible() && search->hasFocus(); }, 10000), who + QStringLiteral("a tap into the search opens the on-screen keyboard"), hand.way());
            settle(1500);
            const auto sees = [&](QWidget *x) { return x->mapToGlobal(QPoint(0, x->height() - 1)).y() < plat::droid::keyboardEdge(d) && x->mapToGlobal(QPoint(0, 0)).y() >= 0; };
            check(sees(search), who + QStringLiteral("... and the field stands above it"), QStringLiteral("window %1 to %2, keyboard at %3").arg(d->frameGeometry().top()).arg(d->frameGeometry().bottom()).arg(plat::droid::keyboardEdge(d)));
            outsideSteps({QStringLiteral("input text zzz")}, 30000);
            check(waitFor([&] { return search->text() == QLatin1String("zzz") && findings->topLevelItemCount() == 0; }, 6000), who + QStringLiteral("words that no passage has: the list is empty"), search->text());
            search->clear();
            outsideSteps({QStringLiteral("input text boats")}, 30000); // (the script takes small letters alone)
            check(waitFor([&] { return search->text() == QLatin1String("boats") && findings->topLevelItemCount() == 1; }, 6000), who + QStringLiteral("a word of the passage finds it"), search->text());
            picture("check-search");
            QGuiApplication::inputMethod()->hide();
            settle(1800);
            whole(d, QStringLiteral("the window after the keyboard"));
            auto *show = d->findChild<QPushButton *>(QStringLiteral("checkGoTo"));
            tap(show, show->rect(), "checkGoTo");
            check(waitFor([&] { return visiblePane(w)->currentItem() == p->draft()->children.first(); }, 4000), who + QStringLiteral("a tap shows the document in the editor"), hand.way());
            settle(800);
            whole(d, QStringLiteral("the window, still in front of it,"));
            // the writer goes to another app while it looks: Android stops the window's thread, the look goes on or waits, and its result
            // is there when the program is in front again (many copies of the older backup, so that it takes a while)
            if (!way) {
                const QFileInfoList zips = QDir(older).entryInfoList({QStringLiteral("*.zip")}, QDir::Files);
                int copies = 0;
                for (int i = 1; !zips.isEmpty() && i <= 60; ++i) {
                    const QString into = older + QStringLiteral("/%1").arg(i);
                    copies += QDir().mkpath(into) && QFile::copy(zips.first().filePath(), into + QLatin1Char('/') + zips.first().fileName()) ? 1 : 0;
                }
                auto *look = d->findChild<QPushButton *>(QStringLiteral("checkLook")), *stop = d->findChild<QPushButton *>(QStringLiteral("checkClose"));
                const QString closes = stop->text();
                d->findChild<QPushButton *>(QStringLiteral("checkAgain"))->click();
                bool running = false, away = false;
                const auto seen = QObject::connect(qApp, &QGuiApplication::applicationStateChanged, d, [&away](Qt::ApplicationState st) { away = away || st != Qt::ApplicationActive; });
                QTimer::singleShot(0, d, [&] {
                    running = !look->isEnabled() && stop->text() != closes;
                    outsideSteps({QStringLiteral("recents check-away")}, 60000);
                });
                look->click(); // (it comes back when the look is over)
                QObject::disconnect(seen);
                check(copies == 60 && running && away, who + QStringLiteral("(another app comes in front while the program looks)"),
                      QStringLiteral("%1 copies, looking: %2, away: %3").arg(copies).arg(running).arg(away));
                check(waitFor([&] { return look->isHidden() && stop->text() == closes; }, 90000) && d->result().ok && d->result().copies.size() == 62,
                      who + QStringLiteral("... back in the program, the look has its result"), d->findChild<QLabel *>(QStringLiteral("checkSaid"))->text() + QString::number(d->result().copies.size()));
                settle(800);
                whole(d, QStringLiteral("the window with the new result"));
            }
            // the cleanup: one backup goes, is brought back, goes again, and is deleted for good
            const auto tapIt = [&](const char *name) {
                auto *b = d->findChild<QPushButton *>(QLatin1String(name));
                const bool can = b && b->isVisible() && b->isEnabled();
                check(can, who + QStringLiteral("(the button %1 can be tapped)").arg(QLatin1String(name)));
                if (can)
                    tap(b, b->rect(), name);
            };
            const auto answered = [&](const char *question, const char *button, const char *pictureOf) { // (a tap on the button, the question, and its first button)
                NextWindow ask(QLatin1String(question), [&](QDialog *q) {
                    whole(q, QStringLiteral("the question \"%1\"").arg(QLatin1String(question)));
                    picture(pictureOf);
                    auto *yes = q->findChild<QPushButton *>(QStringLiteral("yes"));
                    const QPointer<QDialog> asks(q);
                    tap(yes, yes->rect(), question);
                    check(waitFor([&] { return !asks || !asks->isVisible(); }, 3000), who + QStringLiteral("... and it takes a tap"), hand.way());
                });
                d->findChild<QPushButton *>(QLatin1String(button))->click(); // (it comes back when the work is done)
                check(ask.came(), who + QStringLiteral("%1 asks first").arg(QLatin1String(button)));
                settle(800);
            };
            const auto zipsIn = [&] { return int(QDir(older).entryList({QStringLiteral("*.zip")}, QDir::Files).size()); };
            auto *list = d->findChild<QTreeWidget *>(QStringLiteral("cleanList"));
            for (const bool forGood : {false, true}) {
                if (d->findChild<QPushButton *>(QStringLiteral("checkBack"))->isVisible()) {
                    tapIt("checkBack");
                    settle(500);
                    d->findChild<QPushButton *>(QStringLiteral("checkLook"))->click();
                    settle(500);
                }
                tapIt("checkCleanUp");
                auto *tree = d->findChild<QTreeWidget *>(QStringLiteral("cleanBackups"));
                check(waitFor([&] { return tree->isVisible(); }, 3000), who + QStringLiteral("a tap on \"%1\" leads to what goes").arg(d->findChild<QPushButton *>(QStringLiteral("checkCleanUp"))->text()), hand.way());
                settle(500);
                whole(d, QStringLiteral("the page with what goes"));
                QTreeWidgetItem *one = nullptr;
                for (int f = 0; f < tree->topLevelItemCount(); ++f)
                    for (int i = 0; i < tree->topLevelItem(f)->childCount(); ++i) {
                        QTreeWidgetItem *x = tree->topLevelItem(f)->child(i);
                        const bool wanted = QFileInfo(x->toolTip(3)).absolutePath() == older;
                        if (x->data(0, Qt::CheckStateRole).isValid())
                            x->setCheckState(0, Qt::Unchecked);
                        one = wanted ? x : one;
                    }
                check(one, who + QStringLiteral("(the backup in the other folder is in the list)"));
                if (!one)
                    return;
                tree->scrollToItem(one, QAbstractItemView::PositionAtCenter);
                settle(500);
                const QRect date = tree->visualRect(tree->indexFromItem(one, 0));
                tap(tree->viewport(), date.adjusted(date.width() / 3, 0, 0, 0), "tick");
                check(waitFor([&] { return one->checkState(0) == Qt::Checked; }, 2500), who + QStringLiteral("a tap on its date gives it a tick"), hand.way());
                picture("check-choose");
                one->setCheckState(0, Qt::Checked);
                check(d->findChild<QPushButton *>(QStringLiteral("cleanStart"))->isEnabled(), who + QStringLiteral("... and the cleanup can start"));
                const int zips = zipsIn();
                answered("cleanQuestion", "cleanStart", "check-question");
                check(waitFor([&] { return list->isVisible(); }, 30000) && list->topLevelItemCount() == 1 && zipsIn() == zips - 1, who + QStringLiteral("the backup is put aside"),
                      d->findChild<QLabel *>(QStringLiteral("cleanReport"))->text() + d->findChild<QLabel *>(QStringLiteral("checkSaid"))->text() + QStringLiteral(" %1 %2").arg(zips).arg(zipsIn()));
                if (!list->isVisible() || list->topLevelItemCount() != 1)
                    return;
                whole(d, QStringLiteral("the page after the cleanup"));
                picture("check-cleaned");
                if (forGood) {
                    answered("cleanDeleteQuestion", "cleanDelete", "check-delete");
                    check(list->topLevelItemCount() == 0 && zipsIn() == zips - 1 && p->docs()->text(p->draft()->children.first()->id)->toPlainText() == before, who + QStringLiteral("... then deleted for good; the project's text is as it was"),
                          d->findChild<QLabel *>(QStringLiteral("cleanReport"))->text());
                } else {
                    answered("cleanUndoQuestion", "cleanUndo", "check-undo");
                    check(zipsIn() == zips, who + QStringLiteral("... and brought back"), d->findChild<QLabel *>(QStringLiteral("cleanReport"))->text());
                }
                whole(d, QStringLiteral("the page after that"));
            }
            tapIt("checkBack");
            settle(500);
            whole(d, QStringLiteral("the first page after the cleanups"));
            auto *close = d->findChild<QPushButton *>(QStringLiteral("checkClose"));
            const QPointer<QDialog> there(d);
            tap(close, close->rect(), "checkClose");
            check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("Close takes a tap"), hand.way());
        });
        w->findChild<QAction *>(QStringLiteral("checkProject"))->trigger();
        check(next.came(), who + QStringLiteral("the command opens its window"));
        QGuiApplication::inputMethod()->hide();
        settle(800);

        step(who + QStringLiteral("File > Check and Clean Up a Project..."));
        {
            check(w->closeProject(), who + QStringLiteral("(no project is open)"));
            settle(500);
            NextWindow choice(QStringLiteral("startDialog"), [&](QDialog *d) {
                whole(d, QStringLiteral("the choice of a project"));
                picture("check-which");
                QListWidget *list = nullptr;
                for (auto *l : d->findChildren<QListWidget *>())
                    list = l->isVisible() ? l : list;
                QListWidgetItem *it = nullptr;
                for (int i = 0; list && i < list->count(); ++i)
                    if (list->item(i)->data(Qt::UserRole).toString().startsWith(at + QLatin1Char('/')))
                        it = list->item(i);
                check(it, who + QStringLiteral("... the project is in it"));
                if (!it)
                    return;
                tap(list->viewport(), list->visualItemRect(it), "project");
                check(waitFor([&] { return list->currentItem() == it; }, 2500), who + QStringLiteral("a tap chooses it"), hand.way());
                list->setCurrentItem(it);
                auto *go = d->findChild<QPushButton *>(QStringLiteral("startCreate"));
                const QPointer<QDialog> there(d);
                tap(go, go->rect(), "startCreate");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("... and its button takes a tap"), hand.way());
            });
            NextWindow tool(QStringLiteral("projectCheckDialog"), [&](QDialog *d) {
                check(w->project() && w->project()->folderPath().startsWith(at + QLatin1Char('/')), who + QStringLiteral("the project is open, and the window for checking is there"));
                whole(d, QStringLiteral("the window for checking"));
                d->reject();
            });
            w->findChild<QAction *>(QStringLiteral("checkOtherProject"))->trigger();
            check(choice.came() && tool.came(), who + QStringLiteral("two windows, and nothing else to do"));
        }
        settle(800);
        hand.leave();
        QCoreApplication::removeTranslator(&german);
        QCoreApplication::removeTranslator(&ofQt);
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    w->closeProject();
    dropWindow(w);
}

// ================================================================ A-W13 what 0.115.0 changed in the windows, by hand
// (Android 0.115.0) On the screen of a 12-inch tablet, with a finger, wide, in English, and with a pen, upright, in German. The two color buttons of the
// format bar: a tap opens their small window and it stays (a finger has no place above the glass that would keep it open), a tap on a color applies it, a
// second tap on the button, a tap into the text, and a word from the on-screen keyboard close it; near the edge of the screen it is still whole.
void caseAW13()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    AppSettings &as = AppSettings::instance();
    MainWindow *w = openWindow(smallProject(ctx().work + QStringLiteral("/aw13"), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship")));
    if (!w || !w->project())
        return;
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        QTranslator german, ofQt;
        if (way) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        const auto whole = [&](QWidget *d, const QString &what) {
            QStringList bad;
            waitFor([&] { bad = notWhole(d); return bad.isEmpty(); }, 5000);
            check(bad.isEmpty(), who + what + QStringLiteral(" is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        };
        const auto tap = [&](QWidget *b, const QRect &r, const QString &name) {
            hand.begin(tag + QLatin1Char(' ') + name);
            hand.tap(b, r);
        };
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);

        step(who + QStringLiteral("the color buttons of the format bar"));
        BinderItem *chapter = w->project()->draft()->children.at(way);
        TextEditor *e = showDoc(w, chapter);
        if (!e)
            return;
        const auto choose = [&](const QString &word) {
            e->setFocus();
            e->setTextCursor(e->document()->find(word));
            settle(300);
            return e->textCursor().selectedText() == word;
        };
        const auto formatOf = [&](const QString &word) { return e->document()->find(word).charFormat(); };
        const QColor blue = ColorPickButton::palette().at(1).second;
        for (const char *name : {"textColorButton", "highlightButton"}) {
            auto *b = w->findChild<ColorPickButton *>(QLatin1String(name));
            const bool text = b && b->kind() == ColorPickButton::TextColor;
            const QString what = text ? QStringLiteral("text color") : QStringLiteral("highlight");
            const QString word = text ? QStringLiteral("lighthouse") : QStringLiteral("ships");
            const auto open = [&] { return b->popup() && b->popup()->isVisible(); };
            check(b && b->isVisible() && b->visibleRegion().boundingRect() == b->rect(), who + QStringLiteral("(the button for the %1 is in sight)").arg(what));
            if (!b || !b->isVisible())
                continue;
            check(choose(word) && b->isEnabled() && b->shown() == (text ? ColorPickButton::Shown::One : ColorPickButton::Shown::Nothing), who + QStringLiteral("the button for the %1 shows the ordinary color of a word").arg(what));
            const QString before = e->document()->toHtml();
            tap(b, b->rect(), QLatin1String(name));
            check(waitFor([&] { return open(); }, 2500), who + QStringLiteral("a tap on the button for the %1 opens the colors").arg(what), hand.way());
            // (a mouse that is on neither of them closes the window after half a second: a finger that has gone is on neither)
            settle(2500);
            check(open() && e->document()->toHtml() == before, who + QStringLiteral("... they stay open, and the text is as it was"));
            if (!open())
                continue;
            whole(b->popup(), QStringLiteral("the window with the colors"));
            QStringList small;
            for (const QToolButton *s : b->popup()->findChildren<QToolButton *>())
                if (s->width() < 32 || s->height() < 32)
                    small << QStringLiteral("%1 %2x%3").arg(s->objectName()).arg(s->width()).arg(s->height());
            check(small.isEmpty() && b->popup()->lastUsed(), who + QStringLiteral("... each large enough for a finger, the one used last in front"), small.join(QLatin1String("; ")));
            picture(text ? "colors-text" : "colors-highlight");
            tap(b, b->rect(), QLatin1String(name) + QStringLiteral(" again"));
            check(waitFor([&] { return !open(); }, 2500), who + QStringLiteral("a second tap on the button closes them"), hand.way());
            settle(900);
            check(!open(), who + QStringLiteral("... for good"));
            // a color
            choose(word);
            tap(b, b->rect(), QLatin1String(name) + QStringLiteral(" for blue"));
            waitFor([&] { return open(); }, 2500);
            if (open())
                tap(b->popup()->swatches().at(1), b->popup()->swatches().at(1)->rect(), QStringLiteral("blue"));
            check(waitFor([&] { return !open() && (text ? formatOf(word).foreground() : formatOf(word).background()).color() == blue; }, 2500) && b->shownColor() == blue,
                  who + QStringLiteral("a tap on blue colors the word, and the button shows it"), hand.way() + b->shownColor().name());
            picture(text ? "text-blue" : "highlight-blue");
            // and away again
            choose(word);
            tap(b, b->rect(), QLatin1String(name) + QStringLiteral(" for none"));
            waitFor([&] { return open(); }, 2500);
            if (open())
                tap(b->popup()->swatches().at(6), b->popup()->swatches().at(6)->rect(), QStringLiteral("none"));
            check(waitFor([&] { return !open() && (text ? formatOf(word).foreground() : formatOf(word).background()).style() == Qt::NoBrush; }, 2500),
                  who + QStringLiteral("a tap on the last one takes the color away"), hand.way());
            check((text ? as.barTextColor : as.barHighlightColor) == blue, who + QStringLiteral("... and blue stays the color used last"));
            // closed from the text: by a tap, and by a word from the on-screen keyboard
            tap(b, b->rect(), QLatin1String(name) + QStringLiteral(" and the text"));
            waitFor([&] { return open(); }, 2500);
            const QRect paper = e->viewport()->rect();
            const QRect blank(paper.width() / 3, paper.height() / 3, paper.width() / 4, 60);
            hand.setBrief(true);
            tap(e->viewport(), blank, QStringLiteral("the text"));
            check(waitFor([&] { return !open(); }, 2500), who + QStringLiteral("a tap into the text closes them, too"), hand.way());
            // (a finger that rests where there is no word asks for the text's menu, and the next tap would only close that. While the colors close, an emulated
            // tablet is so busy that a tap of 80 ms lasts half a second: runs 53017222054 and 53023742546)
            for (int i = 0; i < 3 && waitFor([] { return QApplication::activePopupWidget() != nullptr; }, 1500); ++i) {
                note(QStringLiteral("  the tap was a long one on this machine, and the text's menu came; once more"));
                QApplication::activePopupWidget()->close();
                settle(1500);
                tap(e->viewport(), blank, QStringLiteral("the text, once more"));
            }
            hand.setBrief(false);
            waitFor([] { return QGuiApplication::inputMethod()->isVisible(); }, 6000);
            settle(1200);
            tap(b, b->rect(), QLatin1String(name) + QStringLiteral(" and a word"));
            const bool there = waitFor([&] { return open(); }, 2500);
            const qsizetype letters = e->toPlainText().size();
            outsideSteps({QStringLiteral("input text z")}, 30000);
            check(there && waitFor([&] { return !open() && e->toPlainText().size() == letters + 1; }, 5000), who + QStringLiteral("... and so does writing on; the letter is in the text"),
                  QStringLiteral("the tap %1 them, now they are %2; %3 letters, before %4; %5").arg(there ? QStringLiteral("opened") : QStringLiteral("did not open"), open() ? QStringLiteral("open") : QStringLiteral("closed"))
                      .arg(e->toPlainText().size()).arg(letters).arg(hand.way()));
            QGuiApplication::inputMethod()->hide();
            settle(1500);
        }
        // Android's Back closes the colors and nothing else
        if (auto *b = w->findChild<ColorPickButton *>(QStringLiteral("textColorButton")); b && b->isVisible()) {
            tap(b, b->rect(), QStringLiteral("back"));
            const bool there = waitFor([&] { return b->popup() && b->popup()->isVisible(); }, 2500);
            settle(1200); // (a pen that is still above the button brings its help text up over the colors: Back closes both)
            const bool tip = QToolTip::isVisible();
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
            const bool closed = waitFor([&] { return (!b->popup() || !b->popup()->isVisible()) && !QToolTip::isVisible(); }, 3000);
            check(there && closed && w->isVisible() && QGuiApplication::applicationState() == Qt::ApplicationActive,
                  who + QStringLiteral("Android's Back closes the colors, and the program stays in front"),
                  QStringLiteral("opened: %1, with the help text: %2, closed: %3, in front: %4; %5").arg(there).arg(tip).arg(closed)
                      .arg(QGuiApplication::applicationState() == Qt::ApplicationActive).arg(hand.way()));
        }
        settle(800);
        // a button at the very edge, where a wide window has no room to its right
        {
            ColorPickButton edge(ColorPickButton::Highlight, w);
            edge.setIconSize(QSize(24, 24));
            edge.resize(34, 34);
            edge.move(w->width() - edge.width() - 2, w->height() / 3);
            edge.show();
            edge.raise();
            settle(400);
            tap(&edge, edge.rect(), QStringLiteral("edge"));
            check(waitFor([&] { return edge.popup() && edge.popup()->isVisible(); }, 2500), who + QStringLiteral("a button at the right edge opens the colors"), hand.way());
            if (edge.popup())
                whole(edge.popup(), QStringLiteral("the window of a button at the right edge"));
            picture("colors-edge");
            edge.hidePopup();
        }
        settle(500);
        hand.leave();
        QCoreApplication::removeTranslator(&german);
        QCoreApplication::removeTranslator(&ofQt);
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W14 the login of a sync server, by hand
// (Android 0.115.0) File > Options > Live Sync with a finger, wide, in English, and with a pen, upright, in German: the page needs no scrolling sideways, the
// server's address, the user name, and the password are typed with the on-screen keyboard, the field in use stays above it, no capital letter and no word of the
// keyboard's own comes in, Enter does not close the options, and the login is kept, the password nowhere. Then the window for a project's own server.
// Nothing goes online: sync over the internet stays off.
void caseAW14()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    qputenv("QB_LS_PORT", "0");
    qputenv("QB_LS_NO_DISCOVERY", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    MainWindow *w = openWindow(smallProject(ctx().work + QStringLiteral("/aw14"), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship")));
    if (!w || !w->project())
        return;
    settle(800);
    livesync::liveSyncControl().setEnabled(true);
    check(waitFor([] { return livesync::liveSyncControl().enabled(); }, 20000) && !livesync::liveSyncControl().wanEnabled(), QStringLiteral("(Live Sync is on, not over the internet)"));
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    // (an invented login; its key is the one that tests/v0115a_tests.cpp and the server's own script work out as well)
    const QStringList password{QStringLiteral("the"), QStringLiteral("weir"), QStringLiteral("at"), QStringLiteral("dusk")};
    const QString key = QStringLiteral("bdc360a1e95ee7b192a1013f078cc04a9af3c07cd2b8c0e8a6d1d758be750ecb");
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Hand hand(tool, seed);
        QTranslator german, ofQt;
        if (way) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        const QString who = QStringLiteral("%1, %2: ").arg(nameOf(tool), way ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        const QString tag = QStringLiteral("%1-%2").arg(nameOf(tool), way ? QStringLiteral("upright") : QStringLiteral("wide"));
        const auto picture = [&](const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); };
        const auto keyboard = [] { return QGuiApplication::inputMethod()->isVisible() && QGuiApplication::inputMethod()->keyboardRectangle().height() > 100; };
        // a field is tapped, the keyboard is there, the field above it; then the words come from the keyboard
        const auto fill = [&](QDialog *d, const char *name, const QStringList &words, const QString &what) {
            auto *f = d->findChild<QLineEdit *>(QLatin1String(name));
            check(f && f->isVisible() && f->isEnabled(), who + QStringLiteral("(the field for %1 is there)").arg(what));
            if (!f)
                return;
            hand.begin(tag + QLatin1Char(' ') + QLatin1String(name));
            hand.setBrief(true); // (a finger that rests in an empty field asks for its menu, and the keyboard closes for that)
            hand.tap(f, f->rect() & f->visibleRegion().boundingRect());
            hand.setBrief(false);
            check(waitFor([&] { return f->hasFocus() && keyboard(); }, 10000), who + QStringLiteral("a tap into the field for %1 opens the on-screen keyboard").arg(what), hand.way());
            const auto above = [&] {
                return f->visibleRegion().boundingRect().height() + 2 >= f->height() && f->mapToGlobal(QPoint(0, f->height() - 1)).y() < plat::droid::keyboardEdge(d);
            };
            // (a window as tall as the options stays, and Android moves the whole program up for the field)
            const auto places = [&] { return QStringLiteral("the field ends at %1, the keyboard begins at %2").arg(f->mapToGlobal(QPoint(0, f->height() - 1)).y()).arg(plat::droid::keyboardEdge(d)); };
            check(waitFor(above, 5000), who + QStringLiteral("... and the field stands above it before a letter is typed"), places());
            settle(500);
            QStringList steps;
            for (qsizetype i = 0; i < words.size(); ++i) {
                if (i > 0)
                    steps << QStringLiteral("input keyevent 62"); // (the space)
                const QStringList parts = words[i].split(QLatin1Char('.')); // (the script takes letters, digits, and spaces alone)
                for (qsizetype k = 0; k < parts.size(); ++k) {
                    if (k > 0)
                        steps << QStringLiteral("input keyevent 56"); // (the period)
                    steps << QStringLiteral("input text %1").arg(parts[k]);
                }
            }
            outsideSteps(steps, 60000 + int(steps.size()) * 2000);
            const QString wanted = words.join(QLatin1Char(' '));
            check(waitFor([&] { return f->text() == wanted; }, 6000), who + QStringLiteral("... %1 comes in as typed").arg(what), f->text());
            check(waitFor(above, 5000), who + QStringLiteral("... and the field stands above the keyboard while one writes in it"), places());
        };
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(way)}, 30000);
        waitFor([w, way] { const QSize s = w->screen()->size(); return way ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);

        step(who + QStringLiteral("File > Options > Live Sync"));
        const QString host = way ? QStringLiteral("ships.example.org") : QStringLiteral("sync.example.org");
        livesync::setPrefWanServer(QString()); // (the first hand's login is kept: the fields are empty again for the second one)
        {
            const QPointer<OptionsDialog> od = new OptionsDialog(w);
            od->showSection(OptionsDialog::SLiveSync);
            od->show();
            settle(1500);
            auto *page = od->findChild<QWidget *>(QStringLiteral("liveSyncPage"));
            auto *address = od->findChild<QLineEdit *>(QStringLiteral("liveSyncWanServer"));
            QScrollArea *area = nullptr;
            for (QWidget *p = page; p && !area; p = p->parentWidget())
                area = qobject_cast<QScrollArea *>(p);
            check(page && address && area && od->screen()->availableGeometry().contains(od->frameGeometry()), who + QStringLiteral("the page is there, its window wholly on the screen"));
            if (!page || !address || !area)
                return;
            check(area->horizontalScrollBar()->maximum() == 0, who + QStringLiteral("... and needs no scrolling sideways"), QString::number(area->horizontalScrollBar()->maximum()));
            area->ensureWidgetVisible(address, 0, 8); // (at the lower edge, where the keyboard comes)
            settle(500);
            picture("page");
            fill(od, "liveSyncWanServer", {host}, QStringLiteral("the address"));
            fill(od, "liveSyncWanUser", {QStringLiteral("anna")}, QStringLiteral("the user name"));
            picture("keyboard");
            fill(od, "liveSyncWanPassword", password, QStringLiteral("the password"));
            auto *secret = od->findChild<QLineEdit *>(QStringLiteral("liveSyncWanPassword"));
            check(secret->displayText() != secret->text() && !secret->text().isEmpty(), who + QStringLiteral("the password is not to be read"));
            outsideSteps({QStringLiteral("input keyevent 66")}, 30000);
            check(waitFor([&] { return livesync::prefWanUser(host) == QLatin1String("anna") && secret->text().isEmpty(); }, 30000) && od->isVisible() && livesync::prefWanServer() == host,
                  who + QStringLiteral("Enter keeps the login and leaves the options open"), livesync::prefWanServer() + QLatin1Char(' ') + livesync::prefWanUser(host));
            check(livesync::wanSecret(host) == key, who + QStringLiteral("... with the key that belongs to it"), QStringLiteral("%1 characters").arg(livesync::wanSecret(host).size()));
            QGuiApplication::inputMethod()->hide();
            waitFor([&] { return !keyboard(); }, 5000);
            settle(800);
            picture("kept");
            auto *ok = od->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
            const QPointer<QDialog> there(od);
            hand.begin(tag + QStringLiteral(" ok"));
            hand.tap(ok, ok->rect());
            check(waitFor([&] { return !there || !there->isVisible(); }, 5000), who + QStringLiteral("OK closes the options"), hand.way());
            check(livesync::prefWanUser(host) == QLatin1String("anna") && livesync::wanSecret(host) == key && !livesync::liveSyncControl().wanEnabled(), who + QStringLiteral("... the login stays, and nothing goes online"));
            delete od;
        }
        settle(800);

        step(who + QStringLiteral("a project's own server"));
        {
            livesync::SyncServerDialog d(w);
            d.setModal(true);
            d.show();
            settle(1500);
            QStringList bad;
            waitFor([&] { bad = notWhole(&d); return bad.isEmpty(); }, 5000);
            check(bad.isEmpty(), who + QStringLiteral("the window for a project's own server is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
            picture("project-server");
            fill(&d, "syncServerAddress", {host}, QStringLiteral("the address"));
            check(d.frameGeometry().bottom() < plat::droid::keyboardEdge(&d) && d.frameGeometry().top() >= 0, who + QStringLiteral("... the window stands above the keyboard with its buttons"),
                  QStringLiteral("window %1 to %2, keyboard at %3").arg(d.frameGeometry().top()).arg(d.frameGeometry().bottom()).arg(plat::droid::keyboardEdge(&d)));
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000); // (Back closes the keyboard first)
            check(waitFor([&] { return !keyboard(); }, 5000) && d.isVisible(), who + QStringLiteral("Android's Back closes the keyboard, the window stays"));
            settle(800);
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
            check(waitFor([&] { return !d.isVisible(); }, 5000) && d.result() == QDialog::Rejected && w->isVisible(), who + QStringLiteral("... and once more closes the window, with nothing changed"));
        }
        settle(500);
        hand.leave();
        QCoreApplication::removeTranslator(&german);
        QCoreApplication::removeTranslator(&ofQt);
    }
    for (const char *host : {"sync.example.org", "ships.example.org"})
        livesync::forgetWanLogin(QLatin1String(host));
    livesync::setPrefWanServer(QString());
    livesync::liveSyncControl().setEnabled(false);
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ the functions of 0.116.0, by hand
namespace {
bool keyboardOpen() { return QGuiApplication::inputMethod()->isVisible() && QGuiApplication::inputMethod()->keyboardRectangle().height() > 100; }
void putKeyboardAway()
{
    QGuiApplication::inputMethod()->hide();
    waitFor([] { return !keyboardOpen(); }, 5000);
    settle(700);
}

// scrolled to, as the writer does it; what scrolls with a finger is A-T02's business
void bringIntoView(QWidget *w)
{
    for (QWidget *p = w->parentWidget(); p; p = p->parentWidget())
        if (auto *area = qobject_cast<QScrollArea *>(p))
            area->ensureWidgetVisible(w, 8, 8);
    settle(300);
}

// The round of a hand over the windows of one function: a finger, wide, in English, and a pen, upright, in German
// What the program hears of a drag, which is Android's own since Qt 6.12: the finger or the pen is taken away from the window, the drag's own events come
// in its place. For the words of a check that failed
class DragWatch : public QObject
{
public:
    DragWatch() { qApp->installEventFilter(this); }
    void begin()
    {
        m_heard.clear();
        m_n.clear();
        m_t.start();
    }
    QString heard() const
    {
        QStringList l = m_heard;
        for (const auto &[type, name] : kNames)
            l << QStringLiteral("%1 %2").arg(name).arg(m_n.value(type));
        return QStringLiteral("heard: ") + l.join(QLatin1String(", "));
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        const bool place = e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove || e->type() == QEvent::Drop;
        if (!o->isWindowType()) {
            if (const auto *d = e->type() == QEvent::DeferredDelete ? qobject_cast<QDrag *>(o) : nullptr)
                m_heard << QStringLiteral("a drag ended after %1 ms, at %2").arg(m_t.elapsed()).arg(d->target() ? QString::fromLatin1(d->target()->metaObject()->className()) : QStringLiteral("nothing"));
            return false;
        }
        for (const auto &[type, name] : kNames)
            if (e->type() == type && ((++m_n[type] == 1 && m_heard.size() < 12) || type == QEvent::Drop))
                m_heard << QStringLiteral("%1 in %2%3 after %4 ms").arg(name, o->objectName(), place ? QStringLiteral(" at %1,%2").arg(qRound(static_cast<QDropEvent *>(e)->position().x())).arg(qRound(static_cast<QDropEvent *>(e)->position().y())) : QString()).arg(m_t.elapsed());
        return false;
    }

private:
    inline static const QList<std::pair<QEvent::Type, QString>> kNames{{QEvent::TouchBegin, QStringLiteral("touch")}, {QEvent::TouchCancel, QStringLiteral("touch taken away")}, {QEvent::TouchEnd, QStringLiteral("touch up")},
                                                                       {QEvent::TabletPress, QStringLiteral("pen")}, {QEvent::TabletRelease, QStringLiteral("pen up")}, {QEvent::MouseButtonRelease, QStringLiteral("button up")},
                                                                       {QEvent::DragEnter, QStringLiteral("enter")}, {QEvent::DragMove, QStringLiteral("move")}, {QEvent::DragLeave, QStringLiteral("leave")}, {QEvent::Drop, QStringLiteral("drop")}};
    QHash<int, int> m_n;
    QStringList m_heard;
    QElapsedTimer m_t;
};

struct Round {
    Hand hand;
    QString who, tag;
    QTranslator german, ofQt;
    bool upright;
    Round(Tool tool, bool up, quint32 seed, MainWindow *w) : hand(tool, seed), upright(up)
    {
        who = QStringLiteral("%1, %2: ").arg(nameOf(tool), up ? QStringLiteral("upright, German") : QStringLiteral("wide"));
        tag = QStringLiteral("%1-%2").arg(nameOf(tool), up ? QStringLiteral("upright") : QStringLiteral("wide"));
        if (up) {
            check(german.load(QStringLiteral(":/translations/quillbinder_de.qm")) && ofQt.load(QStringLiteral(":/translations/qt_de.qm")), QStringLiteral("(the German texts are there)"));
            QCoreApplication::installTranslator(&german);
            QCoreApplication::installTranslator(&ofQt);
        }
        heartbeat();
        outsideSteps({QStringLiteral("rotate %1").arg(up ? 1 : 0)}, 30000);
        waitFor([w, up] { const QSize s = w->screen()->size(); return up ? s.height() > s.width() : s.width() > s.height(); }, 10000);
        settle(2000);
    }
    ~Round()
    {
        settle(500);
        hand.leave();
        if (upright) {
            QCoreApplication::removeTranslator(&german);
            QCoreApplication::removeTranslator(&ofQt);
        }
    }
    void picture(const char *name) { outsideSteps({QStringLiteral("screen %1-%2").arg(QLatin1String(name), tag)}, 60000); }
    // Something is taken from one place to another one. (A finger rests before it takes something along; a pen and a mouse need not. A drag is Android's own,
    // which takes over a finger or a pen that the system knows: one that the test gives to the window alone starts none, so Android's own command draws here)
    DragWatch drag;
    QString pull(QWidget *from, const QPoint &a, QWidget *to, const QPoint &b) { return pull(from, a, plat::droid::onScreen(to, to->mapToGlobal(b))); }
    QString pull(QWidget *from, const QPoint &a, const QPoint &there) // (`there`: on the screen)
    {
        const QPoint at = plat::droid::onScreen(from, from->mapToGlobal(a));
        drag.begin();
        const bool drawn = outsideSteps({QStringLiteral("input %1 %2 %3 %4 %5 1800").arg(hand.tool() == Tool::Finger ? QStringLiteral("touchscreen draganddrop") : QStringLiteral("stylus swipe")).arg(at.x()).arg(at.y()).arg(there.x()).arg(there.y())}, 30000);
        return QStringLiteral("from %1,%2 to %3,%4%5; ").arg(at.x()).arg(at.y()).arg(there.x()).arg(there.y()).arg(drawn ? QString() : QStringLiteral(" (not drawn)"));
    }
    void whole(QWidget *d, const QString &what)
    {
        QStringList bad;
        waitFor([&] { bad = notWhole(d); return bad.isEmpty(); }, 5000);
        check(bad.isEmpty(), who + what + QStringLiteral(" is wholly on the screen, nothing cut off"), bad.mid(0, 6).join(QLatin1String("; ")));
        check(!keyboardOpen(), who + QStringLiteral("... and no keyboard has come up by itself"));
    }
    void tap(QWidget *b, const QRect &r, const QString &name)
    {
        hand.begin(tag + QLatin1Char(' ') + name);
        hand.tap(b, r);
    }
    // a button of a window, by its name
    bool press(QWidget *in, const char *name)
    {
        auto *b = in->findChild<QAbstractButton *>(QLatin1String(name));
        const bool there = b && b->isVisible() && b->isEnabled();
        check(there, who + QStringLiteral("(the button %1 is there and can be pressed)").arg(QLatin1String(name)));
        if (!there)
            return false;
        bringIntoView(b);
        const QPointer<QAbstractButton> still(b);
        const QObject guard;
        bool clicked = false;
        QObject::connect(b, &QAbstractButton::clicked, &guard, [&] { clicked = true; });
        // (a choice and a tick take a tap on their mark or their words, not beside them: the row goes on behind the words)
        const bool words = qobject_cast<QRadioButton *>(b) || qobject_cast<QCheckBox *>(b);
        tap(b, words ? QRect(0, 0, qMin(b->width(), b->sizeHint().width()), b->height()) : b->rect(), QLatin1String(name));
        const bool ok = waitFor([&] { return clicked || !still; }, 2500);
        check(ok, who + QStringLiteral("... and a tap presses it"), hand.way());
        return ok;
    }
    // Words typed with the on-screen keyboard into a field (small letters, digits, and spaces: the script takes no others). `in`: what shows the letters
    void type(QWidget *field, QWidget *in, const QStringList &words, const std::function<QString()> &textNow, const QString &what)
    {
        bringIntoView(field);
        hand.begin(tag + QLatin1Char(' ') + field->objectName());
        hand.setBrief(true); // (a finger that rests in an empty field asks for its menu, and the keyboard closes for that)
        hand.tap(in, in->rect() & in->visibleRegion().boundingRect());
        hand.setBrief(false);
        check(waitFor([&] { return field->hasFocus() && keyboardOpen(); }, 10000), who + QStringLiteral("a tap into %1 opens the on-screen keyboard").arg(what), hand.way());
        const auto places = [&] { return QStringLiteral("the field ends at %1, the keyboard begins at %2").arg(field->mapToGlobal(QPoint(0, field->height() - 1)).y()).arg(plat::droid::keyboardEdge(field->window())); };
        const auto above = [&] { return field->mapToGlobal(QPoint(0, field->height() - 1)).y() < plat::droid::keyboardEdge(field->window()); };
        check(waitFor(above, 5000), who + QStringLiteral("... and the field stands above it"), places());
        QStringList steps;
        for (const QString &word : words) {
            if (!steps.isEmpty())
                steps << QStringLiteral("input keyevent 62"); // (the space)
            steps << QStringLiteral("input text %1").arg(word);
        }
        const QString before = textNow();
        outsideSteps(steps, 60000 + int(steps.size()) * 2000);
        const QString wanted = words.join(QLatin1Char(' '));
        check(waitFor([&] { return textNow().contains(wanted, Qt::CaseInsensitive); }, 8000), who + QStringLiteral("... and %1 takes what is typed").arg(what), before + QStringLiteral(" -> ") + textNow());
    }
    // A button that opens a menu, and a line of it. Such a menu holds the program until it is closed: the second tap comes from a timer (as in Walk::button)
    bool choose(QToolButton *b, const QString &line)
    {
        check(b && b->isVisible() && b->menu(), who + QStringLiteral("(the button with the menu is there)"));
        if (!b || !b->isVisible() || !b->menu())
            return false;
        bringIntoView(b);
        const QPointer<QMenu> m(b->menu());
        bool tapped = false, found = false, opened = false;
        QString has;
        QTimer t;
        QElapsedTimer stands;
        QObject::connect(&t, &QTimer::timeout, &t, [&] {
            if (!m || !m->isVisible() || tapped)
                return;
            if (!opened) {
                opened = true;
                stands.start();
            }
            if (stands.elapsed() < 900) // (a hand needs a moment, and a menu of a tablet, too)
                return;
            tapped = true;
            QStringList lines;
            for (QAction *a : m->actions()) {
                lines << plain(a->text());
                if (plain(a->text()) == line && a->isEnabled()) {
                    found = true;
                    hand.begin(tag + QLatin1Char(' ') + line);
                    hand.tap(m, m->actionGeometry(a));
                    break;
                }
            }
            has = lines.join(QLatin1String(" | "));
            if (!found && m)
                m->close();
        });
        t.start(120);
        tap(b, b->rect(), b->objectName());
        waitFor([&] { return tapped && (!m || !m->isVisible()); }, 9000);
        t.stop();
        if (m && m->isVisible())
            m->close();
        check(opened, who + QStringLiteral("a tap opens the menu of %1").arg(b ? b->objectName() : QString()), hand.way());
        check(found, who + QStringLiteral("... with the line \"%1\"").arg(line), has);
        settle(600);
        return found;
    }
};
} // namespace

// ================================================================ A-W15 the world of a series, by hand
// (Android 0.116.0) On the screen of a 12-inch tablet, with a finger, wide, in English, and with a pen, upright, in German: a series is started with a title typed
// on the on-screen keyboard, a field of a character's sheet is made one of this book alone and back from the menu of its mark, what the book adds is typed into the
// sheet, a second book joins with the list of what happens, and has the character with both.
void caseAW15()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    // the books: one with a character, one with nothing but texts, for each round
    QStringList first, second;
    for (int i = 0; i < 2; ++i) {
        first << smallProject(ctx().work + QStringLiteral("/aw15-a%1").arg(i), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship"));
        second << smallProject(ctx().work + QStringLiteral("/aw15-b%1").arg(i), QStringLiteral("The Harbor in Winter"));
        QString err;
        auto p = Project::open(first[i], &err);
        check(p != nullptr, QStringLiteral("(the first book)"), err);
        if (!p)
            return;
        qb::objects::Object o = *p->objects()->object(p->objects()->create(QStringLiteral("characters"), QString(), QStringLiteral("Mara Venn")));
        o.values.insert(QStringLiteral("hair"), QStringLiteral("black"));
        p->objects()->update(o);
        check(p->save(&err), QStringLiteral("(... with a character)"), err);
    }
    MainWindow *w = openWindow(first[0]);
    if (!w || !w->project())
        return;
    const auto character = [&]() -> const qb::objects::Object * {
        for (const qb::objects::Object *o : w->project()->objects()->objects())
            if (o->name == QLatin1String("Mara Venn"))
                return o;
        return nullptr;
    };
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        Round r(tool, way, seed, w);
        const QString &who = r.who;
        if (way)
            w->openProject(first[way]);
        settle(1200);
        QAction *command = w->findChild<QAction *>(QStringLiteral("series"));
        check(command && command->isEnabled() && w->project() && !w->project()->objects()->world()->active(), who + QStringLiteral("(a book without a series is open)"));
        if (!command || !w->project())
            return;

        step(who + QStringLiteral("Project > Series... starts a series"));
        {
            NextWindow start(QStringLiteral("seriesDialog"), [&](QDialog *d) {
                r.whole(d, QStringLiteral("the window Series"));
                r.picture("series-start");
                auto *title = d->findChild<QLineEdit *>(QStringLiteral("seriesNewTitle"));
                check(title, who + QStringLiteral("(the field for the title is there)"));
                if (!title)
                    return;
                r.type(title, title, {QStringLiteral("salt"), QStringLiteral("roads")}, [&] { return title->text(); }, QStringLiteral("the title of the series"));
                putKeyboardAway();
                if (!r.press(d, "seriesStart"))
                    return;
                check(waitFor([&] { return w->project()->objects()->world()->active(); }, 5000), who + QStringLiteral("the series begins with this book"));
                settle(900);
                r.whole(d, QStringLiteral("the list of the books and sheets"));
                r.picture("series-books");
                auto *books = d->findChild<QTreeWidget *>(QStringLiteral("seriesBooks"));
                check(books && books->topLevelItemCount() == 1, who + QStringLiteral("... and lists it"));
                const QPointer<QDialog> there(d);
                r.press(d, "seriesClose");
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("Close closes the window"), r.hand.way());
            });
            command->trigger();
            check(start.came(), who + QStringLiteral("the command opens the window"));
        }
        qb::series::World *world = w->project()->objects()->world();
        if (!world->active() || !character())
            return;

        step(who + QStringLiteral("the sheet of a character that the books share"));
        {
            const QString id = character()->id;
            ObjectsWindow *ow = ObjectsWindow::open(w->project(), id, w);
            settle(1800);
            ow->panel()->showObject(id);
            settle(600);
            ObjectForm *form = ow->panel()->form();
            SeriesMark *mark = form->seriesMark(QStringLiteral("f:hair"));
            check(mark && form->seriesBox()->isVisible() && mark->state() == qb::series::FieldState::Shared, who + QStringLiteral("the sheet says that the books share it, each field has its mark"));
            r.picture("series-sheet");
            if (mark) {
                check(mark->width() >= 30 && mark->height() >= 28, who + QStringLiteral("... large enough for a finger"), QStringLiteral("%1x%2").arg(mark->width()).arg(mark->height()));
                r.choose(mark, QCoreApplication::translate("qb::SeriesMark", "Change It Only in This Book"));
                check(waitFor([&] { return mark->state() == qb::series::FieldState::Own; }, 3000), who + QStringLiteral("the field is one of this book alone"));
                r.choose(mark, QCoreApplication::translate("qb::SeriesMark", "Use the Value of the Series"));
                check(waitFor([&] { return mark->state() == qb::series::FieldState::Shared; }, 3000) && character()->text(QStringLiteral("hair")) == QLatin1String("black"), who + QStringLiteral("... and back, with its text"));
            }
            QPlainTextEdit *state = form->seriesBox()->stateField();
            check(state, who + QStringLiteral("(the field for what this book adds is there)"));
            if (state) {
                r.type(state, state->viewport(), {QStringLiteral("lost"), QStringLiteral("her"), QStringLiteral("left"), QStringLiteral("arm")}, [&] { return state->toPlainText(); }, QStringLiteral("what this book adds"));
                r.picture("series-adds");
                putKeyboardAway();
                check(world->stateText(id, world->book()).contains(QLatin1String("lost her left arm"), Qt::CaseInsensitive), who + QStringLiteral("... and the series has it"), world->stateText(id, world->book()));
            }
            ow->close();
            settle(900);
        }
        QString err;
        check(w->project()->save(&err), who + QStringLiteral("(the first book is saved)"), err);

        step(who + QStringLiteral("the second book joins"));
        w->openProject(second[way]);
        settle(1500);
        {
            NextWindow join(QStringLiteral("seriesDialog"), [&](QDialog *d) {
                auto *known = d->findChild<QComboBox *>(QStringLiteral("seriesKnown"));
                // (in the second round the tablet knows the series of the first one, too, and the list has no order that one could count on)
                int at = -1;
                for (int i = 0; known && i < known->count(); ++i)
                    if (QFileInfo(known->itemData(i).toString()).canonicalFilePath() == QFileInfo(QFileInfo(first[way]).absolutePath()).canonicalFilePath())
                        at = i;
                check(known && known->isVisible() && at >= 0, who + QStringLiteral("the series that this tablet knows is offered"), known ? known->currentText() : QString());
                if (at >= 0)
                    known->setCurrentIndex(at);
                r.picture("series-join");
                // (the second window opens while the tap on the first one is still waited for, and holds it until it is closed)
                NextWindow list(QStringLiteral("seriesJoin"), [&](QDialog *j) {
                    r.whole(j, QStringLiteral("the window with what happens"));
                    r.picture("series-join-list");
                    auto *tree = j->findChild<QTreeWidget *>(QStringLiteral("seriesJoinList"));
                    bool there = false;
                    for (QTreeWidgetItemIterator it(tree); tree && *it; ++it)
                        for (int c = 0; c < tree->columnCount(); ++c)
                            there = there || (*it)->text(c).contains(QLatin1String("Mara Venn"));
                    check(there, who + QStringLiteral("... names the character that comes"));
                    r.press(j, "seriesJoinGo");
                });
                r.press(d, "seriesJoinKnown");
                check(waitFor([&] { return w->project()->objects()->world()->active(); }, 8000) && list.came(), who + QStringLiteral("Join... joins the series"));
                settle(900);
                r.whole(d, QStringLiteral("the list with both books"));
                auto *books = d->findChild<QTreeWidget *>(QStringLiteral("seriesBooks"));
                check(books && books->topLevelItemCount() == 2, who + QStringLiteral("... and lists both"), books ? QString::number(books->topLevelItemCount()) : QString());
                r.picture("series-both");
                r.press(d, "seriesClose");
            });
            QAction *again = w->findChild<QAction *>(QStringLiteral("series"));
            again->trigger();
            check(join.came(), who + QStringLiteral("the command opens the window in the second book"));
        }
        const qb::objects::Object *here = character();
        check(here && here->text(QStringLiteral("hair")) == QLatin1String("black"), who + QStringLiteral("the second book has the character, with its fields"));
        if (here) {
            QString adds;
            qb::series::World *second = w->project()->objects()->world();
            for (const qb::series::Book &b : second->books())
                adds += second->stateText(here->id, b.id);
            check(adds.contains(QLatin1String("lost her left arm"), Qt::CaseInsensitive), who + QStringLiteral("... and sees what the first one adds"), adds);
        }
        check(wholeText(w), who + QStringLiteral("... and its texts are as they were"));
        check(w->project()->save(&err), who + QStringLiteral("(saved)"), err);
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W16 the revision pass, by hand
// (Android 0.116.0) On the screen of a 12-inch tablet, with a finger, wide, in English, and with a pen, upright, in German: the book as finished pages; pages
// turned; the page made larger with two fingers; some words marked (the finger over them, the pen with a line at their foot); a note typed on the on-screen
// keyboard, with the field and its buttons above it; a few strokes by hand; Android's Back closes one thing after the other; the item in the to-do list at the
// side of the text, and Done. The text is the same afterwards.
void caseAW16()
{
    using revision::Marks;
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    QStringList books;
    for (int i = 0; i < 2; ++i) {
        books << smallProject(ctx().work + QStringLiteral("/aw16-%1").arg(i), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship"));
        QString err;
        auto p = Project::open(books[i], &err);
        check(p != nullptr, QStringLiteral("(the book)"), err);
        if (!p)
            return;
        // (several pages: the chapters get some more to tell)
        for (BinderItem *t : p->draft()->children) {
            QTextCursor c(p->docs()->text(t->id));
            c.movePosition(QTextCursor::End);
            for (int k = 1; k <= 18; ++k)
                c.insertText(QStringLiteral("\nOn the %1th evening the lamp was lit at eight, and the harbor lay so still that the bell of the last buoy could be heard in every room of the house.").arg(k + 3));
        }
        check(p->save(&err), QStringLiteral("(... with several pages)"), err);
    }
    MainWindow *w = openWindow(books[0]);
    if (!w || !w->project())
        return;
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        const bool finger = tool == Tool::Finger;
        Round r(tool, way, seed, w);
        const QString &who = r.who;
        if (way)
            w->openProject(books[way]);
        settle(1200);
        QAction *command = w->findChild<QAction *>(QStringLiteral("revisionPass"));
        check(command && command->isEnabled() && w->project() && !Marks::anyIn(w->project()->folderPath()), who + QStringLiteral("(a book without marks is open)"));
        if (!command || !w->project())
            return;
        const auto allTexts = [&] {
            QStringList l;
            for (BinderItem *t : w->project()->draft()->children)
                l << w->project()->docs()->text(t->id)->toPlainText();
            return l;
        };
        const QStringList texts = allTexts();

        step(who + QStringLiteral("Project > Revision Pass shows the finished pages"));
        command->trigger();
        QPointer<RevisionWindow> rw;
        waitFor([&] {
            for (QWidget *t : QApplication::topLevelWidgets())
                if (auto *x = qobject_cast<RevisionWindow *>(t); x && x->isVisible())
                    rw = x;
            return rw && rw->pages()->book() && !rw->isMaking();
        }, 60000);
        check(rw && rw->pages()->book() && rw->pages()->book()->pageCount() >= 4, who + QStringLiteral("the pages are there"), rw && rw->pages()->book() ? QString::number(rw->pages()->book()->pageCount()) : QStringLiteral("no pages"));
        if (!rw || !rw->pages()->book())
            return;
        settle(1500);
        r.whole(rw, QStringLiteral("the window with the pages"));
        r.picture("revision-pages");
        RevisionPages *v = rw->pages();
        QWidget *on = v->viewport();
        Marks *marks = w->project()->revisionMarks();
        const double wide = on->width(), high = on->height();
        v->setPage(0);
        settle(400);
        if (finger) {
            r.hand.begin(r.tag + QStringLiteral(" turn"));
            r.hand.draw(on, {{wide * 0.7, high * 0.5}, {wide * 0.3, high * 0.53}}, 260, 3);
            check(waitFor([&] { return v->page() > 0; }, 2000), who + QStringLiteral("a finger turns the page"), r.hand.way());
            r.hand.draw(on, {{wide * 0.3, high * 0.5}, {wide * 0.7, high * 0.53}}, 260, 3);
            check(waitFor([&] { return v->page() == 0; }, 2000), who + QStringLiteral("... and back"), r.hand.way());
        } else {
            r.press(rw, "revisionPageNext");
            check(waitFor([&] { return v->page() > 0; }, 2000), who + QStringLiteral("... the next page is there"));
            r.press(rw, "revisionPagePrev");
            check(waitFor([&] { return v->page() == 0; }, 2000), who + QStringLiteral("... and the one before"));
        }

        // where these words stand on the screen now
        const QString words = QStringLiteral("lighthouse keeper counted");
        const auto place = [&] {
            const int at = int(v->book()->text().indexOf(words));
            const int page = at < 0 ? -1 : v->book()->pageOf(at);
            const QList<QRectF> area = page < 0 ? QList<QRectF>() : v->book()->area(page, at, at + int(words.size()));
            return area.isEmpty() ? QRectF() : QRectF(v->toView(page, area.first().topLeft()), v->toView(page, area.first().bottomRight()));
        };
        const auto seen = [&] { return QRectF(on->rect()).contains(place()); };
        check(!place().isEmpty() && seen(), who + QStringLiteral("(the words to be marked are in sight)"));
        if (place().isEmpty())
            return;

        step(who + QStringLiteral("two fingers make the page larger"));
        {
            // (the hand that holds the pen does nothing for a second after it: a writer puts the pen away, then takes two fingers. After its tap the
            // pen was still above the glass)
            r.hand.leave();
            check(waitFor([&] { return !PenInput::instance().inUse(1000); }, 5000), who + QStringLiteral("(the pen is away)"));
            const double before = v->scale();
            const QPointF c(qBound(190.0, place().center().x(), wide - 190), qBound(60.0, place().center().y(), high - 60));
            r.hand.twoFingers(on, c - QPointF(80, 8), c + QPointF(80, 8), c - QPointF(150, 15), c + QPointF(150, 15), 420);
            settle(600);
            const double times = v->scale() / before;
            check(times > 1.5 && times < 2.3, who + QStringLiteral("... as much as the fingers went apart"), QStringLiteral("%1 times, %2").arg(times).arg(r.hand.way()));
            check(seen() && marks->count() == 0, who + QStringLiteral("... what was under them is still in sight, and nothing is marked"));
            r.picture("revision-larger");
            if (!seen()) {
                v->setZoom(0);
                settle(600);
            }
        }

        step(who + QStringLiteral("some words are marked"));
        if (finger)
            r.press(rw, "revisionFinger");
        {
            const QRectF p = place();
            r.hand.begin(r.tag + QStringLiteral(" mark"));
            const double y = finger ? p.center().y() : p.top() + 0.88 * p.height();
            r.hand.draw(on, {{p.left() + 3, y}, {p.right() - 3, y}}, 700, qMin(2.0, 0.08 * p.height()));
            check(waitFor([&] { return marks->count() == 1; }, 3000), who + QStringLiteral("one mark is made"), QStringLiteral("%1 marks, %2").arg(marks->count()).arg(r.hand.way()));
        }
        if (marks->count() != 1)
            return;
        const QString id = marks->all().first().id;
        check(marks->mark(id)->at.passage.contains(words), who + QStringLiteral("... of these words"), marks->mark(id)->at.passage);
        RevisionBubble *bubble = rw->bubble();
        settle(700);
        const auto bubbleSeen = [&] { return rw->rect().contains(QRect(bubble->mapTo(rw.data(), QPoint(0, 0)), bubble->size())); };
        check(bubble->isVisible() && !keyboardOpen(), who + QStringLiteral("what belongs to it opens, without the keyboard"));
        check(cutOff(bubble).isEmpty() && bubbleSeen(), who + QStringLiteral("... nothing of it cut off"), cutOff(bubble).join(QLatin1String("; ")));
        r.picture("revision-mark");

        step(who + QStringLiteral("a note is typed"));
        auto *field = bubble->findChild<QPlainTextEdit *>(QStringLiteral("bubbleNote"));
        check(field && field->isVisible(), who + QStringLiteral("(the field for it is there)"));
        if (!field)
            return;
        r.type(field, field->viewport(), {QStringLiteral("fewer"), QStringLiteral("ships"), QStringLiteral("here")}, [&] { return field->toPlainText(); }, QStringLiteral("the note"));
        const auto foot = [&] { return bubble->mapToGlobal(QPoint(0, bubble->height() - 1)).y(); };
        check(foot() < plat::droid::keyboardEdge(rw), who + QStringLiteral("... its buttons stand above the keyboard, too"), QStringLiteral("they end at %1, the keyboard begins at %2").arg(foot()).arg(plat::droid::keyboardEdge(rw)));
        check(waitFor([&] { return marks->mark(id) && marks->mark(id)->note.contains(QLatin1String("fewer ships here"), Qt::CaseInsensitive); }, 5000), who + QStringLiteral("the note is kept although the field is still open"),
              marks->mark(id) ? marks->mark(id)->note : QStringLiteral("no mark"));
        r.picture("revision-keyboard");
        r.press(bubble, "bubbleClose");
        check(waitFor([&] { return !bubble->isVisible(); }, 3000), who + QStringLiteral("Close closes it, with the keyboard open"), r.hand.way());
        putKeyboardAway();
        if (!marks->mark(id))
            return;

        step(who + QStringLiteral("a tap on the mark opens it again, and a note by hand"));
        {
            r.hand.begin(r.tag + QStringLiteral(" the mark"));
            r.hand.setBrief(true);
            r.hand.tap(on, v->markRect(id) & on->rect());
            r.hand.setBrief(false);
            check(waitFor([&] { return bubble->isVisible() && bubble->id() == id; }, 3000) && marks->count() == 1, who + QStringLiteral("a tap on the mark opens it"), r.hand.way());
            settle(500);
            r.press(bubble, "bubbleByHand");
            auto *ink = bubble->findChild<InkNote *>(QStringLiteral("revisionInk"));
            check(ink && waitFor([&] { return ink->isVisible(); }, 2000), who + QStringLiteral("the field for writing by hand opens"));
            settle(500);
            if (ink && ink->isVisible()) {
                check(bubbleSeen() && !keyboardOpen(), who + QStringLiteral("... all of it in sight, without the keyboard"));
                const int page = v->page();
                const double zoom = v->zoom();
                const auto strokes = [&] { return marks->mark(id) ? int(marks->mark(id)->ink.value(QStringLiteral("strokes")).toArray().size()) : -1; };
                r.hand.begin(r.tag + QStringLiteral(" ink"));
                r.hand.draw(ink, {{30, 30}, {50, 80}, {70, 35}, {90, 80}, {110, 30}}, 600, 2);
                r.hand.draw(ink, {{140, 55}, {200, 50}}, 250, 2);
                check(waitFor([&] { return strokes() == 2; }, 3000), who + QStringLiteral("two strokes are kept"), QStringLiteral("%1, %2").arg(strokes()).arg(r.hand.way()));
                check(v->page() == page && v->zoom() == zoom && marks->count() == 1, who + QStringLiteral("... and the page below did not move"));
            }
            r.picture("revision-by-hand");
        }
        if (finger) {
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
            check(waitFor([&] { return !bubble->isVisible(); }, 3000) && rw && rw->isVisible(), who + QStringLiteral("Android's Back closes what belongs to the mark, the pages stay"));
            settle(600);
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
            check(waitFor([&] { return !rw || !rw->isVisible(); }, 4000) && w->isVisible(), who + QStringLiteral("... and once more closes the pages"));
        } else {
            r.press(rw, "revisionClose");
            check(waitFor([&] { return !rw || !rw->isVisible(); }, 4000) && w->isVisible(), who + QStringLiteral("Close closes the pages"));
        }
        if (rw)
            rw->close();
        settle(900);

        step(who + QStringLiteral("the to-do list beside the text"));
        if (auto *show = w->findChild<QAction *>(QStringLiteral("revisionList")))
            show->trigger();
        settle(1200);
        RevisionList *list = nullptr;
        for (RevisionList *l : w->findChildren<RevisionList *>())
            if (l->isVisible())
                list = l;
        auto *items = list ? list->findChild<QListWidget *>(QStringLiteral("revisionItems")) : nullptr;
        check(items && items->isVisible() && list->shown() == QStringList{id}, who + QStringLiteral("the list is there, with the one item"), list ? list->shown().join(QLatin1Char(' ')) : QStringLiteral("no list"));
        if (!items || !items->isVisible())
            return;
        r.picture("revision-list");
        QListWidgetItem *item = nullptr;
        for (int i = 0; i < items->count(); ++i)
            if (items->item(i)->data(Qt::UserRole).toString() == id)
                item = items->item(i);
        check(item, who + QStringLiteral("(its line is found)"));
        if (item) {
            items->scrollToItem(item);
            settle(300);
            r.tap(items->viewport(), items->visualItemRect(item) & items->viewport()->rect(), QStringLiteral("item"));
            check(waitFor([&] { return list->current() == id; }, 3000), who + QStringLiteral("a tap chooses it"), r.hand.way());
            settle(900);
            r.picture("revision-item");
            r.press(list, "revisionDoneNext");
            check(waitFor([&] { return marks->mark(id) && marks->mark(id)->done; }, 3000), who + QStringLiteral("the item is done"));
        }
        check(allTexts() == texts, who + QStringLiteral("the book's text is the same, letter by letter"));
        QString err;
        check(w->project()->save(&err) && marks->flush(&err) && Marks::anyIn(w->project()->folderPath()), who + QStringLiteral("(saved, with its mark)"), err);
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W17 who appears where, the plot grid, and the timeline, by hand
// (Android 0.116.0) On the screen of a 12-inch tablet, with a finger, wide, in English, and with a pen, upright, in German: a plot line with a name from the
// on-screen keyboard; a cell of the grid is tapped, tapped again and written in; somebody is "only mentioned" in a scene; a scene gets a date with the button, and
// another one is dragged from the list onto it; the window closes, and everything is in the project. The text is the same afterwards.
void caseAW17()
{
    using story::Board;
    using story::StoryWindow;
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    const quint32 seed = seedOfRun();
    note(QStringLiteral("the hand's seed: %1 (the same ways again: QB_CS_SEED=%1)").arg(seed));
    QStringList books;
    for (int i = 0; i < 2; ++i) {
        books << smallProject(ctx().work + QStringLiteral("/aw17-%1").arg(i), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship"));
        QString err;
        auto p = Project::open(books[i], &err);
        check(p != nullptr, QStringLiteral("(the book)"), err);
        if (!p)
            return;
        p->objects()->create(QStringLiteral("characters"), QString(), QStringLiteral("Mara Venn"));
        for (int k : {0, 2})
            QTextCursor(p->docs()->text(p->draft()->children.at(k)->id)).insertText(QStringLiteral("Mara came up the stairs. "));
        check(p->save(&err), QStringLiteral("(... with a character)"), err);
    }
    MainWindow *w = openWindow(books[0]);
    if (!w || !w->project())
        return;
    for (const auto &[tool, way] : {std::pair(Tool::Finger, 0), std::pair(Tool::Pen, 1)}) {
        const bool finger = tool == Tool::Finger;
        Round r(tool, way, seed, w);
        const QString &who = r.who;
        if (way)
            w->openProject(books[way]);
        settle(1200);
        QAction *command = w->findChild<QAction *>(QStringLiteral("storyPlot"));
        check(command && command->isEnabled() && w->project(), who + QStringLiteral("(a book is open)"));
        if (!command || !w->project())
            return;
        QStringList scenes;
        for (BinderItem *t : w->project()->draft()->children)
            scenes << t->id;
        const auto allTexts = [&] {
            QStringList l;
            for (const QString &id : std::as_const(scenes))
                l << w->project()->docs()->text(id)->toPlainText();
            return l;
        };
        const QStringList texts = allTexts();
        // a cell of a table, scrolled to
        const auto tapCell = [&](story::StoryTable *t, const QModelIndex &i, const QString &name) {
            t->scrollTo(i);
            settle(300);
            r.tap(t->viewport(), t->visualRect(i) & t->viewport()->rect(), name);
        };

        step(who + QStringLiteral("Project > Plot Grid, and a new plot line"));
        command->trigger();
        QPointer<StoryWindow> sw;
        waitFor([&] { return (sw = StoryWindow::existing(w->project())) && sw->isVisible() && sw->who()->pending() == 0; }, 15000);
        check(sw && sw->isVisible(), who + QStringLiteral("the window is there"));
        if (!sw)
            return;
        settle(1500);
        r.whole(sw, QStringLiteral("the window"));
        Board *board = sw->board();
        story::PlotPage *plot = sw->plot();
        {
            NextWindow line(QStringLiteral("plotLineDialog"), [&](QDialog *d) {
                r.whole(d, QStringLiteral("the window for the plot line"));
                auto *name = d->findChild<QLineEdit *>(QStringLiteral("plotLineName"));
                check(name, who + QStringLiteral("(the field for the name is there)"));
                if (!name)
                    return d->reject();
                r.type(name, name, {QStringLiteral("stolen"), QStringLiteral("map")}, [&] { return name->text(); }, QStringLiteral("the name"));
                r.picture("story-line");
                putKeyboardAway();
                QAbstractButton *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
                const QPointer<QDialog> there(d);
                r.tap(ok, ok->rect(), QStringLiteral("ok"));
                check(waitFor([&] { return !there || !there->isVisible(); }, 3000), who + QStringLiteral("OK closes it"), r.hand.way());
            });
            r.press(sw, "plotNew");
            check(line.came(), who + QStringLiteral("the button asks for the name of the line"));
        }
        check(waitFor([&] { return board->lines().size() == 1; }, 3000) && board->lines().first().name.compare(QLatin1String("stolen map"), Qt::CaseInsensitive) == 0, who + QStringLiteral("the plot line has its column"));
        if (board->lines().size() != 1)
            return;
        const QString lineId = board->lines().first().id;
        settle(600);

        step(who + QStringLiteral("a note in a cell"));
        {
            const QModelIndex cell = plot->model()->index(plot->model()->rowOf(scenes[1]), 0);
            tapCell(plot->table(), cell, QStringLiteral("cell"));
            check(waitFor([&] { return plot->scene() == scenes[1]; }, 3000) && !plot->cellEditor() && !keyboardOpen(), who + QStringLiteral("a tap chooses the cell, and no keyboard comes"), r.hand.way());
            settle(900);
            r.picture("story-grid");
            r.hand.setBrief(true);
            tapCell(plot->table(), cell, QStringLiteral("cell again"));
            r.hand.setBrief(false);
            check(waitFor([&] { return plot->cellEditor() && plot->cellEditor()->hasFocus(); }, 4000), who + QStringLiteral("the next tap opens it"), r.hand.way());
            QPointer<QPlainTextEdit> field = plot->cellEditor();
            if (!field)
                return;
            check(waitFor([] { return keyboardOpen(); }, 6000), who + QStringLiteral("... with the on-screen keyboard"));
            settle(800);
            r.type(field, field->viewport(), {QStringLiteral("nobody"), QStringLiteral("saw"), QStringLiteral("it")}, [&] { return field ? field->toPlainText() : QString(); }, QStringLiteral("the cell"));
            r.picture("story-typing");
            outsideSteps({QStringLiteral("input keyevent 66")}, 30000);
            check(waitFor([&] { return board->note(scenes[1], lineId).compare(QLatin1String("nobody saw it"), Qt::CaseInsensitive) == 0; }, 4000) && !plot->cellEditor(), who + QStringLiteral("Enter keeps the note"), board->note(scenes[1], lineId));
            putKeyboardAway();
        }

        step(who + QStringLiteral("who appears where"));
        {
            QTabBar *tabs = sw->tabs()->tabBar();
            r.tap(tabs, tabs->tabRect(int(StoryWindow::AppearsTab)), QStringLiteral("tab who"));
            check(waitFor([&] { return sw->tab() == StoryWindow::AppearsTab; }, 3000), who + QStringLiteral("a tap on the tab shows it"), r.hand.way());
            settle(900);
            story::AppearsPage *page = sw->appears();
            check(page->model()->columnCount() == 1, who + QStringLiteral("the character has a column"), QString::number(page->model()->columnCount()));
            if (page->model()->columnCount() < 1)
                return;
            tapCell(page->table(), page->model()->index(page->model()->rowOf(scenes[2]), 0), QStringLiteral("who cell"));
            settle(700);
            r.press(page, "appearsMentioned");
            const QString mara = page->model()->columns().value(0);
            check(waitFor([&] { return board->mark(scenes[2], mara) == story::Mark::Mentioned; }, 3000), who + QStringLiteral("... and is \"only mentioned\" in the third scene now"), r.hand.way());
            r.picture("story-who");
        }

        step(who + QStringLiteral("the timeline"));
        {
            QTabBar *tabs = sw->tabs()->tabBar();
            r.tap(tabs, tabs->tabRect(int(StoryWindow::TimeTab)), QStringLiteral("tab time"));
            check(waitFor([&] { return sw->tab() == StoryWindow::TimeTab; }, 3000), who + QStringLiteral("a tap on the tab shows it"), r.hand.way());
            settle(900);
            story::TimePage *page = sw->time();
            QListWidget *list = page->undated();
            const auto entry = [&](const QString &scene) {
                for (int i = 0; i < list->count(); ++i)
                    if (list->item(i)->data(Qt::UserRole).toString() == scene)
                        return list->item(i);
                return static_cast<QListWidgetItem *>(nullptr);
            };
            check(list->count() == 4 && entry(scenes[0]), who + QStringLiteral("(no scene has a date yet)"), QString::number(list->count()));
            if (!entry(scenes[0]))
                return;
            list->scrollToItem(entry(scenes[0]));
            settle(300);
            r.tap(list->viewport(), list->visualItemRect(entry(scenes[0])) & list->viewport()->rect(), QStringLiteral("undated"));
            check(waitFor([&] { return page->scene() == scenes[0]; }, 3000), who + QStringLiteral("a tap chooses a scene without a date"), r.hand.way());
            settle(700);
            r.press(page, "timeSet");
            check(waitFor([&] { return board->time(scenes[0]).when.set; }, 3000), who + QStringLiteral("Set a Date gives it one"));
            putKeyboardAway();
            settle(900);
            const int column = page->model()->columnOf(scenes[0]);
            if (QListWidgetItem *it = entry(scenes[3]); it && column >= 0) {
                list->scrollToItem(it);
                page->table()->scrollTo(page->model()->index(0, column));
                settle(400);
                story::StoryTable *table = page->table();
                const QString way = r.pull(list->viewport(), list->visualItemRect(it).center(), table->viewport(), table->visualRect(page->model()->index(0, column)).center());
                check(waitFor([&] { return board->time(scenes[3]).when == board->time(scenes[0]).when; }, 4000), who + QStringLiteral("a scene is dragged onto another one: it happens at the same time"),
                      way + QStringLiteral("the scene shown: %1; ").arg(int(scenes.indexOf(page->scene())) + 1) + r.drag.heard());
            } else {
                check(false, who + QStringLiteral("(the scene to be dragged is in the list)"));
            }
            settle(600);
            r.picture("story-time");
        }

        step(who + QStringLiteral("the window closes, and everything is in the project"));
        if (finger) {
            outsideSteps({QStringLiteral("input keyevent 4")}, 30000);
            check(waitFor([&] { return !sw || !sw->isVisible(); }, 4000) && w->isVisible(), who + QStringLiteral("Android's Back closes the window"));
        } else {
            r.press(sw, "storyClose");
            check(waitFor([&] { return !sw || !sw->isVisible(); }, 4000) && w->isVisible(), who + QStringLiteral("Close closes the window"));
        }
        if (sw)
            sw->close();
        settle(600);
        QString err;
        check(board->flush(&err) && w->project()->save(&err), who + QStringLiteral("(saved)"), err);
        const QString folder = w->project()->folderPath();
        check(QFileInfo::exists(folder + QLatin1Char('/') + Board::filesOf(scenes[1]).value(1)) && QFileInfo::exists(folder + QLatin1Char('/') + Board::filesOf(scenes[2]).value(0)) && QFileInfo::exists(folder + QLatin1Char('/') + Board::filesOf(scenes[3]).value(2)),
              who + QStringLiteral("the note, the correction, and the date are files of the project"));
        check(allTexts() == texts, who + QStringLiteral("the book's text is the same, letter by letter"));
    }
    noKeyboardAttached(false);
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 30000);
    settle(1500);
    leaveWindowsOpen(false);
    finishProject(w);
    dropWindow(w);
}

// ================================================================ A-W18 documents dragged
// (Android 0.116.0) With a finger and with a pen: a chapter is dragged onto another one in the binder, and a card to the first place of the corkboard. Before
// them lines of plain lists, in a window of the test's own: what Qt and Android do without the program. And a word of a text, which has to be there once afterwards. And what another
// app takes stays here: Android says only that it was taken, and Qt made "moved" of that (DragRepair.java).
namespace {
// a list whose lines go along, as the program's own lists of this kind: after a "move" the view takes the line out
class GivingList : public QListWidget
{
protected:
    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction | Qt::MoveAction; }
};

// stands for another app on the screen (TestWindow.java)
namespace OtherApp {
constexpr auto kTest = "io/github/shelin_boop/quillbinder/TestWindow";
void show(bool there)
{
    const QJniObject activity(QNativeInterface::QAndroidApplication::context());
    QJniObject::callStaticMethod<void>(kTest, "otherApp", "(Landroid/app/Activity;Z)V", activity.object(), jboolean(there));
}
void away()
{
    show(false);
    settle(300);
}
QPoint at() // it comes, and its middle on the screen
{
    show(true);
    QStringList place;
    waitFor([&] {
        place = QJniObject::callStaticObjectMethod(kTest, "otherAppAt", "()Ljava/lang/String;").toString().split(QLatin1Char(' '));
        return place.size() == 2;
    }, 4000);
    settle(300);
    return place.size() == 2 ? QPoint(place[0].toInt(), place[1].toInt()) : QPoint();
}
QString took() { return QJniObject::callStaticObjectMethod(kTest, "otherAppTook", "()Ljava/lang/String;").toString(); }
} // namespace OtherApp
} // namespace

void caseAW18()
{
    outsideSteps({QStringLiteral("ime on"), QStringLiteral("rotate 0")}, 60000);
    leaveWindowsOpen(true);
    noKeyboardAttached(true);
    const quint32 seed = seedOfRun();
    MainWindow *w = openWindow(smallProject(ctx().work + QStringLiteral("/aw18"), QStringLiteral("The Lighthouse Keeper and the Twelfth Ship")));
    if (!w || !w->project())
        return;
    QStringList ids;
    for (const BinderItem *c : w->project()->draft()->children)
        ids << c->id;
    const auto texts = [&] {
        QStringList l;
        for (const QString &id : std::as_const(ids))
            l << w->project()->docs()->text(id)->toPlainText();
        return l;
    };
    const QStringList before = texts();
    for (const Tool tool : {Tool::Finger, Tool::Pen}) {
        Round r(tool, false, seed, w);
        const QString &who = r.who;
        Project *p = w->project();

        step(who + QStringLiteral("plain lists"));
        {
            QWidget plain(nullptr, Qt::Window);
            plain.setObjectName(QStringLiteral("plainWindow"));
            auto *row = new QHBoxLayout(&plain);
            QListWidget *one = new GivingList, *two = new QListWidget, *own = new QListWidget;
            for (QListWidget *l : {one, own, two})
                row->addWidget(l);
            row->addSpacing(260); // (there the other app is)
            one->addItems({QStringLiteral("the first line"), QStringLiteral("the second line"), QStringLiteral("the third line")});
            one->setDragEnabled(true);
            one->setDragDropMode(QAbstractItemView::DragOnly);
            one->setDefaultDropAction(Qt::MoveAction);
            two->setAcceptDrops(true);
            two->setDragDropMode(QAbstractItemView::DropOnly);
            own->addItems({QStringLiteral("red"), QStringLiteral("green"), QStringLiteral("blue")});
            own->setDragDropMode(QAbstractItemView::InternalMove);
            plain.showMaximized();
            settle(1500);
            const auto lines = [](const QListWidget *l) {
                QStringList all;
                for (int i = 0; i < l->count(); ++i)
                    all << l->item(i)->text();
                return all.join(QLatin1String(", "));
            };
            // (a tap after each drag: nothing of the drag is left over that takes it)
            const auto tapCounts = [&](QListWidget *l, int line) {
                l->setCurrentRow(-1);
                r.tap(l->viewport(), l->visualItemRect(l->item(line)), QStringLiteral("line"));
                check(waitFor([&] { return l->currentRow() == line; }, 3000), who + QStringLiteral("... and the next tap chooses a line"), r.hand.way());
                r.hand.leave();
            };
            QString way = r.pull(one->viewport(), one->visualItemRect(one->item(1)).center(), two->viewport(), two->viewport()->rect().center());
            const bool came = waitFor([&] { return two->count() == 1 && one->count() == 2; }, 4000);
            check(came, who + QStringLiteral("a line is dragged from one list to another one"), way + lines(one) + QStringLiteral("; ") + lines(two) + QStringLiteral("; ") + r.drag.heard());
            if (came) {
                note(r.drag.heard());
                tapCounts(two, 0);
            }
            r.picture("drag-plain");

            const QRect top = own->visualItemRect(own->item(0));
            way = r.pull(own->viewport(), own->visualItemRect(own->item(2)).center(), own->viewport(), QPoint(top.center().x(), top.top() + 1));
            check(waitFor([&] { return lines(own) == QLatin1String("blue, red, green"); }, 4000), who + QStringLiteral("a line gets another place in its list"), way + lines(own) + QStringLiteral("; ") + r.drag.heard());
            tapCounts(own, 1);

            const QString before = lines(one);
            const QPoint app = OtherApp::at();
            check(!app.isNull(), who + QStringLiteral("(the other app is there)"));
            way = r.pull(one->viewport(), one->visualItemRect(one->item(0)).center(), app);
            check(waitFor([&] { return !OtherApp::took().isEmpty(); }, 4000), who + QStringLiteral("a line is dragged to another app, which takes it"), way + r.drag.heard());
            settle(600);
            check(lines(one) == before, who + QStringLiteral("... and it stays here, too"), lines(one));
            tapCounts(one, 1);
            OtherApp::away();
        }
        settle(1000);

        const QList<BinderItem *> chapters = p->draft()->children;
        const auto titles = [&] {
            QStringList l;
            for (const BinderItem *c : p->draft()->children) {
                l << c->title;
                for (const BinderItem *below : c->children)
                    l << QStringLiteral("(%1)").arg(below->title);
            }
            return l.join(QLatin1String(", "));
        };
        step(who + QStringLiteral("the binder"));
        {
            BinderPanel *bp = binderOf(w);
            check(bp && bp->tree()->isVisible() && chapters.size() >= 3, who + QStringLiteral("(the binder is there)"));
            if (!bp || !bp->tree()->isVisible() || chapters.size() < 3)
                return;
            BinderItem *last = chapters.last(), *first = chapters.first();
            const QPoint to = binderPoint(w, first), from = binderPoint(w, last);
            const QString way = r.pull(bp->tree()->viewport(), from, bp->tree()->viewport(), to);
            check(waitFor([&] { return last->parent == first; }, 4000), who + QStringLiteral("a chapter is dragged onto another one: it is below that one"), way + titles() + QStringLiteral("; ") + r.drag.heard());
            r.picture("drag-binder");
        }
        settle(1000);

        step(who + QStringLiteral("the corkboard"));
        {
            selectItems(w, {p->draft()});
            settle(500);
            if (QAction *show = action(w, QStringLiteral("viewCork")); show && !show->isChecked())
                show->trigger();
            settle(1000);
            Corkboard *cork = nullptr;
            for (Corkboard *c : w->findChildren<Corkboard *>())
                if (c->isVisible())
                    cork = c;
            check(cork && cork->mode() == Corkboard::Mode::Grid, who + QStringLiteral("(the corkboard is there)"));
            if (!cork)
                return;
            BinderItem *last = p->draft()->children.last(), *first = p->draft()->children.first();
            QPoint from, to;
            for (QGraphicsItem *i : cork->items())
                if (const auto *card = qobject_cast<CardItem *>(i->toGraphicsObject())) {
                    const QRect at = cork->mapFromScene(card->sceneBoundingRect()).boundingRect();
                    if (card->item() == last)
                        from = at.center();
                    else if (card->item() == first)
                        to = QPoint(at.left() + at.width() / 5, at.center().y());
                }
            check(last != first && !from.isNull() && !to.isNull() && cork->viewport()->rect().contains(from), who + QStringLiteral("(two cards are in sight)"));
            const QString way = r.pull(cork->viewport(), from, cork->viewport(), to);
            check(waitFor([&] { return p->draft()->children.first() == last; }, 4000), who + QStringLiteral("a card is dragged to the first place"), way + titles() + QStringLiteral("; ") + r.drag.heard());
            r.picture("drag-card");
        }
        settle(600);

        // (a finger that rests on chosen words takes them along; when it rests a little longer, Android chooses the word under it first: here the same one)
        {
            step(who + QStringLiteral("words of a text"));
            BinderItem *chapter = p->item(ids.first());
            TextEditor *e = showDoc(w, chapter);
            check(e && e->isVisible(), who + QStringLiteral("(the text is there)"));
            if (!e || !e->isVisible())
                return;
            settle(800);
            const QString text = e->toPlainText();
            const auto words = [](const QString &t) {
                QStringList l = t.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
                l.sort();
                return l;
            };
            const auto choose = [&] {
                const QTextCursor c = e->document()->find(QStringLiteral("lighthouse "));
                e->setTextCursor(c);
                QTextCursor middle(e->document());
                middle.setPosition((c.selectionStart() + c.selectionEnd()) / 2);
                return e->cursorRect(middle).center();
            };
            QPoint from = choose();
            check(e->textCursor().hasSelection() && e->viewport()->rect().contains(from), who + QStringLiteral("(a word is chosen)"));
            QString way = r.pull(e->viewport(), from, e->viewport(), e->cursorRect(QTextCursor(e->document())).center());
            check(waitFor([&] { return e->toPlainText().trimmed().startsWith(QLatin1String("lighthouse")); }, 4000), who + QStringLiteral("a word is dragged to the beginning of the text"), way + e->toPlainText().left(80) + QStringLiteral("; ") + r.drag.heard());
            check(words(e->toPlainText()) == words(text), who + QStringLiteral("... every word is there once"), e->toPlainText().left(120));
            r.picture("drag-word");
            for (int i = 0; i < 4 && e->toPlainText() != text && e->document()->isUndoAvailable(); ++i)
                e->undo();
            check(e->toPlainText() == text, who + QStringLiteral("... and Undo takes it back"), e->toPlainText().left(120));

            const QPoint app = OtherApp::at();
            from = choose();
            way = r.pull(e->viewport(), from, app);
            check(waitFor([&] { return OtherApp::took().contains(QLatin1String("lighthouse")); }, 4000), who + QStringLiteral("the word is dragged to another app, which takes it"), way + OtherApp::took() + QStringLiteral("; ") + r.drag.heard());
            settle(600);
            check(e->toPlainText() == text, who + QStringLiteral("... and it stays in the text, too"), e->toPlainText().left(120));
            OtherApp::away();
        }
        check(texts() == before, who + QStringLiteral("the text of every chapter is unchanged"));
        QString err;
        check(p->save(&err), who + QStringLiteral("(saved)"), err);
    }
    outsideSteps({QStringLiteral("rotate 0"), QStringLiteral("ime off")}, 60000);
    finishProject(w);
    dropWindow(w);
}

} // namespace cs

#include "cs_hands.moc"
